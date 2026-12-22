package hp

import (
	"bytes"
	"encoding/json"
	"hash/crc32"
	"os"
	"strings"
	"testing"
	"time"
)

func room(t *testing.T) ([]byte, []Cycle) {
	t.Helper()
	b, e := os.ReadFile("testdata/room50.csv")
	if e != nil {
		t.Fatal(e)
	}
	if Digest(b) != "9abc7f488965df08e9dad2bfc05e37fc4d7daa61759a7f39e025991f4975f581" {
		t.Fatal("wrong synthetic fixture")
	}
	cs, e := Parse(b)
	if e != nil {
		t.Fatal(e)
	}
	return b, cs
}
func TestRecordedBatch(t *testing.T) {
	b, cs := room(t)
	var back bytes.Buffer
	for _, c := range cs {
		w := c.Bytes()
		d, e := Decode(w[:], c.Source, c.Seq, c.Tag, c.CRC)
		if e != nil || d != c {
			t.Fatal("decode", e)
		}
		back.Write(d.CSV())
	}
	if !bytes.Equal(back.Bytes(), b) {
		t.Fatal("CSV not identical")
	}
	z := Summarize(cs)
	if z.Count != 50 || z.Missing != 17 || z.Digest != Digest(b) || z.Tag != 0 {
		t.Fatalf("bad summary %+v", z)
	}
	t.Logf("complete=%d skipped=%d runs=%d temperature drift=%.2f humidity drift=%.2f", z.Count, z.Missing, len(z.Runs), z.DeltaTemp, z.DeltaRH)
	x, e := Pack([]Specimen{{Cycles: cs, Labels: Neutral}}, time.Date(2026, 12, 19, 2, 8, 0, 0, time.UTC))
	if e != nil || x.Pairs != len(z.Runs) || x.Cycles != 50 {
		t.Fatal(e)
	}
	var rows int
	for file, b := range x.Files {
		if !strings.HasSuffix(file, ".bmerawdata") {
			continue
		}
		var v struct {
			RawDataBody struct{ DataBlock [][13]float64 }
		}
		if e := json.Unmarshal(b, &v); e != nil {
			t.Fatal(e)
		}
		for j, r := range v.RawDataBody.DataBlock {
			if r[8] != float64(j%10) || r[3] != 0 || r[9] != 1 || r[10] != 1 || r[11] != 0 || r[12] != 0 {
				t.Fatal("fields")
			}
			rows++
		}
	}
	if rows != 500 {
		t.Fatal("bad exported row count")
	}
	buf, e := x.Zip()
	if e != nil {
		t.Fatal(e)
	}
	if path := os.Getenv("INK_GOLDEN_OUT"); path != "" {
		if e := os.WriteFile(path, buf, 0600); e != nil {
			t.Fatal(e)
		}
	}
}
func TestRejectBadRecords(t *testing.T) {
	b, cs := room(t)
	for _, v := range [][]byte{nil, b[65:], b[:len(b)/2], bytes.Replace(b, []byte(",2270,"), []byte(",2271,"), 1), bytes.Replace(b, []byte(",2270,"), []byte(",68108,"), 1), bytes.Repeat(b, 2)} {
		if _, e := Parse(v); e == nil {
			t.Fatal("bad data accepted")
		}
	}
	for _, idx := range []int{0, 1, 2, 3, 4, 5, 6, 7, 8, 9} {
		c := cs[0]
		c.P[idx].Index++
		raw := c.Bytes()
		c.CRC = crc32.ChecksumIEEE(raw[:])
		if c.Check() == nil {
			t.Fatal("misaligned FIFO")
		}
	}
	c := cs[0]
	w := c.Bytes()
	for i := range w {
		w[i] ^= 1
		if _, e := Decode(w[:], c.Source, c.Seq, c.Tag, c.CRC); e == nil {
			t.Fatalf("byte %d", i)
		}
		w[i] ^= 1
	}
}
func TestSplitTrimAndDuplicate(t *testing.T) {
	_, cs := room(t)
	s := Specimen{Cycles: cs, Labels: Neutral, Trim: 7}
	x, e := Pack([]Specimen{s}, time.Now())
	if e != nil || x.Cycles != 43 {
		t.Fatal("trim", e)
	}
	if _, e = Pack([]Specimen{s, s}, time.Now()); e == nil {
		t.Fatal("duplicates")
	}
	z := s
	z.Cycles = append([]Cycle(nil), cs...)
	for i := range z.Cycles {
		z.Cycles[i].Session++
	}
	if _, e = Pack([]Specimen{s, z}, time.Now()); e == nil {
		t.Fatal("aliases")
	}
}
