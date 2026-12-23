//go:build windows && amd64

package main

// Manual end-to-end commissioning commands. These use the same adapter,
// parser, collector and export implementation as the native window. They never
// label samples, request inference, activate audio or install a model.
import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"time"

	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
)

func inspectDevice(dir string, sample bool) error {
	dir, e := filepath.Abs(dir)
	if e != nil {
		return e
	}
	if e = os.Mkdir(dir, 0700); e != nil {
		return errors.New("需要一个尚不存在的输出目录，避免覆盖先前批次")
	}
	report, e := os.OpenFile(filepath.Join(dir, "status.jsonl"), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return e
	}
	defer report.Close()
	notify := func(stage string, v any) error {
		if e := json.NewEncoder(report).Encode(map[string]any{"utc": time.Now().UTC(), "type": stage, "data": v}); e != nil {
			return e
		}
		return report.Sync()
	}
	if e = notify("open", map[string]any{"version": Version, "timed45": sample}); e != nil {
		return e
	}
	e = func() error {
		d, e := device.Open()
		if e != nil {
			return e
		}
		defer d.Close()
		ctx, stop := context.WithTimeout(context.Background(), 3*time.Minute)
		defer stop()
		a, e := device.State(ctx, d)
		if e != nil {
			return e
		}
		ext, e := device.Info(ctx, d)
		if e != nil {
			return e
		}
		if ext.Available && a.Serial != ext.Serial {
			if a, e = device.State(ctx, d); e != nil {
				return e
			}
		}
		if e = notify("connected", map[string]any{"shared": d.Shared, "serial": a.Serial, "ready": a.Ready, "fresh": a.Fresh, "iaq10": a.IAQ10, "tvoc": a.TVOC, "firmware": ext.Version, "tf": ext.Card, "estimateSerial": ext.Serial, "estimate": ext.EValid, "ppm": ext.PPM, "grade": ext.Grade}); e != nil {
			return e
		}
		if !sample {
			return nil
		}
		if !a.Ready || (ext.Version != "3.0.12" && !device.SupportsConditioning(ext.Version)) || !a.Timed || !ext.Card {
			return errors.New("预定固件或空闲状态不符，未开始")
		}
		s, e := lab.Open(filepath.Join(dir, "Lab"))
		if e != nil {
			return e
		}
		p := lab.Plan{Role: "unmarked", Label: -1, Goal: device.ShortCheck, Board: 1, Sensor: 1, Note: "USB 采集链路核验。无气味真值。"}
		z, e := s.Collect(ctx, d, p, ext.Version, func(v device.Progress, c *hp.Cycle) error {
			if c == nil {
				return nil
			}
			return notify("cycle", map[string]any{"order": v.Accepted, "seq": c.Seq, "crc": c.CRC, "dropped": v.Rejected, "Q1": v.HasReasons, "causes": v.Reasons})
		})
		if e != nil {
			return e
		}
		x, e := s.Load(z.ID)
		if e != nil {
			return e
		}
		if len(x.Raw) < 1 || z.Timed == nil || !z.Timed.Match || x.Record.Plan.Role != "unmarked" || x.Record.Reasons == nil || x.Record.Summary.Tag != 0 {
			return errors.New("实测复核异常")
		}
		b, e := s.Archive(z.ID)
		if e != nil {
			return e
		}
		if e = lab.WriteNew(filepath.Join(dir, "unmarked.zip"), b); e != nil {
			return e
		}
		return notify("verified", map[string]any{"timed": z.Timed, "cycles": z.Summary.Count, "runs": len(z.Summary.Runs), "tag": z.Summary.Tag, "dropped": z.Rejected, "raw": z.RawSHA, "export": hp.Digest(b)})
	}()
	if e != nil {
		_ = notify("error", fmt.Sprint(e))
	}
	return e
}
