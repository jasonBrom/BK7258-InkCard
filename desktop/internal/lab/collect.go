package lab

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"os"
	"path/filepath"
	"time"
)

type Receipt struct {
	Order    int       `json:"order"`
	Cycle    uint16    `json:"cycle"`
	First    uint32    `json:"first_ms"`
	Last     uint32    `json:"last_ms"`
	CRC      uint32    `json:"crc32"`
	Rejected int       `json:"rejected"`
	Received time.Time `json:"received_utc"`
}
type Proof struct {
	Timed       *Timed     `json:"timed,omitempty"`
	Before      *Baseline  `json:"before_scan,omitempty"`
	ReadRetries *int       `json:"read_retries,omitempty"`
	Start       time.Time  `json:"start"`
	End         time.Time  `json:"end"`
	Elapsed     float64    `json:"elapsed_s"`
	Cycles      int        `json:"cycles"`
	Tag         int        `json:"tag"`
	Local       [3]uint32  `json:"local_aliases"`
	Profile     string     `json:"profile"`
	Rejected    int        `json:"rejected"`
	Checksums   int        `json:"checksums"`
	Reasons     *[5]uint16 `json:"reasons_q1,omitempty"`
	SHA         string     `json:"sha256"`
	Records     []Receipt  `json:"records"`
}

func (s *Store) Collect(ctx context.Context, l device.Link, p Plan, ver string, live device.Sink) (Record, error) {
	if e := s.CheckPlan(p); e != nil {
		return Record{}, e
	}
	req := device.Request{Version: ver, Source: hp.Source{Board: p.Board, Sensor: p.Sensor, Session: Nonce()}, Goal: p.Goal, Tag: p.Tag()}
	k := id()
	dir := s.recordPath(k)
	if e := os.Mkdir(dir, 0700); e != nil {
		return Record{}, e
	}
	if e := writeJSON(filepath.Join(dir, "plan.json"), p, false); e != nil {
		return Record{}, e
	}
	path := filepath.Join(dir, "raw.csv.part")
	f, e := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if e != nil {
		return Record{}, e
	}
	defer f.Close()
	proof := Proof{Start: time.Now().UTC(), Cycles: p.Goal, Tag: req.Tag, Local: [3]uint32{p.Board, p.Sensor, req.Source.Session}, Profile: "HP-354"}
	if device.DurationMS(req.Goal) > 0 {
		req.Start = proof.Start
		req.Role = roles[p.Role]
		req.Names = timedNames(s.P, p)
		proof.Timed = &Timed{Mode: req.Goal}
	}
	e = device.AcquireObserved(ctx, l, req, func(v device.Progress, c *hp.Cycle) error {
		if proof.Timed != nil {
			proof.Timed.Board = v.Archive
		}
		proof.Rejected = v.Rejected
		retries := v.ReadRetries
		proof.ReadRetries = &retries
		if v.HasReasons {
			x := v.Reasons
			proof.Reasons = &x
		}
		if c != nil {
			if e := c.Check(); e != nil {
				return e
			}
			if v.Accepted != len(proof.Records)+1 {
				return errors.New("落盘顺序不一致")
			}
			if _, e := f.Write(c.CSV()); e != nil {
				return e
			}
			if e := f.Sync(); e != nil {
				return e
			}
			proof.Records = append(proof.Records, Receipt{v.Accepted, c.Seq, c.P[0].MS, c.P[9].MS, c.CRC, v.Rejected, time.Now().UTC()})
			proof.Checksums++
		}
		return live(v, c)
	}, func(a device.Reading) { proof.Before = baseline(a, time.Now().UTC()) })
	proof.End = time.Now().UTC()
	proof.Elapsed = proof.End.Sub(proof.Start).Seconds()
	if err := f.Close(); e == nil {
		e = err
	}
	if e != nil {
		_ = writeJSON(filepath.Join(dir, "partial.json"), proof, false)
		if len(proof.Records) == 0 {
			return Record{}, e
		}
		return Record{}, fmt.Errorf("%w，保留 %d 轮未完成批次，未计入训练", e, len(proof.Records))
	}
	b, e := fileBytes(path, hp.MaxFile)
	if e != nil {
		return Record{}, e
	}
	proof.SHA = hp.Digest(b)
	if proof.Timed != nil {
		proof.Cycles = proof.Checksums
		p.Goal = proof.Cycles
		if e = archiveFiles(dir, b, req, &proof); e != nil {
			_ = writeJSON(filepath.Join(dir, "partial.json"), proof, false)
			return Record{}, fmt.Errorf("完整原始测量已暂存。%w", e)
		}
	}
	if proof.Checksums != p.Goal {
		return Record{}, errors.New("记录收据缺失")
	}
	if e := writeJSON(filepath.Join(dir, "raw.csv.json"), proof, false); e != nil {
		return Record{}, e
	}
	var check Proof
	saved, e := fileBytes(filepath.Join(dir, "raw.csv.json"), 1<<20)
	if e != nil || json.Unmarshal(saved, &check) != nil || check.SHA != hp.Digest(b) {
		return Record{}, errors.New("收据校验失败")
	}
	z, e := s.commit(k, proof.Start, "USB", ver, p, b, saved)
	if e == nil {
		_ = os.Remove(path)
	} // only the app's verified staging copy
	return z, e
}
func (s *Store) Recover(k string) (Record, error) {
	if !idRE.MatchString(k) {
		return Record{}, errors.New("编号不正确")
	}
	dir := s.recordPath(k)
	if exists(filepath.Join(dir, "sample.json")) {
		return Record{}, errors.New("已入库")
	}
	b, e := fileBytes(filepath.Join(dir, "raw.csv.part"), hp.MaxFile)
	if e != nil {
		return Record{}, e
	}
	cs, e := hp.Parse(b)
	tail := 0
	if e != nil {
		// Only salvage the most recent unfinished write from our own
		// append-only .part file. A full cycle with invalid CRC or an
		// invalid row in the middle remains an error. Never edit the source.
		rows := bytes.Count(b, []byte{'\n'})
		cut := (rows / hp.Points) * hp.Points
		if cut == 0 {
			return Record{}, errors.New("中断时尚无完整十步周期，原始文件已保留")
		}
		end := 0
		for j := 0; j < cut; j++ {
			end += bytes.IndexByte(b[end:], '\n') + 1
		}
		if len(b) == end {
			return Record{}, e
		}
		tail = len(b) - end
		b = b[:end]
		cs, e = hp.Parse(b)
		if e != nil {
			return Record{}, e
		}
	}
	p := Plan{Role: "unmarked", Label: -1, Goal: len(cs), Board: cs[0].Board, Sensor: cs[0].Sensor, Note: "中断后恢复。仅保留经十步和 CRC 校验的完整周期，原始文件保留。"}
	if tail > 0 {
		p.Note += fmt.Sprintf(" 末尾 %d 字节不构成完整周期，未入库。", tail)
	}
	return s.commit(k, time.Now().UTC(), "恢复", "", p, b, nil)
}

