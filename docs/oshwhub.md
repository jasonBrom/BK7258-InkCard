![山岚 InkCard 墨水屏环境卡片，石墨色和尼龙原色 ID62R 外壳渲染](assets/intro/inkcard.jpg)

**ID62R 外壳配色与尺寸资料**　左边是石墨色，右边是尼龙原色。按 PA12 尼龙模拟，合盖约 **73.2 × 125 × 8.5 mm**（宽 × 高 × 厚）。[尺寸和开孔](enclosure.md) · [采购清单](parts.md) · [开发资料与相关仓库](references.md)

## 项目简介

上次做[地奇星多功能气压计](https://oshwhub.com/xhcx/multi-function-barometer-based-o)，调了几天 I²C 都不通。后来发现是我焊 WF282A 的时候风枪温度太高，把传感器吹坏了，最后用的还是拆机的 BMP280。这回气压计我还想留着，BMP280 倒是省了 (≧▽≦)

我想在桌上放块墨水屏，平时看看屋里的空气质量。晚上把窗户关上，早上起来看一眼，读数是高了，可到底是几点开始变的？所以我把趋势图放在了最顺手的地方，**侧面的拨轮往里一按，过去一天的曲线就出来了。**

这张卡片叫 **山岚 InkCard**。主控用立创 LC-OPEN-BK7258-MOD，传感器用博世 BME690。4.26 英寸的屏幕只放几个数有点可惜，后来又拿它看书、放照片。板上有麦克风，接个小喇叭，正好把小智也用上了。

[打开网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)　·　[试试拨轮](https://jasonbrom.github.io/BK7258-InkCard/wheel/)　·　[看一段空气记录](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)　·　[GitHub 源码](https://github.com/jasonBrom/BK7258-InkCard)

## 工程文件

想跟着做，打开「GitHub 源码」，选 **Code → Download ZIP**。固件、安卓版和 Windows 版要自己编译。手边没板子就点「试试拨轮」，从空气页开始，跟着黄色按钮走。有了卡片再看[第一次使用](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/start.md)。

| 资料 | 对应内容 |
| --- | --- |
| [采购与直焊](parts.md) | [板上料号和单板用量](pcb1-bom.csv)、五件外购物料与 [U12 喇叭焊盘图](parts.md#喇叭线焊在哪儿) |
| [开发资料与相关仓库](references.md) | 器件手册、工具、开源组件和设计时参考的实现 |
| [PCB1 与 ID62R](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/enclosure.md) | 外壳尺寸、屏幕开窗和后盖。仓库里的 GLB 用来转动预览，打印请用相应板号的原尺寸模型 |
| [firmware](https://github.com/jasonBrom/BK7258-InkCard/tree/main/firmware) | BK7258 工程、构建脚本、分区表、诊断版与显示版的源码 |
| [android](https://github.com/jasonBrom/BK7258-InkCard/tree/main/android) · [desktop](https://github.com/jasonBrom/BK7258-InkCard/tree/main/desktop) · [web](https://github.com/jasonBrom/BK7258-InkCard/tree/main/web) | 山岚随行、Windows 客户端、电脑副屏采样程序、网页管理台 |
| [custom_components/inkcard](https://github.com/jasonBrom/BK7258-InkCard/tree/main/custom_components/inkcard) | Home Assistant 自定义集成，文末有安装步骤 |
| [examples](https://github.com/jasonBrom/BK7258-InkCard/tree/main/examples) · [tools](https://github.com/jasonBrom/BK7258-InkCard/tree/main/tools) | 样书、两款小游戏、打包工具 |
| [protocol](https://github.com/jasonBrom/BK7258-InkCard/tree/main/protocol) · [实板记录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md) | 数据字段、文件格式、各版在电脑和实物上测过的内容 |

## 为什么选 BME690

原来的 BMP280 用来估海拔就够了。这回还想看室内温湿度和气体的变化。主板摊开，主控模组占一头，TF 卡座占一头，中间还得给屏幕排线让位置。能不能一颗就测齐？

翻到博世的 BME690，长宽各 **3 mm**，厚 **0.93 mm**，[博世官网](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors)称它为「全球最小的四合一空气质量传感器」。温度、相对湿度、气压、气体电阻都从这里读，和六轴共用一组 I²C。气压有了，海拔计也就留下来了。

间隔多久测一次呢？[博世规格页](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors/bme690)上有两档数据。超低功耗模式（ULP）隔 300 秒采一次，典型平均电流 50 µA。低功耗模式（LP）隔 3 秒采一次，典型平均电流 0.5 mA。

开了窗，我想早点看见读数往哪儿走，所以[这版固件](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/air.c)用的是 **3 秒** 这一档。那 0.5 mA 只算了传感器。主控、刷屏、读卡和联网上报还得另算。日常用电池，卡片会把刷屏和上报的间隔拉开。

### 从气体电阻到 IAQ

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="assets/hardware/mox.png">
  <img src="assets/hardware/bme690-iaq.gif" alt="金属氧化物敏感层受热后，传感器测量气体电阻，主控结合温湿度和历史基线计算 IAQ。">
</picture>

BME690 内部有一块微加热板。敏感层升温后，空气中的气体与材料表面发生反应，两个电极之间的电阻随之变化。主板读到的是这个电阻值，单位是 Ω。BK7258 上的 BSEC 再结合温湿度和历史基线，给出室内空气质量指数。

做饭和使用清洁剂都可能让读数发生变化。两次测到相同的气体电阻，屋里的气体成分未必相同。这个通道适合看通风前后的变化，单个读数无法确定气体种类或浓度。

[查看静图](assets/hardware/mox.png) · [博世数据手册第 17 页](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf#page=17) · [BSEC 采样代码](../firmware/project/ap/air.c)

![BME690 温湿度、气压与气阻，以及 BSEC 给出的空气质量指数和等效值，固件示例](assets/intro/bme690.jpg)

### 屏幕上的 79 是怎么算出来的

以上图为例，温度 23.6 °C，湿度 51.0%，气压 1012.0 hPa。气体电阻的读数在屏幕最下面，是 128.4 kΩ。剩下几个数从哪儿来的？

| 这次显示 | 含义 |
| --- | --- |
| 79　良 | 博世 BSEC 给出的室内空气质量指数 IAQ。范围 0～500，越低越好。固件把 51～100 显示为「良」 |
| 校准 3/3 | IAQ 的校准等级。刚上电时会有一段准备时间 |
| 174 ppb | 等效 TVOC，和上面的 IAQ 是两项输出 |
| 824 ppm | 估算的 eCO₂。要知道实际 CO₂ 浓度还得加独立探头 |
| 10.4 m | 由气压和参考气压估算的海拔。天气变化时放在桌上也会变 |

这块板上没有颗粒物传感器，没法量 PM2.5。想改首页的分档或读数，可以对着 [BSEC 输出](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/air.c)和[分档表](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/iaq_band.h)看。

## 主板和外壳

![前壳、4.26 英寸墨水屏、主板与电池、后盖与 NFC 线圈](assets/intro/assembly.jpg)

挂绳孔朝上，屏幕背面上半截放主板，下半截放电池。后盖上那一圈铜线是 NFC 天线。右手拿着，拇指正好够到侧面的拨轮。

样机是 **PCB1 配 ID62R**，合盖约 **73.2 × 125 × 8.5 mm**。首图和拆解图按装配模型渲染，表面模拟 PA12 尼龙。屏幕画面取自固件。

[查看分层装配动图](enclosure.md#先试装再合盖) · [看供电路径](power.md#主板供电路径)

### 对着主板找元件

![PCB1 从背面看，左侧是 USB、排线座和拨轮，右侧是开关、天线座、麦克风、BME690 和 TF 卡座](assets/intro/board.jpg)

上图从背面看，左边是 USB 和拨轮，右边是卡座。顺着卡座往上找，麦克风底下那颗小方块就是 U7。贴泡棉、粘胶带的时候把这两个孔都让出来。

| 位号或部件 | 样机用料 | 复刻时核对 |
| --- | --- | --- |
| U1 | LC-OPEN-BK7258-MOD | 8 MiB Flash，16 MiB PSRAM |
| 墨水屏 | EPD0426A02，SSD1677 | 竖放 480 × 800，24 针排线。换屏还要看控制器和排线定义 |
| U7、U8 | BME690、QMI8658B | 环境传感器和六轴共用 I²C |
| SW3、CARD1 | SLLB510100、TF-106 | 试一下拨轮行程、卡座的开口和退卡位置 |
| NFC | FM11NT082C | 外接线圈贴后盖 |
| 电池 | 403759 | 模型按含封边约 60 × 37 × 4 mm 留位，先量实物厚度和出线位置 |

<details>
<summary>放大看 U7 的接线和通气孔</summary>

![PCB1 上 BME690 的 8 个焊盘、电源、I²C 及地址选择](assets/hardware/wires.png)

同一组 I²C 接了 BME690 和六轴传感器。调试时可先对照上图核对 SDA、SCL 和地址选择脚，再看固件的[引脚定义](../firmware/project/ap/board_pins.h)。

![外壳通气孔、传感器开口和主板热源的相对位置示意](assets/hardware/airway.png)

装上外壳后，如果温度偏高、换气后读数变化很慢，可先看通气孔有没有被泡棉挡住，再比较充电时和拔下 USB 后的读数。

[博世引脚图](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf#page=52) · [博世装配指南](https://www.bosch-sensortec.com/media/boschsensortec/downloads/handling_soldering_mounting_instructions/bst-bme690-hs000.pdf#page=7)

</details>

### 电路框图与引脚

![主控、传感器、墨水屏和存储的连接关系](assets/architecture.png)

这里的 P 加数字是 BK7258 的 GPIO 编号，查模组焊盘号、卡座脚号要看对应的图纸。[固件引脚表](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/board_pins.h)

| 外设 | GPIO | 先看哪一项 |
| --- | --- | --- |
| 墨水屏 | P2 时钟，P3 片选，P4 数据，P5 DC，P6 复位，P7 BUSY，P48 供电使能 | 显示版开机标志能否画完，BUSY 能否释放 |
| BME690、QMI8658B | P20 SCL，P21 SDA，P22 六轴中断 | 温湿度、气压和六轴原始读数是否更新 |
| TF 卡 | P14 CLK，P15 CMD，P16 D0，P8 供电使能，P49 检测 | 能否列目录，同一份日志能否连续追加 |
| NFC | P17 CSN，P18 IRQ | 手机能否读到标签 |
| 三向拨轮 | P23、P24、P25 | 上拨、下拨、按入后能否回弹 |
| USB 串口 | P10 RX，P11 TX | 启动版本和传感器序号 |

## 复刻时先别急着合盖

![单屏、聚合物锂电池、选装喇叭和两种胶带的订单商品图](assets/replica/parts.png)

墨水屏我买的是 4.26 英寸单屏，排线插进板上的 U2。电池选 403759，3.7 V、1000 mAh。喇叭的商品页把两种规格写在了一起，我选的是 **3525 腔体、8 Ω 2 W**。我拆掉接插件，把两根线直接焊在 U12 内侧的两个窄焊盘上。靠板边的两块大焊盘接地，不能接喇叭。先在壳外试音，常规装配没把这只喇叭算进去。[直焊图和可插拔方案](parts.md#喇叭线焊在哪儿) · [下单链接、实付和试装细节](parts.md)

屏幕排线折过来，刚好盖住 H1 的八个孔，旁边再焊一颗 C40，排线就会被顶起来。**这套 PCB1 和 ID62R 的装配模型里，H1 只留焊盘，C40 留空。** 换过板号、外壳或排线，先按自己的原理图和选装表核对。

先断电试合。上拨、下拨，往里按一下，看看能不能回弹。插一次卡，看看能不能退出来。后盖有缝，先找电池封边、线头和排线折弯处，别靠拧紧螺丝把它压平。[后盖和开孔细节](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/assets/inkcard-detail.jpg)

### 烧录和第一次开机

我在 Ubuntu 24.04 下编译，SDK 用 Beken `release/v3.1.1.9`。完整的依赖、BSEC 版本和环境变量见[编译与烧录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/firmware.md)。配好环境后，在仓库根目录执行下面这条命令。

```bash
bash firmware/build.sh both
```

1. 先确认板号、Flash 容量和分区，备份原机。断电装好排线和天线，核对排线方向与锁扣。
2. 新焊的板子先用 `firmware/bin/diagnostic/all-app.bin`。串口设 **115200 8N1**，先看传感器、按键和 TF 卡检测。这一版不初始化墨水屏，屏上留着原来的画面很正常。
3. 换 `firmware/bin/display/all-app.bin`，看日志里有没有 `DISPLAY`、`EPD=OK` 和连续更新的采样序号。核对写入范围和回读结果。`app_pack.rbl` 留给配套的升级器用，切勿当整机镜像写到地址 0。

用[立创网页工具](https://wiki.lckfb.com/storage/html/bk7258-web-flasher/)时，点右上角「+ 添加 BIN」，别把下面的 GPIO20 测试程序加进来。我在 Edge 里载入了显示版，列表只有一行，起点 `0x0`。写完要从同一地址读回**与原文件等长**的一段。网页载入和离线边界检查已经做过，实板烧录仍待验证。[对着截图选文件、回读和查日志](web-flasher.md)

### 这块板的 TF 卡让我绕了个弯

原卡插电脑能读能写，插回去也显示有卡，一读目录就超时。量到 `TF_3V3` 是 0 V，我还以为没给卡供电。后来把供电窗口单独拉长，空槽和带卡都能量到约 3.3 V。

这里 P49 只接卡座的检测开关。真正给卡上电的是 P8 控制的 U10，访问结束就可以断电。后来按过卡座、动过板子，又重新接了 USB。同一版 4.0.13 读到了两份日志，过五分钟再读，两份都各多了一条。那次动了不止一个地方，没法就此断定是哪个焊点的问题。

再碰到「TF 不可用」，我会先查检测开关，再看访问时有没有供电，最后看卡有没有回命令。先保留卡里的文件。[当时的对照记录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md#4013-同一张卡在三个版本上的表现) · [用 USB 复核读卡](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/firmware.md#用-usb-复核读卡)

## 拨轮操作

![从空气页向下依次是相框、小智助手、电子书和控制中心，图为固件画面](assets/intro/pages.jpg)

拨轮往里按是中键。想进设置，**在空气页向上短拨一下**，光标就停在齿轮上。视频里走了另一条路，按住中键约一秒松手，先到「功能」，再往下拨一下选「设置」。按满两秒就回空气页了。下面按默认拨轮方向写。

| 从空气页出发 | 打开哪一页 | 中键短按 |
| --- | --- | --- |
| 停在首页 | 01 空气质量 | 看最近的趋势 |
| 下拨一次 | 02 我的相框 | 看全屏照片 |
| 下拨两次 | 03 小智助手 | 按键唤醒模式下开始提问 |
| 下拨三次 | 04 电子书 | 单本直接读，多本先选书 |
| 下拨四次或长按约一秒松开 | 05 控制中心 | 进「功能」 |
| 向上短拨一次 | 05 控制中心 | 进「设置」 |

### 01 空气质量

### 校准要多久，开窗后为什么反应慢

**刚开机，先留几分钟。** 温湿度和气压先出来，IAQ 还显示「待稳定」，这很常见。把卡片放在平常使用的位置，用「节能监测」连续采样。过 5 分钟按一下中键，看看温度曲线有没有多一个点，再回首页看校准等级。新点说明监测还在跑。

**多久能到 3/3？** 这块板上有两次记录。测 [4.0.18](validation.md#4018-电池后台阅读和-home-assistant) 时，开机 5 分 37 秒是 2/3，约 25 分钟再看是 3/3。测 [4.1.3](validation.md#413-小智控制中心和设备配对) 时，6 分 26 秒去看已经是 3/3。记录的是查看时刻，实际变化可能更早。这两次都是用过的样机，刚焊好的新板可能要等更久。

**第一次用，给它留一段完整的日常记录。** 博世的 [BSEC 3.3.0.1 集成指南](https://www.bosch-sensortec.com/en/software-tools/software/bme688-and-bme690-software/)第 10 页用两段环境举例，较清洁和气体负荷较高的空气各约 30 分钟，让算法在后台建立参照。可以先记一段正常使用的室内空气，开窗通风后再记一段。可以在一小时左右再检查一次，实际达到 3/3 的时间因环境而异。房间里变化很小，学习还会继续。别往传感器上呵气、喷酒精或凑近油烟催校准。

**放回常用位置，接着看几天。** 这版固件选用 `bme690_sel_33v_3s_4d`。[4 天](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme690-ds001.pdf#page=17)指背景校准参考的近期历史。只要有效读数出来就能看趋势，搬到另一间屋后也要给基线时间适应。

**先回想旁边发生了什么。** 酒精湿巾、香水、清洁剂、做饭和近距离呼气都可能让气阻发生变化。挪开局部气味源，等温湿度稳定，再在同一位置比较前后的曲线。单次升高不能判定是哪种气体。

开窗后，「本次」有时已经变了，大字还没动。大字做了平滑处理，墨水屏也有自己的刷新周期。先让卡片的通气孔保持畅通，等几个趋势点再比较。[对照采样、刷新和记录时间](iaq.md)

**已经按了好几次刷新，趋势图怎么还是一个点？** 看看这三个时间就知道了。

| 看哪里 | 什么时候变 |
| --- | --- |
| BME690 | 节能监测时每 3 秒采一次 |
| 墨水屏 | 接 USB 时通常每 6 秒取一次新读数。电池上放着不动会拉长间隔，变化明显会提前刷 |
| 趋势图 | 每 5 分钟记一笔。第一笔之后再过 10 分钟，正常能看到 3 个点。最多 288 个点 |

我做了个四小时的例子，叫[《两个 79 之间》](https://jasonbrom.github.io/BK7258-InkCard/wheel/curves.html#1)。开头和结尾，卡片上都是 79。点一下「峰值」，中间到过 138。再点「缺测」，那一笔的 IAQ 和等效 TVOC 都缺了，温度却还记着 23.6 °C。只看睡前和起床那两眼，正好把这两件事都漏了。

在卡片的趋势图上，上下拨换指标，中键短按刷新，长按返回。中间缺一段数据，折线会断开。[一条、三条和缺测时的画面](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/trends.md)

图在内存里，重启后重新积累。想留一晚上的记录，先断电装好 FAT32 格式的 TF 卡，电池模式选「节能监测」。第二天读根目录的 `AIR2.CSV`。选「长时阅读」后，用电池在相框或电子书停留一段时间，监测和上报会暂停。[省电设置](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/power.md)

### 02 我的相框

安卓上选一张照片传过来，卡片短按中键看全屏。没装 TF 卡也能临时显示最近一张，重启就清掉了。以后还想换图片效果，传图时选保留灰度的 BKG4。

「设置 → 显示设置 → 默认图片」同时管相框和书封。只想改相框，在全屏照片上向上长拨，进「相框样式 → 图片算法」。手里的 BKG4 各有预设就选「按文件」，想重新用默认值就选「跟随系统」。[照片格式与传输](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/frame.md)

### 03 小智助手

![小智小智，屋里空气怎么样，左侧是等待唤醒和正在听，右侧是几项常用设置](assets/intro/xiaozhi.jpg)

**先把 Wi-Fi 配好。** 如果手机已经连上卡片，先在安卓 App 点「断开连接」，原来的配对留着。卡片进「设置 → 连接设备 → Wi-Fi 配网」，手机也点「Wi-Fi 配网」，扫描附近的卡片。

配网还要核对一组六位数字。两边相同，先按卡片中键，手机显示「卡片已确认」再点「号码一致，继续」。填家里 2.4 GHz 网络的名称和密码，点「加密发送到卡片」。等卡片上写着「已连接 Wi-Fi」，再看它有没有拿到局域网地址。

回到空气页，往下拨两次。头一次连上小智服务，如果屏幕上给了绑定码，按提示绑定。

录视频时旁边有点吵，我把提问事先合成好，让小智读了一次屋里的空气数据。又接了个小喇叭，录了几秒它讲故事的声音。想自己试第一段，照下面这样问就行。

1. 看到上图左边的笑脸，喊一声 **「小智小智」**。
2. 等它张嘴，屏幕出现「正在听」，再问 **「现在屋里的空气怎么样？」**
3. 小智调用[本机的环境工具](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/xz_mcp.inc)时，回答下面会列出刚拿到的温度、湿度和 IAQ。看见「本机已发送」就能逐项核对。开机初期 IAQ 可能还是 `--`，先问温度也行。

不想喊唤醒词，进「设置 → 小智设置」，把「唤醒方式」切到「按键」，回小智页短按中键再说话。关掉「语音播报」就只看文字。

### 04 电子书

关机，拔掉 USB，确认电池也不再给板子供电，再取出 TF 卡，把[样书《雾线以北》](https://github.com/jasonBrom/BK7258-InkCard/blob/main/examples/reader/lighthouse.epub)复制到根目录的 `BOOKS` 文件夹。安全弹出，装回卡，开机。空气页往下拨三次，按中键。只有一本就直接进正文，多本先上下拨选书，再按一下打开。

| 在正文页 | 操作 |
| --- | --- |
| 翻页 | 上拨上一页，下拨下一页 |
| 调字号 | 短按两次中键，上拨缩小，下拨放大。20～36 px，短拨调 2 px，长拨调 4 px |
| 改行距和页边距 | 在字号页按中键切到下一项。行间留白有 8、12、16 px，左右边距有 16、32、48 px。最后按中键应用 |
| 查作者、页码和分段 | 按一下中键，上拨选「书籍信息」，按中键打开 |
| 按章节跳转 | EPUB 有原书目录时可直接跨段。TXT 和 Markdown 可从正文识别章节 |

无加密的 EPUB、MOBI、AZW3 可以直接放原文件。「9 / 36 段」和「159 / 302 页」放在一起，怎么看？拿我手里这本书来说，全书拆成 36 段，我读到了第 9 段的第 159 页。这一段按现在的字号排了 302 页。底下的进度条也只算这一段。[各格式的读取方法](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/reader.md)

**封面上的旧字。** 480 × 800 的屏幕，一帧黑白图用 48,000 字节。固件记着上一次刷完的图，翻页时对着找出变化的地方。等这一次确实刷完，再把底图换掉。

我平时翻书用局部刷新，封面用柔和黑白。样机试过 16 灰，层次出来了，上一页的字有时也留在了图上。黑边后来修好了，图里的旧影还没完全解决，所以默认关着。遇到残影先试全局刷新。「显示设置」里还有深度清屏，黑、白各停 3 秒，交替三轮，另加刷屏本身的时间。[各种算法对比](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb) · [驱动和清屏](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/display.md)

### 05 控制中心

「功能」和「设置」都在这里。刷新方式、静置清屏时间和默认图片在「显示设置」。拨轮方向、长按时长单独放在「按键设置」。这两页的选项改了就保存。

- **海拔计**　知道当前位置的海拔，连上山岚随行，在「设置 → 海拔基准」填米数，点「按已知高度」。核对后 45 秒内在卡片上按中键确认。[气压换算和校准](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/altitude.md)
- **电脑副屏**　先配对一次，断开占用蓝牙的 Windows 客户端。卡片选「功能 → 电脑副屏」，电脑运行 `InkMeter.exe`。默认 2 秒一组，看 CPU、显卡、内存、磁盘读写和网速。[温度和采样设置](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/pc-monitor.md)
- **游戏**　[叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)。短拨管上下，往上长拨是左，往下长拨是右。中键撤一步。「3 步挑战」试一下左、上、上，看看左上角的两块 512 怎么合起来。

## 手机与电脑配对

![从控制中心到可发现状态，最后用安卓搜索 InkCard](assets/intro/pairing.jpg)

1. 从空气页往上短拨一次，按一下中键，等设置页出来再按一次，进「设置 → 连接设备」。第一行「蓝牙配对」显示「可发现」，约两分钟内可以搜到卡片。超时就在这一行再按一下中键。
2. 打开[山岚随行、Windows 客户端](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md)或[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)。点「连接设备 → 蓝牙 → 搜索蓝牙设备」，选 InkCard。第一次连接，两边的**六位数字**相同才在卡片上按中键。
3. 头一次配对成功，卡片自己回到空气页。管理台读出固件版本，再看实时数据。还写着「模拟预览」时，数字是示例。没蓝牙的台式机接 USB 数据线，桌面版 Edge 或 Chrome 选 USB 和相应串口。

电脑端用 USB 传原书，一本最多 4 MiB。书再大些，直接用读卡器拷到 `BOOKS`，或在 Windows 客户端连 Wi-Fi，找「快传到书架」。

![实拍，左边手机和卡片都是 IAQ 177，右边正在用拨轮玩叠峰 1024](assets/intro/hands.jpg)

左图手机和卡片的 IAQ 都到了 **177**。右图在玩刚才那个 1024。这里是实拍，上面介绍 IAQ 的 79 用的是固件示例。

### 安卓碰一碰

后盖上那圈铜线在这里用上了。先在「功能 → NFC 标签 → 查看标签」看看原内容，确认可以覆盖再选「写入碰一碰入口」。先移开手机，在卡片上按中键确认。已经写过就跳过这一步。

卡片打开「连接设备」，安卓手机解锁，打开 NFC 和蓝牙，贴近后盖。碰一下只负责打开连接入口，传照片和书走蓝牙。[安卓操作图解](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md#安卓碰一碰)

换手机可以直接配新机。要是旧手机丢了，或者配对已满，再到「连接设备」选「忘记所有配对设备」。确认后，手机、电脑、网页都得重新配对。家里的 Wi-Fi、HA 配对和 TF 卡文件会保留。

## 接入 Home Assistant

卡片放在床头，想在手机上看这一晚的曲线，就让它把读数发到家里的 Home Assistant。第一次要用电脑配对，配好以后，管理台就可以关了。

1. 先用安卓[给卡片配好家里的 2.4 GHz Wi-Fi](clients.md#让卡片连上路由器)。[下载自定义集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)，解压。从 HA 的 `configuration.yaml` 所在目录往下找，放好后应有 `custom_components/inkcard/manifest.json`。重启 HA，刷新浏览器。
2. 在「设置 → 设备与服务 → 添加集成」里搜 **InkCard**。选 Wi-Fi，点「提交」。下一页**先复制 64 位配对码，再点一次「提交」**。
3. 用 USB 数据线接电脑，在[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)选 USB，进「设备设置 → Home Assistant → 上报配对与状态」。填 HA 的局域网地址和配对码，点「写入卡片」。只在可信局域网里用，地址填 HTTP、私有 IPv4 和端口。
4. **写完还有一步在卡片上。** 如果正在采集，先结束采集。进「设置 → Home Assistant」，按中键打开「Wi-Fi 上报」，再回空气页。接着 USB 等一分多钟，管理台点「读取状态」，看回执和上次成功时间。

![Home Assistant 实际接入的设备信息、传感器与诊断实体](assets/replica/ha-result.png)

这里能看到 10 个数值实体和 2 个二元实体。查前一晚的曲线，我会把 IAQ 和校准等级放在一起，这样能看出那一段是不是还在校准。

接 USB 约每分钟报一次，电池选「节能监测」约每十分钟一次。卡片只送最新一笔，TF 卡上昨晚的记录不会补传。最后一笔显示 USB 供电，超过 150 秒没更新，HA 会显示不可用。最后一笔是电池供电，这个时间是 22 分钟。[安装图解和排查](home-assistant.md)

## 想自己改，可以从哪儿下手

### 给空气记录多画一条线

![单文件空气曲线页，四小时为合成的示例数据，折线在缺测处断开](assets/intro/airlog.jpg)

打开[空气记录](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)，没板子也能试。点「看示例」，四小时一共 49 行。点一下曲线，下面能看到这一笔的校准等级。要是想看它是怎么从 0 变到 3 的，挨个点就费事了。

把[这个网页的源文件](https://github.com/jasonBrom/BK7258-InkCard/blob/main/web/public/air-log.html)存成 `air-log.html`，搜 `const metrics`。在温度那一行上面插一行，注意最后的逗号。

```js
['IAQ 校准等级', '级', r => r[10], 0],
```

保存后用浏览器打开，点「看示例」，切到「IAQ 校准等级」。这份示例专门在第 15、30、45 分钟各升一级。把自己的 `AIR2.CSV` 拖到网页上，看看你那张卡用了多久。

数组从 0 开始数，`r[10]` 对应文件第 11 列。左边那一列 `r[9]` 才是 IAQ，日志放大了十倍。读到 790 就画 79，读到 −1 就让曲线断开。要是把 −1 当成 0 画，图上会多出一次空气突然变好的假象。[日志各列怎么读](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/trends.md)

### 给 1024 出一道题

[先在浏览器试一下最后三步](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)。第二排有两个 128，左推合成 256。接下来只剩两步，怎么凑到 1024？

想改开局，下载源码，打开 [summit.json](https://github.com/jasonBrom/BK7258-InkCard/blob/main/examples/summit/summit.json)，把第一关 `tiles` 里的 `[0, 2, 2, 0]` 改成 `[0, 4, 4, 0]`。装好 Python 3.10 或更新版，在项目根目录下找个没用过的文件名。这里用 `G02.IGP`。

```sh
python tools/igp.py examples/summit/summit.json G02.IGP
python tools/igp.py examples/summit/summit.json G02.IGP --check
```

第一行生成 256 字节的游戏文件，第二行用源码重新打包，再逐字节核对。用支持 IGP2 的管理台装到空位，卡片的显示固件要在 4.1.4 或以上。进「功能 → 游戏」，打开第一关，看看那两个 2 有没有变成 4。[游戏格式和第二个例子](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/games.md)

### 再往里就要动固件了

| 想改什么 | 从这里看 |
| --- | --- |
| 空气页放哪几个数 | [传感器和算法](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/air.c) · [页面绘制](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/ui.c) |
| 短拨、长按分别做什么 | [拨轮事件](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/controller.c) |
| 小智能读到哪些本机数据 | [本机环境工具](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/xz_mcp.inc) |
| 自己写个上位机 | [通信协议](https://github.com/jasonBrom/BK7258-InkCard/blob/main/protocol/README.md) · [已有客户端](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md) |

还有朋友可能想拿 BME690 分辨气味。我把采集入口留着了，采样、训练、换一批样品在实机上复测，这一圈还没完整跑通。愿意一起试的可以从[博世官方采集教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)和[实验笔记](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/lab.md)看起。日常看空气质量不用自己训练。涉及燃气泄漏等危险情况，请用专用报警器。

## 资料与源码

[开发时查过的手册、工具和相关仓库](references.md)　主控用 [Beken AVDK](https://github.com/bekencorp/bk_avdk_smp)，传感器用 [BME690 SensorAPI](https://github.com/boschsensortec/BME690_SensorAPI) 配 BSEC。墨水屏时序参考[鱼鹰光电的 4.26 英寸示例](https://github.com/osptek/display-epd-4.26inch-480x800)。

[项目仓库](https://github.com/jasonBrom/BK7258-InkCard) · [第一次使用](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/start.md) · [编译和烧录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/firmware.md) · [实板记录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md) · [客户端构建](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md#从源码构建)

自写软件采用 MIT 许可。Beken SDK、Bosch BSEC、MiSans 字体等按各自许可获取和使用。
