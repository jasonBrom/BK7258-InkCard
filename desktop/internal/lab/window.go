package lab

import (
	"encoding/json"
	"inkcard.local/studio/internal/hp"
)

// Mirror the decision horizon of the selected firmware profile.
// A length in the logs is computed from relative device ticks, not the PC
// clock. Without an MCU start timestamp every missing leading cycle costs
// the nominal 10.78 s. This is a conservative replay, not a timing proof.
func decisionWindow(raw []hp.Cycle, bosch bool) ([]hp.Cycle, bool) {
	return policyWindow(raw, bosch, false)
}

func policyWindow(raw []hp.Cycle, bosch, conditioned bool) ([]hp.Cycle, bool) {
	limit, deadline := 5, int64(90000)
	if bosch && conditioned {
		limit, deadline = 16, 138000
	}
	if len(raw) == 0 {
		return nil, false
	}
	first := raw[0]
	end := 0
	for i, c := range raw[:min(len(raw), limit)] {
		if i > 0 && bosch && hp.Boundary(raw[i-1], c) != "" {
			break
		}
		approx := int64(uint32(c.P[9].MS-first.P[0].MS)) + 700 + int64(first.Seq-1)*10780
		if approx > deadline {
			break
		}
		end++
	}
	// A BSEC replay beginning after unobserved heater steps cannot reproduce
	// the internal history. Do not present such a result as a verified decision.
	return raw[:end], end > 0 && (!bosch || first.Seq == 1)
}

// Include the validation cohort, not just selected successful files.
// A previously unmarked batch annotated after scoring may have an old
// acquisition date and still invalidates an earlier deployment decision.
func (s *Store) cohortDigest() (string, error) {
	var batches []Record
	for _, r := range s.list() {
		if r.Issue != "" {
			batches = append(batches, r)
			continue
		}
		if r.Plan.Role == "test" || r.Plan.Role == "unknown" {
			batches = append(batches, r)
		}
	}
	b, e := json.Marshal(batches)
	if e != nil {
		return "", e
	}
	return hp.Digest(b), nil
}
