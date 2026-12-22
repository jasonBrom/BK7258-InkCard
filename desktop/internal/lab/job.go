package lab

import (
	"encoding/binary"
	"errors"
	"fmt"
	"hash/crc32"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"

	"inkcard.local/studio/internal/hp"
)

// One J017 operation can contain several HP-354 batches with sequence
// numbers restarting at 1. Keep the original Session and every byte of CSV.
// The segment disambiguates file names, not independent physical specimens.
var downloadedBatch = regexp.MustCompile("^J([0-9A-F]{7})-(?:B([0-9]{3})|([0-9]{2}))-HP-(354|501)(?:-PARTIAL)?(?: \\([0-9]+\\))?\\.CSV$")
var tfDir = regexp.MustCompile("^J([0-9A-F]{7})$")
var tfFolder = regexp.MustCompile("^B([0-9]{3})$")
var tfFile = regexp.MustCompile("^B([0-9]{3})\\.CSV$")

func jobSource(s hp.Source) bool {
	return s.Board == 1 && s.Sensor == 1 && s.Session > 0 && s.Session < 1<<28
}

func parseJobFile(name string) (uint32, int, error) {
	// All metadata comes from the selected file or its immediate parent.
	// Never persist a user path or accept a path from the device.
	if name == "" {
		return 0, 0, nil
	}
	base := strings.ToUpper(filepath.Base(name))
	var job, segment string
	if m := downloadedBatch.FindStringSubmatch(base); m != nil {
		if m[4] != "354" {
			return 0, 0, errors.New("此实验室只导入 HP-354。请把 HP-501 单独保留，不能混合训练")
		}
		job, segment = m[1], m[2]+m[3]
	} else if m := tfFile.FindStringSubmatch(base); m != nil {
		if parent := tfDir.FindStringSubmatch(strings.ToUpper(filepath.Base(filepath.Dir(name)))); parent != nil {
			job, segment = parent[1], m[1]
		}
	} else if m := tfFolder.FindStringSubmatch(strings.ToUpper(filepath.Base(filepath.Dir(name)))); m != nil && base == "RAW.CSV" {
		if parent := tfDir.FindStringSubmatch(strings.ToUpper(filepath.Base(filepath.Dir(filepath.Dir(name))))); parent != nil {
			job, segment = parent[1], m[1]
		}
	}
	if job == "" {
		return 0, 0, nil
	}
	id, _ := strconv.ParseUint(job, 16, 32)
	n, _ := strconv.Atoi(segment)
	if id == 0 || n < 1 || n > 96 {
		return 0, 0, errors.New("TF 任务号或批次超出有效范围")
	}
	return uint32(id), n, nil
}

// Device time is a wrapping millisecond clock. A single job lasts far less
// than half of its range. Batch zero identifies an older CSV import.
func orderedWindows(a hp.Summary, ai int, b hp.Summary, bi int) bool {
	if ai == bi || int32(a.End-a.Begin) <= 0 || int32(b.End-b.Begin) <= 0 {
		return false
	}
	if ai == 0 || bi == 0 {
		return int32(b.Begin-a.End) > 0 || int32(a.Begin-b.End) > 0
	}
	if ai < bi {
		return int32(b.Begin-a.End) > 0
	}
	return int32(a.Begin-b.End) > 0
}

func checkJobGroup(r Record, plan Plan, others []Record) error {
	if plan.Role == "unmarked" {
		return nil
	}
	for _, prev := range others {
		if prev.ID == r.ID || prev.Issue != "" || prev.Plan.Role == "unmarked" ||
			prev.Summary.Source != r.Summary.Source || (prev.JobBatch == 0 && r.JobBatch == 0) {
			continue
		}
		if cleanKey(prev.Plan.Group) != cleanKey(plan.Group) || prev.Plan.Role != plan.Role || prev.Plan.Label != plan.Label {
			return fmt.Errorf("同一 TF 任务的所有批次请沿用实物编号 %s、原类别和用途。不能拆成独立样本", prev.Plan.Group)
		}
	}
	return nil
}

type JobImport struct {
	Name                           string
	Added, Existing, Cycles, Other int
	Issues                         []string
}

// Import only the fixed CSV names specified by a user-selected PLAN.BIN.
// Read-only across the TF tree. Each verified batch is committed separately,
// so an interrupted or incomplete job can be copied again without duplicates.
func (s *Store) ImportJob(path string) (JobImport, error) {
	var report JobImport
	if !strings.EqualFold(filepath.Base(path), "PLAN.BIN") {
		return report, errors.New("请在一个 TF 任务目录中选择 PLAN.BIN")
	}
	plan, e := fileBytes(path, 20)
	if e != nil || len(plan) != 20 || string(plan[:4]) != "J017" || crc32.ChecksumIEEE(plan[:16]) != binary.LittleEndian.Uint32(plan[16:]) {
		return report, errors.New("不是完整的 J017 任务清单，或校验失败")
	}
	job := binary.LittleEndian.Uint32(plan[4:8])
	kind, goal, repeat, tag := int(plan[12]), int(plan[13]), int(plan[14]), int(plan[15])
	if job == 0 || job >= 1<<28 || binary.LittleEndian.Uint32(plan[8:12]) == 0 || kind < 1 || kind > 3 || repeat < 1 || repeat > 48 || tag > 2 ||
		goal != 200 && (goal < 1 || goal > 60) {
		return report, errors.New("无效的任务号、周期或加热曲线")
	}
	if kind == 2 {
		return report, errors.New("该任务仅包含 HP-501，不可导入 HP-354 训练项目")
	}
	report.Name = fmt.Sprintf("J%07X", job)
	dir := filepath.Dir(path)
	if d := strings.ToUpper(filepath.Base(dir)); tfDir.MatchString(d) && d != report.Name {
		return report, errors.New("任务文件夹与清单编号不符")
	}
	if kind == 3 {
		repeat *= 2
	}
	existing := map[int]Record{}
	for _, r := range s.list() {
		if r.Issue == "" && r.JobBatch != 0 && r.Summary.Session == job && jobSource(r.Summary.Source) {
			existing[r.JobBatch] = r
		}
	}
	for i := 1; i <= repeat; i++ {
		if kind == 3 && i%2 == 0 {
			report.Other++
			continue
		}
		file := fmt.Sprintf("B%03d.CSV", i)
		note := func(msg string) { report.Issues = append(report.Issues, file+" · "+msg) }
		dest := filepath.Join(dir, file)
		info, err := os.Lstat(dest)
		if err != nil || !info.Mode().IsRegular() {
			note("文件缺失或不可用")
			continue
		}
		b, err := fileBytes(dest, 256<<10)
		if err != nil {
			note("读取失败或文件过大")
			continue
		}
		cycles, err := hp.Parse(b)
		if err != nil {
			note(err.Error())
			continue
		}
		z := hp.Summarize(cycles)
		if !jobSource(z.Source) || z.Session != job || z.Tag != tag || z.Count > goal {
			note("曲线、标签、任务号或轮数和清单不匹配")
			continue
		}
		if prev, ok := existing[i]; ok {
			if prev.Summary.Digest != z.Digest {
				note("与已入库的同批数据不同，未覆盖")
			} else {
				report.Existing++
			}
			continue
		}
		_, err = s.ImportNamed(filepath.Join(report.Name, file), b, nil)
		if err != nil {
			note(err.Error())
			continue
		}
		report.Added++
		report.Cycles += z.Count
		if goal != 200 && z.Count < goal {
			note("仅导入已完成的周期，未达到计划数")
		}
	}
	return report, nil
}
