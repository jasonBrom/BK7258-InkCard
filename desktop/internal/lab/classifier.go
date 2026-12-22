package lab

import (
	"bytes"
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"reflect"
	"slices"
	"sort"
	"strings"
	"time"

	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/model"
)

type Classifier struct {
	Key, Kind, ModelID, Training, SHA256 string
	Channels                             []string
	Created                              time.Time
	Target                               int
	Bytes                                int
}
type Validation struct {
	Model                    Classifier
	Checked                  time.Time
	Evidence                 []Decision
	Stats                    Metrics
	Repeats, Reused, Skipped int
	Notes                    []string
	Eligible                 bool
	Digest, Cohort           string
}
type Runner func([]byte, int, [][]hp.Cycle) (model.Report, error)

func (s *Store) pathForModel(key string) string { return filepath.Join(s.Dir(), "models", key) }
func (s *Store) InstallModel(x Training, kind string, names []string, b []byte) (Classifier, error) {
	if e := model.Names(names); e != nil {
		return Classifier{}, e
	}
	if len(names) != len(s.P.Labels) || x.Project != s.P.ID {
		return Classifier{}, errors.New("通道数或训练项目不匹配")
	}
	for _, l := range names {
		if !slices.Contains(s.P.Labels, l) {
			return Classifier{}, errors.New("通道名称未在本项目中定义")
		}
	}
	if kind == "ICM3" {
		m, e := model.Parse("BOSCH.BIN", b)
		if e != nil || m.Example || !slices.Equal(m.Labels, names) {
			return Classifier{}, errors.New("请使用本项目实际训练的博世分类配置，不可将原厂通用参考配置作为自训模型")
		}
	} else if kind == "ICL1" {
		m, e := model.UnpackLocal(b)
		if e != nil || !slices.Equal(m.Labels, names) {
			return Classifier{}, errors.New("本地模型包异常")
		}
	} else {
		return Classifier{}, errors.New("未知模型类型")
	}
	k := id()
	c := Classifier{Key: k, Kind: kind, ModelID: fmt.Sprintf("%08X", binary.LittleEndian.Uint32(b[len(b)-4:])), Training: x.ID, SHA256: hp.Digest(b), Channels: slices.Clone(names), Created: time.Now().UTC(), Target: s.P.Target, Bytes: len(b)}
	d := s.pathForModel(k)
	if e := os.Mkdir(d, 0700); e != nil {
		return Classifier{}, e
	}
	if e := WriteNew(filepath.Join(d, "model.bin"), b); e != nil {
		return Classifier{}, e
	}
	if e := writeJSON(filepath.Join(d, "info.json"), c, false); e != nil {
		return Classifier{}, e
	}
	return c, nil
}
func (s *Store) Models() []Classifier {
	es, _ := os.ReadDir(filepath.Join(s.Dir(), "models"))
	var ms []Classifier
	for _, d := range es {
		if !d.IsDir() {
			continue
		}
		m, _, e := s.Model(d.Name())
		if e == nil {
			ms = append(ms, m)
		}
	}
	sort.Slice(ms, func(i, j int) bool { return ms[i].Created.After(ms[j].Created) })
	return ms
}
func (s *Store) Model(k string) (Classifier, []byte, error) {
	var m Classifier
	if !idRE.MatchString(k) {
		return m, nil, errors.New("请选择模型")
	}
	dir := s.pathForModel(k)
	if read(filepath.Join(dir, "info.json"), &m) != nil || m.Key != k || m.Target < 50 || m.Target > 99 || model.Names(m.Channels) != nil || len(m.Channels) != len(s.P.Labels) {
		return Classifier{}, nil, errors.New("模型元数据不匹配")
	}
	for _, l := range m.Channels {
		if !slices.Contains(s.P.Labels, l) {
			return Classifier{}, nil, errors.New("模型类别与当前项目不符")
		}
	}
	b, e := fileBytes(filepath.Join(dir, "model.bin"), model.Size)
	if e != nil || len(b) < 4 || hp.Digest(b) != m.SHA256 || len(b) != m.Bytes || m.Kind != string(b[:4]) || fmt.Sprintf("%08X", binary.LittleEndian.Uint32(b[len(b)-4:])) != m.ModelID {
		return Classifier{}, nil, errors.New("模型文件与收据不匹配")
	}
	if m.Kind == "ICL1" {
		a, e := model.UnpackLocal(b)
		if e != nil || !slices.Equal(a.Labels, m.Channels) {
			return Classifier{}, nil, errors.New("本地模型参数错误")
		}
	} else {
		a, e := model.Parse("BOSCH.BIN", b)
		if e != nil || m.Kind != "ICM3" || a.Example || !slices.Equal(a.Labels, m.Channels) {
			return Classifier{}, nil, errors.New("博世模型包错误")
		}
	}
	return m, b, nil
}
func (s *Store) ImportBosch(k string, m model.Model, names []string, runner Runner) (Classifier, error) {
	x, e := s.loadTraining(k)
	if e != nil {
		return Classifier{}, e
	}
	if m.Example {
		return Classifier{}, errors.New("原厂示例仅供联调，请导入用项目数据训练的分类配置")
	}
	if runner == nil {
		return Classifier{}, errors.New("请选择本机的原厂 BSEC 库")
	}
	b, e := m.Package(names)
	if e != nil {
		return Classifier{}, e
	}
	if _, e = s.verify(x); e != nil {
		return Classifier{}, e
	}
	rep, e := runner(m.Data, len(names), nil)
	if e != nil {
		return Classifier{}, e
	}
	if rep.Error != "" {
		return Classifier{}, errors.New(rep.Error)
	}
	if rep.Version != "3.3.0.1" {
		return Classifier{}, errors.New("未通过目标版本 BSEC 验证")
	}
	return s.InstallModel(*x, "ICM3", names, b)
}
func (s *Store) verify(x *Training) ([]Local, error) {
	sums, e := fileBytes(filepath.Join(x.Path, "SHA256SUMS"), 8<<20)
	if e != nil || hp.Digest(sums) != x.Digest {
		return nil, errors.New("训练快照摘要不符")
	}
	for _, line := range strings.Split(strings.TrimSuffix(string(sums), "\n"), "\n") {
		sha, name, ok := strings.Cut(line, "  ")
		if !ok || !filepath.IsLocal(name) {
			return nil, errors.New("训练索引异常")
		}
		b, e := fileBytes(filepath.Join(x.Path, filepath.FromSlash(name)), 16<<20)
		if e != nil || hp.Digest(b) != sha {
			return nil, errors.New("导出的训练文件已更改或被移动，请核对训练来源")
		}
	}
	var all []Local
	for _, batch := range x.Batches {
		z, e := s.Load(batch.ID)
		if e != nil || z.Record.RawSHA != batch.RawSHA || z.Record.Plan.Role != "train" || z.Record.Plan.Label != batch.Label || z.Record.Plan.Trim != batch.Start || z.Record.Summary.SignalID != batch.Signal ||
			hp.Digest([]byte(s.P.ID + "/" + cleanKey(z.Record.Plan.Group)))[:16] != batch.Group || len(z.Raw)-batch.Start != batch.Count {
			return nil, errors.New("原始训练数据已变化")
		}
		all = append(all, z)
	}
	return all, nil
}
func (s *Store) Fit() (Classifier, error) {
	v := s.View()
	for i, n := range v.GroupsTrain {
		if n < 2 {
			return Classifier{}, fmt.Errorf("%s 需要至少两件独立训练样本", s.P.Labels[i])
		}
	}
	x, e := s.Export()
	if e != nil {
		return Classifier{}, e
	}
	all, e := s.verify(&x)
	if e != nil {
		return Classifier{}, e
	}
	var groups []model.TrainGroup
	ix := map[string]int{}
	for _, z := range all {
		p := z.Record.Plan
		k := cleanKey(p.Group)
		i, ok := ix[k]
		if !ok {
			i = len(groups)
			ix[k] = i
			groups = append(groups, model.TrainGroup{Label: p.Label})
		}
		groups[i].Values = append(groups[i].Values, z.Raw[p.Trim:]...)
	}
	m, e := model.Fit(s.P.Labels, groups)
	if e != nil {
		return Classifier{}, e
	}
	payload, e := m.Package()
	if e != nil {
		return Classifier{}, e
	}
	return s.InstallModel(x, "ICL1", m.Labels, payload)
}
func (s *Store) previous() map[string]string {
	seen := map[string]string{}
	es, _ := os.ReadDir(filepath.Join(s.Dir(), "checks"))
	for _, f := range es {
		if f.IsDir() || !strings.HasSuffix(f.Name(), ".json") {
			continue
		}
		var v Validation
		if read(filepath.Join(s.Dir(), "checks", f.Name()), &v) != nil {
			continue
		}
		for _, d := range v.Evidence {
			if a, ok := seen[d.ID]; ok && a != v.Model.SHA256 {
				seen[d.ID] = "mixed"
			} else {
				seen[d.ID] = v.Model.SHA256
			}
		}
	}
	return seen
}
func (s *Store) Evaluate(k string, runner Runner) (Validation, error) {
	m, b, e := s.Model(k)
	if e != nil {
		return Validation{}, e
	}
	x, e := s.loadTraining(m.Training)
	if e != nil {
		return Validation{}, e
	}
	train, e := s.verify(x)
	if e != nil {
		return Validation{}, e
	}
	v := Validation{Model: m, Checked: time.Now().UTC()}
	taken := map[[10]uint32]bool{}
	groups := map[string]string{}
	for _, z := range train {
		for t := range features(z.Raw) {
			taken[t] = true
		}
		groups[cleanKey(z.Record.Plan.Group)] = "train"
	}
	prior := s.previous()
	var samples [][]hp.Cycle
	var startOK []bool
	testDates := map[string]bool{}
	var ntrain = make([]int, len(m.Channels))
	for _, r := range x.Batches {
		ntrain[r.Label] += r.Count
	}
	for _, r := range s.list() {
		if r.Issue != "" {
			v.Skipped++
			continue
		}
		p := r.Plan
		if p.Role != "test" && p.Role != "unknown" {
			continue
		}
		g := cleanKey(p.Group)
		if groups[g] == "train" {
			return Validation{}, errors.New("发现训练和验证共用实物，结果作废")
		}
		if groups[g] != "" {
			v.Repeats++
			continue
		}
		groups[g] = p.Role
		z, e := s.Load(r.ID)
		if e != nil {
			return Validation{}, e
		}
		for t := range features(z.Raw) {
			if taken[t] {
				return Validation{}, errors.New("验证集出现已用指纹，结果作废")
			}
			taken[t] = true
		}
		if old, ok := prior[r.ID]; ok && old != m.SHA256 {
			v.Reused++
			continue
		}
		// The first registered recording is pre-selected. Never cherry-pick a
		// successful later segment or pool votes across gaps or specimens.
		sub, ok := policyWindow(z.Raw, m.Kind == "ICM3", m.ModelID == "3542FB99")
		if len(sub) == 0 {
			sub = z.Raw[:1]
		}
		samples = append(samples, sub)
		startOK = append(startOK, ok)
		if r.Origin == "USB" {
			testDates[r.Created.Local().Format("2006-01-02")] = true
		}
		v.Evidence = append(v.Evidence, Decision{ID: r.ID, Truth: p.Label, Guess: -1})
	}
	if len(samples) == 0 {
		return Validation{}, errors.New("还没有全新的独立验证样本，请用未参加训练的实物采一批，选择独立验证")
	}
	var results []model.Result
	if m.Kind == "ICL1" {
		z, e := model.UnpackLocal(b)
		if e != nil {
			return Validation{}, e
		}
		for _, cs := range samples {
			results = append(results, z.Run(cs))
		}
	} else {
		if runner == nil {
			return Validation{}, errors.New("请选择本机的 BSEC 库")
		}
		cfg, e := model.Parse("BOSCH.BIN", b)
		if e != nil {
			return Validation{}, e
		}
		rep, e := runner(cfg.Data, len(m.Channels), samples)
		if e != nil {
			return Validation{}, e
		}
		if rep.Error != "" {
			return Validation{}, errors.New(rep.Error)
		}
		if rep.Conditioned != (m.ModelID == "3542FB99") || rep.Version != "3.3.0.1" || len(rep.Runs) != len(samples) {
			return Validation{}, errors.New("博世回放报告不完整")
		}
		results = rep.Runs
	}
	for i, r := range results {
		d := &v.Evidence[i]
		if !startOK[i] {
			d.Incomplete = true
			d.Reason = "缺少起始周期或超过板上时限"
			continue
		}
		minEvidence := 5
		if m.Kind == "ICM3" && m.ModelID == "3542FB99" {
			minEvidence = 12
		}
		d.Incomplete = r.Predicted < 0 && len(r.Votes) < minEvidence
		if r.Predicted >= 0 {
			if r.Predicted >= len(m.Channels) {
				return Validation{}, errors.New("通道越界")
			}
			d.Guess = slices.Index(s.P.Labels, m.Channels[r.Predicted])
			if d.Guess < 0 {
				return Validation{}, errors.New("模型类别与项目不匹配")
			}
		}
		d.Reason = r.Reason
		d.Cycles = len(r.Votes)
	}
	v.Stats, e = Score(s.P.Labels, m.Target, v.Evidence)
	if e != nil {
		return Validation{}, e
	}
	if s.P.Background < 0 {
		v.Notes = append(v.Notes, "尚无环境背景类别")
	}
	if v.Stats.Unknown == 0 {
		v.Notes = append(v.Notes, "未验证类别之外的干扰物")
	}
	if len(testDates) < 2 {
		v.Notes = append(v.Notes, "验证记录未跨两个采集日，需另日复测")
	}
	if v.Skipped > 0 {
		v.Notes = append(v.Notes, "存在被隔离的异常样本")
	}
	for i, n := range ntrain {
		if n < 50 {
			v.Notes = append(v.Notes, s.P.Labels[i]+" 训练不足 50 轮")
		}
	}
	coverage, warnings := conditions(s.P.Labels, train)
	for _, warning := range warnings {
		if strings.Contains(warning, "没有交集") {
			v.Notes = append(v.Notes, warning)
		}
	}
	if v.Stats.UnknownIncomplete > 0 {
		v.Notes = append(v.Notes, fmt.Sprintf("有 %d 件干扰样本缺少完整的判定机会，已计入误接收风险上限", v.Stats.UnknownIncomplete))
	}
	for _, f := range coverage {
		if f.Groups < 2 {
			v.Notes = append(v.Notes, f.Label+" 缺少独立训练实物")
		}
		if f.Longest < 2 {
			v.Notes = append(v.Notes, f.Label+" 缺少连续训练指纹")
		}
	}
	v.Eligible = v.Stats.Passed && len(v.Notes) == 0
	v.Cohort, e = s.cohortDigest()
	if e != nil {
		return Validation{}, e
	}
	v.Digest, e = s.validationDigest(x, v)
	if e != nil {
		return Validation{}, e
	}
	if e = writeJSON(filepath.Join(s.Dir(), "checks", id()+".json"), v, false); e != nil {
		return Validation{}, e
	}
	return v, nil
}
func (s *Store) LastCheck(k string) *Validation {
	var newest *Validation
	ds, _ := os.ReadDir(filepath.Join(s.Dir(), "checks"))
	for _, d := range ds {
		if d.IsDir() {
			continue
		}
		var v Validation
		if read(filepath.Join(s.Dir(), "checks", d.Name()), &v) == nil && v.Model.Key == k && (newest == nil || v.Checked.After(newest.Checked)) {
			newest = &v
		}
	}
	if newest != nil {
		if e := s.current(*newest); e != nil {
			newest.Eligible = false
			newest.Notes = append(newest.Notes, e.Error())
		}
	}
	return newest
}
func EqualFile(path string, b []byte) bool {
	x, e := fileBytes(path, int64(len(b)))
	return e == nil && bytes.Equal(x, b)
}

