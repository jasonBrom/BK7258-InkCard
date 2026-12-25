<div align="center">

<img src="docs/assets/inkcard.png" width="100%" alt="山岚 InkCard 的空气页与相框，三维示意">

# 山岚 · InkCard

**BK7258、BME690 和一块 4.26 英寸墨水屏**

[在线管理台](https://jasonbrom.github.io/BK7258-InkCard/)　·　[编译和烧录](docs/firmware.md)　·　[连接卡片](docs/clients.md)　·　[放书和阅读](docs/reader.md)　·　[相框](docs/frame.md)　·　[气体实验室](docs/lab.md)　·　[实测记录](docs/validation.md)

</div>

我想让桌面上这块屏平时显示空气质量，拨一下就能看照片。后来在给 BME690 做气味实验时，发现把电脑一直连在旁边很麻烦，于是给它加了一个能独立工作的记录器。

现在可以把采集任务交给卡片，带到别的房间，半小时后再拿回来。原始读数、采集参数、漏掉的周期都能查。想知道一个模型能不能用，也可以留一组新样品，在卡片和电脑上分别跑一遍。

## 先玩一下

打开[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)，试试拖动卡片、切换相框、[打开书架](https://jasonbrom.github.io/BK7258-InkCard/#reader)或[玩一局熄灯时刻](https://jasonbrom.github.io/BK7258-InkCard/#games)。模拟预览使用示例读数。不登录账号、不接硬件也能用这些功能。

**4.0.31**　家里没有蓝牙代理也可以接入 [Home Assistant](docs/home-assistant.md)。用 USB 配对一次，拔线后每隔约 10 分钟由卡片上报，接电时约 1 分钟。看[上报和断网的测试](docs/validation.md) · [下载集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)

**4.0.30**　修正 16 灰把[屏幕最外沿](docs/display.md#16-灰外圈变黑)刷黑的设置。封面日常仍用柔和黑白。空气页常开时，借已有的全刷把整页挪一两个像素。[切换五个位置看重叠](https://jasonbrom.github.io/BK7258-InkCard/compare.html#dwell)。[深度清屏](docs/display.md#深度清屏)保留在设置里，完成后有提示。

**书封上的旧字**　默认柔和黑白如果清楚，可以一直用。试验用的「16 灰打底」用封面本身的黑白轮廓覆盖旧画面，再显示灰阶。「16 灰快显」省去打底。两项都可能残影或损伤屏幕，只在常温、USB 供电下单次试用。[看菜单](docs/reader.md#看封面时卡片做了什么) · [看打底和完成时的图](https://jasonbrom.github.io/BK7258-InkCard/compare.html#target16) · [实测记录](docs/validation.md)

**四灰和黑白**　平滑四灰用细点换取更多过渡，纯四灰更适合字多的封面。日常看图可以在大封面菜单直接选。相框在全屏时向上长拨，选「屏幕灰阶」。正文翻页沿用黑白局刷。[比较四灰](https://jasonbrom.github.io/BK7258-InkCard/compare.html#smooth) · [看缆绳的锯齿](https://jasonbrom.github.io/BK7258-InkCard/compare.html#aa) · [用测试卡检查旧字](docs/frame.md#旧字有没有跟过来)

**4.0.23** 开机只采到三个点，也能看清这十分钟的变化。断采的位置会留白。书封和相框也换了网点算法，浅色背景的分层更轻。[怎么看趋势图](docs/trends.md) · [对照三个点](https://jasonbrom.github.io/BK7258-InkCard/compare.html#trend) · [看同一张书封](https://jasonbrom.github.io/BK7258-InkCard/compare.html#cover) · [相框原图对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#photo)

**4.0.22** 从空气页拨到电子书，预读好的封面和书名一起显示，图片没出来也能继续拨动。按中键读书，直接沿用这张封面。[第一次进书架](docs/reader.md#第一次进书架)

**4.0.19** 修复用电池一段时间后拨轮无响应、插回 USB 仍不更新、空气页一直显示「待稳定」的问题。接回电脑可以查电池供电时卡片收到了多少次按键、空气采样有没有超时。[查看方法](docs/power.md#拨轮和采样是否正常)

**4.0.18** 在电池上会根据读数变化安排刷新。读数稳定时屏幕少动，空气有变化时加快更新。接回电脑还能查看这段时间刷了几次、Wi-Fi 请求了多久。[电池与续航](docs/power.md) · [看字重对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#font) · [切换柔和与纯黑白](docs/reader.md#看封面时卡片做了什么)

**4.0.17** 可以把温湿度、气压、IAQ、供电等 12 项数据发给 Home Assistant。[安装方法](docs/home-assistant.md) · [下载集成 ZIP](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)

**4.0.16** 可以在正文里连按两次中键，拿正在读的这页试字号、行距和边距。EPUB 支持跨段跳原书目录，带分页标记的 Word 和 Kindle 文字书可以跳到分页处。[看排版预览和按键说明](docs/reader.md#按自己的习惯排版)

**4.0.15** 在安卓相册里加了[临时投屏](docs/frame.md#临时投屏)，不插 TF 卡也能发照片。传文件时可以留在相框或书架。新版 Windows 管理台和网页连接蓝牙后，选「快传到书架」即可分块传书。大部头建议用[分章 EPUB 或 UTF-8 文本](docs/reader.md#长篇怎么读)，读到哪一段就加载哪一段。

**4.0.14** 在「功能」里加了[电脑副屏](docs/pc-monitor.md)。运行 Windows 小程序 InkMeter，就能在卡片上看 CPU、显卡、内存、磁盘和网络。安卓端可[按已知高度或手机卫星定位校准海拔](docs/altitude.md)。

**4.0.13** 在 TF 初始化超时后检查引脚状态，再独立发送 CMD8 和 CMD55。遇到「TF 卡未响应」，先看[读卡排查](docs/reader.md#读不到卡时)与[实板对照](docs/validation.md)。需要测量电压时，可用 [USB 供电检查](docs/firmware.md#用万用表测-tf-供电)。

可以直接打开[相片处理](https://jasonbrom.github.io/BK7258-InkCard/#gallery)比较同一张图的四种效果，也可以从[书架](https://jasonbrom.github.io/BK7258-InkCard/#reader)试读三章短篇《雾线以北》。示例由客户端提供，卡片本身不预装电子书。

![山岚管理台模拟预览，左侧是环境数据，右侧是与页面联动的模型](docs/assets/console.png)

| 客户端 | 连接 | 适合做什么 |
| --- | --- | --- |
| [Windows x64](desktop) | USB、蓝牙、Wi-Fi | 管理设备和 TF 卡、OTA、按实物整理样本、训练和独立验证 |
| [原生 Android](android) | USB Host、蓝牙、Wi-Fi、NFC 入口 | 一碰连接、读写标签、传相片和书、采集、导入模型、OTA |
| [Web](web) | Web Serial、Web Bluetooth | 看实时数据、控制页面、转换和传输文件、管理采集任务、蓝牙 OTA |

Windows 和网页共用一套 React、daisyUI 和 Three.js 界面。桌面外壳用 MyGo。Android 用原生 Java 和 Canvas。网页端传书和蓝牙升级需要浏览器支持相应的设备接口。各端的权限、编译命令和功能差异见[客户端说明](docs/clients.md)。

## 卡片怎么用

![开机标志、空气首页、控制中心和功能目录，来自固件渲染测试](docs/assets/navigation.png)

- 向下拨是下一页，向上拨是上一页。从空气首页向下依次是相框、小智、电子书、控制中心。
- 短按中键进入或确认。在首页长按约 1 秒打开控制中心，子页长按返回，按住约 2 秒回首页。
- 「功能」里有气体识别、海拔计、电脑副屏、NFC 标签和游戏。海拔计可以输入已知海拔或海平面气压，重启后保留参考值。
- 「设置」里能配网、授权设备、开启临时直连、修改刷屏和语音选项。还可以选电池模式，或设置 Home Assistant 的 Wi-Fi 上报和蓝牙广播。
- 相框内置两张图。自己的相片放到 FAT32 卡的 `PHOTOS`，原书放到 `BOOKS`。游戏库初始为空。

![海拔计、相框、安装后的游戏、Home Assistant](docs/assets/features.png)

第一次配对，在卡片打开「设置 → 设备管理」，在客户端选连接方式，核对两端六位数字后按中键。找不到同一路由器下的卡片，可以使用[临时直连](docs/clients.md#不经过路由器临时直连)。直连期间小智等联网服务会暂停。

## 几个值得单独说的地方

### 看照片，先选构图还是先选网点

把 JPG 或 PNG 放到 `PHOTOS` 就能看。想精细调整，管理台先选取景和对比度，再从四种黑白效果里选一张。选 BKG4 可以在管理台预览四灰和 16 灰，也能在卡片上换效果。进入全屏后向上长拨，切换满屏、留白、题签或负片。[相框用法和图像大小限制](docs/frame.md)

![同一幅画在四种黑白处理下的样子](docs/assets/tones.png)

### 原书直接放到 TF 卡

把 `.epub`、`.mobi` 或 `.azw3` 拷到 FAT32 卡的根目录或 `BOOKS`。打开电子书，按中键选书，向下拨翻页。每本记自己的进度。也可以在管理台和安卓端上传原件、浏览书架、遥控翻页。适合无加密文字书。[格式限制、样书和 PDF 文字提取](docs/reader.md)

![从六宫格书架到正文，使用固件输出和自制样书](docs/assets/reader.png)

书架优先显示原封面。没有封面时，显示书名、格式或编号。网页、桌面和安卓都可单独取回封面，读到哪一页仍由卡片记着。《雾线以北》有两种封面，正文相同。可以[下载黑白灯塔版](examples/reader/lighthouse.epub)，或在[书封对照页下载灰阶山景版](https://jasonbrom.github.io/BK7258-InkCard/compare.html#gc16)。

### 黑底上为什么会留下浅字

首页改用白底黑字标出 IAQ 等级，海拔保留一位小数。相框入口沿用一次原厂差分，空气页按实际像素变化和刷新次数安排清屏。[看两版位图和驱动时序](docs/display.md)

手上有旧字照片的话，打开[局刷残影测量](https://jasonbrom.github.io/BK7258-InkCard/meter.html)，选上一次和现在的等级，在正面近照上点两下标签的上边线。工具在浏览器内比较旧笔画和周围底色，不上传图片。也可以先用模拟图看取样位置。

### 不换网络也能升级

4.0.3 起，已配对的客户端可以用蓝牙传固件。卡片接好 USB 供电，先把整包传到内存做校验，确认后再单独安装。4.0.2 及更早的兼容显示版首次升级要走 Wi-Fi 或有线。[升级步骤](docs/firmware.md) · [实板时间和回读结果](docs/validation.md)

### 气体识别

BME690 每次按十个加热步骤采一条指纹。卡片可以保存原始 CSV，电脑可以把它们整理成 Bosch BME AI-Studio 的训练文件，也可以训练本地分类器。两个相邻周期很可能来自同一件样品。要看实际效果，请用另一批实物或另一天的记录验证。

首页的 IAQ 是室内气体指数。TVOC 和 eCO₂ 是算法等效值。卡片没有颗粒物或独立 CO₂ 探头。扫描气味时空气监测会暂停，恢复时保留值和新读数分开处理。[采集、训练和模型写入](docs/lab.md)

### 一款游戏只占 256 字节

[熄灯时刻](examples/lights)有六关。移动光标、落子时才更新画面，使用屏幕原厂局刷就能玩。可以把 [G00.IGP](examples/lights/G00.IGP) 放到 FAT32 卡根目录，也可以在管理台写入空槽。开发新关卡只需要改规则和棋盘数据。

[写自己的游戏](docs/games.md)　·　[交给 AI 的提示词](docs/game-prompt.md)　·　[规则编译器和求解器](tools/igp.py)

### 接入 Home Assistant

在 [InkCard 集成](docs/home-assistant.md) 里选 Wi-Fi 或蓝牙，两种方式都能查看 12 项环境与供电数据。只想看温湿度、气压和电压，可以用内置的 [BTHome](https://www.home-assistant.io/integrations/bthome/)。上报和广播默认关闭。两种蓝牙广播开启后，附近接收器都能读到数值。

## 从源码开始

```sh
git clone https://github.com/jasonBrom/BK7258-InkCard.git
cd BK7258-InkCard/web
npm ci
npm test
npm run dev
```

固件需要匹配本板的 BK7258、8 MiB Flash、16 MiB PSRAM 和 EPD0426A02。第一次接新板，先查[引脚定义](firmware/project/ap/board_pins.h)和[分区表](firmware/project/partitions/bk7258/auto_partitions.csv)，再按照[固件指南](docs/firmware.md)构建诊断版。

| 目录 | 内容 |
| --- | --- |
| [firmware](firmware) | 双核工程、显示驱动、传感器、应用、主机回归 |
| [desktop](desktop) · [android](android) · [web](web) | 管理客户端和各自的测试 |
| [protocol](protocol) | 配对、设备快照、TF 文件格式和传输约定 |
| [examples](examples) · [tools](tools) | 游戏示例、打包工具、文档画面生成 |
| [docs](docs) | 上手指南、实测记录、[立创项目图文稿](docs/oshwhub.md) |

## 许可

自写代码按 [MIT](LICENSE) 开源。厂商 SDK、Bosch BSEC 和训练工具需按各自许可获取。仓库不包含个人配对、实测数据集和私人训练模型。显示使用 MiSans。第三方声明见[固件](firmware/THIRD_PARTY.txt)与[桌面端](desktop/THIRD_PARTY.txt)，网页构建时会生成依赖许可清单。
