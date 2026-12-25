# 把书放到山岚上

用读卡器把一本无加密的 EPUB 原样复制到 FAT32 卡的 `BOOKS` 文件夹。装回卡片后从空气页向下拨三次，进入「电子书」，按中键。书架有多本书时，上下拨选书，再按中键打开。

![模拟书架、《雾线以北》封面和第一章的固件画面](assets/reader.png)

## 第一次进书架

卡片在空气主页空闲时，会预读当前选中那本书的封面。准备好后，第一次进书架就能看到书名和图片。刚开机就翻到书架，或遇到慢卡和大图，可能先看到文件名。想继续翻就直接拨动。没有封面或图片格式无法解码时，保留文字书卡。

每次更新书目只尝试预读一本、一次，时间预算 2.4 秒。正在传书、扫描气味或运行采集任务时会让开。用电池时，电压低于 3.70 V、读数异常、进入静置节能或低电量模式都会跳过预读。这个电压条件只影响后台准备，打开书架照常工作。预读不会另写缓存文件，也不需要在电脑上转换原书。

如果还在读取或解码，卡片会在下一次检查按键时放下这张图。回到书架后还可以重新加载。已经交给墨水屏的那次刷新要等它结束，正在执行的 TF 读操作也要等它返回。多本书的列表优先显示选中行，随后补同屏缩略图。

从 4.0.22 开始，按中键打开 EPUB、DOCX 或 Kindle 文件，卡片会沿用这本书已经解码的封面。跨段翻页和跳转目录时也会保留它。换卡或刷新书目会让旧的封面缓存失效。读取中途取卡时，先等卡片识别到重新插入，再从书架打开。

## 按自己的习惯排版

![4.0.16 实际固件渲染的正文、排版预览和章节目录](assets/reader-416.png)

从 **4.0.16** 开始，阅读时短按两次中键，直接进入「字号与排版」。上拨缩小，下拨放大。字号从 20 到 36 px，短拨改 2 px，长拨改 4 px。按中键进入下一项，行间留白可选 8、12、16 px，左右边距可选 16、32、48 px。

预览用手头这页的前三行，右上角显示每页能排多少行。调完边距再按一次中键，才会重新分页。长按约一秒取消。每本书单独记住排版、阅读位置和一处书签。更换字号后页码可能变化，原来读到的文字仍在当前页内。

正文顶端显示当前章节或书名，右上方的书签填黑表示这页有标记。分段加载的书会分别显示段号和段内页码，底部进度条也只反映当前段。阅读时按中键再上拨一次，选「书籍信息」可查看封面、作者和页码。

### 字的粗细和书封网点

