//go:build windows

package device

import (
	"bytes"
	"context"
	"crypto/aes"
	"crypto/cipher"
	"crypto/ecdh"
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"fmt"
	"hash/crc32"
	"io"
	"net"
	"os"
	"testing"
	"time"
)

// A transient card on loopback. The production connection dialog refuses
// loopback, so no real controller key, pairing record or hardware is used.
type benchCard struct {
	owner                      *ecdh.PublicKey
	version                    uint32
	payload                    []byte
	streams, completed, chunks int
	compared                   string
}

func (b *benchCard) record(c net.Conn) error {
	defer c.Close()
	c.SetDeadline(time.Now().Add(15 * time.Second))
	var header [4]byte
	read := func(dst []byte) error { _, err := io.ReadFull(c, dst); return err }
	if e := read(header[:]); e != nil {
		return e
	}
	pair := string(header[:]) == "IC2P"
	if pair {
		var p [65]byte
		if e := read(p[:]); e != nil {
			return e
		}
		if !bytes.Equal(p[:], b.owner.Bytes()) {
			return fmt.Errorf("unexpected owner")
		}
	} else if string(header[:]) != "IC22" {
		return fmt.Errorf("unexpected link mode")
	}
	card, e := ecdh.P256().GenerateKey(rand.Reader)
	if e != nil {
		return e
	}
	point := card.PublicKey().Bytes()
	shared, e := card.ECDH(b.owner)
	if e != nil {
		return e
	}
	hash := func(d byte) []byte {
		h := sha256.New()
		h.Write([]byte{d})
		h.Write(shared)
		h.Write(b.owner.Bytes())
		h.Write(point)
		return h.Sum(nil)
	}
	if pair {
		b.compared = fmt.Sprintf("%06d", be.Uint32(hash(1))%1000000)
	}
	mac := hmac.New(sha256.New, hash(2))
	mac.Write([]byte("InkCard/Music/1"))
	cipherKey, e := aes.NewCipher(mac.Sum(nil))
	if e != nil {
		return e
	}
	g, e := cipher.NewGCM(cipherKey)
	if e != nil {
		return e
	}
	if e = exactWrite(c, header[:]); e != nil {
		return e
	}
	if e = exactWrite(c, point); e != nil {
		return e
	}
	receive := func(kind byte, n uint32, size int) ([]byte, error) {
		x := make([]byte, size+g.Overhead())
		if e := read(x); e != nil {
			return nil, e
		}
		iv := [12]byte{kind}
		be.PutUint32(iv[8:], n)
		return g.Open(nil, iv[:], x, nil)
	}
	for n := uint32(0); ; n++ {
		q, e := receive('C', n, 192)
		if e != nil {
			return e
		}
		var reply Frame
		more := false
		switch q[0] {
		case 'P':
			if !pair || string(q[:11]) != "PAIR-LINK-2" {
				return fmt.Errorf("pair")
			}
			reply[0] = 'P'
			reply[2] = 2
		case 'D':
			if q[1] != 0 {
				return fmt.Errorf("op %d", q[1])
			}
			reply[0] = 'D'
			reply[3] = 1
			le.PutUint32(reply[4:], b.version)
		case 'X':
			if n == 0 {
				b.streams++
			}
			b.chunks++
			pos, size := le.Uint32(q[4:]), le.Uint32(q[8:])
			if q[1] != 5 || q[2] != 1 || q[3] != 9 || pos != n*176 || size != 48012 {
				return fmt.Errorf("bulk request %d", pos)
			}
			for i := uint32(0); i < min(size-pos, 176); i++ {
				if q[16+i] != byte(pos+i) {
					return fmt.Errorf("bulk body at %d", i+pos)
				}
			}
			more = pos+176 < size
			reply[0] = 'D'
			reply[2] = 5
			reply[3] = 1
			le.PutUint32(reply[4:], min(pos+176, size))
		case 'U':
			op := q[1]
			length := int(be.Uint32(q[4:]))
			if !bytes.Equal(q[12:12+len(Target)], []byte(Target)) || op > 2 || op != 0 && length != len(b.payload) {
				return fmt.Errorf("OTA header")
			}
			digest := sha256.Sum256(b.payload[:length])
			if !bytes.Equal(digest[:], q[40:72]) {
				return fmt.Errorf("image digest")
			}
			ack := func(stage byte) error {
				var data [32]byte
				copy(data[:], "IKU1")
				data[4], data[6], data[7] = stage, 1, 1
				be.PutUint32(data[8:], b.version)
				be.PutUint32(data[12:], uint32(length))
				be.PutUint32(data[16:], MaxOTA)
				iv := [12]byte{'R', stage}
				return exactWrite(c, g.Seal(nil, iv[:], data[:], nil))
			}
			if e := ack(0); e != nil || op == 0 {
				return e
			}
			for i := 0; i < length; i += 4096 {
				size := min(length-i, 4096)
				data, e := receive('D', uint32(i), size)
				if e != nil || !bytes.Equal(data, b.payload[i:i+size]) {
					return fmt.Errorf("OTA at %d", i)
				}
			}
			if e := ack(1); e != nil || op == 1 {
				return e
			}
			token, e := receive('A', 0, len(digest))
			if e != nil || !bytes.Equal(token, digest[:]) {
				return fmt.Errorf("confirmation")
			}
			if e := ack(2); e != nil {
				return e
			}
			b.completed++
			b.version = be.Uint32(q[8:])
			return nil
		default:
			return fmt.Errorf("unsupported request")
		}
		iv := [12]byte{'S'}
		be.PutUint32(iv[8:], n)
		if e := exactWrite(c, g.Seal(nil, iv[:], reply[:], nil)); e != nil || !more {
			return e
		}
	}
}

