package device

import (
	"bytes"
	"context"
	"crypto/ecdh"
	"crypto/rand"
	"errors"
	"fmt"
	"io"
	"testing"

	"inkcard.local/studio/internal/hp"
)

type mock struct {
	cs                 []hp.Cycle
	req                Request
	start, stop, calls int
	fault              string
}

func (m *mock) Exchange(ctx context.Context, d Frame) (Frame, error) {
	resp := Frame{'A', 0, 2, 1}
	resp[188] = 60
	le.PutUint32(resp[4:], 132)
	if d[0] != 'A' {
		return Frame{}, errors.New("service")
	}
	switch d[1] {
	case 0:
		return resp, nil
	case 2:
		m.start++
		if m.fault == "request" {
			return Frame{}, io.EOF
		}
		if d[2] != byte(m.req.Goal) || d[3] != byte(m.req.Tag) || le.Uint32(d[4:]) != m.req.Source.Session {
			return Frame{}, errors.New("wrong start")
		}
		return resp, nil
	case 4:
		m.stop++
		return resp, nil
	case 3:
		order, part := int(d[3]), int(d[2])
		m.calls++
		f := Frame{'A', 0, 3, byte(part)}
		if m.fault == "retry" && m.calls == 1 {
			return Frame{}, io.EOF
		}
		le.PutUint32(f[4:], m.req.Source.Session)
		le.PutUint32(f[8:], 133)
		f[12], f[13], f[14], f[15] = 1, byte(m.req.Goal), byte(m.req.Tag), byte(order)
		if order == m.req.Goal {
			f[12] = 12
		}
		c := m.cs[order-1]
		le.PutUint16(f[16:], uint16(order))
		le.PutUint16(f[18:], c.Seq-uint16(order))
		le.PutUint16(f[20:], c.Seq)
		le.PutUint32(f[24:], c.CRC)
		raw := c.Bytes()
		copy(f[28:], raw[part*100:(part+1)*100])
		if part == 1 {
			switch m.fault {
			case "seq":
				f[20]++
			case "wrong":
				f[4]++
			case "ticket":
				f[8]++
			case "crc":
				f[28] ^= 128
			case "state":
				f[12] = 99
			case "stopped":
				f[12] = 11
			case "gap":
				f[1] = 4
			}
		}
		return f, nil
	}
	return Frame{}, io.EOF
}
func TestBatch(t *testing.T) {
	cs, e := hp.Example()
	if e != nil {
		t.Fatal(e)
	}
	req := Request{Source: cs[0].Source, Goal: len(cs)}
	for _, fault := range []string{"", "retry", "seq", "ticket", "wrong", "crc", "state", "stopped", "gap", "request", "disk"} {
		x := mock{cs: cs, req: req, fault: fault}
		var saved int
		e := acquire(context.Background(), &x, req, func(p Progress, c *hp.Cycle) error {
			if c == nil {
				return nil
			}
			if fault == "disk" {
				return errors.New("disk")
			}
			if *c != cs[saved] || p.Accepted != saved+1 {
				t.Fatal("wrong accepted")
			}
			saved++
			return nil
		}, 0)
		if fault == "" || fault == "retry" {
			if e != nil || saved != 50 || x.stop != 0 || x.start != 1 {
				t.Fatalf("good %s %v %d %+v", fault, e, saved, x.stop)
			}
		} else if e == nil || x.start != 1 || x.stop != 1 {
			t.Fatalf("bad %s %v %d", fault, e, x.stop)
		}
	}
}
func TestResponse(t *testing.T) {
	data := make([]byte, 208)
	for i := range data {
		data[i] = byte(207 - i)
	}
	var stream bytes.Buffer
	for i := 6; i >= 0; i-- {
		fmt.Fprintf(&stream, "AQ2=12345\r\nxxx IKR%d=%x\r\n", i, data[32*i:min(32*i+32, len(data))])
	}
	got, e := receive(context.Background(), &stream, 'R', 208)
	if e != nil || !bytes.Equal(data, got) {
		t.Fatal(e)
	}
	me, _ := ecdh.P256().GenerateKey(rand.Reader)
	peer, _ := ecdh.P256().GenerateKey(rand.Reader)
	g, e := channel(me, append([]byte("ICM1"), peer.PublicKey().Bytes()...))
	if e != nil || g.Overhead() != 16 {
		t.Fatal(e)
	}
	if _, e = channel(me, []byte("bad")); e == nil {
		t.Fatal("hello")
	}
}
