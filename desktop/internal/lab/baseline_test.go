package lab

import (
	"encoding/json"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestBaselineMetadata(t *testing.T) {
	s, e := Open(t.TempDir())
	if e != nil {
		t.Fatal(e)
	}
	t0 := time.Date(2025, 1, 2, 0, 0, 0, 0, time.UTC)
	data, cs := synthetic(t, 0, 314, 8)
	b := baseline(device.Reading{Serial: 42, Fresh: true, Stable: true, RunIn: false, Grade: 0, Valid: true, RH: 51.04, Temperature: 27.33}, t0.Add(time.Second))
	if b.Ready() {
		t.Fatal("run-in incomplete")
	}
	b.RunIn = true
	b.Grade = 1
	if !b.Ready() {
		t.Fatal("ready lost")
	}
	var empty *Baseline
	if empty.Ready() {
		t.Fatal("no reading")
	}
	x := Proof{Start: t0, End: t0.Add(2 * time.Minute), Before: b, Profile: "HP-354", SHA: hp.Digest(data), Tag: 1, Local: [3]uint32{1, 1, 314}, Cycles: len(cs), Checksums: len(cs)}
	for i, c := range cs {
		x.Records = append(x.Records, Receipt{i + 1, c.Seq, c.P[0].MS, c.P[9].MS, c.CRC, 0, t0.Add(time.Minute)})
	}
	receipt, e := json.Marshal(x)
	if e != nil {
		t.Fatal(e)
	}
	r, e := s.ImportWithReceipt(data, receipt)
	if e != nil {
		t.Fatal(e)
	}
	val, e := s.Load(r.ID)
	if e != nil {
		t.Fatal(e)
	}
	info, e := s.RecordedBaseline(val.Record)
	if e != nil || info == nil || *info != *b || hp.Digest(data) != val.Record.RawSHA {
		t.Fatal(e, info)
	}
	path := filepath.Join(s.recordPath(r.ID), "raw.csv.json")
	if e = os.WriteFile(path, append(receipt, ' '), 0600); e != nil {
		t.Fatal(e)
	}
	if _, e = s.RecordedBaseline(r); e == nil {
		t.Fatal("modified receipt accepted")
	}
	if _, e = s.Load(r.ID); e == nil {
		t.Fatal("modified receipt accepted by store")
	}
}
