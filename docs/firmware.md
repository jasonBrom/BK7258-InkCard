# 从空目录构建山岚固件

这份工程针对 BK7258 双核、8 MiB Flash、16 MiB PSRAM、EPD0426A02 墨水屏和本项目的 PCB。先核对模组、屏幕排线、电源极性和引脚。相同分辨率的屏幕可能有不同的控制器和上电顺序。第一次带新硬件建议先跑诊断版。

![启动和目录，固件主机渲染](assets/navigation.png)

## 1　取源码

在 Linux x86-64 构建，实测环境使用 Ubuntu 24.04 和 Python 3.12。WSL 推荐把 SDK、工具链和临时编译目录放在 Linux 文件系统。路径使用英文且不带空格。

```bash
git clone https://github.com/jasonBrom/BK7258-InkCard.git
git clone --depth 1 --branch release/v3.1.1.9 --single-branch \
  https://github.com/bekencorp/bk_avdk_smp.git
export SDK_DIR="$(realpath bk_avdk_smp)"
git -C "$SDK_DIR" rev-parse HEAD
cd BK7258-InkCard
```

[build.sh](../firmware/build.sh) 核对 SDK 为 `c3b560f3b972db7bf3883edaffa3b49060a865cd`。SDK 自带的 CP 引导文件在临时构建阶段复制。不要从其他固件移植同名文件。除 SDK 外还要准备两组输入。

