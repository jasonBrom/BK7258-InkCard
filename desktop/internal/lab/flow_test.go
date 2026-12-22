package lab

import (
	"bytes"
	"encoding/binary"
	"hash/crc32"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/model"
	"math"
	"os"
	"path/filepath"
	"testing"
	"time"
)

// Explicit synthetic fixtures test transport and decision logic only. They
// never enter the user's workspace or any reported accuracy estimate.
func synthetic(t *testing.T, label, session, n int) ([]byte, []hp.Cycle) {
	t.Helper()
	var out bytes.Buffer
	var all []hp.Cycle
	now := uint32(89654)
	index := byte(0)
	for i := 0; i < n; i++ {
		z := hp.Cycle{Source: hp.Source{Board: 1, Sensor: 1, Session: uint32(session)}, Seq: uint16(i + 1), Tag: 1}
		for k, v := range hp.Vector {
			now += uint32(v[1] * 140)
			index += byte(v[1])
			ohm := 100000 + k*5500 + session*21 + i*33
			if k == label*2 || k == label*2+1 {
				ohm *= 4
			}
			z.P[k] = hp.Point{MS: now, CentiC: 2324, CentiRH: 5710, Pa: 100870, Ohms: uint32(ohm), Index: index}
		}
		b := z.Bytes()
		z.CRC = crc32.ChecksumIEEE(b[:])
		if e := z.Check(); e != nil {
			t.Fatal(e)
		}
		out.Write(z.CSV())
		all = append(all, z)
	}
	return out.Bytes(), all
}
func setup(t *testing.T) *Store {
	s, e := Open(t.TempDir())
	if e != nil {
		t.Fatal(e)
	}
	p := s.P
	p.Labels = []string{"背景", "目标"}
	p.Background = 0
	p.Target = 90
	if e = s.Configure(p); e != nil {
		t.Fatal(e)
	}
	return s
}
func TestWorkflow(t *testing.T) {
	s := setup(t)
	if _, e := s.Export(); e == nil {
		t.Fatal("no data")
	}
	var first Record
	for j := 0; j < 7; j++ {
		label := j % 2
		if j == 6 {
			label = 2
		}
		b, _ := synthetic(t, label, 101+j, 28)
		r, e := s.Import(b)
		if e != nil {
			t.Fatal(e)
		}
		if _, e := s.Import(b); e == nil {
			t.Fatal("duplicate")
		}
		p := r.Plan
		p.Role = "train"
		p.Label = label
		p.Group = "组" + string(rune('A'+j))
		p.Trim = 2
		if j == 0 {
			first = r
		}
		if j > 3 {
			p.Role = "test"
			if e := s.Annotate(r.ID, p); e == nil {
				t.Fatal("cannot skip the beginning of a validation exposure")
			}
			p.Trim = 0
		}
		if j == 6 {
			p.Role = "unknown"
			p.Label = -1
		}
		if j == 5 {
			bad := p
			bad.Group = " 组Ａ "
			if e := s.Annotate(r.ID, bad); e == nil {
				t.Fatal("normalization")
			}
		}
		if e = s.Annotate(r.ID, p); e != nil {
			t.Fatal(e)
		}
		if e = s.Annotate(r.ID, p); e == nil {
			t.Fatal("locked")
		}
	}
	if s.View().Training[0] != 52 {
		t.Fatal("trim")
	}
	m, e := s.Fit()
	if e != nil {
		t.Fatal(e)
	}
	if m.Bytes != 356 {
		t.Fatal("payload")
	}
	v, e := s.Evaluate(m.Key, nil)
	if e != nil {
		t.Fatal(e)
	}
	if v.Stats.Total != 2 || v.Stats.Correct != 2 || v.Stats.Unknown != 1 || v.Stats.FalseAccept != 0 || v.Eligible || v.Stats.Passed {
		t.Fatal("held-out guard", v.Stats)
	}
	if v.Stats.Classes[0].Lower >= .5 {
		t.Fatal("Wilson")
	}
	check := s.LastCheck(m.Key)
	if check == nil || check.Stats.Total != 2 || s.current(*check) != nil {
		t.Fatal("missing audit")
	}
	check.Eligible = true
	if s.current(*check) == nil {
		t.Fatal("edited verdict")
	}
	x := s.View().Last
	if x == nil || len(x.Batches) != 4 {
		t.Fatal("test data leaked")
	}
	f, e := os.ReadDir(filepath.Join(x.Path, "Raw"))
	if e != nil || len(f) != 8 {
		t.Fatal(e, len(f))
	}
	reopen, e := Open(s.Base)
	if e != nil || len(reopen.Models()) != 1 || reopen.View().Testing[1] != 28 {
		t.Fatal("reopen")
	}
	b, e := s.Archive(first.ID)
	if e != nil || len(b) == 0 {
		t.Fatal(e)
	}
	if file := os.Getenv("INK_LOCAL_FIX"); file != "" {
		_, bin, _ := s.Model(m.Key)
		if e = os.WriteFile(file, bin, 0600); e != nil {
			t.Fatal(e)
		}
		var all bytes.Buffer
		for j := 0; j < 3; j++ {
			_, cs := synthetic(t, j, 105+j, 28)
			for _, c := range cs {
				for _, p := range c.P {
					binary.Write(&all, binary.LittleEndian, p.Ohms)
				}
			}
		}
		if e = os.WriteFile(file+".vec", all.Bytes(), 0600); e != nil {
			t.Fatal(e)
		}
	}
	if e = os.WriteFile(filepath.Join(s.recordPath(first.ID), "raw.csv"), []byte("tampered"), 0600); e != nil {
		t.Fatal(e)
	}
	if _, e = s.Load(first.ID); e == nil {
		t.Fatal("tamper")
	}
	if _, e = s.Evaluate(m.Key, nil); e == nil {
		t.Fatal("changed training")
	}
}
func TestMetrics(t *testing.T) {
	if l, _ := Wilson(35, 35); l <= .9 || l > .91 {
		t.Fatal(l)
	}
	if l, _ := Wilson(34, 34); l >= .9 {
		t.Fatal(l)
	}
	m, e := Score([]string{"a", "b"}, 90, []Decision{{ID: "a", Truth: 0, Guess: 0}, {ID: "b", Truth: 1, Guess: -1}, {ID: "c", Truth: 1, Guess: 0}, {ID: "d", Truth: -1, Guess: 0}})
	if e != nil || m.Total != 3 || m.Correct != 1 || m.FalseAccept != 1 || m.Abstain != 1 || math.Abs(m.Balanced-.5) > .0001 || m.Classes[0].Precision != .5 || m.Passed {
		t.Fatal(e, m)
	}
	for n := uint32(1); n < 110000000; n = n + n/11 + 1 {
		if math.Abs(float64(model.LogQ12(n))/4096-math.Log2(float64(n))) > .00025 {
			t.Fatal(n)
		}
	}
}
func TestPartial(t *testing.T) {
	s := setup(t)
	b, _ := synthetic(t, 0, 456, 8)
	k := id()
	dir := s.recordPath(k)
	os.Mkdir(dir, 0700)
	if e := WriteNew(filepath.Join(dir, "raw.csv.part"), b); e != nil {
		t.Fatal(e)
	}
	if len(s.View().Partials) != 1 {
		t.Fatal("partial")
	}
	r, e := s.Recover(k)
	if e != nil || r.Plan.Role != "unmarked" || r.Summary.Count != 8 {
		t.Fatal(e)
	}
	if !EqualFile(filepath.Join(dir, "raw.csv.part"), b) {
		t.Fatal("lost original")
	}
	if _, e = s.Recover(k); e == nil {
		t.Fatal("duplicate recovery")
	}
	_ = time.Now()
}

