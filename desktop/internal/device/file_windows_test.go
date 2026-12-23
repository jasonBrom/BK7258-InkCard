//go:build windows

package device

import (
	"bytes"
	"context"
	"crypto/aes"
	"crypto/cipher"
	"fmt"
	"testing"
)

func TestWindowTransport(t *testing.T) {
	const size = 3215642
	q := Frame{'B', 5, 10, 1}
	le.PutUint32(q[8:], size)
	data := make([]byte, size)
	for i := range data {
		data[i] = byte(i % 251)
	}
	for offset := 0; offset < size; offset += WindowSize {
		n := min(WindowSize, size-offset)
		le.PutUint32(q[4:], uint32(offset))
		le.PutUint32(q[16:], uint32(n))
		if e := validWindow(q, n); e != nil {
			t.Fatal(e)
		}
		raw := make([]byte, 16)
		le.PutUint32(raw, uint32(offset))
		c, _ := aes.NewCipher(raw)
		g, _ := cipher.NewGCM(c)
		for _, mode := range []string{"pass", "bad-position", "truncated", "missing-final", "early", "reject"} {
			pos := offset
			var blocks int
			send := func(_ context.Context, seq int, wire []byte) ([]byte, error) {
				stage := byte(0)
				iv := [12]byte{'C'}
				if seq >= 0 {
					if seq != blocks {
						t.Fatal("sequence")
					}
					blocks++
					iv[0] = 'B'
					be.PutUint32(iv[8:], uint32(pos))
				}
				body, e := g.Open(nil, iv[:], wire, nil)
				if e != nil {
					t.Fatal(e)
				}
				if seq < 0 {
					if !bytes.Equal(body, q[:]) {
						t.Fatal("header")
					}
				} else {
					if len(body) != min(4096, offset+n-pos) || !bytes.Equal(body, data[pos:pos+len(body)]) {
						t.Fatal("body")
					}
					pos += len(body)
					if mode != "early" && (pos < offset+n || mode == "missing-final") {
						return nil, nil
					}
					stage = 1
				}
				var ack [32]byte
				copy(ack[:], "ICF1")
				ack[4] = stage
				be.PutUint32(ack[8:], uint32(pos))
				if mode == "bad-position" {
					ack[9]++
				}
				if mode == "reject" {
					ack[5] = 6
				}
				if mode == "early" && stage == 1 {
					be.PutUint32(ack[8:], uint32(offset+n))
				}
				if mode == "truncated" {
					return ack[:], nil
				}
				iv = [12]byte{'F', stage}
				return g.Seal(nil, iv[:], ack[:], nil), nil
			}
			e := streamFile(context.Background(), g, q, data[offset:offset+n], send, func(i int) {
				if i != pos {
					t.Fatal("progress")
				}
			})
			if (e == nil) != (mode == "pass") {
				t.Fatal(fmt.Sprintf("%d %s: %v", offset, mode, e))
			}
			if mode == "pass" && (pos != offset+n || blocks != (n+4095)/4096) {
				t.Fatal("partial")
			}
		}
	}
	for _, wrong := range []Frame{{'U', 1}, {'B', 5, 10, 8}, {'B', 5, 7}, {'B', 5, 6}, {'B', 5, 21}} {
		copy(wrong[4:], q[4:])
		if validWindow(wrong, size%WindowSize) == nil {
			t.Fatal("forbidden endpoint")
		}
	}
	if validWindow(q, WindowSize) == nil {
		t.Fatal("overflow")
	}
}
