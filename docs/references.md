# 开发资料与相关仓库

复刻一块 PCB1，先拿[元器件清单](pcb1-bom.csv)和[装配说明](parts.md)，再选[编译好的固件](../downloads/)或[自己编译](firmware.md)。只想改翻页或相框效果，可以直接跳到[显示和阅读参考](#显示和阅读参考)。

## 主板和固件

| 开发时要查什么 | 手册或仓库 | 这块板用到的部分 |
| --- | --- | --- |
| BK7258 模组 | 立创 [硬件设计指南](https://wiki.lckfb.com/zh-hans/bk7258md/bk7258-mod/hardware.html) · [引脚表](https://wiki.lckfb.com/zh-hans/bk7258md/bk7258-mod/pinout.html) | 画板时核对电源和复用引脚。PCB1 实际分配见 [board_pins.h](../firmware/project/ap/board_pins.h) |
| 交叉编译和烧录 | [Beken bk_avdk_smp](https://github.com/bekencorp/bk_avdk_smp) · [立创网页烧录工具](https://wiki.lckfb.com/storage/html/bk7258-web-flasher/) | [build.sh](../firmware/build.sh) 固定 SDK 提交 `c3b560f3`。编译完成再用 [网页首烧图解](web-flasher.md) 核对整包 |
| 环境传感器 | [BME690 数据手册](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf) · [装配指南](https://www.bosch-sensortec.com/media/boschsensortec/downloads/handling_soldering_mounting_instructions/bst-bme690-hs000.pdf#page=6) · [Bosch SensorAPI](https://github.com/boschsensortec/BME690_SensorAPI) | 手册查引脚和气阻，装配指南查气道与热隔离。驱动在 [vendor](../firmware/project/ap/vendor/) |
| IAQ 和气味实验 | [博世 BSEC 软件包](https://www.bosch-sensortec.com/en/software-tools/software/bme688-and-bme690-software/) · [AI-Studio 咖啡实验](https://www.bosch-sensortec.com/software/bme/docs/overview/getting-started.html) | 日常 IAQ 用 Sel_IAQ 3.3.0.1。另行下载同版授权包。气味分类走[单独的采集和验证流程](lab.md) |
| 墨水屏 | [EPD0426A02](https://admin.osptek.com/uploads/EPD_0426_A02_f14fa2c9ce.pdf) · [SSD1677](https://files.waveshare.com/upload/2/2a/SSD1677_1.0.pdf) · [鱼鹰光电示例](https://github.com/osptek/display-epd-4.26inch-480x800) | 屏幕排线、寄存器和四灰波形。项目[四灰表](../firmware/project/ap/osp_gray.inc)保留原数据出处 |
| 喇叭和接插件 | [PAM8302A 引脚](https://www.diodes.com/datasheet/download/PAM8302A.pdf#page=2) · [U12 板端座](https://jlcpcb.com/partdetail/XUNPU-WAFER_SH1_02PWB/C3029341) | 核对功放差分输出与 1.0 mm 间距。下单先看 [U12 直焊图](parts.md#喇叭线焊在哪儿) |

校准条件见博世授权包里的 `BSEC Integration Guide`，版本号 `BST-BME-Integration-Guide-AN011-3301-00`。第 10 页脚注 1 讲建立参照需要的环境，`release_bin/Sel_IAQ/inc/bsec_datatypes.h` 里的 `bsec_output_t.accuracy` 解释 0～3 级。[数据手册表 2](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf#page=8)讲气阻响应，[第 17 页](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf#page=17)讲历史基线。[首次校准和摆放](iaq.md)里有样机记录的链接。

[博世 BME688 与 AI-Studio 实验视频（B 站转载）](https://www.bilibili.com/video/BV1cMySYoEiN)可以参考样本分组和气味标记。PCB1 用 BME690，采集参数要按本项目核对。

## 联网、音频和客户端

| 功能 | 项目与资料 | 如何使用 |
| --- | --- | --- |
| 小智语音 | [78/xiaozhi-esp32 协议文档](https://github.com/78/xiaozhi-esp32/tree/main/docs) · [minimp3](https://github.com/lieff/minimp3) | 参照公开协议在 BK7258 上实现会话。MP3 播放用 minimp3 |
| Home Assistant | [山岚自定义集成](../custom_components/inkcard/) · [HA Core 的 BTHome 集成](https://github.com/home-assistant/core/tree/dev/homeassistant/components/bthome) | Wi-Fi 上报走山岚集成。BTHome 用来核对蓝牙广播的互通性，两条路径分开看 |
| Windows 客户端 | [MyGo](https://github.com/egoist/mygo) · [桌面端 go.mod](../desktop/go.mod) | 用 MyGo 和 WebView2 做桌面端，依赖版本按项目锁定 |
| 读卡和解码 | [FatFs](https://elm-chan.org/fsw/ff/) · [zlib](https://www.zlib.net/) · [TJpgDec](https://elm-chan.org/fsw/tjpgd/) | 使用 SDK 中的组件，分别处理文件系统、解压和 JPEG 解码 |
| 字体与版式 | [MiSans](https://hyperos.mi.com/font/zh/faq/) · [界面设计参考](https://icaruszezen.github.io/endfield-ui/design/) | 字库生成与卡片版面设计，许可和来源见[组件说明](../firmware/THIRD_PARTY.txt) |

日常接入看 [HA 图解](home-assistant.md)。需要自己写客户端，先对照[山岚通信协议](../protocol/README.md)，再看[安卓和桌面端的构建条件](clients.md)。[实板记录](validation.md)里分别记了哪些做过设备验证、哪些只做了主机测试。

## 显示和阅读参考

下面这些项目用来对照思路、寄存器和实现细节。编译山岚时无需逐个下载。

| 想改哪一处 | 对照过的实现 | 对应笔记 |
| --- | --- | --- |
| 局刷和灰阶 | [Waveshare e-Paper](https://github.com/waveshareteam/e-Paper) · [Adafruit EPD](https://github.com/adafruit/Adafruit_EPD) · [GxEPD2](https://github.com/ZinggJM/GxEPD2) · [epepd](https://github.com/jrymk/epepd) | [SSD1677 时序、局刷与灰阶](display.md) |
| 照片转黑白 | [OpenDisplay](https://github.com/OpenDisplay/epaper-dithering) · [eink-dither](https://github.com/msamsonoff/eink-dither) | [网点和照片预处理](frame.md) |
| 长书与封面缓存 | [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) · [Papyrix Reader](https://github.com/maelremrem/papyrix-reader) · [KOReader](https://github.com/koreader/koreader) | [分章读取和书架缓存](reader.md) |
| 屏内画面同步 | [OnePage](https://github.com/MoveCall/onepage-reader-sdk-arduino) · [crosspoint-onepage](https://github.com/MoveCall/crosspoint-onepage) | [翻页时屏幕做了什么](reader.md#翻页时屏幕做了什么) |

[原来的地奇星气压计](https://oshwhub.com/xhcx/multi-function-barometer-based-o)用 BMP280 做气压和海拔。山岚把这部分交给 BME690，换板时用的是另一套接线和固件。

## 许可和版本

[项目自写软件](../LICENSE)采用 MIT 许可。博世 SensorAPI 与 BSEC 分别授权，后者需要另行取得。鱼鹰四灰数据按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 标注来源，具体版本、波形数据调整和其他组件授权见[固件第三方声明](../firmware/THIRD_PARTY.txt)、[许可证目录](../firmware/licenses/)和[桌面端声明](../desktop/THIRD_PARTY.txt)。

[回到仓库首页](../README.md) · [从头复刻](oshwhub.md) · [第一次开机](start.md)
