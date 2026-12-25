// Fixed 4.1.4 host-test screens and synthetic readings. No radio, account or sensor access.
window.inkLessons = [
  {
    key: "air",
    name: "空气趋势",
    chapter: "trends",
    more: "读曲线和导出记录",
    steps: [
      {"screen": "air", "key": "ok", "action": "按一下中键", "title": "这个 79 是怎么来的？", "body": "看左上角。大字是室内空气质量指数，旁边的 3/3 是校准等级。按一下拨轮，看看这四个小时里读数是怎么变的。"},
      {"screen": "iaq", "key": "down", "action": "向下短拨", "title": "曲线上怎么有个缺口？", "body": "最右边是现在，78.6 四舍五入就是首页的 79。往左看，断开的地方缺了一笔有效读数。换一项，注意右上角的单位。"},
      {"screen": "tvoc", "key": "back", "action": "长按中键约 1 秒，松开", "title": "这回是 174 ppb", "body": "这里看的是 TVOC 等效值，刚才的 IAQ 是无单位的指数。两个数不能直接比大小。退回首页，找找它们在哪儿。"},
      {"screen": "air", "key": "done", "action": "", "title": "两个数都找到了", "body": "左上是 IAQ，气压右边是等效 TVOC。刚才两张图断开的地方，是同一笔吗？打开「两条曲线一起看」，点一下「缺测」。"},
    ]
  },
  {
    key: "pair",
    name: "蓝牙配对",
    chapter: "clients",
    more: "安卓碰一碰和电脑连接",
    steps: [
      {"screen": "air", "key": "up", "action": "向上短拨", "title": "从空气页抄条近路", "body": "拨轮在卡片右侧。轻轻往上拨一下，看看能不能直接选中「设置」。这里用的是出厂方向。"},
      {"screen": "settings-focus", "key": "ok", "action": "按一下中键", "title": "光标已经在「设置」了", "body": "黑底的 02 就是选中的那项。平时按住中键约一秒松手也能到控制中心，那条路还要往下拨一次。"},
      {"screen": "settings", "key": "ok", "action": "按一下中键", "title": "进「连接设备」", "body": "第一项就是。把手机的蓝牙打开，解锁后靠近卡片。用电脑的话，打开 Windows 客户端或网页管理台也行。"},
      {"screen": "discoverable", "key": "phone", "action": "在手机上选 InkCard", "title": "等「可发现」出现", "body": "手机上打开山岚随行，点「连接设备」，用蓝牙搜 InkCard。写过碰一碰入口的，手机开着 NFC 贴近后盖也行。约两分钟没连上，在「蓝牙配对」上再按一次中键。"},
      {"screen": "bluetooth-match", "key": "ok", "action": "数字一样，按卡片中键", "title": "先看手机，再看卡片", "body": "六位数字一个一个对。完全一样才在卡片上按中键。拿到实物后，看当时两块屏上各自显示的号码。", "proof": "246810"},
      {"screen": "air", "key": "done", "action": "", "title": "回到空气页就对了", "body": "第一次配对成功后，卡片会自己回到空气页。手机能读出固件版本，就连通了。想接着给卡片配网，先在手机点「断开连接」，保留这次配对。"},
    ]
  },
  {
    key: "wifi",
    name: "Wi-Fi 配网",
    chapter: "clients",
    more: "配网和常见问题",
    steps: [
      {"screen": "air", "key": "up", "action": "向上短拨", "title": "手机能读数，小智还没联网", "body": "先在安卓 App 点「断开连接」，不用清掉原配对。配网要单独占用一下蓝牙。现在从卡片空气页再走一遍。"},
      {"screen": "settings-focus", "key": "ok", "action": "按一下中键", "title": "进「设置」", "body": "这次要把家里路由器的网络名称和密码交给卡片。练习页不需要填任何真实信息。"},
      {"screen": "settings", "key": "ok", "action": "按一下中键", "title": "还是「连接设备」", "body": "蓝牙配对和 Wi-Fi 配网都在这里。"},
      {"screen": "discoverable", "key": "down", "action": "向下短拨", "title": "这次选第二项", "body": "往下拨一下，找到「Wi-Fi 配网」。下面两个「忘记」都用不着。"},
      {"screen": "choose-wifi", "key": "ok", "action": "按一下中键", "title": "让卡片等手机", "body": "先在卡片这边按中键。等它写着「等待手机连接」，再拿手机搜。"},
      {"screen": "wifi-wait", "key": "phone", "action": "在手机上选 InkCard", "title": "换到手机操作", "body": "在山岚随行打开「Wi-Fi 配网」，点扫描，选桌上这张卡。"},
      {"screen": "wifi-match", "key": "ok", "action": "数字一样，按卡片中键", "title": "号码和刚才不一样了", "body": "配网会给出另一组六位数字。只比这一刻手机和卡片上的两组数。相同先按卡片中键，不同就长按拒绝。", "proof": "675315"},
      {"screen": "authorized", "key": "phone", "action": "模拟发送网络配置", "title": "手机已授权", "body": "手机点「号码一致，继续」。在真机上填 2.4 GHz 网络名称和密码，点「加密发送到卡片」。这里仅看操作过程。"},
      {"screen": "joining", "key": "wait", "action": "查看连接结果", "title": "这时手机可以放下了", "body": "接下来是卡片连路由器。等屏幕上有了连接结果再离开，别急着重配。"},
      {"screen": "online", "key": "done", "action": "", "title": "卡片已经连上 Wi-Fi", "body": "这一步接通了路由器。用小智还要能访问服务，第一次如出现绑定码，就按提示绑定。接 Home Assistant 要另外添加集成。"},
    ]
  },
  {
    key: "voice",
    name: "问小智",
    chapter: "start",
    more: "小智设置和按键唤醒",
    steps: [
      {"screen": "air", "key": "down", "action": "向下短拨", "title": "问问屋里怎么样", "body": "假设卡片已经配好 Wi-Fi，绑定也办好了。从空气页往下拨两次，记住左上角这个 79。"},
      {"screen": "photo", "key": "down", "action": "再向下短拨", "title": "经过相框", "body": "封面是卡里自带的「月环远望」。再拨一下就到小智。"},
      {"screen": "voice", "key": "wake", "action": "模拟说「小智小智」", "title": "等它张嘴再说", "body": "看到笑脸下面的唤醒词就喊它一声。这里点按钮看画面就行，练习页不会打开麦克风，也不连小智。"},
      {"screen": "listening", "key": "hear", "action": "模拟提问", "title": "正在听", "body": "试着问「房间的温湿度和空气质量怎么样？」在真机上，看到这个张嘴的表情再开口，第一句不容易漏掉。"},
      {"screen": "local-data", "key": "wait", "action": "看看小智怎么答", "title": "它在取哪一笔数据？", "body": "这次问的是房间，小智会向卡片要最近一组读数。等回答出来，先找「本机已发送」。"},
      {"screen": "answer", "key": "done", "action": "", "title": "答案和空气页对上了", "body": "看下方三格。室温 23.6 ℃，湿度 51.0%，IAQ 78.6。回答里念成了 79。这里还写着读数采完多久才发出去。"},
    ]
  },
  {
    key: "home",
    name: "接到 HA",
    chapter: "home-assistant",
    more: "安装集成、写入配对码和查回执",
    steps: [
      {"screen": "air", "key": "up", "action": "向上短拨", "title": "先把电脑上的事做完", "body": "先给卡片配好 Wi-Fi，在 Home Assistant 装好 InkCard 集成。用 USB 数据线连接管理台，写入 HA 地址和 64 位配对码。这里从写完之后开始。"},
      {"screen": "settings-focus", "key": "ok", "action": "按一下中键", "title": "还差卡片上的开关", "body": "刚写好配对资料时，上报默认关着。到设置里打开它。"},
      {"screen": "settings", "key": "up", "action": "向上短拨", "title": "从第一项往上走", "body": "Home Assistant 排在第七项。从第一项往上拨，光标就跳到列表末尾了。"},
      {"screen": "device", "key": "up", "action": "再向上短拨", "title": "到了「设备信息」", "body": "不用进去。它上面一行就是 Home Assistant。"},
      {"screen": "home-focus", "key": "ok", "action": "按一下中键", "title": "选中 Home Assistant", "body": "只看「Wi-Fi 上报」这一项。看到「未配对」就先回电脑上检查，别反复按。"},
      {"screen": "switch-off", "key": "ok", "action": "按一下中键", "title": "把「关」切到「开」", "body": "卡片有电、家里网络能访问 HA，就可以开了。保持 USB 供电，方便接下来核对。"},
      {"screen": "reporting", "key": "done", "action": "", "title": "开关打开了，报告收到没？", "body": "到管理台点「读取状态」，看「收到回执 / 尝试」左边的数。过一分多钟再读一次，数字增加才说明 HA 又确认收到了。"},
    ]
  },
  {
    key: "photo",
    name: "给照片留白",
    chapter: "frame",
    more: "相框、投屏和灰度原图",
    steps: [
      {"screen": "air", "key": "down", "action": "向下短拨", "title": "拿一张内置图试试", "body": "从空气页往下拨一下。没插 TF 卡，也能用卡片自带的两张图。"},
      {"screen": "photo", "key": "ok", "action": "按一下中键", "title": "把「月环远望」放大", "body": "现在看的是相框里的小图。按中键进入全屏。"},
      {"screen": "fullscreen", "key": "hold", "action": "向上长拨", "title": "给这张图留圈白边", "body": "先停在全屏，再把拨轮向上拨住一会儿。短拨会换图。"},
      {"screen": "frame-style", "key": "ok", "action": "按一下中键", "title": "把「画面」换成「留白」", "body": "看预览和第一行。只换画幅就够了，「图片算法」还让它跟随系统。"},
      {"screen": "mat", "key": "back", "action": "长按中键约 1 秒，松开", "title": "看好效果就退回去", "body": "画幅改完就存了。退回相册看看四个角。"},
      {"screen": "mat-view", "key": "done", "action": "", "title": "月亮还是原来那个月亮", "body": "看四个角，多了一圈细白边。想玩灰度，换一张保留原来明暗层次的照片，试试手册里的 BKG4。"},
    ]
  },
  {
    key: "read",
    name: "调大字号",
    chapter: "reader",
    more: "传书、目录和书签",
    steps: [
      {"screen": "cover", "key": "ok", "action": "按一下中键", "title": "打开《雾线以北》", "body": "从空气页向下短拨三次，走到「电子书」。这张示例卡有六本书，先选一本。只有一本时按中键就直接进正文。"},
      {"screen": "shelf", "key": "ok", "action": "按一下中键", "title": "选左上角这本", "body": "这里已经选好。手册里也放了这本小书，三章，从第一趟船送来的空木箱写起。"},
      {"screen": "first-page", "key": "ok", "action": "按一下中键", "title": "嫌字小，怎么调？", "body": "读到哪一页都能按一下中键打开「阅读工具」。记住现在页脚写着 1 / 3。"},
      {"screen": "reading-tools", "key": "ok", "action": "按一下中键", "title": "选「字号与排版」", "body": "第一项是 24 px。进去后就用现在读的这段做预览。"},
      {"screen": "font24", "key": "down", "action": "向下短拨", "title": "一次加 2 px", "body": "注意右上角，每页现在排 16 行。把字号从 24 px 调到 26 px。"},
      {"screen": "font26", "key": "ok", "action": "按一下中键", "title": "少了一行", "body": "同一段话的断行变了。每页能放 15 行，这个大小合适就按中键去下一项。"},
      {"screen": "spacing", "key": "ok", "action": "按一下中键", "title": "行间留白先不动", "body": "这里保留 16 px。按中键继续往下走。"},
      {"screen": "margins", "key": "ok", "action": "按一下中键", "title": "确认左右边距", "body": "两边各留 32 px。按中键，按新的字号重新排这一段。"},
      {"screen": "reflow", "key": "done", "action": "", "title": "页脚变成了 1 / 4", "body": "还是那趟船，第一页的字大了一点。刚才这一段能排 3 页，现在变成了 4 页。页码按当前段算。"},
    ]
  },
  {
    key: "display",
    name: "静置清屏",
    chapter: "display",
    more: "灰阶和残影排查",
    steps: [
      {"screen": "air", "key": "back", "action": "长按中键约 1 秒，松开", "title": "换条路进设置", "body": "从空气页往里按住拨轮，过一秒松手。按住约两秒会直接回空气页。"},
      {"screen": "tools-focus", "key": "down", "action": "向下短拨", "title": "这次先选中了「功能」", "body": "往下拨一次，移到齿轮图标。"},
      {"screen": "settings-focus", "key": "ok", "action": "按一下中键", "title": "进「设置」", "body": "拨轮方向和显示分开设置。这次只调屏幕。"},
      {"screen": "settings", "key": "down", "action": "向下短拨", "title": "选「显示设置」", "body": "第二项就是。"},
      {"screen": "display", "key": "ok", "action": "按一下中键", "title": "看一下出厂值", "body": "实际用过的卡片会记住自己的选择。这里从默认值开始。"},
      {"screen": "refresh", "key": "down", "action": "向下短拨", "title": "刷新方式先不动", "body": "第一项管每次怎么刷新。我们想让同一张图放久了清一次屏，往下找「静置清屏」。"},
      {"screen": "clear-off", "key": "ok", "action": "按一下中键", "title": "先试 5 分钟", "body": "出厂是关的。按一下切到 5 分钟，继续按还能换别的间隔。"},
      {"screen": "clear-5min", "key": "done", "action": "", "title": "选完已经保存", "body": "在真机上，成功全刷或操作拨轮都会重新计时。空气页日常更新数字不会打断它。想关掉就短按几次，直到回到「关闭」。"},
    ]
  },
  {
    key: "play",
    name: "三步合出 1024",
    chapter: "games",
    more: "安装游戏、自己改一关",
    steps: [
      {"screen": "games", "key": "ok", "action": "按一下中键", "title": "挑一局短的", "body": "先把叠峰 1024 装到空位，进「功能 → 游戏」。这里已经选中了叠峰。"},
      {"screen": "select-game", "key": "down", "action": "向下短拨", "title": "今天不从 2 开始", "body": "选第二个开局「3 步挑战」。"},
      {"screen": "challenge", "key": "ok", "action": "按一下中键", "title": "看第二行那两个 128", "body": "按中键开局。前三行左边的数分别是 512、128、256。"},
      {"screen": "start-board", "key": "hold", "action": "向上长拨，往左推", "title": "先凑一对 256", "body": "拨轮没有左右键。向上长拨是左推，向下长拨是右推。这一手让第二行的两个 128 合在一起。"},
      {"screen": "merge256", "key": "up", "action": "向上短拨", "title": "这次要短一点", "body": "第一列中间是两个 256。往上推一下，让它们合成 512。"},
      {"screen": "merge512", "key": "up", "action": "再向上短拨", "title": "左上角就差一下了", "body": "两个 512 叠在左上角，累计得分 768。再往上推。"},
      {"screen": "won", "key": "done", "action": "", "title": "三步，1792 分", "body": "1024 是最大的方块。得分还要算上前两次合出的 256 和 512。想试试别的走法，点下面的「自己推一局」。"},
    ]
  },
];
