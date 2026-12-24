package device

import (
	"context"
	"errors"
	"hash/crc32"
	"inkcard.local/studio/internal/hp"
	"testing"
	"time"
)

type timedBoard struct {
	mock
	older bool
	early bool
}

func (x *timedBoard) Exchange(ctx context.Context, q Frame) (Frame, error) {
	v13 := SupportsConditioning(x.req.Version)
	if q[1] == 2 && ((v13 && q[168] != 13) || (!v13 && q[168] != 0)) {
		return Frame{}, errors.New("wrong T01 negotiation")
	}
	if q[1] == 2 && (string(q[8:11]) != "T01" || q[11] != 1 || string(q[44:53]) != "未标记" || le.Uint32(q[12:]) != 1) {
		return Frame{}, errors.New("metadata")
	}
	if q[1] != 3 {
		f, e := x.mock.Exchange(ctx, q)
		if !x.older {
			f[191] = 30
		}
		return f, e
	}
	n := len(x.cs)
	var f Frame
	if int(q[3]) > n {
		f = Frame{'A', 0, 3}
		le.PutUint32(f[4:], x.req.Source.Session)
		le.PutUint32(f[8:], 133)
		f[12], f[13], f[14] = 12, 200, 1
		le.PutUint16(f[16:], uint16(n))
		f[18], f[130] = 1, 1
		f[142] = 1
		if !x.early {
			le.PutUint32(f[144:], 1800013)
		}
	} else {
		var e error
		f, e = x.mock.Exchange(ctx, q)
		if e != nil {
			return f, e
		}
		le.PutUint32(f[144:], uint32(q[3])*10780)
	}
	f[128], f[129], f[140], f[141], f[143] = 'Q', '1', 'T', '1', 1
	return f, nil
}
func TestTimedWire(t *testing.T) {
	req := Request{Source: hp.Source{Board: 1, Sensor: 2, Session: 1234}, Goal: HalfHour, Tag: 1, Role: 1, Start: time.Now(), Names: hp.Neutral}
	cs := make([]hp.Cycle, 165)
	var ms uint32
	for i := range cs {
		c := hp.Cycle{Source: req.Source, Tag: 1, Seq: uint16(i + 1)}
		for j, v := range hp.Vector {
			ms += uint32(v[1]) * 140
			c.P[j] = hp.Point{MS: ms, CentiC: 2145, CentiRH: 5127, Pa: 101000, Ohms: 220000, Index: byte(ms / 140)}
		}
		w := c.Bytes()
		c.CRC = crc32.ChecksumIEEE(w[:])
		cs[i] = c
	}
	for k, version := range []string{"", "", "", "3.0.13", "4.0.0", "4.0.1", "4.0.2", "4.0.3", "4.0.4", "4.0.5", "4.0.6", "4.0.7", "4.0.8", "4.0.9", "4.0.10", "4.0.11", "4.0.12", "4.0.13", "4.0.14", "4.0.15", "4.0.16", "4.0.17", "4.0.18"} {
		if k >= 3 && !SupportsConditioning(version) {
			t.Fatalf("expected T01 negotiation for %s", version)
		}
		req.Version = version
		x := timedBoard{mock: mock{cs: cs, req: req}, older: k == 1, early: k == 2}
		var saved int
		var last Progress
		err := acquire(context.Background(), &x, req, func(v Progress, c *hp.Cycle) error {
			last = v
			if c != nil {
				saved++
			}
			return nil
		}, 0)
		if (k == 0 || k >= 3) && (err != nil || last.State != 12 || last.Rejected != 1 || saved != 165 || x.start != 1 || x.stop != 0) {
			t.Fatal("timed commit", last, err)
		}
		if k > 0 && k < 3 && err == nil || k == 1 && x.start > 0 {
			t.Fatal("unsupported or early")
		}
	}
}
