//go:build windows && amd64

// Shared, diagnostics only. Must not feed formal deployment metrics.
package main

import (
	"errors"
	"fmt"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
	"inkcard.local/studio/internal/model"
	"math"
	"strings"
)

var labels = [2]string{"空气", "香薰"}

type Step struct {
	Index, Seq int
	Elapsed    string
	Reset      string
	Score      [2]int
	Eligible   bool
	Stage      string
	Vote       string
	Passed     bool
	Chosen     bool
}
type Block struct {
	Name, ID, Answer, When string
	Rows                   []Step
	OK                     bool
	Timing                 Timing
}
type Quality struct {
	Receipt, Reasons, Drifting, Flags, Note string
	ReceiptOK                               bool
	Segments, Longest                       int
	Steps                                   []Level
	Signal                                  string
	Events                                  []Diagnostic
}
type Diagnostic struct {
	Index, Seq int
	Names      string
}
type Level struct {
	Step, Heat               int
	Median, Variation, Drift string
}

// Full-record, post-hoc diagnostic only. No flags are passed to classification.
// A common shift in every heater step is kept separate from changes in shape.
func modifiedZ(xs []float64) ([]float64, bool) {
	if len(xs) < 10 {
		return nil, false
	}
	v := hp.Median(xs)
	y := make([]float64, len(xs))
	for i, x := range xs {
		y[i] = math.Abs(x - v)
	}
	mad := hp.Median(y)
	if mad < 1e-9 {
		return nil, false
	}
	for i := range y {
		y[i] *= .6744897501960817 / mad
	}
	return y, true
}
func diagnose(cs []hp.Cycle) Quality {
	s := hp.Summarize(cs)
	q := Quality{Signal: s.SignalID, Segments: len(s.Runs)}
	for _, x := range s.Runs {
		q.Longest = max(q.Longest, x.To-x.From)
	}
	q.Drifting = fmt.Sprintf("后段对比前段，第一步温度变化 %+.2f °C，相对湿度变化 %+.2f 个百分点", s.DeltaTemp, s.DeltaRH)
	if len(cs) < 2 {
		q.Drifting = "仅有一轮，无法比较首尾变化"
	}
	for i, x := range s.Median {
		q.Steps = append(q.Steps, Level{i + 1, hp.Vector[i][0], fmt.Sprintf("%.4f", x/1e6), fmt.Sprintf("%.2f%%", s.Dispersion[i]), fmt.Sprintf("%+.2f%%", s.Drift[i])})
	}
	level := make([]float64, len(cs))
	shape := make([]float64, len(cs))
	for i, c := range cs {
		a := make([]float64, hp.Points)
		for k, p := range c.P {
			a[k] = math.Log(float64(p.Ohms) / s.Median[k])
		}
		level[i] = hp.Median(a)
		for _, z := range a {
			shape[i] += (z - level[i]) * (z - level[i])
		}
		shape[i] = math.Sqrt(shape[i] / hp.Points)
	}
	x, okx := modifiedZ(level)
	y, oky := modifiedZ(shape)
	for i, c := range cs {
		var reasons []string
		if okx && x[i] > 3.5 {
			reasons = append(reasons, "整体幅度")
		}
		if oky && y[i] > 3.5 {
			reasons = append(reasons, "相对形状")
		}
		if len(reasons) > 0 {
			q.Events = append(q.Events, Diagnostic{i + 1, int(c.Seq), strings.Join(reasons, "、")})
		}
	}
	q.Flags = fmt.Sprintf("%d 轮建议复核", len(q.Events))
	if len(cs) < 10 {
		q.Flags = "不足 10 轮，跳过离群检查"
	} else if !okx || !oky {
		q.Note = "部分指标的中位绝对偏差接近零，已跳过相应检查。"
	}
	return q
}

// Firmware index counts accepted cycles, while sensor sequence includes rejections.
// The opening offset is an estimate if the board did not export the initial sweep.
func elapsed(cs []hp.Cycle, i int) uint64 {
	return uint64(uint32(cs[i].P[9].MS-cs[0].P[0].MS)) + 700 + uint64(cs[0].Seq-1)*hp.CycleMS
}
func decide(cs []hp.Cycle, vs []model.Vote) (Block, error) {
	r := Block{Answer: "未能确认", When: "未出现连续两票，或已到时间上限"}
	if len(cs) == 0 || len(cs) != len(vs) {
		return r, errors.New("样本数量和模型输出不一致")
	}
	last := -1
	for i, v := range vs {
		c := cs[i]
		t := elapsed(cs, i)
		row := Step{Index: i + 1, Seq: int(c.Seq), Elapsed: fmt.Sprintf("%.1f", float64(t)/1000), Stage: "判定中", Eligible: v.Eligible, Vote: "未达门槛", Score: [2]int{v.Score[0], v.Score[1]}}
		if i > 0 {
			row.Reset = hp.Boundary(cs[i-1], c)
			if row.Reset != "" {
				last = -1
			}
		}
		if v.Best < 0 || v.Best >= 2 || v.Seq != int(c.Seq) {
			return r, errors.New("分数通道或轮次无效")
		}
		if v.Eligible && (!v.Calibrated || v.Score[v.Best] < 750 || v.Score[0]+v.Score[1] < 995 || v.Score[0]+v.Score[1] > 1005) {
			return r, errors.New("有效票与原始分数不一致")
		}
		if !v.Calibrated {
			row.Vote = "无有效分数"
		} else if v.Eligible {
			row.Vote = labels[v.Best]
		}
		if r.OK || i >= 5 || t > 90000 {
			row.Stage = "仅观察"
		} else if !v.Eligible {
			last = -1
			row.Stage = "清票"
		} else if last == v.Best {
			r.OK = true
			r.Answer = labels[last]
			row.Chosen = true
			row.Stage = "确认"
			row.Passed = true
			r.When = fmt.Sprintf("第 %d 个有效周期，约 %s 秒", i+1, row.Elapsed)
		} else {
			last = v.Best
			row.Stage = "第一票"
			row.Passed = true
		}
		r.Rows = append(r.Rows, row)
	}
	if !r.OK && len(cs) < 5 && elapsed(cs, len(cs)-1) < 90000 {
		r.When = "录制不足五轮，截止当前仍未确认"
	}
	r.Timing = explain(cs, r)
	return r, nil
}
func replay(runner lab.Runner, cs []hp.Cycle, raw []byte, id, name string) (Block, error) {
	var b Block
	m, e := model.Parse("GASMODEL.BIN", raw)
	if e != nil {
		return b, e
	}
	if m.ID != id || len(m.Labels) != 2 || m.Labels[0] != labels[0] || m.Labels[1] != labels[1] {
		return b, errors.New("固定模型的 ID 或类别顺序不一致")
	}
	// Independent HP-354 cycles on these specific two exports have been
	// checked against contiguous segments and unchanged Cortex-M33 inference.
	samples := make([][]hp.Cycle, len(cs))
	for i := range cs {
		samples[i] = cs[i : i+1]
	}
	rep, err := runner(m.Data, 2, samples)
	if err != nil {
		return b, err
	}
	if rep.Error != "" {
		return b, errors.New(rep.Error)
	}
	if rep.Version != "3.3.0.1" || len(rep.Runs) != len(cs) {
		return b, errors.New("博世库或结果数量不匹配")
	}
	vs := make([]model.Vote, len(cs))
	for i, v := range rep.Runs {
		if len(v.Votes) != 1 {
			return b, errors.New("该周期没有结果")
		}
		vs[i] = v.Votes[0]
	}
	b, e = decide(cs, vs)
	b.ID = id
	b.Name = name
	return b, e
}
