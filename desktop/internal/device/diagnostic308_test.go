package device

import (
	"strings"
	"testing"
)

func TestOp8LayoutFlags(t *testing.T) {
	for _, c := range []struct {
		major, patch         byte
		ambient, conditioned bool
	}{
		{3, 8, false, false}, {3, 9, true, false}, {3, 12, true, false},
		{3, 13, true, true}, {4, 6, true, true}, {4, 7, true, true},
		{4, 255, false, false}, {5, 0, false, false},
	} {
		f := Frame{'A', 0, 8}
		f[16], f[18], f[19] = c.major, c.patch, 3
		f[136], f[137], f[138] = 2, 1, 1
		for _, valid := range []byte{0, 1} {
			f[104] = valid
			z, err := (transfer{}).unpack(f, 8)
			if err != nil || z.AmbientLayout != c.ambient || z.ConditioningLayout != c.conditioned ||
				(z.Ambient != nil) != (c.ambient && valid == 1) || z.Conditioned != c.conditioned {
				t.Fatalf("layout %d.0.%d, ambient flag %d: %+v, %v", c.major, c.patch, valid, z, err)
			}
		}
	}
}

func TestDiagnostics308(t *testing.T) {
	f := Frame{'A', 0, 8, 5}
	f[16] = 3
	f[18] = 8
	f[19] = 3
	f[42] = 6
	f[40] = 18
	f[78] = 2
	f[79] = 2
	le.PutUint16(f[8:], 2141)
	le.PutUint16(f[10:], 2141)
	le.PutUint32(f[84:], 5101)
	le.PutUint32(f[88:], 2048)
	var x transfer
	get := func() Extension {
		t.Helper()
		a, e := x.unpack(f, 8)
		if e != nil {
			t.Fatal(e)
		}
		return a
	}
	z := get()
	if z.Origin != "" || !strings.Contains(z.SlotNote, "0 B") || !strings.Contains(z.SlotNote, "4096 B") {
		t.Fatal(z)
	}
	f[60] = 2
	f[63] = 2
	f[74] = 2
	f[75] = 2
	le.PutUint32(f[44:], 0xE36D2E1A)
	le.PutUint16(f[48:], 850)
	le.PutUint16(f[50:], 150)
	le.PutUint16(f[56:], 3)
	le.PutUint16(f[58:], 1)
	le.PutUint16(f[66:], 1)
	z = get()
	if !strings.Contains(z.ScanSummary, "空气 0.850、香薰 0.150") || !strings.Contains(z.ScanSummary, "加热不稳 1 轮") {
		t.Fatal(z)
	}
	if z.Origin != "固件内置" || z.LoadedID != "E36D2E1A" || z.ModelID != "" || z.SlotNote == "" {
		t.Fatal(z)
	}
	f[18] = 7
	z = get()
	if z.Origin != "" || z.SlotNote != "" {
		t.Fatal(z)
	}
	f[18] = 8
	f[61] = 1
	z = get()
	if z.Origin != "" {
		t.Fatal(z)
	}
	f[61] = 0
	f[74] = 3
	f[75] = 0
	f[43] = 1
	if z = get(); z.Origin != "内存试用" {
		t.Fatal(z)
	}
	f[74] = 1
	if z = get(); z.Origin != "" {
		t.Fatal(z)
	}
	f[43] = 0
	f[3] = 0
	if z = get(); z.Origin != "TF 卡" || z.SlotNote != "" {
		t.Fatal(z)
	}
	f[3] = 5
	le.PutUint32(f[80:], 6)
	if z = get(); z.SlotNote != "" {
		t.Fatal(z)
	}
	f[79] = 4
	le.PutUint32(f[80:], 0)
	if z = get(); z.SlotNote != "" {
		t.Fatal(z)
	}
}
