//go:build windows && amd64

package main

import (
	"bytes"
	"context"
	"embed"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"log"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/egoist/mygo"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
	"inkcard.local/studio/internal/model"
)

// Embed the public entry points, not the build helper files next to them.
//
//go:embed frontend/index.html frontend/meter.html frontend/logo.png frontend/mark.svg frontend/MiSans-Agreement.pdf frontend/WEB_LICENSES.txt
//go:embed frontend/assets frontend/lab
var frontend embed.FS

const Version = "4.0.12"

// Reset only the system idle timer on each fresh capture receipt. Deliberately
// omit ES_CONTINUOUS and ES_DISPLAY_REQUIRED. No persistent power-policy change.
var captureActivity = syscall.NewLazyDLL("kernel32.dll").NewProc("SetThreadExecutionState")

const aiHash = "602bed70ff5ab16826c52ab467d5ce84237c8a45371d7406575afb31bedea428"

func worker() {
	var j model.Job
	if json.NewDecoder(io.LimitReader(os.Stdin, 32<<20)).Decode(&j) != nil {
		os.Exit(2)
	}
	rep := model.Evaluate(j)
	if json.NewEncoder(os.Stdout).Encode(rep) != nil {
		os.Exit(3)
	}
}
func execute(dll string, blob []byte, n int, samples [][]hp.Cycle, conditioned ...bool) (model.Report, error) {
	var rep model.Report
	if dll == "" {
		return rep, errors.New("请先选择博世官方 Windows x64 库")
	}
	data, e := json.Marshal(model.Job{DLL: dll, Blob: blob, Classes: n, Samples: samples, Conditioned: len(conditioned) > 0 && conditioned[0]})
	if e != nil {
		return rep, e
	}
	exe, e := os.Executable()
	if e != nil {
		return rep, e
	}
	ctx, end := context.WithTimeout(context.Background(), 30*time.Second)
	defer end()
	cmd := exec.CommandContext(ctx, exe, "--local-bsec")
	cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	cmd.Stdin = bytes.NewReader(data)
	b, e := cmd.Output()
	if e != nil || json.Unmarshal(b, &rep) != nil {
		return rep, errors.New("隔离的 BSEC 进程未返回完整报告，原文件已保留")
	}
	return rep, nil
}

type Preferences struct{ DLL, AI string }
type Live struct {
	Port                         string
	Connected, Busy              bool
	Mode, Message, Problem, Last string
	Air                          device.Reading
	Extra                        device.Extension
	Trace                        device.ScanTrace
	Recovery                     device.Recovery
	QueryRetries                 int
	HasAir                       bool
	Updated                      time.Time
	Started                      time.Time
	P                            device.Progress
	Goal                         int
	Rows                         []hp.Cycle
	Rev                          int
}
type Desktop struct {
	manager    *Bridge
	mu         sync.Mutex
	airSamples airWindow
	liveMu     sync.Mutex
	live       Live
	db         *lab.Store
	prefs      Preferences
	usb        *device.USB
	stop       context.CancelFunc
	task       chan struct{}
	demo       bool
}

