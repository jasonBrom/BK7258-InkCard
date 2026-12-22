package model

import (
	"bytes"
	"errors"
	"fmt"
	"hash/crc32"
	"math/bits"
	"slices"

	"inkcard.local/studio/internal/hp"
)

// The optional InkCard classifier is a separate, open format. It is not
// BSEC training, and it cannot be installed into a BOSCH.BIN slot.
const LocalSize = 356 // header 136 + 10 scales + 4x10 centers + 4 radii + CRC
const MinScale = 128  // 1/32 of a log2 unit
const MaxDistance = 10 * 4095 * 4095

type Feature [10]int32
type Local struct {
	Labels []string
	Scale  Feature
	Center [4]Feature
	Radius [4]uint32
}
type TrainGroup struct {
	Label  int
	Values []hp.Cycle
}

func LogQ12(v uint32) int32 {
	if v == 0 {
		return 0
	}
	k := bits.Len32(v) - 1
	x := uint64(v) << (31 - k)
	n := int32(k << 12)
	for bit := 11; bit >= 0; bit-- {
		x = x * x >> 31
		if x >= 1<<32 {
			x >>= 1
			n |= 1 << bit
		}
	}
	return n
}
func Shape(c hp.Cycle) (z Feature) {
	sum := int32(0)
	for i, p := range c.P {
		z[i] = LogQ12(p.Ohms)
		sum += z[i]
	}
	m := (sum + 5) / 10
	for i := range z {
		z[i] -= m
	}
	return
}
func med(a []int32) int32 { slices.Sort(a); return (a[len(a)/2] + a[(len(a)-1)/2]) / 2 }
func midpoint(xs []Feature) (z Feature) {
	a := make([]int32, len(xs))
	for j := range z {
		for i, x := range xs {
			a[i] = x[j]
		}
		z[j] = med(a)
	}
	return
}
func percentile95(x []uint32) uint32 { slices.Sort(x); return x[(len(x)*95+99)/100-1] }
func abs(k int32) int32 {
	if k < 0 {
		return -k
	}
	return k
}
func (m Local) distance(x Feature, k int) uint32 {
	var d uint32
	for j, w := range m.Scale {
		q := min(int32(4095), abs(x[j]-m.Center[k][j])*64/w)
		d += uint32(q * q)
	}
	return d
}