func (r *Record) receipt(raw []byte, cs []hp.Cycle) error {
	var p Proof
	fail := errors.New("USB 采集收据和 CSV 不匹配，未加入样本库")
	if len(cs) == 0 || len(raw) > 1<<20 || json.Unmarshal(bytes.TrimPrefix(raw, []byte{0xef, 0xbb, 0xbf}), &p) != nil || p.Profile != "HP-354" || p.SHA != r.RawSHA || len(cs) != len(p.Records) || p.Cycles != len(cs) || p.Checksums != len(cs) || p.Start.IsZero() || p.End.IsZero() {
		return fail
	}
	dropped := int(cs[len(cs)-1].Seq) - len(cs)
	if p.Timed != nil {
		t := p.Timed
		ms := device.DurationMS(t.Mode)
		if ms == 0 || t.Board.ElapsedMS < ms || t.Board.ElapsedMS > ms+5000 || t.Board.Role >= 4 || t.Mode == device.ShortCheck && (p.Tag != 0 || t.Board.Role != 0) || t.Board.Status == 0 || t.Match != (t.Board.Status == 1) || t.Folder != fmt.Sprintf("%s/%08X", folders[t.Board.Role], p.Local[2]) || p.Reasons == nil || p.Rejected < dropped || p.Rejected+p.Cycles > 200 {
			return fail
		}
		r.Timed = t
	} else if p.Rejected != dropped {
		return fail
	}
	if p.Reasons != nil {
		n := 0
		for _, v := range *p.Reasons {
			n += int(v)
		}
		if n != p.Rejected {
			return fail
		}
	}
	bad := 0
	for i, c := range cs {
		a := p.Records[i]
		if p.Local != ([3]uint32{c.Board, c.Sensor, c.Session}) || int(c.Tag) != p.Tag || a.Order != i+1 || a.Cycle != c.Seq || a.First != c.P[0].MS || a.Last != c.P[9].MS || a.CRC != c.CRC || a.Rejected < bad || a.Rejected > p.Rejected || a.Rejected < int(c.Seq)-a.Order || a.Received.IsZero() {
			return fail
		}
		bad = a.Rejected
	}
	if p.Timed == nil && bad != p.Rejected {
		return fail
	}
	r.Rejected = p.Rejected
	r.Reasons = p.Reasons
	r.ReceiptSHA = hp.Digest(raw)
	return nil
}
