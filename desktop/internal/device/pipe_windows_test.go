//go:build windows

package device

import (
	"bufio"
	"context"
	"fmt"
	"os"
	"os/exec"
	"testing"
	"time"
)

func TestAirPipe(t *testing.T) {
	script := os.Getenv("INK_SHARE_TEST")
	if script == "" {
		t.Skip("optional Windows logger relay test")
	}
	name := fmt.Sprintf("COM%d", 50000+os.Getpid()%20000)
	ctx, end := context.WithTimeout(context.Background(), 15*time.Second)
	defer end()
	cmd := exec.CommandContext(ctx, "python", "-B", "-X", "utf8", script, name)
	cmd.Stderr = os.Stderr
	r, e := cmd.StdoutPipe()
	if e != nil {
		t.Fatal(e)
	}
	if e = cmd.Start(); e != nil {
		t.Fatal(e)
	}
	s := bufio.NewScanner(r)
	if !s.Scan() || s.Text() != "READY" {
		t.Fatal("startup")
	}
	for j := 0; j < 3; j++ {
		p, e := shared(name)
		if e != nil {
			t.Fatal(e)
		}
		if q, e := shared(name); e == nil {
			q.Close()
			t.Fatal("second client")
		}
		if j == 0 {
			fmt.Fprint(p, "foreign\r\n")
		} else {
			fmt.Fprint(p, "\r\nap_cmd inkmu.h\r\n")
			v, e := receive(ctx, p, 'H', 69)
			if e != nil || v[68] != 68 {
				t.Fatal("hello", e)
			}
			for i := 0; i < 7; i++ {
				fmt.Fprintf(p, "ap_cmd inkmu.%d%x\r\n", i, make([]byte, min(32, 208-i*32)))
			}
			v, e = receive(ctx, p, 'R', 208)
			if e != nil || v[207] != 207 {
				t.Fatal("reply", e)
			}
		}
		time.Sleep(40 * time.Millisecond)
		p.Close()
		time.Sleep(100 * time.Millisecond)
	}
	if !s.Scan() || s.Text() != "PASS" {
		t.Fatal("bad completion")
	}
	if e = cmd.Wait(); e != nil {
		t.Fatal(e)
	}
}
