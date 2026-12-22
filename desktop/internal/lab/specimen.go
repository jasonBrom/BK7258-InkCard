package lab

// Optional independent cross-check of AI-Studio specimen exports. Match all
// ten original gas, climate and time values. Never rewrite the training CSV,
// infer a class from a specimen name, or count a duplicate export as data.
import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"strings"
	"time"

	"inkcard.local/studio/internal/hp"
)

type SpecFile struct {
	File, Hash, Version                              string
	Matched, Dropped, Duplicate, Foreign, Incomplete int
	Labels                                           []string
	RelativeTime                                     bool
	OffsetMS                                         uint32
}
type SpecReport struct {
	Training, Manifest                                                string
	Time                                                              time.Time
	Files                                                             []SpecFile
	Expected, Matched, Dropped, Duplicate, Foreign, Incomplete, Mixed int
	Complete                                                          bool
}
type specimenFile struct {
	Meta struct{ AppVersion string }
	Data struct {
		BoardType      struct{ Uid string }
		Sensors        []struct{ ID, Index int }
		HeaterProfiles []struct {
			ID, TimeBase int
			UID          string
			Steps        []struct{ Temperature, Duration int }
		}
		DutyCycleProfiles []struct {
			ID, ScanningCycles, SleepingCycles int
			UID                                string
		}
		SensorConfigs []struct{ SensorID, HeaterProfileID, DutyCycleProfileID int }
		Cycles        []struct {
			ID, UUID json.RawMessage
			Dropped  *bool
		}
		DataColumns        []struct{ Key string }
		SpecimenDataPoints [][]json.RawMessage
	}
}
type gasKey struct {
	MS [10]uint32
	G  [10]uint32
}
type climateKey struct {
	TC [10]int16
	RH [10]uint16
	Pa [10]uint32
}
type specKey struct {
	gasKey
	climateKey
}
type marked struct {
	fill            uint16
	key             specKey
	failed, dropped bool
}

func cycleKey(c hp.Cycle) specKey {
	var k specKey
	for i, x := range c.P {
		k.MS[i] = x.MS
		k.G[i] = x.Ohms
		k.TC[i] = x.CentiC
		k.RH[i] = x.CentiRH
		k.Pa[i] = x.Pa
	}
	return k
}
func fieldID(b json.RawMessage) string {
	x := strings.Trim(string(b), `"`)
	if x == "" || x == "null" || len(x) > 128 {
		return ""
	}
	return x
}

type sampleOrigin struct {
	Offset    uint32
	Batch     int
	Ambiguous bool
}
type originIndex struct {
	start map[specKey]sampleOrigin
	batch map[specKey]int
}