func knownTools(exe string) Preferences {
	var opt Preferences
	for i := 0; i < 4; i++ {
		exe = filepath.Dir(exe)
		b := filepath.Join(exe, "work", "tech", "vendor")
		d := filepath.Join(b, "bsec331", "release_bin", "Sel_IAQ", "bin", "dll", "x64", "BSECLibrary64.dll")
		if _, e := os.Stat(d); e == nil {
			opt.DLL = d
		}
		a := filepath.Join(b, "ai321", "Release_Bin", "BME AI-Studio.exe")
		if _, e := os.Stat(a); e == nil {
			opt.AI = a
		}
	}
	return opt
}
func newDesktop(root string) (*Desktop, error) {
	db, e := lab.Open(root)
	if e != nil {
		return nil, e
	}
	exe, _ := os.Executable()
	d := &Desktop{db: db, prefs: knownTools(exe)}
	if b, e := lab.ReadFile(filepath.Join(root, "tools.json"), 32768); e == nil {
		_ = json.Unmarshal(b, &d.prefs)
	}
	return d, nil
}
func (d *Desktop) runner(blob []byte, n int, samples [][]hp.Cycle) (model.Report, error) {
	return execute(d.prefs.DLL, blob, n, samples)
}
func encode(x any) (string, error) { b, e := json.Marshal(x); return string(b), e }
func (d *Desktop) change(fn func(*Live)) {
	d.liveMu.Lock()
	defer d.liveMu.Unlock()
	fn(&d.live)
	d.live.Rev++
}
func (d *Desktop) Pulse(rev int) (string, error) {
	d.liveMu.Lock()
	defer d.liveMu.Unlock()
	if d.live.Rev == rev {
		return "", nil
	}
	return encode(d.live)
}
func (d *Desktop) busy() bool { d.liveMu.Lock(); defer d.liveMu.Unlock(); return d.live.Busy }
func (d *Desktop) disconnect() {
	d.airSamples = airWindow{}
	if d.usb != nil {
		_ = d.usb.Close()
		d.usb = nil
	}
	d.change(func(l *Live) {
		l.Connected = false
		l.Port = ""
		l.HasAir = false
		l.Air = device.Reading{}
		l.Extra = device.Extension{}
		l.Trace = device.ScanTrace{}
		l.Recovery = device.Recovery{}
		l.QueryRetries = 0
	})
}
func (d *Desktop) shutdown() {
	d.mu.Lock()
	if d.stop != nil {
		d.stop()
	}
	ch := d.task
	d.mu.Unlock()
	if ch != nil {
		select {
		case <-ch:
		case <-time.After(4200 * time.Millisecond):
		}
	}
	d.mu.Lock()
	if !d.busy() {
		d.disconnect()
	}
	d.mu.Unlock()
}
func (d *Desktop) observe(v device.Reading, trace device.ScanTrace) {
	d.change(func(l *Live) {
		l.HasAir = true
		l.Air = v
		l.Trace = trace
		if l.Extra.HasAmbient() {
			l.Recovery.Observe(time.UnixMilli(trace.ReceiptMS), v, device.Extension{}, true)
		}
		l.Updated = time.Now()
		l.Message = v.StateText
	})
}
func (d *Desktop) refresh() error {
	if d.usb == nil {
		return errors.New("请先连接与本机配对的卡片")
	}
	ctx, stop := context.WithTimeout(context.Background(), 11*time.Second)
	defer stop()
	q := &device.QueryLink{Link: d.usb}
	a, e := device.State(ctx, q)
	if e != nil {
		d.disconnect()
		return e
	}
	ext, e := device.Info(ctx, q)
	if e != nil {
		d.disconnect()
		return e
	}
	if ext.Available && (ext.Serial != a.Serial || ext.Ticket != a.Ticket) {
		a, e = device.State(ctx, q)
		if e != nil {
			d.disconnect()
			return e
		}
	}
	ext.MatchAmbient(a)
	now := time.Now()
	d.airSamples.observe(now, a, ext)
	d.change(func(l *Live) {
		if a.Ticket != l.Trace.Ticket || a.Reference || a.Goal != 0 || (a.State != 1 && a.State != 2 && a.State != 8 && a.State != 9) {
			l.Trace = device.ScanTrace{}
		}
		l.Trace.Merge(a, ext)
		if ext.HasAmbient() {
			l.Recovery.Observe(now, a, ext, false)
		} else {
			l.Recovery = device.Recovery{}
		}
		l.QueryRetries += q.Retries
		l.Extra = ext
		l.HasAir = true
		l.Air = a
		l.Updated = now
	})
	return nil
}
func (d *Desktop) start(kind string, p lab.Plan) error {
	if d.usb == nil {
		return errors.New("请先连接卡片")
	}
	if kind == "collect" {
		if e := d.db.CheckPlan(p); e != nil {
			return e
		}
	}
	ctx, stop := context.WithCancel(context.Background())
	d.stop = stop
	u := d.usb
	store := *d.db
	ver := d.live.Extra.Version
	supported := ver == "3.0.8" || d.live.Extra.HasAmbient()
	done := make(chan struct{})
	d.task = done
	d.change(func(l *Live) {
		l.Mode = kind
		l.Trace = device.ScanTrace{}
		l.Recovery = device.Recovery{}
		// HP-354 suspends the LP source. Its last known values must
		// not reappear as current until a new status poll succeeds.
		l.HasAir = false
		l.Extra.EValid = false
		l.Busy = true
		l.Problem = ""
		l.Last = ""
		l.Message = "等待卡片确认"
		l.P = device.Progress{}
		l.Started = time.Now()
		l.Goal = p.Goal
		l.Rows = nil
	})
	go func() {
		defer close(done)
		defer stop()
		var e error
		var k, msg string
		if kind == "collect" {
			var rec lab.Record
			rec, e = store.Collect(ctx, u, p, ver, func(v device.Progress, c *hp.Cycle) error {
				if device.DurationMS(p.Goal) > 0 {
					_, _, _ = captureActivity.Call(1)
				}
				d.change(func(l *Live) {
					l.Message = "采集 HP-354 气味指纹"
					l.P = v
					if c != nil {
						l.Rows = append(l.Rows, *c)
					}
				})
				return nil
			})
			if e == nil {
				k = rec.ID
				msg = fmt.Sprintf("%d 轮已校验，原始数据与收据已保存", rec.Summary.Count)
				if rec.Timed != nil {
					msg += " · " + rec.Timed.Message()
				}
			}
		} else {
			var a device.Reading
			var trace device.ScanTrace
			a, trace, e = device.ObserveScan(ctx, u, supported, d.observe)
			if e == nil && a.State == 2 && trace.Conditioned && trace.Ticket == a.Ticket && trace.LoadedID == "3542FB99" {
				trace.Review = store.CompareStart(trace.Start, a.Channel)
			}
			d.change(func(l *Live) {
				l.Trace = trace
				l.QueryRetries += trace.Retries
				if e != nil && !l.HasAir {
					l.Air = device.Reading{}
				}
			})
			if e == nil {
				msg = a.StateText
				if a.State == 2 {
					msg += " · " + a.Name
					if trace.LoadedID == "3542FB99" {
						msg += "（试验结果，需复核）"
					}
				}
				if a.Reference {
					msg += " · 博世参考通道"
				}
			}
		}
		d.mu.Lock()
		defer d.mu.Unlock()
		d.change(func(l *Live) {
			l.Busy = false
			l.HasAir = false
			l.Extra.EValid = false
			l.Message = msg
			l.Last = k
			if e != nil {
				l.Problem = e.Error()
				if errors.Is(e, context.Canceled) {
					l.Problem = "已停止等待。已校验的完整周期保留在本地"
					if kind == "scan" {
						l.Problem = "已停止等待，卡片可能仍在识别。恢复查询后可查看板上结果。"
					}
				}
			}
		})
		d.stop = nil
		d.task = nil
	}()
	return nil
}

