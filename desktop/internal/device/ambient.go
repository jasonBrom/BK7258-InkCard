package device

import "math"

func (z Extension) diagnostics() bool {
	return z.Version == "3.0.8" || z.HasAmbient()
}

// Ambient is the read-only extension to op 8. Only current LP samples,
// never a retained display snapshot. Pair and Gas have independent gates.
type Ambient struct {
	Fresh, Recovering, Pair, Gas, TVOC, Settling, Outside, Power             bool
	Temp100, RH100, Pa, IAQ10, Panel10, Grade, TVOCGrade, PPB, PanelPPB, Ohm int
	Published                                                                uint32
}

func decodeAmbient(f Frame) *Ambient {
	b := f[105]
	if f[104] != 1 {
		return nil
	}
	v := &Ambient{
		Fresh: b&1 != 0, Recovering: b&2 != 0, Pair: b&4 != 0, Gas: b&8 != 0,
		TVOC: b&16 != 0, Settling: b&32 != 0, Outside: b&64 != 0, Power: b&128 != 0,
		Temp100: int(int16(le.Uint16(f[106:]))), RH100: int(le.Uint16(f[108:])),
		IAQ10: int(le.Uint16(f[110:])), Pa: int(le.Uint32(f[112:])),
		Panel10: int(le.Uint16(f[116:])), Grade: int(f[118]), TVOCGrade: int(f[119]),
		PPB: int(le.Uint32(f[120:])), PanelPPB: int(le.Uint32(f[124:])),
		Ohm: int(le.Uint32(f[128:])), Published: le.Uint32(f[132:]),
	}
	if !v.Fresh && b != 0 || v.Fresh && le.Uint32(f[32:]) == 0 {
		return nil
	}
	if v.Pair && (v.Temp100 < -4000 || v.Temp100 > 8500 || v.RH100 > 10000 || v.Pa < 30000 || v.Pa > 110000) {
		return nil
	}
	if !v.Pair && (v.Temp100|v.RH100|v.Pa) != 0 {
		return nil
	}
	if v.Gas && (v.Recovering || v.IAQ10 > 5000 || v.Panel10 > 5000 || v.Grade < 1 || v.Grade > 3 || v.Ohm == 0 || v.Ohm > 110000000) {
		return nil
	}
	if !v.Gas && (v.IAQ10|v.Panel10|v.Grade|v.Ohm) != 0 {
		return nil
	}
	if v.TVOC && (!v.Gas || v.TVOCGrade < 1 || v.TVOCGrade > 3 || v.PPB > 10000000 || v.PanelPPB > 10000000 || v.Outside != (v.PPB < 50 || v.PPB > 1200)) {
		return nil
	}
	if !v.TVOC && ((v.PPB|v.PanelPPB|v.TVOCGrade) != 0 || v.Outside) {
		return nil
	}
	return v
}

// State and Info are two physical transactions. A sample may have been
// published between them. Drop the optional details rather than mixing rows.
func (z *Extension) MatchAmbient(r Reading) {
	if z.Serial != r.Serial || z.Ticket != r.Ticket || !r.Fresh {
		z.EValid = false
	}
	v := z.Ambient
	if v == nil {
		return
	}
	if z.Serial != r.Serial || z.Ticket != r.Ticket || v.Published != r.MS || v.Fresh != r.Fresh ||
		v.Pair != r.Valid || v.Pair && (v.Temp100 != int(math.Round(r.Temperature*100)) ||
		v.RH100 != int(math.Round(r.RH*100)) || v.Pa != r.Pa) ||
		v.Gas != (r.IAQ10 >= 0) || v.Gas && (!r.RunIn || !r.Stable || v.IAQ10 != r.IAQ10 || v.Grade != r.Grade || v.Ohm != r.Gas) ||
		v.TVOC != (r.TVOC >= 0) || v.TVOC && (v.PPB != r.TVOC || v.TVOCGrade != r.TVOCGrade) {
		z.Ambient = nil
		z.EValid = false
	}
}

// HasAmbient recognizes versions whose extension layout has been exercised.
func (z Extension) HasAmbient() bool {
	return z.Version == "3.0.9" || z.Version == "3.0.10" || z.Version == "3.0.11" || z.Version == "3.0.12" || z.Version == "3.0.13" || z.Version == "4.0.0" || z.Version == "4.0.1" || z.Version == "4.0.2"
}
