package hp

import (
	_ "embed"
	"errors"
)

//go:embed testdata/room50.csv
var exampleRaw []byte

func Example() ([]Cycle, error) {
	if Digest(exampleRaw) != "9abc7f488965df08e9dad2bfc05e37fc4d7daa61759a7f39e025991f4975f581" {
		return nil, errors.New("内置模拟回放校验错误")
	}
	return Parse(exampleRaw)
}
func ExampleID() string { return Digest(exampleRaw) }

// Synthetic gaps are deliberate. See tools/fixtures.py.
//
//go:embed testdata/field5.csv
var commissionedRaw []byte

func Commissioned() ([]Cycle, error) {
	if Digest(commissionedRaw) != "6e4ff3d4d1ccc47ab435816e364e6afe0827b1d47bb2235dc2f01d9f960a7df5" {
		return nil, errors.New("模拟样本原始文件已变化")
	}
	x, e := Parse(commissionedRaw)
	if e != nil {
		return nil, e
	}
	y := Summarize(x)
	if len(x) != 5 || x[0].Seq != 1 || x[1].Seq != 3 || x[4].Seq != 6 || len(y.Runs) != 2 || y.Missing != 1 || y.Tag != 0 {
		return nil, errors.New("模拟样本与原始收据不符")
	}
	return x, nil
}

// Protect shared, unlabelled recordings from becoming test evidence
// after a CSV re-import or change in its aliases, tag or session number.
func IsReplay(x []Cycle) bool {
	for _, get := range []func() ([]Cycle, error){Commissioned, Example} {
		data, e := get()
		if e != nil {
			continue
		}
		for _, a := range x {
			for _, b := range data {
				equal := true
				for k := range a.P {
					if a.P[k].Ohms != b.P[k].Ohms {
						equal = false
						break
					}
				}
				if equal {
					return true
				}
			}
		}
	}
	return false
}