[看 4.0.22 和 4.0.23 的原尺寸书封](https://jasonbrom.github.io/BK7258-InkCard/compare.html#cover)。手机上点「左图」「右图」切换，选 1× 查看原始像素。要在卡片上看同一张图，请点[书封对照页](https://jasonbrom.github.io/BK7258-InkCard/compare.html#gc16)上的「下载灰阶样书」，选一个空书位导入。山景版和客户端演示里的黑白灯塔版都叫《雾线以北》，认准封面上的远山和日轮。另有[早期字重和排版对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#font)。

<p>
<img src="assets/print/before.png" width="300" alt="4.0.16 的 5 档标签和 9 档正文">
<img src="assets/print/after.png" width="300" alt="4.0.18 在相同位置绘制的界面与正文字形">
</p>

小字有时一边粗、一边细。比如两条竖线原本同宽，只要落在黑白像素格上的位置不同，分别取整就可能差一列。新版生成 MiSans 字模时先用 8 倍网格找成对的边，再让笔画中心和宽度一起落到像素上。界面常用字、拉丁字母、数字、标题和正文各按用途生成。32 和 36 px 正文有单独的常用字模。中间字号和未覆盖的大字还要缩放，这时先排整段黑线，再给字内的空隙留位置。

思路来自 FreeType 对[网格对齐](https://freetype.org/freetype2/docs/glyphs/glyphs-2.html)的解释和 [ttfautohint](https://freetype.org/ttfautohint/doc/ttfautohint.html) 的笔画处理。卡片使用生成好的位图和[整数缩放](../firmware/project/ap/ink_stem.h)。[量过的字号和限制](validation.md)也列在验证记录里。

### 原文件能带来什么

| 书籍 | 卡片会读取什么 |
| --- | --- |
| EPUB | 优先读取 EPUB 3 导航文档，没有可用条目时尝试 EPUB 2 NCX。选「原书目录」可以跳到其他分段，支持文件内的标题锚点。另有从当前段正文识别出的目录 |
| DOCX | 从文档属性取书名、作者，识别标题样式和大纲级别。手动分页、段前分页可在「原书分页」中定位 |
| MOBI、AZW、AZW3 | 已支持的正文中带有 `mbp:pagebreak` 标记时可以跳到分页处。没有标记时按正文标题找章节。仅限无加密、能解码的文字书 |
| FB2、HTML | FB2 取书名和第一位作者，HTML 读取 `title` 和作者元数据 |
| Markdown、TXT | Markdown 的一至六级井号标题可直接进目录，正文隐藏标题前缀。纯文本保留原文，常见中文章名和 `Chapter 1` 也能生成目录 |

「原书目录」和「原书分页」按文件内容出现，最多显示前 384 项。只跟随书内链接。缺失锚点时可返回原页，改用正文目录或指定页码。Word 和 Kindle 的分页标记只用来定位，屏幕页数会随排版改变。未实现 DRM、固定版式、脚注弹窗和还原整页图文混排。

### 翻页时屏幕做了什么

对照 [OnePage 的屏内画面同步](https://github.com/MoveCall/onepage-reader-sdk-arduino/blob/16b6755ded7341861d277f7f8c75efb6bff41337/libs/display/EInkDisplay/src/EInkDisplay.cpp#L1624)和[阅读器的清屏策略](https://github.com/MoveCall/crosspoint-onepage/blob/16477d0c2f0b8f2839b1340098f3fe2c2c434878/src/activities/reader/ReaderUtils.h#L62)，山岚沿用本屏原厂波形。USB 供电时，正文刷新结束后约 60 毫秒开始分批同步屏内的新旧画面，跳过行间没有变化的空白带。同步本身不会再驱动墨水。中途翻页时，未同步的部分会随下一次刷新补齐。

普通阅读只统计至少翻转 9,600 个像素的正文刷新。累计达到 12 次、总量达到两整屏且距上次全刷至少 60 秒时，用这次翻页做一次原厂清屏。停在一页不会定时闪屏。刚启动、屏内画面丢失或主动清屏时仍可全刷。实验速刷需单独确认。

## 读不到卡时

- **请插入 TF 卡**。卡槽的检测开关没有闭合。检查插卡方向和到位情况。
- **TF 卡未响应**。开关检测到卡，固件却连续两次等不到初始化命令的应答。此时程序还没有读到文件系统，换书名或删书都解决不了这个错误。
- **未找到书籍**。先确认目录查询成功，再检查文件夹、后缀和大小。只在电脑上看得到的云端占位文件也要先下载完整。

如果电脑显示 exFAT，不要急着改成 FAT32。当前 SDK 的 FatFs 启用了 exFAT。先看[初始化日志](firmware.md#tf-卡初始化)，区分卡无应答、文件系统错误和目录中没有书。格式化会清空原有内容，解决不了 CMD8 和 CMD55 同时超时的问题。

先结束采集和文件传输，关掉模组电源并断开 USB。确认电池不再给板子供电，再取出 TF 卡。用读卡器接电脑，遇到格式化或修复提示先取消。电脑能读时先备份，保留原文件，再将原卡装回已断电的设备，开机后进书架按中键重读。仍失败可换一张已知能用的 FAT32 卡对照。两张卡在电脑上都能读、在板上都超时，再查卡座、供电和信号线。

卡槽故障有时会随位置变化，能读了先备份。不要带电按压卡座或弯折板子。如果重启和移动发生在一起，单凭这次恢复还不能定位到某个焊点。可以用 [USB 读卡检查](firmware.md#用-usb-复核读卡)复核定时写入。

旧固件把几类问题都显示成「TF 卡不可用」。[固件的排查顺序](firmware.md#tf-卡初始化)说明了如何用日志区分。

这组图由固件直接渲染。第一屏用了几本虚拟邻书，展示竖版、方形、横版和无图封面。灯塔画面和正文取自仓库里的 [《雾线以北》](../examples/reader/lighthouse.epub)。试读可以用网页、Windows 或安卓的模拟预览，卡片上不会自动多出一本书。

## 看封面时，卡片做了什么

**从书架选灰阶**　4.0.27 起，等大封面出现，向下长拨打开「封面显示」。上下短拨移动三角，按中键显示所选模式，长按中键取消。选项页用黑白显示，移动光标不会逐项试刷。只想看一张少网点的图，可以直接选「纯四灰」。

<p>
<img src="assets/print/429/shelf16_prompt.png" width="225" alt="接 USB 时首先选中 16 灰快显">
<img src="assets/print/429/shelf16_base.png" width="225" alt="向下短拨一次选中 16 灰打底，中间保留白底">
<img src="assets/print/429/lighthouse16base.png" width="225" alt="页脚标明 16 灰黑白打底">
</p>

看到「封面留白」时，书已经加载完成。4.0.28 把这块位置空出来，避免在上灰之前先画一遍有网点的书封。[大封面对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#blank) · [小封面对照](https://jasonbrom.github.io/BK7258-InkCard/compare.html#blankmini)

接上 USB 后，第一项是「16 灰快显」。从 4.0.29 起，向下短拨一次选「16 灰打底」，中键确认后先刷出[同一本书的黑白轮廓](display.md#同一张图先打底再上灰)，然后显示灰阶。4.0.30 修正了[屏幕外圈变黑](display.md#16-灰外圈变黑)的设置。只在灰阶下能看见旧图时，日常可以留在柔和黑白，不必继续清屏。两项均为**实验波形**，可能残影或损伤屏幕，只在常温、持续 USB 供电下短时试用。每次都需确认，切走后恢复原先选择。电池供电时默认选中「平滑四灰」，两项 16 灰均不可启动。

**看页脚核对模式**　4.0.25 和 4.0.26 在大封面向下长拨，只会依次切到平滑四灰、纯四灰和柔和黑白。看见细密的点，先留意是不是平滑四灰。从 4.0.27 起，右下角标明这次实际显示的模式。打开正文后第一次用全刷恢复黑白，后续照常局刷。

<p>
<img src="assets/print/427/lighthouse.png" width="225" alt="默认柔和黑白，山坡上有网点">
<img src="assets/print/427/lighthouse_soft4.png" width="225" alt="平滑四灰，山坡和天空使用相邻灰度">
<img src="assets/print/427/lighthouse_pure4.png" width="225" alt="纯四灰，山脊呈大片色块">
</p>

左起是柔和黑白、平滑四灰和纯四灰。[放大比较](https://jasonbrom.github.io/BK7258-InkCard/compare.html#smooth)。在意白字周围的网点，试纯四灰。想看清几层远山，试平滑四灰。网页按四个等距亮度画出控制器收到的像素。

**已经在读书**　短按中键，再上拨选「书籍信息」。有封面灰度数据时，上下短拨可在柔和黑白、纯黑白、纯四灰、平滑四灰之间选择。[对照小封面](https://jasonbrom.github.io/BK7258-InkCard/compare.html#jacket)。按中键继续读。切换不会改书、书签或阅读位置。书架和书籍信息共用选择，关机后恢复默认。

**在小封面试一次**　「书籍信息」出现封面后向下长拨，也可在快显与打底之间选择。在管理台点击「封面试一次 16 灰」只走快显。书单与正文不会启动实验波形。[四灰选择页](assets/print/427/shelf4_prompt.png) · [小封面纯四灰](assets/print/427/info_pure4.png) · [看大封面](https://jasonbrom.github.io/BK7258-InkCard/compare.html#gc16) · [看书籍信息的小封面](https://jasonbrom.github.io/BK7258-InkCard/compare.html#jacket16)

**没有灰阶提示**　需要卡片能读到原始封面的亮度。纯文字、没有封面的书和固定黑白 ICV1 没有这份数据。书单、目录、正文、快速翻页和播放音乐时沿用黑白。分配临时画面失败时，这一帧回退黑白。控制器报错时，本次开机停用灰阶，避免重复驱动。

下图是早期两种黑白模式的对照。

<p>
<img src="assets/print/416/lighthouse_info.png" width="225" alt="4.0.16 缩小后出现交叉网纹">
<img src="assets/print/418/lighthouse_info.png" width="225" alt="4.0.18 柔和，保留山脊层次">
<img src="assets/print/418/lighthouse_ink.png" width="225" alt="4.0.18 纯黑白，深浅层次减少">
</p>

从左到右为旧版、柔和、纯黑白。原生支持的 JPEG、PNG 封面按块或逐行解码，按覆盖面积缩到不超过 384 × 400 像素。4.0.23 在生成第一次书封时，暂借即将写入的黑白位图多存一位亮度。每行用完再写入网点。之后保留每像素 4 位的缩略图底图，最多 75 KiB。列表、小封面和大封面各自按目标尺寸取样。旧的黑白封面文件没有这些亮度信息，不能还原原图的层次。

柔和模式把一个像素没表示完的明暗分给邻近像素，逐行交替方向。4.0.23 按亮度选择扩散权重，平缓渐变少锐化，明显的字边才加强。这样能减轻规则格纹。纯黑白直接按明暗分界，去掉模拟灰度的网点，也会舍去中间调细节。这两种黑白方式仍输出一位黑白。静态四灰另用[屏厂提供的配置](display.md#静态四灰)。可参看[蛇形误差扩散论文](https://www.imaging.org/common/uploaded%20files/pdfs/Papers/1999/RP-0-93/1796.pdf)、[屏厂规格书](https://admin.osptek.com/uploads/EPD_0426_A02_f14fa2c9ce.pdf)以及[卡片逐行处理实现](../firmware/project/ap/jacket_tone.h)。

借鉴 [KOReader 的网格书架](https://github.com/koreader/koreader/blob/master/plugins/coverbrowser.koplugin/mosaicmenu.lua)和[书目信息缓存](https://github.com/koreader/koreader/blob/master/plugins/coverbrowser.koplugin/bookinfomanager.lua)，卡片把浏览和打开分成两步。列表先显示文件名，空闲时先补选中书的图，再逐本补同一屏的其余书。内存里最多缓存一屏的六本预览。换卡后不用旧图。

- 竖版、横版封面都按比例缩放，空位用白纸补齐。有亮度源就按面积缩小。只有旧黑白图时按区域统计墨点。
- 如果图源损坏、封面格式超出限制，列表仍可用书名、格式和编号辨认。无图不代表正文打不开。
- 打开书后才对当前段分页。章节标题尽量与下文同页，切换字号会重新分页。
- 单独查看封面不修改书签，也不会把读书进度改回第一页。

## 用读卡器，保留原文件名

先结束采集和文件传输，再让卡片彻底断电。装有电池时，仅拔掉 USB 线可能仍在运行。装好 TF 卡后再开机。根目录和 `BOOKS` 都能放书，无须解压。只扫这两层，不进入更深的子目录。

```text
TF 卡
├── BOOKS/
│   ├── 山间漫步.epub
│   ├── 海边的春天.azw3
│   └── 读书笔记.md
└── 森林来信.mobi
```

书架最多列出 128 本，隐藏文件和系统文件会被跳过。暂时没有封面或作者时，仍可按文件名选书。有书名元数据时，打开后会优先显示书名。给自己的文件留些辨识度，尽量避开根目录的 `BOOK.TXT`、`NFC.TXT` 和 `ICB00` 至 `ICB07` 这几组保留名。

| 文件 | 能读什么 | 需要留意 |
| --- | --- | --- |
| EPUB 2 / 3 | 按 OPF 的 spine 顺序重排 XHTML 正文，读取标题、作者和可用书封 | 支持普通 ZIP 存储和 Deflate。固定版式、漫画和脚本交互不适合 |
| MOBI、PRC、AZW、AZW3 | MOBI 文字书、KF8、部分双格式书。支持无压缩、PalmDOC 和 HUFF/CDIC | 只处理可直接读取的正文。KFX、Topaz、加密书不支持，改后缀也无效 |
| PDB | PalmDOC 文字数据库 | PDB 有多种用途，其他数据库不能直接读 |
| TXT、MD、Markdown | 纯文字、段落和标题 | UTF-8 优先，也能读带 BOM 的 UTF-16 和常用 GBK。Markdown 的其他标记可能保留 |
| HTML、HTM、XHTML、FB2 | 标题、段落、换行和实体 | 不执行脚本，不联网加载外部资源 |
| DOCX | `word/document.xml` 里的文字段落 | 不保留页眉、批注、浮动版式，不支持旧版 `.doc` |

## 长篇怎么读

从 4.0.15 开始，**原书入口接收的文件最大为 512 MiB**。选格式时还要看正文的组织方式。长篇优先选分章 EPUB 或 UTF-8 TXT。

| 格式 | 打开时加载的内容 | 遇到大文件时 |
| --- | --- | --- |
| UTF-8 TXT、MD | 约 192 KiB 一段，边界优先靠近换行并避开多字节字符 | 直接定位到当前段。GBK、UTF-16 大书先转成 UTF-8 |
| EPUB | 先读 ZIP 目录与 OPF，按阅读顺序把相邻的小章节合成一段，只解压当前段 | 分组目标约 192 KiB，超过目标的单章单独加载。一个 XHTML 最多 4 MiB，整本塞在一个文件时建议先拆章 |
| MOBI、AZW3、PDB、DOCX、HTML、FB2 等 | 仍按原格式提取正文，提取后最多 4 MiB | MOBI 系列解压后的原始文本流最多 5 MiB，DOCX 的正文 XML、独立 HTML 和 FB2 最多 4 MiB |

**翻到段尾继续下拨即可。** 页码和目录按当前段计算。跳页时先选段，再选段内页码。进度和书签会记下段与段内位置。升级后部分长书的旧进度可能需要重新定位。

分章加载参考了 [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader#data-caching) 和 [Papyrix Reader](https://github.com/maelremrem/papyrix-reader#data-caching) 的做法。山岚在换段时从原书重读，TF 卡上不用再存整本展开的副本。192 KiB 是常规分段目标，目录、解压、封面、排版也会占用内存。

书封可用基线 JPEG 或非隔行 PNG，按比例缩到 384 × 400 的范围内。无法解码书封时仍会尝试显示正文。正文以黑白文字为主，不还原内页插图、原字体与复杂排版。

EPUB ZIP 目录最多 8,192 项、2 MiB，阅读顺序最多 4,096 项，每次打开的条目累计解压预算为 24 MiB。极长的单章、超大的目录或复杂的 Kindle 索引仍可能触发内存或解码限制。

## 用客户端，保留原文件内容

[打开网页书架](https://jasonbrom.github.io/BK7258-InkCard/#reader) 或 Windows 管理台，选择「电子书 → 原书与书架」。安卓端是「文件 → 电子书」。每种目标格式有 8 个空位。固件 4.0.15 可以直接停在书架上接收文件，早期版本请先回空气页。

- 安卓和固件都使用 4.0.15 时，在原书入口选择本地文件。手机先扫描长度和校验值，再分块发送。卡片每收到 256 KiB 就写到 TF 临时文件并回读，最后一块可以更短。整本校验通过才会放上书架。传输期间保持 App 在前台，不要移走源文件。
- 新版 Windows 管理台走蓝牙或 Wi-Fi，网页走蓝牙，连接后看书架有没有「快传到书架」。出现这个按钮就能分块传书，单本原件最多 512 MiB。Windows 与网页的 USB 入口以及旧版客户端保留 4 MiB 上传上限。超过 4 MiB 的原书如需取回或移除，请使用读卡器。
- 蓝牙按 4 KiB 分块传输。传完当前段后检查取消请求，取消时不会提交整本书。传输刚开始时先测速，读数稳定后再估算剩余时间。传多本大书建议用 Wi-Fi 或读卡器。

![客户端在模拟连接下读回一份真实样书的封面，不打开正文](assets/reader-console.png)

连接 4.0.5 及以上显示版后，点书名旁的「封面」单独取图。相同设备和书架下再点一次可以复用缩略图。点「在卡片看封面」可在墨水屏上查看大图，点「阅读」再打开正文。若换过卡或改过书，先刷新书架。4.0.6 可压缩传输封面，小图形、黑白插画受益明显，细密网点图可能直接返回原图。

<p align="center"><img src="assets/android-reader.png" width="28%" alt="安卓端打开试读入口">　<img src="assets/android-shelf.png" width="28%" alt="安卓端预览书架">　<img src="assets/android-jacket.png" width="28%" alt="安卓端显示灯塔封面"></p>

客户端将原件写到 `ICB00.EPUB`、`ICB01.EPUB` 等固定位置，同一个编号可以分别放 EPUB 和 MOBI。写入前会核对位置，已有文件不会被这项导入操作覆盖。传完后点书名即可在卡片上阅读。读卡器手工拷入的文件可以在客户端看到并打开，移除和拷出请用读卡器。客户端只能下载、移除固定位置的文件。

4.0.3 已能在卡上读取原书。要让客户端列出手工拷入的书、按书名选书，卡片和客户端都建议用 4.0.4 或更新的版本。老用户仍可用「TXT 自定义书封」，这一入口写的是根目录 `BOOK.TXT` 和 `BOOK.ICV`，正文限 UTF-8、2 MiB。替换前先导出需要保留的内容。

## 三个键怎么用

| 操作 | 在书架 | 在正文 |
| --- | --- | --- |
| 短拨上 / 下 | 上一本 / 下一本 | 上一页 / 下一页 |
| 长拨上 / 下 | 跨六本移动 | 优先跳原书章节或分页标记，其次找正文标题。没有可用标题时跨十页 |
| 短按中键 | 打开选中的书 | 阅读工具，可切字号、存取书签、查目录、跳页 |
| 长按中键 | 返回 | 返回。约两秒回空气页 |

在目录里长拨一次跨六项。快速翻页后停两秒，让进度写完再断电。每本原书的进度按卡内路径和内容标记分别保存，根目录的 `.IB0` 和 `.IB1` 是交替写入的进度记录。重命名、挪动或修改正文后可能从头开始。旧版文本书沿用 `BOOK0.BIN` 和 `BOOK1.BIN`。

## 手头是 PDF 时

卡片不直接绘制 PDF。电脑上有文字层的文档可先用 [pdf_text.py](../firmware/tools/pdf_text.py) 提取。它在本机运行，默认在原文件旁另存同名 `.md`，不覆盖旧文件。以下命令在仓库根目录执行。

```sh
python -m pip install pypdf
python firmware/tools/pdf_text.py "手册.pdf"
python firmware/tools/pdf_text.py "手册.pdf" --first 12 --last 46 --join-cjk -o "手册节选.md"
```

默认给每页加标题，方便从卡片目录跳回 PDF 页码。用 `--no-labels` 可以取消。`--join-cjk` 尝试拼接较长的中文折行，诗歌和源代码建议保持默认。只有图像的页面会列出页码并跳过。扫描件需先在电脑上 OCR，分栏、表格和缺失字形请对照原文。[pypdf 说明](https://pypdf.readthedocs.io/en/stable/user/extract-text.html)

## 复现三章样书

要检查带图书封和阅读顺序，运行 [folio.py](../examples/reader/folio.py)。它会生成包含 PNG 封面、书名、作者和三章正文的 EPUB 3。默认生成客户端演示用的黑白灯塔版。加上 `--gray` 就会使用对照页中的[灰阶山景图](../examples/reader/north.png)。两种版本正文一致，脚本不会覆盖已有文件。

```sh
python examples/reader/folio.py "灯塔样书.epub"
python examples/reader/folio.py --gray "雾线以北-灰阶测试.epub"
```

在配好固件 SDK 的 Linux 环境里，可让固件的解码和排版代码重新生成画面。输出目录里，`lighthouse16.g16` 是书架，`info16.g16` 是书籍信息页。去掉 `--gray` 就会读取仓库里的黑白灯塔版。

```sh
cd firmware
INK_FRAMES=/tmp/ink-mountain python3 -B tests/story_frames.py --gray
```

### 另一份长文测试

运行 [生成脚本](../examples/reader/sample.py) 只需 Python 标准库。它有意打乱清单顺序，保留正确的阅读顺序和中文文件名。没有自备书也能检查目录、翻页和进度。

```sh
python examples/reader/sample.py "walk.epub"
```

可选装 Calibre 后在电脑上生成相同内容的几种 Kindle 格式。

```sh
ebook-convert walk.epub walk.mobi --mobi-file-type old
ebook-convert walk.epub dual.mobi --mobi-file-type both
ebook-convert walk.epub walk.azw3
```

正文依次是「松风、水声、归途」，各 45 个编号段落，从 `INK1000` 开始，到 `INK3044` 结束。转换器可能另加封面和印刷目录，所以不同版本的总页数不必相等。实测数据见[验证记录](validation.md)。

实现可从 [封面缓存](../firmware/project/ap/book_jackets.inc)、[封面解码](../firmware/project/ap/reader/cover.c)、[文档入口](../firmware/project/ap/reader/document.c)、[ZIP 与 EPUB](../firmware/project/ap/reader/package.c) 和 [Kindle 读取器](../firmware/project/ap/reader/kindle.c) 开始看。格式参考 [W3C EPUB 3.3](https://www.w3.org/TR/epub-33/)、[MOBI 格式资料](https://wiki.mobileread.com/wiki/MOBI)、[PalmDOC](https://wiki.mobileread.com/wiki/PalmDOC) 和 [PNG 规范](https://www.w3.org/TR/png-3/)。
