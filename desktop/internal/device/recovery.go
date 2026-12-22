package device

import "time"

// These are first observations made by the desktop in this connection.
// They are not heater-off timestamps or panel refresh times. Unknown stays
// zero. Only a locally observed transition permits starting the stopwatch.
type Recovery struct {
	Ticket                 uint32
	Finished, Climate, Gas int64
}

func (r *Recovery) Observe(t time.Time, v Reading, z Extension, own bool) {
	at := t.UnixMilli()
	if v.Ticket == 0 || v.Reference || v.Goal != 0 || v.Status != 0 {
		*r = Recovery{}
		return
	}
	if v.State == 1 {
		*r = Recovery{Ticket: v.Ticket}
		return
	}
	if v.State != 2 && v.State != 8 && v.State != 9 {
		*r = Recovery{}
		return
	}
	if r.Ticket != v.Ticket {
		*r = Recovery{}
		if !own {
			return
		}
		r.Ticket = v.Ticket
	}
	if r.Finished == 0 {
		// A first observation already containing live air cannot give a
		// trustworthy delay from the end of the preceding scan.
		if v.Fresh && v.Serial != 0 {
			*r = Recovery{}
			return
		}
		r.Finished = at
		return
	}
	if at < r.Finished || at < r.Climate || at < r.Gas {
		*r = Recovery{}
		return
	}
	a := z.Ambient
	if !z.HasAmbient() || a == nil || !z.Available || z.Ticket != r.Ticket || z.ScanState != v.State ||
		!v.Fresh || !a.Fresh || v.Serial == 0 || v.Serial != z.Serial || a.Published != v.MS || a.Power {
		return
	}
	// Only count a sampled, matched result after both packets have been checked.
	if r.Climate == 0 && a.Pair && v.Valid {
		r.Climate = at
	}
	if r.Gas == 0 && a.Gas && !a.Recovering && v.IAQ10 >= 0 && v.Grade > 0 && v.Stable && v.RunIn {
		r.Gas = at
	}
}
