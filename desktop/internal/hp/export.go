package hp

import (
	"archive/zip"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"sort"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"
)

type object = map[string]any
type Export struct {
	Files         map[string][]byte
	Pairs, Cycles int
}
type Specimen struct {
	Batch                  int // J017 segment for filenames only. Do not change the physical group ID.
	Cycles                 []Cycle
	Labels                 [4]string
	Firmware, Group, Class string
	Trim                   int // remove a pre-declared number of initial accepted cycles
}

var Neutral = [4]string{"未标记", "标记一", "标记二", "标记三"}

// These are recorder event markers. Labels have no relation to the order of
// output channels in an exported BSEC classifier.
func validateLabels(tags [4]string) error {
	seen := map[string]bool{}
	for _, l := range tags {
		if l == "" || !utf8.ValidString(l) || utf8.RuneCountInString(l) > 32 || strings.TrimSpace(l) != l || strings.IndexFunc(l, unicode.IsControl) >= 0 || seen[l] {
			return errors.New("标记名称应为 1–32 个字符，不能为空或重名")
		}
		seen[l] = true
	}
	return nil
}

func fields() []object {
	cols := [][4]string{
		{"Sensor Index", "", "integer", "sensor_index"},
		{"Sensor ID", "", "integer", "sensor_id"},
		{"Time Since PowerOn", "Milliseconds", "integer", "timestamp_since_poweron"},
		{"Real time clock", "Unix Timestamp: seconds since Jan 01 1970. (UTC); 0 = missing", "integer", "real_time_clock"},
		{"Temperature", "DegreesCelcius", "float", "temperature"},
		{"Pressure", "Hectopascals", "float", "pressure"},
		{"Relative Humidity", "Percent", "float", "relative_humidity"},
		{"Resistance Gassensor", "Ohms", "float", "resistance_gassensor"},
		{"Heater Profile Step Index", "", "integer", "heater_profile_step_index"},
		{"Scanning Mode Enabled", "", "boolean", "scanning_enabled"},
		{"Scanning Cycle Index", "", "integer", "scanning_cycle_index"},
		{"Label Tag", "", "integer", "label_tag"},
		{"Error Code", "", "integer", "error_code"}}
	var f []object
	for i, x := range cols {
		f = append(f, object{"colId": i + 1, "name": x[0], "unit": x[1], "format": x[2], "key": x[3]})
	}
	return f
}
func config(now time.Time) (object, object) {
	h := object{"dateCreated_ISO": now.UTC().Format("2006-01-02T15:04:05.000Z"), "appVersion": "1.0.1", "boardType": "board_690", "boardMode": "heater_profile_exploration", "boardLayout": "grouped"}
	b := object{
		"heaterProfiles":       []object{{"id": "heater_354", "timeBase": 140, "temperatureTimeVectors": Vector}},
		"dutyCycleProfiles":    []object{{"id": "duty_1", "numberScanningCycles": 1, "numberSleepingCycles": 0}},
		"sensorConfigurations": []object{{"sensorIndex": 0, "heaterProfile": "heater_354", "dutyCycleProfile": "duty_1"}}}
	return h, b
}

// Pack preserves measurements, RTC=0, physical tags, and the original device
// timeline. Runs are split on any gap. Never turn 4-temperature scans into training data.
func Pack(src []Specimen, now time.Time) (Export, error) {
	return pack(src, now, false, false)
}

// PackSessions is for raw HP-354 imports that accept real gaps. A file is one
// measurement session, never a concatenation of specimens. Sequence numbers
// do not exist in .bmerawdata. Preserve their mapping in the audit sidecar.
func PackSessions(src []Specimen, now time.Time) (Export, error) {
	return pack(src, now, true, false)
}

func sameClock(a, b Cycle) bool {
	if a.Source != b.Source || a.Tag != b.Tag || b.Seq <= a.Seq || b.P[0].MS <= a.P[9].MS {
		return false
	}
	if b.Seq == a.Seq+1 {
		return Boundary(a, b) == ""
	}
	// A rejected physical cycle advances 77 FIFO ticks on HP-354. Both the
	// modulo-256 counter and the elapsed time must agree with the recorded
	// sequence gap. Allow 3% drift over skipped cycles and normal step jitter.
	skipped := int64(b.Seq-a.Seq-1) * CycleMS
	ticks := int64(Vector[0][1])
	diff := int64(b.P[0].MS) - int64(a.P[9].MS) - skipped - ticks*140
	limit := 115 + ticks*140/8 + skipped*3/100
	return b.P[0].Index-a.P[9].Index == byte(ticks+skipped/140) && diff >= -limit && diff <= limit
}

