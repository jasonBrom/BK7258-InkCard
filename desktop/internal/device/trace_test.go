package device

import (
	"context"
	"errors"
	"io"
	"testing"
	"time"
)

type dropQuery struct {
	calls  int
	req    Frame
	e      error
	drop   int
	cancel context.CancelFunc
}

func (d *dropQuery) Exchange(ctx context.Context, f Frame) (Frame, error) {
	if d.calls > 0 && d.req != f {
		panic("different query")
	}
	d.req = f
	d.calls++
	if d.cancel != nil {
		d.cancel()
	}
	if d.calls <= d.drop {
		return Frame{7}, d.e
	}
	return Frame{9}, nil
}

func TestOnlyStatusCanRetry(t *testing.T) {
	for i := 0; i < 11; i++ {
		for _, m := range []Frame{command(byte(i), 0, 0, 0), command(byte(i), 'M', '3', 0), command(byte(i), 0, 0, 1)} {
			d := &dropQuery{drop: 2, e: incompleteResponse}
			q := QueryLink{Link: d}
			b, e := q.Exchange(context.Background(), m)
			if m == (Frame{'A', 0}) || m == (Frame{'A', 8, 'M', '3'}) {
				if d.calls != 3 || q.Retries != 2 || e != nil || b != (Frame{9}) {
					t.Fatal(d, q, e, b[0])
				}
			} else if d.calls != 1 || q.Retries != 0 || e == nil {
				t.Fatal(i, d.calls)
			}
		}
	}
}
func TestQueryLimits(t *testing.T) {
	for _, x := range []struct {
		e      error
		cancel bool
		calls  int
	}{
		{errors.New("malformed"), false, 1}, {io.EOF, false, 3}, {context.DeadlineExceeded, false, 3},
		{incompleteResponse, true, 1}, {context.Canceled, false, 1},
	} {
		d := &dropQuery{drop: 10, e: x.e}
		ctx, end := context.WithCancel(context.Background())
		if x.cancel {
			d.cancel = end
		}
		q := QueryLink{Link: d}
		b, e := q.Exchange(ctx, command(0, 0, 0, 0))
		end()
		if d.calls != x.calls || e == nil || b != (Frame{}) || q.Retries != x.calls-1 {
			t.Fatal(d, q, e)
		}
		q.Exchange(ctx, command(0, 0, 0, 0))
		if d.calls != x.calls {
			t.Fatal("called after cancellation")
		}
	}
}

// Observed score sequences. The 2nd cycle on ticket 5 is deliberately
// unavailable. The test mocks transport, and never replays a real command.
type fieldLink struct {
	ticket                      int
	start, idx, attempt, detail int
	scores, drop, usable, votes []int
}

func (f *fieldLink) Exchange(ctx context.Context, u Frame) (Frame, error) {
	base := Frame{'A', 0, 2, 1}
	set := func(i, n int) { le.PutUint32(base[4+4*i:], uint32(n)) }
	set(0, f.ticket-1)
	switch u[1] {
	case 1:
		f.start++
		if f.start > 1 {
			panic("start twice")
		}
		return base, nil
	case 0:
		if f.start == 0 {
			return base, nil
		}
		f.attempt++
		if f.attempt == 2 {
			return Frame{}, incompleteResponse
		}
		i := f.idx
		f.idx++
		set(0, f.ticket)
		set(20, 1)
		set(21, i+1)
		set(22, f.drop[i])
		set(23, f.usable[i])
		set(27, f.votes[i])
		if i+1 == len(f.scores) {
			set(20, 2)
			copy(base[156:], []byte("空气"))
		}
		return base, nil
	case 8:
		f.detail++
		i := f.idx - 1
		r := Frame{'A', 0, 8}
		r[16] = 3
		r[18] = 11
		r[19] = 3
		r[60] = 1
		r[63] = 2
		r[74] = 2
		r[75] = 2
		if i+1 == len(f.scores) {
			r[60] = 2
		}
		le.PutUint32(r[36:], uint32(f.ticket))
		le.PutUint32(r[44:], 0xe36d2e1a)
		le.PutUint16(r[56:], uint16(i+1))
		le.PutUint16(r[58:], uint16(f.drop[i]))
		if f.scores[i] < 0 {
			// A diagnostic from a different ticket may not fill a missing slot.
			le.PutUint32(r[36:], uint32(f.ticket-1))
			le.PutUint16(r[48:], 901)
			le.PutUint16(r[50:], 99)
		} else {
			le.PutUint16(r[48:], uint16(1000-f.scores[i]))
			le.PutUint16(r[50:], uint16(f.scores[i]))
		}
		return r, nil
	}
	panic("unexpected operation")
}

