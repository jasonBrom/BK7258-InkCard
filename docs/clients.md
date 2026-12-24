# 连接和管理卡片

先打开[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)。没有硬件也能看界面、转换相片和试玩游戏。页面上有「模拟预览」时，数值来自内置演示。连接后才会显示卡片读数。

![管理台预览，包含趋势图、卡片模型和页面遥控](assets/console.png)

**想先看看四灰**　打开「相片处理」，把「存储方式」设为 BKG4，点照片放大。顶部三个按钮可比较同一个满屏画面。安卓选「可调」后切换「本地预览」。预览不会写卡或改变相框设置。要让设备使用四灰，请在相框页使用「卡片上的画框」或卡片的「相框样式」。等待封面出现后，阅读器也可以切换灰阶。详见[两种四灰](frame.md#两种四灰)。

**刚连上时怎么看曲线**　只有一个读数时，圆点在图中央。第二个读数到来后，横轴从第一条有效记录画到最后一条。切换指标会按各自的有效读数重新取范围。预热、断连和缺测处留空，统计也跳过这些记录。网页和 Windows 的时间选项限制最多回看多久，安卓看最近五分钟。卡片本身的趋势页另存五分钟间隔的样本，见[卡片上的趋势图](trends.md)。

网页和 Windows 共用 [daisyUI 的 ink 主题](../web/src/style.css)，安卓用原生控件重画。配色、窄色条和切角参考了[终末地界面的社区设计整理](https://icaruszezen.github.io/endfield-ui/design/overview/)。炭黑栏放导航，信号黄标出当前位置和主要动作。模拟、连接中和实机状态同时显示文字，先看这里再操作文件。

## 选哪个客户端

| 要做的事 | Windows x64 | 原生 Android | 网页 |
| --- | --- | --- | --- |
| 看温湿度、IAQ、气压、气阻、等效气体和海拔，切换页面 | 支持 | 支持 | 支持 |
| 连接卡片 | USB、BLE、局域网、直连热点 | USB Host、BLE、局域网、直连热点 | Web Serial、Web Bluetooth |
| 相片、正文、封面和游戏的 TF 文件管理 | 支持 | 支持 | 支持 |
| [书架和原书](reader.md) | 导入、导出、选书、翻页 | 导入、导出、选书、翻页 | 导入、导出、选书、翻页 |
| 预览 | 可旋转的 3D 模型 | 可拖动的透视图 | WebGL 2，受限时显示平面图 |
| 设备设置、重启、恢复默认设置 | 卡上确认 | 卡上确认 | 卡上确认 |
| 下发定时采集，下载周期，导入导出模型 | 支持 | 支持 | 支持 |
| 按实物分组、独立验证、生成 AI-Studio 训练文件 | 内置气味实验室 | 导出后交给桌面端 | 导出后交给桌面端 |
| NFC | 编辑板上标签模板 | 一碰连接、读写 NDEF、编辑模板 | 编辑模板，读写外部标签取决于 Web NFC |
| [OTA](firmware.md) | Wi-Fi 或 BLE 试传和安装 | Wi-Fi 或 BLE 试传和安装 | 本地核对，支持 Web Bluetooth 时可试传和安装 |

网页通过浏览器的设备接口工作，没有中转服务器。普通网页不能直接打开设备的 TCP 管理端口。网页部署到 HTTPS 或在本机 localhost 运行，选择支持相应接口的浏览器。iOS 和部分内嵌浏览器可能只能使用预览与离线工具。网页的使用范围可查 [Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API)、[Web Bluetooth](https://developer.mozilla.org/en-US/docs/Web/API/Web_Bluetooth_API) 和 [Web NFC](https://developer.mozilla.org/en-US/docs/Web/API/Web_NFC_API)。

## 第一次连接

1. 在卡片上长按中键约 1 秒进入控制中心，选「设置 → 设备管理」。如果当前在子页，先退回或按住 2 秒回空气首页。管理窗口默认开放约两分钟。
2. 客户端点「连接设备」，首次使用选择「首次连接」。USB 用数据线，蓝牙找 InkCard，局域网填卡片上显示的 IPv4 地址。
3. 核对屏幕和客户端的六位数字。相同才在卡片上短按中键。等待显示版本和授权槽位，不要在这个过程中反复切换页面。
4. 下次用同一个客户端选择已有槽位。换浏览器、清除站点数据、换 Windows 用户或卸载 App 可能需要重新授权。卡片有 4 个管理槽位。同一客户端切换通道可沿用自己的槽位。

<p align="center">
  <img src="assets/screens/hub_settings.png" width="24%" alt="选择设置">
  <img src="assets/screens/settings.png" width="24%" alt="设置目录">
  <img src="assets/screens/link.png" width="24%" alt="开启设备管理">
  <img src="assets/screens/06link.png" width="24%" alt="无线与设备">
</p>

「无线与设备」用于给卡片配置网络。「设备管理」用于让某个客户端获得读写权限。需要配网时，用安卓 App 的配网入口，跟着卡片的配对画面操作。配网完成后回到「设备管理」。不要把家庭 Wi-Fi 密码写到 NFC 标签里。

| 遇到的情况 | 先检查这里 |
| --- | --- |
| TF 卡未响应 | 从 4.0.9 起，目录查询能报告卡初始化超时。先停下采集和传输，按[读卡排查](reader.md#读不到卡时)检查。旧版可能只报读写失败 |
| 串口打不开 | 关闭正在占用同一串口的串口监视器或另一客户端。识别的是 USB 桥 `1A86:55D3`。安卓还需支持 OTG 和 USB 权限 |
| 找不到 BLE | 在卡片重新打开「设备管理」，再发起连接。给安卓附近设备权限，旧系统按提示授权定位。Home Assistant 的两种广播都用于上报环境值，不能代替管理窗口 |
| 显示联网却连不上 | 先从 USB 查看当前 IP，检查路由器是否隔离无线终端、是否在访客网络。可用下方的临时直连。只连私有 IPv4 的 TCP 7259。无需公网或端口映射 |
| 页面打开但设置一直未应用 | 切回空气首页、结束采集，在卡片上核对并于 45 秒内确认。取消和超时都保留原设置 |
| 切到小智被拒绝 | 语音唤醒打开时需在卡片本地进入助手，防止远程切页自动开启拾音 |
| 看不到连续数据 | 检查电源、传感器状态、是否正在采集或恢复。超过有效期的值显示为缺测。3D 画面是状态示意，默认不读取私人图片、书页或对话 |

### 不经过路由器，临时直连

<p align="center">
  <img src="assets/screens/settings.png" width="28%" alt="设置第三项临时直连">
  <img src="assets/screens/direct_start.png" width="28%" alt="在卡片确认开启热点">
  <img src="assets/screens/direct_demo.png" width="28%" alt="示意密码，不对应任何实体设备">
</p>

4.0.2 起，路由器下找不到卡片，或现场没有网络，都可以用这个入口。图中的名称和密码是演示数据。

1. 卡片选择「控制中心 → 设置 → 临时直连」，读完提示，短按中键。卡片暂时离开原来的网络，保存的配网资料不变。等到密码页出现 `192.168.58.1`。
2. 在电脑或手机的系统 Wi-Fi 列表手动加入屏幕上那一个 `InkCard-` 热点。每次开启都会重新生成名称和 16 位密码。系统若提示没有互联网，选择保持连接。一次只接一台。
3. Windows 或 Android 客户端选「Wi-Fi → 填入直连地址」。安卓首次使用时按钮写作「填入临时直连地址」。已有授权的设备选原来的槽位。第一次连接要留在密码页核对六位码，超过两分钟可上下拨动重新开放授权。收到配对请求时，短按确认、长按拒绝。
4. 已配对时，在没有六位码的密码页**短按中键**回到空气页，看到页眉的 AP 标记即可操作。需要关掉热点时，再进「临时直连」，在密码页**长按中键**。卡片会尝试重连原路由器。电脑和手机由系统或本人选择下一张网络。

**快捷退出**　仍在热点密码页、没有待确认的数字时，按住中键约 2 秒松开，可关闭热点并直接回到空气页。已经短按回到带 AP 标志的首页时，先重新进入「设置 → 临时直连」。退出后只要没有更换原路由器和密码，通常无须再次配网。

关闭热点后，重新打开客户端的连接窗口，选 Wi-Fi。已保存的路由器地址会自动填回，也可以点「上次局域网」。临时直连不会覆盖它。如果路由器重新分配了地址，以卡片「设备管理」页为准，手动输入一次。成功读取设备信息后才会更新记录。

直连只供本地管理，小智等联网功能会暂停。空闲 10 分钟自动关闭。持续查看仪表盘时约 30 分钟后也会关闭，正在传文件或升级时会等待传输结束。升级重启会结束直连，重连后核对版本。客户端不会替你切换系统网络。热点密码和六位授权码都只用于当次操作，不要发给别人。

### 一碰连接

<p align="center"><img src="assets/android-overview.png" width="23%" alt="安卓概览"> <img src="assets/android-remote.png" width="23%" alt="安卓遥控"> <img src="assets/android-lab.png" width="23%" alt="安卓气体实验室"> <img src="assets/android-nfc.png" width="23%" alt="模拟标签验证"></p>

上图来自 Android 模拟器。手机安装「山岚随行」后，在卡片「功能 → NFC 标签」选「写入伴侣入口」，检查原内容后在板上确认。手机解锁并开启 NFC，贴近天线。标签里只有 `inkcard://connect`。系统可能要求选择打开应用。已有对应授权且蓝牙权限可用时会尝试连接，未授权时仍由用户选择并核对。靠近时有多块同名卡片，请确认要连接的设备。

要写自己的 NDEF 标签，打开 App 的「设置 → NFC 标签」，先读，再确认将写入的内容，按提示重新碰同一张标签并核对回读。只操作自己的可写 NDEF 标签。板上 FM11NT082C 用作双接口标签，板端可以改写本机内容，读写外部实体标签由手机完成。模拟模式不操作真实标签。

### 电池与家庭数据

用 **4.0.18** 或更新的卡片在电池上工作一段时间，不重启，接回电脑进入设置页，点「电池与续航 → 读取本次开机统计」。Android 在设置页点「读取电池运行记录」。持续时间、屏幕驱动和 Wi-Fi 请求分别列出。卡片和客户端都升级到 4.0.19 后，还可核对本次开机的电池采样次数、时序告警、最大延迟和拨轮按键次数。三种用法和统计口径见[电池与续航](power.md)。

要把数据接进 [Home Assistant](home-assistant.md)，选择 InkCard 或 BTHome，在卡片上确认。卡片退出设备管理，蓝牙空闲后再看家庭面板。两个格式都能被附近接收器读取。

### 文件和数据

**相片。** 打开「相框」，安卓从「文件 → 相册」进入。先看构图，再用「对比效果」把同一张图的四种处理放在一起比较。想在卡片上继续换效果，用 BKG4。想兼容旧固件，存成 BKG1。导入已有的 BKG4 再换效果时仍使用文件里的亮度数据。预览缩小后能看见灰色，屏幕上实际由黑白网点组成。[上卡步骤和原图限制](frame.md)

![同一张图的四种网点处理](assets/gallery-compare.png)

<p align="center">
  <img src="assets/android-edit.png" width="31%" alt="安卓相框编辑器">
  <img src="assets/android-proof.png" width="31%" alt="安卓切换黑白转换方式">
  <img src="assets/android-jacket.png" width="31%" alt="安卓读取书封">
</p>

**空气监测。** Windows 4.0.13 能解码固件 4.0.7 至 4.0.13 的扩展空气记录。老版实验室对新版本号可能只显示基础读数，缺少预热状态或导出的屏显值。新版由同一个 USB 解码器判断字段是否可用，遇到两次查询的采样序号对不上，先显示「等待同步」。

**照片和文件传输**　4.0.15 可以在相框、书架和普通菜单里收发文件。安卓端[临时投屏](frame.md#临时投屏)无需 TF 卡。保存文件需要插卡。采集、录音、升级或等待按键确认时，先结束当前操作。旧固件仍需回空气页。

**书架。** 固件 4.0.6 起可按需取回单本书封。使用旧版或书里没有可用封面时，仍可按书名选书。电子书支持在卡片端读取 EPUB、MOBI、AZW3 等原件。电脑和网页选「电子书 → 原书与书架」，手机选「文件 → 电子书」。每种格式 8 个空位。4.0.15 固件支持原书分块写入，每本最多 512 MiB。安卓选「分块传输」，新版 Windows 蓝牙、Wi-Fi 和网页蓝牙选「快传到书架」。Windows 与网页的 USB 入口以及旧版手机上限为 4 MiB。长篇优先选 UTF-8 文本或分章 EPUB。电脑上有一整套书时，可用读卡器复制到 `BOOKS`，保留文件名。卡片与三个客户端的操作见[阅读指南](reader.md)。

旧版 `BOOK.TXT` 和 `BOOK.ICV` 继续可用。要自选插画做封面，请从「TXT 自定义书封」进入。替换正文前先导出需要保留的旧文件。

蓝牙升级需要卡片先装上 4.0.3 或更新的显示版。确认当前管理通道显示「蓝牙」，接好 USB 电源，回到空气主页，在固件升级页先执行一次完整的内存校验。整个过程保持应用在前台。安装完蓝牙会断开，重启后要重新连接并核对运行版本。[分区及升级说明](firmware.md)

记录定时任务时，等卡片返回任务号再断开。任务完成后重新连接，凭任务号下载。采集方法、独立验证和模型文件见 [气体实验室](lab.md)。授权、敏感项和恢复默认设置的影响见 [本地数据与协议](../protocol/README.md)。

## 从源码构建

在仓库根目录开始。Windows 和安卓都能单独编译，不需要先取得 Beken SDK 或 BSEC。下面的 PowerShell 命令使用 PowerShell 7。

### Windows

需要 Go 1.27.3 或更新的兼容版本、Node.js 22.14 或更新的 22.x、npm、64 位 MinGW-w64 的 `windres.exe`、.NET Framework 4.x、Windows 10 或 11 SDK 的 `Windows.winmd`，以及 WebView2 Runtime。框架为 [MyGo](https://github.com/egoist/mygo)，依赖版本在 [go.mod](../desktop/go.mod) 中固定。

```powershell
pwsh -File desktop/build.ps1
Expand-Archive desktop/out/InkCard-Windows-x64.zip -DestinationPath InkCard-win
.\InkCard-win\InkCard.exe
```

脚本会编译蓝牙适配器、运行网页和 Go 测试，再用实际 WebView2 验证管理台和实验室。解压后保留 `InkBle.exe` 及许可文件。已有 npm 依赖可以加 `-Offline`，Go 依赖仍需可用。单独运行自检时使用 `desktop/out/Manager-check.exe --manager-test` 和 `--self-test`。

### 原生 Android

Java 与 Android SDK，最低 Android 8.0，目标 API 36。构建脚本直接调用 AAPT2、javac、D8、zipalign 和 apksigner。已在 Windows 上用 JDK 21、SDK Platform 36.1 和 Build Tools 36.0.0 构建。将 `JAVA_HOME` 和 `ANDROID_HOME` 指向各自安装目录。

```powershell
python android/tests/run.py
pwsh -File android/build.ps1
```

输出 `android/build/InkCard-Android.apk`。默认使用本地测试签名，密钥只保存在构建工作目录。保留相同签名才能覆盖安装。正式分发应传入自己的 `-Keystore` 和 `-KeyAlias`，签名口令从本机 `INKTAP_PASS` 环境变量读取。不要提交密钥、密码或本机的构建目录。

### 浏览器和 GitHub Pages

```sh
cd web
npm ci
npm test
npm run build
npm run preview
```

按终端给出的本机地址打开。调试使用 `npm run dev`。安装 Playwright 与 Chromium 后可运行 `npm run test:ui` 检查 8 个页面在 8 种宽度下的布局、书架比例和相册文件往返。可用 `PLAYWRIGHT` 指定 Playwright 包路径，`TEST_BROWSER` 指定 Chromium 可执行文件。

部署只取 `web/dist`。在仓库 Settings → Pages 选择 GitHub Actions 后，[发布脚本](../.github/workflows/pages.yml) 会在相关源文件更新时重建。静态文件使用相对路径，也可以把同一目录放在自己的 HTTPS 服务上。
