![山岚 InkCard 墨水屏环境卡片，石墨色和尼龙原色 ID62R 外壳渲染](assets/intro/inkcard.jpg)

**山岚 InkCard** 平时就搁在我桌上。屏幕上最大的那个数是室内空气质量指数。按一下侧面的拨轮，可以往回看几个小时，看看关窗后、开窗后，曲线各往哪边走。

做这张板子时，我还想试试 BME690 能不能分清两种气味。有一次拿香薰做实验，电脑上算出来的验证准确率高达 99.91%。换个时间，把同一款香薰摆回原位，卡片却有几次报了普通空气。

后来我数了数，表里上千行，真正摆过的样品只有几份。我给卡片加了独立采集，带到别处也能录。文末用一碟咖啡豆，把从试采到装回模型的过程走一遍。

[在线体验](https://jasonbrom.github.io/BK7258-InkCard/)　·　[源码](https://github.com/jasonBrom/BK7258-InkCard)　·　[第一次使用](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/start.md)　·　[气味采集图解](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/lab.md)

## 主板和外壳

![前壳、4.26 英寸墨水屏、主板与电池、后盖与 NFC 线圈](assets/intro/assembly.jpg)

屏幕竖放，主板和电池分占背面的上下两半。后盖上圆形的铜线圈是 NFC 天线。上边留了一道挂绳孔，拿在手里，右手拇指正好够到拨轮。

样机用 **PCB1 和 ID62R 外壳**，合盖约 73.2 × 125 × 8.5 mm。首图和拆解图按装配模型渲染，表面模拟 PA12 尼龙，屏幕内容来自固件。[外壳尺寸与模型说明](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/enclosure.md)

### 元件位置

![PCB1 从背面看，左侧是 USB、排线座和拨轮，右侧是开关、天线座、麦克风、BME690 和 TF 卡座](assets/intro/board.jpg)

对着主板看，挂绳孔朝上，USB 在左，卡座在右。卡座上方的 U7 是 BME690，再往上是麦克风。合盖时看一眼，两个开孔都要避开泡棉和胶带。

| 部件 | 样机用料 | 复刻时核对 |
| --- | --- | --- |
| U1 主控 | LC-OPEN-BK7258-MOD | 8 MiB Flash、16 MiB PSRAM |
| 墨水屏 | EPD0426A02，SSD1677 | 4.26 英寸，竖放 480 × 800，24 针排线 |
| U7、U8 | BME690、QMI8658B | 前者测环境，后者是六轴传感器 |
| SW3、CARD1 | SLLB510100、TF-106 | 拨轮行程和卡座开口要对上外壳 |
| NFC | FM11NT082C，外接线圈 | 手机读写标签，蓝牙负责传文件 |
| 电池 | 403759 | 模型按含封边约 60 × 37 × 4 mm 留位，量好手上那块的厚度和出线位置 |

### 合盖前看一眼排线

整机最挤的地方在屏幕排线下面。按这版装配模型，排线折回后会盖住 H1 的八个孔，装上 C40 还会顶到排线。**PCB1 配 ID62R 时，模型里 C40 留空，H1 只留焊盘。** 换过板号或外壳，先按对应的原理图和选装表核对。

先试合，拨轮要能上拨、下拨、按入和回弹，卡座要能退卡。如果后盖有缝，先找电池封边、线头或排线折弯处有没有顶住，别用螺丝硬压。[看后盖和开孔细节](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/assets/inkcard-detail.jpg)

### 引脚和上电检查

![主控、传感器、墨水屏和存储的连接关系](assets/architecture.png)

表里的 P 加数字表示 BK7258 的 GPIO 编号。核对走线时，模组焊盘号和卡座脚号要另查。

| 部件 | 接到哪里 | 上电后先看什么 |
| --- | --- | --- |
| EPD0426A02、SSD1677 | SPI 与控制线 P2～P7，电源 P48 | 上电标志能否完整画出来，BUSY 是否结束 |
| BME690、QMI8658B | I²C 共用 P20、P21，六轴中断 P22 | 温湿度、气压和六轴原始读数 |
| TF 卡 | 时钟、命令、数据 P14～P16，电源 P8，检测 P49 | 能否列目录，能否连续追加日志 |
| FM11NT082C | CSN 和 IRQ 用 P17、P18 | 手机能否读到刚写入的标签 |
| 三向拨轮 | P23、P24、P25 | 上拨、下拨、短按和长按 |
| USB 串口 | P10、P11 | 启动版本、传感器和屏幕日志 |

**能检测到插卡，为什么还报 TF 不可用？** 样机就遇到过一次。原卡在电脑上能读写，插回板子也有检测信号，读目录却一直超时。P49 只管检测，给卡上电的是 P8 控制的开关，空闲时 TF_3V3 可以是 0 V。后来动过板子，同一版固件又能连续写日志。遇到类似情况，先分开查卡座接触、访问时的供电和读写响应。

## 烧录和第一次开机

1. 对照[引脚表](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/board_pins.h)检查板号。断电装好屏幕、天线和 TF 卡，确认排线方向和锁扣。
2. 备份原固件，核对 Flash 分区。按[编译与烧录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/firmware.md)先跑诊断版，从 USB 串口看按键、传感器和卡检测，再换显示版。
3. 开机看标志和空气页。温湿度先出来、IAQ 还在等待时，可以先试拨轮。回到空气页，等两笔日志写完，再看文件有没有增长。

## 拨轮上的五个页面

![从空气页向下依次是相框、小智助手、电子书和控制中心，图为固件画面](assets/intro/pages.jpg)

**短按看趋势，上下拨换页。** 在空气页按住中键约一秒松开，进入控制中心。按住约两秒回空气页。趋势每五分钟存一个点，刚开机时先显示一个点，有第二个点再连线。

- **相框**　从手机发张照片试试。没插 TF 卡也能临时显示一张，重启后清除。
- **小智**　连好 Wi-Fi，说「小智小智」，等笑脸张嘴、出现「正在听」再提问。安静时可以换成按键唤醒，关掉语音播报。
- **电子书**　把[样书《雾线以北》](https://github.com/jasonBrom/BK7258-InkCard/blob/main/examples/reader/lighthouse.epub)放进 TF 卡的 `BOOKS` 目录。书架先画书名，停在这本书上才加载封面。可以读无加密的 EPUB、MOBI、AZW3，字号、行距和页边距都能调。
- **控制中心**　「功能」里有气体识别、海拔计、电脑副屏和游戏。「设置」里可以分别调显示和按键。

### 一张书封要刷几遍

480 × 800 的屏幕，一帧黑白图用 48,000 字节。固件在内存里保留上一次刷完的图，翻页时对着它找出变动的位置。等屏幕真的刷完，才把这份底图换掉。

我平时翻书用局部刷新，封面用柔和黑白。「显示设置」里的图片算法同时管书架和相框，单张照片可以另选。留着上一页的字时，先试全刷。深度清屏会交替刷黑、刷白，各停三秒，共三轮。样机上的 16 灰仍可能留影，默认关闭。[同一张图的不同效果](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb) · [刷新设置](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/display.md)

## 连上手机和电脑

![样机实拍，左边手机与卡片的 IAQ 都是 177，右边用拨轮玩叠峰 1024](assets/intro/hands.jpg)

先打开「设置 → 连接设备」。约两分钟内，在安卓、Windows 或[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)搜索 **InkCard**。核对两端六位数字，在卡片上按中键确认。电脑也可以用 USB 数据线。网页连接实物需要浏览器支持 Web Bluetooth 或 Web Serial。

- **手机碰一下后盖**　先查看标签内容，确认可以覆盖，再到「功能 → NFC 标签」写入连接入口。下次打开连接页，用安卓手机碰一下。NFC 负责打开入口，照片和文件走蓝牙。[配对图解](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md#安卓碰一碰)
- **桌面看读数**　在 Windows 跑 [InkMeter](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/pc-monitor.md)，卡片进「功能 → 电脑副屏」看 CPU、内存和网络。家里有 [Home Assistant](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/home-assistant.md)，也可以装集成，用 USB 写入配对资料，开启 Wi-Fi 上报。外接电源时通常每分钟一次，电池供电时会放慢。
- **试试拨轮**　[叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html)可以在浏览器里玩。上卡前核对[固件和游戏格式](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/games.md)。短拨上下移动，长拨左右移动，短按中键撤一步。[打开游戏管理页](https://jasonbrom.github.io/BK7258-InkCard/#games)

## 用一碟咖啡豆做第一次实验

![先放空碟记录背景，再往同一只碟里放入室温咖啡豆，保持与卡片的距离不变](assets/intro/coffee.jpg)

[博世官方咖啡实验](https://www.bosch-sensortec.com/software/bme/docs/overview/getting-started.html)依次录普通空气、浓缩咖啡、普通空气、过滤咖啡。可以对照[官方采集步骤](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)看样品何时放入、何时移开。山岚只有一颗 BME690。这里用空碟和室温咖啡豆做两类，省去热咖啡带来的水汽。

### 先试五轮，读回五十行

装好 FAT32 格式的 TF 卡，连接管理台，卡片回到空气页。打开「气体实验室」，选 **HP-354、未标记、按有效周期、5 轮、重复 1 次**。记下任务号，保持卡片开机。独立采集时可以断开客户端。

![管理台五轮试采设置，界面示例](assets/guide/gas-five.png)

任务结束，按任务号导出第 1 批原始 CSV。每轮加热 10 步，5 轮应有 **50 行，无表头**。每轮约 10.78 秒，准备和补采另算。日常日志 `AIR2.CSV` 没有这十步气阻，不能拿来训练。试采这批保留「未标记」。

### 同一碟豆子，录六批也只算一份

先在空碟旁录半小时。放入一份咖啡豆，保持卡片和碟子的距离不变，再录半小时。移走豆子，等气体电阻回到背景附近。下一次换个时段，重新摆放，用另一份豆子。

![每类留出第三份样品，前两份用于训练，第三份独立验证](assets/intro/groups.jpg)

在 Windows 样本库里，给来自同一份实物的记录填同一个编号。把 `air-03` 和 `bean-03` 整份留出来，训练和调参数时都不用。再看下面这张样本库截图，先数实物件数，再看有效轮数。

![Windows 样本库，按实物编号、类别、用途分组，模拟数据](assets/guide/lab-library.png)

### 训练后，换一天再考它

可以直接在 Windows 客户端训练。想用博世 BME AI-Studio，先从客户端导出博世格式，再看[导入数据](https://www.bosch-sensortec.com/software/bme/docs/process-steps/import-data.html)、[划分样品](https://www.bosch-sensortec.com/software/bme/docs/process-steps/collect-specimens.html)、[训练与导出](https://www.bosch-sensortec.com/software/bme/docs/process-steps/train-algorithms.html)。导出的 `.config` 需要交给电脑实验室封装，按训练时的通道顺序填类别，直接改文件名无法使用。

![独立验证界面示例，只留出了两份样品，使用模拟数据](assets/guide/lab-check.png)

上图用的是模拟数据。两份都判对了，每类也只试过一次。要知道换一天还能不能认出来，就得再拿新的样品试。先备份卡上的模型，把新的 `GASMODEL.BIN` 放到 TF 根目录，进入「功能 → 气体识别 → 十步识别」。先记卡片报的结果，再对照实际放了什么。

[完整采集与训练图解](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/lab.md)里还有任务目录、缺轮检查、导入和写卡步骤。气味实验期间普通空气采样会暂停，结束后需要等传感器恢复。等效 TVOC 和 eCO₂ 是估算值。卡片不能代替危险气体报警器。

## 资料与源码

[项目仓库](https://github.com/jasonBrom/BK7258-InkCard)　·　[客户端构建](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md)　·　[实板记录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md)　·　[游戏模块开发](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/games.md)

自写软件采用 MIT 许可。Beken SDK、Bosch BSEC、MiSans 字体等按各自许可获取和使用。
