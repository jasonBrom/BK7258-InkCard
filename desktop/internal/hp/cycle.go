// Package hp implements the InkCard HP-354 wire and file formats.
// A Cycle always contains exactly ten validated gas endpoints.
package hp

import (
	"bytes"
	"crypto/sha256"
	"encoding/binary"
	"encoding/csv"
	"encoding/hex"
	"errors"
	"fmt"
	"hash/crc32"
	"io"
	"math"
	"sort"
	"strconv"
)

const Points = 10
const MaxCycles = 60
const CycleMS = 10780
const MaxFile = 8 << 20

var Vector = [Points][2]int{{320, 5}, {100, 2}, {100, 10}, {100, 30}, {200, 5}, {200, 5}, {200, 5}, {320, 5}, {320, 5}, {320, 5}}
var le = binary.LittleEndian

type Source struct{ Board, Sensor, Session uint32 }
type Point struct {
	MS       uint32
	CentiC   int16
	CentiRH  uint16
	Pa, Ohms uint32
	Index    byte
}
type Cycle struct {
	Source
	Seq uint16
	Tag byte
	CRC uint32
	P   [Points]Point
}
type Run struct {
	From, To int
	Reason   string
} // half-open range of validated cycles
type Summary struct {
	Source
	Count, Missing               int
	Runs                         []Run
	Median, Dispersion, Drift    [Points]float64
	Begin, End                   uint32
	Temp, RH, DeltaTemp, DeltaRH float64
	Digest, SignalID             string
	Tag                          int // -1 = mixed
}