// ArchiveSession mirrors the device's unique board/session seed and full, untrimmed data.
func ArchiveSession(s Specimen, now time.Time) (Export, error) {
	s.Trim = 0
	return pack([]Specimen{s}, now, true, true)
}
func pack(src []Specimen, now time.Time, sessions, mirror bool) (Export, error) {
	x := Export{Files: map[string][]byte{}}
	var total [4]int
	var sections []object
	var rows, trimmed, missing int
	if len(src) == 0 {
		return x, errors.New("需要至少一批合格指纹")
	}
	head, body := config(now)
	add := func(name string, j any) error {
		if _, ok := x.Files[name]; ok {
			return errors.New("重复输出文件")
		}
		b, e := json.Marshal(j)
		if e == nil {
			x.Files[name] = b
		}
		return e
	}
	if err := add("BoardConfiguration.bmeconfig", object{"configHeader": head, "configBody": body}); err != nil {
		return x, err
	}
	seen := map[Source]bool{}
	signals := map[string]bool{}
	for _, sample := range src {
		if sample.Labels != src[0].Labels {
			return x, errors.New("标记映射不一致，请按批次单独导出")
		}
		if e := validateLabels(sample.Labels); e != nil {
			return x, e
		}
		data := sample.Cycles
		if len(data) == 0 || sample.Trim < 0 || sample.Trim >= len(data) {
			return x, errors.New("裁剪后必须有完整样本")
		}
		id := data[0].Source
		if seen[id] {
			return x, errors.New("重复的会话")
		}
		seen[id] = true
		for i, c := range data {
			if e := c.Check(); e != nil {
				return x, e
			}
			if c.Source != id || i > 0 && data[i-1].Seq >= c.Seq {
				return x, errors.New("混入其它会话或顺序异常")
			}
			if c.P[9].MS <= c.P[0].MS {
				return x, errors.New("周期内出现计时器回绕，请隔离该轮")
			}
			if sessions && i > 0 && !sameClock(data[i-1], c) {
				return x, fmt.Errorf("第 %d 轮的标记、时间或 FIFO 与物理序号不符，无法按批导出。请核对原始记录或按连续片段导出", c.Seq)
			}
		}
		z := Summarize(data)
		if signals[z.SignalID] {
			return x, errors.New("发现相同气阻序列")
		}
		signals[z.SignalID] = true
		rows += len(data) * 10
		trimmed += sample.Trim
		missing += z.Missing
		ver := sample.Firmware
		if ver == "" {
			ver = "0.0.0"
		}
		sid := fmt.Sprintf("%d-%d-%d", id.Board, id.Sensor, id.Session)
		if sample.Batch > 0 {
			sid += fmt.Sprintf("-B%03d", sample.Batch)
		}
		parts := z.Runs
		if sessions {
			parts = []Run{{From: 0, To: len(data), Reason: "按采集批次，保留原始时间间隔"}}
		}
		for _, r := range parts {
			start := max(r.From, sample.Trim)
			if start >= r.To {
				continue
			}
			run := data[start:r.To]
			first, last := run[0], run[len(run)-1]
			seed := Digest([]byte(fmt.Sprintf("%s/%d/%d", sid, first.Seq, last.Seq)))[:16]
			if mirror {
				seed = fmt.Sprintf("%08x%08x", id.Board, id.Session)
			}
			file := fmt.Sprintf("%s_Board_%d_PowerOnOff_1_%s_File_1", now.UTC().Format("2006_01_02_15_04"), id.Board, seed)
			base := func() object {
				return object{"counterPowerOnOff": 1, "seedPowerOnOff": seed, "firmwareVersion": ver, "boardId": fmt.Sprint(id.Board)}
			}
			rawHead := base()
			rawHead["counterFileLimit"] = 1
			block := make([][13]any, 0, 10*len(run))
			var counts [4]int
			for _, c := range run {
				counts[c.Tag]++
				total[c.Tag]++
				x.Cycles++
				for k, p := range c.P {
					block = append(block, [13]any{0, c.Sensor, p.MS, 0, float64(p.CentiC) / 100, float64(p.Pa) / 100, float64(p.CentiRH) / 100, p.Ohms, k, 1, 1, c.Tag, 0})
				}
			}
			raw := object{"configHeader": head, "configBody": body, "rawDataHeader": rawHead, "rawDataBody": object{"dataColumns": fields(), "dataBlock": block}}
			var labels []object
			for tag, name := range sample.Labels {
				labels = append(labels, object{"labelTag": tag, "labelName": name, "labelDescription": "InkCard · " + name})
			}
			if e := add(file+".bmerawdata", raw); e != nil {
				return x, e
			}
			labelHead := base()
			// 3.0.13 T01 negotiates the raw header only. Mirror the TF
			// label header exactly. Normal training exports use the actual version.
			if mirror && ver == "3.0.13" {
				labelHead["firmwareVersion"] = "3.0.12"
			}
			if e := add(file+".bmelabelinfo", object{"labelInfoHeader": labelHead, "labelInformation": labels}); e != nil {
				return x, e
			}
			var spans []object
			for _, span := range z.Runs {
				left, right := max(span.From, start), min(span.To, r.To)
				if left >= right {
					continue
				}
				a, b := data[left], data[right-1]
				spans = append(spans, object{"tag": a.Tag, "firstCycle": a.Seq, "firstRow": 1 + 10*(left-start), "startPowerOnMs": a.P[0].MS, "startOffsetMs": a.P[0].MS - first.P[0].MS, "cycles": right - left, "lastCycle": b.Seq, "lastRow": 10 * (right - start), "endPowerOnMs": b.P[9].MS, "endOffsetMs": b.P[9].MS - first.P[0].MS})
			}
			info := object{"file": file + ".bmerawdata", "session": sid, "sensor": id.Sensor, "firstCycle": first.Seq, "lastCycle": last.Seq, "intervals": spans, "counts": counts, "cycles": len(run), "boundary": r.Reason, "group": sample.Group, "specimen": sample.Class, "sourceSHA256": z.Digest, "rawSHA256": Digest(x.Files[file+".bmerawdata"])}
			if sessions {
				indices := make([]int, len(run))
				for i, c := range run {
					indices[i] = int(c.Seq)
				}
				info["physicalCycles"] = indices
			}
			sections = append(sections, info)
			x.Pairs++
			if x.Pairs > 500 {
				return x, errors.New("连续片段超过 500 个，请分批导出")
			}
		}
	}
	q := object{"format": "InkCard/HP354-1", "created": now.UTC(), "boardType": "board_690", "profile": "HP-354", "mode": "parallel", "rdc": []int{1, 0}, "sensorsPerBoard": 1, "rtc": false, "rowsIn": rows, "cyclesOut": x.Cycles, "counts": total, "labels": src[0].Labels, "excluded": trimmed, "missing": missing, "manifest": sections, "scope": "Continuous accepted runs only. Do not split fragments from one specimen across training and test sets. Header version 0.0.0 denotes unknown firmware."}
	if sessions {
		q["format"] = "InkCard/HP354-session-1"
		q["scope"] = "One capture per file. Accepted cycles only. Gaps in device time and physical cycle IDs are intentional. Check intervals before using any time-window features. Do not split one exposure across training and test."
	}
	return x, add("Quality.json", q)
}
func (x Export) Names() []string {
	names := make([]string, 0, len(x.Files))
	for name := range x.Files {
		names = append(names, name)
	}
	sort.Strings(names)
	return names
}
func (x Export) Zip() ([]byte, error) {
	var out bytes.Buffer
	w := zip.NewWriter(&out)
	for _, name := range x.Names() {
		f, e := w.Create(name)
		if e != nil {
			return nil, e
		}
		if _, e = f.Write(x.Files[name]); e != nil {
			return nil, e
		}
	}
	if e := w.Close(); e != nil {
		return nil, e
	}
	r, e := zip.NewReader(bytes.NewReader(out.Bytes()), int64(out.Len()))
	if e != nil || len(r.File) != len(x.Files) {
		return nil, errors.New("导出 ZIP 复核失败")
	}
	for _, f := range r.File {
		s, e := f.Open()
		if e != nil {
			return nil, e
		}
		b, e := io.ReadAll(s)
		s.Close()
		if e != nil || !bytes.Equal(b, x.Files[f.Name]) {
			return nil, errors.New("导出 ZIP 数据回读不一致")
		}
	}
	return out.Bytes(), nil
}
