package lab

import (
	"fmt"
	"inkcard.local/studio/internal/device"
	"testing"
	"time"
)

// Synthetic controls are isolated under testing.T.TempDir. This is a plumbing
// check for a full-length session, never a real-world model accuracy claim.
func TestLongTrainingAndInference(t *testing.T) {
	s := setup(t)
	for j := 0; j < 6; j++ {
		label := j % 2
		role := "train"
		if j >= 4 {
			role = "test"
		}
		b, _ := synthetic(t, label, 301+j, 166)
		r, e := s.Import(b)
		if e != nil {
			t.Fatal(e)
		}
		p := r.Plan
		p.Role = role
		p.Label = label
		p.Group = fmt.Sprintf("S-%d", j)
		if err := s.Annotate(r.ID, p); err != nil {
			t.Fatal(err)
		}
	}
	train, e := s.ExportSessions()
	if e != nil || train.Counts[0] != 332 || train.Counts[1] != 332 {
		t.Fatal("export", e)
	}
	m, e := s.Fit()
	if e != nil {
		t.Fatal(e)
	}
	v, e := s.Evaluate(m.Key, nil)
	if e != nil || v.Stats.Total != 2 || v.Stats.Passed {
		t.Fatal("inference and holdout guard", e)
	}
	if device.DurationMS(device.HalfHour) != uint32((30 * time.Minute).Milliseconds()) {
		t.Fatal("duration")
	}
}
