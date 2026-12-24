package device

import "fmt"

// SupportsConditioning is shared by the live and TF diagnostic readers.
// Older layouts have different offsets. Reject untested versions here.
func SupportsConditioning(version string) bool {
	switch version {
	case "3.0.13", "4.0.0", "4.0.1", "4.0.2", "4.0.3", "4.0.4", "4.0.5", "4.0.6", "4.0.7", "4.0.8", "4.0.9", "4.0.10", "4.0.11", "4.0.12", "4.0.13", "4.0.14", "4.0.15", "4.0.16", "4.0.17", "4.0.18":
		return true
	}
	return false
}

// Op 8 reports the latest inference independently of the last TF transaction.
// An interrupted transfer must never turn a RAM or ROM result into a TF receipt.
func (z *Extension) readDiagnostics(f Frame) {
	z.ScanState = int(f[60])
	if SupportsConditioning(z.Version) {
		z.Gate = int(f[136])
		z.Attempts = int(f[137])
		z.Conditioned = f[138] == 1
		if (z.ScanState == 3 || z.ScanState == 4) && f[75] == 3 {
			z.SlotNote = "TF 模型两次读取或校验失败，本次已停止。请检查卡和模型文件。"
		}
	}
	id := le.Uint32(f[44:])
	if f[61] == 0 && f[63] >= 2 && f[63] <= 4 && id != 0 && (z.ScanState == 1 || z.ScanState == 2 || z.ScanState == 8 || z.ScanState == 9) {
		switch {
		case f[74] == 1 && f[43] == 0 && f[75] == 0:
			z.Origin = "TF 卡"
		case f[74] == 2 && f[43] == 0 && f[62] == 0 && f[75] >= 1 && f[75] <= 5:
			z.Origin = "固件内置"
			z.SourceNote = []string{"", "未检测到 TF 卡", "TF 上没有可选模型文件", "未能完整读取或校验 TF 模型", "此前写卡失败，保留的旧模型已跳过", "TF 模型与当前配置不匹配"}[f[75]]
		case f[74] == 3 && f[43] == 1 && f[75] == 0:
			z.Origin = "内存试用"
			z.SourceNote = "仅本次有效，设备重启后清除"
		}
		if z.Origin != "" {
			z.LoadedID = fmt.Sprintf("%08X", id)
			good, bad := le.Uint16(f[56:]), le.Uint16(f[58:])
			z.ScanSummary = fmt.Sprintf("完整 %d 轮，排除 %d 轮", good, bad)
			if heat := le.Uint16(f[66:]); heat > 0 && heat <= bad {
				z.ScanSummary += fmt.Sprintf("（加热不稳 %d 轮）", heat)
			}
			air, aroma := int(le.Uint16(f[48:])), int(le.Uint16(f[50:]))
			if (id == 0xE36D2E1A || id == 0x3542FB99) && f[62] == 0 && f[63] == 2 && good > 0 && air <= 1000 && aroma <= 1000 && air+aroma >= 995 && air+aroma <= 1005 && z.ScanState == 2 {
				z.ScanSummary += fmt.Sprintf("。末轮得分为空气 %.3f、香薰 %.3f。分数不代表准确率。", float64(air)/1000, float64(aroma)/1000)
			} else if z.ScanState == 9 {
				z.ScanSummary += "。有效结果未能连续两轮确认同一类。"
			} else if z.ScanState == 8 {
				z.ScanSummary += "。扫描结束前没有取得足够的完整轮次。"
			}

		}
	}
	if z.State != 5 || f[42] != 6 || z.Total == 0 || z.Got != z.Total {
		return
	}
	n, unit, total := uint64(le.Uint32(f[80:])), uint64(le.Uint32(f[88:])), uint64(le.Uint32(f[84:]))
	switch {
	case f[40] == 18 && f[79] >= 1 && f[79] <= 3 && unit >= 512 && unit <= 524288 && unit&(unit-1) == 0 && total > 0 && n <= total && n*unit < uint64(z.Total) && le.Uint16(f[76:]) == 0:
		z.SlotNote = fmt.Sprintf("上次写入未完成。TF 挂载卷可用 %d B，至少需要 %d B。原文件已保留，建议先备份并检查分区。", n*unit, ((uint64(z.Total)+unit-1)/unit)*unit)
	case f[40] == 17:
		z.SlotNote = "上次写入未完成。无法核实 TF 可用空间，未创建模型文件。"
	case f[40] == 6 && f[41] == 255:
		z.SlotNote = fmt.Sprintf("上次写入未完成。TF 只写入 %d / %d B，请先核实可用空间。", le.Uint16(f[76:]), z.Total)
	}
}
