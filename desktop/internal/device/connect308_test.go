package device

import (
	"bufio"
	"context"
	"os"
	"os/exec"
	"strings"
	"testing"
	"time"
)

func TestCInterface308(t *testing.T) { checkCInterface(t, os.Getenv("INK_PROTOCOL_308"), "3.0.8") }
func TestFull308(t *testing.T) {
	testFullCard(t, os.Getenv("INK_PROTOCOL_308"))
}
func TestFull309(t *testing.T) {
	testFullCard(t, os.Getenv("INK_PROTOCOL_309"))
}
func TestFull310(t *testing.T) {
	testFullCard(t, os.Getenv("INK_PROTOCOL_310"))
}
func TestFull311(t *testing.T) { testFullCard(t, os.Getenv("INK_PROTOCOL_311")) }
func testFullCard(t *testing.T, path string) {
	if path == "" {
		t.Skip("optional emulated full TF card")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 18*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, path, "full")
	stdin, err := cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	stdout, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	cmd.Stderr = os.Stderr
	b, err := os.ReadFile("../../trials/E36D2E1A.bin")
	if err != nil {
		t.Fatal(err)
	}
	if err = cmd.Start(); err != nil {
		t.Fatal(err)
	}
	l := &cLink{cmd, stdin, bufio.NewScanner(stdout)}
	e := Upload(ctx, l, 126128, b, func(n, t int) {})
	if e == nil || !strings.Contains(e.Error(), "0 B，至少需要 4096 B") {
		t.Fatal("missing capacity diagnosis", e)
	}
	d, err := Info(ctx, l)
	if err != nil || d.SlotNote != e.Error() || d.ModelID != "" || d.State != 5 || d.Got != 2141 {
		t.Fatal(err, d)
	}
	t.Log(d.SlotNote)
	stdin.Close()
	if err = cmd.Wait(); err != nil {
		t.Fatal(err)
	}
}
