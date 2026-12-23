# 电脑副屏 · InkMeter

卡片打开 **功能 → 电脑副屏**。左边看处理器，右边看显卡。内存条下方是磁盘读写和网络收发。网络旁的小图从左往右画出最近 30 次收发合计，自动缩放，最右一格是最新采样。点表示还没有样本，横线表示零流量，缺测留空。

<img src="assets/inkmeter.png" alt="电脑副屏固件示例，双表盘和网络流量趋势" width="360">

## 第一次用

使用 Windows 10/11 x64、支持 BLE 的蓝牙适配器和 4.0.14 或更新的卡片固件。解压后把 `InkBle.exe` 和 `InkMeter.exe` 放在同一目录。退出其他占用卡片蓝牙的程序。无需打开主客户端、网页或 Wi-Fi。

1. 已经用山岚桌面端授权过这台电脑，可以跳到下一步。首次配对请在卡片进入「设置 → 设备管理」，在程序目录打开 PowerShell，运行 `.\InkMeter.exe --pair`。核对屏幕上的配对码，短按中键。程序会记住获得的授权槽位。
2. 卡片进入「功能 → 电脑副屏」。如果开着临时直连，先退出。双击 `InkMeter.exe`，或在 PowerShell 运行 `.\InkMeter.exe`。程序首先检查固件版本和当前页面，随后每 2 秒采样。
3. 短按中键回功能菜单，或在电脑上按 Ctrl+C。换页后卡片拒收后续样本，连接断开时电脑程序结束。电脑停止发送后，卡片约 9.5 秒清除读数，再加一次屏幕刷新时间。重连时重新启动程序。

授权过多台电脑时，用 `.\InkMeter.exe --slot 1` 指定正确的槽位，取值 0 至 3。没有桌面配对身份时，持有原开发控制器的用户可以使用槽位 4。只支持一次连接一台卡片。不会自动切换设备、覆盖授权或接受配对申请。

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

沿用已配对的设备管理连接。电脑端只经 BLE 发送。D0 确认页号 7、视图 42，D15 使用 192 字节定长管理帧，小端序。请求不包含主机名、进程、文件名或地址，卡片不会把电脑指标存到 TF 卡。退出页面时丢弃内存中的读数和趋势。

| 偏移 | 内容 |
| --- | --- |
| 0–3 | `44 0F 01 00`，十六进制 |
| 4–7 | uint32 序号，成功应答原样返回 |
| 8–19 | 6 个 uint16，依次是 CPU、内存、GPU、CPU 温度、GPU 温度、磁盘活动时间，单位 0.1% 或 0.1 °C |
| 20–43 | 6 个 uint32，依次是已用、总内存（MiB），磁盘读、写和网络收、发（KiB/s） |
| 44–47 | ASCII `PC01`，其后置零 |

各字段的全 1 值表示缺测。必须有合法的处理器、内存读数。首个会话占用当前页，其他槽位需等待过期或重新进入。固件拒收相隔不足 1.2 秒的样本。屏幕用标准差分刷新，未开启实验波形。

完整构建运行 `desktop/build.ps1`。只编译副屏时在 `desktop` 目录执行以下命令。

```powershell
./bluetooth/build.ps1
go test ./cmd/inkmeter
go build -trimpath -ldflags '-s -w' -o out/InkMeter.exe ./cmd/inkmeter
./out/InkMeter.exe --preview --count 3
```
