# 山岚 InkCard

[**项目视频 · 1 分 53 秒**](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-1080p.mp4)　·　[**PCB1 固件 4.1.4**](downloads/)　·　[**ID62R 外壳 STEP / STL**](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-STEP-STL.zip)　·　[**网页管理台**](https://jasonbrom.github.io/BK7258-InkCard/)

[![石墨色与尼龙原色的 ID62R 外壳](docs/assets/intro/inkcard.jpg)](docs/enclosure.md)

上次做[气压计](https://oshwhub.com/xhcx/multi-function-barometer-based-o)，我用了一颗拆机的 BMP280。这次想在墨水屏上看空气质量，选了博世 BME690。它连气压也能读，BMP280 就省了。

山岚平时就放在床头。关了一夜窗，早上起来想知道屋里的空气从几点开始变，往里按一下侧面的拨轮，就能翻到过去 24 小时的曲线。 4.26 英寸的墨水屏，平时也拿来看书、放照片。

## 仓库索引

| 用途 | 文档 |
| --- | --- |
| 自己做一块 | [复刻笔记](docs/oshwhub.md) · [采购与直焊](docs/parts.md) · [PCB1 料表](docs/pcb1-bom.csv) · [外壳尺寸与装配](docs/enclosure.md) |
| 第一次开机 | [USB 固件](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-PCB1-4.1.4-USB.zip) · [网页烧录图解](docs/web-flasher.md) · [第一次使用](docs/start.md) · [校准](docs/iaq.md) |
| 连接和记录 | [安卓与 Windows](docs/clients.md) · [Home Assistant](docs/home-assistant.md) · [读 TF 卡日志](docs/trends.md) · [曲线查看器](https://jasonbrom.github.io/BK7258-InkCard/air-log.html) |
| 开发 | [编译与 OTA](docs/firmware.md) · [实板记录](docs/validation.md) · [通信协议](protocol/README.md) · [开发资料与相关仓库](docs/references.md) |

## 硬件

PCB1 用 BK7258 模组，板上有 BME690、QMI8658B、TF 卡座、麦克风和 NFC。屏幕是 EPD0426A02，竖放 480 × 800。ID62R 前后壳合起来 **73.2 × 125 × 8.5 mm**。

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/intro/assembly.jpg">
  <img src="docs/assets/hardware/id62r-assembly.gif" alt="ID62R 前框、墨水屏、主板、电池、NFC 线圈与后盖的装配顺序">
</picture>

## 为什么选 BME690

TF 卡座和麦克风之间的 U7 就是 BME690。一颗能读温度、湿度、气压和气体电阻，室内空气质量指数 IAQ 由博世 BSEC 在卡片上计算。IAQ 越低，空气质量越好。eCO₂ 和等效 TVOC 都是估算值。

刚通电，温湿度和气压先出来，空气质量有时还写着「待稳定」。第一次用，我会把卡片放在平时用的地方，打开「节能监测」，让它连续跑一小时左右，再看校准等级。 到 3/3 要多久，跟这段时间屋里空气的变化有关。开窗后大字跟得慢，可以先看「本次」。酒精、香水和油烟也会影响读数。[校准和摆放](docs/iaq.md)

## 拨轮怎么用

上下拨换页，按进去就是中键。短按确认，按约一秒松开退一级，按住约两秒回空气首页。[在线试拨轮](https://jasonbrom.github.io/BK7258-InkCard/wheel/)

![空气质量、我的相框、小智助手、电子书和控制中心](docs/assets/intro/pages.jpg)

不联网也能看最近一天的变化。想把几天的曲线放在一起看，先断电，插一张 FAT32 格式的 TF 卡，每隔 5 分钟就会往 `AIR2.CSV` 里存一笔。重启后屏上的曲线从头记，卡里的记录还在。 用电池过夜记录时选[节能监测](docs/power.md)。

- [相框](docs/frame.md)可以从安卓端临时投一张照片。要存相册或[电子书](docs/reader.md)，先装 TF 卡。
- 控制中心里有[海拔计](docs/altitude.md)、[电脑副屏](docs/pc-monitor.md)和[叠峰 1024](docs/games.md)。

## 第一次连接

从空气页向上拨一次，依次进「设置 → 连接设备」。在[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)或[客户端](docs/clients.md)选择 USB 或蓝牙。两端显示的六位数字一致，再按卡片中键确认。

### 小智助手

先用安卓手机[配好 2.4 GHz Wi-Fi](docs/clients.md#让卡片连上路由器)。回到空气页向下拨两次，按提示绑定。看到笑脸后，喊一声「小智小智」，等它开始听再说话。[按键唤醒和静音](docs/start.md#和小智说句话)

## Home Assistant

在 HA 里添加 InkCard，选 Wi-Fi。把 HA 地址和配对码通过 USB 写进卡片，再到卡片设置里打开「Wi-Fi 上报」。[下载集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip) · [按截图接入](docs/home-assistant.md)

![Home Assistant 中的 InkCard 设备和传感器](docs/assets/replica/ha-result.png)

## 自己动手改

- [固件](firmware/)里的[采样和记录](firmware/project/ap/badge_app.c)、[页面绘制](firmware/project/ap/ui.c)和[拨轮逻辑](firmware/project/ap/controller.c)分开写。查引脚看 [board_pins.h](firmware/project/ap/board_pins.h)。
- [安卓](android/) · [Windows](desktop/) · [网页](web/) · [HA 集成](custom_components/inkcard/) · [气味分类实验](docs/lab.md)

## 源码与许可

开发时用到了 [Beken SDK](https://github.com/bekencorp/bk_avdk_smp)、[Bosch SensorAPI](https://github.com/boschsensortec/BME690_SensorAPI)、[鱼鹰光电屏幕示例](https://github.com/osptek/display-epd-4.26inch-480x800)和[小智协议](https://github.com/78/xiaozhi-esp32/tree/main/docs)。[器件手册、依赖与其他参考](docs/references.md)

自写代码采用 [MIT](LICENSE) 许可。博世 BSEC、字体和其他组件各有许可，见[固件声明](firmware/THIRD_PARTY.txt)和[桌面端声明](desktop/THIRD_PARTY.txt)。

山岚用来观察日常空气变化，不能替代燃气报警器或独立 CO₂ 仪。
