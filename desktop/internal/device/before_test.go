package device

import (
	"context"
	"inkcard.local/studio/internal/hp"
	"testing"
)

func TestObserveBeforeCommandNoWait(t *testing.T) {
	cs, e := hp.Example()
	if e != nil {
		t.Fatal(e)
	}
	req := Request{Source: cs[0].Source, Goal: len(cs)}
	l := mock{cs: cs, req: req}
	calls, observed := 0, 0
	e = acquireObserved(context.Background(), &l, req, func(_ Progress, c *hp.Cycle) error {
		if c != nil {
			calls++
		}
		return nil
	}, 0, func(v Reading) {
		if l.start != 0 || v.Ticket != 132 || !v.Ready || v.Stable || v.RunIn {
			t.Fatal("wrong pre-command status", v)
		}
		observed++
	})
	if e != nil || observed != 1 || calls != req.Goal || l.start != 1 || l.stop != 0 {
		t.Fatal(e, observed, calls, l.start, l.stop)
	}
}
