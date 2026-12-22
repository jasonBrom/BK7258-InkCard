// Package device is limited to the InkCard paired air service.
// No generic terminal or external address is exposed to the WebView.
package device

import (
	"bytes"
	"context"
	"encoding/binary"
	"errors"
	"fmt"
	"inkcard.local/studio/internal/hp"
	"io"
	"time"
	"unicode/utf8"
)

var le = binary.LittleEndian

type Frame [192]byte
type Link interface {
	Exchange(context.Context, Frame) (Frame, error)
}
type Reading struct {
	Ticket, Serial, MS                                                               uint32
	Status, State, Complete, Rejected, Usable, Votes, Channel, Error, Max, Goal, Tag int
	Role                                                                             byte
	Names                                                                            [4]string
	Start                                                                            time.Time
	Timed, Ready, Fresh, Valid, Stable, RunIn, Restored, Reference                   bool
	Temperature, RH                                                                  float64
	Pa, Gas, IAQ10, Grade, TVOC, TVOCGrade, Odor                                     int
	Profile                                                                          [10]uint32
	Name, StateText                                                                  string
}

var States = []string{"等待", "扫描中", "识别完成", "模型读取失败", "模型格式异常", "配置无效", "加热曲线不匹配", "传感器异常", "缺少完整轮次", "未能确认", "电量不足", "已取消", "采集完成"}

func command(op, a, b byte, session uint32) Frame {
	d := Frame{'A', op, a, b}
	le.PutUint32(d[4:], session)
	return d
}
func read(f Frame) (Reading, error) {
	if f[0] != 'A' || f[2] != 2 || f[1] > 2 || f[3] > 1 {
		return Reading{}, errors.New("卡片固件不支持当前空气协议")
	}
	var v [28]int
	for i := range v {
		v[i] = int(int32(le.Uint32(f[4+i*4:])))
	}
	r := Reading{Ticket: uint32(v[0]), Serial: uint32(v[2]), MS: uint32(v[3]), Status: int(f[1]), Ready: f[3] == 1, Fresh: v[1] == 1, Valid: v[4] == 1,
		Temperature: float64(v[5]) / 100, RH: float64(v[6]) / 100, Pa: v[7], Gas: v[8], IAQ10: v[9], Grade: v[10], TVOC: v[11], TVOCGrade: v[12],
		Stable: v[13] == 1, RunIn: v[14] == 1, Restored: v[15] == 1, Odor: v[16], State: v[20], Complete: v[21], Rejected: v[22], Usable: v[23], Reference: v[24] == 1, Channel: v[25], Error: v[26], Votes: v[27], Timed: f[191] == 30, Max: int(f[188]), Goal: int(f[189]), Tag: int(f[190])}
	if r.State < 0 || r.State >= len(States) || r.Odor < 0 || r.Odor > 7 || r.Grade < 0 || r.Grade > 3 || r.TVOCGrade < 0 || r.TVOCGrade > 3 {
		return Reading{}, errors.New("卡片状态值越界")
	}
	r.StateText = States[r.State]
	for i := range r.Profile {
		r.Profile[i] = le.Uint32(f[116+i*4:])
	}
	if r.State == 2 {
		b, _, _ := bytes.Cut(f[156:188], []byte{0})
		if !utf8.Valid(b) || len(b) == 0 || r.Channel < 0 || r.Channel > 3 {
			return Reading{}, errors.New("分类结果或通道无效")
		}
		r.Name = string(b)
	}
	return r, nil
}
func State(ctx context.Context, l Link) (Reading, error) {
	b, e := l.Exchange(ctx, command(0, 0, 0, 0))
	if e != nil {
		return Reading{}, e
	}
	return read(b)
}

type Request struct {
	Version   string
	Source    hp.Source
	Goal, Tag int
	Role      byte
	Names     [4]string
	Start     time.Time
}

const HalfHour = 200
const ShortCheck = 201

func DurationMS(goal int) uint32 {
	if goal == HalfHour {
		return 1800000
	}
	if goal == ShortCheck {
		return 45000
	}
	return 0
}

