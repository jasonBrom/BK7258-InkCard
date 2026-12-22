package model

import (
	"bytes"
	"inkcard.local/studio/internal/hp"
	"os"
	"path/filepath"
	"testing"
)

func TestLicensed(t *testing.T) {
	root := os.Getenv("INK_SEL")
	if root == "" {
		t.Skip("requires Bosch Sel_IAQ 3.3.0.1")
	}
	var m Model
	for _, ext := range []string{".config", ".csv", ".c"} {
		file := filepath.Join(root, "config/bme690/bme690_sel_33v_3s_4d/bsec_selectivity"+ext)
		b, e := os.ReadFile(file)
		if e != nil {
			t.Fatal(e)
		}
		z, e := Parse(file, b)
		if e != nil {
			t.Fatal(e)
		}
		if !z.Example || m.SHA256 != "" && !bytes.Equal(m.Data, z.Data) {
			t.Fatal("reference mismatch")
		}
		m = z
	}
	b, e := os.ReadFile("../hp/testdata/room50.csv")
	if e != nil {
		t.Fatal(e)
	}
	cs, e := hp.Parse(b)
	if e != nil {
		t.Fatal(e)
	}
	j := Job{DLL: filepath.Join(root, "bin/dll/x64/BSECLibrary64.dll"), Blob: m.Data, Classes: 2}
	for _, s := range hp.Summarize(cs).Runs {
		j.Samples = append(j.Samples, cs[s.From:s.To])
	}
	p := Evaluate(j)
	if p.Error != "" || len(p.Runs) != len(j.Samples) {
		t.Fatal("official", p.Error)
	}
	var votes, cal, ok int
	for _, r := range p.Runs {
		for _, v := range r.Votes {
			votes++
			if v.Calibrated {
				cal++
			}
		}
		if r.Predicted >= 0 {
			ok++
		}
	}
	t.Log("version", p.Version, "runs", len(p.Runs), "votes", votes, "calibrated", cal, "decisions", ok, "first", p.Runs[0])
	if cal < 1 {
		t.Fatal("no calibrated outputs")
	}
	out, e := m.Package([]string{"参考通道一", "参考通道二"})
	if e != nil {
		t.Fatal(e)
	}
	back, e := Parse("BOSCH.BIN", out)
	if e != nil || m.SHA256 != back.SHA256 {
		t.Fatal(e)
	}
	if file := os.Getenv("INK_MODEL_CHECK"); file != "" {
		if e := os.WriteFile(file, out, 0600); e != nil {
			t.Fatal(e)
		}
	}
	for _, n := range []int{3, 4} {
		other := j
		other.Classes = n
		q := Evaluate(other)
		t.Log("wrong count", n, q.Error, len(q.Runs))
		if len(q.Runs) > 0 {
			t.Log(q.Runs[0])
		}
	}
	j.Blob = bytes.Clone(m.Data)
	j.Blob[62] ^= 1
	if r := Evaluate(j); r.Error == "" {
		t.Fatal("damaged config accepted")
	}
}