// Re-open the immutable inputs and re-evaluate the summary before a past
// report can qualify a deployment. These are local integrity checks, not a
// digital signature or a claim about the truth of user-supplied labels.
func (s *Store) validationDigest(x *Training, v Validation) (string, error) {
	batch := *x
	batch.Path = ""
	v.Digest = ""
	var evidence []Record
	for _, d := range v.Evidence {
		z, e := s.Load(d.ID)
		if e != nil {
			return "", e
		}
		if z.Record.Plan.Label != d.Truth || (z.Record.Plan.Role != "test" && z.Record.Plan.Role != "unknown") {
			return "", errors.New("验证用途或真实类别已变化")
		}
		evidence = append(evidence, z.Record)
	}
	raw, e := json.Marshal([]any{batch, v, evidence})
	if e != nil {
		return "", e
	}
	if v.Model.Kind == "ICM3" && v.Model.ModelID == "3542FB99" {
		raw = append(raw, []byte("policy-313-6-65-138-110")...)
	}
	return hp.Digest(raw), nil
}
func (s *Store) current(v Validation) error {
	m, _, e := s.Model(v.Model.Key)
	stale := errors.New("验证记录有变化，请重新运行独立验证")
	if e != nil || m.SHA256 != v.Model.SHA256 || m.Target != v.Model.Target || m.Training != v.Model.Training || !slices.Equal(m.Channels, v.Model.Channels) {
		return stale
	}
	x, e := s.loadTraining(m.Training)
	if e != nil {
		return stale
	}
	if _, e = s.verify(x); e != nil {
		return e
	}
	cohort, e := s.cohortDigest()
	if e != nil || cohort != v.Cohort {
		return errors.New("验证样本已变，请重新评估本模型")
	}
	hash, e := s.validationDigest(x, v)
	if e != nil || hash != v.Digest {
		return stale
	}
	metrics, e := Score(s.P.Labels, m.Target, v.Evidence)
	if e != nil || !reflect.DeepEqual(metrics, v.Stats) || v.Eligible != (v.Stats.Passed && len(v.Notes) == 0) {
		return stale
	}
	if v.Eligible {
		for _, r := range s.list() {
			if r.Issue != "" {
				return errors.New("发现异常批次，请先核实样本库")
			}
			if (r.Plan.Role == "test" || r.Plan.Role == "unknown") && r.Created.After(v.Checked) {
				return errors.New("本次验证后有新样本，请纳入后再验证")
			}
		}
	}
	return nil
}

func (s *Store) CheckSource(m Classifier) error {
	x, e := s.loadTraining(m.Training)
	if e != nil {
		return e
	}
	_, e = s.verify(x)
	return e
}
