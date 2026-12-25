[![山岚 InkCard 墨水屏环境卡片，石墨色和尼龙原色 ID62R 外壳渲染](docs/assets/intro/inkcard.jpg)](https://jasonbrom.github.io/BK7258-InkCard/)

<div align="center">

[**在线体验**](https://jasonbrom.github.io/BK7258-InkCard/)　·　[看空气曲线](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)　·　[主板与外壳](#硬件)　·　[编译烧录](docs/firmware.md)　·　[配对](#第一次连接)　·　[接入 HA](#home-assistant)　·　[自己开发](#自己动手改)

</div>

上次做[多功能气压计](https://oshwhub.com/xhcx/multi-function-barometer-based-o)，用的是一颗 BMP280。这次想在桌上放块墨水屏，平时看屋里的空气质量，拿出去还能当[海拔计](docs/altitude.md)用。结果画完板子一看，BMP280 倒是可以省了 (≧▽≦)

这张卡片叫 **山岚 InkCard**。侧面有个拨轮，按一下就能看过去一天的变化。往下拨一下是相框，再拨一下，小智就在这儿了。晚上还可以拿它看书。

## 为什么选 BME690

要保留海拔计，得先有气压。想看看关了一晚上窗户，屋里空气有什么变化，还要测温湿度和气体。刚好博世这颗 **BME690** 把这几样都做进了 **3.0 × 3.0 × 0.93 mm** 的封装里。翻到主板背面，TF 卡座和麦克风中间那一小块就是它。

[博世把它称作「全球最小的四合一空气质量传感器」](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors)。我用它还有个挺省事的地方，跟板上的六轴共用一组 I²C 就行。传感器按低功耗模式工作，三秒采一次，墨水屏可以等数值有变化再刷。[BME690 规格](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors/bme690) · [卡片的采样和刷新](docs/power.md)

![BME690 的四路读数及 BSEC 算法给出的 IAQ、等效 TVOC、估算 eCO₂ 和校准等级，固件示例](docs/assets/intro/bme690.jpg)

图里有好几个数，最容易弄混的是这三个。

- **79** 是博世 BSEC 算出的室内空气质量指数 **IAQ**，范围 0～500，越低越好。右侧的 **3/3** 是校准等级。
- **174 ppb** 是等效 TVOC。它和 IAQ 的单位、含义都不同。
- **824 ppm** 是估算的 eCO₂。要测实际的二氧化碳浓度，还得另加 CO₂ 传感器。板上也没有 PM2.5 传感器。

## 硬件

![ID62R 装配示意，从左到右为前壳、4.26 英寸墨水屏、主板与电池、带 NFC 天线的后壳](docs/assets/intro/assembly.jpg)

主板和电池一上一下，平铺在屏幕后面。后盖上那圈铜线是 NFC 天线。外壳按 ID62R 模型渲染，表面模拟 PA12 尼龙。

| 部件 | 这版用料 |
| --- | --- |
| 主控 | LC-OPEN-BK7258-MOD，8 MiB Flash，16 MiB PSRAM |
| 显示 | 4.26 英寸 EPD0426A02，SSD1677，竖屏 480 × 800 |
| 传感器 | BME690、QMI8658B 六轴 |
| 操作与存储 | 三向拨轮、TF 卡、FM11NT082C 动态 NFC 标签 |
| 外壳 | ID62R，合盖后约 73.2 × 125 × 8.5 mm |

<details>
<summary><strong>准备自己焊？先看元件位置和屏幕排线</strong></summary>

![PCB1 元件面，标出屏幕排线座、主控、拨轮、麦克风、BME690 和 TF 卡座](docs/assets/intro/board.jpg)

从背面看，USB 和拨轮在左侧，卡座在右侧。合盖前看看 U7 的进气口和麦克风的拾音孔有没有被挡住。屏幕排线折回后会盖住 H1，C40 的高度也会影响装配。先核对板号和选装表。

[装配顺序与上电检查](docs/oshwhub.md#主板和外壳) · [引脚定义](firmware/project/ap/board_pins.h) · [外壳模型](docs/enclosure.md) · [编译与烧录](docs/firmware.md)

</details>

## 拨轮怎么用

![五个固件页面，依次是空气质量、相框、小智助手、电子书和控制中心](docs/assets/intro/pages.jpg)

拨轮往里按就是中键。下面是默认翻页顺序，从空气页开始，往下拨一次就到相框。在空气页，**按住约一秒松开**进控制中心，**按住两秒**回空气页。

| 页面 | 到了这一页可以试试 |
| --- | --- |
| 01　空气质量 | 短按看[趋势](docs/trends.md)，上下拨换指标，再短按刷新，长按返回 |
| 02　我的相框 | 从安卓发一张照片，短按全屏。没插卡也能[临时显示](docs/frame.md#临时投屏)一张，重启清除 |
| 03　小智助手 | 连好 Wi-Fi，等笑脸出现，说「小智小智」。看到「正在听」再提问 |
| 04　电子书 | 短按进书架，上下拨选书，再短按打开。读正文时按两次中键调字号 |
| 05　控制中心 | 「功能」里有海拔计、电脑副屏和游戏。「设置」里能配对、改刷新方式和拨轮方向 |

**为什么刚开机曲线只有一个点？** 传感器每三秒采一次，趋势图每五分钟记一个点。连按几次刷新也不会多出几个点。等十分钟再看，第一笔和第三笔之间就有一小段曲线了。最多保留 288 个点，重启会重新积累。想留几天的记录，插 TF 卡看 `AIR2.CSV`，或者接入 HA。IAQ 显示「待稳定」时，可以先看温湿度，等校准等级恢复。

**想拿来看书**，关机断电后把[样书《雾线以北》](examples/reader/lighthouse.epub)复制到 FAT32 卡的 `BOOKS` 目录。进正文后按两次中键，短拨每次调 2 px，长拨调 4 px，范围 20～36 px。再按中键调行距和页边距。[阅读器](docs/reader.md)支持无加密的 EPUB、MOBI、AZW3。

**书封和照片**共用「设置 → 显示设置 → 默认图片」。要给某张照片单独换个效果，全屏时向上长拨，选「相框样式 → 图片算法」。我平时用柔和黑白，实验性的 16 灰有时还会留上一页的字。[对比图片效果](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb) · [刷新与清屏](docs/display.md)

## 第一次连接

![从控制中心进入设置、选择连接设备、蓝牙可发现、安卓搜索设备](docs/assets/intro/pairing.jpg)

1. 卡片在空气页，按住中键约一秒松开，进 **设置 → 连接设备**。看到「可发现」就可以搜了。约两分钟后会关闭，在「蓝牙配对」上按一下重新开。
2. 打开[安卓或 Windows 客户端](docs/clients.md)，也可以在电脑上用 Edge 或 Chrome 打开[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)。点「连接设备 → 蓝牙 → 搜索蓝牙设备」，选 **InkCard**。用数据线就选 USB 和对应串口。
3. 第一次连接，核对两边的**六位数字**，相同才在卡片上按中键。管理台读出固件版本就连上了。只看到「模拟预览」时，用的是示例数据。

![实机照片，左边手机和卡片上的 IAQ 都是 177，右边用拨轮玩叠峰 1024](docs/assets/intro/hands.jpg)

左图手机和卡片上都是 **177**。下次想碰一下就连，先在「功能 → NFC 标签 → 查看标签」看一眼原内容。确认可以覆盖，再写入[碰一碰入口](docs/clients.md#安卓碰一碰)。卡片留在「连接设备」，安卓手机解锁，打开 NFC 和蓝牙，贴近后盖。NFC 负责打开入口，传图走蓝牙。

## 小智接上了

![小智等待唤醒和正在听的两幅固件画面，附按键唤醒和文字模式入口](docs/assets/intro/xiaozhi.jpg)

先在卡片「连接设备 → Wi-Fi 配网」和安卓 App 的「Wi-Fi 配网」里把网络配好。回到空气页，向下拨两次。第一次看到绑定码，按屏幕提示完成绑定。

我觉得挺好玩的一点，是可以直接问它 **「屋里的空气怎么样？」** 小智调用[本机环境工具](firmware/project/ap/xz_mcp.inc)时，卡片会把这次用到的读数列在回答下面。看见「本机已发送」就能对着屏幕核对。刚开机 IAQ 还没出来，也可以先问温度。

在图书馆用的话，进「设置 → 小智设置」，把唤醒方式改成按键，再关掉语音播报。回到小智页按中键唤醒，看屏幕上的文字就行。[小智操作](docs/start.md#和小智说句话)

## Home Assistant

![配对和上报示意，左边是管理台回执示例，中间是卡片上的 Wi-Fi 上报开关](docs/assets/intro/home.jpg)

想看昨晚几点开始变闷，可以把 IAQ、温度和湿度放在同一张历史图里。配好以后，卡片自己通过 Wi-Fi 上报，电脑可以关掉。

1. **装集成。** 解压[集成 ZIP](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)。在 `configuration.yaml` 所在目录下，应能找到 `custom_components/inkcard/manifest.json`。重启 HA，刷新浏览器。
2. **取配对码。** 在 HA「设置 → 设备与服务 → 添加集成」搜 **InkCard**，选 Wi-Fi。**先复制 64 位配对码，再提交。** 这个码和蓝牙配对的六位数字用途不同。
3. **写入卡片。** 卡片连好家里的 Wi-Fi。用 USB 数据线接电脑，在 Windows 或网页管理台选 USB，进「设备设置 → Home Assistant → 上报配对与状态」。填 HA 的局域网地址，比如 `http://192.168.1.20:8123`，粘贴配对码，点「写入卡片」。
4. **开上报。** 在卡片「设置 → Home Assistant」打开「Wi-Fi 上报」，回空气页。等温湿度出来后，在管理台点「读取状态」。收到回执，再到 HA 看实体。

USB 供电时约一分钟一次，电池节能监测时约十分钟一次。HA 可看到 10 项数值和 2 项状态。历史从首次上报开始，卡里的旧日志另看。[支持的地址和常见问题](docs/home-assistant.md) · [集成源码](custom_components/inkcard)

## 自己动手改

![AIR2.CSV 第十列及合成数据生成的四小时 IAQ 曲线，缺测处断开](docs/assets/intro/airlog.jpg)

我写了个[单文件空气曲线页](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)，打开就有四小时的示例。拖入自己的 `AIR2.CSV`，在折线上移一下鼠标，就能看到同一时刻的温湿度和气压。下载这份 [HTML](web/public/air-log.html) 后，断网也能用。

想加一条校准等级曲线，在文件里搜 `const metrics`，把下面这行加在温度那一行的上方，保存刷新就有了。CSV 从第 1 列数，JavaScript 从 0 数，所以第 11 列写成 `r[10]`。

```js
['IAQ 校准等级', '级', r => r[10], 0],
```

- **改卡片**　从[采样和写日志](firmware/project/ap/badge_app.c)、[空气页](firmware/project/ap/air_view.inc)、[拨轮逻辑](firmware/project/ap/controller.c)入手。[构建步骤](docs/firmware.md)
- **改游戏**　先[玩三步挑战](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)。改 [summit.json](examples/summit/summit.json) 的 `tiles`，用 [igp.py](tools/igp.py) 打包。装到卡片要 4.1.4 起的显示固件和支持 IGP2 的管理端。[完整例子](docs/games.md)
- **改电脑端**　[InkMeter](docs/pc-monitor.md) 每两秒发一组电脑读数。先断开管理台蓝牙，在卡片「功能 → 电脑副屏」打开，再运行 `InkMeter.exe`。[设备协议](protocol) · [客户端构建](docs/clients.md)

气味分类我还没把采集、训练和实机验证完整跑通，先放在[实验记录](docs/lab.md)里。平时看空气质量直接用 BSEC，不用自己训练。[博世采集教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)

## 源码与许可

[固件](firmware) · [Windows](desktop) · [Android](android) · [网页](web) · [实板记录](docs/validation.md) · [Pages 构建](https://github.com/jasonBrom/BK7258-InkCard/actions/workflows/pages.yml)

自写代码采用 [MIT](LICENSE) 许可。Beken SDK、Bosch BSEC 和训练工具按各自许可获取。字体及其他组件见[固件声明](firmware/THIRD_PARTY.txt)和[桌面端声明](desktop/THIRD_PARTY.txt)。卡片只供日常观察，不能代替危险气体报警器。
