package lab

import (
	"inkcard.local/studio/internal/hp"
	"slices"
)

// This is a descriptive training-only audit. A sign reversal across
// specimens does not necessarily imply that a multivariate model will fail.
type TrainingShape struct {
	A, B                                                 string
	GroupsA, GroupsB, BatchesA, BatchesB, FirstA, FirstB int
	Reversed, Overlap                                    int
	Steps                                                [hp.Points]ShapeStep
}
type ShapeStep struct {
	Step, C                           int
	MinA, MaxA, MinB, MaxB, Low, High float64
	Flip, Overlaps                    bool
}
type curve struct {
	v [hp.Points][]float64
}

func (s *curve) add(p [hp.Points]float64) {
	for k, x := range p {
		s.v[k] = append(s.v[k], x)
	}
}
func (s *curve) medians() (p [hp.Points]float64) {
	for k, x := range s.v {
		p[k] = hp.Median(x)
	}
	return
}
func patterns(labels []string, entries []Local) []TrainingShape {
	if len(labels) < 2 {
		return nil
	}
	byGroup := make([]map[string]*curve, len(labels))
	batch := make([]int, len(labels))
	first := make([]int, len(labels))
	for _, z := range entries {
		r := z.Record
		a := r.Plan
		if r.Issue != "" || a.Role != "train" || a.Label < 0 || a.Label >= len(labels) || a.Trim < 0 || a.Trim >= len(z.Raw) {
			continue
		}
		key := cleanKey(a.Group)
		if key == "" {
			continue
		}
		j := a.Label
		if byGroup[j] == nil {
			byGroup[j] = map[string]*curve{}
		}
		if byGroup[j][key] == nil {
			byGroup[j][key] = &curve{}
		}
		b := z.Raw[a.Trim:]
		var m [hp.Points]float64
		one := make([]float64, len(b))
		for k := range m {
			for t := range b {
				one[t] = float64(b[t].P[k].Ohms)
			}
			m[k] = hp.Median(one)
		}
		byGroup[j][key].add(m)
		batch[j]++
		if b[0].Seq == 1 {
			first[j]++
		}
	}
	agg := make([]curve, len(labels))
	for j, members := range byGroup {
		for _, group := range members {
			agg[j].add(group.medians())
		}
	}
	var out []TrainingShape
	for a, A := range labels {
		if len(byGroup[a]) == 0 {
			continue
		}
		for b := a + 1; b < len(labels); b++ {
			if len(byGroup[b]) == 0 {
				continue
			}
			row := TrainingShape{A: A, B: labels[b], GroupsA: len(byGroup[a]), GroupsB: len(byGroup[b]), BatchesA: batch[a], BatchesB: batch[b], FirstA: first[a], FirstB: first[b]}
			for k := range row.Steps {
				va, vb := agg[a].v[k], agg[b].v[k]
				loA, hiA := slices.Min(va), slices.Max(va)
				loB, hiB := slices.Min(vb), slices.Max(vb)
				if loA <= 0 || loB <= 0 {
					return nil
				}
				step := ShapeStep{Step: k + 1, C: hp.Vector[k][0], MinA: loA, MaxA: hiA, MinB: loB, MaxB: hiB,
					Low: 100 * (loB/hiA - 1), High: 100 * (hiB/loA - 1),
					Flip: loB < hiA && hiB > loA, Overlaps: loB <= hiA && hiB >= loA}
				if step.Flip {
					row.Reversed++
				}
				if step.Overlaps {
					row.Overlap++
				}
				row.Steps[k] = step
			}
			out = append(out, row)
		}
	}
	return out
}
