package lab

import (
	"errors"
	"fmt"
	"hash/crc32"
	"inkcard.local/studio/internal/device"
	"inkcard.local/studio/internal/hp"
	"os"
	"path/filepath"
	"strings"
)

type Timed struct {
	Mode   int
	Board  device.Archive
	Folder string
	Match  bool
}

func (t *Timed) Message() string {
	if t == nil {
		return ""
	}
	if t.Match {
		return "电脑与 TF 两份博世文件校验一致 · " + t.Folder
	}
	return fmt.Sprintf("电脑已保存博世文件 · TF 未核实（状态 %d）", t.Board.Status)
}

var roles = map[string]byte{"unmarked": 0, "train": 1, "test": 2, "unknown": 3}
var folders = [4]string{"LABTEST", "LABTRAIN", "LABHOLD", "LABOTHER"}

func timedNames(project Project, p Plan) [4]string {
	names := hp.Neutral
	if tag := p.Tag(); tag != 0 {
		name := Label(project, p)
		for i := range names {
			if i != tag && names[i] == name {
				names[i] = fmt.Sprintf("原标记 %d", i)
			}
		}
		names[tag] = name
	}
	return names
}

// The PC computes both files independently from its synced and CRC-checked CSV.
// The device reports lengths and CRCs only after two byte-for-byte reads.
func archiveFiles(dir string, raw []byte, req device.Request, proof *Proof) error {
	t := proof.Timed
	if t == nil || t.Board.Role != req.Role || t.Board.Role >= 4 {
		return errors.New("定时回执缺少用途")
	}
	cs, e := hp.Parse(raw)
	if e != nil {
		return e
	}
	ver := "3.0.12"
	if req.Version == "3.0.13" || req.Version == "4.0.0" || req.Version == "4.0.1" || req.Version == "4.0.2" {
		ver = "3.0.13" // T01 compatibility format selected at byte 168; see air_usb.c.
	}
	pack, e := hp.ArchiveSession(hp.Specimen{Cycles: cs, Labels: req.Names, Firmware: ver, Class: req.Names[req.Tag]}, proof.Start)
	if e != nil {
		return e
	}
	t.Folder = fmt.Sprintf("%s/%08X", folders[req.Role], req.Source.Session)
	base := filepath.Join(dir, "AI-Studio", filepath.FromSlash(t.Folder))
	tmp := base + ".part"
	if e = os.MkdirAll(filepath.Dir(base), 0700); e != nil {
		return e
	}
	if e = os.Mkdir(tmp, 0700); e != nil {
		return e
	}
	var matched int
	for _, name := range pack.Names() {
		data := pack.Files[name]
		if strings.HasSuffix(name, ".bmerawdata") && uint32(len(data)) == t.Board.RawSize && crc32.ChecksumIEEE(data) == t.Board.RawCRC {
			matched++
		}
		if strings.HasSuffix(name, ".bmelabelinfo") && uint32(len(data)) == t.Board.LabelSize && crc32.ChecksumIEEE(data) == t.Board.LabelCRC {
			matched++
		}
		path := filepath.Join(tmp, name)
		if e = WriteNew(path, data); e != nil {
			return e
		}
		if !EqualFile(path, data) {
			return errors.New("电脑博世文件回读失败")
		}
	}
	t.Match = t.Board.Status == 1 && matched == 2
	if t.Board.Status == 1 && !t.Match {
		return errors.New("TF 和电脑文件校验不一致，暂存批次未加入训练")
	}
	return os.Rename(tmp, base)
}
