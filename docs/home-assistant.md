# 把山岚接入 Home Assistant

先用安卓手机给卡片[配好家里的 2.4 GHz Wi-Fi](clients.md#让卡片连上路由器)。卡片和 Home Assistant（HA）要能在局域网里互相访问。写入配对码时还要一根 USB 数据线。

显示固件需 4.0.31 或以上，集成需 1.1.0 或以上。[旧版蓝牙](#旧版卡片) · [收不到数据时](#收不到数据时)

## 安装集成

[下载 InkCard 集成](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip)，解压后把 `inkcard` 文件夹放进 HA 配置目录下的 `custom_components`。已有旧版先单独备份，保留其他集成。

从 `configuration.yaml` 所在目录看，应当能找到 `custom_components/inkcard/manifest.json`。注意文件夹别多套一层。重启 HA，刷新浏览器。

## 用 Wi-Fi 上报

### 在 HA 里添加这张卡

打开「设置 → 设备与服务 → 添加集成」，搜索 **InkCard**。在「连接山岚」选 **Wi-Fi**，点「提交」。**下一页先复制 64 位配对码，再点提交**。配对码只显示一次，别把它发给别人。

![在设备与服务里搜索 InkCard](assets/replica/ha-add.png)

<img src="assets/replica/ha-wifi.png" width="520" alt="连接山岚，选择 Wi-Fi">

### 在电脑上写入地址和配对码

1. 用数据线连接电脑。打开 Windows 客户端或桌面版 Edge、Chrome 的[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)，在「连接设备」选择 USB 并按提示授权。
2. 进入「设备设置 → Home Assistant → 上报配对与状态」。填 `http://局域网IPv4地址:端口`，默认端口 8123。不要带仪表盘路径。
3. 粘贴刚复制的整串配对码，点「写入卡片」。手机配网时核对的六位数不能填在这里。若显示「替换配对」，保存后旧配对会失效。

<img src="assets/replica/ha-form.png" width="600" alt="管理台的 HA 地址和配对码输入框">

### 回到卡片打开上报

写入配对后，上报开关默认关闭。结束采集，回空气页向上拨一次，按中键进入「设置 → Home Assistant」，打开「Wi-Fi 上报」，再回空气页。[跟着拨轮操作](https://jasonbrom.github.io/BK7258-InkCard/wheel/#home)

### 到哪里看有没有报成功

第一次接入，我一般先插着 USB。等 HA 设备页的温湿度有了更新，就可以关掉管理台。以后卡片自己走 Wi-Fi 上报，HA 主机保持在线就行。 在管理台点「读取状态」，也能对照设备编号和「上次成功」。刚接入时先看温湿度，IAQ 要等传感器稳定。

![Home Assistant 里的 InkCard 设备、传感器和诊断信息](assets/replica/ha-result.png)

### 电池上怎么用

USB 供电约每分钟报一次，电池选「节能监测」约每十分钟一次。低电量、气味采集或[长时阅读](power.md)期间可能暂停。HA 每次收到的是最新一笔，断网期间的历史记录要去 TF 卡上看 [AIR2.CSV](trends.md)。

### 隐私和换机

- 只在可信局域网用私有 IPv4 和 HTTP。域名、HTTPS 和带路径的代理不适用。请勿将端口开放到公网。
- HA 自动注册[本地 Webhook](https://www.home-assistant.io/docs/automation/trigger/#webhook-trigger)，无需长期访问令牌。求助时遮住配对码、密码和令牌。
- 临时停用只需关卡片上的上报开关。换手机看 HA 无需重新配对。换 HA 主机或移除卡片时，先备份原有自动化，再用 USB 移除或更换配对。

### 收不到数据时

| 现象 | 先看这里 |
| --- | --- |
| 搜不到 InkCard 或没有 Wi-Fi 选项 | 检查 ZIP 没有多套一层文件夹，`manifest.json` 版本至少为 1.1.0。重启 HA 后刷新网页 |
| 管理台没有输入框 | 在 Windows 或网页端用已授权的 USB 连接，展开「上报配对与状态」。模拟预览不能写入真机 |
| 卡片显示「未配对」 | HA 添加集成后，还要用 USB 把地址和配对码写到卡片上，再到卡片上开启上报 |
| 一直「等待上报」 | 写完配对后检查卡片的「Wi-Fi 上报」开关。结束采集或管理窗口，退出长时阅读，回空气页。接 USB 等一分多钟，再点「读取状态」看上次成功时间 |
| 提示检查 Wi-Fi 或网络 | 检查卡片连的是家里路由器，核对服务器地址、8123 端口及访客网络隔离设置 |
| 提示检查地址、配对码或未收到回复 | 先看 HA 条目是否提交、集成是否加载，再比对设备编号。能打开 HA 首页只能说明浏览器能访问这个地址 |
| 原先有数，后来显示不可用 | 看最后一笔的供电状态。USB 下 150 秒、电池下 22 分钟没有新数据就会过期。HA 刚重启也要等下一笔。刚拔线时，上一笔可能仍标着 USB |
| 温湿度正常，气体读数缺项 | 先看卡片上的 IAQ 和[校准等级](iaq.md)。预热、气体扫描、散热和校准都会影响气体数据。下次有效上报会恢复 |

## 旧版卡片

到了 4.1，卡片给 HA 上报只走 Wi-Fi。手机和电脑照常用蓝牙连接。新版集成还能收旧卡原先的 InkCard 广播。

如果手边还有 4.0.17 至 4.0.31 的旧卡，原先启用的 InkCard 广播需要 [Bluetooth](https://www.home-assistant.io/integrations/bluetooth/) 适配器或代理，三组数据轮流发送，各自超过 90 秒就会失效。BTHome 广播交给 HA 的 [BTHome](https://www.home-assistant.io/integrations/bthome/) 接收。这两种旧广播都未加密。升级到 4.1 后，原有的蓝牙实体会停止更新。确认新的 Wi-Fi 实体有读数再调整自动化。

## 完整数据里有什么

共 12 个实体。温度、湿度、气压、气体电阻、IAQ、校准等级、等效 TVOC、eCO₂、参考海拔和电池电压为数值。USB 供电与正在充电是两个独立状态。集成不读取 TF 文件、录音或模型。

## 自行打包和复测

在仓库根目录用 Python 3.11 或更新版执行。第一条命令打包固定文件，不带缓存和用户配置。第二条会调用 GCC 编译一段固件测试代码，建议在装好 GCC 的 Linux 环境运行。

```sh
python tools/package_home.py InkCard-Home-Assistant.zip
python tests/home_assistant/test_protocol.py
```

- 只读核对旧版三组字段，已有 USB 配对时运行 `uv run firmware/tools/ink_home.py`。这条命令不会打开蓝牙广播。
- 准备一套独立的 Home Assistant Core 测试环境，运行 `python tests/home_assistant/test_runtime.py`。
- 在 Linux 安装 GCC，设置 `SDK_DIR`，或把 `MBEDTLS_ROOT` 指到 SDK 所带的 mbed TLS 源码。运行 `python tests/home_assistant/check_wifi.py` 会重新打包，编译卡片的发送代码，在回环地址运行 HA，并检查重启后实体编号能否对上。测试在本机完成。

集成目录参考 [vectorming 的插件开发简明指南](https://bbs.hassbian.com/thread-25696-1-1.html)。蓝牙部分见 [Home Assistant 蓝牙开发文档](https://contributors.home-assistant.io/core/integrations/bluetooth/)，两套数据格式见[协议](../protocol/README.md)。
