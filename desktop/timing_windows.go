//go:build windows && amd64

package main

import (
	"fmt"
	"inkcard.local/studio/internal/hp"
)

// Exploratory policy. Do not change a short answer or infer truth from a tag.
type Timing struct {
	Passed               int
	Cut                  int
	FirstPair            int
	Opposite             int
	Extended             int
	Extension            string
	Advice               string
	Explanation          string
	Conflict             bool
	AirPairs, ScentPairs int
}

func explain(cs []hp.Cycle, b Block) Timing {
	info := Timing{}
	last, chosen, decided := -1, -1, -1
	var votes [5]int
	for k := range votes {
		votes[k] = -1
	}
	for i, row := range b.Rows {
		t := elapsed(cs, i)
		if i >= 20 || t > 360000 {
			break
		}
		vote := -1
		if row.Eligible && row.Vote == labels[0] {
			vote = 0
		}
		if row.Eligible && row.Vote == labels[1] {
			vote = 1
		}
		if i < 5 && t <= 90000 {
			info.Cut++
			if row.Eligible {
				info.Passed++
			}
		}
		if row.Reset != "" {
			last = -1
		}
		votes[i%len(votes)] = vote
		if vote != -1 && vote == last {
			if vote == 0 {
				info.AirPairs++
			} else {
				info.ScentPairs++
			}
			if chosen == -1 {
				chosen = vote
				info.FirstPair = i + 1
			}
			if chosen != vote && info.Opposite == 0 {
				info.Opposite = i + 1
				info.Conflict = true
			}
			same := 0
			for _, u := range votes {
				if vote == u {
					same++
				}
			}
			if same >= 3 && decided == -1 {
				info.Extended = i + 1
				decided = vote
				info.Extension = fmt.Sprintf("%s · 第 %d 个有效周期，约 %s 秒", labels[vote], i+1, row.Elapsed)
			}
		}
		last = vote
	}
	if !b.OK {
		switch {
		case info.Cut == 0:
			info.Explanation = "首个有效周期已超过 90 秒估算窗口。请核对收据和起点。"
		case info.Passed < 2:
			info.Explanation = fmt.Sprintf("限时内仅 %d 轮达到门槛，不能构成两票。", info.Passed)
		default:
			info.Explanation = "达标票没有相邻同类配对。请检查下表中的断点、分数和清票。"
		}
	} else {
		info.Explanation = "已在原规则内获得相邻两票。"
	}
	if info.Extended == 0 {
		info.Extension = "没有足够支持"
		if len(cs) < 20 && elapsed(cs, len(cs)-1) < 360000 {
			info.Extension += "，文件未覆盖完整观察窗口"
		}
	}
	switch {
	case info.Conflict:
		info.Advice = fmt.Sprintf("出现相反证据。第 %d 轮和第 %d 轮结束的相邻票指向不同类别，建议复核实验。", info.FirstPair, info.Opposite)
	case b.OK && info.Extended == 0:
		info.Advice = "暂时只满足两票规则，尚未通过三票观察。"
	case !b.OK && info.Extended != 0:
		info.Advice = "只有延长观察才给出结果，不能计作卡片短测通过。"
	case !b.OK:
		info.Advice = "保留未知结果。先核实样本标签和加热历史。"
	default:
		info.Advice = "该段两种规则方向一致。判断是否正确仍需真实标签。"
	}
	return info
}