func TestBlindRuns(t *testing.T) {
	for _, trial := range []*fieldLink{
		{ticket: 4, scores: []int{998, 259, 159, 172}, drop: []int{0, 0, 0, 0}, usable: []int{1, 1, 2, 3}, votes: []int{1, 0, 1, 2}},
		{ticket: 5, scores: []int{999, -1, 186}, drop: []int{1, 2, 2}, usable: []int{1, 2, 3}, votes: []int{0, 1, 2}},
	} {
		ctx, done := context.WithTimeout(context.Background(), 25*time.Second)
		var prior int64
		final, q, e := ObserveScan(ctx, trial, true, func(r Reading, v ScanTrace) {
			if v.ReceiptMS < prior || v.Ticket != r.Ticket {
				t.Fatal("progress identity")
			}
			prior = v.ReceiptMS
		})
		done()
		if e != nil || trial.start != 1 || q.Retries != 1 || q.Ticket != uint32(trial.ticket) || final.Name != "空气" || final.Votes != 2 || final.Channel != 0 || q.Complete != len(trial.scores) {
			t.Fatal(final, q, e)
		}
		for i, p := range trial.scores {
			a := q.Cycles[i]
			if (p < 0) == a.Have || p >= 0 && (a.Aroma != p || a.Air+p != 1000) {
				t.Fatal(a, p)
			}
		}
	}
}
func TestAcceptOnlyMatchingChannels(t *testing.T) {
	d := fieldLink{ticket: 5, idx: 1, scores: []int{187}, drop: []int{0}}
	f, _ := d.Exchange(context.Background(), Frame{'A', 8, 'M', '3'})
	v := Reading{Ticket: 5, State: 2, Votes: 2, Complete: 1, Usable: 1}
	z := ScanTrace{}
	if z.Merge(v, Extension{}) {
		t.Fatal("unmatched")
	}
	v.Complete = 2
	v.Usable = 2
	le.PutUint16(f[56:], 2)
	get := func(b Frame) Extension { a, _ := (transfer{}).unpack(b, 8); return a }
	for _, m := range []struct {
		i int
		b byte
	}{
		{18, 7}, {44, 0}, {60, 1}, {61, 1}, {62, 1}, {63, 3}, {74, 0}, {75, 0}, {56, 3}, {58, 2}, {36, 4}, {49, 20}, {50, 0},
	} {
		r := f
		r[m.i] = m.b
		if z.Merge(v, get(r)) {
			t.Fatalf("mismatch %d", m.i)
		}
	}
	if !z.Merge(v, get(f)) || z.Cycles[0].Have || z.Cycles[1].Air != 813 {
		t.Fatal(z)
	}
	orig := z
	le.PutUint16(f[48:], 808)
	le.PutUint16(f[50:], 192)
	if z.Merge(v, get(f)) || orig != z {
		t.Fatal("rewrote score")
	}
}
func TestRecoveryObservedTimes(t *testing.T) {
	var r Recovery
	after := func(x int) time.Time { return time.Unix(int64(1700000000+x), 0) }
	before := Reading{State: 1, Ticket: 7}
	done := Reading{State: 2, Ticket: 7}
	r.Observe(after(0), done, Extension{}, false)
	if r.Ticket != 0 {
		t.Fatal("assumed a time on connect")
	}
	r.Observe(after(1), before, Extension{}, false)
	r.Observe(after(10), done, Extension{}, false)
	a := Reading{State: 2, Ticket: 7, Serial: 32, MS: 70000, Fresh: true, Valid: true, IAQ10: -1}
	z := Extension{Ticket: 7, Serial: 32, Version: "3.0.11", Available: true, ScanState: 2, Ambient: &Ambient{Pair: true, Fresh: true, Recovering: true, Published: a.MS}}
	z.Serial++
	r.Observe(after(57), a, z, false)
	if r.Climate != 0 {
		t.Fatal("mixed")
	}
	z.Serial--
	r.Observe(after(72), a, z, false)
	if r.Gas != 0 || r.Climate-r.Finished != 62000 {
		t.Fatal(r)
	}
	a.Serial++
	a.Stable = true
	a.RunIn = true
	a.Grade = 3
	a.IAQ10 = 1000
	z.Serial++
	z.Ambient.Gas = true
	r.Observe(after(127), a, z, false)
	if r.Gas != 0 {
		t.Fatal("still recovering")
	}
	z.Ambient.Recovering = false
	r.Observe(after(140), a, z, false)
	r.Observe(after(150), a, z, false)
	if r.Gas-r.Finished != 130000 || r.Climate-r.Finished != 62000 {
		t.Fatal(r)
	}
	a.Ticket++
	r.Observe(after(170), a, z, false)
	if r != (Recovery{}) {
		t.Fatal("stale ticket")
	}
	r.Observe(after(172), a, z, true)
	if r != (Recovery{}) {
		t.Fatal("already released")
	}
	r.Observe(after(180), done, Extension{}, true)
	if r.Finished == 0 {
		t.Fatal("no end")
	}
	r.Observe(after(179), done, Extension{}, false)
	if r != (Recovery{}) {
		t.Fatal("clock")
	}
}
