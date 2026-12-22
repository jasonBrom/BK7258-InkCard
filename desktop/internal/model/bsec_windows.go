//go:build windows && amd64

package model

import (
	"bytes"
	"errors"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"runtime"
	"syscall"
	"unsafe"

	"golang.org/x/sys/windows"
	"inkcard.local/studio/internal/hp"
)

// This is the original Windows x64 Sel_IAQ 3.3.0.1 DLL. The program neither
// bundles nor downloads it. Never load unrecognized DLLs from a model folder.
const DLLHash = "89df8dbdbf3ffc27d44f3b8fddb25bf273aba40e03b861dcdf659a9a0ffb04cc"

type sensorSettings struct {
	Next                                                        int64
	Flags                                                       uint32
	Temp, Duration                                              uint16
	Profile, Multiplier                                         [10]uint16
	Length, Gas, Pressure, Temperature, Humidity, Trigger, Mode byte
}
type requested struct {
	Rate float32
	ID   byte
}
type ioValue struct {
	NS                      int64
	Value                   float32
	Dimension, ID, Accuracy byte
}
type api struct {
	dll                                                       windows.Handle
	size, init, getVersion, config, subscribe, control, steps uintptr
}
type engine struct {
	lib  *api
	mem  [512]uint64
	work [4096]byte
	cfg  sensorSettings
}

func openLib(path string) (*api, error) {
	if !filepath.IsAbs(path) {
		return nil, errors.New("需选择官方 BSECLibrary64.dll")
	}
	f, e := os.Open(path)
	if e != nil {
		return nil, errors.New("无法打开博世 x64 库")
	}
	defer f.Close()
	info, e := f.Stat()
	if e != nil || !info.Mode().IsRegular() || info.Size() > 8<<20 {
		return nil, errors.New("库文件无效")
	}
	b := make([]byte, info.Size())
	n, e := f.Read(b)
	if e != nil || int64(n) != info.Size() || hp.Digest(b) != DLLHash {
		return nil, errors.New("请选择原厂 Sel_IAQ 3.3.0.1 的 x64 DLL，文件摘要不匹配")
	}
	d, e := windows.LoadLibraryEx(path, 0, windows.LOAD_LIBRARY_SEARCH_SYSTEM32)
	if e != nil {
		return nil, errors.New("无法加载 BSEC。请检查 Windows x64 的 Microsoft VC++ 运行库")
	}
	a := &api{dll: d}
	for k, p := range map[string]*uintptr{"get_instance_size": &a.size, "init": &a.init, "get_version": &a.getVersion, "set_configuration": &a.config, "update_subscription": &a.subscribe, "sensor_control": &a.control, "do_steps": &a.steps} {
		*p, e = windows.GetProcAddress(d, "bsec_"+k)
		if e != nil {
			windows.FreeLibrary(d)
			return nil, errors.New("BSEC 接口不完整")
		}
	}
	return a, nil
}
func (a *api) close() { windows.FreeLibrary(a.dll) }
func (a *api) setup(blob []byte, classes int) (*engine, error) {
	if classes < 2 || classes > 4 || len(blob) != DataSize {
		return nil, errors.New("需要 2–4 类 HP-354 分类配置")
	}
	if unsafe.Sizeof(sensorSettings{}) != 64 || unsafe.Sizeof(ioValue{}) != 16 || unsafe.Sizeof(requested{}) != 8 {
		return nil, errors.New("BSEC ABI 不匹配")
	}
	n, _, _ := syscall.SyscallN(a.size)
	if n == 0 || n > 4096 {
		return nil, errors.New("BSEC 实例大小与卡片不兼容")
	}
	t := &engine{lib: a}
	rc, _, _ := syscall.SyscallN(a.init, uintptr(unsafe.Pointer(&t.mem[0])))
	if int32(rc) != 0 {
		return nil, fmt.Errorf("BSEC 初始化失败 %d", int32(rc))
	}
	var ver [4]byte
	rc, _, _ = syscall.SyscallN(a.getVersion, uintptr(unsafe.Pointer(&t.mem[0])), uintptr(unsafe.Pointer(&ver[0])))
	if int32(rc) != 0 || ver != [4]byte{3, 3, 0, 1} {
		return nil, errors.New("BSEC 版本不匹配")
	}
	rc, _, _ = syscall.SyscallN(a.config, uintptr(unsafe.Pointer(&t.mem[0])), uintptr(unsafe.Pointer(&blob[0])), uintptr(len(blob)), uintptr(unsafe.Pointer(&t.work[0])), uintptr(len(t.work)))
	runtime.KeepAlive(blob)
	if int32(rc) != 0 {
		return nil, fmt.Errorf("博世库拒绝配置，代码 %d", int32(rc))
	}
	var req [4]requested
	for i := 0; i < classes; i++ {
		req[i] = requested{0.055556, byte(22 + i)}
	}
	var need [8]requested
	count := byte(8)
	rc, _, _ = syscall.SyscallN(a.subscribe, uintptr(unsafe.Pointer(&t.mem[0])), uintptr(unsafe.Pointer(&req[0])), uintptr(classes), uintptr(unsafe.Pointer(&need[0])), uintptr(unsafe.Pointer(&count)))
	if int32(rc) != 0 {
		return nil, fmt.Errorf("分类通道订阅失败，代码 %d", int32(rc))
	}
	if e := t.advance(1000000); e != nil {
		return nil, e
	}
	return t, nil
}
func (t *engine) advance(ns int64) error {
	rc, _, _ := syscall.SyscallN(t.lib.control, uintptr(unsafe.Pointer(&t.mem[0])), uintptr(ns), uintptr(unsafe.Pointer(&t.cfg)))
	v := t.cfg
	if int32(rc) < 0 {
		return fmt.Errorf("BSEC 控制调用失败 %d", int32(rc))
	}
	if v.Mode != 2 || v.Length != 10 || v.Gas == 0 || v.Temperature != 2 || v.Pressure != 5 || v.Humidity != 1 || v.Next <= ns || v.Next-ns > 140000000 {
		return fmt.Errorf("配置与卡片连续扫描不一致 (mode %d, profile %d, dt %d)", v.Mode, v.Length, v.Next-ns)
	}
	for i, k := range hp.Vector {
		if int(v.Profile[i]) != k[0] || int(v.Multiplier[i]) != k[1] {
			return fmt.Errorf("与 HP-354 第 %d 步不一致", i+1)
		}
	}
	return nil
}

