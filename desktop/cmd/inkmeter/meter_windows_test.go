//go:build windows

package main

import (
	"context"
	"encoding/hex"
	"golang.org/x/sys/windows"
	"inkcard.local/studio/internal/device"
	"math"
	"os"
	"testing"
	"time"
)

func TestFrame(t *testing.T) {
	m := metrics{cpu: 31.2, gpu: 99.8, cpuT: math.NaN(), gpuT: 72, disk: 24.1, used: 11256, total: 16384, read: 110000 * 1024, write: 19620 * 1024, rx: 6453 * 1024, tx: 24 * 1024}
	q, err := m.frame(42)
	if err != nil {
		t.Fatal(err)
	}
	if got := hex.EncodeToString(q[:48]); got != "440f01002a0000003801af02e603ffffd002f100f82b000000400000b0ad0100a44c0000351900001800000050433031" {
		t.Fatal(got)
	}
	for _, x := range q[48:] {
		if x != 0 {
			t.Fatal("unexpected data")
		}
	}
	m.cpu = math.NaN()
	if _, err = m.frame(42); err == nil {
		t.Fatal("missing cpu")
	}
	if rate(math.NaN()) != 0xffffffff || rate(0) != 0 || gauge(101, 100) != 65535 || gauge(0, 100) != 0 {
		t.Fatal("sentinel")
	}
}
func TestCounters(t *testing.T) {
	if cpuLoad(times{}, times{30, 70, 30}) != 70 || !math.IsNaN(cpuLoad(times{30, 70, 30}, times{})) {
		t.Fatal("kernel includes idle")
	}
	row := func(s string, n float64) item {
		u, _ := windows.UTF16PtrFromString(s)
		return item{name: u, value: n}
	}
	r := []item{row("pid_1_luid_A_phys_0_eng_2_engtype_3D", 12), row("pid_2_luid_A_phys_0_eng_2_engtype_3D", 26),
		row("pid_3_luid_A_phys_0_eng_1_engtype_Copy", 35), row("pid_4_luid_B_phys_0_eng_2_engtype_3D", 29), {status: 2, value: 90}}
	if aggregate(r, true) != 38 || aggregate(r, false) != 102 || !math.IsNaN(aggregate(nil, false)) {
		t.Fatal("aggregation")
	}
	c, g := temperatures([]byte(`{"Children":[{"Text":"GPU Core","Value":"98 %"},{"Text":"CPU Package","Value":"42,5 \u00b0C"},{"Text":"GPU Core","Value":"62 °C"},{"Text":"CPU Package","Value":"120 W"}]}`))
	if c != 42.5 || g != 62 {
		t.Fatal(c, g)
	}
	c, g = temperatures([]byte(`{"Children":[{"Text":"System","Value":"33 °C"}]}`))
	if !math.IsNaN(c) || !math.IsNaN(g) {
		t.Fatal("mislabelled source")
	}
}

type peer struct {
	view, status byte
	version      uint32
	mismatch     bool
}

func (p peer) Exchange(_ context.Context, q device.Frame) (device.Frame, error) {
	a := device.Frame{'D', p.status, q[1], 1}
	if q[1] == 0 {
		a[64], a[65] = 7, p.view
		le.PutUint32(a[4:], p.version)
	} else {
		copy(a[4:8], q[4:8])
		if p.mismatch {
			a[4]++
		}
	}
	return a, nil
}
func TestReply(t *testing.T) {
	ctx := context.Background()
	card := peer{view: 42, version: 0x04000e}
	if ready(ctx, card) != nil || ready(ctx, peer{view: 42, version: 0x04000d}) == nil || ready(ctx, peer{version: card.version}) == nil {
		t.Fatal("view or version")
	}
	q := device.Frame{'D', 15, 1, 0, 1}
	for _, st := range []byte{0, 1, 9, 15, 2} {
		card.status = st
		ok, e := send(ctx, card, q)
		if ok != (st == 0) || (e != nil) != (st > 1) {
			t.Fatal(st, e)
		}
	}
	card.status = 0
	card.mismatch = true
	if _, e := send(ctx, card, q); e == nil {
		t.Fatal("wrong seq")
	}
}

// Optional local integration fixture. Never capture or save by default.
func TestLocalFrame(t *testing.T) {
	file := os.Getenv("INKMETER_TEST_FRAME")
	if file == "" {
		t.Skip("explicit local capture only")
	}
	var s sampler
	s.start()
	defer s.close()
	time.Sleep(time.Second)
	q, err := s.sample().frame(1)
	if err != nil {
		t.Fatal(err)
	}
	t.Log(summary(q))
	if err = os.WriteFile(file, q[:], 0600); err != nil {
		t.Fatal(err)
	}
}
