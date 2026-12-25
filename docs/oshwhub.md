![山岚 InkCard 墨水屏环境卡片，石墨色和尼龙原色 ID62R 外壳渲染](assets/intro/inkcard.jpg)

## 项目简介

(≧▽≦) 上次用地奇星做了个[多功能气压计](https://oshwhub.com/xhcx/multi-function-barometer-based-o)。这次把气压计也塞进来了，只不过开机先看到的是室内空气质量。

我想做个能放在桌上一直看着的东西。平时关着窗户，过一阵子觉得闷了，就想知道屋里的空气到底从什么时候开始变的。单看现在的数值没什么用，所以给侧面的拨轮留了个快捷操作，**往里按一下就能翻出过去一天的曲线**。什么时候开的窗，前后差了多少，可以自己对着看。

主控用的是 **立创 LC-OPEN-BK7258-MOD**，正面一块 **4.26 英寸墨水屏**。屏幕这么大，只放几个数字又有点可惜，索性把相框、电子书也加上了。样机上有麦克风和扬声器，还接了小智。这个项目我取名叫 **山岚 InkCard**。

[先在网页上玩一下](https://jasonbrom.github.io/BK7258-InkCard/)　·　[项目源码](https://github.com/jasonBrom/BK7258-InkCard)　·　[已经装好板子了，直接看操作](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/start.md)　·　[打开空气曲线](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)

## 为什么选这颗传感器

之前那块板上本来打算用 WF282A，后来焊上去的是 BMP280。只测气压的话，这次接着用 BMP280 就行。问题是我还想测屋里的温湿度和气体，排完主控、TF 卡座和拨轮，板子上能用的地方也没剩多少了。

翻了一下博世的资料，BME690 正好把这四样都做进去了。它有多大？**长宽各 3 mm，厚 0.93 mm**。[博世官网](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors)上写的是「全球最小的四合一空气质量传感器」。下面元件图里，沿着 TF 卡座往上数，麦克风底下那颗 U7 就是它。

![BME690 温湿度、气压与气阻，以及 BSEC 给出的空气质量指数和等效值，固件示例](assets/intro/bme690.jpg)

我选它还有两个原因。

- **接线省事。** 气压、温度、相对湿度和气体电阻都从同一颗芯片读，和 QMI8658B 共用 P20、P21。上次做的海拔计也能留着，拿气压换算一下就行。
- **可以留在电池上跑。** [BME690 的规格表](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors/bme690)里，低功耗模式下同时测气压、湿度、温度和空气质量，典型电流约 0.5 mA。这个数只算传感器。主控、屏幕、Wi-Fi 和 TF 卡还得另算，特别是开小智和刷屏的时候。

图里最大的 **79** 是博世 BSEC 算出来的室内空气质量指数 IAQ，范围 0～500，数值越低越好。旁边「校准 3/3」说的是算法的校准等级。下面的 **174 ppb** 是等效 TVOC，**824 ppm** 是估算的 eCO₂。它们不能拿去当独立 CO₂ 探头或某种气体的实测浓度。手上这块板子也测不了 PM2.5。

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

## 开机后先试拨轮

![从空气页向下依次是相框、小智助手、电子书和控制中心，图为固件画面](assets/intro/pages.jpg)

只用到右边这一个三向拨轮。上拨、下拨翻页，往里按是中键。按一下进入，长按再松开返回。**在空气页按住约一秒松开**就到了控制中心。如果还没松手，按够两秒又会回到空气首页。我把功能和设置都放在控制中心里了。

### 01 空气质量

开机先看温度、湿度、气压。IAQ 那一栏有时还写着「待稳定」，先让它通电跑一会儿。之前试 4.1.3 的时候，开机第 386 秒去看，校准已经到了 3/3。那个时间是我去查的时间，每次开机要等多久还得看当时的状态。[这次实板记录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md)

往里按一下，出来的是趋势图。**上下拨换指标，按一下刷新，长按返回。** 刚开机只看见一个点，按几次刷新也不见多，这里有三个时间容易弄混。

| 看哪里 | 多久更新一次 |
| --- | --- |
| 传感器 | 节能监测下仍按 3 秒的节拍采样 |
| 墨水屏 | 数值变化够大时提前刷，放着没什么变化时少刷几次 |
| 趋势图 | 每 5 分钟一个点，最多 288 个点。等 10 分钟就能比较前后三笔了 |

图在内存里，重启后重新画。想留一晚的记录，装好 FAT32 格式的 TF 卡，让它保持「节能监测」。第二天把 `AIR2.CSV` 复制到电脑上看。选了「长时阅读」，监测会暂停。[看一条、三条和缺测时的画面](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/trends.md) · [电池与续航](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/power.md)

### 02 我的相框

安卓手机选张照片发过来，卡片上短按中键看全屏。没插 TF 卡也可以临时投一张，重启就没了。想以后再改图片效果，传图时选可调的 BKG4 格式。

### 03 小智助手

![小智小智，屋里空气怎么样，左侧是等待唤醒和正在听，右侧是几项常用设置](assets/intro/xiaozhi.jpg)

先在卡片的「设置 → 连接设备 → Wi-Fi 配网」和安卓 App 的「Wi-Fi 配网」里连好路由器。第一次用若有绑定码，按屏幕提示完成绑定。回到空气页往下拨两次，看到上图左边的笑脸就可以喊 **「小智小智」** 了。

等它张嘴，屏幕上出现「正在听」，再问 **「现在屋里的空气怎么样？」**

小智调用本机的环境工具时，回答下面还会列出它刚拿到的温度、湿度和 IAQ。找个刚开机、还没出 IAQ 的时候试试，这一格会留空。想看它是怎么把读数交给小智的，可以翻一下[这段代码](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/xz_mcp.inc)。

现场太吵喊不醒，可以把「设置 → 小智设置 → 唤醒方式」换成按键。要是晚上不想吵到人，关掉「语音播报」就只看文字。联网对话要有可用的小智服务。

### 04 电子书

断电后取出 TF 卡，把[样书《雾线以北》](https://github.com/jasonBrom/BK7258-InkCard/blob/main/examples/reader/lighthouse.epub)放进根目录下的 `BOOKS`。安全弹出，装回去开机。空气页下拨三次，按中键进书架，上下选书，再按一下打开。无加密的 EPUB、MOBI、AZW3 都能读。

看正文时，按两次中键就到了「字号与排版」。上拨缩小，下拨放大。**短拨调 2 px，长拨调 4 px**，从 20 到 36 px。再按中键调行间留白和左右边距。想看读到了哪段，按一下中键，上拨到「书籍信息」。[阅读器操作](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/reader.md)

**一张书封要刷几遍？**

480 × 800 的屏幕，一帧黑白图用 48,000 字节。固件在内存里保留上一次刷完的图，翻页时对着它找出变动的位置。等屏幕真的刷完，才把这份底图换掉。

我平时翻书用局部刷新，封面用柔和黑白。「显示设置」里的图片算法同时管书架和相框，单张照片可以另选。留着上一页的字时，先试全刷。深度清屏会交替刷黑、刷白，各停三秒，共三轮。样机上的 16 灰仍可能留影，默认关闭。[同一张图的不同效果](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb) · [刷新设置](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/display.md)

### 05 控制中心

- **海拔计**　天气变了，坐在同一层楼也会发现高度变了。知道这里的实际海拔，可以连上山岚随行，进「设置 → 海拔基准」，填米数，点「按已知高度」。核对后 45 秒内在卡片上按中键确认。[校准方法](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/altitude.md)
- **电脑副屏**　先用 Windows 和卡片配对一次，断开占用蓝牙的客户端。卡片进「功能 → 电脑副屏」，电脑运行 `InkMeter.exe`。差不多两秒发一组，能看 CPU、显卡、内存、磁盘读写和网速。[InkMeter 用法](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/pc-monitor.md)
- **游戏**　[叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)用短拨控制上下，长拨控制左右，按中键撤一步。可以先在浏览器玩一局，想自己出题，文末有打包方法。

## 手机和电脑怎么连

![从控制中心到可发现状态，最后用安卓搜索 InkCard](assets/intro/pairing.jpg)

1. 在卡片上进「设置 → 连接设备」，第一行「蓝牙配对」会显示「可发现」。大约两分钟内都可以搜，超时在这一行按一下中键。
2. 打开[山岚随行、Windows 客户端](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md)或[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)。选「连接设备 → 蓝牙 → 搜索蓝牙设备」，点 **InkCard**。第一次连接要核对两端的六位数字，确认一致才在卡片上按中键。
3. 等管理台读出固件版本和实机数据。网页上还写着「模拟预览」时，看到的是示例。电脑没有蓝牙，直接接 USB 数据线，用桌面版 Edge 或 Chrome 选 USB 和相应串口。传大书我也建议用数据线。

![实拍，左边手机和卡片都是 IAQ 177，右边正在用拨轮玩叠峰 1024](assets/intro/hands.jpg)

看左图，手机上是 177，卡片上也是 177。下次嫌每回都搜蓝牙麻烦，可以把后盖上的线圈用起来。

在「功能 → NFC 标签 → 查看标签」核对原内容，确认能覆盖再选「写入碰一碰入口」。手机先移开，在卡片上按中键。以后卡片打开「连接设备」，安卓手机解锁，打开 NFC 和蓝牙，碰一下后盖就会走蓝牙连接流程。照片、书都走蓝牙，碰的那一下只负责打开入口。[安卓操作图解](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md#安卓碰一碰)

换了手机想清空原来的授权，在「连接设备」选「忘记所有配对设备」。确认后所有客户端都要重新配对。家里的 Wi-Fi、HA 配对和 TF 卡上的书都保留。

## 接到家里的 Home Assistant

我想看半夜的记录，又不想让电脑为了收这几个数开一晚上。现在让卡片自己连路由器，定时把最新一笔发给 HA。**第一次要借电脑和 USB 数据线用一下**。

![Home Assistant 管理台回执和卡片 Wi-Fi 开关，地址和计数是示例](assets/intro/home.jpg)

1. [下载自定义集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)。先解压，把 `custom_components/inkcard` 整个目录放到 HA 配置目录下的 `custom_components` 里。以 `configuration.yaml` 那一层为起点，往下应该能找到 `custom_components/inkcard/manifest.json`。
2. 重启 HA，刷新浏览器。进「设置 → 设备与服务 → 添加集成」，搜 **InkCard**，选 **Wi-Fi**。先把 **64 位配对码**复制下来，再点提交。这时出现的实体暂时会显示「不可用」。
3. 让卡片连好家里的 Wi-Fi，用 USB 数据线接电脑。Windows 或网页管理台选 USB，打开「设备设置 → Home Assistant → 上报配对与状态」。填 HA 的局域网地址和刚才的配对码，点「写入卡片」。例如 `http://192.168.1.20:8123`，要换成你自己的地址。这里只支持可信局域网的 HTTP 和私有 IPv4 地址。
4. **写完开关还是关的。** 在卡片上进「设置 → Home Assistant」，按中键打开「Wi-Fi 上报」，回到空气页，等温湿度出来。再到管理台点「读取状态」，看看回执有没有增加。
5. 到 HA 里打开这台 InkCard，先看温湿度和 USB 供电状态。完整时有 **10 个数值实体、2 个二元实体**。可以把 IAQ 和校准等级放一起看。温湿度有了、IAQ 暂时没出，先看看卡片上这一项有没有数。

接 USB 时约每分钟一次，用电池的节能监测模式约每十分钟一次。配好以后可以关掉管理台。上报只发最新一笔，装集成以前留在 TF 卡上的数据还得自己读。[安装、版本和排查](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/home-assistant.md)

## 留了几个地方给大家改

![单文件空气曲线页，四小时为合成的示例数据，折线在缺测处断开](assets/intro/airlog.jpg)

**自己画条曲线。** 打开[空气记录](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)，把 TF 卡里的 `AIR2.CSV` 拖进去。没焊板子也能拿示例数据试。整页就[一个 HTML 文件](https://github.com/jasonBrom/BK7258-InkCard/blob/main/web/public/air-log.html)，保存到电脑，断网也能开。

拿 IAQ 举例，日志第 10 列写的是放大十倍的整数。读到 790 就画 79，读到 −1 就空着。再往右一列是校准等级。想把它也画出来，用文本编辑器搜 `const metrics`，在温度那一行的上方加一行，保存，刷新页面。

```js
['IAQ 校准等级', '级', r => r[10], 0],
```

**给游戏换个开局。** 下载项目源码，在 [summit.json](https://github.com/jasonBrom/BK7258-InkCard/blob/main/examples/summit/summit.json) 里改 `tiles`，四行四列，0 表示空格。电脑装好 Python 3.10 或更新版，在项目根目录运行下面这条命令，先确认输出文件名空着。

```sh
python tools/igp.py examples/summit/summit.json G02.IGP
```

生成的文件 256 字节，支持 IGP2 的管理台可以把它装到空闲位置。卡片显示固件用 4.1.4 或更新版。进「功能 → 游戏」就能玩。[格式和示例](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/games.md)

**直接改固件。** [空气采样](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/air.c)、[墨水屏画面](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/ui.c)、[拨轮事件](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/controller.c)、[小智读取本机环境](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/xz_mcp.inc)可以分开看。软件和硬件用同一份[引脚表](https://github.com/jasonBrom/BK7258-InkCard/blob/main/firmware/project/ap/board_pins.h)。

还有气味分类，采集、训练到换一份样品在实机上验证，我还没完整跑通。感兴趣可以看看[实验笔记](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/lab.md)和[博世官方采集教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)。正常看空气质量不用训练，板子也不能代替危险气体报警器。

## 资料与源码

[项目仓库](https://github.com/jasonBrom/BK7258-InkCard)　·　[客户端构建](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/clients.md)　·　[实板记录](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/validation.md)　·　[游戏模块开发](https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/games.md)

自写软件采用 MIT 许可。Beken SDK、Bosch BSEC、MiSans 字体等按各自许可获取和使用。
