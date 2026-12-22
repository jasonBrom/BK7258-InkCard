package lab

import (
	"encoding/json"
	"os"
	"path/filepath"
	"slices"
	"testing"
)

func TestPhysicalRawExport(t *testing.T) {
	s, paths := fromPhysical(t)
	x, err := s.ExportSessions()
	if err != nil {
		t.Fatal(err)
	}
	if x.Layout != "session" || len(x.Batches) != 4 || !slices.Equal(x.Counts, []int{100, 100}) {
		t.Fatal("bad layout")
	}
	readRaw := func(path string) [][13]float64 {
		t.Helper()
		var r struct {
			RawDataBody struct{ DataBlock [][13]float64 }
			ConfigBody  struct {
				HeaterProfiles []struct {
					TemperatureTimeVectors [][2]int
					TimeBase               int
				}
				SensorConfigurations []map[string]any
			}
		}
		b, e := os.ReadFile(path)
		if e != nil {
			t.Fatal(e)
		}
		if e = json.Unmarshal(b, &r); e != nil {
			t.Fatal(e)
		}
		cfg := r.ConfigBody
		if len(r.RawDataBody.DataBlock) != 500 || len(cfg.SensorConfigurations) != 1 || len(cfg.HeaterProfiles) != 1 || len(cfg.HeaterProfiles[0].TemperatureTimeVectors) != 10 || cfg.HeaterProfiles[0].TimeBase != 140 {
			t.Fatal("unexpected data shape")
		}
		return r.RawDataBody.DataBlock
	}
	originals, e := filepath.Glob(filepath.Join(os.Getenv("INK_NATIVE321"), "..", "Raw", "*.bmerawdata"))
	if e != nil || len(originals) != 4 {
		t.Fatal("reference unavailable")
	}
	ref := map[float64][][13]float64{}
	for _, p := range originals {
		data := readRaw(p)
		ref[data[0][2]] = data
	}
	var n int
	for _, batch := range x.Batches {
		if len(batch.Files) != 1 || batch.Count != 50 {
			t.Fatal("bad layout", batch)
		}
		data := readRaw(filepath.Join(x.Path, "Raw", batch.Files[0]))
		expected := ref[data[0][2]]
		if len(expected) != len(data) {
			t.Fatal("source missing")
		}
		for j, row := range data {
			if row != expected[j] {
				t.Fatal("different data", j, row, expected[j])
			}
			n++
		}
		delete(ref, data[0][2])
	}
	ac, err := s.CheckSpecimens(x.ID, paths)
	if err != nil || !ac.Complete || ac.Matched != 200 || len(ref) != 0 || n != 2000 {
		t.Fatal(err, ac.Matched)
	}
	y, err := s.Export()
	if err != nil {
		t.Fatal(err)
	}
	count := 0
	for _, batch := range y.Batches {
		count += len(batch.Files)
	}
	if count != 61 || y.Layout != "" || !slices.Equal(x.Counts, y.Counts) {
		t.Fatal(count, y.Layout)
	}
	t.Logf("3.2.1 original exports: %d columns across %d points identical, %d intact acquisitions (normally %d stretches), %d matched cycles", 13, n, len(x.Batches), count, ac.Matched)
}
