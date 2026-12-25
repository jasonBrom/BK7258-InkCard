# 把山岚接入 Home Assistant

桌上有 Wi-Fi，Home Assistant 主机没有蓝牙，可以让卡片定时把读数送过去。卡片平时靠电池工作，附近又有蓝牙代理，选蓝牙能更快看到变化，也省去反复连接路由器的开销。

[下载 InkCard 集成 ZIP](https://jasonbrom.github.io/BK7258-InkCard/InkCard-Home-Assistant.zip) · [查看源码](../custom_components/inkcard) · [查看测试范围](validation.md)

| 接法 | 需要什么 | 一轮读数 |
| --- | --- | --- |
| Wi-Fi | 显示固件 4.0.31 起、InkCard 集成 1.1.0 起、首次配对用 USB | 12 项。USB 约 1 分钟，电池约 10 分钟 |
| InkCard 蓝牙 | 显示固件 4.0.17 起、InkCard 集成、蓝牙接收器或代理 | 12 项。USB 约 12 秒，电池约 24 秒 |
| BTHome 蓝牙 | Home Assistant 内置的 [BTHome](https://www.home-assistant.io/integrations/bthome/) 和蓝牙接收器或代理 | 温湿度、气压、电压，约 10 秒 |

## 安装集成

用 BTHome 可以跳到下方的蓝牙步骤。另两种方式共用一份安装包。

1. 找到 Home Assistant 存放 `configuration.yaml` 的目录。使用 Samba 的话，一般就是 `config` 共享。
2. 在电脑上解压 ZIP。将里面的 `custom_components/inkcard` 整个文件夹放进配置目录下的 `custom_components`。更新前把旧的 `inkcard` 备份到配置目录外，其他集成保留原样。
3. 确认下面的层级。重启 Home Assistant，刷新浏览器，打开「设置 → 设备与服务 → 添加集成」，搜 **InkCard**。不用改 YAML。

```text
config/
├── configuration.yaml
└── custom_components/
    └── inkcard/
        ├── manifest.json
        ├── __init__.py
        ├── wifi.py
        ├── translations/
        └── …
```

## 用 Wi-Fi 上报

1. 让卡片先[连上家里的路由器](clients.md)。确认卡片所在的网络能访问 Home Assistant。建议给服务器保留固定的局域网地址。
2. 在 Home Assistant 添加 **InkCard**，选 **Wi-Fi**。**先复制 64 位配对码，再点提交**。这时设备列表会出现 `InkCard Wi-Fi` 加六位编号，等第一份数据到达前，实体显示「不可用」。
3. 用 USB 数据线连接卡片。打开新版 Windows 管理台或桌面版 Chrome / Edge 的[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)，在「连接设备」选 USB 并完成授权。
4. 打开「设备设置 → Home Assistant · WI-FI」。填 **Home Assistant 的地址**，例如 `http://192.168.1.20:8123`，粘贴配对码，点「写入卡片」。写完会核对配对编号，上报开关仍然关闭。
5. 退出临时直连、设备管理和采集任务。卡片从空气主页长按中键约 1 秒，进「控制中心 → 设置 → Home Assistant」，选 **04 Wi-Fi 上报**，短按中键开启。保持 USB 供电，等卡片显示「上报成功」。
6. 在管理台点「读取状态」，核对六位编号、回执次数和上次成功时间。Home Assistant 设备页先看温湿度和 USB 状态，气体项目等传感器就绪。成功后可关掉管理台、拔掉 USB，卡片会独立上报。

<p>
<img src="assets/screens/ha_console.png" width="400" alt="管理台的 Wi-Fi 配对入口和上报回执，示例地址">
<img src="assets/screens/ha_wifi.png" width="263" alt="卡片的 Wi-Fi 上报开关及成功提示">
</p>

图中地址、设备编号和计数是演示数据，实际操作时填自己服务器的地址。

### 电池上怎么用

在「设置 → 电池与续航」选择 **节能监测**，只用 Wi-Fi 时可以在 Home Assistant 菜单里选「03 关闭广播」。两个开关独立，同时接入两种方式会在 HA 里出现两套设备。

卡片每次只上报最新的一份有效采样，收到对应的回执就释放这次联网请求。连接路由器和收发数据合计给 15 秒，连续失败会延长间隔。电池低压、长时阅读已经暂停监测、临时直连、配网或采集占用期间会让路。接 USB 或开启持续联网时，其他功能也可能让 Wi-Fi 保持连接。详见[电池与续航](power.md)。

### 隐私和换机

- 仅支持可信局域网内的 HTTP 服务。填私有 IPv4 地址，最后一段为 1～254，可带端口，默认 8123。域名、HTTPS、反向代理子路径和公网地址暂不支持。不要为此把端口开放到公网。
- 每张卡单独配对。读数用 AES-GCM 加密，接收端校验一次性请求，卡片核对回执。网络上仍能看到地址、请求时机和路由编号。HA 的配置备份和卡片存储里有配对材料，请妥善保存。不要把配对码、密码、令牌发到聊天或问题报告。
- 临时停用可在卡片上关「04 Wi-Fi 上报」。彻底移除时，USB 连接管理台点「移除配对」，再从 HA 删除对应的 Wi-Fi 条目。这样会保留路由器配网。丢失配对码可删除旧条目，重新添加并写入新码。删除 HA 条目会影响原有实体与自动化，先记下它们。
- Wi-Fi 用的是 HA 本地 [Webhook](https://www.home-assistant.io/docs/automation/trigger/#webhook-trigger)，由集成自动注册。无需 MQTT、手写自动化或 HA 长期访问令牌。

### 收不到数据时

| 现象 | 先看这里 |
| --- | --- |
| 搜不到 InkCard 或没有 Wi-Fi 选项 | 检查 ZIP 没有多套一层文件夹，`manifest.json` 版本至少为 1.1.0。重启 HA 后刷新网页 |
| 管理台没有输入框 | 检查卡片版本和管理台版本。用已授权的 USB 数据连接，退出演示模式 |
| 显示「未配对」 | 在管理台核对地址，写入后再用卡片中键开启。只在 HA 添加集成还不能上报 |
| 一直「等待上报」 | 先结束管理窗口或采集，确认监测已经恢复。首次验证建议接 USB |
| 提示检查 Wi-Fi 或网络 | 检查卡片连的是家里路由器，核对服务器地址、8123 端口及访客网络隔离设置 |
| 提示检查地址、配对码或未收到回复 | 检查 HA 条目已经提交、编号相同、集成加载成功。普通网页能打开还不能确认配对成功 |
| 突然显示不可用 | 最后一份上报为 USB 供电时，超过 150 秒未更新会过期。电池供电为 22 分钟。重启 HA 后也会等待新数据 |
| 温湿度正常，气体读数缺项 | 先看卡片上的 IAQ 和校准等级。预热、气体扫描、散热和校准都会影响气体数据。下次有效上报会恢复 |

## 用蓝牙广播

<img alt="卡片上的 InkCard 蓝牙广播、BTHome 和 Wi-Fi 选项" src="assets/screens/home_assistant.png" width="258">

1. 在 HA 启用 [Bluetooth](https://www.home-assistant.io/integrations/bluetooth/)，确认本地适配器或代理能收到卡片广播。卡片进入「控制中心 → 设置 → Home Assistant」。
2. 完整数据选「InkCard」，基础数据选「BTHome」。按中键开启，退出设备管理、配对和传输，回到空气主页。
3. 在 HA 的「设置 → 设备与服务」中确认发现的卡片。也可以添加 InkCard，选最近广播的卡片地址。多张卡用地址末六位区分。

**两种蓝牙广播都未加密**，附近接收器可以读到数值。广播默认关闭，升级会保留原选择。要停用，在卡片上选「03 关闭广播」。只从 HA 删除设备，卡片仍会发送。

InkCard 蓝牙把读数分三组轮流发，USB 每 4 秒换一组，电池每 8 秒。三组各自计时，90 秒没更新就过期。收到气体数据无效的信号后，上一轮气体读数会立即失效。若能发现 BTHome，发现不了 InkCard，请检查代理能否转发 128 位 Service Data，类型 `0x21`。启用蓝牙广播会阻止长时阅读暂停传感器。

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

共 10 个数值实体和 2 个二元实体。集成只接收环境与供电数据，不读取 TF 文件、录音或气体分类模型，也不能管理卡片。Home Assistant 的历史记录从收到第一份数据后开始，不会补传离线时的 TF 日志。

## 自行打包和复测

在仓库根目录用 Python 3.11 或以上版本执行以下命令。打包只取固定文件，排除缓存和用户配置。

```sh
python tools/package_home.py InkCard-Home-Assistant.zip
python tests/home_assistant/test_protocol.py
```

已有 USB 配对时可用 `uv run firmware/tools/ink_home.py` 只读核对同一次采样生成的三组字段，不打开广播。使用单独的 Home Assistant Core 测试环境可以执行 `python tests/home_assistant/test_runtime.py`。在 Linux 安装 GCC 并设置 `SDK_DIR` 或指向 SDK 所带 mbed TLS 源码的 `MBEDTLS_ROOT` 后，执行 `python tests/home_assistant/check_wifi.py`，会重新打包、编译卡片发送代码、在回环地址运行 HA，并检查重启后实体编号是否相同。测试不会修改家里的 HA。

集成目录参考 [vectorming 的插件开发简明指南](https://bbs.hassbian.com/thread-25696-1-1.html)。蓝牙部分见 [Home Assistant 蓝牙开发文档](https://contributors.home-assistant.io/core/integrations/bluetooth/)，两套数据格式见[协议](../protocol/README.md)。
