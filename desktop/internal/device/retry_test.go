package device

import (
	"context"
	"errors"
	"inkcard.local/studio/internal/hp"
	"testing"
	"time"
)

type burstLink struct {
	base                     mock
	fail, order, part, tried int
	err                      error
	cancel                   context.CancelFunc
	changed                  bool
	seen                     Frame
}

func (l *burstLink) Exchange(ctx context.Context, x Frame) (Frame, error) {
	if x[1] == 3 && int(x[2]) == l.part && int(x[3]) == l.order {
		if l.tried == 0 {
			l.seen = x
		} else if x != l.seen {
			l.changed = true
		}
		l.tried++
		if _, ok := ctx.Deadline(); !ok {
			return Frame{}, errors.New("read without deadline")
		}
		if l.tried <= l.fail {
			if l.cancel != nil {
				l.cancel()
			}
			return Frame{}, l.err
		}
	}
	return l.base.Exchange(ctx, x)
}

func TestCaptureTransientReadRecovery(t *testing.T) {
	src, e := hp.Example()
	if e != nil {
		t.Fatal(e)
	}
	req := Request{Source: src[0].Source, Goal: 20}
	fatal := errors.New("response inconsistent")
	for _, spec := range []struct {
		name       string
		part, fail int
		err        error
		cancel     bool
		want       int
	}{
		{"N2 two first half timeouts", 0, 2, incompleteResponse, false, 20},
		{"N2 two second half timeouts", 1, 2, context.DeadlineExceeded, false, 20},
		{"third retry", 0, 3, incompleteResponse, false, 20},
		{"bounded", 1, 10, incompleteResponse, false, 13},
		{"cancel", 1, 1, incompleteResponse, true, 13},
		{"fatal", 0, 1, fatal, false, 13},
	} {
		t.Run(spec.name, func(t *testing.T) {
			ctx, stop := context.WithTimeout(context.Background(), 5*time.Second)
			defer stop()
			b := burstLink{base: mock{cs: src, req: req}, order: 14, part: spec.part, fail: spec.fail, err: spec.err}
			if spec.cancel {
				b.cancel = stop
			}
			var saved, retries int
			e := acquire(ctx, &b, req, func(v Progress, c *hp.Cycle) error {
				if c == nil {
					return nil
				}
				if *c != src[saved] || v.Accepted != saved+1 || v.ReadRetries < retries {
					t.Fatal("different or duplicated output")
				}
				saved++
				retries = v.ReadRetries
				return nil
			}, 0)
			if b.changed || saved != spec.want || b.base.start != 1 {
				t.Fatal(saved, b.changed, b.base.start, e)
			}
			if saved == 20 {
				if e != nil || retries != b.fail || b.tried != 1+b.fail || b.base.stop != 0 {
					t.Fatal(e, retries, b.tried, b.base.stop)
				}
			} else {
				if e == nil || b.base.stop != 1 {
					t.Fatal(e, b.base.stop)
				}
				if spec.cancel && !errors.Is(e, context.Canceled) {
					t.Fatal(e)
				}
				if spec.fail > 3 && (b.tried != 4 || !errors.Is(e, incompleteResponse)) {
					t.Fatal(e, b.tried)
				}
				if (spec.err == fatal || spec.cancel) && b.tried != 1 {
					t.Fatal(e, b.tried)
				}
			}
		})
	}
}