// AI-Studio Desktop 3.2.1 writes a zero-based timeline for a specimen.
// Only accept a start already known to the training data. All other cycles
// in that file must resolve with the same millisecond offset and batch.
func relativeKey(k specKey) (specKey, bool) {
	base := k.MS[0]
	var previous uint32
	for i, t := range k.MS {
		if t < base || i > 0 && t <= previous {
			return specKey{}, false
		}
		previous = t
		k.MS[i] = t - base
	}
	return k, true
}
func (idx originIndex) addStart(k specKey, batch int) {
	u, ok := relativeKey(k)
	if !ok {
		return
	}
	_, exists := idx.start[u]
	idx.start[u] = sampleOrigin{Offset: k.MS[0], Batch: batch, Ambiguous: exists}
}
func (x *specimenFile) knownProfile() bool {
	d := &x.Data
	if x.Meta.AppVersion != "3.2.1" || len(d.Sensors) != 1 || d.Sensors[0].Index != 0 ||
		len(d.SensorConfigs) != 1 || len(d.HeaterProfiles) != 1 || len(d.DutyCycleProfiles) != 1 {
		return false
	}
	h, q, s := d.HeaterProfiles[0], d.DutyCycleProfiles[0], d.SensorConfigs[0]
	if h.UID != "heater_354" || h.TimeBase != 140 || len(h.Steps) != hp.Points || q.UID != "duty_1" || q.ScanningCycles != 1 || q.SleepingCycles != 0 ||
		s.SensorID != d.Sensors[0].ID || s.HeaterProfileID != h.ID || s.DutyCycleProfileID != q.ID {
		return false
	}
	for k, v := range h.Steps {
		if hp.Vector[k] != ([2]int{v.Temperature, v.Duration}) {
			return false
		}
	}
	return true
}
func (f *SpecFile) assess(b []byte, labels []string, records map[specKey]int, accepted map[specKey]bool, origins originIndex) error {
	var x specimenFile
	if json.Unmarshal(bytes.TrimPrefix(b, []byte{239, 187, 191}), &x) != nil {
		return errors.New("样本文件不是受支持的 JSON")
	}
	data := x.Data
	if data.BoardType.Uid != "board_690" || len(data.Cycles) == 0 || len(data.SpecimenDataPoints) == 0 {
		return errors.New("需要 BME690 的样本、周期和原始测点")
	}
	f.Hash = hp.Digest(b)
	f.Version = x.Meta.AppVersion
	fields := map[string]int{}
	for i, v := range data.DataColumns {
		if _, ok := fields[v.Key]; ok || v.Key == "" {
			return errors.New("样本列重复或缺少列名")
		}
		fields[v.Key] = i
	}
	req := []string{"cycle_step_index", "timestamp_since_poweron", "resistance_gassensor", "temperature", "pressure", "relative_humidity", "error_code", "cycle_id"}
	for _, key := range req {
		if _, ok := fields[key]; !ok {
			return errors.New("样本缺少字段 " + key)
		}
	}
	var cycles []*marked
	aliases := map[string]*marked{}
	for _, c := range data.Cycles {
		if c.Dropped == nil {
			return errors.New("样本缺少周期剔除标志")
		}
		z := &marked{dropped: *c.Dropped}
		cycles = append(cycles, z)
		count := 0
		for _, raw := range []json.RawMessage{c.ID, c.UUID} {
			if id := fieldID(raw); id != "" {
				if _, ok := aliases[id]; ok {
					return errors.New("周期编号重复")
				}
				aliases[id] = z
				count++
			}
		}
		if count == 0 {
			return errors.New("缺少周期编号")
		}
	}
	for _, row := range data.SpecimenDataPoints {
		if len(row) != len(fields) {
			return errors.New("样本列数不一致")
		}
		z := aliases[fieldID(row[fields["cycle_id"]])]
		if z == nil {
			return errors.New("测点对应未知周期")
		}
		var a [7]float64
		for i, key := range req[:7] {
			v := row[fields[key]]
			if string(v) == "null" || json.Unmarshal(v, &a[i]) != nil {
				return errors.New("无效测点 " + key)
			}
		}
		j, ms, g, t, p, rh, n := a[0], a[1], a[2], a[3], a[4], a[5], a[6]
		if j < 0 || j >= 10 || j != math.Trunc(j) || ms < 0 || ms > math.MaxUint32 || ms != math.Trunc(ms) || g <= 0 || g > 110000000 || g != math.Trunc(g) ||
			t < -40 || t > 85 || p < 300 || p > 1100 || rh < 0 || rh > 100 || n != 0 {
			z.failed = true
			continue
		}
		step := int(j)
		if z.fill&(1<<step) != 0 {
			z.failed = true
			continue
		}
		z.fill |= 1 << step
		z.key.MS[step] = uint32(ms)
		z.key.G[step] = uint32(g)
		z.key.TC[step] = int16(math.Round(t * 100))
		z.key.Pa[step] = uint32(math.Round(p * 100))
		z.key.RH[step] = uint16(math.Round(rh * 100))
	}
	origin := sampleOrigin{}
	if x.knownProfile() {
		for _, z := range cycles {
			if z.key.MS[0] != 0 || z.fill != 1023 || z.failed || z.dropped {
				continue
			}
			if f.RelativeTime {
				return errors.New("样本含有多个零时刻，无法确定时间基准")
			}
			o, found := origins.start[z.key]
			if !found || o.Ambiguous {
				continue
			}
			origin = o
			f.RelativeTime = true
			f.OffsetMS = o.Offset
		}
	}
	used := make([]bool, len(labels))
	for _, z := range cycles {
		if z.dropped {
			f.Dropped++
			continue
		}
		if z.failed || z.fill != 1023 {
			f.Incomplete++
			continue
		}
		if f.RelativeTime {
			overflow := false
			for i, ms := range z.key.MS {
				if ms > math.MaxUint32-origin.Offset {
					overflow = true
					break
				}
				z.key.MS[i] = ms + origin.Offset
			}
			if overflow || origins.batch[z.key] != origin.Batch {
				f.Foreign++
				continue
			}
		}
		label, ok := records[z.key]
		if !ok {
			f.Foreign++
			continue
		}
		used[label] = true
		if accepted[z.key] {
			f.Duplicate++
			continue
		}
		accepted[z.key] = true
		f.Matched++
	}
	for i, on := range used {
		if on {
			f.Labels = append(f.Labels, labels[i])
		}
	}
	return nil
}

