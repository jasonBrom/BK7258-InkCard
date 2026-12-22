package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"

	"github.com/egoist/mygo"
	"golang.org/x/sys/windows"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
	"inkcard.local/studio/internal/model"
)

type Written struct {
	Path, Backup, ID string
	When             time.Time
}

func confirmDrive(ctx context.Context, root, name string, model lab.Classifier, trial bool) (bool, error) {
	status := "本地验证达到设定目标"
	if trial {
		status = "工程试用，实际识别准确性未验证"
	}
	r, e := mygo.Dialog.Message(mygo.MessageOptions{Title: "确认写入 TF 卡", Parent: mygo.CallerWindow(ctx), Type: mygo.MessageWarning,
		Message: "将模型 " + model.ModelID + " 写入 " + filepath.Join(root, name),
		Detail:  status + "\n通道顺序  " + strings.Join(model.Channels, "  /  ") + "\n旧模型会先备份。请确认这是目标卡片的可移动 FAT32 盘，写入期间不要拔出。",
		Buttons: []string{"取消", "确认写入"}, DefaultButton: 0, CancelButton: 0})
	return r.Button == 1, e
}
func driveInfo(path string) (uint32, error) {
	root := filepath.VolumeName(path) + `\`
	if len(root) != 3 || !strings.EqualFold(filepath.Clean(path), root) {
		return 0, errors.New("请选择读卡器中 TF 卡的盘符根目录")
	}
	p, e := windows.UTF16PtrFromString(root)
	if e != nil || windows.GetDriveType(p) != windows.DRIVE_REMOVABLE {
		return 0, errors.New("仅支持已核对的可移动 TF 卡。其他读卡器请用另存模型")
	}
	var typ [40]uint16
	var id uint32
	if windows.GetVolumeInformation(p, nil, 0, &id, nil, nil, &typ[0], uint32(len(typ))) != nil || windows.UTF16ToString(typ[:]) != "FAT32" {
		return 0, errors.New("目标卡需要 FAT32，客户端不会格式化磁盘")
	}
	return id, nil
}
func installAt(root, name string, b []byte) (Written, error) {
	var z Written
	if name == "GASMODEL.BIN" && len(b) == model.LocalSize {
		if _, e := model.UnpackLocal(b); e != nil {
			return z, e
		}
	} else if name == "BOSCH.BIN" || name == "GASMODEL.BIN" {
		m, e := model.Parse(name, b)
		if e != nil || m.ID == "" || m.Example {
			return z, errors.New("无效或非自训模型")
		}
	} else {
		return z, errors.New("不支持的模型名称")
	}
	final := filepath.Join(root, name)
	if name == "BOSCH.BIN" {
		if _, e := os.Lstat(filepath.Join(root, "GASMODEL.BIN")); e == nil {
			return z, errors.New("已有优先模型 GASMODEL.BIN，请改选新版卡片模式，避免旧文件被遮蔽")
		}
	}
	nonce := fmt.Sprintf("S%07X", lab.Nonce()&0xfffffff)
	tmp := filepath.Join(root, nonce+".TMP")
	bak := filepath.Join(root, nonce+".BAK")
	if _, e := os.Lstat(bak); !os.IsNotExist(e) {
		return z, errors.New("备份名称冲突，请重新选择")
	}
	if e := lab.WriteNew(tmp, b); e != nil {
		return z, e
	}
	defer os.Remove(tmp)
	moved := false
	if stat, e := os.Lstat(final); e == nil {
		if !stat.Mode().IsRegular() || stat.Size() > model.MaxInput {
			return z, errors.New("已有对象不是常规模型，已取消")
		}
		old, e := lab.ReadFile(final, model.MaxInput)
		if e != nil {
			return z, e
		}
		if hp.Digest(old) == hp.Digest(b) {
			return Written{Path: final, When: time.Now().UTC()}, nil
		}
		if e = os.Rename(final, bak); e != nil {
			return z, e
		}
		moved = true
		z.Backup = bak
		if !lab.EqualFile(bak, old) {
			_ = os.Rename(bak, final)
			return z, errors.New("旧模型备份校验异常")
		}
	} else if !os.IsNotExist(e) {
		return z, e
	}
	e := os.Rename(tmp, final)
	if e == nil && !lab.EqualFile(final, b) {
		e = errors.New("目标卡回读失败")
		if x := os.Rename(final, tmp); x != nil {
			return z, fmt.Errorf("目标卡回读失败，原件备份位于 %s", z.Backup)
		}
	}
	if e != nil {
		if moved {
			if x := os.Rename(bak, final); x != nil {
				return z, fmt.Errorf("写入异常，请检查原件备份 %s", bak)
			}
		}
		return z, e
	}
	z.Path = final
	z.When = time.Now().UTC()
	return z, nil
}
func (d *Desktop) deployment(ctx context.Context, op string, q Request) (any, error) {
	m, b, e := d.db.Model(q.ID)
	if e != nil {
		return nil, e
	}
	if !q.Confirm {
		return nil, errors.New("请确认目标版本和模型")
	}
	if e = d.db.CheckSource(m); e != nil {
		return nil, e
	}
	v := d.db.LastCheck(q.ID)
	trial := v == nil || !v.Eligible || v.Model.SHA256 != m.SHA256
	if trial && !q.Trial {
		return nil, errors.New("验证尚未达标。仅可明确选择工程试用，不能标为通过")
	}
	name := "GASMODEL.BIN"
	if q.Mode == "legacy" {
		if m.Kind != "ICM3" {
			return nil, errors.New("3.0.5 只支持博世 ICM3 模型")
		}
		name = "BOSCH.BIN"
	}
	if op == "modelFile" {
		return save(ctx, name, b)
	}
	if op == "upload" {
		return d.transfer(ctx, m, b, q)
	}
	if op != "drive" {
		return nil, errors.New("操作未支持")
	}
	paths, e := mygo.Dialog.Open(mygo.OpenDialogOptions{Title: "选择装有本机 TF 卡的 FAT32 盘符根目录", Parent: mygo.CallerWindow(ctx), Directory: true})
	if e != nil || len(paths) != 1 {
		return nil, e
	}
	root := paths[0]
	vol, e := driveInfo(root)
	if e != nil {
		return nil, e
	}
	ok, e := confirmDrive(ctx, root, name, m, trial)
	if e != nil || !ok {
		return nil, e
	}
	again, e := driveInfo(root)
	if e != nil || again != vol {
		return nil, errors.New("目标卡已更换，已取消")
	}
	z, e := installAt(root, name, b)
	if e != nil {
		return nil, e
	}
	z.ID = m.ModelID
	return z, nil
}

func (d *Desktop) transfer(ctx context.Context, m lab.Classifier, b []byte, q Request) (any, error) {
	if d.usb == nil {
		return nil, errors.New("请先连接卡片")
	}
	if q.Mode == "legacy" {
		return nil, errors.New("3.0.5 请使用读卡器")
	}
	r, e := mygo.Dialog.Message(mygo.MessageOptions{Title: "USB 传输到卡片", Parent: mygo.CallerWindow(ctx), Type: mygo.MessageWarning,
		Message: "写入卡片 TF 的 GASMODEL.BIN", Detail: "这将启用 " + m.ModelID + " · " + strings.Join(m.Channels, " / ") + "。卡上旧的 GASMODEL.BIN 会备份。请勿中途断电。",
		Buttons: []string{"取消", "确认写入"}, DefaultButton: 0, CancelButton: 0})
	if e != nil || r.Button != 1 {
		return nil, e
	}
	limit, cancel := context.WithTimeout(context.Background(), 55*time.Second)
	defer cancel()
	d.change(func(l *Live) {
		l.Mode = "upload"
		l.Busy = true
		l.Started = time.Now()
		l.Message = "准备模型传输"
		l.Problem = ""
	})
	defer d.change(func(l *Live) { l.Busy = false })
	e = device.Upload(limit, d.usb, lab.Nonce(), b, func(n, total int) {
		d.change(func(l *Live) { l.Message = fmt.Sprintf("卡片已接收 %d / %d B", n, total) })
	})
	if e != nil {
		d.change(func(l *Live) { l.Problem = e.Error() })
		return nil, e
	}
	d.change(func(l *Live) { l.Message = "TF 回读通过 · " + m.ModelID })
	return Written{Path: "TF / GASMODEL.BIN", ID: m.ModelID, When: time.Now().UTC()}, nil
}
