# 山岚 InkCard 下载

**PCB1 · 固件 4.1.4**　BK7258，8 MiB Flash，16 MiB PSRAM，BME690，QMI8658B，EPD0426A02。

| 文件 | 用法 |
| --- | --- |
| [USB 首次烧录包](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-PCB1-4.1.4-USB.zip) | 解压后，查板选 `diagnostic/all-app.bin`，正常使用选 `display/all-app.bin`。[烧录图解](../docs/web-flasher.md) |
| [显示版 OTA 升级包](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-PCB1-4.1.4-OTA.zip) | 已运行兼容旧版的卡片，解压后用同一目录的 `ota.json` 和 `app_pack.rbl`。[升级说明](../docs/firmware.md#3-以后通过蓝牙或局域网更新) |
| [ID62R 前后壳](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-STEP-STL.zip) | 前壳和后盖各有 STEP、STL 两种格式，单位为毫米。[尺寸和装配](../docs/enclosure.md) |
| [项目演示视频](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-1080p.mp4) | 1080p 横屏，约 1 分 53 秒 |

固件从[公开源码 f128639](https://github.com/jasonBrom/BK7258-InkCard/tree/f1286392f0daa47ab5d63a02d5ea5d0dc8811417/firmware)编译，已检查分区、镜像和 OTA 模拟传输。这批文件尚未实板烧录。已装 4.1.4 或更高版本的卡片请保留现有版本。**不要把 OTA 文件当作首烧镜像写入。**

[下载校验值](SHA256SUMS.txt) · [编译方法](../docs/firmware.md) · [第三方组件与许可](../firmware/THIRD_PARTY.txt)