func sampleBundle(t *testing.T) Bundle {
	t.Helper()
	if p := os.Getenv("INKCARD_TEST_MANIFEST"); p != "" {
		b, err := LoadOTA(p)
		if err != nil {
			t.Fatal(err)
		}
		return b
	}
	p := make([]byte, 96+19347)
	copy(p, "RBL\x00\x02\x01")
	copy(p[12:], "app")
	for i := 96; i < len(p); i++ {
		p[i] = byte(i)
	}
	le.PutUint32(p[76:], crc32.ChecksumIEEE(p[96:]))
	le.PutUint32(p[84:], 3500000)
	le.PutUint32(p[88:], uint32(len(p)-96))
	le.PutUint32(p[92:], crc32.ChecksumIEEE(p[:92]))
	return Bundle{Target: Target, Version: 0x40001, File: "app_pack.rbl", Bytes: len(p), Payload: p, SHA256: fmt.Sprintf("%x", sha256.Sum256(p))}
}

func TestWiFiHubOnLoopback(t *testing.T) {
	if localAddress("127.0.0.1") || localAddress("127.0.0.1:7259") || localAddress("example.org") || !localAddress("192.168.1.5") {
		t.Fatal("native address policy")
	}
	key, e := ecdh.P256().GenerateKey(rand.Reader)
	if e != nil {
		t.Fatal(e)
	}
	img := sampleBundle(t)
	bad := img
	bad.SHA256 = "invalid"
	if bad.Validate() == nil {
		t.Fatal("damaged manifest accepted")
	}
	b := &benchCard{owner: key.PublicKey(), payload: img.Payload, version: img.Version - 1}
	ctx, end := context.WithTimeout(context.Background(), 30*time.Second)
	defer end()
	ln, e := net.Listen("tcp4", "127.0.0.1:7259")
	if e != nil {
		t.Fatal(e)
	}
	defer ln.Close()
	done := make(chan error, 1)
	go func() {
		for i := 0; i < 8; i++ {
			c, e := ln.Accept()
			if e != nil {
				done <- e
				return
			}
			if e = b.record(c); e != nil {
				done <- fmt.Errorf("session %d: %w", i, e)
				return
			}
		}
		done <- nil
	}()
	h := &Hub{Target: "127.0.0.1", Method: "wifi", key: key}
	defer h.Close()
	var q Frame
	var code string
	copy(q[:], "PAIR-LINK-2")
	r, e := h.exchange(ctx, q, true, func(x string) { code = x })
	if e != nil || r[0] != 'P' || r[2] != 2 {
		t.Fatal("enrollment", e)
	}
	h.Slot = 2
	air := func() {
		q = Frame{'D'}
		r, e = h.Exchange(ctx, q)
		if e != nil || le.Uint32(r[4:]) != img.Version-1 {
			t.Fatal("status", e)
		}
	}
	air()
	for pos := 0; pos < 48012; pos += 176 {
		q = Frame{'D', 5, 1, 9}
		le.PutUint32(q[4:], uint32(pos))
		le.PutUint32(q[8:], 48012)
		for i := pos; i < min(pos+176, 48012); i++ {
			q[16+i-pos] = byte(i)
		}
		r, e = h.Exchange(ctx, q)
		if e != nil || le.Uint32(r[4:]) != uint32(min(pos+176, 48012)) {
			t.Fatal("transfer", pos, e)
		}
	}
	if h.stream != nil {
		t.Fatal("file boundary")
	}
	air()
	state, e := h.Update(ctx, nil, false, nil)
	if e != nil || !state.External || state.Version != img.Version-1 {
		t.Fatal("OTA status", state, e)
	}
	progress := 0
	state, e = h.Update(ctx, &img, false, func(n int) { progress = n })
	if e != nil || progress != img.Bytes || state.Rebooting || state.Running {
		t.Fatal("rehearsal", state, e)
	}
	state, e = h.Update(ctx, &img, true, nil)
	if e != nil || !state.Running || state.Version != img.Version {
		t.Fatal("post-install handshake", state, e)
	}
	select {
	case e := <-done:
		if e != nil {
			t.Fatal(e)
		}
	case <-ctx.Done():
		t.Fatal(ctx.Err())
	}
	if b.streams != 1 || b.chunks != 273 || b.completed != 1 || len(code) != 6 || b.compared != code {
		t.Fatal("stream/commit/code")
	}
	t.Logf("paired, one connection for %d photo chunks, %d bytes rehearsed and installed in memory, new version confirmed", b.chunks, img.Bytes)
}

func TestReplayPolicy(t *testing.T) {
	for i := 0; i < 256; i++ {
		if retryableRead(Frame{'D', 19, byte(i), 1}) != (i == 0) {
			t.Fatalf("home reporting subcommand %d replay", i)
		}
	}
	for i := 0; i < 256; i++ {
		op := byte(i)
		pure := op == 0 || op == 3
		if retryableRead(Frame{'D', op}) != (pure || op == 5 || op == 8 || op == 12 || op == 17 || op == 20) || retryableRead(Frame{'J', op}) != pure ||
			retryableRead(Frame{'A', op}) || retryableRead(Frame{'U', op}) {
			t.Fatalf("unexpected replay policy at %d", op)
		}
	}
}
