// Package lab keeps the local project and raw measurements separate. IDs, not
// human-provided labels, are used as path components.
package lab

import (
	"bytes"
	"crypto/rand"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"math"
	"os"
	"path/filepath"
	"regexp"
	"slices"
	"sort"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"

	"golang.org/x/text/unicode/norm"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/model"
)

type Project struct {
	ID, Name   string
	Created    time.Time
	Labels     []string
	Background int // zero based, -1 if not represented in this project
	Target     int // user-chosen percent, used for the per-class Wilson lower bound
}
type Plan struct {
	Role, Group, Note string // unmarked, train, test, unknown
	Label, Trim, Goal int    // label is zero-based, -1 for unmarked or unknown
	Board, Sensor     uint32
}
type Record struct {
	JobBatch         int    `json:",omitempty"` // J017 segment number. Raw CSV keeps the physical job as Session.
	Timed            *Timed `json:",omitempty"`
	ID               string
	Created          time.Time
	Origin, Firmware string
	Plan             Plan
	RawSHA           string
	Summary          hp.Summary
	Rejected         int // -1 when the device receipt is unavailable
	ReceiptSHA       string
	Reasons          *[5]uint16
	Issue            string `json:",omitempty"`
}
type Store struct {
	Base string
	P    Project
}
type View struct {
	Patterns                                   []TrainingShape
	Study                                      []StudyRow
	Project                                    Project
	Projects                                   []Project
	Records                                    []Record
	Partials                                   []string
	Warning                                    []string
	Conditions                                 []Conditions
	Training, Testing, GroupsTrain, GroupsTest []int
	Alerts                                     []string
	Ready                                      bool
	Last                                       *Training
}
type Local struct {
	Record Record
	Raw    []hp.Cycle
}

var idRE = regexp.MustCompile(`^[0-9a-f]{16}$`)