- **工具链**　安装 Git、GNU Make、CMake、Ninja、GCC/G++、Python venv、常用 Linux 编译工具和 GNU Arm Embedded 10.3-2021.10。项目采用 `/opt/gcc-arm-none-eabi-10.3-2021.10/bin`。请按上游 [环境脚本](https://github.com/bekencorp/bk_avdk_smp/blob/release/v3.1.1.9/tools/env_tools/setup/armino_env_setup.sh) 确认工具。建议在虚拟环境里安装 Python 依赖，避免改动系统 Python。
- **传感器库**　从 [Bosch 软件页](https://www.bosch-sensortec.com/en/software-tools/software/bme688-and-bme690-software/) 按许可取得 BSEC 3.3.0.1。`BSEC_DIR` 指向包含 `release_bin/Sel_IAQ` 的目录。需要 BME690、3.3 V、3 秒、4 天配置和 Cortex-M33F 硬浮点库。两个版本都会做[输入哈希检查](../firmware/tools/bsec-sha256.json)。找不到同版时要移植并重测，直接跳过检查容易把不兼容的配置打进包里。

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install 'setuptools<81' pycryptodome click future click-option-group \
  cryptography ecdsa jinja2 pyyaml cbor2 intelhex bitstring construct \
  hexdump kconfiglib pyserial pyelftools jsonschema packaging
export BSEC_DIR="$HOME/vendor/bsec-3.3.0.1"
export BUILD_ROOT=/tmp
export PATH="/opt/gcc-arm-none-eabi-10.3-2021.10/bin:$PATH"
arm-none-eabi-gcc -dumpversion
test -f "$BSEC_DIR/release_bin/Sel_IAQ/bin/gcc/Cortex_M33F/libalgobsec.a"
bash firmware/build.sh both
```

只编译一版可把 `both` 换成 `display` 或 `diagnostic`。工程已带显示用字形数据，不必安装桌面字体。再生成字库时请查阅 [MiSans 授权](../firmware/licenses/MiSans-Agreement.pdf)。

## 2　先看构建结果，再接板

| 文件 | 用法 |
| --- | --- |
| `firmware/bin/diagnostic/all-app.bin` | 首次查板，禁用 EPD 初始化 |
| `firmware/bin/display/all-app.bin` | 包含启动区、CP 和 AP 的有线工厂镜像 |
| `firmware/bin/display/ota.json` 与 `app_pack.rbl` | 无线升级专用，两个文件必须来自同一次显示版构建 |
| `firmware/verification/` | 每核长度、Flash 分区、源码与镜像摘要、完整日志 |

[分区表](../firmware/project/partitions/bk7258/auto_partitions.csv) 使用 KiB。起始地址为 Flash 物理偏移，表示已包含 BK 代码区编码开销的映像布局。

| 区域 | 起始 | 大小 |
| --- | --- | ---: |
| Boot | `0x000000` | 68 |
| CP | `0x011000` | 1,360 |
| AP | `0x165000` | 3,060 |
| OTA | `0x462000` | 3,400 |
| 用户配置 | `0x7B4000` | 60 |
| EasyFlash、RF、网络 | `0x7FA000` 起 | 24 |

在 BK7258 对应的下载工具中确认芯片、Flash 容量和串口。先单独备份当前 Flash 并核对读回长度。让卡片停在空气页，确认 TF 采集已经结束，使用稳定外部供电，关闭其他串口程序。将匹配本板的 `all-app.bin` 作为一个完整包从物理地址 0 写入，选择只擦除写入范围。保留校准、配置和尾部系统分区。不同模组先核对原厂分区表，避免混用。**不要把 RBL 直接当作工厂镜像烧到地址 0。**

有线写入后用下载工具回读已写范围，与刚才的镜像比对。若比较到整个 `0x462000` 区域，需先按本次的实际填充策略处理镜像末尾。复位后以 115200 8N1 观察启动日志，确认 `INKCARD-BK7258`、版本、`DISPLAY` 或 `DIAGNOSTIC`。显示版还要确认 `EPD=OK`、TF 状态和连续传感器序号。读回一致只能说明写入内容匹配，光学残影仍需看实物。

## 3　以后通过局域网更新

1. OTA 适用于已经具备山岚兼容升级器、目标主版本相同且分区匹配的设备。第一次换分区、从其他系统迁入时使用有线流程。卡片停在空气首页，接好 USB 供电，关闭采集、播放、对话和文件传输。
2. 打开 Windows 或 Android 客户端，用已授权槽位通过 Wi-Fi 连卡。进入「固件升级」，选择 `ota.json`。电脑会查找同目录的 `app_pack.rbl`，手机按提示选中两者。
3. 先执行演练。客户端核对目标、长度、SHA-256 和 RBL，设备将完整包收进 PSRAM 并复核。**演练不写 Flash**，同版本可以演练，安装只接受更高版本。
4. 核对包来源后确认安装。设备按 4 KiB 写入 OTA 分区并回读，最后才写 96 字节包头。保持供电，等重启并重新连接，检查版本号和采样序号。若通过[临时直连](clients.md)安装，重启后热点会关闭，需要重新连接或用 USB 核对版本。收到确认前断连，先读版本，避免重复操作。

这个分区布局没有 A/B 两套完整系统。分区写入前的校验和末尾提交能降低半包被启动器使用的风险，不能代替电源保障和有线恢复。校验和用于核对文件一致性，不能证明固件作者身份。只安装来源可信的自编译包。

自行发布下一版前，统一更新 [版本常量](../firmware/project/ap/ink_update.h) 、[启动标识](../firmware/project/ap/badge_app.c)、[设备信息](../firmware/project/ap/ui.c)和[采集记录头](../firmware/project/ap/offline.c)，重新生成镜像与清单。不要手工提高旧清单里的版本号。

## 4　不接板跑回归

以下命令从仓库根目录执行。主机 C 测试可独立于 Beken SDK 和 BSEC 运行。气体模型测试另需授权包中的 Linux x64 库及 `qemu-system-arm`。

```bash
python3 tools/test_igp.py
python3 firmware/tests/run.py --sanitize
# 先生成显示包
python3 firmware/tests/check_ota.py
# 可选，另需授权的 BSEC 和 ARM 工具
bash firmware/tests/test_trial.sh
```

检查字形、排版或局刷区域时，可指定一个空目录保留原始画面。下列命令不会写回项目图库。

```bash
export INK_FRAMES="$(mktemp -d)"
python3 firmware/tests/run.py --sanitize
node tools/render-frames.mjs "$INK_FRAMES" "$INK_FRAMES/png" air_ready boot_left boot_right
```

## 5　动手改固件

| 需要改的地方 | 入口 |
| --- | --- |
| 开机两步显字、启动时机 | [boot.inc](../firmware/project/ap/boot.inc) 和 [badge_app.c](../firmware/project/ap/badge_app.c) |
| 空气页、页眉图标、目录 | [field_air.inc](../firmware/project/ap/field_air.inc) · [field_ui.inc](../firmware/project/ap/field_ui.inc) · [launcher.inc](../firmware/project/ap/launcher.inc) |
| 原厂差分和清屏 | [display.c](../firmware/project/ap/display.c) · [display_mode.inc](../firmware/project/ap/display_mode.inc) |
| 已知海拔、气压和参考值保存 | [elevation.c](../firmware/project/ap/elevation.c) · [profile_store.inc](../firmware/project/ap/profile_store.inc) |
| TF、采样和设备管理 | [media.c](../firmware/project/ap/media.c) · [offline.c](../firmware/project/ap/offline.c) · [control.c](../firmware/project/ap/control.c) |

相框普通入口沿用原厂差分。冷启动、失去前一帧或从错误恢复时，固件仍可重建画面。实验速刷需要手动启用，有残影、对比度下降和面板损伤风险。游戏日常玩法不依赖实验波形。

公开构建默认不预置个人配对、采集数据或训练模型。品牌字体、厂商 SDK、传感器工具及第三方组件保留各自许可，见[第三方说明](../firmware/THIRD_PARTY.txt)。
