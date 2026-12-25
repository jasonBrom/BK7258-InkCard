# 从空目录构建山岚固件

这份工程针对 BK7258 双核、8 MiB Flash、16 MiB PSRAM、EPD0426A02 墨水屏和本项目的 PCB。先核对模组、屏幕排线、电源极性和引脚。相同分辨率的屏幕可能有不同的控制器和上电顺序。第一次带新硬件建议先跑诊断版。

![启动和目录，固件主机渲染](assets/navigation.png)

显示版从 4.0.7 起使用 6.5 MHz 的 SPI 请求值。改其他面板时，请核对 BUSY 极性、时序和 RAM 寻址。参阅[窗口起点、回写与清屏条件](display.md)及[实板日志](validation.md)。

## TF 卡初始化

PCB1 上 P49 读取卡槽开关，低电平表示检测到卡。P8 控制 U10，P14、P15、P16 分别接 CLK、CMD 和 D0，驱动按单线模式工作。卡槽的检测触点能闭合，供电和数据触点仍可能接触不良。

从 4.0.9 起，`card_start()` 在挂载前初始化卡。正常情况沿用使能后的 20 ms 等待。只有 SDK 返回 `BK_ERR_SDIO_HOST_CMD_RSP_TIMEOUT` 时，才释放三根总线，将 P8 拉低一段时间，再使能并等待电源稳定，重新初始化一次。4.0.9 和 4.0.10 的两个等待分别为 150 ms、80 ms，4.0.11 延长至 650 ms、240 ms。4.0.13 只在重试时使用 650 ms、320 ms。在切换阶段检测到拔插就放弃。驱动不会重放写命令，不能保证所有卡的电压都降到了复位要求的 0.5 V 以下。

