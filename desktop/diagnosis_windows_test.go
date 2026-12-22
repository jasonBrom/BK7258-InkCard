//go:build windows && amd64

package main

import (
	"errors"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
	"inkcard.local/studio/internal/model"
	"testing"
)

func TestProtectUnseen(t *testing.T) {
	rows, e := hp.Commissioned()
	if e != nil {
		t.Fatal(e)
	}
	blocked := func(b []byte, n int, s [][]hp.Cycle) (model.Report, error) {
		t.Fatal("peeked at unobserved class")
		return model.Report{}, nil
	}
	for _, role := range []string{"unknown", "unmarked", "test", "train"} {
		names := []string{"空气", "香薰"}
		if role == "train" {
			names = []string{"甲", "乙"}
		}
		z := lab.Local{Raw: rows, Record: lab.Record{RawSHA: "new", Plan: lab.Plan{Role: role}}}
		d, e := diagnoseObserved(z, names, nil, blocked)
		if e != nil || d.Blocked == "" || len(d.Models) > 0 || d.Audit.Segments == 0 {
			t.Fatal(e, d)
		}
	}
	z := lab.Local{Raw: rows, Record: lab.Record{RawSHA: "new", Plan: lab.Plan{Role: "train"}}}
	d, e := diagnoseObserved(z, []string{"空气", "香薰"}, nil, func(b []byte, n int, s [][]hp.Cycle) (model.Report, error) {
		return model.Report{}, errors.New("DLL missing")
	})
	if e != nil || d.Blocked == "" || len(d.Models) > 0 || d.Audit.Segments == 0 {
		t.Fatal(e, d)
	}
}
