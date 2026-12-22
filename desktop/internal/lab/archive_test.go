package lab

import (
	"hash/crc32"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"testing"
	"time"
)

// Golden sizes and CRCs come from the production C serializer and fault fixture test_timed.inc.
func TestTimedArchive(t *testing.T) {
	start, _ := time.Parse(time.RFC3339, "2026-12-20T08:00:00Z")
	p := Plan{Role: "train", Label: 0, Goal: 166}
	req := device.Request{Source: hp.Source{Board: 1, Sensor: 2, Session: 0x12345678}, Role: 1, Tag: 1, Names: timedNames(Project{Labels: []string{"香薰", "空气"}}, p)}
	var raw []byte
	ms := uint32(1000)
	for k := 1; k <= 166; k++ {
		c := hp.Cycle{Source: req.Source, Seq: uint16(k), Tag: 1}
		for i, v := range hp.Vector {
			ms += uint32(140 * v[1])
			c.P[i] = hp.Point{MS: ms, CentiC: -50, CentiRH: 5200, Pa: 101205, Ohms: uint32(110000 + 10*k + i), Index: byte((ms - 1000) / 140)}
		}
		w := c.Bytes()
		c.CRC = crc32.ChecksumIEEE(w[:])
		raw = append(raw, c.CSV()...)
	}
	pr := Proof{Start: start, Timed: &Timed{Mode: device.HalfHour, Board: device.Archive{Status: 1, Role: 1, ElapsedMS: 1800000, RawSize: 82316, RawCRC: 3501265288, LabelSize: 459, LabelCRC: 145493001}}}
	if e := archiveFiles(t.TempDir(), raw, req, &pr); e != nil || !pr.Timed.Match {
		t.Fatal(e)
	}
	req.Version = "3.0.13"
	pr.Timed.Board.RawCRC = 2146796495
	if e := archiveFiles(t.TempDir(), raw, req, &pr); e != nil || !pr.Timed.Match {
		t.Fatal("version 13", e)
	}
	pr.Timed.Board.RawCRC++
	if e := archiveFiles(t.TempDir(), raw, req, &pr); e == nil || pr.Timed.Match {
		t.Fatal("accepted corrupt readback")
	}
	pr.Timed.Board.Status = 3
	if e := archiveFiles(t.TempDir(), raw, req, &pr); e != nil || pr.Timed.Match {
		t.Fatal("no-card fallback", e)
	}
}