type Request struct {
	ID, Mode, Training string
	Names              []string
	Plan               lab.Plan
	Project            lab.Project
	Confirm, Trial     bool
}
type Home struct {
	State               lab.View
	Models              []lab.Classifier
	Exports             []lab.Training
	Tools               Preferences
	Root, Port, Version string
}

func choose(ctx context.Context, title string, extensions ...string) (string, error) {
	files, e := mygo.Dialog.Open(mygo.OpenDialogOptions{Title: title, Parent: mygo.CallerWindow(ctx), Filters: []mygo.FileFilter{{Name: title, Extensions: extensions}}})
	if e != nil || len(files) != 1 {
		return "", e
	}
	return files[0], nil
}
func (d *Desktop) configure(ctx context.Context, which string) (string, error) {
	dll := which == "dll"
	ext, title := "exe", "选择官方 BME AI-Studio.exe 3.2.1"
	if dll {
		ext, title = "dll", "选择博世 Sel_IAQ 3.3.0.1 的 BSECLibrary64.dll"
	}
	path, e := choose(ctx, title, ext)
	if e != nil || path == "" {
		return "", e
	}
	b, e := lab.ReadFile(path, 160<<20)
	if e != nil {
		return "", e
	}
	x := d.prefs
	if dll {
		if hp.Digest(b) != model.DLLHash {
			return "", errors.New("与所需的官方 BSEC x64 库不一致")
		}
		x.DLL = path
	} else {
		if hp.Digest(b) != aiHash || !strings.EqualFold(filepath.Base(path), "BME AI-Studio.exe") {
			return "", errors.New("请选择官方 BME AI-Studio Desktop 3.2.1 程序")
		}
		x.AI = path
	}
	conf, e := json.Marshal(x)
	if e != nil {
		return "", e
	}
	if e = os.WriteFile(filepath.Join(d.db.Base, "tools.json"), conf, 0600); e != nil {
		return "", e
	}
	d.prefs = x
	return path, nil
}
func save(ctx context.Context, name string, b []byte) (any, error) {
	path, e := mygo.Dialog.Save(mygo.SaveDialogOptions{Title: "另存为新文件", Parent: mygo.CallerWindow(ctx), DefaultPath: name, Filters: []mygo.FileFilter{{Name: name, Extensions: []string{strings.TrimPrefix(filepath.Ext(name), ".")}}}})
	if e != nil || path == "" {
		return nil, e
	}
	if !strings.EqualFold(filepath.Ext(path), filepath.Ext(name)) {
		return nil, errors.New("请保留文件扩展名")
	}
	if e = lab.WriteNew(path, b); e != nil {
		return nil, fmt.Errorf("请指定一个新的文件名 · %w", e)
	}
	return path, nil
}
func (d *Desktop) Call(ctx context.Context, op, raw string) (string, error) {
	if len(raw) > 1<<17 {
		return "", errors.New("操作数据过长")
	}
	var q Request
	if e := json.Unmarshal([]byte(raw), &q); e != nil {
		return "", errors.New("操作参数无效")
	}
	d.mu.Lock()
	defer d.mu.Unlock()
	out, e := d.action(ctx, op, q)
	if e != nil {
		return "", e
	}
	return encode(out)
}
func (d *Desktop) action(ctx context.Context, op string, q Request) (any, error) {
	s := d.db
	switch op {
	case "home":
		port := ""
		if !d.demo {
			port, _ = device.PairedPort()
		}
		return Home{State: s.View(), Models: s.Models(), Exports: s.TrainingList(), Root: s.Dir(), Tools: d.prefs, Port: port, Version: Version}, nil
	case "sample":
		return s.Load(q.ID)
	case "boardExample":
		return hp.Commissioned()
	case "example":
		return hp.Example()
	case "open":
		return mygoOpen(s, q)
	case "check":
		return s.Review(s.LastCheck(q.ID)), nil
	case "cancel":
		if d.stop != nil {
			d.stop()
		}
		return true, nil
	}
	if d.busy() {
		return nil, errors.New("设备任务仍在运行，请等本轮结束或停止")
	}
	switch op {
	case "connect":
		if d.demo {
			return nil, errors.New("程序自检不连接串口")
		}
		if d.usb == nil {
			var u *device.USB
			var e error
			if d.manager != nil && d.manager.hub != nil {
				if d.manager.hub.Method != "serial" {
					return nil, errors.New("实验室实时采集需要 USB。请先在管理台切到 USB，或使用管理台的 TF 任务。")
				}
				u = device.BorrowUSB(d.manager.hub)
			} else {
				u, e = device.Open()
			}
			if e != nil {
				return nil, e
			}
			d.usb = u
		}
		if e := d.refresh(); e != nil {
			return nil, e
		}
		d.change(func(l *Live) {
			l.Connected = true
			l.Port = d.usb.Name
			if d.usb.Shared {
				l.Port += " · 共享"
			}
			l.Problem = ""
			l.Message = "配对验证通过"
		})
		return true, nil
	case "refresh":
		if d.usb == nil {
			return nil, nil
		}
		return true, d.refresh()
	case "disconnect":
		d.disconnect()
		return true, nil
	case "exportAir":
		b, e := d.airSamples.csvBytes(time.Now())
		if e != nil {
			return nil, e
		}
		return save(ctx, "InkCard-Air-"+time.Now().Format("20060102-150405")+".csv", b)
	case "collect", "scan":
		if !q.Confirm {
			return nil, errors.New("请核对将要执行的设备操作")
		}
		return true, d.start(op, q.Plan)
	case "diagnose":
		return d.diagnoseBatch(q.ID)
	case "create":
		fallthrough
	case "switch":
		var err error
		if op == "switch" {
			err = s.Select(q.ID)
		} else {
			err = s.Create(q.Project)
		}
		if err == nil {
			d.change(func(l *Live) {
				l.Rows = nil
				l.Last = ""
				l.Problem = ""
				l.P = device.Progress{}
				l.Message = ""
				l.Mode = ""
				l.Goal = 0
			})
		}
		return true, err
	case "configure":
		return true, s.Configure(q.Project)
	case "annotate":
		if !q.Confirm {
			return nil, errors.New("请先确认样本来源和真实类别")
		}
		return true, s.Annotate(q.ID, q.Plan)
	case "recover":
		return s.Recover(q.ID)
	case "importJob":
		p, e := choose(ctx, "在 TF 任务文件夹中选择 PLAN.BIN", "bin")
		if e != nil || p == "" {
			return nil, e
		}
		return s.ImportJob(p)
	case "import":
		p, e := choose(ctx, "导入单批 HP-354 原始记录", "csv")
		if e != nil || p == "" {
			return nil, e
		}
		b, e := lab.ReadFile(p, hp.MaxFile)
		if e != nil {
			return nil, e
		}
		receipt, err := lab.ReadFile(p+".json", 1<<20)
		if err != nil && !errors.Is(err, os.ErrNotExist) {
			return nil, errors.New("同名收据无法读取，请检查文件")
		}
		return s.ImportNamed(p, b, receipt)
	case "archive":
		b, e := s.Archive(q.ID)
		if e != nil {
			return nil, e
		}
		return save(ctx, "BME690-"+q.ID+".zip", b)
	case "specimens":
		paths, e := mygo.Dialog.Open(mygo.OpenDialogOptions{Title: "核对博世导出的全部训练样本", Parent: mygo.CallerWindow(ctx), Multiple: true, Filters: []mygo.FileFilter{{Name: "BME690 样本", Extensions: []string{"bmespecimen"}}}})
		if e != nil || len(paths) == 0 {
			return nil, e
		}
		return s.CheckSpecimens(q.ID, paths)
	case "export":
		return s.Export()
	case "exportSessions":
		return s.ExportSessions()
	case "fit":
		return s.Fit()
	case "score":
		m, _, e := s.Model(q.ID)
		if e != nil {
			return nil, e
		}
		z, err := s.Evaluate(q.ID, func(blob []byte, n int, samples [][]hp.Cycle) (model.Report, error) {
			return execute(d.prefs.DLL, blob, n, samples, m.Kind == "ICM3" && m.ModelID == "3542FB99")
		})
		if err != nil {
			return nil, err
		}
		return s.Review(&z), nil
	case "report":
		z := s.LastCheck(q.ID)
		if z == nil {
			return nil, errors.New("请先验证模型")
		}
		b, e := json.MarshalIndent(z, "", "  ")
		if e != nil {
			return nil, e
		}
		return save(ctx, "Validation-"+z.Model.ModelID+".json", b)
	case "ai", "dll":
		return d.configure(ctx, op)
	case "launch":
		if d.prefs.AI == "" {
			return nil, errors.New("请先指定已安装的 AI-Studio 3.2.1")
		}
		b, e := lab.ReadFile(d.prefs.AI, 160<<20)
		if e != nil || hp.Digest(b) != aiHash || !strings.EqualFold(filepath.Base(d.prefs.AI), "BME AI-Studio.exe") {
			return nil, errors.New("软件路径或版本不匹配，请重新选择")
		}
		return true, mygo.Shell.OpenPath(d.prefs.AI)
	case "bosch":
		if !q.Confirm {
			return nil, errors.New("必须确认训练快照和真实输出通道顺序")
		}
		p, e := choose(ctx, "载入 AI-Studio 分类配置", "config", "bin", "csv", "c", "h")
		if e != nil || p == "" {
			return nil, e
		}
		b, e := lab.ReadFile(p, model.MaxInput)
		if e != nil {
			return nil, e
		}
		z, e := model.Parse(p, b)
		if e != nil {
			return nil, e
		}
		return s.ImportBosch(q.Training, z, q.Names, d.runner)
	case "deploy", "modelFile", "drive", "upload", "restore":
		return d.deployment(ctx, op, q)
	}
	return nil, errors.New("不支持的操作")
}
func mygoOpen(s *lab.Store, q Request) (bool, error) {
	dir := s.Dir()
	switch q.Mode {
	case "records":
		dir = filepath.Join(dir, "records")
	case "exports":
		dir = filepath.Join(dir, "exports")
	case "batch", "mirror":
		z, e := s.Load(q.ID)
		if e != nil {
			return false, e
		}
		dir = filepath.Join(dir, "records", z.Record.ID)
		if q.Mode == "mirror" {
			dir = filepath.Join(dir, "AI-Studio")
		}
	case "training", "raw":
		found := false
		for _, z := range s.TrainingList() {
			if z.ID == q.ID {
				dir = z.Path
				found = true
				break
			}
		}
		if !found {
			return false, errors.New("找不到训练快照")
		}
		if q.Mode == "raw" {
			dir = filepath.Join(dir, "Raw")
		}
	case "checks", "audits":
		dir = filepath.Join(dir, q.Mode)
	case "project":
	default:
		return false, errors.New("目录名无效")
	}
	return true, mygo.Shell.OpenPath(dir)
}

