package device

import (
	"context"
	"time"
)

// Firmware only exposes the latest complete sweep, not a history. A missed
// sweep stays missing. This record is local to one interactive experiment.
type CycleScore struct {
	Have       bool
	Gate       int
	Air, Aroma int // per mille
}
type ScanTrace struct {
	// Only a contiguous prefix has unambiguous heater indices. Never
	// relabel a retained profile when a later rejected sweep is observed.
	Start                             [4][10]uint32 `json:"-"`
	Review                            string
	Ticket                            uint32
	ReceiptMS                         int64
	LoadedID, Origin                  string
	Complete, Rejected, Usable, Votes int
	Retries                           int
	Conditioned                       bool
	Cycles                            [16]CycleScore
}

// Only these two checked packages have this mapping from network outputs to
// air and aroma. Do not assume label order on a custom model or the H2S test.
func (z *Extension) readCycleScore(f Frame) {
	z.Complete = int(le.Uint16(f[56:]))
	z.Rejected = int(le.Uint16(f[58:]))
	a, b := int(le.Uint16(f[48:])), int(le.Uint16(f[50:]))
	if z.Origin != "" && (z.LoadedID == "E36D2E1A" || z.LoadedID == "3542FB99") && f[61] == 0 && f[62] == 0 && f[63] == 2 &&
		z.Complete > 0 && z.Complete <= 16 && (z.Complete <= 5 || z.Conditioned) && z.Gate <= 2 && a <= 1000 && b <= 1000 && a+b >= 995 && a+b <= 1005 {
		z.Score = CycleScore{Have: true, Air: a, Aroma: b, Gate: z.Gate}
	}
}

func (s *ScanTrace) Merge(v Reading, z Extension) bool {
	if v.Ticket == 0 || v.Reference || v.Goal != 0 || v.Complete < 1 || v.Complete > len(s.Cycles) || v.Usable < 0 ||
		v.Usable > v.Complete || v.Rejected < 0 || v.Votes < 0 || v.Votes > v.Usable ||
		!z.Score.Have || (z.LoadedID != "E36D2E1A" && z.LoadedID != "3542FB99") || z.Origin == "" || !z.Available ||
		v.State != z.ScanState || v.Ticket != z.Ticket || v.Complete != z.Complete || v.Rejected != z.Rejected {
		return false
	}
	if v.State != 1 && v.State != 2 && v.State != 8 && v.State != 9 {
		return false
	}
	if s.Ticket != 0 && (s.Ticket != v.Ticket || s.Origin != z.Origin || s.LoadedID != z.LoadedID ||
		v.Complete < s.Complete || v.Rejected < s.Rejected || v.Usable < s.Usable) {
		return false
	}
	if v.State == 2 && !(v.Votes >= 2 && (v.Channel == 0 && z.Score.Air >= 750 || v.Channel == 1 && z.Score.Aroma >= 750)) {
		return false
	}
	n := v.Complete - 1
	if saved := s.Cycles[n]; saved.Have && saved != z.Score {
		return false
	}
	if !s.Cycles[n].Have && z.Conditioned && z.LoadedID == "3542FB99" && v.Rejected == 0 && n < len(s.Start) {
		s.Start[n] = v.Profile
	}
	s.Cycles[n] = z.Score
	s.Ticket = v.Ticket
	s.LoadedID = z.LoadedID
	s.Conditioned = z.Conditioned
	s.Origin = z.Origin
	s.Complete = v.Complete
	s.Rejected = v.Rejected
	s.Usable = v.Usable
	s.Votes = v.Votes
	return true
}

// Never reissue op 1. Additional reads are best-effort and cannot change
// the firmware result. A missing score does not discard a valid final vote.
func ObserveScan(ctx context.Context, link Link, supported bool, observe func(Reading, ScanTrace)) (Reading, ScanTrace, error) {
	q := &QueryLink{Link: link}
	var history ScanTrace
	final, err := Scan(ctx, q, func(v Reading) {
		history.ReceiptMS = time.Now().UnixMilli()
		if supported && !v.Reference && v.Complete > 0 && v.Complete <= len(history.Cycles) &&
			(v.State >= 2 || !history.Cycles[v.Complete-1].Have || history.Rejected != v.Rejected) {
			budget, stop := context.WithTimeout(ctx, 5300*time.Millisecond)
			z, e := Info(budget, q)
			stop()
			if e == nil {
				history.Merge(v, z)
			}
		}
		history.Retries = q.Retries
		if observe != nil {
			observe(v, history)
		}
	})
	history.Retries = q.Retries
	return final, history, err
}
