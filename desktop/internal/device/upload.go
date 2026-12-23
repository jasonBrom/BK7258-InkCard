package device

import (
	"context"
	"errors"
	"fmt"
	"hash/crc32"
	"inkcard.local/studio/internal/model"
	"time"
)

type Extension struct {
	// These flags describe the wire format, even if this sample is absent
	// or rejected. The UI must not fall back to stale fields in that case.
	AmbientLayout, ConditioningLayout          bool
	Gate, Attempts                             int
	Conditioned                                bool
	Complete, Rejected                         int
	Score                                      CycleScore
	Ambient                                    *Ambient
	ScanSummary                                string
	Origin, LoadedID, SourceNote, SlotNote     string
	ScanState                                  int
	Available, Card, EValid                    bool
	Version, ModelID                           string
	State, Got, Total, PPM, Grade, Kind, Count int
	Serial, Ticket                             uint32
}
type transfer struct {
	session, check uint32
	size           int
}

func (x transfer) frame(op byte, pos int) Frame {
	a := command(op, 'M', '3', x.session)
	le.PutUint16(a[8:], uint16(x.size))
	le.PutUint16(a[10:], uint16(pos))
	le.PutUint32(a[12:], x.check)
	return a
}
func (x transfer) unpack(r Frame, op byte) (Extension, error) {
	if r[0] != 'A' || r[2] != op {
		if op == 8 && r[2] == 2 && r[1] == 2 {
			return Extension{}, nil
		}
		return Extension{}, errors.New("固件未支持 USB 模型包，请使用 TF 导入")
	}
	if r[1] != 0 {
		why := map[byte]string{1: "设备繁忙，需 USB 供电且停在空闲的空气主页", 2: "固件不支持此格式", 3: "传输会话已失效", 4: "模型长度或 CRC 检查失败", 5: "卡片拒绝模型或加热曲线", 6: "TF 读写或校验失败，请检查存储卡", 7: "卡片操作中断", 8: "未检测到 TF 卡"}[r[1]]
		if why == "" {
			why = "未知设备错误"
		}
		return Extension{}, errors.New(why)
	}
	if op != 8 && (le.Uint32(r[4:]) != x.session || int(le.Uint16(r[8:])) != x.size || le.Uint32(r[12:]) != x.check) {
		return Extension{}, errors.New("回执批次、模型长度或校验码不符")
	}
	z := Extension{Available: r[19]&1 != 0, Card: r[19]&2 != 0, Version: fmt.Sprintf("%d.%d.%d", r[16], r[17], r[18]), State: int(r[3]), Got: int(le.Uint16(r[10:])), Total: int(le.Uint16(r[8:])), PPM: int(int32(le.Uint32(r[20:]))), Grade: int(r[24]), Serial: le.Uint32(r[32:]), Ticket: le.Uint32(r[36:]), Kind: int(r[26]), Count: int(r[27])}
	z.EValid = r[25] == 1 && z.PPM > 0 && z.PPM <= 1000000 && z.Grade > 0 && z.Grade <= 3
	if z.Kind > 0 {
		z.ModelID = fmt.Sprintf("%08X", le.Uint32(r[28:]))
	}
	if z.State > 5 || z.Got > z.Total {
		return Extension{}, errors.New("模型进度不合规")
	}
	z.AmbientLayout = z.HasAmbient()
	z.ConditioningLayout = SupportsConditioning(z.Version)
	if op == 8 && z.diagnostics() {
		z.readDiagnostics(r)
		z.readCycleScore(r)
		if z.AmbientLayout {
			z.Ambient = decodeAmbient(r)
		}
	}
	return z, nil
}
func Info(ctx context.Context, l Link) (Extension, error) {
	var x transfer
	f, e := l.Exchange(ctx, x.frame(8, 0))
	if e != nil {
		return Extension{}, e
	}
	return x.unpack(f, 8)
}

// Upload is deliberately limited to two fixed data formats and a firmware-
// selected TF path. The host never supplies a filename or executable.
func Upload(ctx context.Context, l Link, session uint32, b []byte, progress func(int, int)) error {
	if session == 0 {
		return errors.New("会话未初始化")
	}
	if len(b) == model.LocalSize {
		if _, e := model.UnpackLocal(b); e != nil {
			return e
		}
	} else if len(b) == model.Size {
		m, e := model.Parse("BOSCH.BIN", b)
		if e != nil || m.ID == "" || m.Example {
			return errors.New("博世模型文件异常")
		}
	} else {
		return errors.New("模型长度错误")
	}
	air, e := State(ctx, l)
	if e != nil {
		return e
	}
	if !air.Ready {
		return errors.New("请将卡片停在空气主页并等待空闲")
	}
	info, e := Info(ctx, l)
	if e != nil {
		return e
	}
	if !info.Available {
		return errors.New("此固件需用读卡器安装，请选择 3.0.5 的博世写卡模式")
	}
	if !info.Card {
		return errors.New("未检测到 TF 卡")
	}
	x := transfer{session: session, size: len(b), check: crc32.ChecksumIEEE(b[:len(b)-4])}
	send := func(q Frame) (Extension, error) {
		f, e := l.Exchange(ctx, q)
		if e != nil {
			return Extension{}, e
		}
		z, err := x.unpack(f, q[1])
		if err != nil && info.diagnostics() && f[0] == 'A' && f[1] == 6 && f[2] == q[1] && (q[1] == 11 || q[1] == 12) {
			// Never repeat a write when only its failure reason is missing.
			diag, e2 := l.Exchange(ctx, x.frame(8, 0))
			if e2 == nil && le.Uint32(diag[4:]) == x.session && le.Uint32(diag[12:]) == x.check {
				if more, e3 := x.unpack(diag, 8); e3 == nil && more.SlotNote != "" {
					return z, errors.New(more.SlotNote)
				}
			}
		}
		return z, err
	}
	a, e := send(x.frame(9, 0))
	if e != nil {
		return e
	}
	if a.State != 1 || a.Got != 0 {
		return errors.New("设备未进入接收状态")
	}
	queued := false
	defer func() {
		if !queued {
			end, cancel := context.WithTimeout(context.Background(), 2*time.Second)
			defer cancel()
			_, _ = l.Exchange(end, x.frame(13, 0))
		}
	}()
	for i := 0; i < len(b); i += 176 {
		q := x.frame(10, i)
		n := copy(q[16:], b[i:])
		a, e = send(q)
		if e != nil {
			return e
		}
		if a.State != 1 || a.Got != i+n {
			return errors.New("卡片接收偏移不符")
		}
		progress(a.Got, len(b))
	}
	queued = true
	a, e = send(x.frame(11, len(b)))
	if e != nil {
		return fmt.Errorf("提交回执异常，请复核卡片中当前模型 · %w", e)
	}
	for a.State == 2 || a.State == 3 {
		if e = pause(ctx, 350*time.Millisecond); e != nil {
			return errors.New("未获最终回执，请查询当前模型")
		}
		a, e = send(x.frame(12, len(b)))
		if e != nil {
			return e
		}
	}
	if a.State != 4 || a.Got != len(b) || a.ModelID != fmt.Sprintf("%08X", x.check) || a.Count != int(b[4]) {
		return errors.New("未取得匹配的 TF 回读结果")
	}
	return nil
}
