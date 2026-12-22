package lab

import (
	"fmt"
	"math"
	"os"
	"path/filepath"
)

// Descriptive only. No calibration, training, voting, or change to device data.
// Compare a matched heater index across the same number of independent training
// groups. A missing observation must not make one class easier to match.
type startRef struct {
	label int
	steps [4][10]uint32
}

func (s *Store) CompareStart(start [4][10]uint32, channel int) string {
	if len(s.P.Labels) != 2 || channel < 0 || channel > 1 {
		return ""
	}
	var refs []startRef
	groups := map[string]bool{}
	signals := map[string]bool{}
	var board, sensor uint32
	dirs, e := os.ReadDir(filepath.Join(s.Dir(), "records"))
	if e != nil {
		return ""
	}
	for _, d := range dirs {
		if !d.IsDir() || !idRE.MatchString(d.Name()) {
			continue
		}
		var meta Record
		if read(filepath.Join(s.recordPath(d.Name()), "sample.json"), &meta) != nil {
			return ""
		}
		if meta.Plan.Role != "train" {
			continue
		}
		item, e := s.Load(d.Name())
		if e != nil || item.Record.Plan.Role != "train" {
			return ""
		}
		p := item.Record.Plan
		if p.Trim != 0 || p.Label < 0 || p.Label >= len(s.P.Labels) || p.Group == "" || groups[p.Group] || signals[item.Record.Summary.SignalID] {
			return ""
		}
		groups[p.Group] = true
		signals[item.Record.Summary.SignalID] = true
		if len(refs) == 0 {
			board, sensor = p.Board, p.Sensor
		}
		if p.Board != board || p.Sensor != sensor {
			return ""
		}
		r := startRef{}
		switch s.P.Labels[p.Label] {
		case "空气":
			r.label = 0
		case "香薰":
			r.label = 1
		default:
			return ""
		}
		for _, c := range item.Raw {
			if c.Seq > 4 {
				break
			}
			if c.Seq == 0 {
				return ""
			}
			for j, v := range c.P {
				r.steps[c.Seq-1][j] = v.Ohms
			}
		}
		refs = append(refs, r)
	}
	return compareRefs(start, refs, channel)
}

// Log-level distance and centered log-shape distance use all ten steps.
// Both are symmetric in the operands. Do not interpret either as confidence.
func startDistance(x, y [10]uint32) (float64, float64, bool) {
	var total, square float64
	for j, v := range x {
		if v == 0 || y[j] == 0 {
			return 0, 0, false
		}
		z := math.Log(float64(v) / float64(y[j]))
		total += z
		square += z * z
	}
	return square, math.Max(0, square-total*total/10), true
}

func compareRefs(start [4][10]uint32, refs []startRef, channel int) string {
	var count [2]int
	for _, r := range refs {
		count[r.label]++
	}
	if count[0] < 2 || count[0] != count[1] || channel < 0 || channel > 1 {
		return ""
	}
	var cols [2][2]int
	n := 0
row:
	for i, x := range start {
		best := [2][2]float64{{math.Inf(1), math.Inf(1)}, {math.Inf(1), math.Inf(1)}}
		for _, r := range refs {
			a, b, ok := startDistance(x, r.steps[i])
			if !ok {
				continue row
			}
			best[0][r.label] = math.Min(best[0][r.label], a)
			best[1][r.label] = math.Min(best[1][r.label], b)
		}
		n++
		for k, row := range best {
			if math.Abs(row[0]-row[1]) < 1e-12 {
				continue
			}
			if row[0] < row[1] {
				cols[k][0]++
			} else {
				cols[k][1]++
			}
		}
	}
	if n < 2 {
		return "同序号的预热数据不足，未比较气阻。"
	}
	note := "预热对照不能验证最终类别。"
	if cols[0][1-channel]*2 > n || cols[1][1-channel]*2 > n {
		note = "预热指纹与板端结果有分歧。"
	}
	return fmt.Sprintf("%s 与本项目每类 %d 批训练样本按序号比较，%d 轮中，气阻值更接近空气 %d 轮、香薰 %d 轮，曲线形状更接近空气 %d 轮、香薰 %d 轮。只作对照。", note, count[0], n, cols[0][0], cols[0][1], cols[1][0], cols[1][1])
}
