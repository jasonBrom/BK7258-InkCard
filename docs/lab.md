# 从一碟咖啡豆开始

一碟咖啡豆放在卡片旁边，和桌上只留空碟时，十步气阻能分得开吗？今天分得开，明天换一份豆子呢？

第一次用建议先借几分钟，试采 **5 轮**。等你能从 TF 卡读回 **50 行**完整数据，再动手采半小时。下面的配图来自固件测试帧和客户端，带咖啡豆标签的训练、验证截图使用同一组**模拟数据**，只演示操作。

[先试采](#先试采五轮) · [给样本编号](#一份样品用一个编号) · [本机训练](#在电脑上直接训练) · [博世训练](#在博世-ai-studio-训练) · [独立验证](#换一份样品再试) · [写入卡片](#把模型放回卡片)

## 对照博世的做法

[博世官方咖啡实验](https://www.bosch-sensortec.com/software/bme/docs/overview/getting-started.html)从普通空气开始，依次录制浓缩咖啡、普通空气、过滤咖啡。照着看一遍，重点留意样品放入和移开的时间。这里用空碟和室温咖啡豆，只做两类，省去热咖啡带来的水汽。

| 步骤 | Bosch Sensortec 官方教程 | 用山岚时 |
| --- | --- | --- |
| 选硬件与加热曲线 | [BME690 说明](https://www.bosch-sensortec.com/software/bme/docs/IntroducingBME690/overview.html) · [配置开发板](https://www.bosch-sensortec.com/software/bme/docs/process-steps/configure-board.html) | 一颗 BME690。直接选 HP-354，不用把开发板固件或 `.bmeconfig` 放进 TF 卡 |
| 采集 | [Record Data](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html) | 每次任务只放一种样品，记下任务号 |
| 导入与分组 | [Import Data](https://www.bosch-sensortec.com/software/bme/docs/process-steps/import-data.html) · [Collect Specimens](https://www.bosch-sensortec.com/software/bme/docs/process-steps/collect-specimens.html) | 先把 TF 上的 CSV 导进 Windows 客户端，按实物编号，再导出博世格式 |
| 训练与导出 | [Train Algorithms](https://www.bosch-sensortec.com/software/bme/docs/process-steps/train-algorithms.html) · [Evaluate Algorithms](https://www.bosch-sensortec.com/software/bme/docs/process-steps/evaluate-algorithms.html) | 选择对应的 BME690 配置。导出的 `.config` 要在电脑端封装后再写卡 |

**先分清两份数据。** 如果只想知道半夜房间有没有变闷，留在空气首页，之后读 `AIR2.CSV`。训练气味模型需要逐步改变加热温度，记录每一步的气阻。两项工作共用传感器，做气味实验时空气监测会暂停。

## 先试采五轮

1. 卡片装好 FAT32 格式的 TF 卡，回到空气首页。打开[管理台的气体实验室](https://jasonbrom.github.io/BK7258-InkCard/#gas)，先连接设备。安卓从「实验 → 气体实验室」进入。
2. 把空碟放在固定位置。选 **HP-354、未标记、按有效周期、5 轮、重复 1 次**。安卓对应「每批目标 → 5 轮」。
3. 点「开始采集」，等卡片返回任务号。离线任务由板子执行，收到任务号后可以断开客户端。保证卡片有电，留着 TF 卡，别在中途换样品。
4. 结束后在「导出采集数据」填任务号和批次 `1`，导出原始 CSV。查看有效周期数和校验结果。5 轮完整数据是 50 行，没有表头。物理周期号可能跳号，保留原样。

![网页演示，HP-354 试采 5 轮的设置和批次导出入口](assets/guide/gas-five.png)

**要等多久？** HP-354 每轮 10 步，总长 77 个 140 毫秒的计时单位，约 10.78 秒。5 轮加热约 54 秒，另算起步、冷却和补采。30 分钟理论上能装下约 167 轮。开发板传感器数量、加热曲线和休息间隔都能改变周期数，没必要追着视频里的数字凑行数。看[加热参数和解码](../desktop/internal/hp/cycle.go)。

## 一份样品用一个编号

先约定两类，`空气` 和 `咖啡豆`。空碟留在原位，换样时记录时间。等气阻回到接近背景的水平，再采下一组空气。每次记录距离、通风、温湿度和供电方式。不要把粉末或液体送到传感器上。

正式采样改成「连续 30 分钟」。先做一组背景，再做一组咖啡豆。换一天、换一份独立样品，调换采集顺序。别让模型只见过清晨的空气和午后的咖啡。

![普通空气，HP-354，连续半小时。采集参考中可以直接打开博世官方文档](assets/guide/gas-half-hour.png)

| 用途 | 空气 | 咖啡豆 | 怎么安排 |
| --- | --- | --- | --- |
| 训练 | `air-01`、`air-02` | `bean-01`、`bean-02` | 两次独立布置，每类至少两组才能开始本机训练 |
| 独立验证 | `air-03` | `bean-03` | 在训练和挑选模型时都没用过 |
| 外部干扰 | `tea-01` | — | 放一份干茶叶，检查模型会不会把陌生气味认成咖啡豆 |

同一碟豆子连采六批，编号都填 `bean-01`。即使生成一千轮，也只有一份独立样品。要采 **3 小时背景**，选「背景空气 → HP-354 → 连续 30 分钟 → 重复 6 次」。6 批净采样 180 分钟，批间恢复另外计时。

## 把数据带回电脑

在 Windows「气体实验室」点 **样本与训练**。进入「项目设置」，填写两类的名称，指定「空气」为背景。点「样本库」后选一种导入方式。

- **已下载单批**　点「导入 CSV」，保留客户端生成的文件名，例如 `J012ABCD-B001-HP-354.csv`。
- **整项任务**　用读卡器打开 TF 卡，或拷贝完整的任务文件夹。点「导入 TF 任务」，选 `J012ABCD/PLAN.BIN`。同一目录的 `TASK.TXT` 写着计划，`B001.CSV` 起逐批编号，`END.TXT` 写着实际结果。没有结束记录时，先核对是否断电或任务尚未结束。
- **电脑直采**　在「实时采集」选「电脑 + TF」。这种方式需保持 USB 和客户端连接。按相同原则为每一批填写实际类别、用途和实物编号。

在样本库选「标记」，核对用途、实物编号、类别和备注，再确认。确认后标记会锁定。训练组可以预先约定剔除起始几轮，验证和外部干扰须从第一轮开始。开头的试采留作「未标记」。

![样本库示例，共 4 个训练组、2 个验证组和 1 个外部干扰组，数据为模拟生成](assets/guide/lab-library.png)

<details>
<summary>点「查看」后怎么读十步曲线？CSV 的 13 列是什么？</summary>

![一批模拟咖啡豆指纹的回放](assets/guide/lab-detail.png)

看同一步在不同周期里的变化。不同步的加热温度和持续时间不同，把相邻两步的起伏直接当成气味变化容易误判。导入器检查时间、测量索引、步号和校验值。请保留原文件，避免表格软件另存时改写整数。

| 列 | 内容 |
| --- | --- |
| 1～3 | 板代号、传感器代号、会话号 |
| 4～7 | 物理周期、步号 0～9、测量索引、设备毫秒 |
| 8～11 | 温度 ×100、相对湿度 ×100、气压 Pa、气阻 Ω |
| 12～13 | 物理标签、该轮十个端点的 CRC32 |

HP-354 与 HP-501 轮换时，卡片为两条曲线分开建批次。当前分类流程只接收 HP-354。HP-501 可单独导出作比较，不能把两份文件拼成 20 步。参见[板端写入](../firmware/project/ap/offline.c)和[博世原始数据规范](https://www.bosch-sensortec.com/software/bme/docs/technical-specification/bmerawdata.html)。

</details>

## 在电脑上直接训练

打开「训练模型」，先查左栏的件数。图中每类有两组训练样品，每组模拟了 28 轮，去掉开头 2 轮，最终每类 52 轮。正式采集以实际有效周期为准。

点右侧 **训练本机模型**。客户端用十步气阻的相对变化训练分类器，并留下训练快照。输出是山岚的 `ICL1`，不用安装博世工具。接着去[独立验证](#换一份样品再试)。

![左栏有样本分布和 AI-Studio 导出，右栏可直接训练本机模型](assets/guide/lab-train.png)

## 在博世 AI-Studio 训练

需要博世神经网络时走这一条。从[博世软件页](https://www.bosch-sensortec.com/en/software-tools/software/bme688-and-bme690-software/)按许可取得工具。本项目核对过的组合是 **BME AI-Studio Desktop 3.2.1 与 BSEC 3.3.0.1**，见[博世导出兼容表](https://www.bosch-sensortec.com/software/bme/docs/process-steps/evaluate-algorithms.html)。其他版本的按钮和导出格式可能有差别。

1. **训练模型 → 按连续片段导出**。缺轮时自动拆段。快照里的 `Raw` 只含训练组。保留 `Audit`、对应表和导入说明。要保留整批的原始时间缺口，才选「按批次导出」。
2. **Specimen Collection → Import Data**。新建 BME690 工程，导入 `Raw` 里的 `.bmerawdata`，同名的 `.bmelabelinfo` 放在一起。核对单传感器、HP-354、RDC-1-0 Continuous、周期和丢弃数。标签 0 的未标记时间段要按现场记录划分。
3. **My Algorithms → Classification**。按对应表分组。不同文件若来自同一份实物，仍然算一组。训练后检查混淆矩阵，记下 Class A、B 等的实际顺序。Neural Net 列表里的网络要和卡片的加热配置匹配。
4. **Training Results → Export for BSEC**。选择匹配版本。在电脑实验室选「选择 BSEC 库」，加载本机有许可的 `BSECLibrary64.dll`，用「导入博世配置」载入 `.config`，按输出通道顺序填入 2～4 个类别。核对通过后封装为 `ICM3`。

`.config` 直接改名不能在卡上用。已有 `.bmespecimen` 时还可以用「核对博世样本」检查所选测点和快照是否对应。

## 换一份样品再试

选「独立验证 → 运行独立验证」。先看哪一类容易漏掉，再看干扰样品有没有被误收。只要根据错答调整过参数或挑过模型，下一次判断效果就要另留一组新样品。

![模拟验证，两个已知样品都答对，单类只有一件，界面仍提示证据不足](assets/guide/lab-check.png)

这组演示里，已知样品 **2/2** 都答对了，空气和咖啡豆却各只有一件。每类召回率的 95% Wilson 下限只有 **20.7%**。目标设在 90% 时，软件会提示证据不足。即使把这两件样品每件再测一百轮，独立件数也没有增加。[评分实现](../desktop/internal/lab/metrics.go)

## 把模型放回卡片

1. 在管理台导出原来的 `GASMODEL.BIN`，单独留好。确认卡片空闲。
2. 在电脑实验室「写入设备」核对模型号和类别顺序。可以 USB 写入、写读卡器或另存文件。验证不足时，工程试用只能检查能否传输和运行。不要把试用结果当作识别率。
3. 手动拷贝时把 `GASMODEL.BIN` 放在 TF 卡根目录。卡片彻底断电后再装卡。网页和安卓也可导入封装好的 `ICL1` 或 `ICM3`。
4. 卡片打开「功能 → 气体识别」，按中键，选「十步识别」。核对实际使用的模型号。用另一份样品盲测，先记结果，再写现场实况。

![卡片气体识别、电脑直采和示例结果。此处的香薰来自独立的固件界面样例](assets/sample.png)

如果总是判反，先查模型通道顺序和现场编号。总是同一类，回头看摆放顺序、温湿度和背景是否恢复。遇到「未知气味」先留着这个结果，检查加热步骤有没有缺失。不要为了让这一轮答对就交换标签。
