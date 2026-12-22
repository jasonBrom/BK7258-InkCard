package lab

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"testing"
)

func fromPhysical(t *testing.T) (*Store, []string) {
	t.Helper()
	dir := os.Getenv("INK_STUDY")
	src := os.Getenv("INK_NATIVE321")
	if dir == "" || src == "" {
		t.Skip("optional original AI-Studio exports")
	}
	s := setup(t)
	p := s.P
	p.Labels = []string{"空气", "香薰"}
	if e := s.Configure(p); e != nil {
		t.Fatal(e)
	}
	var files []string
	for j := 1; j <= 4; j++ {
		n := fmt.Sprintf("G%d", j)
		raw := filepath.Join(dir, n, "raw.csv")
		b, e := os.ReadFile(raw)
		if e != nil {
			t.Fatal(e)
		}
		rec, e := os.ReadFile(raw + ".json")
		if e != nil {
			t.Fatal(e)
		}
		r, e := s.ImportWithReceipt(b, rec)
		if e != nil {
			t.Fatal(e)
		}
		a := r.Plan
		a.Role = "train"
		a.Label = (j - 1) % 2
		a.Group = n
		if e = s.Annotate(r.ID, a); e != nil {
			t.Fatal(e)
		}
		matched, e := filepath.Glob(filepath.Join(src, fmt.Sprintf("*_0%d_%d.bmespecimen", j, j)))
		if e != nil || len(matched) != 1 {
			t.Fatal("missing real Bosch specimen", n)
		}
		files = append(files, matched[0])
	}
	return s, files
}
func TestPhysicalStudio321(t *testing.T) {
	s, files := fromPhysical(t)
	x, e := s.Export()
	if e != nil {
		t.Fatal(e)
	}
	check, e := s.CheckSpecimens(x.ID, files)
	if e != nil {
		t.Fatal(e)
	}
	t.Log("Studio native 3.2.1", check.Expected, check.Matched, check.Foreign, check.Incomplete)
	if !check.Complete || check.Expected != 200 || check.Matched != 200 {
		t.Fatal("unmatched physical specimens")
	}
	for _, f := range check.Files {
		if !f.RelativeTime || f.OffsetMS == 0 || f.Matched != 50 || len(f.Labels) != 1 {
			t.Fatal("missing native timing evidence", f)
		}
	}
	if loc := os.Getenv("INK_DIAG_FIX"); loc != "" {
		b, _ := json.MarshalIndent(check, "", " ")
		if e = os.WriteFile(filepath.Join(loc, "native321.json"), b, 0600); e != nil {
			t.Fatal(e)
		}
	}
}

func TestConsistentOrigin(t *testing.T) {
	s, paths := fromPhysical(t)
	x, e := s.Export()
	if e != nil {
		t.Fatal(e)
	}
	raw, e := os.ReadFile(paths[0])
	if e != nil {
		t.Fatal(e)
	}
	for _, fault := range []string{"skip", "clock", "whole", "swap", "gas", "heater", "rh", "duplicate"} {
		t.Run(fault, func(t *testing.T) {
			var y map[string]any
			if e := json.Unmarshal(raw, &y); e != nil {
				t.Fatal(e)
			}
			d := y["data"].(map[string]any)
			rows := d["specimenDataPoints"].([]any)
			change := func(n, i int) { a := rows[n].([]any); a[i] = a[i].(float64) + 1 }
			switch fault {
			case "clock":
				change(321, 5)
			case "whole":
				for k := range rows {
					change(k, 5)
				}
			case "skip":
				d["specimenDataPoints"] = rows[:len(rows)-1]
			case "swap":
				for k := 10; k < 20; k++ {
					change(k, 5)
				}
			case "gas":
				for k, a := range rows {
					z := a.([]any)[1].(float64)
					if z > 17000000 && float32(z) == float32(z+1) {
						change(k, 1)
						break
					}
				}
			case "heater":
				d["heaterProfiles"].([]any)[0].(map[string]any)["timeBase"] = 139
			case "rh":
				change(55, 4)
			case "duplicate":
				d["specimenDataPoints"] = append(rows, rows[99])
			}
			content, e := json.Marshal(y)
			if e != nil {
				t.Fatal(e)
			}
			alt := append([]string(nil), paths...)
			alt[0] = filepath.Join(t.TempDir(), "check.bmespecimen")
			if e = os.WriteFile(alt[0], content, 0600); e != nil {
				t.Fatal(e)
			}
			rep, e := s.CheckSpecimens(x.ID, alt)
			if e == nil && (rep.Complete || rep.Matched == rep.Expected) {
				t.Fatalf("mutated file counted: %s %+v", fault, rep)
			}
		})
	}
}