type Archive struct {
	Status, Role                                    byte
	ElapsedMS, RawCRC, LabelCRC, RawSize, LabelSize uint32
}
type Progress struct {
	Archive                             Archive
	Complete, Rejected, State, Accepted int
	ReadRetries                         int
	HasReasons                          bool
	Reasons                             [5]uint16
	Ticket                              uint32
}
type half struct {
	Progress
	seq   uint16
	crc   uint32
	index int
	data  [100]byte
}

var pending = errors.New("固件尚未开始新批次")
var incompleteResponse = errors.New("未收到完整 USB 响应，请检查配对和连接")

func extract(f Frame, req Request, order, part int) (half, error) {
	if f[0] != 'A' || f[2] != 3 || int(f[3]) != part {
		return half{}, errors.New("分包类型不匹配")
	}
	switch f[1] {
	case 3:
		return half{}, pending
	case 4:
		return half{}, errors.New("USB 读取滞后，设备三轮缓存已覆盖。已停止以免拼接缺失记录")
	case 0:
	default:
		return half{}, errors.New("卡片拒绝读取")
	}
	h := half{Progress: Progress{Ticket: le.Uint32(f[8:]), State: int(f[12]), Complete: int(le.Uint16(f[16:])), Rejected: int(le.Uint16(f[18:]))}, index: int(f[15]), seq: le.Uint16(f[20:]), crc: le.Uint32(f[24:])}
	if le.Uint32(f[4:]) != req.Source.Session || int(f[13]) != req.Goal || int(f[14]) != req.Tag || h.State >= len(States) || h.Complete > req.Goal || h.index > h.Complete || h.index != 0 && h.index != order || h.index > int(h.seq) || h.index == 0 && h.Complete >= order {
		return half{}, errors.New("批次、序号、标记或计数异常")
	}
	if f[128] == 'Q' && f[129] == '1' {
		total := 0
		for i := range h.Reasons {
			h.Reasons[i] = le.Uint16(f[130+2*i:])
			total += int(h.Reasons[i])
		}
		if total != h.Rejected {
			return half{}, errors.New("板上排除原因与总数不一致")
		}
		h.HasReasons = true
	}
	if limit := DurationMS(req.Goal); limit > 0 {
		m := Archive{f[142], f[143], le.Uint32(f[144:]), le.Uint32(f[148:]), le.Uint32(f[152:]), le.Uint32(f[156:]), le.Uint32(f[160:])}
		if f[140] != 'T' || f[141] != '1' || m.Role != req.Role || m.ElapsedMS > limit+5000 || h.State == 12 && (m.ElapsedMS < limit || m.Status == 0) {
			return half{}, errors.New("卡片定时或 TF 收据异常")
		}
		h.Archive = m
	}
	copy(h.data[:], f[28:128])
	return h, nil
}

// An op-3 read can be repeated safely. A fresh normal Exchange always asks for
// exactly the same part/order. No repeats of a start, stop or write. Normally
// one response takes about 0.7s. Four 2.85s attempts, bounded backoff and the
// 1.7s poll stay below CAP_LEASE_MS=18000 on a responsive host.
func fetch(ctx context.Context, l Link, r Request, order, part int, retries *int) (half, error) {
	q := command(3, byte(part), byte(order), r.Source.Session)
	for i, wait := range [...]time.Duration{0, 120, 270, 450} {
		if e := ctx.Err(); e != nil {
			return half{}, e
		}
		if i > 0 {
			if e := pause(ctx, wait*time.Millisecond); e != nil {
				return half{}, e
			}
			(*retries)++
		}
		sub, stop := context.WithTimeout(ctx, 2850*time.Millisecond)
		a, e := l.Exchange(sub, q)
		stop()
		if e == nil {
			h, err := extract(a, r, order, part)
			h.ReadRetries = *retries
			return h, err
		}
		if ctx.Err() != nil {
			return half{}, ctx.Err()
		}
		// An invalid reply or a permanent connection error is not a timeout.
		if !errors.Is(e, incompleteResponse) && !errors.Is(e, context.DeadlineExceeded) && !errors.Is(e, io.EOF) {
			return half{}, e
		}
	}
	return half{}, fmt.Errorf("读取有效第 %d 轮第 %d 段连续超时。已停止本批，保留实收数据。%w", order, part+1, incompleteResponse)
}
func forward(a, b Progress) bool {
	if b.Archive.ElapsedMS < a.Archive.ElapsedMS || b.Complete < a.Complete || b.Rejected < a.Rejected || a.HasReasons && !b.HasReasons {
		return false
	}
	if a.HasReasons {
		for i, x := range a.Reasons {
			if b.Reasons[i] < x {
				return false
			}
		}
	}
	return true
}
func merge(a, b half, r Request) (hp.Cycle, error) {
	if a.index == 0 || b.index != a.index || a.Ticket != b.Ticket || a.seq != b.seq || a.crc != b.crc || !forward(a.Progress, b.Progress) {
		return hp.Cycle{}, errors.New("两段数据不属于同一个完整周期")
	}
	var w [200]byte
	copy(w[:], a.data[:])
	copy(w[100:], b.data[:])
	return hp.Decode(w[:], r.Source, a.seq, byte(r.Tag), a.crc)
}

