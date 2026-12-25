# 山岚 InkCard · 一块会记气味的墨水屏

![ID62R 外壳的正反面，石墨色与尼龙原色，三维渲染](assets/inkcard-id62r.jpg)

最让我犯难的那次，电脑上显示的准确率是 **99.91%**。训练时只分普通空气和香薰两类。换个时间把同一款香薰放回去，卡片却有几次报了空气。

翻出采集记录，密密麻麻上千行，算下来只摆了几次样品。于是我在板上加了独立采集，把每轮加热的十个气阻值、温湿度和时间一起写进 TF 卡。电脑可以留出一整批样品，等训练结束后再拿出来考它。

平时不用做实验，卡片就放在桌上看空气变化。屏幕没有背光。拨一下侧面的拨轮，可以换张相片，或者接着读昨天没看完的书。

[打开网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)　·　[软件源码](https://github.com/jasonBrom/BK7258-InkCard)　·　[第一次使用](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/start.md)

## 主板和外壳

![山岚各层分开摆放，前壳、墨水屏、主板和电池、背壳](assets/inkcard-parts.jpg)

拆下后盖，能看到主板在上，电池在下，屏幕占了正面的大部分面积。上边留了一道挂绳孔。后盖内侧的铜线圈给 NFC 用，手机从背面靠近。图中外壳是 ID62R，前后壳合起来约 73.2 × 125 × 8.5 mm。外观图和拆解图都用三维模型渲染，屏幕内容取自固件。

### 先认一下元件

![PCB1 主板元件位置，挂绳孔在上，USB 和拨轮在图左，TF 卡座在图右](assets/pcb1.png)

这张图从背面看。翻回正面，拨轮就在右手拇指旁边。BME690 和麦克风挨得近，装壳时要分清进气口和拾音孔，泡棉和胶带都得避开进气口。

| 部件 | 样机用料 | 复刻时核对 |
| --- | --- | --- |
| U1 主控 | LC-OPEN-BK7258-MOD | 8 MiB Flash、16 MiB PSRAM |
| 墨水屏 | EPD0426A02，SSD1677 | 4.26 英寸，竖放 480 × 800，24 针排线 |
| U7、U8 | BME690、QMI8658B | 前者测环境，后者是六轴传感器 |
| SW3、CARD1 | SLLB510100、TF-106 | 拨轮行程和卡座开口要对上外壳 |
| NFC | FM11NT082C，外接线圈 | 手机读写标签，蓝牙负责传文件 |
| 电池 | 403759 | 模型按含封边约 60 × 37 × 4 mm 留位，量好手上那块的厚度和出线位置 |

### 排线下面的两个位置

![前壳开口和 PA12 尼龙表面细节，三维渲染](assets/inkcard-detail.jpg)

整机只有 8.5 mm 厚，排线折回主板的地方很紧。**ID62R 配这版 PCB1，装配模型里 C40 留空，H1 只留焊盘。** 按模型尺寸，C40 装上会顶到排线，H1 的八个孔也全在排线下面。先核对手上的板号、原理图和选装表，别照着这张渲染图给别的板子减料。

合盖前，把调试线收好，确认排线已锁，卡座能退卡，拨轮能上、下、按入和回弹。合上后如果有缝，先检查电池封边、线头和排线折弯。不要靠拧紧螺丝压平。

### 引脚和上电检查

![硬件框图，左侧为传感器和输入，右侧为显示、存储和连接](assets/architecture.png)

复刻 PCB1 时，先核对下面几处。P 后面的数字是主控的 GPIO。模组焊盘、卡座引脚各有一套编号。

| 部件 | 接到哪里 | 上电后先看什么 |
| --- | --- | --- |
| EPD0426A02、SSD1677 | SPI 与控制线 P2～P7，电源 P48 | 上电标志能否完整画出来，BUSY 是否结束 |
| BME690、QMI8658B | I²C 共用 P20、P21，六轴中断 P22 | 温湿度、气压和六轴原始读数 |
| TF 卡 | 时钟、命令、数据 P14～P16，电源 P8，检测 P49 | 能否列目录，能否连续追加日志 |
| FM11NT082C | CSN 和 IRQ 用 P17、P18 | 手机能否读到刚写入的标签 |
| 三向拨轮 | P23、P24、P25 | 上拨、下拨、短按和长按 |
| USB 串口 | P10、P11 | 启动版本、传感器和屏幕日志 |

**插卡信号有了，文件却打不开。** 这块样机就碰到过。原卡在电脑能读写，板子也能检测到插卡，却迟迟收不到回应。TF 电源由 P8 单独控制，空闲时在 TF_3V3 上量到 0 V 不能说明供电坏了。后来移动板子，同一版固件又能正常追加日志。这个现象值得先检查卡座接触和供电时序，单凭它还不能确定哪一个焊点有问题。

## 烧录和第一次开机

1. 先对[引脚表](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/board_pins.h)和板号。断电装好屏幕、天线和存储卡，核对排线方向。
2. 备份原固件，确认 Flash 分区。按[编译与烧录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/firmware.md)先跑诊断版，核对 USB 串口、按键、传感器和卡检测，再上显示版。
3. 看开机标志、空气页和示例图。回到空气页，等两笔日志写完。最后试采五轮，把 CSV 读回电脑。

调板时先看 USB 启动日志，再看屏幕。温度、湿度先出来，空气指数还在等，这时可以先试拨轮和卡座，等气体算法预热。下文管理台和训练截图用的是演示数据。

## 卡片上的五个页面

![开机标志、空气首页、控制中心、功能菜单](assets/navigation.png)

- **短按中键**看趋势。主页更新读数，趋势每五分钟存一个点。刚开机只有一个点时，先把它放在中间，等第二个点来了再画线。
- **向下拨**依次经过相框、小智、电子书和控制中心。相框留了两张示例图，方便刚焊好板子时检查黑白效果。没有 TF 卡也能用安卓手机临时投一张图。
- **长按中键约一秒再松开**，从主页进控制中心。按住两秒可以直接回首页。拨轮方向和长按时长都能改。

### 小智和控制中心

![黄豆表情、按键唤醒、功能和设置两张菜单](assets/voice-center.png)

小智页把唤醒词放大了，想安静读书，可以换成按键唤醒。控制中心分成「功能」和「设置」。气体识别、海拔计、电脑副屏、游戏和 NFC 标签都在「功能」里。方向、长按时长在「设置 → 按键设置」里改，改完就记住。

### 电子书为什么要先画书名

![从书架选书，打开封面和正文，再次续读](assets/reader.png)

第一次打开大书，读 TF、解压、找封面、缩图都得花时间。屏幕一直留着上一页，手就会忍不住再拨几下。现在先画书名。停在这本书上，再取封面。翻过去就不用等它了。

想自己试，把[三章样书《雾线以北》](https://github.com/jasonBrom/BK7258-InkCard/blob/main/examples/reader/lighthouse.epub)放进 TF 的 BOOKS 目录。卡片可以直接读无加密的 EPUB、MOBI 和 AZW3。目录、书内链接和封面取决于原书内容。排版里可以换字号、行距和页边距。

### 一张书封要刷几遍

黑白一帧占 48,000 字节。上一次送屏成功的图留在内存，下一次用它找出变化的区域。翻书时，上一次是什么字，恰好决定了哪些地方要擦掉。屏幕没刷完就把旧图换掉，下一次比较就会出错。

![显示设置、按键设置、清屏确认和 Home Assistant](assets/settings.png)

日常我用局部刷新和柔和黑白。看照片时可以换成四灰。书架和相框共用「显示设置」里的默认图片算法，相框还可以单独选。屏幕上留着前一页的字时，先试一次全刷。深度清屏会交替刷黑、刷白各停三秒，做三轮。实板试过的 16 灰仍可能留影，默认关闭。想先看看取舍，可以打开[同图对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb)。

## 连接手机和电脑

![从控制中心进入连接设备，最后一张为可选的 NFC 标签入口](assets/connect.png)

在「设置 → 连接设备」停下，卡片会开放约两分钟的蓝牙配对。安卓、Windows 或网页管理台搜索 InkCard，第一次连接在卡片上确认。要用碰一碰，先在「功能 → NFC 标签」里写入连接入口。已有标签内容要先备份。网页蓝牙和 USB 需要浏览器支持。

![网页和 Windows 共用的管理台](assets/console.png)

## 用一碟咖啡豆做第一次实验

博世用普通空气、浓缩咖啡和过滤咖啡演示采集。我建议先看[博世官方咖啡实验](https://www.bosch-sensortec.com/software/bme/docs/overview/getting-started.html)，再看[开发板录制步骤](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)。这张卡片只放了一颗 BME690。第一次可以用室温咖啡豆，少一个热水蒸气的变量。

### 先试五轮

装好 FAT32 的 TF 卡，打开「设置 → 连接设备」，电脑选蓝牙或 USB。第一次核对两端的六位数字。回到空气主页，在管理台打开「气体实验室」，选 HP-354、未标记、按有效周期、5 轮，重复 1 次。卡片返回任务号后即可断开客户端，保持卡片供电。

![管理台的五轮试采设置](assets/guide/gas-five.png)

任务结束，按任务号下载第 1 批。**先数行，再看图。** 这条曲线每轮加热 10 步，5 个完整周期有 50 行。每轮约 10.78 秒，半小时理论上约 167 轮。开头的准备时间、无效轮和补采另算。日常空气日志 AIR2.CSV 里没有这十步曲线，不能拿它代替训练数据。

### 正式采集要换样品

先在空碟旁录半小时。碟里放一份咖啡豆，卡片和碟子位置不动，再录半小时。收起豆子，让气阻回到背景附近。下一次换份豆子，换个时段再测。别把同一碟豆子拆成几百份样品。留出新的一整批空气和咖啡豆，训练时先不让模型看。

![在电脑上按实物编号，分开训练批和验证批](assets/guide/lab-library.png)

Windows 客户端的气味实验室能直接训练，也可以导出博世格式，交给 BME AI-Studio。用博世工具时按[导入数据](https://www.bosch-sensortec.com/software/bme/docs/process-steps/import-data.html)、[划分样品](https://www.bosch-sensortec.com/software/bme/docs/process-steps/collect-specimens.html)、[训练与导出](https://www.bosch-sensortec.com/software/bme/docs/process-steps/train-algorithms.html)的顺序走。把导出的 .config 交给电脑实验室封装，按训练时的通道顺序填类别，不能把 .config 改名后直接放上卡。

### 换一天再测

![独立验证示例，只有两份验证样品](assets/guide/lab-check.png)

图里两份样品都判对了，一份空气，一份咖啡豆。这是模拟数据。每类只有一件样品，还看不出换个环境会错几次。实际写卡前，记得先导出原模型。新的 GASMODEL.BIN 放在 TF 根目录，打开「功能 → 气体识别 → 十步识别」。先记卡片的答案，再填现场实际是什么。

[完整图文教程](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/lab.md)里还有任务目录、缺轮检查、训练分组和导出步骤。做气味实验时会暂停普通空气采样，结束后要等传感器恢复。IAQ、等效 TVOC 和 eCO₂ 各有含义。卡片不能代替危险气体报警器。

## 放回桌面

家里有 Home Assistant，可以装[山岚集成](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/home-assistant.md)。用 USB 写入一次配对资料，卡片上只需开 Wi-Fi 上报。外接电源时通常每分钟一次，电池模式把间隔拉长。长时阅读会暂停部分采样，记录里留空。

如果电脑就放在手边，进「功能 → 电脑副屏」，在 Windows 跑 [InkMeter](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/pc-monitor.md)，就能看 CPU、内存和网络等读数。想写点自己的程序，可以先试[熄灯时刻](https://jasonbrom.github.io/BK7258-InkCard/#games)。这个小游戏的规则文件只有 256 字节，拨一次走一步，等人思考时不用刷屏。

## 资料和源码

[客户端构建](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md)　·　[实板记录与测试范围](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md)　·　[游戏模块开发](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/games.md)

自写软件采用 MIT 许可。Beken SDK、Bosch BSEC、MiSans 字体等按各自许可取得和使用。
