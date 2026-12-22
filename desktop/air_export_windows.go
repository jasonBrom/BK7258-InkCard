// The air history is local to a single USB connection. These are desktop
// polls, not a continuous UART trace or a labeled odor collection.
package main

import (
	"bytes"
	"encoding/csv"
	"errors"
	"inkcard.local/studio/internal/device"
	"strconv"
	"time"
)

type airDatum struct {
	received       time.Time
	serial, ticket uint32
	version        string
	v              device.Ambient
	ppm, co2Grade  int
}

type airWindow struct {
	samples []airDatum // d.mu serializes reads, session changes and writes
}

const airRetention = 6 * time.Hour

func (w *airWindow) keep(now time.Time) {
	cut := 0
	for cut < len(w.samples) && now.Sub(w.samples[cut].received) > airRetention {
		cut++
	}
	w.samples = w.samples[cut:]
}

func (w *airWindow) observe(now time.Time, r device.Reading, z device.Extension) {
	if len(w.samples) > 0 {
		last := w.samples[len(w.samples)-1]
		if now.UnixMilli() < last.received.UnixMilli() || z.Version != "" && z.Version != last.version {
			w.samples = nil
		}
	}
	w.keep(now)
	// Extension data are joined to State by ticket, publication time and
	// sample number. Neither the display cache nor HP samples enter this list.
	if !z.HasAmbient() || !r.Fresh || r.Serial == 0 || r.State == 1 {
		return
	}
	z.MatchAmbient(r)
	if z.Ambient == nil || !z.Ambient.Fresh {
		return
	}
	a := airDatum{received: now, serial: r.Serial, ticket: r.Ticket, version: z.Version, v: *z.Ambient}
	if a.v.Gas && z.EValid && z.PPM > 0 && z.Grade >= 1 && z.Grade <= 3 {
		a.ppm = z.PPM
		a.co2Grade = z.Grade
	}
	if n := len(w.samples); n > 0 {
		last := w.samples[n-1]
		if a.serial == last.serial && a.v.Published == last.v.Published {
			return
		}
		if a.serial <= last.serial || a.v.Published-last.v.Published > 0x7fffffff {
			w.samples = nil
		}
	}
	w.samples = append(w.samples, a)
	if len(w.samples) > 7800 {
		w.samples = w.samples[len(w.samples)-7800:]
	}
}

func (w *airWindow) csvBytes(now time.Time) ([]byte, error) {
	w.keep(now)
	if len(w.samples) == 0 {
		return nil, errors.New("暂无可导出的数据。请连接 3.0.9 至 3.0.13 卡片，等一组新读数后重试")
	}
	var buf bytes.Buffer
	buf.WriteString("\xef\xbb\xbf")
	out := csv.NewWriter(&buf)
	out.UseCRLF = true
	header := []string{"receive_utc", "firmware", "segment", "ticket", "serial", "published_ms", "interval_ms", "recovering", "settling", "power_transition", "temperature_C", "rh_pct", "pressure_Pa", "iaq", "panel_iaq", "iaq_grade", "gas_ohm", "tvoc_eq_ppb", "panel_tvoc_eq_ppb", "tvoc_grade", "tvoc_outside_lab", "eco2_eq_ppm", "eco2_grade"}
	if err := out.Write(header); err != nil {
		return nil, err
	}
	u := func(n uint32) string { return strconv.FormatUint(uint64(n), 10) }
	flag := func(b bool) string {
		if b {
			return "1"
		}
		return "0"
	}
	fixed := func(x, d int) string {
		den := 10
		if d == 2 {
			den = 100
		}
		return strconv.FormatFloat(float64(x)/float64(den), 'f', d, 64)
	}
	itoa := strconv.Itoa
	part := 1
	for i, a := range w.samples {
		v := a.v
		interval := ""
		if i > 0 {
			prev := w.samples[i-1]
			delta := v.Published - prev.v.Published
			interval = u(delta)
			if a.ticket != prev.ticket || prev.serial+1 != a.serial || delta < 1700 || delta > 5500 || a.received.Sub(prev.received) > 8500*time.Millisecond {
				part++
			}
		}
		row := make([]string, len(header))
		copy(row, []string{a.received.UTC().Format("2006-01-02T15:04:05.000Z"), a.version, itoa(part), u(a.ticket), u(a.serial), u(v.Published), interval, flag(v.Recovering), flag(v.Settling), flag(v.Power)})
		if v.Pair {
			row[10] = fixed(v.Temp100, 2)
			row[11] = fixed(v.RH100, 2)
			row[12] = itoa(v.Pa)
		}
		if v.Gas && !v.Recovering {
			row[13] = fixed(v.IAQ10, 1)
			row[14] = fixed(v.Panel10, 1)
			row[15] = itoa(v.Grade)
			row[16] = itoa(v.Ohm)
			if v.TVOC {
				row[17] = itoa(v.PPB)
				row[18] = itoa(v.PanelPPB)
				row[19] = itoa(v.TVOCGrade)
				row[20] = flag(v.Outside)
			}
			if a.ppm > 0 {
				row[21] = itoa(a.ppm)
				row[22] = itoa(a.co2Grade)
			}
		}
		if err := out.Write(row); err != nil {
			return nil, err
		}
	}
	out.Flush()
	return buf.Bytes(), out.Error()
}
