# 把一张照片放上墨水屏

[网页相框](https://jasonbrom.github.io/BK7258-InkCard/#gallery)里有一张[越过雪线](../examples/frame/ridgeline.png)。不接卡片也能换效果、看细节、导出文件。想先看构图，点「对比效果」。想把同一张照片换几种摆法，看「卡片上的画框」。

![电脑相片处理，选中一种效果后返回编辑器](assets/gallery-compare.png)

## 两种四灰

从 4.0.25 起，卡片在静态照片和书封上可以显示黑、深灰、浅灰和白。可以[对照黑白和四灰](https://jasonbrom.github.io/BK7258-InkCard/compare.html#landscape)、[比较两种四灰](https://jasonbrom.github.io/BK7258-InkCard/compare.html#poster)，也可以[放大看一根缆绳](https://jasonbrom.github.io/BK7258-InkCard/compare.html#aa)。下面三张取自同一份 BKG4。网页用等距灰度表示屏幕的四种状态，实物的深浅受屏幕和光线影响。

<p>
<img src="assets/print/423/print.png" width="225" alt="黑白，网点模拟天空">
<img src="assets/print/425/print_pure4.png" width="225" alt="纯四灰，天空分区清晰">
<img src="assets/print/425/print_soft4.png" width="225" alt="平滑四灰，山谷保留渐变">
</p>

| 从左到右 | 我会在什么时候用 | 近看会怎样 |
| --- | --- | --- |
| 黑白 | 经常换图、轮播 | 可以局刷，中间调靠黑白点排列 |
| 纯四灰 | 插画、字多的封面、色块 | 不额外排网点，天空可能分成几条色带 |
| 平滑四灰 | 山水、相片、阴影 | 相邻两档灰混排，保留渐变和一些细点 |

**怎么开**　进相框后短按中键看全屏，向上长拨，选「屏幕灰阶」，按中键切换，再选「返回相册」。样式菜单的小图和轮播仍使用黑白。手动改「黑白处理」会选回黑白。回到黑白时第一幅要全刷，之后才可局刷。

**照片从哪里来**　直接放在 TF 卡上的 JPG、PNG 和客户端保存的 BKG4 都能保留原始明暗。内置图和固定黑白 BKG1 只有两种颜色。对它们选择纯四灰保持原样，选择平滑四灰只给斜边补灰，找不回原来的天空层次。

**先在本地看**　网页和 Windows 选「可调效果」，点相片放大，切换预览顶部的三个按钮。安卓在「相片预览」里选「可调」，再选「本地预览」。这里计算的是同一份 BKG4 在满屏画幅下的效果。切换预览不发设备命令，也不改变下载的 BIN。要切换卡片，在「卡片上的画框」应用。

本机四灰全刷约 4.33 秒，切回黑白约 1.72 秒。两种四灰都比黑白翻页慢，按一次等画面稳定即可。关机后恢复黑白。详见[四灰的绘图与刷新](display.md#静态四灰)。

## 哪种黑白效果适合我的照片

下图用旧版的同一张照片示意四种风格。想看新版的实际黑白点阵，打开[同一张雪山的前后对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#photo)，选 1× 看远山，选 2× 看云层。

![细腻扩散、有序网点、柔和颗粒、黑白线稿的同源相片对比](assets/tones.png)

| 效果 | 可以先试 | 取舍 |
| --- | --- | --- |
| [细腻扩散](assets/print/423/print.png) | 风景、人像 | 按明暗调整墨点分布，渐变更连贯。近看仍有黑白颗粒 |
| [有序网点](assets/screens/tone_bayer.png) | 海报、平面构成 | 4 × 4 Bayer，网点间距固定。看细线和重复纹理时留意干涉条纹 |
| [柔和颗粒](assets/screens/tone_atkinson.png) | 插画、云层 | Atkinson 只传递部分误差，暗部更容易并成整片 |
| [黑白线稿](assets/screens/tone_ink.png) | 黑字白纸、剪影 | 固定阈值，最少杂点，浅色细节容易丢 |

从 100% 对比度开始。暗部挤在一起，可以先往左调。背景发灰，试试往右调。缩小预览时，管理台和安卓编辑器会按每个显示像素覆盖的黑点面积估算明暗，避免手机或电脑把网点显示成大格子。放到卡片上的画面始终是 480 × 800、黑白两色。

### 想让天空平滑一些

推荐从原图选「细腻扩散」，对比度先用 100%。

- 不打算在卡上改效果，选「固定黑白」或安卓的「快速」。新版直接从 256 档亮度排点，省去中间的 16 档量化，对灰色天空尤其有用。
- 要在卡上换效果，选「可调」。如果 TF 上已经有旧版 BKG4，升级固件可以换网点排列，但旧文件中舍掉的亮度信息无法找回。建议从原图重新导出到空位，在卡上对照后再决定保留哪张。不要把旧 BIN 当原图反复转换。
- 旧 BKG1 只有排好的黑白点。升级不会改它的内容，内置图片也保持原样。

拿一条灰色渐变来说，保存时每个像素只有 16 档亮度。把相邻灰度一律舍入到同一档，天空就可能出现色带。现在会把舍入差值分给同一行后面的像素，隔行换方向。接近线稿黑白分界的亮度仍取最近一档，避免在平涂上撒杂点。文件大小不变。

最后一步才决定哪个点着墨。参考了 [Ostromoukhov 的可变系数误差扩散](https://perso.liris.cnrs.fr/victor.ostromoukhov/publications/pdf/SIGGRAPH01_varcoeffED.pdf)、[结构感知扩散](https://perso.liris.cnrs.fr/victor.ostromoukhov/publications/pdf/SIGGRAPH-ASIA09_saed.pdf)和 [OpenDisplay 的墨水屏实验](https://github.com/OpenDisplay/epaper-dithering)。卡片使用[自行调过的 16 组整数权重](../firmware/project/ap/ink_halftone.h)，按亮度选取一组，逐行分配误差。每次重画相同输入都得到相同的点，纯黑和纸白保持干净。黑白网点算法不改变黑白刷新波形。具体测法见[验证记录](validation.md)。

## 临时投屏

安卓 App 和卡片都升到 4.0.15 后，打开「文件 → 相册」，选图并预览。没插 TF 卡时点「临时投屏」。插了卡默认保存到 TF，想先在屏幕上试一张可以点「仅投屏 · 不保存」。投屏成功会直接显示照片，相框里用 `LIVE` 标记。只留最近一张，重启后清除。

默认「快速」会把网点定在手机上，每张只传 48,012 字节。需要在卡片上换黑白效果时选「可调」。蓝牙和 Wi-Fi 按 4 KiB 分块传送，文件传完再核对校验值。传输进度在手机端显示。

## 上卡有三种方法

**一、直接复制 JPG 或 PNG。** 先结束写入，卡片彻底断电后再取 TF 卡。用读卡器在 FAT32 卡根目录创建 `PHOTOS`，把原片放进去，例如 `PHOTOS/海边.jpg`。不要再套一层文件夹。断电装回卡片后进入相框，短按中键看全屏，上下拨换图。

- 基线 JPEG 的文件上限是 8 MiB，最长边 8,192 像素，总像素不超过 16,777,216。识别常见 EXIF 方向，分块读取。渐进 JPEG 先用客户端转换。
- 非隔行 PNG 的文件上限是 2 MiB，最长边 4,096 像素，总像素不超过 4,194,304。透明区域按白纸处理。
- 卡片按原比例居中显示原片。`PHOTOS` 只读，管理台的文件列表只显示可以直接管理的 BIN。内置的两张图另计，BIN 优先，剩余位置给原片，两者合计最多 100 张。不要用很大的缩略图库测试，目录扫描有 4,096 项上限。

**二、让管理台转换并写入。** Windows 和网页选「相框」，安卓选「文件 → 相册」。保留整幅或居中裁切，调整对比度，点「对比效果」挑一张。写卡前核对目标位置。固件 4.0.14 及更早版本请先回空气首页。想用读卡器搬运，也可在本机保存 BIN。

| 存储方式 | 字节 | 在卡片上还能改什么 |
| --- | ---: | --- |
| 可调效果 BKG4 | 192,016 | 画幅和黑白转换方式。保留 16 级源亮度及默认效果 |
| 固定黑白 BKG1 | 48,012 | 画幅。旧版固件也能读，网点已固定 |
| 原片 JPG、PNG | 取决于文件 | 画幅和黑白转换方式。大图需要额外解码时间 |

BKG4 需要 4.0.5 起的相框能力。把 BIN 复制到 TF 根目录，用 `IMG001.BIN` 至 `IMG099.BIN` 中的空位，`BADGE.BIN` 是第 0 位。不要改 JPG 的后缀冒充 BIN。

走管理口传一张图要多久？一次 USB 逐块应答的实板测试中，192,016 字节的 BKG4 用了约 13 分半，另一次完整读回也要约 13 分半。这包含测试程序每块的等待时间。网页和 Windows 会显示已确认的进度，持续传输约 4 秒后估算剩余时间。等到卡片确认写入再拔线。多张图用读卡器更省时，黑白效果已经定好也可以选体积较小的 BKG1。

网页和 Windows 可把已有 BIN 拖回编辑器。安卓用「导入已转换的照片」，或先选 TF 里的照片，再点「读回并预览」。BKG4 可从原有亮度重新调对比度、换效果、另存。裁切范围已经固定。如需改构图，重新选原始图像。

**三、批量处理。** 下例在仓库根目录运行，往本地 `album` 文件夹写入新文件。脚本从 001 开始跳过已有的文件名。复制到 TF 前仍要检查目标卡有没有同名文件。

```sh
python -m pip install Pillow
python firmware/tools/make_album.py examples/frame/ridgeline.png --packed --output album
python firmware/tools/make_album.py a.jpg b.png --fit --packed --method atkinson --contrast 105 --output album
```

省略 `--fit` 会从中央裁切。省略 `--packed` 会生成老格式。`--method` 接受 `diffuse`、`bayer`、`atkinson`、`ink`。不同平台对彩色源图的解码和缩放略有差异，核对算法时要从同一份 BKG4 开始。

## 在卡片上换画幅

![相框四种版式，满屏、留白、题签和负片](assets/frame.png)

1. 空气页向下拨到「我的相框」，短按中键进入全屏。
2. 向上长拨，进入「相框样式」。上下短拨选「画面」「黑白处理」或「屏幕灰阶」，按中键循环切换。
3. 选「返回相册」并按中键。向下长拨开关轮播，每 5 分钟换图。更改样式会先停止轮播。
4. 选「随文件」时，BKG4 使用文件里保存的默认效果，JPG 和 PNG 使用细腻扩散。内置图和 BKG1 没有可调的黑白效果。

卡片上的选择保留到关机，不会覆盖 TF 上的图。BKG4 保留画面亮度和默认黑白效果，四灰偏好只存在卡片内存。题签模式保留标题区，满屏模式把可用面积全留给照片。横版原片仍会留白。

## 代码入口

[鱼鹰原厂示例](https://github.com/osptek/display-epd-4.26inch-480x800/blob/8c5828fcee5a9fafc14241276cc21de7d34d635f/examples/esp32s3-ssd1677-spi-bringup/main/app_init/epd_ssd1677.c)里有基于 Bayer 的灰阶演示。黑白显示使用一位图。静态四灰采用同一示例的四灰参数，由 [gray_raster.h](../firmware/project/ap/gray_raster.h) 生成两个位面。[Waveshare](https://www.waveshare.com/wiki/E-Paper_Floyd-Steinberg)和 [eink-dither](https://github.com/msamsonoff/eink-dither)也有误差扩散实例。

[固件光栅化](../firmware/project/ap/photo_raster.h) · [相册和画幅](../firmware/project/ap/gallery.inc) · [原片读取](../firmware/project/ap/originals.inc) · [网页](../web/src/print.ts) · [安卓](../android/link/src/dev/inkcard/link/Halftone.java) · [文件格式](../protocol/README.md)
