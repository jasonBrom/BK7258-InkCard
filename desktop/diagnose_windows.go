//go:build windows && amd64

package main

import (
	"errors"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
)

// Project diagnostics never include bundled training samples or models.
type ContextEvidence struct {
	Batch                        string
	Previous                     *float64
	Delay                        float64
	Serial                       uint32
	Count1, Stable, RunIn, Grade int
	Valid                        bool
	FirstSeq                     int
}
type Diagnosis struct {
	ID, Hash, Role, Notice, Blocked string
	Known                           *ContextEvidence
	Before                          *lab.Baseline
	PreReady                        bool
	Audit                           Quality
	Models                          []Block
	StartSeq, LastSeq               int
	FirstGap                        int
}

func (d *Desktop) diagnoseBatch(k string) (Diagnosis, error) {
	z, e := d.db.Load(k)
	if e != nil {
		return Diagnosis{}, e
	}
	before, e := d.db.RecordedBaseline(z.Record)
	if e != nil {
		return Diagnosis{}, e
	}
	return diagnoseObserved(z, d.db.P.Labels, before, d.runner)
}
func diagnoseObserved(z lab.Local, names []string, before *lab.Baseline, runner lab.Runner) (Diagnosis, error) {
	r := z.Record
	cs := z.Raw
	if len(cs) == 0 || len(cs) > hp.MaxCycles {
		return Diagnosis{}, errors.New("需核对完整的单批采集")
	}
	a := Diagnosis{ID: r.ID, Hash: r.RawSHA, Role: r.Plan.Role, Before: before, PreReady: before.Ready(), Audit: diagnose(cs), StartSeq: int(cs[0].Seq), LastSeq: int(cs[len(cs)-1].Seq)}
	for i, c := range cs {
		if i == 0 {
			continue
		}
		if a.FirstGap == 0 && hp.Boundary(cs[i-1], c) != "" {
			a.FirstGap = i + 1
		}
		if c.P[0].MS <= cs[i-1].P[9].MS || c.P[9].MS < cs[0].P[0].MS || c.Tag != cs[0].Tag {
			a.Blocked = "计时器异常或标签有变，已跳过分数回放。"
			return a, nil
		}
	}
	if a.Role != "train" {
		a.Blocked = "独立验证前只检查采集质量，不显示类别结果。"
	} else {
		a.Blocked = "此处只分析采集质量。请在训练模型中选择本项目的模型进行验证。"
	}
	return a, nil
}
