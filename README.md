<div align="center">

<img src="docs/assets/inkcard.png" width="100%" alt="山岚 InkCard 的空气页与相框，三维示意">

# 山岚 · InkCard

**BK7258、BME690 和一块 4.26 英寸墨水屏**

[在线管理台](https://jasonbrom.github.io/BK7258-InkCard/)　·　[编译和烧录](docs/firmware.md)　·　[连接卡片](docs/clients.md)　·　[气体实验室](docs/lab.md)　·　[实测记录](docs/validation.md)

</div>

我想让桌面上这块屏平时显示空气质量，拨一下就能看照片。后来在给 BME690 做气味实验时，发现把电脑一直连在旁边很麻烦，于是给它加了一个能独立工作的记录器。

现在可以把采集任务交给卡片，带到别的房间，半小时后再拿回来。原始读数、采集参数、漏掉的周期都能查。想知道一个模型能不能用，也可以留一组新样品，在卡片和电脑上分别跑一遍。

## 先玩一下

打开[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)，试试拖动卡片、切换相框、[处理书封](https://jasonbrom.github.io/BK7258-InkCard/#reader)或[玩一局熄灯时刻](https://jasonbrom.github.io/BK7258-InkCard/#games)。模拟预览使用示例读数。不登录账号、不接硬件也能用这些功能。

![山岚管理台模拟预览，左侧是环境数据，右侧是与页面联动的模型](docs/assets/console.png)

| 客户端 | 连接 | 适合做什么 |
| --- | --- | --- |
| [Windows x64](desktop) | USB、蓝牙、Wi-Fi | 管理设备和 TF 卡、OTA、按实物整理样本、训练和独立验证 |
| [原生 Android](android) | USB Host、蓝牙、Wi-Fi、NFC 入口 | 一碰连接、读写标签、传相片和书、采集、导入模型、OTA |
| [Web](web) | Web Serial、Web Bluetooth | 看实时数据、控制页面、转换和传输文件、管理采集任务、核对升级包 |

Windows 和网页共用一套 React、daisyUI 和 Three.js 界面。桌面外壳用 MyGo。Android 用原生 Java 和 Canvas。浏览器支持的接口因平台而异，安装固件请用原生客户端。各端的权限、编译命令和功能差异见[客户端说明](docs/clients.md)。

## 卡片怎么用

![开机标志、空气首页、控制中心和功能目录，来自固件渲染测试](docs/assets/navigation.png)

- 向下拨是下一页，向上拨是上一页。从空气首页向下依次是相框、小智、电子书、控制中心。
- 短按中键进入或确认。在首页长按约 1 秒打开控制中心，子页长按返回，按住约 2 秒回首页。
- 「功能」里有气体识别、海拔计、NFC 标签和游戏。海拔计可以输入已知海拔或海平面气压，重启后保留参考值。
- 「设置」里能配网、授权设备、开启临时直连、修改刷屏和语音选项。家庭助理使用 BTHome v2，默认关闭。
- 相框内置两张图。正文从 TF 读取，没有书会提示缺少文件。游戏库初始为空。

![海拔计、相框、安装后的游戏、家庭助理](docs/assets/features.png)

第一次配对，在卡片打开「设置 → 设备管理」，在客户端选连接方式，核对两端六位数字后按中键。找不到同一路由器下的卡片，可以使用 4.0.2 的[临时直连](docs/clients.md#不经过路由器临时直连)。直连期间小智等联网服务会暂停。

## 几个值得单独说的地方

### 气体识别

BME690 每次按十个加热步骤采一条指纹。卡片可以保存原始 CSV，电脑可以把它们整理成 Bosch BME AI-Studio 的训练文件，也可以训练本地分类器。两个相邻周期很可能来自同一件样品。要看实际效果，请用另一批实物或另一天的记录验证。

首页的 IAQ 是室内气体指数。TVOC 和 eCO₂ 是算法等效值。卡片没有颗粒物或独立 CO₂ 探头。扫描气味时空气监测会暂停，恢复时保留值和新读数分开处理。[采集、训练和模型写入](docs/lab.md)

### 一款游戏只占 256 字节

[熄灯时刻](examples/lights)有六关。移动光标、落子时才更新画面，使用屏幕原厂局刷就能玩。可以把 [G00.IGP](examples/lights/G00.IGP) 放到 FAT32 卡根目录，也可以在管理台写入空槽。开发新关卡只需要改规则和棋盘数据。

[写自己的游戏](docs/games.md)　·　[交给 AI 的提示词](docs/game-prompt.md)　·　[规则编译器和求解器](tools/igp.py)

### 接入 Home Assistant

打开「设置 → 家庭助理」的广播，在支持蓝牙接收的 Home Assistant 上通过 [BTHome](https://www.home-assistant.io/integrations/bthome/) 发现卡片。当前上报温度、湿度、气压和电压。广播未加密，附近的接收器也能看到。配对、传输或数据过期时相应数据上报会暂停，详见[验证说明](docs/validation.md)。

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
