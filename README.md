[![山岚 InkCard，石墨色和尼龙原色两款 ID62R 外壳渲染图](docs/assets/intro/inkcard.jpg)](https://jasonbrom.github.io/BK7258-InkCard/)

<div align="center">

[**网页管理台**](https://jasonbrom.github.io/BK7258-InkCard/)　·　[试试拨轮](https://jasonbrom.github.io/BK7258-InkCard/wheel/)　·　[看空气曲线](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)　·　[复刻笔记](docs/oshwhub.md)　·　[第一次使用](docs/start.md)　·　[接入 HA](#home-assistant)　·　[自己动手改](#自己动手改)

</div>

上次拿地奇星做了个[多功能气压计](https://oshwhub.com/xhcx/multi-function-barometer-based-o)，用的是拆机的 BMP280。这回想在桌上放个看空气质量的小东西，打算把气压计也带上。挑完传感器，发现 BMP280 用不着了 (≧▽≦)

这张卡片叫 **山岚 InkCard**。正面一块 4.26 英寸的墨水屏。右手拿着，拇指正好够到侧面的拨轮。打开后盖，TF 卡座和麦克风之间那颗 U7 就是博世 BME690。

晚上关了窗，要是早上起来 IAQ 变高了，怎么知道是几点开始的？我把过去一天的曲线放在了中键上，拨轮往里一按就能看。退回首页，往下拨一下是相框，再拨一下就能问小智。

## 仓库索引

在仓库顶部选 **Code → Download ZIP** 下载源码。固件、安卓和 Windows 客户端都要自己编译。想先看卡片怎么用，打开上面的「试试拨轮」，照着黄色按钮走，手边没板子也能试。

| 想做什么 | 从这里开始 |
| --- | --- |
| 焊板、装外壳 | [元件位置与引脚](docs/oshwhub.md#主板和外壳) · [ID62R 尺寸与开孔](docs/enclosure.md) · [引脚定义](firmware/project/ap/board_pins.h) |
| 编译固件、第一次上电 | [构建与烧录](docs/firmware.md) · [固件源码](firmware) · [各版本实板记录](docs/validation.md) |
| 用手机或电脑连接 | [首次配对](#第一次连接) · [客户端构建](docs/clients.md) · [安卓](android) · [Windows](desktop) · [网页](web) |
| 试一试卡片上的功能 | [翻页和按键](#拨轮怎么用) · [小智](#小智助手) · [电脑副屏](docs/pc-monitor.md) · [叠峰 1024](docs/games.md) |
| 把读数接到自己的程序里 | [通信协议](protocol/README.md) · [Home Assistant 集成](custom_components/inkcard) · [空气记录网页源码](web/public/air-log.html) |

## 为什么选 BME690

做海拔计得留着气压。这次又想知道屋里多少度、湿度多大、空气里的气体有没有变化。BME690 一颗就能读齐，气体这一路拿到的是电阻值。

[博世官网](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors)称它为「全球最小的四合一空气质量传感器」。长宽各 **3 mm**，厚 **0.93 mm**，能和板上的六轴传感器共用一组 I²C。给排线和 TF 卡座留出位置，空出来的这一小块就够放它了。

开了窗，想看看读数往哪儿走，要隔多久才有下一笔？我在[固件里](firmware/project/ap/air.c)选了博世 BSEC 的低功耗模式，约 **3 秒** 采一次。墨水屏用不着每次跟着刷，趋势图隔 **5 分钟** 记一个点。用电池时，先把[刷屏和上报的间隔](docs/power.md)拉开。

![BME690 四路读数和 BSEC 计算结果，图中为固件示例](docs/assets/intro/bme690.jpg)

拿图里这次读数来说，温度 23.6 °C，相对湿度 51.0%，气压 1012.0 hPa，气体电阻 128.4 kΩ。那最大的 **79** 是哪儿来的？

**79** 是博世 BSEC 算出来的室内空气质量指数 **IAQ**，范围 0～500，越低越好。这次算出来是 78.6，首页取整显示 79，落在「良」这一档。旁边的 **3/3** 是校准等级。

我拿四小时的示例数据做了张图，叫[《两个 79 之间》](https://jasonbrom.github.io/BK7258-InkCard/wheel/curves.html#1)。开头和结尾，卡片上都是 79。点一下「峰值」，看看中间最高到了多少。

往下看，**174 ppb** 是等效 TVOC，**824 ppm** 是估算的 eCO₂。要知道屋里实际的 CO₂ 浓度，得另加 CO₂ 传感器。这块板也测不了 PM2.5。

[传感器规格](https://www.bosch-sensortec.com/zh/products/environmental-sensors/gas-sensors/bme690) · [BSEC 输出](firmware/project/ap/air.c) · [屏幕上的分档](firmware/project/ap/iaq_band.h)

## 硬件

![ID62R 装配图，从左到右为前壳、墨水屏、主板与电池、带 NFC 天线的后壳](docs/assets/intro/assembly.jpg)

屏幕背面，上半截放主板，下半截放电池。后盖上那一圈铜线是 NFC 天线。图里模拟的是 PA12 尼龙表面。

| 部件 | 这版用料 |
| --- | --- |
| 主控 | 立创 LC-OPEN-BK7258-MOD，8 MiB Flash，16 MiB PSRAM |
| 墨水屏 | EPD0426A02，SSD1677，4.26 英寸，竖放 480 × 800 |
| 传感器 | BME690、QMI8658B 六轴 |
| 拨轮、存储、NFC | SLLB510100、TF 卡、FM11NT082C 动态标签 |
| 主板和外壳 | PCB1 配 ID62R，合盖约 73.2 × 125 × 8.5 mm |

<details>
<summary><strong>合盖前先看这根排线</strong></summary>

![PCB1 元件面，标出屏幕排线座、主控、拨轮、麦克风、BME690 和 TF 卡座](docs/assets/intro/board.jpg)

从背面看，USB 和拨轮在左，卡座在右。屏幕排线一折回来，正好盖住 H1，C40 也占着这块地方。先看[这版板子的装配说明](docs/oshwhub.md#主板和外壳)，再决定哪些焊盘留空。粘泡棉时把 U7 的进气口和麦克风的拾音孔让出来。

仓库里的 [GLB](web/src/id62r.glb) 供管理台预览。打印要用匹配板号的原尺寸 STEP 或 STL，详见[外壳说明](docs/enclosure.md)。

</details>

## 拨轮怎么用

![按默认方向依次翻到空气质量、我的相框、小智助手、电子书和控制中心](docs/assets/intro/pages.jpg)

拨轮往里按就是中键。从空气页往下拨，按图上的顺序翻页。**想进设置，往上短拨一次就到了齿轮。** 按住中键约一秒松手也能进控制中心，光标先停在「功能」。按满两秒会回空气页。这里按出厂方向写。

| 页面 | 常用操作 |
| --- | --- |
| 01　空气质量 | 短按看[趋势](docs/trends.md)，上下拨换指标，短按刷新，长按返回 |
| 02　我的相框 | 短按全屏。没插 TF 卡也能从安卓[临时投一张照片](docs/frame.md#临时投屏)，重启清除 |
| 03　小智助手 | 配好 Wi-Fi，等笑脸出现，喊「小智小智」。看到「正在听」再问 |
| 04　电子书 | 短按打开。多本时先上下拨选书，再按一次。看正文时先按中键进菜单，再按一次调字号 |
| 05　控制中心 | 「功能」里有海拔计、电脑副屏、游戏等。「设置」里能配对、选刷新方式、改拨轮方向 |

**刚开机，图上怎么只有一个点？** 多按几次中键只是重画一下。记下第一个点，过十分钟再来，正常就有三个点了。上下拨能换到温度、湿度、气压，看看哪条线先动。

卡片保留最近 24 小时内的记录，最多 288 个点，重启后从头记。想多留几天就看 TF 卡上的 `AIR2.CSV`，也可以接入 HA。用电池看书时，留意[长时阅读会暂停监测](docs/power.md)。

**想试一下阅读器**，先关机并断开 USB 和电池供电。用读卡器把[《雾线以北》](examples/reader/lighthouse.epub)放进 FAT32 卡根目录的 `BOOKS` 文件夹，安全弹出后装回。字号从 20 到 36 px，短拨调 2 px，长拨调 4 px。再按中键调行距和页边距。[阅读器](docs/reader.md)支持无加密的 EPUB、MOBI、AZW3。

书封和相框都可以跟着「设置 → 显示设置 → 默认图片」走。只想改相框，全屏看图时向上长拨，进「相框样式 → 图片算法」。每张 BKG4 用各自的预设就选「按文件」。我平时用柔和黑白。实验性的 16 灰有时还会留下上一页的字。[看同一张图的几种效果](https://jasonbrom.github.io/BK7258-InkCard/compare.html#thumb) · [刷新与清屏](docs/display.md)

## 第一次连接

![从控制中心进设置，选连接设备，看到可发现后用安卓搜索](docs/assets/intro/pairing.jpg)

1. **卡片**　从空气页向上短拨，按中键进「设置」，再按一下进「连接设备」。看到「可发现」就可以搜了。约两分钟后窗口关闭，在「蓝牙配对」上按一下可重新打开。
2. **手机或电脑**　打开[山岚随行或 Windows 客户端](docs/clients.md)，点「连接设备 → 蓝牙 → 搜索蓝牙设备」，选 InkCard。电脑也可以用 Edge 或 Chrome 打开[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)。走数据线就选 USB 和相应串口。
3. **核对六位数字**　两边一样才在卡片上短按中键。第一次配对成功，卡片自己回到空气页。等管理台读出固件版本再看实时数据。还写着「模拟预览」时，看到的是示例。

![实拍，手机和卡片的 IAQ 都是 177，右图用拨轮玩叠峰 1024](docs/assets/intro/hands.jpg)

左边这张是手机刚跟上卡片读数的时候，两边都是 **177**。下次想碰一下就连，先在「功能 → NFC 标签 → 查看标签」看一眼原内容。确认可以覆盖，写入[碰一碰入口](docs/clients.md#安卓碰一碰)。卡片留在「连接设备」，安卓手机解锁，打开 NFC 和蓝牙，贴近后盖。碰一下负责打开入口，照片和书走蓝牙。

## 小智助手

![等待唤醒和正在听，右边为小智设置](docs/assets/intro/xiaozhi.jpg)

**手机都连上了，为什么小智还没联网？** 刚才连的是蓝牙。小智还要用家里的 [2.4 GHz Wi-Fi](docs/clients.md#让卡片连上路由器)。

1. 在安卓 App 点「断开连接」。卡片进「设置 → 连接设备 → Wi-Fi 配网」，手机也点「Wi-Fi 配网」，扫描并选中卡片。
2. 两边会再出现一组六位数。对得上，先按卡片中键，再在手机上点「号码一致，继续」。填好网络名和密码，点「加密发送到卡片」。
3. 卡片拿到局域网地址，回空气页向下拨两次。头一次用小智，看到绑定码就按屏幕提示绑定。

看见笑脸，喊一声 **「小智小智」**。等它张嘴，再问 **「屋里的空气怎么样？」** 回答下面写着「本机已发送」时，就能核对[这次发给小智的读数](firmware/project/ap/xz_mcp.inc)。刚开机 IAQ 还在「待稳定」，可以先问温度。

不方便出声播报时，把「设置 → 小智设置 → 语音播报」关掉。也可以把唤醒方式改成按键，回小智页按中键再说话。[绑定和操作](docs/start.md#和小智说句话)

## Home Assistant

![管理台回执与卡片 Wi-Fi 上报开关，地址和计数是示例](docs/assets/intro/home.jpg)

想知道昨晚几点开始闷，我会在 HA 里把 IAQ、温度和湿度放到一起看。配好以后，卡片走 Wi-Fi 自己上报。用来写入配对码的电脑可以关了，运行 HA 的那台机器要开着。

1. 解压[集成 ZIP](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)，把里面的 `custom_components/inkcard` 放到 HA 配置目录下的 `custom_components` 里。从 `configuration.yaml` 所在目录往下找，应有 `custom_components/inkcard/manifest.json`。重启 HA，刷新浏览器。
2. 在 HA「设置 → 设备与服务 → 添加集成」搜 InkCard，选 Wi-Fi。**先复制 64 位配对码，再提交。** 蓝牙的六位数字只用来核对设备。
3. [给卡片配好家里的 Wi-Fi](docs/clients.md#让卡片连上路由器)。管理台选 USB，进「设备设置 → Home Assistant → 上报配对与状态」。填 HA 局域网地址，例如 `http://192.168.1.20:8123`，粘贴配对码，点「写入卡片」。
4. 在卡片「设置 → Home Assistant」打开「Wi-Fi 上报」。回空气页等温湿度出来，在管理台点「读取状态」。看到回执再去 HA 看实体。

接着 USB 时约每分钟上报一次，电池节能监测时约每 10 分钟一次。完整的一组有 10 项数值和 2 项状态。历史从首次上报开始，老记录看 TF 卡。[安装与排查](docs/home-assistant.md)

## 自己动手改

![四小时的合成示例数据，曲线在缺测处断开](docs/assets/intro/airlog.jpg)

我把[空气曲线](https://jasonbrom.github.io/BK7258-InkCard/air-log.html)写在了[一个 HTML 文件](web/public/air-log.html)里。下载到电脑，断网也能用。手边没卡片，可以直接改页面自带的四小时示例。

比如，刚开机那段时间，IAQ 的校准等级什么时候到 3？用文本编辑器搜 `const metrics`，在温度那行上面加一行，保存，刷新。

```js
['IAQ 校准等级', '级', r => r[10], 0],
```

点「看示例」，选新增的「IAQ 校准等级」。移到第 45 分钟，正好升到 3 级。这是示例数据，自己的卡片要看实际记录。把 `AIR2.CSV` 拖进网页就能换。校准等级在第 11 列，数组从 0 开始，所以写 `r[10]`。

- 改卡片里的页面，先看[页面绘制](firmware/project/ap/ui.c)、[空气页数据](firmware/project/ap/air_view.inc)、[采样与记录](firmware/project/ap/badge_app.c)和[拨轮逻辑](firmware/project/ap/controller.c)。
- 给游戏换个开局，先[试试最后三步](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)，再改 [summit.json](examples/summit/summit.json) 的 `tiles`，用 [igp.py](tools/igp.py) 打包。装到卡片要 4.1.4 或更新的显示固件和支持 IGP2 的管理端。[自己出题](docs/game-prompt.md)
- 想让它显示电脑负载，断开管理台的蓝牙，进「功能 → 电脑副屏」，运行 `InkMeter.exe`，默认每两秒发一组。[采样程序](desktop/cmd/inkmeter)

## 源码与许可

气味分类还在试。采集、训练、换一份样品上板验证，我还没把这几步完整跑通，单独记在[实验笔记](docs/lab.md)里。日常看 IAQ 用 BSEC 就行。[博世采集教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)

自写代码采用 [MIT](LICENSE) 许可。Beken SDK、Bosch BSEC 和训练工具按各自许可获取。字体和其他组件见[固件声明](firmware/THIRD_PARTY.txt)和[桌面端声明](desktop/THIRD_PARTY.txt)。[Pages 构建记录](https://github.com/jasonBrom/BK7258-InkCard/actions/workflows/pages.yml)

山岚供日常观察室内空气变化，不能代替危险气体报警器。