func TestPartialTruncation(t *testing.T) {
	original, cycles := synthetic(t, 0, 98, 4)
	var want []byte
	for _, c := range cycles[:3] {
		want = append(want, c.CSV()...)
	}
	for i, z := range []struct {
		part           []byte
		valid, written bool
	}{
		{original[:len(want)+3], true, false},
		{original[:len(original)-6], true, true},
		{original[:4], false, false},
		{bytes.Replace(original, []byte("2324"), []byte("2323"), 1), false, false},
		{bytes.Replace(original[:len(want)+17], []byte("2324"), []byte("2323"), 1), false, false},
	} {
		db := setup(t)
		k := id()
		dir := db.recordPath(k)
		if e := os.Mkdir(dir, 0700); e != nil {
			t.Fatal(e)
		}
		source := filepath.Join(dir, "raw.csv.part")
		if e := WriteNew(source, z.part); e != nil {
			t.Fatal(e)
		}
		if z.written {
			if e := WriteNew(filepath.Join(dir, "raw.csv"), want); e != nil {
				t.Fatal(e)
			}
		}
		rec, e := db.Recover(k)
		if (e == nil) != z.valid {
			t.Fatalf("case %d: %v", i, e)
		}
		if !EqualFile(source, z.part) {
			t.Fatal("original changed")
		}
		if z.valid && (rec.Plan.Role != "unmarked" || rec.Summary.Count != 3 || rec.ReceiptSHA != "" || !EqualFile(filepath.Join(dir, "raw.csv"), want)) {
			t.Fatal("incorrect salvage")
		}
	}
}

func TestMeasuredExamplesAreNotEvidence(t *testing.T) {
	for _, sample := range []func() ([]hp.Cycle, error){hp.Commissioned, hp.Example} {
		db := setup(t)
		cs, e := sample()
		if e != nil {
			t.Fatal(e)
		}
		c := cs[len(cs)-1]
		c.Session++
		c.Board++
		rec, e := db.Import(c.CSV())
		if e != nil {
			t.Fatal(e)
		}
		a := rec.Plan
		a.Label = 1
		a.Role = "test"
		a.Group = "真实数据改了代号"
		if e = db.Annotate(rec.ID, a); e == nil {
			t.Fatal("unlabelled replay became evidence")
		}
		if z, e := db.Load(rec.ID); e != nil || z.Record.Plan.Role != "unmarked" {
			t.Fatal(e)
		}
	}
}

