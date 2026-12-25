# 拨轮上的小游戏

[玩叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html) · [最后三步](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit) · [打开游戏管理页](https://jasonbrom.github.io/BK7258-InkCard/#games) · [给 AI 的开发提示词](game-prompt.md)

一款游戏装在一个 256 字节的文件里。卡片负责读按键、算下一步、画棋盘。游戏文件里只放开局或规则。你可以把卡片搁在桌上想一会儿，棋盘不会自己往下走。

| 游戏 | 直接下载 | 修改关卡 | 卡片要求 |
| --- | --- | --- | --- |
| 叠峰 1024 | [G01.IGP](https://raw.githubusercontent.com/jasonBrom/BK7258-InkCard/main/examples/summit/G01.IGP) | [两种开局](../examples/summit/summit.json) | 显示固件 4.1.4 起，IGP2 |
| 熄灯时刻 | [G00.IGP](https://raw.githubusercontent.com/jasonBrom/BK7258-InkCard/main/examples/lights/G00.IGP) | [六关](../examples/lights/lights.json) | 支持 IGP1 的显示固件 |

## 装到卡片上

Windows 和网页管理台打开「游戏模块」，点试玩或导入 .IGP。安卓打开「文件 → 游戏」。确认保存位置空闲，再选「安装到卡片」。模拟预览只写入临时空间。

也可以用读卡器。卡片完全断电后取下 TF 卡，把文件复制到卡的根目录，安全弹出再装回。文件名从 `G00.IGP` 到 `G15.IGP` 都可用。遇到同名文件，改用空闲的编号。开机进「功能 → 游戏」就能看到标题。

## 叠峰 1024

<p align="center">
  <img src="assets/screens/ridge_library.png" width="24%" alt="选择叠峰">
  <img src="assets/screens/ridge_challenge.png" width="24%" alt="三步挑战的开局">
  <img src="assets/screens/ridge_merge.png" width="24%" alt="左推后得到 256">
  <img src="assets/screens/ridge_won.png" width="24%" alt="三步登顶">
</p>

第一次玩，选「3 步挑战」，按中键开始。盯着第一列看。

1. **向左**。第二行的两个 128 合成 256。
2. **向上**。两个 256 合成 512。
3. **再向上**。左上角出现 1024，三次合并共得 1792 分。

| 操作 | 卡片默认拨轮 | 电脑、手机 |
| --- | --- | --- |
| 上、下 | 向上、向下短拨 | 按方向键或滑动 |
| 左、右 | 向上、向下长拨 | 按方向键或滑动 |
| 撤一步 | 对局中短按中键 | 点「撤一步」，网页也可以按 Z |
| 退出 | 长按中键回游戏列表，按住约 2 秒回空气页 | 返回上一页或关闭 |

自由登山从 2、2、4 开始。每次把数字推到一边，碰到相同的就合并。四个 2 一起推会变成两个 4。再推一次，才会变成 8。空推不计步，也不会补块。新块从刚刚移动过的一行或一列的另一头进入。撤一步再走同一方向，新块仍会落在原处。

卡片退出游戏后不留存档。单独打开网页版时，自由局在当前浏览器本地续玩。挑战局的补块顺序固定，超过目标步数也可以继续走。

### 换一副开局

复制 [summit.json](../examples/summit/summit.json)，改标题和 `tiles`。每行四格，共四行，`0` 表示空格，数字填 `2、4、8、16、32、64、128、256、512`。开局至少要留一个空格和一块数字。`par` 取 1 到 99 表示目标步数，填 0 或省略就进入自由局。

```sh
python tools/igp.py examples/summit/summit.json examples/summit/G01.IGP --check
python tools/igp.py mygame.json G02.IGP
python tools/igp.py mygame.json G02.IGP --check
```

编译器检查棋盘和文件格式。想知道自己设计的挑战几步能解，在管理台导入后实际走一遍。所有挑战都用初始种子 413。可以参考[网页回放测试](../web/tests/ridge.test.ts)。

## 熄灯时刻

<p align="center">
  <img src="assets/screens/game_empty.png" width="24%" alt="空游戏库">
  <img src="assets/screens/game_list.png" width="24%" alt="读到游戏">
  <img src="assets/screens/game_play.png" width="24%" alt="移动光标">
  <img src="assets/screens/game_solved.png" width="24%" alt="过关">
</p>

### 先按一次中键

在管理台打开「游戏模块」，点「试玩熄灯时刻」。第一关光标正好落在黑色十字中心，按下会同时翻转本格和上下左右四格。黑格全部消失即过关。越靠近角落，受到影响的格子越少。试试不移动光标能否过第二关。

| 操作 | 棋盘上的效果 |
| --- | --- |
| 向上或向下短拨 | 按行从左到右编号，前一格或后一格，首尾相接 |
| 向上长拨 | 回到本行第一格 |
| 向下长拨 | 重开本关 |
| 短按中键 | 执行规则，过关后再按进入下一关，末关回到第一关 |
| 长按中键 | 返回，持续约 2 秒回空气页 |

### 动手改一关

把下面内容存成 `corner.json`，从仓库根目录使用 Python 3.10 或更新版本。只需要标准库。

```json
{
  "title": "折角",
  "size": [3, 3],
  "press": [["flip", 0, 0], ["flip", 1, 0], ["flip", 0, 1]],
  "levels": [{
    "start": ["##.", "#..", "..."],
    "goal":  ["...", "...", "..."],
    "cursor": 0,
    "solution": [0]
  }]
}
```

```sh
python tools/igp.py corner.json G02.IGP
python tools/igp.py corner.json G02.IGP --check
python tools/igp.py examples/lights/lights.json examples/lights/G00.IGP --check
```

第一条命令输出二进制，第二条比对文件和源码。第三条检查[仓库里的六关](../examples/lights/lights.json)。试着把第三条规则改为 `["flip", -1, 0]`，看看原来的解为什么失效。

### 规则表

- 同一包使用一个 `title`、一组 `press` 和一种 `size`。标题为 1～30 个 UTF‑8 字节，可用基本汉字 U+4E00～U+9FFF 和可打印 ASCII，首尾不能是空格。宽和高各取整数 2～5。
- `levels` 含 1～8 关。每关都有起点 `start` 和目标 `goal`，两者必须不同。`#` 表示亮灯，屏幕涂黑，`.` 表示熄灯，屏幕留白。每行宽度、行数都要符合棋盘尺寸。
- 左上格为 0，编号为 `y × 宽 + x`，`cursor` 省略时为 0。`solution` 只列每次按中键时所在格的编号，不列移动。编译器会回放给定解。没写时使用广度优先搜索，最多保留 150000 个状态。大棋盘建议自己提供解。解答不会打包上卡。
- 每次按下，从第 1 条开始按顺序跑 1～16 条指令。偏移量相对光标，右和下是正方向，各在 −4～4 内。判断读到之前指令刚写入的值。越界读取视为熄灭，越界写入和交换忽略。

| 编号 | 数组写法 | 效果 |
| --- | --- | --- |
| 1 | `["flip", dx, dy]` | 黑白互换 |
| 2 | `["on", dx, dy]` | 涂黑 |
| 3 | `["off", dx, dy]` | 擦白 |
| 4 | `["skip_dark", dx, dy, n]` | 该格为白就跳过接下来 n 条 |
| 5 | `["skip_lit", dx, dy, n]` | 该格为黑就跳过接下来 n 条 |
| 6 | `["swap", dx, dy]` | 与光标格交换 |

只有两条判断指令有第四个参数。n 至少为 1，最多为本指令后剩余的条数。执行结束后比较整盘和目标，步数只统计落子。

## IGP1 二进制格式

多字节无符号数按小端存储。文件固定为 256 字节，编译器将空位清零。固件不执行外部机器码，模块没有网络、文件、声音或波形控制指令。

| 偏移 | 内容 |
| --- | --- |
| 0～3 | ASCII `IGP1` |
| 4～7 | 对 8～255 全部 248 字节计算的 `zlib.crc32` |
| 8～12 | 宽、高、关卡数、指令数、标题字节数，各 1 字节 |
| 13～15 | 保留为零 |
| 16～47 | UTF‑8 标题与填充 |
| 48～143 | 至多 8 条，每条 12 字节。起点和目标各 32 位，最低位是左上格，再跟光标 1 字节和 3 个零 |
| 144～207 | 至多 16 条，每条 4 字节。操作码、带符号 dx、带符号 dy、跳过条数，普通操作末字节为零 |
| 208～255 | 保留为零 |

新增指令需同步 [C 解释器](../firmware/project/ap/module.h)、[Python 编译器](../tools/igp.py)、[网页解释器](../web/src/game.ts) 和 [Android 文件校验](../android/link/src/dev/inkcard/link/Media.java)。如果语义不再兼容，请另起文件标记。普通关卡只需改 JSON。

## IGP2 二进制格式

文件仍为 256 字节，校验值和标题沿用上表的位置。未使用的字节都填零。

| 偏移 | 内容 |
| --- | --- |
| 0～3 | ASCII `IGP2` |
| 8～12 | 宽 4、高 4、开局数 1～8、引擎编号 1、标题字节数 |
| 48～207 | 每种开局占 20 字节。先放 16 格，逐行从左往右。0 为空格，1～9 代表 2 的相应次幂。再放 1 字节 `par` 和 3 个零 |
| 208～255 | 保留为零 |

对照实现见[卡片](../firmware/project/ap/ridge.h)、[手机](../android/link/src/dev/inkcard/link/Ridge.java)和[网页](../web/src/ridge.js)。[完整走法](../examples/summit/replay.txt)里的 U、R、D、L 表示上、右、下、左，测试用的自由局种子是 1。
