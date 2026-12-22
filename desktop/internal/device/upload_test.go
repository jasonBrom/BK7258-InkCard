package device

import (
	"bufio"
	"context"
	"encoding/hex"
	"fmt"
	"inkcard.local/studio/internal/hp"
	"io"
	"os"
	"os/exec"
	"testing"
	"time"
)

type cLink struct {
	cmd    *exec.Cmd
	input  io.WriteCloser
	output *bufio.Scanner
}

func (c *cLink) Exchange(ctx context.Context, f Frame) (Frame, error) {
	var r Frame
	if ctx.Err() != nil {
		return r, ctx.Err()
	}
	if _, e := fmt.Fprintf(c.input, "%x\n", f[:]); e != nil {
		return r, e
	}
	if !c.output.Scan() {
		return r, io.ErrUnexpectedEOF
	}
	n, e := hex.Decode(r[:], c.output.Bytes())
	if n != 192 || e != nil {
		return Frame{}, io.ErrUnexpectedEOF
	}
	return r, nil
}
func TestCInterface(t *testing.T) {
	checkCInterface(t, os.Getenv("INK_PROTOCOL_HOST"), "3.0.6")
}
func TestCInterface307(t *testing.T) {
	checkCInterface(t, os.Getenv("INK_PROTOCOL_307"), "3.0.7")
}
func checkCInterface(t *testing.T, path, version string) {
	if path == "" {
		t.Skip("optional C interop test")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 12*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, path, "frames")
	stdin, e := cmd.StdinPipe()
	if e != nil {
		t.Fatal(e)
	}
	stdout, e := cmd.StdoutPipe()
	if e != nil {
		t.Fatal(e)
	}
	if e = cmd.Start(); e != nil {
		t.Fatal(e)
	}
	link := &cLink{cmd, stdin, bufio.NewScanner(stdout)}
	ext, e := Info(ctx, link)
	if e != nil || !ext.Card || !ext.EValid || ext.PPM != 777 || ext.Grade != 2 || ext.Version != version {
		t.Fatal(ext, e)
	}
	b, e := os.ReadFile(os.Getenv("INK_LOCAL_FIX"))
	if e != nil {
		t.Fatal(e)
	}
	received := 0
	if e = Upload(ctx, link, 189151, b, func(k, n int) {
		if k <= received || k > n {
			t.Fatal("bad progress")
		}
		received = k
	}); e != nil {
		t.Fatal(e)
	}
	if received != 356 {
		t.Fatal(received)
	}
	ext, e = Info(ctx, link)
	if e != nil || ext.Kind != 2 || ext.Count != 2 || ext.State != 4 || ext.ModelID == "" {
		t.Fatal(e, ext)
	}
	t.Logf("Go -> C -> emulated TF readback: %s / %d bytes / eCO2=%d (fixture)", ext.ModelID, ext.Got, ext.PPM)
	n := 0
	req := Request{Source: hp.Source{Board: 10, Sensor: 23, Session: 570008}, Goal: 2, Tag: 3}
	if e = acquire(ctx, link, req, func(v Progress, c *hp.Cycle) error {
		if c == nil {
			return nil
		}
		n++
		if !v.HasReasons || v.Reasons != ([5]uint16{1, 1, 1, 1, 1}) || v.Rejected != 5 || c.Seq != uint16(n+5) || c.Session != 570008 || c.Tag != 3 || c.P[7].Ohms != uint32(1300704+n) {
			t.Fatal(v, c)
		}
		return nil
	}, 0); e != nil || n != 2 {
		t.Fatal(e, n)
	}
	t.Logf("C HP-354 -> Go: 2 valid / 5 rejected, Q1 reason counts and wire CRC verified")
	stdin.Close()
	if e = cmd.Wait(); e != nil {
		t.Fatal(e)
	}
}
