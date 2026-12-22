package lab

import (
	"bytes"
	"encoding/json"
	"errors"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"path/filepath"
	"time"
)

// Kept only in the existing proof. Do not alter the historic Record JSON,
// class mappings, the training vectors or the hash of an older cohort.
type Baseline struct {
	At                          time.Time
	Serial, MS                  uint32
	Fresh, Valid, Stable, RunIn bool
	Grade                       int
	Temperature, RH             float64
	Gas                         int
}

func baseline(a device.Reading, t time.Time) *Baseline {
	return &Baseline{At: t, Serial: a.Serial, MS: a.MS, Fresh: a.Fresh, Valid: a.Valid,
		Stable: a.Stable, RunIn: a.RunIn, Grade: a.Grade, Temperature: a.Temperature, RH: a.RH, Gas: a.Gas}
}
func (b *Baseline) Ready() bool {
	return b != nil && b.Fresh && b.Valid && b.Stable && b.RunIn && b.Grade >= 1 && b.Grade <= 3
}
func (s *Store) RecordedBaseline(r Record) (*Baseline, error) {
	if !idRE.MatchString(r.ID) {
		return nil, errors.New("无效批次")
	}
	if r.ReceiptSHA == "" {
		return nil, nil
	}
	data, e := fileBytes(filepath.Join(s.recordPath(r.ID), "raw.csv.json"), 1<<20)
	var p Proof
	if e != nil || hp.Digest(data) != r.ReceiptSHA || json.Unmarshal(bytes.TrimPrefix(data, []byte{0xef, 0xbb, 0xbf}), &p) != nil || p.SHA != r.RawSHA {
		return nil, errors.New("无法核对采集前状态收据")
	}
	b := p.Before
	if b == nil {
		return nil, nil
	}
	if b.At.Before(p.Start) || b.At.After(p.End) || b.Grade < 0 || b.Grade > 3 || b.RH < 0 || b.RH > 100 || b.Temperature < -40 || b.Temperature > 85 {
		return nil, errors.New("采前状态的时间或数值异常")
	}
	return b, nil
}
