<div align="center">

# 山岚 · BK7258 InkCard

**一张能记录空气变化的墨水屏卡片**

BK7258 · BME690 · 4.26 英寸墨水屏

[![Pages](https://github.com/jasonBrom/BK7258-InkCard/actions/workflows/pages.yml/badge.svg)](https://github.com/jasonBrom/BK7258-InkCard/actions/workflows/pages.yml)
[![固件](https://img.shields.io/badge/固件-4.1.4-25282d)](docs/firmware.md)
[![License](https://img.shields.io/badge/License-MIT-e3c500)](LICENSE)

[硬件](#硬件) · [编译烧录](docs/firmware.md) · [第一次使用](docs/start.md) · [在线体验](https://jasonbrom.github.io/BK7258-InkCard/) · [气味训练](docs/lab.md) · [博世采集教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)

<img src="docs/assets/inkcard-id62r.jpg" width="100%" alt="山岚 ID62R 尼龙外壳渲染。石墨色相框、原色空气首页和带 NFC 标记的背壳">

<sub>ID62R 外壳 · 石墨色与尼龙原色 · 三维渲染</sub>

</div>

试着让卡片分辨空气和香薰时，我碰到过一件事。电脑上验证准确率有 99.91%，过一会儿把同一款香薰放回去，卡片却报了空气。翻开记录才发现，上千行数据其实只来自几次摆放。

后来我把采集搬到了卡片上。选好加热曲线，拿着它换个地方再测，回来能按批次找出那天的气阻、温湿度和时间。平时就放在桌上看空气变化，拨一下侧面的拨轮，换张相片。

## 硬件

![从左到右为 ID62R 前壳、墨水屏、PCB1 主板与电池、带 NFC 线圈的后壳](docs/assets/inkcard-parts.jpg)

从左到右是前壳、屏幕、主板和电池、后壳。图里露出元件的这一面朝向后盖。右边那一圈铜线是 NFC 天线。

| 部件 | 这版用料 |
| --- | --- |
| 主控 | LC-OPEN-BK7258-MOD，8 MiB Flash，16 MiB PSRAM |
| 屏幕 | EPD0426A02，SSD1677，竖屏 480 × 800 |
| 传感器 | BME690 测温湿度、气压和气体电阻，QMI8658B 采集运动数据 |
| 操作和存储 | 三向拨轮、TF 卡、FM11NT082C 动态 NFC 标签 |
| 结构 | ID62R 前后壳，合起来约 73.2 × 125 × 8.5 mm。配图按 PA12 尼龙渲染 |

准备复刻，先看[主板元件位置和装配顺序](docs/oshwhub.md#主板和外壳)。合盖前核对屏幕排线下的净空，再试 USB、拨轮和 TF 卡。[引脚表](firmware/project/ap/board_pins.h) · [外壳与模型](docs/enclosure.md) · [编译和烧录](docs/firmware.md)

## 卡片怎么用

![从开机标志到空气首页、控制中心和功能菜单](docs/assets/navigation.png)

- **看读数**　短按中键看趋势。海拔跟着气压变化，可以用[已知海拔校准](docs/altitude.md)。
- **翻页**　上下拨切换相框、小智、电子书和控制中心。把无加密的 EPUB、MOBI 或 AZW3 放进 TF 卡的 `BOOKS` 目录，卡片直接读原书。
- **玩一局**　[叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html) 可以直接在浏览器里玩。要用侧边拨轮，把[游戏文件](examples/summit/G01.IGP)放进 TF 卡根目录，再进「功能 → 游戏」。
- **改设置**　在空气页长按中键约一秒再松开。显示设置管刷新、静置清屏和图片，按键设置管方向和长按时长。改完即存。

[第一次开机](docs/start.md) · [相框](docs/frame.md) · [电子书](docs/reader.md) · [显示设置](docs/display.md) · [电池与续航](docs/power.md)

## 连接与管理

卡片打开「设置 → 连接设备」。电脑可以搜索蓝牙或插 USB。安卓手机写好[碰一碰入口](docs/start.md#连上第一台设备)后，靠近背面就能进入蓝牙连接。还没有卡片，可以先用[网页模拟器](https://jasonbrom.github.io/BK7258-InkCard/)转动外壳、[试读样书](https://jasonbrom.github.io/BK7258-InkCard/#reader)。

![山岚管理台的模拟读数、趋势曲线和可旋转的 ID62R 预览](docs/assets/console.png)

| 平台 | 连接 | 适合做什么 |
| --- | --- | --- |
| [Windows x64](docs/clients.md#windows) | 蓝牙、USB、局域网 | 训练、验证、升级，或单独运行 [InkMeter 电脑副屏](docs/pc-monitor.md) |
| [Android](docs/clients.md#原生-android) | 蓝牙、USB Host、局域网，NFC 引导 | 拍照投屏、写标签、带着卡片外出采样 |
| [网页](docs/clients.md#浏览器和-github-pages) | Web Bluetooth、Web Serial | 免安装预览和管理，连接能力取决于浏览器 |
| [Home Assistant](docs/home-assistant.md) | Wi-Fi 上报 | 记录家里的环境变化，[下载集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip) |

## 让卡片认一碟咖啡豆

第一次不妨只采 **5 轮**。在气体实验室选 HP-354，每轮有 10 个加热步骤。下载这一批，能看到 50 行完整记录，再把任务改成半小时。

![气味实验室中的五轮试采设置，界面使用模拟数据](docs/assets/guide/gas-five.png)

先测空碟，再放咖啡豆。换一天，用另一份没参与训练的豆子和一批新的背景空气检查结果。这个步骤最能看出卡片换了环境还能不能认得。

[山岚图文教程](docs/lab.md)包括 TF 采集、本机训练、BME AI-Studio 导入、验证和写卡。对照博世开发板可看[官方咖啡实验](https://www.bosch-sensortec.com/software/bme/docs/overview/getting-started.html)和[数据录制](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)。山岚只用一颗 BME690。

> [!NOTE]
> IAQ 是空气质量指数。eCO₂、等效 TVOC 是算法估算值。气味分类只适用于验证过的样品和条件，不能代替危险气体报警器。

## 继续开发

[固件](firmware) · [Windows](desktop) · [Android](android) · [网页](web) · [设备协议](protocol) · [游戏模块与示例](docs/games.md) · [实测记录](docs/validation.md)

## 许可

自写代码采用 [MIT](LICENSE)。Beken SDK、Bosch BSEC 和训练工具请按各自许可获取。字体和其他第三方组件见[固件声明](firmware/THIRD_PARTY.txt)与[桌面端声明](desktop/THIRD_PARTY.txt)。仓库不附个人采集记录、配对资料或私人模型。
