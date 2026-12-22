package main

import (
	"bytes"
	"encoding/csv"
	"inkcard.local/studio/internal/device"
	"testing"
	"time"
)

func demoAirRow(serial, ms uint32) (device.Reading, device.Extension) {
	a := device.Reading{Serial: serial, MS: ms, Fresh: true, Valid: true, Temperature: 19.9, RH: 45.13, Pa: 100100, Stable: true, RunIn: true, IAQ10: 1329, Grade: 3, TVOC: 2350, TVOCGrade: 2, Gas: 52491}
	v := device.Ambient{Published: a.MS, Fresh: true, Pair: true, Gas: true, TVOC: true, Outside: true, Temp100: 1990, RH100: 4513, Pa: a.Pa, IAQ10: 1329, Panel10: 1330, Grade: 3, TVOCGrade: 2, PPB: 2350, PanelPPB: 2340, Ohm: a.Gas}
	return a, device.Extension{Ambient: &v, Version: "3.0.11", Serial: serial, PPM: 2150, EValid: true, Grade: 2}
}
func TestAirExport(t *testing.T) {
	w := airWindow{}
	now := time.Date(2026, 12, 20, 14, 0, 0, 0, time.FixedZone("BJT", 8*3600))
	a, z := demoAirRow(1, 2000)
	w.observe(now, a, z)
	w.observe(now.Add(time.Second), a, z)
	if len(w.samples) != 1 {
		t.Fatal("duplicate")
	}
	a, z = demoAirRow(2, 5000)
	z.Ticket++
	w.observe(now.Add(3*time.Second), a, z)
	z.Ticket--
	a.State = 1
	w.observe(now.Add(4*time.Second), a, z)
	if len(w.samples) != 1 {
		t.Fatal("ticket mismatch/scan")
	}
	a, z = demoAirRow(3, 90000)
	a.IAQ10 = -1
	a.TVOC = -1
	a.Ticket = 1
	z.Ticket = 1
	v := z.Ambient
	v.Gas = false
	v.Recovering = true
	v.TVOC = false
	w.observe(now.Add(88*time.Second), a, z)
	b, err := w.csvBytes(now.Add(88 * time.Second))
	if err != nil {
		t.Fatal(err)
	}
	rows, err := csv.NewReader(bytes.NewReader(bytes.TrimPrefix(b, []byte{0xef, 0xbb, 0xbf}))).ReadAll()
	if err != nil || len(rows) != 3 {
		t.Fatal(err, len(rows))
	}
	if len(rows[0]) != 23 || rows[1][0] != "2026-12-20T06:00:00.000Z" || rows[1][10] != "19.90" || rows[1][11] != "45.13" || rows[1][13] != "132.9" || rows[1][14] != "133.0" || rows[1][20] != "1" || rows[1][21] != "2150" {
		t.Fatal(rows[1])
	}
	if rows[2][2] != "2" || rows[2][6] != "88000" || rows[2][7] != "1" || rows[2][11] != "45.13" {
		t.Fatal(rows[2])
	}
	for _, v := range rows[2][13:] {
		if v != "" {
			t.Fatal("retained gas", rows[2])
		}
	}
	if _, err = w.csvBytes(now.Add(7 * time.Hour)); err == nil {
		t.Fatal("expired export")
	}
}
func TestAirWindowScope(t *testing.T) {
	w := airWindow{}
	base := time.Now()
	for i := 0; i < 12000; i++ {
		a, z := demoAirRow(uint32(i+1), uint32(3000*i-30000))
		w.observe(base.Add(time.Duration(i)*3*time.Second), a, z)
	}
	if len(w.samples) != 7201 || w.samples[0].serial != 4800 {
		t.Fatal("history bound", len(w.samples))
	}
	now := base.Add(10 * time.Hour)
	a, z := demoAirRow(1, 3000)
	w.observe(now, a, z)
	if len(w.samples) != 1 {
		t.Fatal("reboot")
	}
	a, z = demoAirRow(2, 6000)
	z.Version = "3.0.8"
	w.observe(now.Add(3*time.Second), a, z)
	if len(w.samples) != 0 {
		t.Fatal("unsupported extensions")
	}
	a, z = demoAirRow(3, 9000)
	w.observe(now.Add(6*time.Second), a, z)
	d := Desktop{airSamples: w}
	d.disconnect()
	if len(d.airSamples.samples) != 0 {
		t.Fatal("disconnect")
	}
}
