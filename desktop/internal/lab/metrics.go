package lab

import (
	"errors"
	"math"
)

type ClassMetric struct {
	Label                                                               string
	N, Correct, Called, Abstain                                         int
	Precision, Recall, F1, Lower, Upper, PrecisionLower, PrecisionUpper float64
}
type Metrics struct {
	Classes                                                           []ClassMetric
	Matrix                                                            [][]int // last column is no decision
	Total, Correct, Abstain, Unknown, FalseAccept, UnknownIncomplete  int
	Target                                                            int
	Accuracy, Lower, Upper, MacroF1, Balanced, Coverage, UnknownUpper float64
	Passed                                                            bool
}
type Decision struct {
	ID           string
	Truth, Guess int // -1 unknown and -1 abstention respectively
	Reason       string
	Cycles       int
	Incomplete   bool
}

// Wilson 95% score interval for independent Bernoulli observations, by
// physical group. Never count the 10 points as 10 experiments.
func Wilson(k, n int) (float64, float64) {
	if n <= 0 {
		return 0, 1
	}
	const z = 1.959963984540054
	a := float64(n)
	p := float64(k) / a
	den := 1 + z*z/a
	c := (p + z*z/(2*a)) / den
	d := z * math.Sqrt(p*(1-p)/a+z*z/(4*a*a)) / den
	return max(0, c-d), min(1, c+d)
}
func ratio(a, b int) float64 {
	if b == 0 {
		return 0
	}
	return float64(a) / float64(b)
}
func Score(labels []string, target int, d []Decision) (Metrics, error) {
	n := len(labels)
	m := Metrics{Target: target, Passed: n >= 2 && target >= 50 && target <= 99}
	for _, l := range labels {
		m.Classes = append(m.Classes, ClassMetric{Label: l})
		m.Matrix = append(m.Matrix, make([]int, n+1))
	}
	seen := map[string]bool{}
	for _, r := range d {
		if seen[r.ID] || r.ID == "" || r.Truth < -1 || r.Truth >= n || r.Guess < -1 || r.Guess >= n {
			return Metrics{}, errors.New("分类通道错误或独立样本重复")
		}
		seen[r.ID] = true
		if r.Truth == -1 {
			m.Unknown++
			if r.Guess != -1 {
				m.FalseAccept++
			} else if r.Incomplete {
				m.UnknownIncomplete++
			}
			continue
		}
		y := r.Truth
		k := r.Guess
		m.Total++
		m.Classes[y].N++
		if k < 0 {
			k = n
			m.Abstain++
			m.Classes[y].Abstain++
		} else {
			m.Classes[k].Called++
		}
		m.Matrix[y][k]++
		if k == y {
			m.Correct++
			m.Classes[y].Correct++
		}
	}
	for i := range m.Classes {
		c := &m.Classes[i]
		c.Precision = ratio(c.Correct, c.Called)
		c.Recall = ratio(c.Correct, c.N)
		c.F1 = ratio(2*c.Correct, c.Called+c.N)
		c.Lower, c.Upper = Wilson(c.Correct, c.N)
		c.PrecisionLower, c.PrecisionUpper = Wilson(c.Correct, c.Called)
		m.MacroF1 += c.F1 / float64(n)
		m.Balanced += c.Recall / float64(n)
		if c.N == 0 || c.Called == 0 || c.PrecisionLower*100 < float64(target) || c.Lower*100 < float64(target) {
			m.Passed = false
		}
	}
	m.Accuracy = ratio(m.Correct, m.Total)
	m.Coverage = ratio(m.Total-m.Abstain, m.Total)
	m.Lower, m.Upper = Wilson(m.Correct, m.Total)
	// Never grant the model credit for rejecting an interferent if a missing
	// segment or an early end cut its decision window short.
	_, m.UnknownUpper = Wilson(m.FalseAccept+m.UnknownIncomplete, m.Unknown)
	if m.Unknown == 0 || m.UnknownUpper*100 > float64(100-target) {
		m.Passed = false
	}
	return m, nil
}