type Vote struct {
	Seq                  int
	Score                [4]int
	Calibrated, Eligible bool
	Best                 int
	Code                 int
}
type Result struct {
	Predicted int // zero-based channel, -1 = no confirmed answer
	Votes     []Vote
	Reason    string
}

func (t *engine) feed(p hp.Point, index, classes int, ns int64) (Vote, error) {
	// Advance BSEC's scan clock from the documented next_call field. Historical
	// data contain only the gas endpoints, not the discarded intermediate FIFO rows.
	for t.cfg.Next <= ns {
		if e := t.advance(t.cfg.Next); e != nil {
			return Vote{}, e
		}
	}
	ids := [6]byte{14, 3, 2, 1, 4, 24}
	v := [6]float32{0, float32(p.CentiC) * .01, float32(p.CentiRH) * .01, float32(p.Pa), float32(p.Ohms), float32(index)}
	var in [6]ioValue
	var out [24]ioValue
	n := 0
	for i, id := range ids {
		if t.cfg.Flags&(1<<(id-1)) != 0 {
			in[n] = ioValue{NS: ns, Value: v[i], ID: id}
			n++
		}
	}
	if n == 0 {
		return Vote{}, errors.New("没有被订阅的测量输入")
	}
	count := byte(len(out))
	rc, _, _ := syscall.SyscallN(t.lib.steps, uintptr(unsafe.Pointer(&t.mem[0])), uintptr(unsafe.Pointer(&in[0])), uintptr(n), uintptr(unsafe.Pointer(&out[0])), uintptr(unsafe.Pointer(&count)))
	if int32(rc) < 0 || int(count) > len(out) {
		return Vote{}, fmt.Errorf("回放失败，BSEC 返回 %d", int32(rc))
	}
	z := Vote{Code: int(int32(rc))}
	mask, sum := 0, 0
	for _, s := range out[:count] {
		k := int(s.ID) - 22
		if k < 0 || k >= classes || s.Accuracy != 3 || math.IsNaN(float64(s.Value)) || s.Value < 0 || s.Value > 1 || mask&(1<<k) != 0 {
			continue
		}
		mask |= 1 << k
		z.Score[k] = int(s.Value*1000 + .5)
		sum += z.Score[k]
		if z.Score[k] > z.Score[z.Best] {
			z.Best = k
		}
	}
	z.Calibrated = z.Code == 0 && mask == (1<<classes)-1 && sum >= 995 && sum <= 1005
	z.Eligible = z.Calibrated && z.Score[z.Best] >= 750
	return z, nil
}

