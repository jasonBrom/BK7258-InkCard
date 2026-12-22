package lab

import (
	"strings"
	"testing"
)

func TestSpecimenAssignment(t *testing.T) {
	s := &Store{P: Project{Labels: []string{"空气", "香薰"}}}
	saved := Plan{Role: "train", Label: 0, Group: "1"}
	history := []Record{
		{ID: "air", Plan: saved},
		{ID: "unassigned", Plan: Plan{Role: "unmarked", Label: -1, Group: "香薰-01"}},
		{ID: "damaged", Plan: Plan{Role: "test", Label: 1, Group: "香薰-01"}, Issue: "损坏"},
	}
	for _, tc := range []struct {
		name             string
		request          Plan
		exclude, blocked string
	}{
		{"repeat", saved, "", ""},
		{"changed class", Plan{Role: "train", Label: 1, Group: "1"}, "", "「香薰」训练样本"},
		{"new specimen", Plan{Role: "train", Label: 1, Group: "香薰-01"}, "", ""},
		{"same ID normalized", Plan{Role: "test", Label: 0, Group: " １ "}, "", "「空气」独立验证"},
		{"interference", Plan{Role: "unknown", Label: -1, Group: "1"}, "", "外部干扰"},
		{"unmarked", Plan{Role: "unmarked", Label: -1, Group: "1"}, "", ""},
		{"except self", Plan{Role: "test", Label: 0, Group: "1"}, "air", ""},
	} {
		t.Run(tc.name, func(t *testing.T) {
			err := s.groupCheck(tc.request, history, tc.exclude)
			if tc.blocked == "" {
				if err != nil {
					t.Fatal(err)
				}
				return
			}
			if err == nil || !strings.Contains(err.Error(), "编号「1」已用于「空气」训练样本") || !strings.Contains(err.Error(), tc.blocked) {
				t.Fatalf("missing conflict details for %s: %v", tc.name, err)
			}
		})
	}
}

func TestAirThenScent(t *testing.T) {
	s, err := Open(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	project := s.P
	project.Labels = []string{"空气", "香薰"}
	project.Name = "香薰"
	project.Background = 0
	if err = s.Configure(project); err != nil {
		t.Fatal(err)
	}
	raw, _ := synthetic(t, 0, 135, 50)
	air, err := s.Import(raw)
	if err != nil {
		t.Fatal(err)
	}
	p := air.Plan
	p.Role = "train"
	p.Group = "1"
	p.Label = 0
	if p.Goal != 50 {
		t.Fatal("unexpected capture length")
	}
	if err = s.Annotate(air.ID, p); err != nil {
		t.Fatal(err)
	}
	if err = s.CheckPlan(p); err != nil {
		t.Fatal(err)
	}
	p.Label = 1
	if err = s.CheckPlan(p); err == nil || !strings.Contains(err.Error(), "「空气」训练样本") {
		t.Fatalf("collision not explained: %v", err)
	}
	p.Group = "香薰-01"
	if err = s.CheckPlan(p); err != nil {
		t.Fatal(err)
	}
	other, _ := synthetic(t, 1, 136, 50)
	aroma, err := s.Import(other)
	if err != nil {
		t.Fatal(err)
	}
	if err = s.Annotate(aroma.ID, p); err != nil {
		t.Fatal(err)
	}
	p.Role = "test"
	if err = s.CheckPlan(p); err == nil {
		t.Fatal("training specimen allowed in validation")
	}
	old, err := s.Load(air.ID)
	if err != nil || old.Record.RawSHA != air.RawSHA || old.Record.Plan.Label != 0 || old.Record.Plan.Group != "1" || len(s.list()) != 2 {
		t.Fatalf("initial data not preserved: %v", err)
	}
}