type Sink func(Progress, *hp.Cycle) error

func pause(ctx context.Context, d time.Duration) error {
	t := time.NewTimer(d)
	defer t.Stop()
	select {
	case <-ctx.Done():
		return ctx.Err()
	case <-t.C:
		return nil
	}
}
func Acquire(ctx context.Context, l Link, req Request, save Sink) error {
	return acquire(ctx, l, req, save, 1700*time.Millisecond)
}

// The capture and its baseline share the same pre-command status exchange.
// The air algorithm's run-in state is metadata, never a capture gate.
func AcquireObserved(ctx context.Context, l Link, req Request, save Sink, before func(Reading)) error {
	return acquireObserved(ctx, l, req, save, 1700*time.Millisecond, before)
}
func acquire(ctx context.Context, l Link, req Request, save Sink, delay time.Duration) error {
	return acquireObserved(ctx, l, req, save, delay, nil)
}
func acquireObserved(ctx context.Context, l Link, req Request, save Sink, delay time.Duration, before func(Reading)) error {
	limit := DurationMS(req.Goal)
	if !req.Source.Valid() || req.Goal < 1 || (req.Goal > hp.MaxCycles && limit == 0) || req.Tag < 0 || req.Tag > 3 {
		return errors.New("批次仅支持 1–60 轮和标记 0–3")
	}
	info, e := State(ctx, l)
	if e != nil {
		return e
	}
	if info.Max != hp.MaxCycles || info.Status != 0 || !info.Ready {
		return errors.New("请将卡片留在空气主页，等待空闲和散热结束")
	}
	if before != nil {
		before(info)
	}
	started := time.Now()
	start := command(2, byte(req.Goal), byte(req.Tag), req.Source.Session)
	timeout := 55000 + req.Goal*21560
	if limit > 0 {
		if !info.Timed {
			return errors.New("定时双存需要固件 3.0.12 或更高版本，请升级或选择按轮数采集")
		}
		if req.Start.IsZero() || req.Role > 3 || (req.Role == 1 || req.Role == 2) != (req.Tag > 0) || req.Goal == ShortCheck && req.Role != 0 {
			return errors.New("试采仅支持未标记")
		}
		timeout = 55000 + int(limit)
		copy(start[8:], "T01")
		if req.Version == "3.0.13" || req.Version == "4.0.0" || req.Version == "4.0.1" || req.Version == "4.0.2" {
			start[168] = 13
		}
		start[11] = req.Role
		le.PutUint32(start[12:], req.Source.Board)
		le.PutUint32(start[16:], req.Source.Sensor)
		copy(start[20:], req.Start.UTC().Format("2006-01-02T15:04:05.000Z"))
		for i, s := range req.Names {
			if s == "" || len(s) > 30 || !utf8.ValidString(s) || bytes.IndexByte([]byte(s), 0) >= 0 {
				return errors.New("标签名无效")
			}
			copy(start[44+31*i:], s)
		}
	}
	ctx, cancel := context.WithDeadline(ctx, started.Add(time.Duration(timeout)*time.Millisecond))
	defer cancel()
	done := false
	defer func() {
		if !done {
			end, stop := context.WithTimeout(context.Background(), 2900*time.Millisecond)
			defer stop()
			// Scoped by the random session number. Lost USB also expires on the device.
			_, _ = l.Exchange(end, command(4, 0, 0, req.Source.Session))
		}
	}()
	f, e := l.Exchange(ctx, start)
	if e != nil {
		return e
	}
	first, e := read(f)
	if e != nil {
		return e
	}
	if first.Status != 0 {
		return errors.New("卡片忙，未启动新批次")
	}
	var last Progress
	var seq uint16
	readRetries := 0
	begun := false
	for order := 1; order <= req.Goal; {
		if order > last.Complete {
			if e = pause(ctx, delay); e != nil {
				return e
			}
		}
		a, e := fetch(ctx, l, req, order, 0, &readRetries)
		if errors.Is(e, pending) && !begun && time.Since(started) < 11*time.Second {
			continue
		}
		if e != nil {
			return e
		}
		if !begun {
			if a.Ticket != first.Ticket+1 {
				return errors.New("未进入所请求的新批次")
			}
			last.Ticket = a.Ticket
			begun = true
		}
		if a.Ticket != last.Ticket || !forward(last, a.Progress) {
			return errors.New("批次已切换或计数倒退")
		}
		if a.index == 0 {
			if limit > 0 && a.State == 12 && a.Complete == order-1 && order > 1 && a.HasReasons && int(seq)-a.Complete <= a.Rejected {
				a.Accepted = order - 1
				if err := save(a.Progress, nil); err != nil {
					return err
				}
				done = true
				return nil
			}
			if a.State > 1 {
				return fmt.Errorf("采集提前结束 · %s", States[a.State])
			}
			last = a.Progress
			last.Accepted = order - 1
			if e = save(last, nil); e != nil {
				return e
			}
			continue
		}
		b, e := fetch(ctx, l, req, order, 1, &readRetries)
		if e != nil {
			return e
		}
		c, e := merge(a, b, req)
		if e != nil {
			return e
		}
		if c.Seq <= seq || int(c.Seq) < order || int(c.Seq)-order > b.Rejected {
			return errors.New("重复或倒序周期")
		}
		seq = c.Seq
		last = b.Progress
		last.Accepted = order
		if order == req.Goal && (limit > 0 || b.State != 12 || b.Complete != req.Goal) {
			return errors.New("最后一轮未获板端完成确认")
		}
		if e = save(last, &c); e != nil {
			return e
		}
		order++
	}
	done = true
	return nil
}