func Digest(data []byte) string { a := sha256.Sum256(data); return hex.EncodeToString(a[:]) }
func (s Source) Valid() bool {
	return s.Board != 0 && s.Sensor > 0 && s.Sensor < 1<<31 && s.Session != 0
}
func (c Cycle) Bytes() [200]byte {
	var b [200]byte
	for i, p := range c.P {
		w := b[i*20:]
		le.PutUint16(w, c.Seq)
		le.PutUint32(w[2:], p.MS)
		le.PutUint16(w[6:], uint16(p.CentiC))
		le.PutUint16(w[8:], p.CentiRH)
		le.PutUint32(w[10:], p.Pa)
		le.PutUint32(w[13:], p.Ohms)
		w[17], w[18], w[19] = byte(i), p.Index, c.Tag
	}
	return b
}
func interval(a, b Point, step int) string {
	ticks := Vector[step][1]
	if b.Index-a.Index != byte(ticks) {
		return "FIFO 计数跳变"
	}
	d := int64(uint32(b.MS-a.MS)) - int64(ticks*140)
	limit := int64(115 + ticks*140/8)
	if d < -limit || d > limit {
		return "测点时间间隔异常"
	}
	return ""
}
func (c Cycle) Check() error {
	if !c.Source.Valid() || c.Seq == 0 || c.Tag > 3 {
		return errors.New("板号、传感器、会话、序号或标记无效")
	}
	for i, p := range c.P {
		if p.CentiC < -4000 || p.CentiC > 8500 || p.CentiRH > 10000 || p.Pa < 30000 || p.Pa > 110000 || p.Ohms < 1 || p.Ohms > 110000000 {
			return fmt.Errorf("第 %d 步物理量超界", i+1)
		}
		if i > 0 {
			if why := interval(c.P[i-1], p, i); why != "" {
				return fmt.Errorf("第 %d 步%s", i+1, why)
			}
		}
	}
	raw := c.Bytes()
	if crc32.ChecksumIEEE(raw[:]) != c.CRC {
		return errors.New("整轮 CRC32 不符")
	}
	return nil
}
func Decode(b []byte, s Source, seq uint16, tag byte, check uint32) (Cycle, error) {
	c := Cycle{Source: s, Seq: seq, Tag: tag, CRC: check}
	if len(b) != 200 {
		return Cycle{}, errors.New("采集分包不完整")
	}
	for i := range c.P {
		w := b[i*20:]
		if le.Uint16(w) != seq || int(w[17]) != i || w[19] != tag {
			return Cycle{}, fmt.Errorf("第 %d 步的序号、步骤或标签不符", i+1)
		}
		c.P[i] = Point{le.Uint32(w[2:]), int16(le.Uint16(w[6:])), le.Uint16(w[8:]), le.Uint32(w[10:]) & 0xffffff, le.Uint32(w[13:]), w[18]}
	}
	if e := c.Check(); e != nil {
		return Cycle{}, e
	}
	return c, nil
}
func (c Cycle) CSV() []byte {
	var b bytes.Buffer
	for i, p := range c.P {
		fmt.Fprintf(&b, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", c.Board, c.Sensor, c.Session, c.Seq, i, p.Index, p.MS, p.CentiC, p.CentiRH, p.Pa, p.Ohms, c.Tag, c.CRC)
	}
	return b.Bytes()
}
func Parse(data []byte) ([]Cycle, error) {
	if len(data) > MaxFile {
		return nil, errors.New("CSV 超过 8 MiB")
	}
	rd := csv.NewReader(bytes.NewReader(bytes.TrimPrefix(data, []byte{239, 187, 191})))
	rd.FieldsPerRecord = 13
	rd.ReuseRecord = true
	var cs []Cycle
	var c Cycle
	var row int
	for {
		line, e := rd.Read()
		if e == io.EOF {
			break
		}
		row++
		if e != nil {
			return nil, fmt.Errorf("第 %d 条不是 13 列 HP-354 整数", row)
		}
		var a [13]int64
		for k, w := range line {
			v, e := strconv.ParseInt(w, 10, 64)
			if e != nil || len(w) > 11 || (k != 7 && v < 0) || v > int64(math.MaxUint32) {
				return nil, fmt.Errorf("第 %d 条第 %d 列无效", row, k+1)
			}
			a[k] = v
		}
		i := (row - 1) % 10
		if a[3] < 1 || a[3] > 65535 || a[4] != int64(i) || a[5] > 255 || a[7] < -4000 || a[7] > 8500 || a[8] > 10000 || a[11] > 3 {
			return nil, fmt.Errorf("第 %d 条缺步、重复或越界", row)
		}
		s := Source{uint32(a[0]), uint32(a[1]), uint32(a[2])}
		if i == 0 {
			c = Cycle{Source: s, Seq: uint16(a[3]), Tag: byte(a[11]), CRC: uint32(a[12])}
			if len(cs) > 0 && (cs[0].Source != s || cs[len(cs)-1].Seq >= c.Seq) {
				return nil, fmt.Errorf("第 %d 条混入其它会话、重复或倒序", row)
			}
		}
		if c.Source != s || int64(c.Seq) != a[3] || int64(c.Tag) != a[11] || int64(c.CRC) != a[12] {
			return nil, fmt.Errorf("第 %d 条与同一轮不匹配", row)
		}
		c.P[i] = Point{uint32(a[6]), int16(a[7]), uint16(a[8]), uint32(a[9]), uint32(a[10]), byte(a[5])}
		if i == 9 {
			if e := c.Check(); e != nil {
				return nil, fmt.Errorf("轮次 %d · %w", c.Seq, e)
			}
			cs = append(cs, c)
		}
	}
	if len(cs) == 0 || row%10 != 0 {
		return nil, fmt.Errorf("需要完整十步周期，当前 %d 条", row)
	}
	return cs, nil
}
func Boundary(a, b Cycle) string {
	if a.Source != b.Source {
		return "设备或会话不同"
	}
	if int(b.Seq) != int(a.Seq)+1 {
		return fmt.Sprintf("中断 %d 轮", int(b.Seq)-int(a.Seq)-1)
	}
	if b.P[0].MS <= a.P[9].MS {
		return "计时器回绕或复位"
	}
	if b.Tag != a.Tag {
		return "标记改变"
	}
	return interval(a.P[9], b.P[0], 0)
}
func Median(x []float64) float64 {
	a := append([]float64(nil), x...)
	sort.Float64s(a)
	if len(a) == 0 {
		return 0
	}
	return (a[len(a)/2] + a[(len(a)-1)/2]) / 2
}

// Summarize uses per-step statistics. Different heater temperatures are never pooled.
func Summarize(cs []Cycle) Summary {
	if len(cs) == 0 {
		return Summary{Tag: -1}
	}
	z := Summary{Source: cs[0].Source, Tag: int(cs[0].Tag), Count: len(cs), Begin: cs[0].P[0].MS, End: cs[len(cs)-1].P[9].MS}
	z.Missing = int(cs[len(cs)-1].Seq) - len(cs)
	var data, signal bytes.Buffer
	var ts, hs []float64
	var by [Points][]float64
	for i, c := range cs {
		if int(c.Tag) != z.Tag {
			z.Tag = -1
		}
		data.Write(c.CSV())
		why := "起始"
		if i > 0 {
			why = Boundary(cs[i-1], c)
		}
		if why != "" {
			z.Runs = append(z.Runs, Run{i, i, why})
		}
		z.Runs[len(z.Runs)-1].To = i + 1
		for k, p := range c.P {
			by[k] = append(by[k], float64(p.Ohms))
			// Independent of labels, counters, timestamps and aliases for duplicate detection.
			_ = binary.Write(&signal, le, p.Ohms)
		}
		ts = append(ts, float64(c.P[0].CentiC)/100)
		hs = append(hs, float64(c.P[0].CentiRH)/100)
	}
	n := min(5, max(1, len(cs)/2))
	z.Temp = Median(ts)
	z.RH = Median(hs)
	z.DeltaTemp = Median(ts[len(ts)-n:]) - Median(ts[:n])
	z.DeltaRH = Median(hs[len(hs)-n:]) - Median(hs[:n])
	for i, x := range by {
		z.Median[i] = Median(x)
		z.Drift[i] = (Median(x[len(x)-n:])/Median(x[:n]) - 1) * 100
		dev := make([]float64, len(x))
		for j, v := range x {
			dev[j] = math.Abs(v - z.Median[i])
		}
		z.Dispersion[i] = 100 * Median(dev) / z.Median[i]
	}
	z.Digest = Digest(data.Bytes())
	z.SignalID = Digest(signal.Bytes())
	return z
}
