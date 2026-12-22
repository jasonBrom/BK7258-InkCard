package lab

// Statistical and storage checks only. Every generated example is synthetic,
// lives in t.TempDir and cannot establish field performance.
import (
	"bytes"
	"encoding/json"
	"fmt"
	"hash/crc32"
	"inkcard.local/studio/internal/hp"
	"math"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestSimulatedStudy(t *testing.T) {
	if testing.Short() {
		t.Skip("multi-day synthetic cohort")
	}
	s := setup(t)
	p := s.P
	p.Labels = []string{"背景", "甲", "乙", "丙"}
	if err := s.Configure(p); err != nil {
		t.Fatal(err)
	}
	sequence := 0
	// Generate only stored data, no serial handle or device access.
	registration := func(role string, truth, source, n int, group string, day int) Record {
		sequence++
		// Keep the physical pattern near a class centre, with small
		// deterministic variations that distinguish each data row.
		_, cycles := synthetic(t, source, 201, n)
		plan := Plan{Role: role, Label: truth, Group: group, Goal: n, Board: 1, Sensor: 1, Note: "SYNTHETIC TEST ONLY"}
		t0 := time.Date(2023, 6, 5+day, 4, 0, 0, 0, time.Local).Add(time.Duration(sequence) * time.Minute).UTC()
		proof := Proof{Start: t0, Profile: "HP-354", Cycles: n, Checksums: n, Local: [3]uint32{1, 1, uint32(500 + sequence)}, Tag: plan.Tag()}
		var buf bytes.Buffer
		for j := range cycles {
			c := &cycles[j]
			c.Session = proof.Local[2]
			c.Tag = byte(plan.Tag())
			c.P[2].Ohms += uint32(2 * sequence)
			if group == "A02_3" {
				c.P[7].Ohms *= 2
			} // deliberately change a calibration radius
			c.P[5].Ohms += uint32(sequence % 23)
			b := c.Bytes()
			c.CRC = crc32.ChecksumIEEE(b[:])
			if err := c.Check(); err != nil {
				t.Fatal(err)
			}
			buf.Write(c.CSV())
			proof.Records = append(proof.Records, Receipt{Order: j + 1, Cycle: c.Seq, First: c.P[0].MS, Last: c.P[9].MS, CRC: c.CRC, Received: t0.Add(time.Duration(10800*(j+1)) * time.Millisecond)})
		}
		proof.End = proof.Records[n-1].Received
		proof.Elapsed = proof.End.Sub(proof.Start).Seconds()
		proof.SHA = hp.Digest(buf.Bytes())
		payload, err := json.Marshal(proof)
		if err != nil {
			t.Fatal(err)
		}
		k := id()
		if err = os.MkdirAll(s.recordPath(k), 0700); err != nil {
			t.Fatal(err)
		}
		if err = WriteNew(filepath.Join(s.recordPath(k), "raw.csv.json"), payload); err != nil {
			t.Fatal(err)
		}
		r, err := s.commit(k, t0, "USB", "TEST-ONLY", plan, buf.Bytes(), payload)
		if err != nil {
			t.Fatal(group, err)
		}
		return r
	}
	for j := 0; j < 4; j++ {
		for h := 0; h < 2; h++ {
			registration("train", j, j, 25, fmt.Sprintf("A%02d_%d", j, h), -1)
		}
	}
	if err := s.CheckPlan(Plan{Role: "test", Group: "  ａ０１_０ ", Label: 1, Goal: 5, Board: 1, Sensor: 1}); err == nil {
		t.Fatal("shared physical group allowed")
	}
	model, err := s.Fit()
	if err != nil {
		t.Fatal(err)
	}
	for i := 0; i < 35; i++ {
		for j := 0; j < 4; j++ {
			registration("test", j, j, 5, fmt.Sprintf("T%02d_%02d", j, i), i%2)
		}
		registration("unknown", -1, 4, 5, fmt.Sprintf("U%02d", i), i%2)
	}
	// Repeated exposure under alternate spacing/case contains an opposing
	// signal. It must have no impact on the original group's single decision.
	registration("test", 0, 1, 5, " ｔ００_００ ", 3)
	now := time.Now()
	v, err := s.Evaluate(model.Key, nil)
	if err != nil {
		t.Fatal(err)
	}
	if v.Stats.Correct != 140 || v.Stats.Total != 140 || v.Stats.Unknown != 35 || v.Stats.FalseAccept != 0 || !v.Eligible || v.Repeats != 1 || len(v.Evidence) != 175 {
		t.Fatal(v.Stats, v.Notes, v.Repeats)
	}
	t.Log("PASS synthetic boundary, 4 classes and external cohort, 35 groups each, repeated exposure excluded, validation time", time.Since(now))
	if z := s.LastCheck(model.Key); z == nil || !z.Eligible {
		t.Fatal("saved decision mismatch")
	}

	for i, row := range s.View().Study {
		if row.Groups != 35 || row.USB != 35 || row.Days != 2 || row.Short != 0 || row.Unknown != (i == 4) || row.Aliases != 1 || (row.Repeats != 0 && i != 0) || (i == 0 && row.Repeats != 1) {
			t.Fatal("physical group", i, row)
		}
	}
	p.Target = 95
	if err = s.Configure(p); err != nil {
		t.Fatal(err)
	}
	persisted := s.Review(s.LastCheck(model.Key))
	if persisted == nil || !persisted.Eligible || !strings.Contains(persisted.Comparison, "低于") || persisted.Model.Target != 90 || persisted.Digest != v.Digest {
		t.Fatal("old model or project goal incorrectly presented")
	}
	p.Target = 85
	if err = s.Configure(p); err != nil {
		t.Fatal(err)
	}
	if advice := s.Review(s.LastCheck(model.Key)); advice == nil || !strings.Contains(advice.Comparison, "也满足") || advice.Digest != v.Digest {
		t.Fatal("frozen goal")
	}
	p.Target = 90
	if err = s.Configure(p); err != nil {
		t.Fatal(err)
	}
	if s.Review(nil) != nil || s.Review(&v).Comparison != "" {
		t.Fatal("redundant comparison")
	}
	t.Log("PASS 175 independent exposures, 2 collection dates per role, no double count, 90 -> 95 -> 85 -> 90 without changing scores")
	// One new complete exposure mistaken for a known class must invalidate
	// the older all-correct report before and after recomputing it.
	registration("unknown", -1, 1, 5, "U-err", 4)
	if previous := s.LastCheck(model.Key); previous == nil || previous.Eligible || len(previous.Notes) == 0 {
		t.Fatal("previous eligibility survived cohort change")
	}
	v, err = s.Evaluate(model.Key, nil)
	if err != nil || v.Stats.FalseAccept != 1 || v.Stats.Unknown != 36 || v.Stats.Passed || v.Eligible {
		t.Fatal("external miss", err, v.Stats)
	}
	// First record is incomplete; a later repeat cannot rescue the first.
	registration("test", 2, 2, 1, "Test-new", 5)
	registration("test", 2, 2, 5, " test-new ", 5)
	v, err = s.Evaluate(model.Key, nil)
	if err != nil || v.Stats.Matrix[2][4] != 1 || v.Repeats != 2 || v.Stats.Total != 141 || v.Eligible {
		t.Fatal("incomplete exposure", err, v.Stats, v.Repeats)
	}
	if row := s.View().Study[2]; row.Groups != 36 || row.Short != 1 || row.Repeats != 1 {
		t.Fatal("incomplete first record", row)
	}
	if !strings.Contains(v.TargetNote(60), "改变目标不会修改结论") {
		t.Fatal("old verdict was flipped")
	}
	// A different model may not recycle those holdouts.
	registration("train", 2, 2, 25, "A02_3", 6)
	newer, err := s.Fit()
	if err != nil {
		t.Fatal(err)
	}
	if newer.SHA256 == model.SHA256 {
		t.Fatal("fixture must change the model")
	}
	if _, err = s.Evaluate(newer.Key, nil); err == nil || !strings.Contains(err.Error(), "独立验证样本") {
		t.Fatal("used held-out exposure reused", err)
	}
	t.Log("PASS simulated false accept, rejection under truncated observation, no later repeat rescue, stale scores blocked")
}

func TestWilsonAllTargets(t *testing.T) {
	for target := 50; target <= 99; target++ {
		// Analytical perfect-case lower CI n/(n+z^2).
		z2 := math.Pow(1.959963984540054, 2)
		required := int(math.Ceil(z2 * float64(target) / float64(100-target)))
		for _, n := range []int{required - 1, required} {
			var d []Decision
			for i := 0; i < n; i++ {
				for j := -1; j < 2; j++ {
					d = append(d, Decision{ID: fmt.Sprintf("g%d_%d", i, j), Truth: j, Guess: j})
				}
			}
			m, err := Score([]string{"X", "Y"}, target, d)
			if err != nil || m.Passed != (n >= required) || math.Abs(m.UnknownUpper-z2/(float64(n)+z2)) > 1e-12 {
				t.Fatal("threshold", target, n, err, m)
			}
		}
	}
}