// Fit gives each distinct physical specimen one vote when locating a
// class. The scale estimate includes within-specimen variation. Temperature,
// humidity, clock, identifiers, and labels never enter the predictors.
func Fit(names []string, groups []TrainGroup) (Local, error) {
	m := Local{Labels: slices.Clone(names)}
	if e := Names(names); e != nil {
		return m, e
	}
	var by [4][]Feature
	runs := make([][]Feature, len(groups))
	for j, g := range groups {
		if g.Label < 0 || g.Label >= len(names) || len(g.Values) == 0 {
			return m, errors.New("训练组为空或类别超界")
		}
		for _, c := range g.Values {
			if e := c.Check(); e != nil {
				return m, e
			}
			runs[j] = append(runs[j], Shape(c))
		}
		by[g.Label] = append(by[g.Label], midpoint(runs[j]))
	}
	for i := range names {
		if len(by[i]) < 2 {
			return m, fmt.Errorf("%s 至少需要 2 件独立的训练样本估计组间差异", names[i])
		}
		m.Center[i] = midpoint(by[i])
		for j := 0; j < i; j++ {
			if m.Center[j] == m.Center[i] {
				return m, errors.New("两个类别的指纹中心相同，无法区分")
			}
		}
	}
	var within [4][]Feature
	for j, g := range groups {
		dev := make([]Feature, len(runs[j]))
		for i, x := range runs[j] {
			for k, v := range x {
				dev[i][k] = abs(v - m.Center[g.Label][k])
			}
		}
		within[g.Label] = append(within[g.Label], midpoint(dev))
	}
	classScale := make([]Feature, len(names))
	for i := range names {
		classScale[i] = midpoint(within[i])
	}
	m.Scale = midpoint(classScale)
	for i, v := range m.Scale {
		m.Scale[i] = max(int32(MinScale), v*14826/10000)
	}
	var radius [4][]uint32
	for j, g := range groups {
		d := make([]uint32, len(runs[j]))
		for i, v := range runs[j] {
			d[i] = m.distance(v, g.Label)
		}
		radius[g.Label] = append(radius[g.Label], percentile95(d))
	}
	for i := range names {
		// Engineering guard, not a statistical confidence or exposure limit.
		m.Radius[i] = min(uint32(MaxDistance), max(uint32(10*128*128), percentile95(radius[i])*25/16))
	}
	return m, nil
}
func (m Local) Vote(c hp.Cycle) Vote {
	v := Vote{Seq: int(c.Seq), Best: -1}
	x := Shape(c)
	a, b := uint32(MaxDistance+1), uint32(MaxDistance+1)
	for i := range m.Labels {
		d := m.distance(x, i)
		if d < a {
			b = a
			a = d
			v.Best = i
		} else if d < b {
			b = d
		}
	}
	v.Eligible = v.Best >= 0 && a <= m.Radius[v.Best] && a < b && a*4 <= b*3
	return v
}
func (m Local) Run(cs []hp.Cycle) Result {
	z := Result{Predicted: -1, Reason: "证据不足或模型范围外"}
	last := -1
	for i, c := range cs[:min(5, len(cs))] {
		if c.Check() != nil {
			z.Reason = "测量校验失败"
			break
		}
		if i > 0 && (c.Source != cs[0].Source || c.Seq <= cs[i-1].Seq || c.Tag != cs[0].Tag) {
			z.Reason = "采集会话发生变化"
			break
		}
		if i > 0 && hp.Boundary(cs[i-1], c) != "" {
			// ICL1 has no hidden state. An invalid sweep clears the
			// consecutive-vote counter on the card; never bridge a gap.
			last = -1
		}
		v := m.Vote(c)
		z.Votes = append(z.Votes, v)
		if !v.Eligible {
			last = -1
			continue
		}
		if last == v.Best {
			z.Predicted = last
			z.Reason = "连续两次同类"
			break
		}
		last = v.Best
	}
	return z
}
func (m Local) Package() ([]byte, error) {
	if e := Names(m.Labels); e != nil {
		return nil, e
	}
	b := make([]byte, LocalSize)
	copy(b, "ICL1")
	b[4] = byte(len(m.Labels))
	b[5] = 10
	le.PutUint16(b[6:], 354)
	for i, s := range m.Labels {
		copy(b[8+i*32:], s)
	}
	for j, x := range m.Scale {
		if x < MinScale || x > 200000 {
			return nil, errors.New("缩放系数超界")
		}
		le.PutUint32(b[136+4*j:], uint32(x))
	}
	for i := range m.Labels {
		for j, x := range m.Center[i] {
			if abs64 := int64(x); abs64 < -120000 || abs64 > 120000 {
				return nil, errors.New("原型参数超界")
			}
			le.PutUint32(b[176+40*i+4*j:], uint32(x))
		}
		if m.Radius[i] == 0 || m.Radius[i] > MaxDistance {
			return nil, errors.New("距离上限无效")
		}
		le.PutUint32(b[336+4*i:], m.Radius[i])
	}
	le.PutUint32(b[352:], crc32.ChecksumIEEE(b[:352]))
	return b, nil
}
func UnpackLocal(b []byte) (Local, error) {
	var m Local
	if len(b) != LocalSize || string(b[:4]) != "ICL1" || b[4] < 2 || b[4] > 4 || le.Uint32(b[352:]) != crc32.ChecksumIEEE(b[:352]) {
		return m, errors.New("本地模型头或 CRC 错误")
	}
	for j := range m.Scale {
		m.Scale[j] = int32(le.Uint32(b[136+j*4:]))
	}
	for i := 0; i < int(b[4]); i++ {
		x, _, _ := bytes.Cut(b[8+32*i:40+32*i], []byte{0})
		m.Labels = append(m.Labels, string(x))
		m.Radius[i] = le.Uint32(b[336+4*i:])
		for j := range m.Center[i] {
			m.Center[i][j] = int32(le.Uint32(b[176+i*40+j*4:]))
		}
	}
	a, e := m.Package()
	if e != nil || !bytes.Equal(a, b) {
		return Local{}, errors.New("本地模型参数或类别无效")
	}
	return m, nil
}
