# 用立创网页工具给 PCB1 做首次烧录

[下载 4.1.4 USB 首烧包](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-PCB1-4.1.4-USB.zip) · [打开立创 BK7258 网页工具](https://wiki.lckfb.com/storage/html/bk7258-web-flasher/) · [自行编译](firmware.md#1-取源码)

PCB1 的 USB-C 经 CH343P 接到 BK7258 的 UART0。桌面版 Edge 能载入项目镜像，文件识别和模拟写入范围已检查。**网页工具可作为首烧备选，串口握手、复位和实板写入回读仍待验证。**

## 1　先分清两个同名文件

解压首烧包，按用途选一个 `all-app.bin`。自己编译时，两个目录都在 `firmware/bin/` 下。

| 目录 | 用途 | 启动检查 |
| --- | --- | --- |
| `diagnostic/` | 查新焊的板，屏幕不刷新 | `DIAGNOSTIC`，双核、传感器、按键和 TF 卡 |
| `display/` | 屏幕装好后正常使用 | `DISPLAY`、`EPD=OK`、采样序号和实际刷屏 |

这两个文件都从物理地址 `0x0` 写入，一次选一个。不要叠加单核镜像，也不要选 ZIP、`app_pack.rbl` 或 `ota.json`。已装兼容显示版的卡片可以看[无线更新](firmware.md#3-以后通过蓝牙或局域网更新)。

## 2　接上数据线，旧板先备份

1. 对照[分区表](../firmware/project/partitions/bk7258/auto_partitions.csv)确认 PCB1，8 MiB Flash、16 MiB PSRAM。换过模组或分区不明，先别写。
2. 停止采集，关掉占用串口的管理台和终端。接 USB 数据线，打开主板电源。用桌面版 Edge 或 Chrome 打开工具，点「连接设备」，选新增的 CH343P 串口。
3. 旧板先到「读取 → 整片读取」备份，核对文件为 8 MiB，私下保存。备份失败先别继续。

## 3　点右上角的「+ 添加 BIN」

在「烧录 Flash」里点 **+ 添加 BIN**，别点「快速验证固件」。只勾选当前镜像，起始地址填 `0x0`。截图是之前用另一个版本载入时截的，**长度以这次选择的文件为准**。

![在烧录 Flash 页面添加一个 all-app.bin](assets/replica/flash-load.png)

## 4　写入后回读比对

先在 `all-app.bin` 所在目录用 PowerShell 查文件长度。

```powershell
'0x0' -f (Get-Item -LiteralPath '.\all-app.bin').Length
```

核对地址和长度后点「烧录」，保持供电稳定，按工具提示完成握手与校验。只写镜像范围，**不要整片擦除**。任务结束后打开「读取 → 按地址读取 → + 添加读取区域」，从 `0x0` 读回相同长度。保存为 `readback.bin`，放在原文件旁。

![按地址读取，起点为零，长度取自所选文件](assets/replica/flash-region.png)

运行 `fc.exe /b ".\all-app.bin" ".\readback.bin"` 比对两份文件。若有差异，保留备份和日志，核对版本、起点与长度后再处理。

## 5　打开串口日志再看屏幕

进入「串口日志」，设为 **115200，8N1**。读写任务完全退出后再复位。看 `INKCARD-BK7258`、版本号、运行模式和采样序号。诊断通过后，断开 USB 和电池，接好屏幕排线，再按上面的步骤换显示版。

![串口日志的波特率和打开日志按钮](assets/replica/flash-log.png)

## 这次核对到哪一步

载入 BIN 和离线模拟只能检查文件与分区。真正烧录成功，还要回读一致、启动日志正常，显示版拨轮换页能刷屏。没有端口先查数据线和 CH343P 驱动，握手超时再核对[模组复位电路](https://wiki.lckfb.com/zh-hans/bk7258md/bk7258-mod/hardware.html)和本板接法。

[第一次使用](start.md) · [实板记录](validation.md) · [接入 Home Assistant](home-assistant.md)