4.0.10 到 4.0.12 只在重试时增加一次独立握手。若 CMD、D0 都已恢复高电平，先让 CMD 保持高阻，由板上电阻上拉，输出 96 个时钟。用 GPIO 发 CMD0 和 CMD8，检查 48 位 R7 回包，释放引脚后再交给 SDK。诊断只用这两条命令，不读写扇区，也不代替驱动的初始化结果。上电和复位条件见 [SD 协会简化规范第 6.4.1 节](https://www.sdcard.org/cms/wp-content/themes/sdcard-org/dl.php?f=Part1_Physical_Layer_Simplified_Specification_Ver5.10.pdf#page=191)。

4.0.13 先释放三根总线，在上电时保持 CLK 低电平。接管前核对 P8 输出状态和输入回读，接管后检查 P14 至 P16 的复用位。超时后的 GPIO 握手改为 256 个预备时钟。CMD0 和 CMD8 之间连续送 128 个时钟。若没有检测到 R7 起始位，且卡仍在位、CMD 已释放，再发一次 CMD55，校验 R1 的命令号、APP_CMD 标志、校验位和结束位。两条探测路径都不读写数据区。

| 看到的消息 | 怎么判断 |
| --- | --- |
| `TFPROBE=1,-14594` | 首次命令响应超时，SDK 的十六进制日志也会写作 `-3902` |
| `TFBUS=0,3` | 重试前 P15 和 P16 均读到低，重新使能后两根线均读到高。只记录数字输入，没有测电压 |
| `TFCLK=96,96,96,t,0` | 4.0.11 和 4.0.12 依次为 CLK 低、高、两根信号同时为高的计数，96 个时钟总耗时（微秒），以及 CMD0 后 64 个时钟内 D0 读到低的次数。只反映模组引脚 |
| `TFPADS=a,e,m` | 4.0.13 首次或重试失败时的检查结果。`a` 是第几次尝试，`e=1` 表示 P8 的模式和高电平读回正确。`m` 的最低三位是 CLK、CMD、D0 是否处于外设模式。`m=7` 不能证明卡座上有时钟 |
| `TFCLK=256,256,256,t,0` | 4.0.13 的三项计数，预备时钟总耗时（微秒）和 CMD0 后 128 个时钟内 D0 读到低的次数 |
| `TFWIRE=0/1/2,n` | 分别停在初始检查、复位或 CMD8 发送。检查拔插事件和命令线电平 |
| `TFWIRE=3,64` | 在 64 个时钟内没有采到回复起始位。检查卡供电、时钟、命令触点和时序 |
| `TFWIRE=4,n` | 看见低电平，但未收到完整正确的 R7 |
| `TFWIRE=5,n` | R7 的命令号、电压、回显码、CRC 和结束位正确。若 SDK 仍超时，先检查引脚复用、时钟和中断 |
| `TFR1=0/1,n` | 没有执行独立 CMD55，或发送时读回不符。已经收到 R7 时不会再做这一步 |
| `TFR1=2,64` | 独立 CMD55 等待了 64 拍，未见起始位 |
| `TFR1=3/4,n` | 读到了起始位，3 表示未通过格式校验，4 表示校验通过。后面仍须等 SDK 初始化 |
| `TFPROBE=2,0` | 重试已收到卡的应答。仍要检查挂载和文件访问 |
| `TFPROBE=2,-14594` | 第二次也未收到应答，停止本次访问。先用读卡器做交叉检查 |
| `TF_log=3` | 本次定时记录返回 `FR_NOT_READY`，单看这个值无法确定是哪一根线的问题 |
| `TF_log=0` | 气象记录成功。另查有无 `AIR2.CSV append failed`，再读目录确认两个文件的长度 |

`TFBUS` 的两个数分别取自断电等待结束和重新上电等待结束时。每个数用位 0 表示 CMD，位 1 表示 D0。CMD 和 D0 各经 47 kΩ 接到 TF_3V3。F9 版的位号是 R30、R31，早期版本是 R28、R29。测量时使用无上下拉的输入模式，随后才交给 SDIO。若第二个数始终为 0，优先检查受控电源和拉低线路。如果是 3，仍需检查卡座触点、CLK 和 CMD 的实际波形。只依据电平不能确认插卡是否到位，也不能确认卡供电合格。卡能否挂载只取决于实际命令和文件系统的结果。

初始化的 CMD8 和 CMD55 在读取分区之前。单看 CMD8 超时还要考虑老卡的兼容性。两条命令都没有回复时，先查接触、供电、命令和时钟通路。可对照 [SD 协会物理层简化规范第 4.2 节](https://www.sdcard.org/cms/wp-content/themes/sdcard-org/dl.php?f=Part1_Physical_Layer_Simplified_Specification_Ver7.10.pdf#page=39)、[FatFs 返回值](https://elm-chan.org/fsw/ff/doc/rc.html)和[管理协议中的 D3](../protocol/README.md#tf-数据)。

### 用 USB 复核读卡

已通过 USB 配对并登记串口的电脑，关闭正在占用串口的客户端，卡片保持在空气主页。使用装有 `pyserial` 和 `cryptography` 的 Python 3.11 或更新版本。在仓库根目录运行下面的命令。

```sh
python firmware/tools/ink_tf_check.py --verify
```

工具支持 4.0.9 起的 4.x 固件。默认只查卡槽状态和目录。加 `--verify` 后还会读回不超过 4 KiB 的 `AIR2.CSV` 和 `BADGE.CSV`，核对传输 CRC32。空文件和超过上限的文件都有提示。工具不保存文件内容，也不触发采样、写文件或重启。

检查间歇故障时，记下两个文件的字节数。保持空气监测，不进行气味采集，过 5 至 6 分钟再运行一次。文件变长，说明两次检查之间有记录追加。CRC 匹配只验证本次传输，不能排除以后再次断连。

### 用万用表测 TF 供电

U10 的输入是 `+3V3`，输出是 `TF_3V3`。读写完成或初始化失败后，固件会关闭输出。平时量到 0 V 不能判断 U10 好坏。PCB 不同版本的电容位号有变化，按网络名确认焊盘。不要在通电电路上使用蜂鸣档或电阻档。

从 4.0.12 起，已配对并登记过 USB 串口的本机可使用 [供电检查工具](../firmware/tools/ink_tf_meter.py)。先完全断电取出卡，接回 USB，停在空气主页。关闭占用串口的程序，使用带有 `pyserial` 和 `cryptography` 的 Python 环境。在仓库根目录执行以下命令。

```sh
python firmware/tools/ink_tf_meter.py
python firmware/tools/ink_tf_meter.py --empty
```

第一条只读状态。第二条让空槽限时供电，不访问扇区。绿灯亮起后，以直流电压档量 `TF_3V3` 对地电压。没有把握分辨焊盘或表笔容易跨接时不要测量。先移开表笔，再进行其他操作。测试在前台检查 60 秒期限，可用 `--off` 提前结束。彻底断电装回卡后，`--loaded` 可用于对照带卡电压。正常启动和定时记录仍会按原逻辑访问卡。

`TFMETER=1,c,b` 记录开始，`c` 表示开关是否检测到卡。`b` 的位 2、1、0 分别是使能脚、D0、CMD 的数字输入。值 7 说明三次数字输入均返回了高，无法替代电压读数或卡的响应。`TFMETER=0,t` 记录关断，`t` 单位为毫秒。

按 U10 为 SY6280AAC、R32 为 100 kΩ 下拉的 F9 版标注。对照 [SY6280 引脚表](https://www.silergy.com/zh/download/downloadFile?ftype=note&id=4369&type=product#page=2)，第 4 脚为高电平使能。先核对自己手里板子的版本。

| 测点 | 空闲时 | 供电检查期间 |
| --- | --- | --- |
| C30 接 U10 第 5 脚的一端 | 约 3.3 V | 约 3.3 V |
| U1 第 14 脚（P8），经同一网络接 R32 第 2 脚和 U10 第 4 脚 | 未访问卡时应为低 | 应为高 |
| C31 接 U10 第 1 脚的一端 | 关断后能降至 0 V | 应接近输入电压 |

若开关前后电压正常、软件仍收不到卡的应答，检查下表的通路。**先关机，断开 USB 和电池，取出卡，确认无残压再用电阻档。** 仅接触可见的外部焊点，别把表笔伸进卡槽。电阻档的使用见 [Fluke 测量说明](https://www.fluke.com/en-us/learn/blog/digital-multimeters/how-to-measure-resistance)。

| 由 TF-106 卡座焊盘出发 | 到达点 | 板上串联元件 |
| --- | --- | --- |
| 5　CLK | U1 第 28 脚，P14 | R39，22 Ω |
| 3　CMD | U1 第 29 脚，P15 | R38，22 Ω |
| 7　D0 | U1 第 30 脚，P16 | R37，22 Ω |
| 4　VDD | C31 第 2 脚 | 直连 |
| 6　GND | C31 第 1 脚 | 直连 |

直连应接近两表笔短接的读数。板上并联器件、表笔接触和量程会影响测量。焊盘间连通仍不能证明内部弹片接触良好。万用表也可能漏掉初始化瞬间的电压跌落。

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

[阅读器构建脚本](../firmware/tools/prepare_reader.py)在临时目录准备 SDK 中的 zlib 解压代码、TJpgDec 和 GBK 映射表。文件系统适配使用同一版 FatFs 的目录信息，不修改外部 SDK。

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

## 3　以后通过蓝牙或局域网更新

1. 核对升级器、固件主版本和 Flash 分区。第一次换分区或从其他系统迁入，用上面的有线流程。给卡片接好 USB 电源，停止采集、播放、对话和传输。
2. 在卡片「设置 → 连接设备」里配对。用 Windows 或安卓的蓝牙、局域网连接，也可用支持 Web Bluetooth 的浏览器。连好后让卡片回到空气首页。
3. 打开「固件升级」，选 `ota.json`。Windows 客户端会查找同目录的 `app_pack.rbl`。手机和网页按提示选中这两个文件。先选演练，客户端核对目标、长度、SHA-256 和 RBL，卡片在 PSRAM 内复核。**演练不写 Flash**，同版本也可以做。
4. 来源和版本都确认后再安装。安装只接受更高版本。卡片按 4 KiB 写入 OTA 分区并回读，最后才写 96 字节包头。重启后重新连接，查看固件版本和采样序号。

蓝牙 OTA 从 4.0.3 起可用。传输时两台设备放近些，保持电脑唤醒、手机或网页在前台。传到 100% 后还要等回读和重启。中途断开，先核对运行版本。

从 4.0.6 升到 4.0.7 时，带本机模型的 2,726,576 字节升级包试传用了 185.4 秒，确认安装后再传一遍用了 185.3 秒。写入和重启另计。实际时间随适配器和信号变化。不同设备协商的分片长度不一样，最小路径可用 20 字节。单次连接中的丢包能从已接收的块内偏移补发，跨连接需要重新试传。详情见[实测](validation.md)和[传输协议](../protocol/README.md)。

开发时优先使用管理台。已有本地 `ICM1` 开发配对的旧设备还可以使用 [Python 蓝牙工具](../firmware/tools/ink_ble_ota.py)。它复用本机开发身份，不会自动替新设备配对，也不会从客户端读取私钥。公开版没有预置该身份。支持 `--status` 查询、`--bundle` 试传和显式指定目标版本的 `--install`。有多个设备时用 `--device` 指定，适配器异常可加 `--reliable`。无安装参数只做内存校验。

蓝牙掉线时先看中断发生在哪一步。工具明确提示「未发送安装确认」时，本次只传到了内存，检查供电和连接后可以重新传包。若提示「已尝试提交安装」，先保持供电，等启动结束核对版本，避免再次提交。同样是进度 100%，只表示整包已经送达，后面还有暂存区回读和重启。

```sh
python -m pip install bleak cryptography pyserial
python firmware/tools/ink_ble_ota.py --status
python firmware/tools/ink_ble_ota.py --bundle firmware/bin/display/ota.json
```

这个分区布局没有 A/B 两套完整系统。分区写入前的校验和末尾提交能降低半包被启动器使用的风险，不能代替电源保障和有线恢复。校验和用于核对文件一致性，不能证明固件作者身份。只安装来源可信的自编译包。

自行发布下一版前，统一更新 [版本常量](../firmware/project/ap/ink_update.h) 、[启动标识](../firmware/project/ap/badge_app.c)、[设备信息](../firmware/project/ap/ui.c)和[采集记录头](../firmware/project/ap/offline.c)，重新生成镜像与清单。不要手工提高旧清单里的版本号。

## 4　不接板跑回归

以下命令从仓库根目录执行。主机 C 测试可独立于 Beken SDK 和 BSEC 运行。气体模型测试另需授权包中的 Linux x64 库及 `qemu-system-arm`。

```bash
python3 tools/test_igp.py
python3 firmware/tests/run.py --sanitize
# 原书读取和虚拟 FAT32 卡需要已设置的 SDK_DIR
python3 firmware/tests/check_books.py --sanitize
# 供电、TF 目录和检查工具使用模拟回复
python3 firmware/tests/test_energy_tool.py
python3 firmware/tests/test_tf_check_tool.py
python3 firmware/tests/test_tf_meter_tool.py
# 在安装了 cryptography 和 pyserial 的 Python 虚拟环境中测试拆行接收
python3 firmware/tests/test_usb_reader.py
# 下面两项使用本次构建的 OTA 文件，需先运行 bash firmware/build.sh display 或 both
python3 firmware/tests/check_ota.py
python3 firmware/tests/check_ota_link.py
# 可选，另需授权的 BSEC 和 ARM 工具
bash firmware/tests/test_trial.sh
```

检查字形、排版或局刷区域时，可指定一个空目录保留原始画面。下列命令不会写回项目图库。

```bash
export INK_FRAMES="$(mktemp -d)"
python3 firmware/tests/run.py --sanitize
python3 -B firmware/tests/test_glyphs.py
# 样书与封面测试另需 SDK_DIR
python3 -B firmware/tests/story_frames.py
node tools/render-frames.mjs "$INK_FRAMES" "$INK_FRAMES/png" air_ready boot_left boot_right
node tools/badge-delta.mjs "$INK_FRAMES" "$INK_FRAMES/badge.png"
```

## 5　动手改固件

| 需要改的地方 | 入口 |
| --- | --- |
| 开机两步显字、启动时机 | [boot.inc](../firmware/project/ap/boot.inc) 和 [badge_app.c](../firmware/project/ap/badge_app.c) |
| 空气页、页眉图标、目录 | [field_air.inc](../firmware/project/ap/field_air.inc) · [field_ui.inc](../firmware/project/ap/field_ui.inc) · [launcher.inc](../firmware/project/ap/launcher.inc) |
| 原厂差分和清屏 | [display.c](../firmware/project/ap/display.c) · [display_mode.inc](../firmware/project/ap/display_mode.inc) |
| [单色字形和图标](display.md) | [ink_grid.py](../firmware/tools/ink_grid.py) · [symbols.cjs](../firmware/tools/symbols.cjs) |
| [相框和原图](frame.md) | [gallery.inc](../firmware/project/ap/gallery.inc) · [photo_raster.h](../firmware/project/ap/photo_raster.h) · [originals.inc](../firmware/project/ap/originals.inc) |
| [书架与封面](reader.md) | [book_jackets.inc](../firmware/project/ap/book_jackets.inc) · [book_card.inc](../firmware/project/ap/book_card.inc) · [jacket_pack.h](../firmware/project/ap/jacket_pack.h) |
| 已知海拔、气压和参考值保存 | [elevation.c](../firmware/project/ap/elevation.c) · [profile_store.inc](../firmware/project/ap/profile_store.inc) |
| 显示和按键偏好 | [field_menu.inc](../firmware/project/ap/field_menu.inc) · [panel_prefs.h](../firmware/project/ap/panel_prefs.h) · [panel_store.inc](../firmware/project/ap/panel_store.inc) |
| 清屏计时、按键中断 | [panel_cycle.h](../firmware/project/ap/panel_cycle.h) · [badge_app.c](../firmware/project/ap/badge_app.c) |
| 连接设备、配对和 Wi-Fi | [connectivity.c](../firmware/project/ap/connectivity.c) · [station_link.inc](../firmware/project/ap/station_link.inc) |
| TF、采样和设备管理 | [media.c](../firmware/project/ap/media.c) · [offline.c](../firmware/project/ap/offline.c) · [control.c](../firmware/project/ap/control.c) |

相框默认用原厂黑白差分。选全局刷新、冷启动、上一帧丢失或故障恢复时，卡片会全刷。四灰用屏厂参数。16 灰是单次实验，可能残影或损伤面板，日常操作和游戏都用不到。

公开构建默认不预置个人配对、采集数据或训练模型。品牌字体、厂商 SDK、传感器工具及第三方组件保留各自许可，见[第三方说明](../firmware/THIRD_PARTY.txt)。
