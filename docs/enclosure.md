# ID62R 外壳配色与尺寸资料

PCB1 用 ID62R 外壳，合盖后 **73.2 × 125 × 8.5 mm**（宽 × 高 × 厚）。PA12 尼龙效果图左边是石墨色，右边是尼龙原色。实际颜色和手感随打印工艺而变化。

[**下载前后壳 STEP 和 STL**](https://github.com/jasonBrom/BK7258-InkCard/raw/refs/heads/main/downloads/InkCard-ID62R-STEP-STL.zip) · [侧面开孔](assets/inkcard-detail.jpg) · [采购和装配](parts.md)

![ID62R 石墨色和尼龙原色](assets/intro/inkcard.jpg)

## 打印和改尺寸

解压后，`Front` 是前框，`Rear` 是后盖，各做一件。改孔位用 STEP，直接切片用 STL。导入时选毫米，比例 1∶1。网页管理台里的 GLB 只供预览。

## 先试装，再合盖

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="assets/intro/assembly.jpg">
  <img src="assets/hardware/id62r-assembly.gif" alt="ID62R 前壳与屏幕、PCB1 与电池、NFC 线圈和后盖的相对位置，四角螺钉固定后展示整机。">
</picture>

装外放要另量 3525 腔体、走线和出声孔的位置。

- 对着屏幕开窗看四条边，确认没有压到显示区，排线有地方走。
- 先在桌上试一次拨轮，装上后壳再试一次。上下拨、往里按，都应该能回弹。手感变紧先看侧边开口和引线位置。
- 确认电池封边、引线和 NFC 线圈都避开四角螺柱。ID62R 样机用 4 颗 M2 × 5 mm 螺钉固定后盖。
- 拿常用的 USB 插头比一比，看看插头外壳会不会顶住侧壁。需要返工，先断开 USB 和电池。

## 更新预览

正常编译客户端用仓库里的 GLB 就行。需要重新打包预览时，把同一版的 `ID62R_Front_mm.stl` 和 `ID62R_Rear_mm.stl` 放进 `ID62R` 目录。两个文件都要用二进制 STL，单位为毫米。在仓库根目录运行下面的命令，会更新现有的 GLB。

```sh
python3 tools/case_pack.py ./ID62R --output web/src/id62r.glb
```

[打包脚本](../tools/case_pack.py)先比对这两个文件的校验值，匹配后统一坐标、压缩顶点，再写入 GLB。遇到 `Expected the checked ID62R`，先查拿到的是哪一版前后壳。同一套壳重新导出 STL，文件内容也可能改变。

如果自己改壳，先确认单位、屏幕朝向和开窗位置，再相应修改脚本里的文件校验值、坐标变换和[预览坐标](../web/src/chassis.ts)。最后在客户端翻到背面，检查 NFC 标志和各个接口有没有跑位。