// Scan asks the card for one bounded on-device classification. Only the
// response for this ticket can be recorded. It does not change the TF model.
func Scan(ctx context.Context, l Link, observe func(Reading)) (Reading, error) {
	r, e := State(ctx, l)
	if e != nil {
		return Reading{}, e
	}
	if !r.Ready || r.Status != 0 {
		return Reading{}, errors.New("设备忙，请先回空气主页，等待散热结束")
	}
	q, e := l.Exchange(ctx, command(1, 0, 0, 0))
	if e != nil {
		return Reading{}, e
	}
	before, e := read(q)
	if e != nil {
		return Reading{}, e
	}
	if before.Status != 0 {
		return Reading{}, errors.New("设备拒绝识别")
	}
	started := time.Now()
	ctx, cancel := context.WithTimeout(ctx, 165*time.Second)
	defer cancel()
	for {
		if e = pause(ctx, 1900*time.Millisecond); e != nil {
			return Reading{}, e
		}
		v, e := State(ctx, l)
		if e != nil {
			return Reading{}, e
		}
		if v.Ticket == before.Ticket && time.Since(started) < 11*time.Second {
			continue
		}
		if v.Ticket != before.Ticket+1 || v.Goal != 0 {
			return Reading{}, errors.New("本次识别未启动或被其它操作替换")
		}
		observe(v)
		if v.State >= 2 {
			return v, nil
		}
	}
}
