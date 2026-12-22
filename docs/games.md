# 把一款游戏装进 256 字节

山岚把每次按键当成一个回合。想十秒或想十分钟都可以，棋盘不需要定时重画。设备内只有通用棋盘和规则解释器，取出 TF 卡就没有预装游戏。

[在线试一局](https://jasonbrom.github.io/BK7258-InkCard/#games) · [下载熄灯时刻](https://raw.githubusercontent.com/jasonBrom/BK7258-InkCard/main/examples/lights/G00.IGP) · [给 AI 的开发提示词](game-prompt.md)

<p align="center">
  <img src="assets/screens/game_empty.png" width="24%" alt="空游戏库">
  <img src="assets/screens/game_list.png" width="24%" alt="读到游戏">
  <img src="assets/screens/game_play.png" width="24%" alt="移动光标">
  <img src="assets/screens/game_solved.png" width="24%" alt="过关">
</p>

## 先按一次中键

在管理台打开「游戏模块」，点「试玩熄灯时刻」。第一关光标正好落在黑色十字中心，按下会同时翻转本格和上下左右四格。黑格全部消失即过关。越靠近角落，受到影响的格子越少。试试不移动光标能否过第二关。

想在实物上玩，连接设备后选一个空槽写入。也可以关机断电，直接复制 [G00.IGP](../examples/lights/G00.IGP) 到 FAT32 卡根目录。已有同名文件时改用 `G01.IGP` 至 `G15.IGP` 中的空位。重新进入「功能 → 游戏」会扫描这 16 个位置。

| 操作 | 棋盘上的效果 |
| --- | --- |
| 向上或向下短拨 | 按行从左到右编号，前一格或后一格，首尾相接 |
| 向上长拨 | 回到本行第一格 |
| 向下长拨 | 重开本关 |
| 短按中键 | 执行规则，过关后再按进入下一关，末关回到第一关 |
| 长按中键 | 返回，持续约 2 秒回空气页 |

## 动手改一关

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
python tools/igp.py corner.json G01.IGP
python tools/igp.py corner.json G01.IGP --check
python tools/igp.py examples/lights/lights.json examples/lights/G00.IGP --check
```

第一条命令输出二进制，第二条比对文件和源码。第三条检查[仓库里的六关](../examples/lights/lights.json)。试着把第三条规则改为 `["flip", -1, 0]`，看看原来的解为什么失效。

## 规则表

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
