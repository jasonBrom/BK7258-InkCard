package model

import (
	"inkcard.local/studio/internal/hp"
	"testing"
)

func Test313Gate(t *testing.T) {
	cs := make([]hp.Cycle, 14)
	for j := range cs {
		cs[j].Seq = uint16(j + 1)
		cs[j].P[9].MS = uint32(j+1)*10780 - 700
		for i := range cs[j].P {
			cs[j].P[i].Ohms = 100000
		}
		v := Vote{Eligible: true}
		prev := conditionVote(cs, j, 0, &v)
		allowed := j >= 6 && j < 12
		if v.Eligible != allowed || (prev == 0) != allowed {
			t.Fatal(j, v, prev)
		}
	}
	for i := 0; i < 10; i++ {
		v := Vote{Eligible: true}
		cs[7].P[i].Ohms = 110000
		if conditionVote(cs, 7, 1, &v) != 1 {
			t.Fatal(i)
		}
		cs[7].P[i].Ohms = 110001
		if conditionVote(cs, 7, 1, &v) != -1 || !v.Eligible {
			t.Fatal(i)
		}
		cs[7].P[i].Ohms = 100000
	}
}
