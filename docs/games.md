# 拨轮上的小游戏

[玩叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html) · [最后三步](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit) · [打开游戏管理页](https://jasonbrom.github.io/BK7258-InkCard/#games) · [给 AI 的开发提示词](game-prompt.md)

拿[最后三步](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)试试手。光看左上角的 512，容易漏掉第二行那两个 128。往左推一下，第一列就不一样了。

一款游戏放在一个 **256 字节**的文件里。卡片处理拨轮输入，算下一步，画棋盘。游戏文件只管开局或规则。中途把卡片搁桌上，回来接着想就行。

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

第一次玩，选「3 步挑战」，按中键开始。拨轮只能上下动，怎么往左推？**向上长拨是左，向下长拨是右。** 看看第一列从上往下的四个数，空格用 · 表示。

| 拨轮怎么动 | 这一手 | 第一列 | 累计得分 |
| --- | --- | --- | ---: |
| 还没动 | 开局 | 512 / 128 / 256 / 8 | 0 |
| 向上长拨 | 左推，第二行的两个 128 合成 256 | 512 / 256 / 256 / 8 | 256 |
| 向上短拨 | 上推，两个 256 合成 512 | 512 / 512 / 8 / 2 | 768 |
| 再向上短拨 | 上推，左上角合出 1024 | 1024 / 8 / 2 / · | 1792 |

在[网页版](https://jasonbrom.github.io/BK7258-InkCard/1024.html#summit)按 ←、↑、↑，在[拨轮上](https://jasonbrom.github.io/BK7258-InkCard/wheel/#play)只用往上拨。第一次往上拨住一会儿，后面两次轻轻一拨就松手。

| 操作 | 卡片默认拨轮 | 电脑、手机 |
| --- | --- | --- |
| 上、下 | 向上、向下短拨 | 按方向键或滑动 |
| 左、右 | 向上、向下长拨 | 按方向键或滑动 |
| 撤一步 | 对局中短按中键 | 点「撤一步」，网页也可以按 Z |
| 退出 | 长按中键回游戏列表，按住约 2 秒回空气页 | 返回上一页或关闭 |

自由登山从 2、2、4 开始。把一行数字推到一边，相同的两块相遇就合并。四个 2 一起推，这一手只能变成两个 4。再推一次，才会变成 8。没推动就不计步，也不补块。新块从刚动过的某行或某列的另一头进来。撤一步，照刚才的方向再推一次，新块还会落在原处。

停在棋盘上可以慢慢想。卡片一旦退出游戏，这一局就不再保存。单独打开网页版时，自由局能在当前浏览器本地续玩。挑战局补块顺序固定，超过目标步数还可以继续。

### 换一副开局

从仓库根目录开始，准备 Python 3.10 或更新版。把 [summit.json](../examples/summit/summit.json) 复制到根目录，另存为 `mygame.json`。改个标题，再把第一关的 `[0, 2, 2, 0]` 改成 `[0, 4, 4, 0]`。先确认输出文件名 `G02.IGP` 没被占用。

- `tiles` 有四行，每行四格。空格填 0，数字可填 2、4、8、16、32、64、128、256 或 512。至少留一个空格和一个数字。
- `par` 填 1～99 表示目标步数。填 0 或省略，就是自由局。

```sh
python tools/igp.py examples/summit/summit.json examples/summit/G01.IGP --check
python tools/igp.py mygame.json G02.IGP
python tools/igp.py mygame.json G02.IGP --check
```

第一条命令核对原版。第二条生成自己的游戏，第三条重新编译并逐字节比对。把 `G02.IGP` 导入管理台，第一关开局应该能看到并排的两个 4，一次左推合成 8。

编译器能检查开局和格式。要知道自己出的题几步能解，还得动手走一遍。挑战局初始种子是 413。[网页回放测试](../web/tests/ridge.test.ts)里有可复现的走法。

## 熄灯时刻

<p align="center">
  <img src="assets/screens/game_empty.png" width="24%" alt="空游戏库">
  <img src="assets/screens/game_list.png" width="24%" alt="读到游戏">
  <img src="assets/screens/game_play.png" width="24%" alt="移动光标">
  <img src="assets/screens/game_solved.png" width="24%" alt="过关">
</p>

### 先按一次中键

在管理台打开「游戏模块」，点「试玩熄灯时刻」。第一关的光标落在黑十字中央，按一次，本格和上下左右四格同时翻面，黑格全消失就过关。换到角上试试，棋盘外的两格够不着，这次只翻三格。

| 操作 | 棋盘上的效果 |
| --- | --- |
| 向上或向下短拨 | 按行从左到右编号，前一格或后一格，首尾相接 |
| 向上长拨 | 回到本行第一格 |
| 向下长拨 | 重开本关 |
| 短按中键 | 执行规则，过关后再按进入下一关，末关回到第一关 |
| 长按中键 | 返回，持续约 2 秒回空气页 |

### 动手改一关

沿用上面的 Python 环境。这一关只翻本格、右边一格和下边一格。在仓库根目录新建 `corner.json`，填下面的内容。第一格编号是 0，开局光标也在这里。先在纸上推一下，按一次后还有几个黑格？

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
python tools/igp.py corner.json G03.IGP
python tools/igp.py corner.json G03.IGP --check
python tools/igp.py examples/lights/lights.json examples/lights/G00.IGP --check
```

前两行生成并核对 `G03.IGP`，第三行检查[仓库里的六关](../examples/lights/lights.json)。原来的三个黑格都能翻白，所以 `solution` 只写一个 0。

把第三条规则改成 `["flip", -1, 0]`，光标左边刚好越界，下面那一格却没翻到。用原解再编译一次，编译器会指出第一关的解不对。试完把这一行改回来。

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

只有两条判断指令带第四个参数。n 最小是 1，最多跳过这条指令后面剩下的条数。所有指令执行完，才拿整个棋盘和目标比较。移动光标不计步。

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

自己出题，改 JSON 就够了。要新增指令，得一起更新 [C 解释器](../firmware/project/ap/module.h)、[Python 编译器](../tools/igp.py)、[网页解释器](../web/src/game.ts) 和 [Android 文件校验](../android/link/src/dev/inkcard/link/Media.java)。旧设备读不懂的新语义应当另起文件标记。

## IGP2 二进制格式

叠峰用 IGP2。文件还是 256 字节，校验值和标题沿用上表的位置。没用到的字节全填零。开局里的 512 到这里用一个字节的 9 表示，读回来再算 2 的 9 次方。

| 偏移 | 内容 |
| --- | --- |
| 0～3 | ASCII `IGP2` |
| 8～12 | 宽 4、高 4、开局数 1～8、引擎编号 1、标题字节数 |
| 48～207 | 每种开局占 20 字节。先放 16 格，逐行从左往右。0 为空格，1～9 代表 2 的相应次幂。再放 1 字节 `par` 和 3 个零 |
| 208～255 | 保留为零 |

对照实现见[卡片](../firmware/project/ap/ridge.h)、[手机](../android/link/src/dev/inkcard/link/Ridge.java)和[网页](../web/src/ridge.js)。[完整走法](../examples/summit/replay.txt)里的 U、R、D、L 表示上、右、下、左，测试用的自由局种子是 1。
