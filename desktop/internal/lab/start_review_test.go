package lab

import (
	"encoding/json"
	"os"
	"strings"
	"testing"
)

func TestStartReview(t *testing.T) {
	var x [4][10]uint32
	var refs []startRef
	for i := 0; i < 4; i++ {
		r := startRef{label: i / 2}
		for k := 0; k < 3; k++ {
			for j := 0; j < 10; j++ {
				r.steps[k][j] = uint32(10000 + i*2000 + j*400)
				x[k][j] = uint32(10000 + j*400)
			}
		}
		refs = append(refs, r)
	}
	if !strings.Contains(compareRefs(x, refs, 1), "有分歧") || strings.Contains(compareRefs(x, refs, 0), "有分歧") {
		t.Fatal("conflict direction")
	}
	if compareRefs(x, refs[:3], 1) != "" {
		t.Fatal("unbalanced")
	}
	refs[2].steps[1][0] = 0
	refs[3].steps[0][0] = 0
	if !strings.Contains(compareRefs(x, refs, 1), "不足") {
		t.Fatal("missing reference")
	}
}
func TestReviewFile(t *testing.T) {
	p := os.Getenv("INK_313_REVIEW")
	if p == "" {
		t.Skip("optional field evidence")
	}
	var f struct {
		Store Store
		Start [4][10]uint32
	}
	b, e := os.ReadFile(p)
	if e != nil || json.Unmarshal(b, &f) != nil {
		t.Fatal("review evidence")
	}
	text := f.Store.CompareStart(f.Start, 1)
	if !strings.Contains(text, "有分歧") || !strings.Contains(text, "气阻值更接近空气 3 轮") || !strings.Contains(text, "曲线形状更接近空气 1 轮") {
		t.Fatal(text)
	}
	t.Log(text)
}
