# 电脑副屏 · InkMeter

把卡片立在显示器旁边，打开「功能 → 电脑副屏」。左边是处理器，右边是显卡。两个表盘下面依次是内存、磁盘读写和网络收发。

网络旁边那排小格子记录最近 30 次收发合计，最右边的一格最新。按默认两秒一次，连续收到三十笔，正好能看约一分钟的变化。点表示还没收满，横线表示收到了但流量是零，留白表示这一笔缺测。图会自己缩放，比较速度时看旁边的数值。

<img src="assets/inkmeter.png" alt="电脑副屏固件示例，双表盘和网络流量趋势" width="360">

## 第一次用

电脑用 Windows 10 或 11 x64，需要低功耗蓝牙。解压 Windows 客户端或独立副屏包，找到放在一起的 `InkBle.exe` 和 `InkMeter.exe`。拿到的是源码，按[下文](#协议与构建)编译，这两个文件会出现在 `desktop/out`。

在两个程序所在的文件夹里打开 PowerShell，先看看电脑能读出哪几项。

```powershell
.\InkMeter.exe --preview --count 5
```

这条命令会在电脑上显示 5 次读数，全程不用蓝牙。先看看 CPU 和内存有没有值，再连卡片。下面用的是 4.1 系列的菜单。

1. **先配对。** 这台电脑的 Windows 管理台已经配过这张卡，直接看第二步。没配过，在卡片打开「设置 → 连接设备」，运行 `.\InkMeter.exe --pair`。核对两边的六位数字，相同才短按卡片中键。
2. **开副屏。** 断开正在占用卡片蓝牙的客户端，卡片进「功能 → 电脑副屏」，再双击 `InkMeter.exe`。程序会先检查当前页面，默认每 2 秒发一组读数。
3. **收起来。** 短按卡片中键回菜单，或在电脑上按 Ctrl+C。卡片停在这页、电脑停发超过约 9.5 秒，下一次刷新会清掉过期读数。下回用再打开程序。

一次连一张卡。InkMeter 和 Windows 管理台共用本机配对记录，卡片上选过「忘记所有配对设备」，记得重新配对。

## 想慢一点，或者少占点内存

```powershell
.\InkMeter.exe --lite --interval 4s
```

在电脑上运行这一条，改用系统显卡计数器，四秒发一次。想恢复默认设置，退出后双击原来的程序就行。

| 命令参数 | 用途 |
| --- | --- |
| `--preview --count 5` | 只在控制台显示 5 次读数，不用蓝牙 |
| `--lite` | 跳过 NVIDIA 管理库，改用系统 GPU 计数器，节约常驻内存 |
| `--interval 4s` | 降低更新频率，可选 2 至 5 秒 |
| `--lhm` | 读取已在本机运行的 LibreHardwareMonitor 温度，可和其他选项组合 |

## 数值怎么看

**温度为什么是两条横杠？** Windows 给出的利用率和硬件温度来自不同的地方。先在电脑上看 `--preview` 的结果。如果这一项在电脑上就没有，重新配对也不会多出来。

- CPU 看 Windows 两次系统时间的差值，内存看已用物理内存占比。磁盘合计所有物理盘的读、写和空闲时间。磁盘活动 100% 表示这段时间一直忙，剩余多少空间要另看。
- 显卡优先读取 [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) 第 0 块卡。没有可用 NVML 或启用精简模式时，按 GPU 实例、物理编号和引擎汇总各进程负载，再取最忙引擎。两种统计口径可能不同，参见 [Microsoft 对 GPU 利用率的说明](https://devblogs.microsoft.com/directx/gpus-in-the-task-manager/)。
- 读不到温度，显示 `--`。电脑已经在用 LibreHardwareMonitor 并允许本机访问时，加上 `--lhm`。程序只读本机回环地址的 8085 端口、`/data.json` 路径，识别 CPU Package、Tctl/Tdie 等摄氏温度。同名传感器取最高值，显卡温度优先用 NVML。无需向外开放端口。
- 网络合计可用接口，虚拟网卡或隧道可能重复计入。磁盘读写和网络上下行按每秒字节数显示，1 MiB/s 等于 1024 KiB/s。
- [Windows 性能计数器](https://learn.microsoft.com/en-us/windows/win32/api/pdh/nf-pdh-pdhgetformattedcounterarrayw) 不可用时对应项留空。首帧先等一秒形成差分。卡片忙时丢掉该帧。相同读数只维持在线状态，趋势随下次画面变化一起更新。

## 协议与构建

数据走已经配对的蓝牙连接。D0 先确认页号 7、视图 42。D15 用 192 字节的定长管理帧，按小端序排列。发过去的包里没有主机名、进程、文件名和地址。卡片只在内存里留这段趋势，退出页面就丢弃，也不写 TF 卡。

| 偏移 | 内容 |
| --- | --- |
| 0–3 | `44 0F 01 00`，十六进制 |
| 4–7 | uint32 序号，成功应答原样返回 |
| 8–19 | 6 个 uint16，依次是 CPU、内存、GPU、CPU 温度、GPU 温度、磁盘活动时间，单位 0.1% 或 0.1 °C |
| 20–43 | 6 个 uint32，依次是已用、总内存（MiB），磁盘读、写和网络收、发（KiB/s） |
| 44–47 | ASCII `PC01`，其后置零 |

字段的每一位都为 1 表示缺测。CPU 和内存两项必须有效。最先连上的电脑占用这一页，想换一台，先结束会话或退出副屏再进来。固件拒收相隔不足 1.2 秒的样本。屏幕使用标准差分刷新，实验波形保持关闭。

要编译整个 Windows 客户端，看[构建环境和命令](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md#windows)。只编译副屏，就在 `desktop` 目录执行下面几行。最后一行只预览 3 笔，方便检查新编出来的程序。

```powershell
./bluetooth/build.ps1
go test ./cmd/inkmeter
go build -trimpath -ldflags '-s -w' -o out/InkMeter.exe ./cmd/inkmeter
./out/InkMeter.exe --preview --count 3
```