func id() string { var b [8]byte; _, _ = rand.Read(b[:]); return hex.EncodeToString(b[:]) }
func Nonce() uint32 {
	for {
		var b [4]byte
		_, _ = rand.Read(b[:])
		if n := binary.LittleEndian.Uint32(b[:]) & 0x7fffffff; n > 0 {
			return n
		}
	}
}
func validText(s string, maxChars int) bool {
	return utf8.ValidString(s) && utf8.RuneCountInString(s) <= maxChars && strings.IndexFunc(s, func(r rune) bool { return unicode.IsControl(r) || unicode.Is(unicode.Cf, r) }) < 0
}
func cleanKey(s string) string {
	return strings.ToLower(strings.Join(strings.Fields(norm.NFKC.String(s)), " "))
}
func (p Project) check() error {
	if !idRE.MatchString(p.ID) || strings.TrimSpace(p.Name) == "" || !validText(p.Name, 48) || p.Background < -1 || p.Background >= len(p.Labels) || p.Target < 50 || p.Target > 99 {
		return errors.New("请填写 1–48 字项目名，并将验证目标设在 50–99%")
	}
	if len(p.Labels) == 0 && p.Background == -1 {
		return nil
	}
	return model.Names(p.Labels)
}
func (a Plan) Check(p Project, n int) error {
	if !validText(a.Group, 48) || !validText(a.Note, 220) {
		return errors.New("批次最多 48 字，备注最多 220 字，不能含控制字符")
	}
	if a.Trim < 0 || a.Trim >= n {
		return errors.New("剔除预热后至少保留一整轮")
	}
	if (a.Role == "test" || a.Role == "unknown") && a.Trim != 0 {
		return errors.New("独立验证和外部干扰必须从第一轮评估，不能删去预热轮次")
	}
	if a.Role == "unmarked" && a.Label == -1 {
		return nil
	}
	if cleanKey(a.Group) == "" {
		return errors.New("请填写实物样本编号。同一实物或同次暴露保持同一个编号")
	}
	if a.Role == "unknown" && a.Label == -1 {
		return nil
	}
	if (a.Role != "train" && a.Role != "test") || a.Label < 0 || a.Label >= len(p.Labels) {
		return errors.New("请先配置分类名称并选择真实类别和用途")
	}
	return nil
}
func (a Plan) Tag() int {
	if a.Role != "train" && a.Role != "test" {
		return 0
	}
	// Tag zero means unmarked. Marker IDs are local to a recording session.
	return a.Label%3 + 1
}
func (s *Store) Dir() string                { return filepath.Join(s.Base, "projects", s.P.ID) }
func (s *Store) recordPath(k string) string { return filepath.Join(s.Dir(), "records", k) }
func fileBytes(path string, limit int64) ([]byte, error) {
	f, e := os.Open(path)
	if e != nil {
		return nil, e
	}
	defer f.Close()
	info, e := f.Stat()
	if e != nil || !info.Mode().IsRegular() || info.Size() > limit {
		return nil, errors.New("文件大小或类型不符合要求")
	}
	b, e := io.ReadAll(io.LimitReader(f, limit+1))
	if e != nil || int64(len(b)) > limit {
		return nil, errors.New("读取失败或文件过大")
	}
	return b, nil
}
func ReadFile(path string, limit int64) ([]byte, error) { return fileBytes(path, limit) }
func read(path string, x any) error {
	b, e := fileBytes(path, 4<<20)
	if e != nil {
		return e
	}
	return json.Unmarshal(b, x)
}
func WriteNew(path string, b []byte) error {
	f, e := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if e != nil {
		return e
	}
	if _, e = f.Write(b); e == nil {
		e = f.Sync()
	}
	e = errors.Join(e, f.Close())
	if e != nil {
		return e
	}
	v, e := fileBytes(path, int64(len(b)))
	if e != nil || !bytes.Equal(v, b) {
		return errors.New("写入后回读失败")
	}
	return nil
}
func writeJSON(path string, x any, replace bool) error {
	b, e := json.MarshalIndent(x, "", "  ")
	if e != nil {
		return e
	}
	if !replace {
		return WriteNew(path, b)
	}
	temp := path + "." + id() + ".tmp"
	if e = WriteNew(temp, b); e != nil {
		return e
	}
	if e = os.Rename(temp, path); e != nil {
		return e
	}
	return nil
}
func exists(path string) bool { _, e := os.Stat(path); return e == nil }
func Open(base string) (*Store, error) {
	if !filepath.IsAbs(base) {
		return nil, errors.New("需要绝对路径")
	}
	s := &Store{Base: base}
	if e := os.MkdirAll(filepath.Join(base, "projects"), 0700); e != nil {
		return nil, e
	}
	var last string
	if read(filepath.Join(base, "last.json"), &last) == nil && s.selectProject(last) == nil {
		return s, nil
	}
	if all := s.projects(); len(all) > 0 {
		s.P = all[0]
		return s, nil
	}
	return s, s.Create(Project{Name: "我的气味实验", Target: 90, Background: -1})
}
func (s *Store) projects() []Project {
	dir := filepath.Join(s.Base, "projects")
	list, _ := os.ReadDir(dir)
	var all []Project
	for _, d := range list {
		var p Project
		if !d.IsDir() || !idRE.MatchString(d.Name()) {
			continue
		}
		if read(filepath.Join(dir, d.Name(), "project.json"), &p) == nil && p.ID == d.Name() && p.check() == nil {
			all = append(all, p)
		}
	}
	sort.Slice(all, func(i, j int) bool { return all[i].Created.After(all[j].Created) })
	return all
}
func (s *Store) Create(p Project) error {
	p.ID = id()
	p.Created = time.Now().UTC()
	p.Name = strings.TrimSpace(p.Name)
	if e := p.check(); e != nil {
		return e
	}
	for _, x := range s.projects() {
		if cleanKey(x.Name) == cleanKey(p.Name) {
			return errors.New("项目名称已经存在")
		}
	}
	dir := filepath.Join(s.Base, "projects", p.ID)
	for _, d := range []string{"records", "exports", "models", "checks", "deployments"} {
		if e := os.MkdirAll(filepath.Join(dir, d), 0700); e != nil {
			return e
		}
	}
	if e := writeJSON(filepath.Join(dir, "project.json"), p, false); e != nil {
		return e
	}
	return s.Select(p.ID)
}
func (s *Store) selectProject(k string) error {
	var p Project
	if !idRE.MatchString(k) || read(filepath.Join(s.Base, "projects", k, "project.json"), &p) != nil || p.ID != k || p.check() != nil {
		return errors.New("未找到有效项目")
	}
	s.P = p
	return nil
}
func (s *Store) Select(k string) error {
	old := s.P
	if e := s.selectProject(k); e != nil {
		return e
	}
	if e := writeJSON(filepath.Join(s.Base, "last.json"), k, true); e != nil {
		s.P = old
		return e
	}
	return nil
}
func (s *Store) Configure(p Project) error {
	if p.ID != s.P.ID {
		return errors.New("项目已改变")
	}
	p.Created = s.P.Created
	p.Name = strings.TrimSpace(p.Name)
	if e := p.check(); e != nil {
		return e
	}
	for _, x := range s.projects() {
		if x.ID != p.ID && cleanKey(x.Name) == cleanKey(p.Name) {
			return errors.New("项目名称已存在")
		}
	}
	if !slices.Equal(p.Labels, s.P.Labels) || p.Background != s.P.Background {
		for _, x := range s.list() {
			if x.Plan.Role != "unmarked" || x.Issue != "" {
				return errors.New("已有带标记记录，类别映射已锁定。更改实验请新建项目")
			}
		}
	}
	if e := writeJSON(filepath.Join(s.Dir(), "project.json"), p, true); e != nil {
		return e
	}
	s.P = p
	return nil
}
func (s *Store) Load(k string) (Local, error) {
	var r Record
	if !idRE.MatchString(k) {
		return Local{}, errors.New("样本编号错误")
	}
	d := s.recordPath(k)
	if read(filepath.Join(d, "sample.json"), &r) != nil || r.ID != k {
		return Local{}, errors.New("找不到批次元数据")
	}
	b, e := fileBytes(filepath.Join(d, "raw.csv"), hp.MaxFile)
	if e != nil {
		return Local{}, e
	}
	if hp.Digest(b) != r.RawSHA {
		return Local{}, errors.New("CSV 与原始收据不一致，已隔离")
	}
	cs, e := hp.Parse(b)
	if e != nil {
		return Local{}, e
	}
	if e = r.Plan.Check(s.P, len(cs)); e != nil {
		return Local{}, e
	}
	summary := hp.Summarize(cs)
	if r.JobBatch < 0 || r.JobBatch > 96 || (r.JobBatch > 0 && !jobSource(summary.Source)) || r.Summary.Digest != summary.Digest || r.Summary.SignalID != summary.SignalID || r.Plan.Goal != len(cs) {
		return Local{}, errors.New("记录信息与实测文件不一致")
	}
	if summary.Tag < 0 && r.Plan.Role != "unmarked" {
		return Local{}, errors.New("混合标记不可用于单类训练")
	}
	if r.ReceiptSHA != "" || r.Origin == "USB" {
		proof, e := fileBytes(filepath.Join(d, "raw.csv.json"), 1<<20)
		if e != nil || r.ReceiptSHA != "" && hp.Digest(proof) != r.ReceiptSHA {
			return Local{}, errors.New("采集收据已变化或遗失，已隔离")
		}
		if e = r.receipt(proof, cs); e != nil {
			return Local{}, e
		}
	}
	r.Summary = summary
	return Local{r, cs}, nil
}
func (s *Store) list() []Record {
	var rs []Record
	list, _ := os.ReadDir(filepath.Join(s.Dir(), "records"))
	for _, d := range list {
		if !d.IsDir() || !idRE.MatchString(d.Name()) || !exists(filepath.Join(s.recordPath(d.Name()), "sample.json")) {
			continue
		}
		z, e := s.Load(d.Name())
		if e != nil {
			rs = append(rs, Record{ID: d.Name(), Issue: e.Error()})
		} else {
			rs = append(rs, z.Record)
		}
	}
	sort.Slice(rs, func(i, j int) bool { return rs[i].Created.Before(rs[j].Created) })
	return rs
}
func (s *Store) CheckPlan(a Plan) error {
	if a.Goal < 1 || (a.Goal > hp.MaxCycles && device.DurationMS(a.Goal) == 0) || a.Board == 0 || a.Sensor == 0 || a.Sensor >= 1<<31 {
		return errors.New("可选定时 30 分钟或 1–60 轮，板号和传感器代号必须为正整数")
	}
	if a.Goal == device.ShortCheck && a.Role != "unmarked" {
		return errors.New("45 秒试采只保留为未标记数据")
	}
	if device.DurationMS(a.Goal) > 0 && a.Trim != 0 {
		return errors.New("定时采集保存全量数据，入库后可设置训练预热剔除")
	}
	if e := a.Check(s.P, a.Goal); e != nil {
		return e
	}
	return s.groupCheck(a, s.list(), "")
}

