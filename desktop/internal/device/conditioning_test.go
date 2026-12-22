package device

import (
	"context"
	"testing"
)

func Test313ScoreAndSource(t *testing.T) {
	sample := &fieldLink{ticket: 5, idx: 1, scores: []int{187}, drop: []int{0}}
	f, _ := sample.Exchange(context.Background(), Frame{'A', 8, 'M', '3'})
	f[18], f[74], f[75], f[138], f[137], f[60], f[136] = 13, 1, 0, 1, 2, 1, 1
	le.PutUint32(f[44:], 0x3542fb99)
	var h ScanTrace
	for _, n := range []int{1, 7, 8, 9} {
		v := Reading{Ticket: 5, Complete: n, State: 1}
		v.Profile[0] = 120000
		if n > 6 {
			f[136] = 0
			v.Usable = n - 6
			v.Votes = 1
		}
		if n == 8 {
			f[136] = 2
		}
		if n == 9 {
			f[60] = 2
			v.State = 2
			v.Votes = 2
		}
		le.PutUint16(f[56:], uint16(n))
		z, e := (transfer{}).unpack(f, 8)
		if e != nil || !h.Merge(v, z) || !h.Conditioned || h.Origin != "TF 卡" || z.Attempts != 2 || h.Cycles[n-1].Gate != int(f[136]) {
			t.Fatal(n, h, e)
		}
	}
	if h.Start[0][0] != 120000 || h.Cycles[1].Have || h.LoadedID != "3542FB99" {
		t.Fatal(h)
	}
	f[18] = 12
	z, _ := (transfer{}).unpack(f, 8)
	if z.Score.Have || z.Conditioned || z.Attempts != 0 {
		t.Fatal(z)
	}
}