// Mirror odor_window.h for the explicitly selected 3.0.13 profile.
// Missing sweeps are never interpolated by this independent replay.
func stableEndpoints(a, b hp.Cycle) bool {
	for i, p := range a.P {
		x, y := uint64(p.Ohms), uint64(b.P[i].Ohms)
		if x == 0 || y == 0 || x*10 > y*11 || y*10 > x*11 {
			return false
		}
	}
	return true
}

func conditionVote(cs []hp.Cycle, j, last int, v *Vote) int {
	c := cs[j]
	ms := int64(uint32(c.P[9].MS-cs[0].P[0].MS)) + 700
	if c.Seq <= 6 || j < 3 || ms < 65000 || ms > 138000 {
		v.Eligible = false
		return -1
	}
	if last >= 0 && !stableEndpoints(cs[j-1], c) {
		return -1
	}
	return last
}
func (a *api) run(blob []byte, n int, cs []hp.Cycle, conditioned bool) (Result, error) {
	r := Result{Predicted: -1, Reason: "连续有效投票不足"}
	if len(cs) == 0 {
		return r, errors.New("没有回放数据")
	}
	eng, e := a.setup(blob, n)
	if e != nil {
		return r, e
	}
	last := -1
	limit := 5
	if conditioned {
		limit = 16
	}
	for j, c := range cs[:min(len(cs), limit)] {
		if e := c.Check(); e != nil {
			return r, e
		}
		if j > 0 && hp.Boundary(cs[j-1], c) != "" {
			r.Reason = "采集中断"
			break
		}
		for i, p := range c.P {
			ns := (int64(uint32(p.MS-cs[0].P[0].MS)) + 701) * 1000000
			v, e := eng.feed(p, i, n, ns)
			if e != nil {
				return r, e
			}
			if i != 9 {
				continue
			}
			v.Seq = int(c.Seq)
			if conditioned {
				last = conditionVote(cs, j, last, &v)
			}
			r.Votes = append(r.Votes, v)
			if !v.Eligible {
				last = -1
				continue
			}
			if last == v.Best {
				r.Predicted = last
				r.Reason = "连续两次同类"
				return r, nil
			}
			last = v.Best
		}
	}
	return r, nil
}

type Job struct {
	Conditioned bool
	DLL         string
	Blob        []byte
	Classes     int
	Samples     [][]hp.Cycle
}
type Report struct {
	Conditioned bool
	Version     string
	Runs        []Result
	Error       string
}

func Evaluate(j Job) (rep Report) {
	if len(j.Blob) != DataSize || !bytes.Equal(j.Blob[:4], []byte{1, 0, 3, 3}) {
		rep.Error = "要求 BSEC 3.3.0.1 原始配置"
		return
	}
	lib, e := openLib(j.DLL)
	if e != nil {
		rep.Error = e.Error()
		return
	}
	defer lib.close()
	if _, e = lib.setup(j.Blob, j.Classes); e != nil {
		rep.Error = e.Error()
		return
	}
	rep.Version = "3.3.0.1"
	rep.Conditioned = j.Conditioned
	for _, s := range j.Samples {
		r, e := lib.run(j.Blob, j.Classes, s, j.Conditioned)
		if e != nil {
			rep.Error = e.Error()
			return
		}
		rep.Runs = append(rep.Runs, r)
	}
	return
}
