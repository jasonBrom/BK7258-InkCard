package device

import (
	"os"
	"testing"
)

func TestCInterface309(t *testing.T) { checkCInterface(t, os.Getenv("INK_PROTOCOL_309"), "3.0.9") }
func TestCInterface310(t *testing.T) { checkCInterface(t, os.Getenv("INK_PROTOCOL_310"), "3.0.10") }
func TestCInterface311(t *testing.T) { checkCInterface(t, os.Getenv("INK_PROTOCOL_311"), "3.0.11") }
func TestAmbient309(t *testing.T) {
	f := Frame{'A', 0, 8}
	f[16] = 3
	f[18] = 9
	f[19] = 1
	le.PutUint32(f[32:], 125)
	le.PutUint32(f[36:], 2)
	le.PutUint32(f[20:], 1500)
	f[24] = 3
	f[25] = 1
	f[104] = 1
	f[105] = 1 | 4 | 8 | 16 | 64
	le.PutUint16(f[106:], 65536-138)
	le.PutUint16(f[108:], 4546)
	le.PutUint16(f[110:], 1592)
	le.PutUint32(f[112:], 101101)
	le.PutUint16(f[116:], 1560)
	f[118] = 3
	f[119] = 2
	le.PutUint32(f[120:], 1301)
	le.PutUint32(f[124:], 1261)
	le.PutUint32(f[128:], 51234)
	le.PutUint32(f[132:], 26680)
	r := Reading{Fresh: true, Valid: true, Serial: 125, Ticket: 2, MS: 26680,
		Temperature: -1.38, RH: 45.46, Pa: 101101, Gas: 51234, IAQ10: 1592, Grade: 3, TVOC: 1301, TVOCGrade: 2, RunIn: true, Stable: true}
	z, e := (transfer{}).unpack(f, 8)
	if e != nil {
		t.Fatal(e)
	}
	z.MatchAmbient(r)
	if z.Ambient == nil || z.Ambient.Panel10 != 1560 || z.Ambient.PanelPPB != 1261 ||
		!z.Ambient.Outside || z.Ambient.Temp100 != -138 || !z.EValid {
		t.Fatalf("paired %+v", z)
	}
	for _, n := range []int{104, 105, 106, 108, 110, 112, 118, 119, 120, 128, 132} {
		v := f
		v[n] ^= 1
		a, e := (transfer{}).unpack(v, 8)
		if e != nil {
			t.Fatal(e)
		}
		a.MatchAmbient(r)
		if a.Ambient != nil {
			t.Errorf("failed to reject mismatched byte %d", n)
		}
	}
	for _, p := range []int{2, 4, 8, 16, 64} {
		v := f
		v[105] ^= byte(p)
		if decodeAmbient(v) != nil {
			t.Errorf("flags %d", p)
		}
	}
	k := r
	k.Serial++
	z.MatchAmbient(k)
	if z.Ambient != nil || z.EValid {
		t.Fatal("reused prior row")
	}
	v := f
	v[18] = 8
	old, e := (transfer{}).unpack(v, 8)
	if e != nil || old.Ambient != nil || !old.EValid {
		t.Fatal("legacy protocol")
	}
	v = f
	v[105] = 7
	v[110] = 0
	v[111] = 0
	v[25] = 0
	for i := 116; i < 132; i++ {
		v[i] = 0
	}
	fresh, e := (transfer{}).unpack(v, 8)
	r.IAQ10 = -1
	r.TVOC = -1
	r.Stable = false
	r.RunIn = false
	r.Gas = 0
	fresh.MatchAmbient(r)
	if e != nil || fresh.Ambient == nil || fresh.Ambient.Gas || !fresh.Ambient.Recovering || !fresh.Ambient.Pair || fresh.EValid {
		t.Fatal("temperature-only recovery", e, fresh)
	}
}
