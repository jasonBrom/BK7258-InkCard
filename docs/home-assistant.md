# 把山岚接入 Home Assistant

想在家里的面板上看温湿度、气压和电压，直接选 **BTHome**。想把 IAQ 和气体电阻画在同一条时间轴上，选 **InkCard**，它还会带上校准等级和供电状态。两种方式都通过低功耗蓝牙在本地传送，卡片可以关掉 Wi-Fi。

[下载 InkCard 集成 ZIP](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip) · [查看源码](../custom_components/inkcard) · [查看测试范围](validation.md)

<img alt="卡片上的完整数据、基础数据和关闭广播选项" src="assets/screens/home_assistant.png" width="276">

## 第一次安装

1. 卡片用 **4.0.17 或更新**的显示固件。Home Assistant 需要启用 [Bluetooth](https://www.home-assistant.io/integrations/bluetooth/)，并能通过本地适配器或代理收到卡片的蓝牙广播。
2. 在 Home Assistant 配置目录解压上面的 ZIP。确认 `configuration.yaml` 旁边有 `custom_components/inkcard/manifest.json`。已有其他自定义集成时只合并 `inkcard` 这个子目录。更新前先备份旧的 `inkcard`。
3. 重启 Home Assistant。卡片在空气首页长按中键约 1 秒，进入「控制中心 → 设置 → Home Assistant」，选「InkCard　完整数据」，按中键开启。退出设备管理、配对和传输页面，回到空气首页。
4. 打开「设置 → 设备与服务」，在发现卡片里点 InkCard 并确认。也可以点「添加集成」，搜索 **InkCard**，从刚收到广播的卡片里选一张。有多张时用地址末六位区分。
5. 等约半分钟，让三组数据都到齐。打开设备页，先看温湿度和 USB 状态。刚开机时 IAQ、TVOC 和 eCO₂ 可能要再等一会儿。

**两种广播都未加密，附近接收器能读到数值。** 出厂默认关闭，固件升级保留原选择。管理台只能提出开启请求，仍需在卡片上确认。要停用，选「关闭广播」。从 Home Assistant 删除设备只会停止接收，卡片还会继续发。

如果只用基础数据，可以跳过第 2 步和重启，卡片选择「BTHome　基础数据」，在 Home Assistant 里添加内置的 [BTHome](https://www.home-assistant.io/integrations/bthome/)。一张卡一次只发一种格式。

## 完整数据里有什么

| 实体 | 单位或状态 | 读数的含义 |
| --- | --- | --- |
| 温度、相对湿度、气压 | °C、%、hPa | 和卡片采用同一份环境读数。气压为本地测量值 |
| 估算海拔 | m | 按卡片保存的气压基准换算，随天气和参考值变化 |
| 气体电阻 | kΩ | 来自 BME690，传送分辨率 10 Ω |
| 室内空气质量指数 IAQ | 0～500 | Bosch 算法在当前基线下给出的室内指数 |
| IAQ 校准等级 | 0～3 | 预热时可能为 0。看趋势时可以把它和 IAQ 放在一起 |
| TVOC 等效值 | ppb | 算法估计，不能用于区分具体化合物 |
| eCO₂ 估算值 | ppm | 由气敏数据估算。独立 CO₂ 传感器的读数应另行保留 |
| 电池电压 | V | 电池采样有效时才上报 |
| USB 供电、正在充电 | 开或关 | 插着线和正在充电是两个单独的状态 |

共 10 个数值实体和 2 个二元实体。集成只接收环境与供电数据，不读取 TF 文件、录音或气体分类模型，也不能管理卡片。Home Assistant 的历史记录从收到广播后开始，不会补传离线时的 TF 日志。

## 为什么有的数字慢几秒

InkCard 把数据分三组发送，依次是温湿度和供电、空气指数和估算值、电压和气阻等。USB 供电每 4 秒换一组，电池供电每 8 秒换一组，一轮约 12 或 24 秒。BTHome 基础数据约 10 秒更新一次。这些都是更新载荷的间隔，实际收到的时间还受距离和丢包影响。

- **只有温湿度**。先在卡片上看 IAQ 是否就绪。气体扫描、散热和重新校准都会影响可用性。集成将缺测标为不可用，保留真实的零值。
- **一直没发现**。短按检查卡片上显示的是「InkCard 已开启」。先结束设备管理、OTA 或采集，靠近接收器等一轮。若 BTHome 能发现而 InkCard 不行，检查代理能否转发 128 位 Service Data，类型 `0x21`。
- **有时断一段**。各组独立计时，90 秒没更新就过期。重复广播、过期缓存和另一张卡的报文不会给旧数据续期。若收到气体无效的气候帧，先前的气体结果立即失效。
- **想边看书边记录**。打开环境广播后，[长时阅读](power.md)会保持传感器工作。关闭广播后才能让气体加热器随书页停用。

## 检查和自行打包

已有 USB 配对的电脑可以在仓库根目录执行 `uv run firmware/tools/ink_home.py`。它读取卡片为同一次采样生成的三帧，用集成自己的解码器输出读数，不打开广播。它能核对数值和单位，不能测蓝牙覆盖。

在 Python 3.11 或以上的环境运行 `python tools/package_home.py InkCard-Home-Assistant.zip` 可以从源码打包。脚本只取固定清单里的文件。通过独立主机验证时使用 GCC 和 `python3 tests/home_assistant/test_protocol.py`，另可在装有 Home Assistant Core 的测试环境运行 `python3 tests/home_assistant/test_runtime.py`。后者创建临时实体注册表，测试发现、手动添加、过期和卸载。测试版本和实板范围见[验证记录](validation.md)。

集成目录的组织参考了 [vectorming 的插件开发简明指南](https://bbs.hassbian.com/thread-25696-1-1.html)。设备发现和被动接收按 [Home Assistant 蓝牙开发文档](https://contributors.home-assistant.io/core/integrations/bluetooth/) 实现。广播布局见[协议](../protocol/README.md)。
