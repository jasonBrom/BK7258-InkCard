# ID62R 外壳配色与尺寸资料

PA12 尼龙外壳，左边是石墨色，右边是尼龙原色。合盖尺寸 **73.2 × 125 × 8.5 mm**（宽 × 高 × 厚）。

[**下载前后壳 STEP / STL**](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-STEP-STL.zip)　·　[**项目视频 · 1 分 53 秒**](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-1080p.mp4)　·　[**PCB1 固件 4.1.4**](../downloads/)

![ID62R 外壳，左侧石墨色，右侧尼龙原色](assets/intro/inkcard.jpg)

[采购](parts.md) · [装配](enclosure.md) · [网页首烧](web-flasher.md) · [校准](iaq.md) · [接入 HA](home-assistant.md) · [开发资料](references.md)

## 项目简介

山岚 InkCard 用 BK7258 做主控，BME690 测环境。山岚平时就放在床头。关了一夜窗，早上起来想知道屋里的空气从几点开始变，往里按一下侧面的拨轮，就能翻到过去 24 小时的曲线。

屏幕有 4.26 英寸，平时也拿来看书、放照片。看空气曲线用不着联网。连上家里的 Wi-Fi，可以用小智问温湿度，也可以把记录送到 Home Assistant。

[项目源码](https://github.com/jasonBrom/BK7258-InkCard)　·　[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)　·　[拨轮演示](https://jasonbrom.github.io/BK7258-InkCard/wheel/)　·　[空气曲线](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)

## 主板和外壳

主板用立创 LC-OPEN-BK7258-MOD，8 MiB Flash、16 MiB PSRAM。墨水屏选鱼鹰光电 EPD0426A02，控制器是 SSD1677，竖放 480 × 800。

<p align="center"><img src="assets/intro/board.jpg" width="760" alt="PCB1 元件与接口"></p>

### 传感器与接口

U7 在麦克风和 TF 卡座之间。板上的 U 形槽能减少主板热量传到传感器。装配时要留出后盖通气孔。PCB1 Layout B 上，U7 旁边的两颗去耦电容是 C23、C24。

| 外设 | PCB1 接法 |
| --- | --- |
| BME690、QMI8658B、NFC | 共用 I²C0，P20 接 SCL，P21 接 SDA。地址依次为 `0x76`、`0x6B`、`0x57` |
| 墨水屏 | SPI 接 P2～P4，P5、P6、P7 分别是 DC、复位、BUSY，P48 控制供电 |
| TF 卡 | P14、P15、P16 分别接 CLK、CMD、D0，P8 控制供电，P49 检测插卡 |
| USB-C 与拨轮 | CH343P 接 P10、P11。SW3 用 P23、P24 判断方向，P25 检测按压 |

U7 的 VDD 和 VDDIO 都接 3.3 V，CSB 拉高，SDO 接地。改板时可以对照 [U7 接线图](assets/hardware/wires.png)和[主控引脚表](../firmware/project/ap/board_pins.h)。

### 打印与供电

前框和后盖各打印一件。改孔位用 STEP，切片用 STL，导入时选毫米，比例 1∶1。网页上的 GLB 只供预览。

插上 USB，系统从 USB 取电，U3 给电池充电。拔线后由电池供电，U4 输出 3.3 V。屏幕和 TF 卡可以单独断电，这时 U7 仍能采样。

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="assets/hardware/power.png">
  <img src="assets/hardware/pcb1-supply.gif" alt="USB 与电池供电路径切换">
</picture>

## 元件采购与装配

### 屏幕、电池和辅料

这是我给样机另外买的五样东西。主板、外壳和螺钉另算。泡棉按店名、厚度和宽度搜就行。

| 物料 | 规格 | 实付 |
| --- | --- | ---: |
| [鱼鹰光电单屏](https://e.tb.cn/h.jAUddy1wwhLU4Wg?tk=DnrV6rYqyAE) | 4.26 英寸，480 × 800，SPI，**单屏** | ¥59.90 |
| [云芯达锂电池](https://e.tb.cn/h.jAfwXE3pgKfAPiA?tk=dajN6rY7vzd) | **403759**，3.7 V，1000 mAh，带保护板 | ¥7.27 |
| [优信电子喇叭](https://e.tb.cn/h.jBsZjZnXHqqVgjJ?tk=OT9g6rY7heg) | **3525 腔体，8 Ω 2 W**，选装 | ¥3.23 |
| [鸿展 PET 双面胶](https://e.tb.cn/h.jAfvOb1z6wlcqkJ?tk=LV316rYhFwQ) | 0.2 mm 厚，12 mm 宽，10 m | ¥2.44 |
| 象梦鸣 EVA 泡棉 | 单面背胶，0.5 mm 厚，20 mm 宽，10 m | ¥2.16 |

订屏前问清控制器型号和排线方向。U2 是 24 针、0.5 mm 间距，买单屏就行。电池试放时把保护板、封边和出线也算进去。

### 主板元器件

[下载 PCB1 料表（CSV）](pcb1-bom.csv)　·　[按位号查型号](parts.md#主板元器件怎么买)

在[立创商城](https://www.szlcsc.com/)搜表格第一列的 C 编号，再核对封装。料表列了 57 种料号。按这套壳和喇叭直焊方案，照「ID62R 直焊方案用量」买。C40 省掉一颗，同料号的另外七颗还要装。

| 要买的器件 | 型号 | 立创编号 |
| --- | --- | --- |
| U1 主控模组 | LC-OPEN-BK7258-MOD | C55863540 |
| U7 环境传感器 | BME690 裸芯片 | C42431867 |
| U8 六轴 | QMI8658B | C5380158 |
| U2 排线座 | FPC 0.5-24P HYH2.0 | C6364666 |
| CARD1 卡座 | TF-106 | C266614 |
| SW3 拨轮 | SLLB510100 | C125039 |

另备 4 颗 M2 × 5 mm 螺钉和一条能传数据的 USB-C 线。选装 NFC 时还要给 JP1 配 13.56 MHz 线圈。

### 复刻时先别急着合盖

喇叭我买的是 3525 腔体、8 Ω 2 W 那款。原配插头是 1.25 mm，板上是 1.0 mm。我拆掉接插件，把两根线直接焊到 U12 的焊盘上。只测空气可以不装喇叭。要装进壳里，先试一下腔体和出声孔的位置。

断开 USB 和电池。把板子摆成 USB 在左、TF 在右、排线朝上。U12 内侧两个窄焊盘，右边 1 脚接正端，左边 2 脚接负端。**两根喇叭线都不能接地。** [看 U12 焊盘位置](parts.md#喇叭线焊在哪儿)

从背面看，主板在上，电池在下。排线折回来要占一块地方，我这套 ID62R 把 H1 和 C40 留空了。先试合后盖，拨轮能上下拨，也能往里按，再固定电池和线圈。接电池前核对 J1 极性。后盖有阻力就先查哪里顶住了，别靠拧紧螺钉压电池。

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="assets/intro/assembly.jpg">
  <img src="assets/hardware/id62r-assembly.gif" alt="前壳、屏幕、主板、电池、线圈与后盖的装配顺序">
</picture>

## 首次烧录

### 用立创网页工具首烧

[下载 USB 首烧包](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-PCB1-4.1.4-USB.zip)　·　[打开立创 BK7258 烧录工具](https://wiki.lckfb.com/storage/html/bk7258-web-flasher/)　·　[查看完整步骤](web-flasher.md)

网页工具可以作为首烧备选。已检查文件识别和模拟写入范围，这一批固件还没用网页在实板上写入、回读。

1. 解压后先选 `diagnostic/all-app.bin` 查板，查完换 `display/all-app.bin` 正常使用。诊断版不刷屏。两个文件同名，一次只选一个。
2. 桌面版 Edge 或 Chrome 打开工具，接 USB 数据线，在「连接设备」选新增的 CH343P 串口。旧板先整片读取，确认备份有 8 MiB 再继续。
3. 在「烧录 Flash」右上角点「+ 添加 BIN」。起点 `0x0`，长度用这次文件的实际大小，截图里的长度不用照抄。按工具提示写入，保持供电，不要整片擦除。

![在烧录 Flash 中添加一份 all-app.bin](assets/replica/flash-load.png)

### 回读和启动检查

在「读取 → 按地址读取」从 `0x0` 读回同样的长度，和刚才选的 BIN 逐字节比对。读写结束后，打开「串口日志」，设为 **115200，8N1**。复位后看启动模式和采样序号。换显示版接屏时先断开 USB 和电池，接好排线再上电，确认日志有 `DISPLAY` 和 `EPD=OK`。

![从零地址读取与镜像相同的长度](assets/replica/flash-region.png)

[OTA 包](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-PCB1-4.1.4-OTA.zip)只给已装兼容旧版的卡片[无线升级](firmware.md#3-以后通过蓝牙或局域网更新)。`app_pack.rbl` 不能写到零地址。已有 4.1.4 或更高版本就保留现有版本。

## 拨轮操作

拨轮往里按就是中键。上下拨切换页面，短按确认，按约一秒松开返回，按住约两秒回空气主页。

![五个主页面](assets/intro/pages.jpg)

| 页面 | 常用操作 |
| --- | --- |
| 空气质量 | 短按看趋势，上下拨换指标 |
| 我的相框 | 短按全屏。没装 TF 卡也能从安卓临时投一张照片 |
| 小智助手 | 连好 Wi-Fi，第一次按提示绑定。看到笑脸喊「小智小智」，也能改成按键唤醒 |
| 电子书 | 把书放进 TF 卡根目录的 `BOOKS`，按中键选书。阅读时从菜单调字号和行距 |
| 控制中心 | 「功能」里有海拔计、电脑副屏和游戏。「设置」里可以配对、调刷新方式和拨轮方向 |

不联网也能看最近一天的变化。想把几天的曲线放在一起看，先断电，插一张 FAT32 格式的 TF 卡，每隔 5 分钟就会往 `AIR2.CSV` 里存一笔。重启后屏上的曲线从头记，卡里的记录还在。用[曲线查看器](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)打开文件，就能对照几天的记录。

用电池看书时，我会切到「长时阅读」。停在电子书或相框里一会儿，监测和上报就暂停了。想整晚记录，记得换回「节能监测」。

## 空气监测与校准

### 第一次校准要多久

刚通电，温湿度和气压先出来，空气质量有时还写着「待稳定」。第一次用，我会把卡片放在平时用的地方，打开「节能监测」，让它连续跑一小时左右，再看校准等级。先记一段平常的室内空气，再开窗通风，前后各留半小时左右。到 3/3 的时间跟环境有关，房间里变化很小，可能还得再等。

「0/3」表示还在稳定，「3/3」是当前最高等级，换个地方也可能回落。固件选了博世的 [4 天配置](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf#page=17)，指的是校准参考的历史时段。有了有效读数就能看趋势。

### 从气体电阻到 IAQ

BME690 读的是温度、相对湿度、气压和气体电阻。博世 BSEC 结合气阻、温湿度和历史基线，算出室内空气质量指数 IAQ。数值越低，空气质量越好。

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="assets/hardware/mox.png">
  <img src="assets/hardware/bme690-iaq.gif" alt="BME690 气阻测量与 IAQ 计算">
</picture>

开窗后，屏上的大数字跟得慢。想早点看出变化，先看旁边的「本次」。大字用的是平滑值，偶尔一两笔跳动对它影响小。新鲜空气还得经过壳上的通气孔才能到传感器，电池供电时屏幕刷新也会慢些。

擦桌子用的酒精、香水、油烟、近距离呼气和湿度突变都会影响读数。尽量固定位置观察，别朝传感器吹气或喷东西。eCO₂ 和等效 TVOC 是估算值，不能靠它们判断具体气体。山岚不能代替独立 CO₂ 仪或燃气报警器。[校准与干扰排查](iaq.md)

## 接入 Home Assistant

### 手机与电脑配对

从空气页向上拨一次，进「设置 → 连接设备」。在[安卓端](clients.md#让卡片连上路由器)搜索 InkCard，核对两边的六位数，相同再按卡片中键。已连蓝牙时先断开，在卡片和手机上都选「Wi-Fi 配网」，再核对一次，发送家里 2.4 GHz Wi-Fi 的名称和密码。

### 在 Home Assistant 添加 InkCard

[下载 HA 集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)　·　[安装与排查](home-assistant.md)

1. 解压，把 `inkcard` 目录放进 HA 配置目录的 `custom_components` 下。确认路径是 `custom_components/inkcard/manifest.json`，重启 HA。
2. 进入「设置 → 设备与服务 → 添加集成」，搜 InkCard，选 **Wi-Fi** 后点「提交」。下一页先复制 **64 位配对码**，再提交。只显示一次，别把它发给别人。

<p align="center"><img src="assets/replica/ha-add.png" width="46%" alt="添加集成，搜索 InkCard"> <img src="assets/replica/ha-wifi.png" width="46%" alt="连接山岚，选 Wi-Fi"></p>

### 写入地址，打开上报

用 USB 数据线接电脑，在[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)选 USB 连接。进入「设备设置 → Home Assistant → 上报配对与状态」，填 HA 主机的局域网地址和端口，格式是 `http://局域网IPv4地址:端口`。粘贴刚才的配对码，点「写入卡片」。

<p align="center"><img src="assets/replica/ha-form.png" width="575" alt="管理台的 HA 地址和配对码输入框"></p>

卡片上进「设置 → Home Assistant」，打开 **Wi-Fi 上报**，回空气主页。第一次接入，我一般先插着 USB。等 HA 设备页的温湿度有了更新，就可以关掉管理台。以后卡片自己走 Wi-Fi 上报，HA 主机保持在线就行。

USB 供电约每分钟报一次，电池选「节能监测」约每十分钟一次。HA 只收最新读数，卡里的历史记录不会补传。

![Home Assistant 设备页和诊断实体](assets/replica/ha-result.png)

## 固件与二次开发

主控的 CP 核完成 SDK 初始化后启动 AP 核。环境数据约每 3 秒采一次，屏幕刷新和 TF 写入各有自己的间隔。改页面时，先看 [ui.c](../firmware/project/ap/ui.c) 和 [controller.c](../firmware/project/ap/controller.c)。要改采样和存储，再看 [badge_app.c](../firmware/project/ap/badge_app.c)。

自己编译用 Beken SDK `release/v3.1.1.9`、GNU Arm Embedded 10.3-2021.10 和 Bosch BSEC 3.3.0.1。按[编译说明](firmware.md)配好环境，在仓库根目录执行 `bash firmware/build.sh both`。两版镜像都在 `firmware/bin/`。

[安卓端](../android)　·　[Windows 端](../desktop)　·　[网页管理台源码](../web)　·　[HA 集成](../custom_components/inkcard)　·　[通信协议](../protocol/README.md)

## 常见问题与开发资料

| 现象 | 先查什么 |
| --- | --- |
| 屏幕一直留着上一张图 | 从串口确认是否还在诊断版。显示版再查 U2 排线、供电和 BUSY |
| 插了 TF 卡却读不到 | 插卡开关动作只表示卡在位。确认 FAT32，再查读卡时的供电和挂载日志 |
| 温湿度在变，IAQ 空着 | 先看校准等级。若温湿度也不动，断电后核对 U7 方向和焊点 |
| HA 实体不可用 | 核对局域网地址、配对码和卡片上的上报开关。在管理台读「上次成功」 |

### 开发资料与相关仓库

- 主控与烧录　[立创硬件设计指南](https://wiki.lckfb.com/zh-hans/bk7258md/bk7258-mod/hardware.html) · [Beken bk_avdk_smp](https://github.com/bekencorp/bk_avdk_smp)
- 环境监测　[BME690 手册](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf) · [Bosch SensorAPI](https://github.com/boschsensortec/BME690_SensorAPI) · [BSEC 与 AI-Studio](https://www.bosch-sensortec.com/en/software-tools/software/bme688-and-bme690-software/)
- 显示　[EPD0426A02](https://admin.osptek.com/uploads/EPD_0426_A02_f14fa2c9ce.pdf) · [SSD1677](https://files.waveshare.com/upload/2/2a/SSD1677_1.0.pdf) · [鱼鹰光电示例](https://github.com/osptek/display-epd-4.26inch-480x800)
- 语音与阅读　[小智协议](https://github.com/78/xiaozhi-esp32/tree/main/docs) · [minimp3](https://github.com/lieff/minimp3) · [FatFs](https://elm-chan.org/fsw/ff/) · [KOReader](https://github.com/koreader/koreader)

气味分类还在试。想看样品怎么分组，可以参考[博世 BME688 实验视频（B 站转载）](https://www.bilibili.com/video/BV1cMySYoEiN)。视频用的是 BME688，山岚用 BME690，采集参数按[项目实验笔记](lab.md)核对。

[全部开发资料](references.md)　·　[项目源码](https://github.com/jasonBrom/BK7258-InkCard)　·　[MIT 许可](../LICENSE)　·　[第三方组件声明](../firmware/THIRD_PARTY.txt)
