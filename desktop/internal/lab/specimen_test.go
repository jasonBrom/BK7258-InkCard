package lab

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"testing"
	"time"

	"inkcard.local/studio/internal/hp"
)

type obj map[string]any

func sampleBytes(cs []hp.Cycle, fault string) []byte {
	var c, fields []obj
	var lines [][]any
	for _, k := range []string{"data_point_id", "resistance_gassensor", "temperature", "pressure", "relative_humidity", "timestamp_since_poweron", "real_time_clock", "error_code", "cycle_step_index", "cycle_id"} {
		fields = append(fields, obj{"key": k})
	}
	for i, z := range cs {
		ident := fmt.Sprintf("guid-%d", i)
		c = append(c, obj{"id": i + 1, "uuid": ident, "dropped": i == 0 && fault == "dropped"})
		for j, p := range z.P {
			var ref any = i + 1
			if i%2 == 0 {
				ref = ident
			}
			a := []any{i*10 + j, float32(p.Ohms), float32(p.CentiC) / 100, float32(p.Pa) / 100, float32(p.CentiRH) / 100, p.MS, 0, 0, j, ref}
			if j == 2 && i == 0 {
				switch fault {
				case "step":
					a[8] = 5
				case "omit":
					continue
				case "gas":
					a[1] = p.Ohms + 400
				case "rh":
					a[4] = 0
				case "clock":
					a[5] = p.MS + 1
				case "code":
					a[7] = 2
				case "id":
					a[9] = 4000
				}
			}
			lines = append(lines, a)
		}
	}
	b, _ := json.Marshal(obj{"meta": obj{"appVersion": "synthetic"}, "data": obj{"boardType": obj{"uid": "board_690"}, "cycles": c, "dataColumns": fields, "specimenDataPoints": lines}})
	return b
}
func TestSpecimenReturn(t *testing.T) {
	s := setup(t)
	var list []string
	var all []hp.Cycle
	for j := 0; j < 2; j++ {
		b, cs := synthetic(t, j, j+100, 8)
		r, e := s.Import(b)
		if e != nil {
			t.Fatal(e)
		}
		a := r.Plan
		a.Role = "train"
		a.Group = fmt.Sprint(j)
		a.Label = j
		a.Trim = 1
		if e = s.Annotate(r.ID, a); e != nil {
			t.Fatal(e)
		}
		path := filepath.Join(t.TempDir(), "export.bmespecimen")
		list = append(list, path)
		all = append(all, cs[1:]...)
		if e = os.WriteFile(path, sampleBytes(cs[1:], ""), 0600); e != nil {
			t.Fatal(e)
		}
	}
	kit, e := s.Export()
	if e != nil {
		t.Fatal(e)
	}
	z, e := s.CheckSpecimens(kit.ID, list)
	if e != nil || !z.Complete || z.Matched != 14 {
		t.Fatal(z, e)
	}
	z, e = s.CheckSpecimens(kit.ID, append(list, list[0]))
	if e != nil || z.Complete || z.Duplicate != 7 {
		t.Fatal(z, e)
	}
	for _, fault := range []string{"", "step", "omit", "code", "clock", "gas", "rh", "dropped", "id"} {
		b := sampleBytes(all, fault)
		if e = os.WriteFile(list[0], b, 0600); e != nil {
			t.Fatal(e)
		}
		z, e = s.CheckSpecimens(kit.ID, list[:1])
		if fault == "id" {
			if e == nil {
				t.Fatal("unknown alias")
			}
			continue
		}
		if e != nil || z.Complete || z.Mixed != 1 {
			t.Fatal(e, z)
		}
		if fault != "" && (z.Incomplete+z.Foreign+z.Dropped != 1 || z.Matched != 13) {
			t.Fatal(fault, z)
		}
	}
}
func TestCompanion(t *testing.T) {
	s := setup(t)
	b, cs := synthetic(t, 1, 440, 8)
	now := time.Now().UTC()
	p := Proof{Start: now, End: now, Cycles: len(cs), Tag: 1, Profile: "HP-354", Local: [3]uint32{1, 1, 440}, Checksums: 8, SHA: hp.Digest(b), Reasons: &[5]uint16{}}
	for i, c := range cs {
		p.Records = append(p.Records, Receipt{i + 1, c.Seq, c.P[0].MS, c.P[9].MS, c.CRC, 0, now})
	}
	proof, _ := json.Marshal(p)
	p.Records[0].First++
	wrong, _ := json.Marshal(p)
	if _, e := s.ImportWithReceipt(b, wrong); e == nil {
		t.Fatal("incorrect first time")
	}
	r, e := s.ImportWithReceipt(b, proof)
	if e != nil || r.Plan.Role != "unmarked" || r.Rejected != 0 || r.ReceiptSHA == "" {
		t.Fatal(r, e)
	}
	if _, e = s.Load(r.ID); e != nil {
		t.Fatal(e)
	}
	if e = os.WriteFile(filepath.Join(s.recordPath(r.ID), "raw.csv.json"), wrong, 0600); e != nil {
		t.Fatal(e)
	}
	if _, e = s.Load(r.ID); e == nil {
		t.Fatal("altered receipt")
	}
}