func (s *Store) CheckSpecimens(training string, paths []string) (SpecReport, error) {
	var a SpecReport
	if len(paths) == 0 || len(paths) > 1024 {
		return a, errors.New("请选择 1–1024 份博世导出的样本")
	}
	x, e := s.loadTraining(training)
	if e != nil {
		return a, e
	}
	src, e := s.verify(x)
	if e != nil {
		return a, e
	}
	a.Training = x.ID
	a.Manifest = x.Digest
	a.Time = time.Now().UTC()
	records := map[specKey]int{}
	origins := originIndex{start: map[specKey]sampleOrigin{}, batch: map[specKey]int{}}
	for group, v := range src {
		run := v.Raw[v.Record.Plan.Trim:]
		for i, c := range run {
			k := cycleKey(c)
			if _, ok := records[k]; ok {
				return a, errors.New("训练快照中存在无法区分的测量周期")
			}
			records[k] = v.Record.Plan.Label
			origins.batch[k] = group + 1
			if i == 0 || hp.Boundary(run[i-1], c) != "" {
				origins.addStart(k, group+1)
			}
		}
	}
	a.Expected = len(records)
	accepted := map[specKey]bool{}
	totalBytes := 0
	for _, p := range paths {
		if !strings.EqualFold(filepath.Ext(p), ".bmespecimen") {
			return a, errors.New("请选用 .bmespecimen 文件")
		}
		b, e := fileBytes(p, 16<<20)
		if e != nil {
			return a, e
		}
		totalBytes += len(b)
		if totalBytes > 256<<20 {
			return a, errors.New("样本文件总量超过 256 MiB")
		}
		f := SpecFile{File: filepath.Base(p)}
		if e = f.assess(b, x.Labels, records, accepted, origins); e != nil {
			return a, fmt.Errorf("%s · %w", f.File, e)
		}
		a.Matched += f.Matched
		a.Dropped += f.Dropped
		a.Duplicate += f.Duplicate
		a.Incomplete += f.Incomplete
		a.Foreign += f.Foreign
		if len(f.Labels) > 1 {
			a.Mixed++
		}
		a.Files = append(a.Files, f)
	}
	a.Complete = a.Matched == a.Expected && a.Expected > 0 && a.Mixed+a.Dropped+a.Duplicate+a.Foreign+a.Incomplete == 0
	dir := filepath.Join(s.Dir(), "audits")
	if e := os.MkdirAll(dir, 0700); e != nil {
		return a, e
	}
	return a, writeJSON(filepath.Join(dir, id()+".json"), a, false)
}
