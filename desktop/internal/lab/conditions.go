package lab

import (
	"fmt"
	"slices"
	"strings"

	"inkcard.local/studio/internal/hp"
)

// Compare independent recordings at a fixed heater step. A disjoint range
// is a warning to improve sampling, never evidence of a particular odor.
type Conditions struct {
	Label                                     string
	Groups, Batches, Cycles, Longest, Devices int
	MinC, MaxC, MinRH, MaxRH                  float64
}
type series struct{ t, h []float64 }

func conditions(labels []string, entries []Local) ([]Conditions, []string) {
	if len(labels) < 2 {
		return nil, nil
	}
	var issues []string
	fields := make([]Conditions, len(labels))
	groups := make([]map[string]*series, len(labels))
	devices := make([]map[[2]uint32]bool, len(labels))
	for i, a := range labels {
		fields[i].Label = a
		groups[i] = map[string]*series{}
		devices[i] = map[[2]uint32]bool{}
	}
	for _, v := range entries {
		p := v.Record.Plan
		if p.Role != "train" || p.Label < 0 || p.Label >= len(labels) || p.Trim < 0 || p.Trim >= len(v.Raw) {
			continue
		}
		i := p.Label
		g := cleanKey(p.Group)
		if groups[i][g] == nil {
			groups[i][g] = &series{}
		}
		a := groups[i][g]
		last := v.Raw[p.Trim:]
		d := hp.Summarize(last)
		devices[i][[2]uint32{d.Board, d.Sensor}] = true
		a.t = append(a.t, d.Temp)
		a.h = append(a.h, d.RH)
		fields[i].Batches++
		fields[i].Cycles += len(last)
		for _, part := range d.Runs {
			fields[i].Longest = max(fields[i].Longest, part.To-part.From)
		}
	}
	for i, units := range groups {
		f := &fields[i]
		f.Groups = len(units)
		f.Devices = len(devices[i])
		var tc, rh []float64
		for _, a := range units {
			tc = append(tc, hp.Median(a.t))
			rh = append(rh, hp.Median(a.h))
		}
		if len(tc) == 0 {
			continue
		}
		f.MinC = slices.Min(tc)
		f.MaxC = slices.Max(tc)
		f.MinRH = slices.Min(rh)
		f.MaxRH = slices.Max(rh)
		if f.Longest < 2 {
			issues = append(issues, f.Label+" 尚无连续两轮，无法复现板上连续判定")
		}
		for j := 0; j < i; j++ {
			b := &fields[j]
			if b.Groups == 0 {
				continue
			}
			var tags []string
			shared := false
			for k := range devices[j] {
				if devices[i][k] {
					shared = true
					break
				}
			}
			if !shared {
				tags = append(tags, "设备代号")
			}
			if f.Groups >= 2 && b.Groups >= 2 {
				if f.MaxC < b.MinC || b.MaxC < f.MinC {
					tags = append(tags, "温度")
				}
				if f.MaxRH < b.MinRH || b.MaxRH < f.MinRH {
					tags = append(tags, "湿度")
				}
			}
			if len(tags) > 0 {
				issues = append(issues, fmt.Sprintf("%s 与 %s 的%s没有交集，建议同机、同环境交替采样", b.Label, f.Label, strings.Join(tags, "、")))
			}
		}
	}
	return fields, issues
}
