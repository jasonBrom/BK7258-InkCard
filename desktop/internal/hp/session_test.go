package hp

import (
	"encoding/json"
	"hash/crc32"
	"testing"
	"time"
)

func TestSessionGaps(t *testing.T) {
	_, x := room(t)
	for _, trim := range []int{0, 1, 8, 49} {
		kit, e := PackSessions([]Specimen{{Cycles: x, Trim: trim, Labels: Neutral}}, time.Unix(0, 0))
		if e != nil || kit.Pairs != 1 || kit.Cycles != len(x)-trim {
			t.Fatal(e, trim)
		}
		var q struct {
			Missing, Excluded int
			Manifest          []struct {
				File           string
				PhysicalCycles []int
				Intervals      []struct{ FirstCycle, LastCycle, FirstRow, LastRow, StartOffsetMs, EndOffsetMs, Cycles int }
			}
		}
		if e = json.Unmarshal(kit.Files["Quality.json"], &q); e != nil || len(q.Manifest) != 1 || q.Missing != 17 || q.Excluded != trim {
			t.Fatal(e, "bad counts")
		}
		m := q.Manifest[0]
		if len(m.Intervals) != len(Summarize(x[trim:]).Runs) || len(m.PhysicalCycles) != kit.Cycles {
			t.Fatal("gaps lost")
		}
		p := 0
		for _, z := range m.Intervals {
			if z.FirstRow != 10*p+1 || z.LastRow != 10*(p+z.Cycles) || z.FirstCycle != int(x[p+trim].Seq) || z.LastCycle != z.FirstCycle+z.Cycles-1 || z.StartOffsetMs != int(x[p+trim].P[0].MS-x[trim].P[0].MS) {
				t.Fatal(z)
			}
			for k := 0; k < z.Cycles; k++ {
				if m.PhysicalCycles[p] != int(x[p+trim].Seq) || z.FirstCycle+k != m.PhysicalCycles[p] {
					t.Fatal("missing gap", p)
				}
				p++
			}
			if z.EndOffsetMs != int(x[p+trim-1].P[9].MS-x[trim].P[0].MS) {
				t.Fatal("offset")
			}
		}
		if p != kit.Cycles {
			t.Fatal("lost cycle")
		}
		var raw struct {
			RawDataBody struct{ DataBlock [][13]float64 }
		}
		if e = json.Unmarshal(kit.Files[m.File], &raw); e != nil || len(raw.RawDataBody.DataBlock) != p*10 {
			t.Fatal("data", e)
		}
		for j, row := range raw.RawDataBody.DataBlock {
			c := x[trim+j/10]
			pt := c.P[j%10]
			if row[2] != float64(pt.MS) || row[7] != float64(pt.Ohms) || row[11] != float64(c.Tag) {
				t.Fatal("modified point", j)
			}
		}
	}
}
func TestRejectSessionJump(t *testing.T) {
	_, cs := room(t)
	ix := Summarize(cs).Runs[1].From
	for _, why := range []string{"tag", "seq", "source", "fifo", "precedence", "tooLong", "tooShort"} {
		t.Run(why, func(t *testing.T) {
			a, b := cs[ix-1], cs[ix]
			switch why {
			case "tag":
				b.Tag++
			case "seq":
				b.Seq++
			case "source":
				b.Session++
			case "fifo":
				for i := range b.P {
					b.P[i].Index++
				}
			case "precedence":
				for i := range b.P {
					b.P[i].MS -= b.P[9].MS - a.P[0].MS
				}
			case "tooLong":
				for i := range b.P {
					b.P[i].MS += 20000
				}
			case "tooShort":
				for i := range b.P {
					b.P[i].MS -= 5000
				}
			}
			w := b.Bytes()
			b.CRC = crc32.ChecksumIEEE(w[:])
			if e := b.Check(); e != nil {
				t.Fatalf("cycle invalid in isolation: %v", e)
			}
			if _, e := PackSessions([]Specimen{{Cycles: []Cycle{a, b}, Labels: Neutral}}, time.Unix(0, 0)); e == nil {
				t.Fatal("false continuity", why)
			}
		})
	}
}
