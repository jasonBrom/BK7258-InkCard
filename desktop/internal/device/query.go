package device

import (
	"context"
	"errors"
	"io"
	"time"
)

// QueryLink retries only the two empty status probes. Commands that may
// start a heater job or alter state are never sent twice. Partial frames
// and their fragments are discarded by Exchange between attempts.
// A link belongs to a single foreground operation.
type QueryLink struct {
	Link
	Retries int
}

func transient(err error) bool {
	return errors.Is(err, incompleteResponse) || errors.Is(err, context.DeadlineExceeded) || errors.Is(err, io.EOF)
}
func (q *QueryLink) Exchange(ctx context.Context, f Frame) (Frame, error) {
	if err := ctx.Err(); err != nil {
		return Frame{}, err
	}
	if f != command(0, 0, 0, 0) && f != (transfer{}).frame(8, 0) {
		return q.Link.Exchange(ctx, f)
	}
	var last error
	for i, wait := range []time.Duration{0, 140 * time.Millisecond, 320 * time.Millisecond} {
		if i > 0 {
			if err := pause(ctx, wait); err != nil {
				return Frame{}, err
			}
			q.Retries++
		}
		sub, stop := context.WithTimeout(ctx, 2700*time.Millisecond)
		v, err := q.Link.Exchange(sub, f)
		stop()
		if ctx.Err() != nil {
			return Frame{}, ctx.Err()
		}
		if err == nil {
			return v, nil
		}
		if !transient(err) {
			return Frame{}, err
		}
		last = err
	}
	return Frame{}, last
}
