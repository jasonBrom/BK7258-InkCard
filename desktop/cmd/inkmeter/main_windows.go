//go:build windows

// InkMeter samples locally and sends one snapshot at a time over paired BLE.
package main

import (
	"context"
	"encoding/binary"
	"errors"
	"flag"
	"fmt"
	"math"
	"os"
	"os/signal"
	"path/filepath"
	"time"

	"inkcard.local/studio/internal/device"
)

type metrics struct {
	cpu, gpu, cpuT, gpuT, disk float64
	used, total                uint32
	read, write, rx, tx        float64
}

func gauge(v, max float64) uint16 {
	if !(v >= 0 && v <= max) {
		return 0xffff
	}
	return uint16(math.Round(v * 10))
}
func rate(v float64) uint32 {
	if !(v >= 0 && v/1024 < 0xfffffffe) {
		return 0xffffffff
	}
	return uint32(math.Round(v / 1024))
}

var le = binary.LittleEndian

func (m metrics) frame(seq uint32) (device.Frame, error) {
	q := device.Frame{'D', 15, 1}
	if m.total == 0 || m.used > m.total || m.total > 64<<20 || gauge(m.cpu, 100) == 65535 {
		return device.Frame{}, errors.New("无法读取处理器或内存数据")
	}
	le.PutUint32(q[4:], seq)
	for i, x := range []uint16{gauge(m.cpu, 100), gauge(100*float64(m.used)/float64(m.total), 100), gauge(m.gpu, 100),
		gauge(m.cpuT, 150), gauge(m.gpuT, 150), gauge(m.disk, 100)} {
		le.PutUint16(q[8+2*i:], x)
	}
	for i, x := range []uint32{m.used, m.total, rate(m.read), rate(m.write), rate(m.rx), rate(m.tx)} {
		le.PutUint32(q[20+4*i:], x)
	}
	copy(q[44:], "PC01")
	return q, nil
}
func summary(q device.Frame) string {
	val := func(i int) string {
		x := le.Uint16(q[8+i*2:])
		if x == 65535 {
			return "--"
		}
		return fmt.Sprintf("%.1f", float64(x)/10)
	}
	speed := func(i int) string {
		x := le.Uint32(q[20+i*4:])
		if x == 0xffffffff {
			return "--"
		}
		return fmt.Sprint(x)
	}
	return fmt.Sprintf("CPU %s%% %s°C | RAM %s%% | GPU %s%% %s°C | Disk %s%% R/W %s/%s | Net ↓/↑ %s/%s KiB/s", val(0), val(3), val(1), val(2), val(4), val(5), speed(2), speed(3), speed(4), speed(5))
}

type link interface {
	Exchange(context.Context, device.Frame) (device.Frame, error)
}

func ready(ctx context.Context, h link) error {
	a, e := h.Exchange(ctx, device.Frame{'D', 0})
	if e != nil {
		return e
	}
	if a[0] != 'D' || a[1] != 0 || a[2] != 0 || a[3] != 1 {
		return errors.New("读取卡片状态失败")
	}
	if le.Uint32(a[4:]) < 0x04000e {
		return errors.New("请先升级卡片到 4.0.14 或更新版本")
	}
	if a[64] != 7 || a[65] != 42 {
		return errors.New("请先在卡片打开「功能 → 电脑副屏」")
	}
	return nil
}
func send(ctx context.Context, h link, q device.Frame) (bool, error) {
	a, e := h.Exchange(ctx, q)
	if e != nil {
		return false, e
	}
	if a[0] != 'D' || a[2] != 15 || a[3] != 1 {
		return false, errors.New("副屏应答无效")
	}
	switch a[1] {
	case 0:
		if le.Uint32(a[4:]) != le.Uint32(q[4:]) {
			return false, errors.New("应答序号不一致")
		}
		return true, nil
	case 1:
		return false, nil // Skip, never queue old data.
	case 9:
		return false, errors.New("卡片已离开电脑副屏")
	case 15:
		return false, errors.New("另一台电脑正在使用副屏")
	default:
		return false, fmt.Errorf("卡片未接收数据，错误 %d", a[1])
	}
}

