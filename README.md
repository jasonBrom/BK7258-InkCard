[![山岚 InkCard 墨水屏环境卡片，BK7258 与 BME690，石墨色和尼龙原色 ID62R 外壳渲染](docs/assets/intro/inkcard.jpg)](https://jasonbrom.github.io/BK7258-InkCard/)

<div align="center">

[**在线体验**](https://jasonbrom.github.io/BK7258-InkCard/)　·　[硬件](#硬件)　·　[编译烧录](docs/firmware.md)　·　[第一次使用](docs/start.md)　·　[气味实验](#让卡片认一碟咖啡豆)　·　[博世采集教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)

</div>

**山岚 InkCard** 是一张放在桌上看空气变化的墨水屏卡片。按一下侧面的拨轮，看过去几小时的曲线。向下拨一下，换成相框。

有一次，我拿香薰做气味识别。电脑上的验证准确率有 99.91%。换个时间把同一款香薰摆回去，卡片却有几次认成了普通空气。翻出记录一看，上千行数据，其实只摆过几次样品。

后来，我给卡片加了独立采集。换个房间，带上它就能再录一批，温湿度、气体电阻和时间都记在 TF 卡里。现在训练前，我会把一整份样品留到最后，再考一次。

## 硬件

![ID62R 装配示意，从左到右为前壳、4.26 英寸墨水屏、主板与电池、带 NFC 天线的后壳](docs/assets/intro/assembly.jpg)

屏幕后面放着主板和电池，一上一下。后盖上的铜线圈是 NFC 天线。装配图按 **PCB1 和 ID62R** 绘制，外壳渲染模拟 PA12 尼龙表面。

| 部件 | 这版用料 |
| --- | --- |
| 主控 | LC-OPEN-BK7258-MOD，8 MiB Flash，16 MiB PSRAM |
| 显示 | 4.26 英寸 EPD0426A02，SSD1677，竖屏 480 × 800 |
| 传感器 | BME690 测温湿度、气压和气体电阻，QMI8658B 采集六轴运动数据 |
| 操作与存储 | 三向拨轮、TF 卡、FM11NT082C 动态 NFC 标签 |
| 外壳 | ID62R，合盖后约 73.2 × 125 × 8.5 mm |

<details>
<summary><strong>准备复刻？展开看主板元件和排线位置</strong></summary>

![PCB1 元件面，标出屏幕排线座、主控、拨轮、麦克风、BME690 和 TF 卡座](docs/assets/intro/board.jpg)

从后面看，USB 和拨轮在左侧，卡座在右侧。U7 紧挨麦克风，合盖前要给进气口和拾音孔都留出空间。屏幕排线折回后会盖住 H1，C40 的高度也会影响装配。先核对板号和选装表。

[看装配顺序与上电检查](docs/oshwhub.md#主板和外壳) · [引脚定义](firmware/project/ap/board_pins.h) · [外壳模型说明](docs/enclosure.md) · [编译和烧录](docs/firmware.md)

</details>

## 卡片怎么用

![五个固件页面，依次是空气质量、相框、小智助手、电子书和控制中心](docs/assets/intro/pages.jpg)

在空气页，**短按**看[趋势](docs/trends.md)，**上下拨**换页，**按住约一秒松开**进控制中心。按住中键约两秒回到空气页。

- **换一张照片**　用安卓手机发图。没插 TF 卡也能[临时投屏](docs/frame.md)，重启后清除。
- **问小智**　连上 Wi-Fi，在小智页说「小智小智」，等屏幕显示「正在听」再提问。安静的场合可以用[按键唤醒](docs/start.md#和小智说句话)。
- **接着读书**　把[样书《雾线以北》](examples/reader/lighthouse.epub)放进 TF 卡的 `BOOKS` 目录。卡片能直接读无加密的 EPUB、MOBI 和 AZW3，也能[调整字号、行距和页边距](docs/reader.md)。
- **玩一局**　[浏览器试玩叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html)。在卡片上玩，需要 4.1.4 或更新的显示固件，管理端也得支持 IGP2。[下载游戏文件](https://raw.githubusercontent.com/jasonBrom/BK7258-InkCard/main/examples/summit/G01.IGP) · [安装与拨轮操作](docs/games.md)

[显示与清屏](docs/display.md) · [海拔校准](docs/altitude.md) · [电池与续航](docs/power.md) · [按键与连接](docs/start.md)

## 连接与管理

![样机实拍，左图手机和卡片同时显示 IAQ 177，右图在卡片上用拨轮玩叠峰 1024](docs/assets/intro/hands.jpg)

打开「设置 → 连接设备」，在手机或电脑上搜索 **InkCard**，也可以直接接 USB 数据线。[第一次连接](docs/start.md#连上第一台设备)时，核对两端的六位数字，在卡片上确认。安卓用户还可以[把连接入口写入 NFC 标签](docs/clients.md#安卓碰一碰)，下次在连接页用手机碰一下后盖。

| 入口 | 可以做什么 |
| --- | --- |
| [网页管理台](https://jasonbrom.github.io/BK7258-InkCard/) | 没有硬件也能转动外壳、[试排一本书](https://jasonbrom.github.io/BK7258-InkCard/#reader)、[对照图片效果](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb)。连接实物需要浏览器支持 Web Bluetooth 或 Web Serial。 |
| [Android](docs/clients.md#原生-android) | 拍照投屏、写标签、遥控翻页，外出时下发采集任务。 |
| [Windows x64](docs/clients.md#windows) | 导入采集记录，训练和验证气味模型。用 [InkMeter](docs/pc-monitor.md) 把卡片当电脑副屏。 |
| [Home Assistant](docs/home-assistant.md) | 安装[自定义集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)，配对后由卡片通过 Wi-Fi 定时上报。 |

[查看管理台界面](docs/assets/console.png) · [各端连接方式和构建步骤](docs/clients.md) · [部署网页版](docs/clients.md#浏览器和-github-pages)

## 让卡片认一碟咖啡豆

![空碟和咖啡豆的对照采集，在同一位置先记录背景，再放入咖啡豆](docs/assets/intro/coffee.jpg)

**第一步只检查能不能读回数据。** 装好 FAT32 格式的 TF 卡，在「气体实验室」选 `HP-354`、未标记、按有效周期、5 轮、重复 1 次。记下任务号，完成后[导出第 1 批](docs/lab.md#先试采五轮)。每轮 10 步，完整的 CSV 有 **50 行**。日常空气日志 `AIR2.CSV` 没有逐步记录气体电阻，不能拿来训练。

正式采集时，空碟和咖啡豆各录半小时。换个时段，重新摆放，换一份豆子再测。给同一份实物的所有记录用同一个编号。下面是分组示例。

![两组背景和两组豆子用于训练，另外整组保留 air-03 和 bean-03 作独立验证](docs/assets/intro/groups.jpg)

在 Windows 上用每类的前两份样品[训练本机模型](docs/lab.md#在电脑上直接训练)，用留出的第三份验证。如果只换了采集时间就认错了，先查温湿度、摆放顺序和背景有没有恢复。等验证过，再把[模型写回卡片](docs/lab.md#把模型放回卡片)。

[山岚完整图文教程](docs/lab.md) · [博世官方咖啡实验](https://www.bosch-sensortec.com/software/bme/docs/overview/getting-started.html) · [开发板采集步骤](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html) · [BME AI-Studio 训练](docs/lab.md#在博世-ai-studio-训练)

> IAQ 表示室内空气质量，eCO₂ 和等效 TVOC 是算法估算值。气味模型只在验证过的样品和条件下有参考意义。卡片不能代替危险气体报警器。

## 源码与许可

[固件](firmware) · [Windows](desktop) · [Android](android) · [网页](web) · [设备协议](protocol) · [游戏开发](docs/games.md) · [实板记录](docs/validation.md) · [Pages 构建](https://github.com/jasonBrom/BK7258-InkCard/actions/workflows/pages.yml)

自写代码采用 [MIT](LICENSE) 许可。Beken SDK、Bosch BSEC 和训练工具按各自许可获取。字体及其他组件见[固件声明](firmware/THIRD_PARTY.txt)和[桌面端声明](desktop/THIRD_PARTY.txt)。仓库不含个人采集记录、配对资料或私人模型。