func TestSamplingConfounds(t *testing.T) {
	var z []Local
	for i := 0; i < 4; i++ {
		_, cs := synthetic(t, i%2, i+1, 3)
		for h := range cs {
			cs[h].Sensor = uint32(i%2 + 1)
			cs[h].P[0].CentiC += int16(i % 2 * 200)
			cs[h].P[0].CentiRH += uint16(i % 2 * 100)
			b := cs[h].Bytes()
			cs[h].CRC = crc32.ChecksumIEEE(b[:])
		}
		z = append(z, Local{Record: Record{Plan: Plan{Role: "train", Label: i % 2, Group: []string{"x", "y", "u", "v"}[i]}}, Raw: cs})
	}
	info, alerts := conditions([]string{"X", "Y"}, z)
	if len(info) != 2 || info[0].Groups != 2 || info[1].Cycles != 6 || info[1].Longest != 3 || len(alerts) != 1 || alerts[0] != "X 与 Y 的设备代号、温度、湿度没有交集，建议同机、同环境交替采样" {
		t.Fatal(info, alerts)
	}
	for i := range z {
		if i%2 == 1 {
			z[i].Raw = z[0].Raw
		}
	}
	_, alerts = conditions([]string{"X", "Y"}, z)
	if len(alerts) > 0 {
		t.Fatal(alerts)
	}
}

func TestDecisionLimitAndInterference(t *testing.T) {
	_, cs := synthetic(t, 0, 2, 11)
	if cut, ok := decisionWindow(cs, false); !ok || len(cut) != 5 {
		t.Fatal(ok, len(cut))
	}
	if _, ok := decisionWindow(cs[1:], true); ok {
		t.Fatal("BSEC warmup lost")
	}
	if cut, ok := decisionWindow(cs[6:], false); !ok || len(cut) != 2 {
		t.Fatal("timeout", len(cut))
	}
	if cut, ok := decisionWindow(append([]hp.Cycle{cs[0]}, cs[2:6]...), true); !ok || len(cut) != 1 {
		t.Fatal("BSEC cannot bridge missing heater history")
	}
	labels := []string{"甲", "乙"}
	var list []Decision
	for i := 0; i < 3; i++ {
		for j := 0; j < 35; j++ {
			list = append(list, Decision{ID: id(), Truth: i - 1, Guess: i - 1})
		}
	}
	score, e := Score(labels, 90, list)
	if e != nil || !score.Passed || score.UnknownUpper >= 0.1 || score.Classes[0].PrecisionLower < 0.9 {
		t.Fatal(score, e)
	}
	list[0].Incomplete = true
	score, e = Score(labels, 90, list)
	if e != nil || score.Passed || score.UnknownIncomplete != 1 || score.FalseAccept != 0 || score.UnknownUpper < 0.1 {
		t.Fatal(score, e)
	}
	// Majority-class mistakes can inflate minority-class false positives
	// even though both recall intervals clear the target.
	list[0].Incomplete = false
	for j := 0; j < 150; j++ {
		list = append(list, Decision{ID: id(), Truth: 1, Guess: 1})
	}
	list[len(list)-1].Guess = 0
	score, e = Score(labels, 90, list)
	if e != nil || score.Passed || score.Classes[1].Lower < 0.9 || score.Classes[0].PrecisionLower >= 0.9 {
		t.Fatal(score, e)
	}
}

func TestHoldoutAssignmentRevokesScore(t *testing.T) {
	s := setup(t)
	var orphan Record
	for j := 0; j < 6; j++ {
		b, _ := synthetic(t, j%2, 330+j, 5)
		a, e := s.Import(b)
		if e != nil {
			t.Fatal(e)
		}
		if j == 0 {
			orphan = a
			continue
		}
		p := a.Plan
		p.Role = "train"
		if j == 5 {
			p.Role = "test"
		}
		p.Label = j % 2
		p.Group = id()
		if e = s.Annotate(a.ID, p); e != nil {
			t.Fatal(e)
		}
	}
	m, e := s.Fit()
	if e != nil {
		t.Fatal(e)
	}
	report, e := s.Evaluate(m.Key, nil)
	if e != nil {
		t.Fatal(e)
	}
	if s.current(report) != nil {
		t.Fatal("unexpected change")
	}
	p := orphan.Plan
	p.Role = "test"
	p.Label = 0
	p.Group = id()
	if e = s.Annotate(orphan.ID, p); e != nil {
		t.Fatal(e)
	}
	if s.current(report) == nil {
		t.Fatal("older, newly labeled sample not considered")
	}
}