// Prefer an explicit slot from the last InkMeter pairing. A developer
// controller is used only when there is no desktop pairing identity.
func slotFile() string {
	dir, err := os.UserConfigDir()
	if err != nil {
		return ""
	}
	return filepath.Join(dir, "InkCard", "meter-slot")
}
func defaultSlot() int {
	file := slotFile()
	if file != "" {
		if _, err := os.Stat(filepath.Join(filepath.Dir(file), "controller.dpapi")); err == nil {
			if b, e := os.ReadFile(file); e == nil && len(b) == 1 && b[0] >= '0' && b[0] <= '3' {
				return int(b[0] - '0')
			}
			return 0
		}
	}
	if dir, e := os.UserHomeDir(); e == nil {
		if _, e := os.Stat(filepath.Join(dir, ".inkcard_music", "controller.pem")); e == nil {
			return 4
		}
	}
	return 0
}
func run(ctx context.Context) error {
	slot := flag.Int("slot", defaultSlot(), "配对槽位 0–3，原开发控制器为 4")
	period := flag.Duration("interval", 2*time.Second, "刷新间隔，2s 至 5s")
	preview := flag.Bool("preview", false, "只在本机预览，不连接蓝牙")
	count := flag.Uint("count", 0, "采样次数，默认持续到 Ctrl+C")
	lite := flag.Bool("lite", false, "不加载 NVIDIA 管理库，改用系统显卡计数器")
	lhm := flag.Bool("lhm", false, "可选，从本机 LibreHardwareMonitor 8085 读取 CPU/GPU 温度")
	pair := flag.Bool("pair", false, "在卡片的「设置 → 设备管理」确认配对，然后退出")
	flag.Parse()
	if *period < 2*time.Second || *period > 5*time.Second || *slot < 0 || *slot > 4 || flag.NArg() != 0 || (*pair && *preview) {
		return errors.New("参数错误，请用 --help 查看")
	}
	var h *device.Hub
	if !*preview {
		if *pair {
			fmt.Println("请打开卡片「设置 → 设备管理」，根据屏幕提示确认配对。")
		} else {
			fmt.Println("请打开卡片「功能 → 电脑副屏」并断开管理客户端，正在连接蓝牙。")
		}
		var err error
		h, err = device.OpenHub(ctx, "bluetooth", "", *slot, *pair, func(code string) { fmt.Println("请核对卡片配对码并按中键确认", code) })
		if err != nil {
			return err
		}
		defer h.Close()
		if *pair {
			if file := slotFile(); file != "" && h.Slot >= 0 && h.Slot <= 3 {
				if e := os.WriteFile(file, []byte{byte('0' + h.Slot)}, 0600); e != nil {
					fmt.Println("未保存槽位，下次请指定 --slot")
				}
			}
			fmt.Printf("配对成功。在卡片进入「功能 → 电脑副屏」后运行 InkMeter.exe --slot %d\n", h.Slot)
			return nil
		}
		if err = ready(ctx, h); err != nil {
			return err
		}
	}
	s := sampler{lite: *lite}
	if *lhm {
		s.hw = localHW()
	}
	s.start()
	defer s.close()
	fmt.Println("采样中，-- 表示无读数，Ctrl+C 结束")
	timer := time.NewTimer(time.Second)
	defer timer.Stop()
	busy := 0
	for i := uint(1); ; i++ {
		select {
		case <-ctx.Done():
			return nil
		case <-timer.C:
		}
		started := time.Now()
		m := s.sample()
		q, e := m.frame(uint32(i))
		if e != nil {
			return e
		}
		if *preview {
			fmt.Println(summary(q))
		} else {
			ok, err := send(ctx, h, q)
			if err != nil {
				return err
			}
			if !ok {
				busy++
				if busy >= 4 {
					return errors.New("卡片持续忙，请稍后重试")
				}
			} else {
				busy = 0
				if i == 1 || i%30 == 0 {
					fmt.Printf("已确认 %d   %s\n", i, summary(q))
				}
			}
		}
		if *count != 0 && i >= *count {
			return nil
		}
		left := *period - time.Since(started)
		if left < 100*time.Millisecond {
			left = *period
		}
		timer.Reset(left)
	}
}
func main() {
	ctx, cancel := signal.NotifyContext(context.Background(), os.Interrupt)
	defer cancel()
	if err := run(ctx); err != nil && ctx.Err() == nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
