//go:build windows

package main

import (
	"golang.org/x/sys/windows"
	"math"
	"strings"
	"unsafe"
)

var (
	kernel     = windows.NewLazySystemDLL("kernel32.dll")
	timesProc  = kernel.NewProc("GetSystemTimes")
	memoryProc = kernel.NewProc("GlobalMemoryStatusEx")
	pdh        = windows.NewLazySystemDLL("pdh.dll")
	openQuery  = pdh.NewProc("PdhOpenQueryW")
	addCounter = pdh.NewProc("PdhAddEnglishCounterW")
	collect    = pdh.NewProc("PdhCollectQueryData")
	getArray   = pdh.NewProc("PdhGetFormattedCounterArrayW")
	closeQuery = pdh.NewProc("PdhCloseQuery")
)

type times struct{ idle, kernel, user uint64 }

func cpuTime() (v times, ok bool) {
	r, _, _ := timesProc.Call(uintptr(unsafe.Pointer(&v.idle)), uintptr(unsafe.Pointer(&v.kernel)), uintptr(unsafe.Pointer(&v.user)))
	return v, r != 0
}
func cpuLoad(a, b times) float64 {
	if b.idle < a.idle || b.kernel < a.kernel || b.user < a.user {
		return math.NaN()
	}
	all := b.kernel - a.kernel + b.user - a.user // kernel includes idle
	idle := b.idle - a.idle
	if all == 0 || idle > all {
		return math.NaN()
	}
	return 100 * float64(all-idle) / float64(all)
}

type memStatus struct {
	size, load  uint32
	total, free uint64
	other       [5]uint64
}

func memory() (used, total uint32) {
	var m memStatus
	m.size = uint32(unsafe.Sizeof(m))
	ok, _, _ := memoryProc.Call(uintptr(unsafe.Pointer(&m)))
	if ok == 0 || m.free > m.total {
		return 0, 0
	}
	return uint32((m.total - m.free) >> 20), uint32(m.total >> 20)
}

const (
	readDisk = iota
	writeDisk
	idleDisk
	rxNet
	txNet
	gpuLoad
	counters
)

var paths = [counters]string{
	`\PhysicalDisk(_Total)\Disk Read Bytes/sec`,
	`\PhysicalDisk(_Total)\Disk Write Bytes/sec`,
	`\PhysicalDisk(_Total)\% Idle Time`,
	`\Network Interface(*)\Bytes Received/sec`,
	`\Network Interface(*)\Bytes Sent/sec`,
	`\GPU Engine(*)\Utilization Percentage`,
}

type counter struct {
	handle uintptr
	buffer []uint64
}
type item struct {
	name   *uint16
	status uint32
	_      uint32
	value  float64
}
type sampler struct {
	lite  bool
	query uintptr
	field [counters]counter
	prev  times
	have  bool
	gpu   nvml
	hw    *hwMonitor
}