func main() {
	if len(os.Args) > 1 && (os.Args[1] == "--check-card" || os.Args[1] == "--timed-check") {
		if len(os.Args) != 3 {
			os.Exit(2)
		}
		if e := inspectDevice(os.Args[2], os.Args[1] == "--timed-check"); e != nil {
			fmt.Fprintln(os.Stderr, e)
			os.Exit(1)
		}
		return
	}
	if len(os.Args) > 1 && os.Args[1] == "--local-bsec" {
		worker()
		return
	}
	home, e := os.UserHomeDir()
	if e != nil {
		log.Fatal(e)
	}
	base := filepath.Join(home, "InkCardStudio", "Lab")
	managerTest := len(os.Args) == 2 && os.Args[1] == "--manager-test"
	smoke := managerTest || (len(os.Args) == 2 && os.Args[1] == "--self-test")
	name := "InkCard"
	if smoke {
		base, e = os.MkdirTemp("", "InkLab-check-")
		if e != nil {
			log.Fatal(e)
		}
		defer os.RemoveAll(base)
		name += " Check"
	}
	mygo.App.SetName(name)
	mygo.App.SetVersion(Version)
	if !smoke && !mygo.App.RequestSingleInstanceLock() {
		return
	}
	contents, e := fs.Sub(frontend, "frontend")
	if e != nil {
		log.Fatal(e)
	}
	mygo.SetFrontend(contents)
	d, e := newDesktop(base)
	if e != nil {
		log.Fatal(e)
	}
	d.demo = smoke
	mygo.Bind(d)
	manager := &Bridge{lab: d}
	d.manager = manager
	mygo.Bind(manager)
	mygo.App.OnQuit(func() { d.shutdown(); manager.close() })
	var smokeResult = make(chan error, 1)
	mygo.App.WhenReady(func() {
		entry := "/"
		if smoke && !managerTest {
			entry = "/lab/"
		}
		w := mygo.NewWindow(mygo.WindowOptions{Title: "山岚 · InkCard 4", Width: 1420, Height: 934, MinWidth: 940, MinHeight: 660, Hidden: smoke, BackgroundColor: "#eeeee9", URL: entry})
		if icon, err := frontend.ReadFile("frontend/logo.png"); err == nil {
			_ = w.SetIcon(icon)
		}
		w.Page().SetWindowOpenHandler(func(mygo.WindowOpenRequest) *mygo.WindowOptions { return nil })
		w.Page().OnWillNavigate(func(x *mygo.NavigateEvent) {
			if x.UserInitiated {
				x.PreventDefault()
			}
		})
		if !smoke {
			mygo.App.OnSecondInstance(func(_ []string, _ string) { w.Show(); w.Focus() })
			w.OnClose(func(x *mygo.CloseEvent) {
				if d.busy() || manager.transferring.Load() {
					x.PreventDefault()
					go func() {
						_, _ = mygo.Dialog.Message(mygo.MessageOptions{Title: "设备仍在工作", Parent: w, Message: "请先停止采集或等待设备操作完成再退出。", Buttons: []string{"知道了"}})
					}()
				}
			})
		} else {
			go func() {
				stop := time.Now().Add(38 * time.Second)
				var result error = errors.New("WebView 未完成应用自检")
				for time.Now().Before(stop) {
					if managerTest {
						_, _ = w.Page().Eval(managerCheck)
					}
					x, e := w.Page().Eval("document.documentElement.dataset.test||''")
					if e == nil && fmt.Sprint(x) == "ready" {
						_, e = w.Page().Eval("window.verifyClient();true")
						if e != nil {
							result = e
							break
						}
					}
					if e == nil && fmt.Sprint(x) == "pass" {
						result = nil
						break
					}
					if e == nil && strings.HasPrefix(fmt.Sprint(x), "fail") {
						result = errors.New(fmt.Sprint(x))
						break
					}
					time.Sleep(180 * time.Millisecond)
				}
				if result != nil {
					status, _ := w.Page().Eval("JSON.stringify([location.pathname,document.title,document.readyState,document.documentElement.dataset.test,typeof window.verifyClient,document.body?.innerText.slice(0,140)])")
					result = fmt.Errorf("%w (%v)", result, status)
				}
				smokeResult <- result
				mygo.App.Quit()
			}()
		}
	})
	if e := mygo.App.Run(); e != nil {
		log.Fatal(e)
	}
	if smoke {
		if e := <-smokeResult; e != nil {
			log.Fatal(e)
		}
		if managerTest {
			fmt.Println("PASS MyGo Windows / WebView2 / bridge / all 8 manager pages / playable module")
		} else {
			fmt.Println("PASS MyGo Windows / WebView2 / project / 5 + 50 synthetic cycles / views")
		}
	}
}
