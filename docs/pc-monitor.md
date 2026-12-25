# 电脑副屏 · InkMeter

卡片打开 **功能 → 电脑副屏**。左边看处理器，右边看显卡。内存条下方是磁盘读写和网络收发。网络旁的小图从左往右画出最近 30 次收发合计，自动缩放，最右一格是最新采样。点表示还没有样本，横线表示零流量，缺测留空。

<img src="assets/inkmeter.png" alt="电脑副屏固件示例，双表盘和网络流量趋势" width="360">

## 第一次用

Windows 10 或 11 x64 需要支持 BLE 的蓝牙适配器。解压后让 `InkBle.exe` 和 `InkMeter.exe` 留在同一目录。以下步骤按固件 4.1.0 编写。

1. **配对一次。** 用 Windows 客户端连过这张卡片就可以跳过。在卡片上打开「设置 → 连接设备」，在解压目录运行 `.\InkMeter.exe --pair`。核对两端的六位数，短按卡片中键。
2. **开副屏。** 断开占用蓝牙的客户端，卡片打开「功能 → 电脑副屏」。双击 `InkMeter.exe`。程序会检查当前页，随后每 2 秒发一组数值。
3. **结束。** 短按中键回菜单，或在电脑上按 Ctrl+C。停发约 9.5 秒后，下次刷新会清掉过期读数。重新使用时再启动一次程序。

InkMeter 和 Windows 管理台共用本机配对记录。一次只连一张卡片。卡片忘记所有配对设备后，需要重新配对。

| 命令参数 | 用途 |
| --- | --- |
| `--preview --count 5` | 只在控制台显示 5 次读数，不用蓝牙 |
| `--lite` | 跳过 NVIDIA 管理库，改用系统 GPU 计数器，节约常驻内存 |
| `--interval 4s` | 降低更新频率，可选 2 至 5 秒 |
| `--lhm` | 读取已在本机运行的 LibreHardwareMonitor 温度，可和其他选项组合 |

## 数值怎么看

- CPU 用 Windows 系统时间差计算，内存用已用物理内存除以总物理内存。磁盘用全体物理盘的读取、写入和空闲时间计数器。活动时间不表示剩余容量。
- 显卡优先读取 [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) 第 0 块卡。没有可用 NVML 或启用精简模式时，按 GPU 实例、物理编号和引擎汇总各进程负载，再取最忙引擎。两种统计口径可能不同，参见 [Microsoft 对 GPU 利用率的说明](https://devblogs.microsoft.com/directx/gpus-in-the-task-manager/)。
- 缺少温度时显示 `--`。已使用 LibreHardwareMonitor 的电脑可以加 `--lhm`，程序只读本机回环地址 8085 端口的 `/data.json`。识别 CPU Package、Tctl/Tdie 等摄氏温度，显卡温度优先来自 NVML。仅在已经配置好本机访问时使用，无需对外开放端口。多颗同名传感器取最高值。
- 网络合计可用接口，虚拟网卡或隧道可能重复计入。界面上的读写和上下行均按每秒字节数换算，1 MiB/s 等于 1024 KiB/s。容量和速度的进制相同。
- [Windows 性能计数器](https://learn.microsoft.com/en-us/windows/win32/api/pdh/nf-pdh-pdhgetformattedcounterarrayw) 不可用时对应项留空。首帧先等一秒形成差分。卡片忙时丢掉该帧。相同读数只维持在线状态，趋势随下次画面变化一起更新。

## 协议与构建

数据只走已配对的蓝牙连接。D0 确认页号 7、视图 42，D15 使用 192 字节定长管理帧，小端序。请求不包含主机名、进程、文件名或地址，卡片不会把电脑指标存到 TF 卡。退出页面时丢弃内存中的读数和趋势。

| 偏移 | 内容 |
| --- | --- |
| 0–3 | `44 0F 01 00`，十六进制 |
| 4–7 | uint32 序号，成功应答原样返回 |
| 8–19 | 6 个 uint16，依次是 CPU、内存、GPU、CPU 温度、GPU 温度、磁盘活动时间，单位 0.1% 或 0.1 °C |
| 20–43 | 6 个 uint32，依次是已用、总内存（MiB），磁盘读、写和网络收、发（KiB/s） |
| 44–47 | ASCII `PC01`，其后置零 |

各字段的全 1 值表示缺测。必须有合法的处理器、内存读数。首个会话占用当前页，其他电脑需要等会话结束或重新进入副屏。固件拒收相隔不足 1.2 秒的样本。屏幕用标准差分刷新，未开启实验波形。

完整构建运行 `desktop/build.ps1`。只编译副屏时在 `desktop` 目录执行以下命令。

```powershell
./bluetooth/build.ps1
go test ./cmd/inkmeter
go build -trimpath -ldflags '-s -w' -o out/InkMeter.exe ./cmd/inkmeter
./out/InkMeter.exe --preview --count 3
```
