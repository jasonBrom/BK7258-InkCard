# 把书放到山岚上

用读卡器把一本无加密的 EPUB 原样复制到 FAT32 卡的 `BOOKS` 文件夹。装回卡片后从空气页向下拨三次，进入「电子书」，按中键。书架有多本书时，上下拨选书，再按中键打开。

![多书书架、封面和三章正文](assets/reader.png)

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

借鉴 [KOReader 的网格书架](https://github.com/koreader/koreader/blob/master/plugins/coverbrowser.koplugin/mosaicmenu.lua)和[书目信息缓存](https://github.com/koreader/koreader/blob/master/plugins/coverbrowser.koplugin/bookinfomanager.lua)，卡片把浏览和打开分成两步。书架先列文件，空闲时优先补选中书的图，然后逐本补同一屏的其余书。内存里最多缓存一屏的六本预览。换卡后不用旧图。

- 竖版、横版封面都按比例缩放，空位用白纸补齐。网格缩略图按区域统计墨点，减少细线被跳过的问题。
- 如果图源损坏、封面格式超出限制，列表仍可用书名、格式和编号辨认。无图不代表正文打不开。
- 真正开始阅读时才排全文。章节标题尽量与下文同页，切换字号会重新分页。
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

书架最多列出 128 本，隐藏文件和系统文件会被跳过。第一次先看文件名，封面和作者会陆续补上。有书名元数据时，打开后会优先显示书名。给自己的文件留些辨识度，尽量避开根目录的 `BOOK.TXT`、`NFC.TXT` 和 `ICB00` 至 `ICB07` 这几组保留名。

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
| 长拨上 / 下 | 跨六本移动 | 跳到上一处或下一处章节标题。没有可用标题时跨十页 |
| 短按中键 | 打开选中的书 | 阅读工具，可切字号、存取书签、查目录、跳页 |
| 长按中键 | 返回 | 返回。约两秒回空气页 |

目录从正文标题建立，能识别常见中文章名、`Chapter 1` 和 `# 标题`。目录与原书导航可能不同。快速翻页后停两秒，让进度写完再断电。每本原书的进度按卡内路径和内容标记分别保存，根目录的 `.IB0` 和 `.IB1` 是交替写入的进度记录。重命名、挪动或修改正文后可能从头开始。旧版文本书沿用 `BOOK0.BIN` 和 `BOOK1.BIN`。

## 手头是 PDF 时

卡片不直接绘制 PDF。电脑上有文字层的文档可先用 [pdf_text.py](../firmware/tools/pdf_text.py) 提取。它在本机运行，默认在原文件旁另存同名 `.md`，不覆盖旧文件。以下命令在仓库根目录执行。

```sh
python -m pip install pypdf
python firmware/tools/pdf_text.py "手册.pdf"
python firmware/tools/pdf_text.py "手册.pdf" --first 12 --last 46 --join-cjk -o "手册节选.md"
```

默认给每页加标题，方便从卡片目录跳回 PDF 页码。用 `--no-labels` 可以取消。`--join-cjk` 尝试拼接较长的中文折行，诗歌和源代码建议保持默认。只有图像的页面会列出页码并跳过。扫描件需先在电脑上 OCR，分栏、表格和缺失字形请对照原文。[pypdf 说明](https://pypdf.readthedocs.io/en/stable/user/extract-text.html)

## 复现三章样书

要检查带图书封和阅读顺序，运行 [folio.py](../examples/reader/folio.py)。它会生成包含 PNG 封面、书名、作者和三章正文的 EPUB 3。网页和手机的演示也用这本书。

```sh
python examples/reader/folio.py "灯塔样书.epub"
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