func (s *sampler) start() {
	if !s.lite {
		s.gpu.init()
	}
	status, _, _ := openQuery.Call(0, 0, uintptr(unsafe.Pointer(&s.query)))
	if status == 0 {
		for i, path := range paths {
			if i == gpuLoad && s.gpu.ok {
				continue
			}
			p, _ := windows.UTF16PtrFromString(path)
			var h uintptr
			st, _, _ := addCounter.Call(s.query, uintptr(unsafe.Pointer(p)), 0, uintptr(unsafe.Pointer(&h)))
			if st == 0 {
				s.field[i].handle = h
			}
		}
		collect.Call(s.query)
	}
	s.prev, s.have = cpuTime()
}
func (s *sampler) close() {
	if s.query != 0 {
		closeQuery.Call(s.query)
	}
	s.gpu.close()
	if s.hw != nil {
		s.hw.client.CloseIdleConnections()
	}
}
func (c *counter) rows() []item {
	if c.handle == 0 {
		return nil
	}
	// Wildcards can grow while the sample is being formatted. Retain a
	// bounded, aligned scratch buffer per counter instead of spawning tools.
	for attempt := 0; attempt < 3; attempt++ {
		size := uint32(len(c.buffer) * 8)
		var n uint32
		rc, _, _ := getArray.Call(c.handle, 0x8200, uintptr(unsafe.Pointer(&size)), uintptr(unsafe.Pointer(&n)), uintptr(unsafe.Pointer(unsafe.SliceData(c.buffer))))
		if uint32(rc) == 0x800007d2 && size > 0 && size <= 4<<20 {
			c.buffer = make([]uint64, (size+7)/8+32)
			continue
		}
		if rc != 0 || n == 0 || uint64(n)*uint64(unsafe.Sizeof(item{})) > uint64(len(c.buffer))*8 {
			return nil
		}
		return unsafe.Slice((*item)(unsafe.Pointer(&c.buffer[0])), n)
	}
	return nil
}
func engine(name string) string {
	i := strings.Index(name, "luid_")
	if i < 0 {
		return ""
	}
	key := name[i:]
	j := strings.Index(key, "_engtype_")
	if j < 1 || !strings.Contains(key[:j], "_eng_") {
		return ""
	}
	return key[:j]
}
func aggregate(rows []item, gpu bool) float64 {
	v := math.NaN()
	var totals map[string]float64
	if gpu {
		totals = make(map[string]float64)
	}
	for _, r := range rows {
		if r.status > 1 || r.value < 0 || math.IsNaN(r.value) || math.IsInf(r.value, 0) {
			continue
		}
		if gpu {
			k := engine(windows.UTF16PtrToString(r.name))
			if k == "" {
				continue
			}
			totals[k] += r.value
			if math.IsNaN(v) || totals[k] > v {
				v = totals[k]
			}
		} else {
			if math.IsNaN(v) {
				v = 0
			}
			v += r.value
		}
	}
	return v
}
func (s *sampler) sample() (m metrics) {
	m.cpu, m.gpu, m.cpuT, m.gpuT = math.NaN(), math.NaN(), math.NaN(), math.NaN()
	now, ok := cpuTime()
	if ok && s.have {
		m.cpu = cpuLoad(s.prev, now)
	}
	s.prev, s.have = now, ok
	m.used, m.total = memory()
	var v [counters]float64
	for i := range v {
		v[i] = math.NaN()
	}
	if s.query != 0 {
		if st, _, _ := collect.Call(s.query); st == 0 {
			for i := range v {
				v[i] = aggregate(s.field[i].rows(), i == gpuLoad)
			}
		}
	}
	m.read, m.write, m.rx, m.tx = v[readDisk], v[writeDisk], v[rxNet], v[txNet]
	m.disk = 100 - math.Min(100, v[idleDisk])
	m.gpu = math.Min(100, v[gpuLoad])
	if s.gpu.ok {
		m.gpu, m.gpuT = s.gpu.read()
	}
	if s.hw != nil {
		cpu, gpu := s.hw.read()
		m.cpuT = cpu
		if math.IsNaN(m.gpuT) {
			m.gpuT = gpu
		}
	}
	return
}

// NVIDIA driver supplied in System32 only. No driver installs or admin rights.
type nvml struct {
	shutdown, util, temp *windows.LazyProc
	handle               uintptr
	ok                   bool
}

func (n *nvml) init() {
	lib := windows.NewLazySystemDLL("nvml.dll")
	init := lib.NewProc("nvmlInit_v2")
	find := lib.NewProc("nvmlDeviceGetHandleByIndex_v2")
	n.shutdown = lib.NewProc("nvmlShutdown")
	n.util = lib.NewProc("nvmlDeviceGetUtilizationRates")
	n.temp = lib.NewProc("nvmlDeviceGetTemperature")
	for _, p := range []*windows.LazyProc{init, find, n.shutdown, n.util, n.temp} {
		if p.Find() != nil {
			return
		}
	}
	if r, _, _ := init.Call(); r != 0 {
		return
	}
	if r, _, _ := find.Call(0, uintptr(unsafe.Pointer(&n.handle))); r != 0 || n.handle == 0 {
		n.shutdown.Call()
		return
	}
	n.ok = true
	if x, _ := n.read(); math.IsNaN(x) {
		n.close()
	}
}
func (n *nvml) close() {
	if n.ok {
		n.shutdown.Call()
		n.ok = false
	}
}
func (n *nvml) read() (float64, float64) {
	var pct [2]uint32
	var c uint32
	a, b := math.NaN(), math.NaN()
	if r, _, _ := n.util.Call(n.handle, uintptr(unsafe.Pointer(&pct))); r == 0 && pct[0] <= 100 {
		a = float64(pct[0])
	}
	if r, _, _ := n.temp.Call(n.handle, 0, uintptr(unsafe.Pointer(&c))); r == 0 && c <= 150 {
		b = float64(c)
	}
	return a, b
}
