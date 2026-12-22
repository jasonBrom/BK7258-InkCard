package lab

import "fmt"

// StudyRow describes intake, not the selected model's final validation.
// The first registration of each physical group is the only attempt counted.
// Imports, recovered files and host dates cannot prove a new USB acquisition.
type StudyRow struct {
	Label                                      string
	Unknown                                    bool
	Groups, USB, Days, Aliases, Short, Repeats int
}

func studyPlan(labels []string, rows []Record) []StudyRow {
	if len(labels) < 2 {
		return nil
	}
	out := make([]StudyRow, len(labels)+1)
	type coverage struct {
		days    map[string]bool
		devices map[[2]uint32]bool
	}
	groups := map[string]int{}
	counts := make([]coverage, len(out))
	for i := range out {
		counts[i] = coverage{map[string]bool{}, map[[2]uint32]bool{}}
		if i == len(labels) {
			out[i].Label = "外部干扰"
			out[i].Unknown = true
		} else {
			out[i].Label = labels[i]
		}
	}
	for _, r := range rows {
		a := r.Plan
		if r.Issue != "" || a.Role != "unknown" && a.Role != "test" {
			continue
		}
		i := a.Label
		if a.Role == "unknown" {
			i = len(labels)
		} else if i < 0 || i >= len(labels) {
			continue
		}
		key := cleanKey(a.Group)
		if key == "" {
			continue
		}
		if previous, ok := groups[key]; ok {
			out[previous].Repeats++
			continue
		}
		groups[key] = i
		q := &counts[i]
		v := &out[i]
		v.Groups++
		if a.Board > 0 && a.Sensor > 0 {
			q.devices[[2]uint32{a.Board, a.Sensor}] = true
		}
		// Conservative flag only. Two retained adjacent cycles are necessary
		// for a decision. Actual replay applies the full timing and BSEC checks.
		possible := false
		for _, segment := range r.Summary.Runs {
			if min(segment.To, 5)-segment.From >= 2 {
				possible = true
				break
			}
		}
		if !possible {
			v.Short++
		}
		if r.Origin == "USB" && !r.Created.IsZero() {
			v.USB++
			q.days[r.Created.Local().Format("2006-01-02")] = true
		}
		v.Days = len(q.days)
		v.Aliases = len(q.devices)
	}
	return out
}

// ValidationReview is computed for display without changing any saved report.
type ValidationReview struct {
	*Validation
	Comparison string
}

func (s *Store) Review(v *Validation) *ValidationReview {
	if v == nil {
		return nil
	}
	return &ValidationReview{v, v.TargetNote(s.P.Target)}
}

// TargetNote describes the difference between a frozen score and today's
// project setting. It never rewrites a score or issues a new eligibility.
func (v *Validation) TargetNote(project int) string {
	if v == nil || project == v.Model.Target {
		return ""
	}
	if !v.Eligible {
		return fmt.Sprintf("本模型按创建时的 %d%% 验证，当前项目设为 %d%%。原验证没有通过，改变目标不会修改结论。", v.Model.Target, project)
	}
	for _, c := range v.Stats.Classes {
		if c.PrecisionLower*100 < float64(project) || c.Lower*100 < float64(project) {
			return fmt.Sprintf("模型通过了创建时的 %d%% 目标。现有数据中有类别的精确率或召回率下限低于当前项目的 %d%%。", v.Model.Target, project)
		}
	}
	if v.Stats.UnknownUpper*100 > float64(100-project) {
		return fmt.Sprintf("模型通过了创建时的 %d%% 目标。外部干扰误接收风险上限高于当前项目允许的 %d%%。", v.Model.Target, 100-project)
	}
	return fmt.Sprintf("模型按 %d%% 目标通过。现有区间也满足当前项目的 %d%% 数值条件，仍沿用原报告。", v.Model.Target, project)
}
