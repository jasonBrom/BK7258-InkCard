package lab

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"hash/crc32"
	"os"
	"path/filepath"
	"testing"

	"inkcard.local/studio/internal/hp"
)

func testPlan(t *testing.T, id uint32, kind, goal, repeat byte) string {
	t.Helper()
	dir := filepath.Join(t.TempDir(), fmt.Sprintf("J%07X", id))
	if err := os.Mkdir(dir, 0700); err != nil {
		t.Fatal(err)
	}
	b := []byte("J017____________....")
	binary.LittleEndian.PutUint32(b[4:], id)
	binary.LittleEndian.PutUint32(b[8:], 1700021000)
	b[12], b[13], b[14], b[15] = kind, goal, repeat, 1
	binary.LittleEndian.PutUint32(b[16:], crc32.ChecksumIEEE(b[:16]))
	if err := WriteNew(filepath.Join(dir, "PLAN.BIN"), b); err != nil {
		t.Fatal(err)
	}
	return dir
}

func simulatedPart(t *testing.T, part int) []byte {
	_, cs := synthetic(t, 0, 29+part, 5)
	var out bytes.Buffer
	for _, c := range cs {
		c.Session = 0xabc321
		for j := range c.P {
			c.P[j].MS += uint32(part) * 95000
		}
		d := c.Bytes()
		c.CRC = crc32.ChecksumIEEE(d[:])
		out.Write(c.CSV())
	}
	return out.Bytes()
}

func TestTFJobSource(t *testing.T) {
	s := setup(t)
	first := simulatedPart(t, 1)
	r, e := s.ImportNamed("J0ABC321-B001-HP-354.csv", first, nil)
	if e != nil || r.JobBatch != 1 {
		t.Fatal(r.JobBatch, e)
	}
	p := r.Plan
	p.Group = "A"
	p.Label = 0
	p.Role = "train"
	if e := s.Annotate(r.ID, p); e != nil {
		t.Fatal(e)
	}
	for _, name := range []string{"raw.csv", "J0ABC321-01-HP-354.csv", "J0ABC322-B002-HP-354.csv", "J0ABC321-B002-HP-501.csv", "J0ABC321-B000-HP-354.csv"} {
		if _, err := s.ImportNamed(name, simulatedPart(t, 2), nil); err == nil {
			t.Fatal("accepted unexpected origin", name)
		}
	}
	if _, e = s.ImportNamed("J0ABC321-B002-HP-354.csv", first, nil); e == nil {
		t.Fatal("renamed duplicate")
	}
	r, e = s.ImportNamed("j0abc321-02-HP-354-partial.csv", simulatedPart(t, 2), nil)
	if e != nil || r.JobBatch != 2 {
		t.Fatal(e)
	}
	wrong := p
	wrong.Group = "A2"
	wrong.Role = "test"
	if e = s.Annotate(r.ID, wrong); e == nil {
		t.Fatal("one job split into train/test")
	}
	wrong.Role = "train"
	if e = s.Annotate(r.ID, wrong); e == nil {
		t.Fatal("one job counted twice")
	}
	if e = s.Annotate(r.ID, p); e != nil {
		t.Fatal(e)
	}
	if x := s.View(); x.GroupsTrain[0] != 1 || x.Training[0] != 10 {
		t.Fatal("group count", x.GroupsTrain, x.Training)
	}
	b, _ := synthetic(t, 1, 99, 6)
	other, e := s.Import(b)
	if e != nil {
		t.Fatal(e)
	}
	p.Label = 1
	p.Group = "B"
	if e = s.Annotate(other.ID, p); e != nil {
		t.Fatal(e)
	}
	for _, pack := range []func() (Training, error){s.ExportSessions, s.Export} {
		tr, e := pack()
		if e != nil || len(tr.Batches) != 3 {
			t.Fatal("filenames collide", e)
		}
		files, _ := filepath.Glob(filepath.Join(tr.Path, "Raw", "*.bmerawdata"))
		if len(files) != 3 {
			t.Fatal(len(files))
		}
	}
	a := hp.Summary{Begin: 0xfffffab0, End: 0xfffffff0}
	c := hp.Summary{Begin: 16, End: 50000}
	if !orderedWindows(a, 1, c, 2) || orderedWindows(c, 1, a, 2) || orderedWindows(c, 2, c, 3) {
		t.Fatal("millisecond wrap or overlap")
	}
}

func TestTFJobPlan(t *testing.T) {
	s := setup(t)
	d := testPlan(t, 0xabc321, 3, 5, 3)
	p := filepath.Join(d, "PLAN.BIN")
	if err := WriteNew(filepath.Join(d, "B001.CSV"), simulatedPart(t, 1)); err != nil {
		t.Fatal(err)
	}
	if err := WriteNew(filepath.Join(d, "B003.CSV"), simulatedPart(t, 3)); err != nil {
		t.Fatal(err)
	}
	r, e := s.ImportJob(p)
	if e != nil || r.Added != 2 || r.Cycles != 10 || r.Existing != 0 || len(r.Issues) != 1 || r.Other != 3 {
		t.Fatal(r, e)
	}
	if err := WriteNew(filepath.Join(d, "B005.CSV"), simulatedPart(t, 5)); err != nil {
		t.Fatal(err)
	}
	r, e = s.ImportJob(p)
	if e != nil || r.Added != 1 || r.Existing != 2 || len(r.Issues) != 0 || r.Other != 3 {
		t.Fatal(r, e)
	}
	if err := os.WriteFile(filepath.Join(d, "B003.CSV"), simulatedPart(t, 2), 0600); err != nil {
		t.Fatal(err)
	}
	r, e = s.ImportJob(p)
	if e != nil || r.Added != 0 || r.Existing != 2 || len(r.Issues) != 1 || len(s.View().Records) != 3 {
		t.Fatal("modified batch should not replace original", r, e)
	}
	if err := os.WriteFile(p, make([]byte, 20), 0600); err != nil {
		t.Fatal(err)
	}
	if _, e = s.ImportJob(p); e == nil {
		t.Fatal("bad plan")
	}
	hp501 := testPlan(t, 10, 2, 5, 3)
	if _, e = s.ImportJob(filepath.Join(hp501, "PLAN.BIN")); e == nil {
		t.Fatal("HP-501 accepted")
	}
}
