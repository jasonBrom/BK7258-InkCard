package lab

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"slices"
	"sort"
	"strings"
	"time"

	"inkcard.local/studio/internal/hp"
)

type Binding struct {
	ID, RawSHA, Signal, Group     string
	Label, Start, Count, Segments int
	Files                         []string
}
type Training struct {
	ID, Project string
	Created     time.Time
	Labels      []string
	Batches     []Binding
	Counts      []int
	Warnings    []string
	Digest      string
	Layout      string `json:",omitempty"`
	Path        string `json:",omitempty"`
}

func (s *Store) loadTraining(k string) (*Training, error) {
	if !idRE.MatchString(k) {
		return nil, errors.New("训练编号无效")
	}
	var x Training
	dir := filepath.Join(s.Dir(), "exports", k)
	if read(filepath.Join(dir, "training.json"), &x) != nil || x.ID != k || x.Project != s.P.ID || !slices.Equal(x.Labels, s.P.Labels) || len(x.Batches) == 0 {
		return nil, errors.New("训练快照和项目不匹配")
	}
	x.Path = dir
	return &x, nil
}
func (s *Store) lastTraining() *Training {
	list, _ := os.ReadDir(filepath.Join(s.Dir(), "exports"))
	var last *Training
	for _, d := range list {
		if !d.IsDir() {
			continue
		}
		v, e := s.loadTraining(d.Name())
		if e == nil && (last == nil || v.Created.After(last.Created)) {
			last = v
		}
	}
	return last
}
func (s *Store) View() View {
	n := len(s.P.Labels)
	v := View{Project: s.P, Projects: s.projects(), Records: s.list(), Training: make([]int, n), Testing: make([]int, n), GroupsTrain: make([]int, n), GroupsTest: make([]int, n), Last: s.lastTraining()}
	v.Study = studyPlan(s.P.Labels, v.Records)
	files, e := os.ReadDir(filepath.Join(s.Dir(), "records"))
	if e != nil {
		v.Alerts = append(v.Alerts, "无法读取样本目录")
	}
	for _, d := range files {
		if d.IsDir() && idRE.MatchString(d.Name()) && !exists(filepath.Join(s.recordPath(d.Name()), "sample.json")) {
			v.Partials = append(v.Partials, d.Name())
		}
	}
	groups := map[string]Plan{}
	var sources []Local
	sig := map[string]bool{}
	for _, r := range v.Records {
		if r.Issue != "" {
			v.Warning = append(v.Warning, "异常文件已隔离 · "+r.ID[:8])
			continue
		}
		a := r.Plan
		if a.Role == "unmarked" {
			continue
		}
		if err := checkJobGroup(r, a, v.Records); err != nil {
			v.Alerts = append(v.Alerts, err.Error())
		}
		if sig[r.Summary.SignalID] {
			v.Alerts = append(v.Alerts, "存在完全重复的指纹序列")
		}
		sig[r.Summary.SignalID] = true
		key := cleanKey(a.Group)
		prev, ok := groups[key]
		if ok && (a.Label != prev.Label || a.Role != prev.Role) {
			v.Alerts = append(v.Alerts, "同一实物跨组或跨类别")
		}
		groups[key] = a
		if a.Role == "train" {
			if z, e := s.Load(r.ID); e == nil {
				sources = append(sources, z)
			} else {
				v.Alerts = append(v.Alerts, "采样文件已变化，请重新校验")
			}
			v.Training[a.Label] += r.Summary.Count - a.Trim
			if !ok {
				v.GroupsTrain[a.Label]++
			}
		} else if a.Role == "test" {
			v.Testing[a.Label] += r.Summary.Count - a.Trim
			if !ok {
				v.GroupsTest[a.Label]++
			}
		}
	}
	if n < 2 {
		v.Alerts = append(v.Alerts, "先在项目设置中填写 2–4 个类别")
	}
	sum := 0
	for _, k := range v.Training {
		sum += k
	}
	for i, l := range s.P.Labels {
		if v.Training[i] == 0 {
			v.Alerts = append(v.Alerts, l+" 缺少训练数据")
			continue
		}
		if v.Training[i] < 50 {
			v.Warning = append(v.Warning, fmt.Sprintf("%s 只有 %d 轮，建议每种条件至少 50 轮", l, v.Training[i]))
		}
		if v.GroupsTrain[i] < 2 {
			v.Warning = append(v.Warning, l+" 只有一个实物样本，建议换样、跨天再测")
		}
		if v.Training[i]*n*100 < 24*sum {
			v.Warning = append(v.Warning, l+" 的有效时长占比低于博世分布提示线")
		}
	}
	var warnings []string
	v.Conditions, warnings = conditions(v.Project.Labels, sources)
	v.Patterns = patterns(v.Project.Labels, sources)
	v.Warning = append(v.Warning, warnings...)
	v.Ready = len(v.Alerts) == 0
	return v
}
func Label(p Project, a Plan) string {
	if a.Label >= 0 && a.Label < len(p.Labels) {
		return p.Labels[a.Label]
	}
	if a.Role == "unknown" {
		return "外部干扰"
	}
	return "未标记"
}
func (s *Store) pack(r Record, training, sessions bool, stamp time.Time) (hp.Export, error) {
	l, e := s.Load(r.ID)
	if e != nil {
		return hp.Export{}, e
	}
	a := l.Record.Plan
	if training && a.Role != "train" {
		return hp.Export{}, errors.New("训练目录只接受已标注的训练组")
	}
	tags := hp.Neutral
	class := ""
	if training {
		class = Label(s.P, a)
		// Preserve every physical tag. AI-Studio specimen names can be set
		// manually at import for older CSVs with marker 0. Do not rewrite data.
		if t := l.Record.Summary.Tag; t > 0 {
			tags = [4]string{"未标记", "标记一", "标记二", "标记三"}
			for i := range tags {
				if tags[i] == class && i != t {
					tags[i] = fmt.Sprintf("原标记 %d", i)
				}
			}
			tags[t] = class
		}
	}
	g := ""
	if a.Group != "" {
		g = hp.Digest([]byte(s.P.ID + "/" + cleanKey(a.Group)))[:16]
	}
	trim := 0
	if training {
		trim = a.Trim
	}
	pack := hp.Pack
	if sessions {
		pack = hp.PackSessions
	}
	return pack([]hp.Specimen{{Cycles: l.Raw, Batch: r.JobBatch, Labels: tags, Firmware: r.Firmware, Group: g, Class: class, Trim: trim}}, stamp)
}
func (s *Store) Archive(k string) ([]byte, error) {
	l, e := s.Load(k)
	if e != nil {
		return nil, e
	}
	x, e := s.pack(l.Record, false, false, time.Now().UTC())
	if e != nil {
		return nil, e
	}
	return x.Zip()
}
func (s *Store) Export() (Training, error) {
	return s.export(false)
}
func (s *Store) ExportSessions() (Training, error) {
	return s.export(true)
}
func (s *Store) export(sessions bool) (Training, error) {
	v := s.View()
	if !v.Ready {
		return Training{}, errors.New(strings.Join(v.Alerts, " · "))
	}
	x := Training{ID: id(), Project: s.P.ID, Created: time.Now().UTC(), Labels: slices.Clone(s.P.Labels), Counts: v.Training, Warnings: v.Warning}
	if sessions {
		x.Layout = "session"
	}
	base := filepath.Join(s.Dir(), "exports")
	d := filepath.Join(base, x.ID+".part")
	if e := os.Mkdir(d, 0700); e != nil {
		return Training{}, e
	}
	raw := filepath.Join(d, "Raw")
	if e := os.Mkdir(raw, 0700); e != nil {
		return Training{}, e
	}
	audit := filepath.Join(d, "Audit")
	if e := os.Mkdir(audit, 0700); e != nil {
		return Training{}, e
	}
	var index, hashes bytes.Buffer
	index.WriteString("\ufeff文件名\t类别序号\t类别名称\t样本组代号\t周期数\t跳过预热轮数\t物理标签\r\n")
	var common []byte
	used := map[[10]uint32]bool{}
	for _, r := range v.Records {
		if r.Issue != "" || r.Plan.Role != "train" {
			continue
		}
		data, e := s.Load(r.ID)
		if e != nil {
			return Training{}, e
		}
		if data.Record.RawSHA != r.RawSHA || data.Record.Plan != r.Plan {
			return Training{}, errors.New("样本在导出时发生变化")
		}
		for key := range features(data.Raw) {
			if used[key] {
				return Training{}, errors.New("训练集包含重复片段")
			}
			used[key] = true
		}
		kit, e := s.pack(r, true, sessions, x.Created)
		if e != nil {
			return Training{}, e
		}
		a := r.Plan
		g := hp.Digest([]byte(s.P.ID + "/" + cleanKey(a.Group)))[:16]
		binding := Binding{ID: r.ID, RawSHA: r.RawSHA, Signal: r.Summary.SignalID, Group: g, Label: a.Label, Start: a.Trim, Count: kit.Cycles, Segments: kit.Pairs}
		for _, name := range kit.Names() {
			content := kit.Files[name]
			target := filepath.Join(raw, name)
			switch name {
			case "Quality.json":
				target = filepath.Join(audit, r.ID+".json")
			case "BoardConfiguration.bmeconfig":
				if common != nil {
					if !bytes.Equal(common, content) {
						return Training{}, errors.New("采集配置不一致")
					}
					continue
				}
				common = content
				target = filepath.Join(d, name)
			default:
				if strings.HasSuffix(name, ".bmerawdata") {
					binding.Files = append(binding.Files, name)
					var rawRows struct {
						RawDataBody struct{ DataBlock []json.RawMessage }
					}
					if e := json.Unmarshal(content, &rawRows); e != nil || len(rawRows.RawDataBody.DataBlock)%10 != 0 {
						return Training{}, errors.New("段内行数错误")
					}
					// A leading apostrophe prevents formula interpretation in spreadsheets.
					label := Label(s.P, a)
					if strings.ContainsAny(label[:1], "=+-@\"") {
						label = "'" + label
					}
					fmt.Fprintf(&index, "%s\t%d\t%s\t%s\t%d\t%d\t%d\r\n", name, a.Label+1, label, g, len(rawRows.RawDataBody.DataBlock)/10, a.Trim, r.Summary.Tag)
				}
			}
			if e := WriteNew(target, content); e != nil {
				return Training{}, e
			}
			rel, _ := filepath.Rel(d, target)
			fmt.Fprintf(&hashes, "%s  %s\n", hp.Digest(content), filepath.ToSlash(rel))
		}
		x.Batches = append(x.Batches, binding)
	}
	if len(x.Batches) == 0 {
		return Training{}, errors.New("没有可导出的样本")
	}
	if e := WriteNew(filepath.Join(d, "样本对应表.tsv"), index.Bytes()); e != nil {
		return Training{}, e
	}
	fmt.Fprintf(&hashes, "%s  样本对应表.tsv\n", hp.Digest(index.Bytes()))
	x.Digest = hp.Digest(hashes.Bytes())
	if e := WriteNew(filepath.Join(d, "SHA256SUMS"), hashes.Bytes()); e != nil {
		return Training{}, e
	}
	if e := writeJSON(filepath.Join(d, "training.json"), x, false); e != nil {
		return Training{}, e
	}
	guide := instructions
	if sessions {
		guide = "按原始采集批次导出。每批一对文件，保留物理时间缺口，不填补数据。有效轮次与缺口见 Audit 内的 physicalCycles 和 intervals。HP-354 的 1/0 指加热计划，不保证有效轮相邻。仅用于逐轮特征，使用时间窗口时请选按连续片段导出。请在导入后按对应表复核每批的周期数，导出全部 .bmespecimen 后在快照中逐点核对。\r\n\r\n" + instructions
	}
	if e := WriteNew(filepath.Join(d, "导入说明.txt"), []byte(guide)); e != nil {
		return Training{}, e
	}
	x.Path = filepath.Join(base, x.ID)
	if e := os.Rename(d, x.Path); e != nil {
		return Training{}, e
	}
	return x, nil
}
func (s *Store) TrainingList() []Training {
	ds, _ := os.ReadDir(filepath.Join(s.Dir(), "exports"))
	var all []Training
	for _, d := range ds {
		x, e := s.loadTraining(d.Name())
		if e == nil {
			all = append(all, *x)
		}
	}
	sort.Slice(all, func(i, j int) bool { return all[i].Created.After(all[j].Created) })
	return all
}

const instructions = "山岚 · BME690 单传感器分类训练\r\n\r\n在 BME AI-Studio Desktop 3.2.1 新建 BME690 项目。选择 Import Data，导入 Raw 内全部 .bmerawdata。同名 .bmelabelinfo 留在旁边。请检查每个文件只有 1 个传感器，记录为 HP-354 连续 1/0，丢弃周期应为 0。RTC 0 表示设备没有提供实时时钟。文件名为导出时刻。\r\n\r\n按样本对应表.tsv 核对录制片段，将同一实物的全部片段放到同一类别。标签 0 表示未设物理标记，请在导入页手动添加完整片段的 Specimen。请勿用标签号推断通道号。选择 Classification，核对 HP-354 与连续采样，按类别平衡采集时长。验证集不会导出。\r\n\r\n在 Training Results 选择 Export for BSEC，选择 3.3.0.1。解压后用客户端载入 .config，按 AI-Studio 实际输出通道顺序填写名称，再用全新独立样本验证。每个连续片段不能当作新的独立实验。\r\n"