func (s *Store) destination(a Plan) string {
	switch a.Role {
	case "train":
		return "「" + Label(s.P, a) + "」训练样本"
	case "test":
		return "「" + Label(s.P, a) + "」独立验证"
	default:
		return Label(s.P, a)
	}
}

func (s *Store) groupCheck(a Plan, others []Record, except string) error {
	if a.Role == "unmarked" {
		return nil
	}
	for _, r := range others {
		if r.ID == except || r.Issue != "" || r.Plan.Role == "unmarked" {
			continue
		}
		if cleanKey(r.Plan.Group) == cleanKey(a.Group) && (a.Role != r.Plan.Role || a.Label != r.Plan.Label) {
			return fmt.Errorf("编号「%s」已用于%s，不能用于%s。另一份实物请用新编号，复测同一份请保留原类别和用途。", r.Plan.Group, s.destination(r.Plan), s.destination(a))
		}
	}
	return nil
}

// Per-step gas vectors detect overlapping segments even after timestamp,
// sequence, tag or aliases have changed. An isolated repeated quantized
// vector is flagged conservatively to avoid inflating an independent test.
func features(cs []hp.Cycle) map[[10]uint32]bool {
	m := make(map[[10]uint32]bool, len(cs))
	for _, c := range cs {
		var k [10]uint32
		for i, p := range c.P {
			k[i] = p.Ohms
		}
		m[k] = true
	}
	return m
}
func (s *Store) unique(cs []hp.Cycle, other []Record, batch int) error {
	x := features(cs)
	for _, r := range other {
		if r.Issue != "" {
			continue
		}
		if r.Summary.Source == cs[0].Source {
			if batch == 0 || r.JobBatch == batch || r.Origin != "CSV" || r.ReceiptSHA != "" {
				return errors.New("该采集会话或批次已经入库")
			}
			if !orderedWindows(r.Summary, r.JobBatch, hp.Summarize(cs), batch) {
				return errors.New("同一任务的采样时间重叠或批次顺序不一致")
			}
		}
		z, e := s.Load(r.ID)
		if e != nil {
			return e
		}
		for k := range features(z.Raw) {
			if x[k] {
				return fmt.Errorf("与批次 %s 存在相同十步气阻，已阻止重复计数", r.ID[:8])
			}
		}
	}
	return nil
}
func (s *Store) Import(b []byte) (Record, error) { return s.ImportWithReceipt(b, nil) }
func (s *Store) ImportWithReceipt(b, receipt []byte) (Record, error) {
	return s.ImportNamed("", b, receipt)
}
func (s *Store) ImportNamed(name string, b, receipt []byte) (Record, error) {
	job, batch, err := parseJobFile(name)
	if err != nil {
		return Record{}, err
	}
	cs, e := hp.Parse(b)
	if e != nil {
		return Record{}, e
	}
	p := Plan{Role: "unmarked", Label: -1, Board: cs[0].Board, Sensor: cs[0].Sensor, Goal: len(cs)}
	if batch != 0 && (!jobSource(cs[0].Source) || job != cs[0].Session || len(receipt) > 0 || len(cs) > 200) {
		return Record{}, errors.New("任务文件名和原始数据来源不符")
	}
	return s.commitBatch(id(), time.Now().UTC(), "CSV", "", p, b, receipt, batch)
}
func (s *Store) commit(k string, t time.Time, origin, fw string, p Plan, b, receipt []byte) (Record, error) {
	return s.commitBatch(k, t, origin, fw, p, b, receipt, 0)
}
func (s *Store) commitBatch(k string, t time.Time, origin, fw string, p Plan, b, receipt []byte, batch int) (Record, error) {
	cs, e := hp.Parse(b)
	if e != nil {
		return Record{}, e
	}
	if e = p.Check(s.P, len(cs)); e != nil {
		return Record{}, e
	}
	if !idRE.MatchString(k) || len(cs) != p.Goal {
		return Record{}, errors.New("实测周期与采集目标不一致")
	}
	others := s.list()
	if e = s.groupCheck(p, others, ""); e != nil {
		return Record{}, e
	}
	if e = s.unique(cs, others, batch); e != nil {
		return Record{}, e
	}
	summary := hp.Summarize(cs)
	r := Record{JobBatch: batch, ID: k, Created: t, Origin: origin, Firmware: fw, Plan: p, RawSHA: hp.Digest(b), Summary: summary, Rejected: -1}
	if receipt != nil {
		if e = r.receipt(receipt, cs); e != nil {
			return Record{}, e
		}
	}
	path := s.recordPath(k)
	if e = os.MkdirAll(path, 0700); e != nil {
		return Record{}, e
	}
	if receipt != nil && origin != "USB" {
		if e = WriteNew(filepath.Join(path, "raw.csv.json"), receipt); e != nil {
			return Record{}, e
		}
	}
	rawFile := filepath.Join(path, "raw.csv")
	if e = WriteNew(rawFile, b); e != nil {
		// A power interruption between the raw file and metadata commits
		// may leave a complete copy. Only reuse that byte-identical copy.
		if origin != "恢复" || !EqualFile(rawFile, b) {
			return Record{}, e
		}
	}
	if !EqualFile(rawFile, b) {
		return Record{}, errors.New("原始记录写入后回读不一致，未加入样本库")
	}
	if e = writeJSON(filepath.Join(path, "sample.json"), r, false); e != nil {
		return Record{}, e
	}
	return r, nil
}
func (s *Store) Annotate(k string, a Plan) error {
	z, e := s.Load(k)
	if e != nil {
		return e
	}
	r := z.Record
	if r.Plan.Role != "unmarked" {
		return errors.New("用途与标签已经锁定，不能将验证样本重新用于训练")
	}
	if a.Role != "unmarked" && hp.IsReplay(z.Raw) {
		return errors.New("内置回放没有真值，不可转为训练或独立验证")
	}
	if r.Summary.Tag < 0 && a.Role != "unmarked" {
		return errors.New("原文件有多种标记，不可整批指定同一类别")
	}
	a.Goal = r.Plan.Goal
	a.Board = r.Plan.Board
	a.Sensor = r.Plan.Sensor
	if e = a.Check(s.P, a.Goal); e != nil {
		return e
	}
	others := s.list()
	if e = checkJobGroup(r, a, others); e != nil {
		return e
	}
	if e = s.groupCheck(a, others, k); e != nil {
		return e
	}
	r.Plan = a
	return writeJSON(filepath.Join(s.recordPath(k), "sample.json"), r, true)
}
func Worst(d [10]float64) float64 {
	m := 0.
	for _, x := range d {
		m = math.Max(m, math.Abs(x))
	}
	return m
}
