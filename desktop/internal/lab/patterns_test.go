package lab

import (
	"encoding/json"
	"inkcard.local/studio/internal/hp"
	"os"
	"path/filepath"
	"strconv"
	"testing"
)

func shapeItem(group string, label, trim int, seq uint16, val uint32) Local {
	a := hp.Cycle{Seq: seq}
	for i := range a.P {
		a.P[i].Ohms = val
	}
	return Local{Record: Record{Plan: Plan{Group: group, Label: label, Role: "train", Trim: trim}}, Raw: []hp.Cycle{a}}
}
func TestGroupShapes(t *testing.T) {
	labels := []string{"A", "B", "C"}
	a := []Local{shapeItem("1", 0, 0, 1, 10), shapeItem("1", 0, 0, 1, 30), shapeItem("2", 0, 0, 3, 40), shapeItem("3", 1, 0, 1, 20), shapeItem("4", 1, 0, 1, 20), shapeItem("5", 2, 0, 2, 30)}
	for _, role := range []string{"test", "unknown", "unmarked"} {
		q := shapeItem("skip", 0, 0, 2, 1)
		q.Record.Plan.Role = role
		a = append(a, q)
	}
	q := shapeItem("trimmed", 1, 1, 1, 65000)
	q.Raw = append(q.Raw, shapeItem("new", 0, 0, 2, 20).Raw[0])
	a = append(a, q)
	b := patterns(labels, a)
	if len(b) != 3 || b[0].GroupsA != 2 || b[0].GroupsB != 3 || b[0].BatchesA != 3 || b[0].BatchesB != 3 || b[0].FirstB != 2 {
		t.Fatal(b)
	}
	s := b[0].Steps[0]
	if b[0].Reversed != 0 || b[0].Overlap != 10 || s.Low != -50 || s.High != 0 || s.MinA != 20 || s.MaxA != 40 || b[1].Reversed != 10 || b[2].Steps[9].High != 50 {
		t.Fatal(b)
	}
	if len(patterns(labels, a[:1])) != 0 {
		t.Fatal("not enough comparison groups")
	}
}
func TestObservedShape(t *testing.T) {
	loc := os.Getenv("INK_STUDY")
	if loc == "" {
		t.Skip("no historical fixture")
	}
	var a []Local
	for j := 1; j <= 4; j++ {
		k := strconv.Itoa(j)
		b, e := os.ReadFile(filepath.Join(loc, "G"+k, "raw.csv"))
		if e != nil {
			t.Fatal(e)
		}
		cs, e := hp.Parse(b)
		if e != nil || len(cs) != 50 {
			t.Fatal(e)
		}
		a = append(a, Local{Record: Record{Plan: Plan{Group: k, Label: (j - 1) % 2, Role: "train"}}, Raw: cs})
	}
	x := patterns([]string{"空气", "香薰"}, a)
	if len(x) != 1 || x[0].FirstA != 0 || x[0].FirstB != 2 || x[0].Reversed != 10 || x[0].Overlap != 10 {
		t.Fatal(x)
	}
	s := x[0].Steps[4]
	if s.MinA < 1244000 || s.MaxA > 1283000 || s.MinB < 1180000 || s.MaxB > 1381000 || s.C != 200 {
		t.Fatal(s)
	}
	b, e := json.Marshal(x)
	if e != nil {
		t.Fatal(e)
	}
	if dir := os.Getenv("INK_DIAG_FIX"); dir != "" {
		if e = os.WriteFile(filepath.Join(dir, "patterns.json"), b, 0600); e != nil {
			t.Fatal(e)
		}
	}
	t.Log("G1-G4 all ten median ranges overlap and reverse, first physical sweep included 0/2 versus 2/2")
}
