# 连接和管理卡片

没拿到板子也可以先打开[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)。在「模拟预览」里用鼠标拖一下，就能把[外壳](enclosure.md)翻到背面。找一本书试试排版，或者选张照片对比几种显示效果。

要给桌上的卡片传文件，先看[第一次连接](#第一次连接)，等管理台读出固件版本。手机能看见卡片了，小智还上不了网，就跳到[给卡片配网](#让卡片连上路由器)。

![管理台概览和 ID62R 预览](assets/console.png)

想先玩一局，点[叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html)。Windows 和网页从「游戏模块」载入，安卓打开「文件 → 游戏」就能滑动棋盘。试玩可以离线，装到卡片时再选空位。[玩法和文件格式](games.md)

## 选哪个客户端

电脑里有一批书，用读卡器一次拷进 `BOOKS`。手机平时传一两张照片，蓝牙就够了。想给卡片连家里的路由器，第一次要用安卓 App。Wi-Fi 配好以后，小智和 HA 都能自己联网。

| 要做的事 | [Windows x64](#windows) | [原生 Android](#原生-android) | 网页 |
| --- | --- | --- | --- |
| 看温湿度、IAQ、气压、气阻、等效气体和海拔，切换页面 | 支持 | 支持 | 支持 |
| 连接卡片 | USB、BLE、局域网 | USB Host、BLE、局域网 | Web Serial、Web Bluetooth |
| 相片、正文、封面和游戏的 TF 文件管理 | 支持 | 支持 | 支持 |
| [书架和原书](reader.md) | 导入、导出、选书、翻页 | 导入、导出、选书、翻页 | 导入、导出、选书、翻页 |
| 预览 | 可旋转的 3D 模型 | 外壳正视图与页面联动 | WebGL 2，受限时显示平面图 |
| 设备设置、重启、恢复默认设置 | 卡上确认 | 卡上确认 | 卡上确认 |
| 下发定时采集，下载周期，导入导出模型 | 支持 | 支持 | 支持 |
| 按实物分组、独立验证、生成 AI-Studio 训练文件 | 内置气味实验室 | 导出后交给桌面端 | 导出后交给桌面端 |
| NFC | 编辑板上标签模板 | 一碰连接、读写 NDEF、编辑模板 | 编辑模板，读写外部标签取决于 Web NFC |
| [OTA](firmware.md) | Wi-Fi 或 BLE 试传和安装 | Wi-Fi 或 BLE 试传和安装 | 本地核对，支持 Web Bluetooth 时可试传和安装 |

网页通过浏览器的设备接口工作，没有中转服务器。普通网页不能直接打开设备的 TCP 管理端口。网页部署到 HTTPS 或在本机 localhost 运行，选择支持相应接口的浏览器。iOS 和部分内嵌浏览器可能只能使用预览与离线工具。网页的使用范围可查 [Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API)、[Web Bluetooth](https://developer.mozilla.org/en-US/docs/Web/API/Web_Bluetooth_API) 和 [Web NFC](https://developer.mozilla.org/en-US/docs/Web/API/Web_NFC_API)。

## 第一次连接

![进入设置、蓝牙发现和 NFC 写入确认](assets/connect.png)

先只拿起要连的那张卡。默认方向下，空气页往上短拨一次，按中键进「设置」，再按一次进「连接设备」。看到「蓝牙配对」右边的「可发现」，再去手机或电脑点搜索。这个窗口大约开两分钟。过了时间，在「蓝牙配对」上按一次中键就能重开。

| 方式 | 在管理台上做什么 |
| --- | --- |
| 蓝牙 | 点「连接设备 → 蓝牙 → 搜索蓝牙设备」，选择 InkCard。让浏览器或系统打开设备选择器即可 |
| USB | 插数据线，选「USB」。Windows 和网页选择对应串口。安卓需要 USB Host 和数据线或转接头 |
| Wi-Fi | [先用安卓配好网络](#让卡片连上路由器)。回到「连接设备」，在 Windows 或安卓输入卡片显示的局域网地址 |

新设备第一次接入，两边会显示**六位数字**。逐位对一下，相同才在卡片上短按中键。确认配对成功，卡片会回到空气页。客户端能读出固件版本，这次连接就通了。如果卡片还连着另一台设备，先在那边断开。

想看看差一位会怎样？在[配对练习](https://jasonbrom.github.io/BK7258-InkCard/wheel/#pair)里点「试一次号码不符」，长按中键拒绝，再重新核对。练习页不会向附近的卡片发请求。

手机、电脑和浏览器各自记住授权。下次用同一个客户端就能直接连。换网页地址、换浏览器用户或清除网站数据后，可能要重新核对数字。

### 安卓碰一碰

<p align="center"><img src="assets/android-connect.png" width="29%" alt="安卓连接设备"> <img src="assets/android-nfc.png" width="29%" alt="标签管理"> <img src="assets/screens/tag_connect.png" width="29%" alt="卡片确认写入入口"></p>

1. 背面标签已有连接入口，直接看下一步。还没写过，在「功能 → NFC 标签 → 查看标签」检查原内容。确定可以覆盖，再选「写入碰一碰入口」。先移开手机，在卡片上按中键。
2. 卡片进「设置 → 连接设备」。手机开蓝牙和 NFC，解锁后贴近背面的 NFC 标记。弹出应用列表就选山岚随行，按提示允许访问附近设备。
3. App 读到这个标签会开始蓝牙连接，第一次仍要核对六位数字。传书和传照片走蓝牙。标签里没有 Wi-Fi 密码和配对凭据，直接点 `inkcard://connect` 这个普通链接只会打开连接页。

背面还可以放自己的文字或网址。把内容存成 TF 卡的 `NFC.TXT`，进「功能 → NFC 标签 → 写入 NFC.TXT」确认。想从手机改写外部标签，先读，核对新内容，再按提示贴回同一张可写标签。

### 让卡片连上路由器

已经能用蓝牙看读数，为什么还要断开一次？手机得单独连一次蓝牙，把家里的网络配置交给卡片。**点「断开连接」就够了，原来的配对留着。** 这次还要[核对一组新号码](https://jasonbrom.github.io/BK7258-InkCard/wheel/#wifi)。

1. 卡片进「设置 → 连接设备 → Wi-Fi 配网」。安卓 App 打开「Wi-Fi 配网」，点「扫描附近的卡片」。扫一次约 4 秒。配网时两边保持靠近，App 留在前台。
2. 选中卡片，等两边都显示六位号码。逐位核对，相同才短按卡片中键。手机提示「卡片已确认」后，再点「号码一致，继续」。号码不一样就取消。
3. 填卡片能连到的 **2.4 GHz** Wi-Fi，点「加密发送到卡片」。网络名按 UTF-8 算 1～32 字节，密码 8～63 字节。中文名称看的是字节数。
4. 回卡片看联网状态和局域网地址。授权最长 5 分钟，每次配对只可发送一次。手机没等到回执，先看卡片有没有拿到地址，已经被卡片接收的联网尝试还会继续。

现在就能去[试小智](start.md#和小智说句话)，也可以[把空气读数送到 Home Assistant](home-assistant.md)。要改用 Wi-Fi 管理卡片，Windows 或安卓客户端和卡片要能在局域网内互访。网页仍用蓝牙或 USB。

### 配对和重置

| 目的 | 操作与影响 |
| --- | --- |
| 暂时离开 | 在当前客户端点「断开连接」，下次连接仍可使用 |
| 删除这部手机或当前浏览器里的记录 | 在相应客户端选「忘记本机配对」。卡片上原有授权仍在 |
| 换电脑、手机丢失或配对已满 | 卡片「设置 → 连接设备 → 忘记所有配对设备」。选「确认忘记」后再按中键。所有客户端都要重新配对，Wi-Fi 配网、Home Assistant 配对和 TF 文件保留 |
| 更换路由器 | 在「连接设备」中忘记网络，再用安卓配网。设备原有的管理授权不受影响 |
| 还原卡片设置 | 管理台「恢复默认设置」。还原显示、按键、小智、续航、环境和海拔校准，同时清除 Home Assistant 上报配对。仍保留 TF 文件、路由器资料和管理配对 |

### 连不上怎么查

| 哪里没走通 | 先看这里 |
| --- | --- |
| 蓝牙列表里没有 InkCard | 卡片上「蓝牙配对」右边要有「可发现」。手机打开蓝牙，给 App 附近设备权限。旧版安卓也可能要求打开位置服务 |
| 贴了 NFC 只跳到连接页 | 打开卡片的「连接设备」，从 App 手动搜蓝牙。普通链接只开页面，检查后盖写的入口再试 |
| 串口打不开 | 退出占用它的串口监视器或另一个客户端，换一根能传数据的 USB 线 |
| Wi-Fi 有地址，局域网里连不上 | 对照「设备信息」里的 IP，检查访客网络和终端隔离。管理服务用私有 IPv4 和 TCP 7259。HA 的 8123 端口另有用途 |
| 刚连上图里只有一个点 | 等下一笔。预热、断连和缺测都会留空。[看卡片上的趋势图](trends.md) |
| 导入叠峰却报 IGP1 校验错误 | 先核对管理台和卡片显示固件的版本。叠峰用 IGP2，两边都要支持 4.1.4 的格式。等在传的文件结束后，再用 Ctrl+F5 重载旧网页 |

## 常用操作

### 在手机上翻页

<p align="center">
<img src="assets/android-bean.png" width="31%" alt="安卓遥控选择小智，模型显示唤醒词和笑脸">
<img src="assets/android-hub.png" width="31%" alt="遥控选择控制中心，模型显示功能和设置">
</p>

打开「设备遥控」，点一下「小智助手」，再点「控制中心」，机身预览也跟着翻页。图里是模拟预览。真机连上后，客户端照卡片返回的状态选一张示意图，小智回答的原文和当前书页留在卡片上。

### 显示和按键

直接在卡片上改显示和按键，选好就保存。换到管理台改，卡片会列出这次的改动，短按中键确认，长按取消。过了 45 秒没确认也会取消。深度清屏只能从卡片上发起。

![管理台的显示设置和按键设置](assets/guide/display-settings.png)

### 相框和书架

相片想留到屏幕上再调，保存成 BKG4。平时在「设置 → 显示设置 → 默认图片」统一选相框和书封的效果。想单独调整相框，打开全屏照片，向上长拨改「图片算法」。[相框的原图、缩略图和灰度](frame.md)

![同一张图使用不同处理方法](assets/gallery-compare.png)

要把传来的文件留下来，先装好 TF 卡。没装卡，安卓也能[临时投一张照片](frame.md#临时投屏)。在相框、书架和普通菜单都能收发文件。正在采集、录音、确认操作或升级就先等它结束。

Windows 和网页走 USB 上传原书时，一本最多 4 MiB。传大书可以用读卡器。想直接从电脑发过去，用新版 Windows 的蓝牙或 Wi-Fi、网页的蓝牙，找「快传到书架」。安卓原书入口显示「原书上限 512 MiB」也能分块传。[大书怎么选入口](reader.md#用客户端保留原文件内容)

把没有加密的 EPUB、MOBI、AZW3 原件放进 `BOOKS`，卡片自己读封面和目录。[阅读器](reader.md)也能看 UTF-8 文本。想给 `BOOK.TXT` 配插画，用「TXT 自定义书封」。替换前先导出自己要保留的文件。

### 记录、训练和上报

- 看一晚上的空气变化，可以用[TF 卡日志](trends.md)，也可以[装 Home Assistant 集成](home-assistant.md)。后者先用 USB 写入配对资料，再到卡片的「设置 → Home Assistant」打开 Wi-Fi 上报。
- 做采集实验，等卡片返回任务号再断开。采完按任务号下载原始周期。[实验笔记](lab.md)记了试采、按批验证和模型写卡的步骤。开发板的做法看[博世数据录制教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)。

### 升级

先接好 USB 电源，卡片停在空气首页。升级文件通过蓝牙或局域网送过去，网页用蓝牙。打开「固件升级」，选同一份构建产出的 `ota.json` 和 `app_pack.rbl`，先试传，再核对目标和版本，确认安装。升级时让应用留在前台。重启后重新连接，看固件版本有没有更新。

第一次刷机或从 3.x 迁移，请看[有线烧录](firmware.md)。`all-app.bin` 用于有线烧录，别放进 OTA 入口。

## 从源码构建

Windows 和安卓可以各自编译，编客户端用不到 Beken SDK 和 BSEC。下面的命令都从仓库根目录开始。在 Windows 上用 PowerShell 7。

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

生成的安装包在 `android/build/InkCard-Android.apk`。默认用本地测试签名，密钥保存在构建工作目录。以后想直接覆盖安装，记得保留同一份签名。正式分发请传入自己的 `-Keystore` 和 `-KeyAlias`。签名口令从本机 `INKTAP_PASS` 环境变量读取，密钥、口令和本机构建目录都不要提交。

### 浏览器和 GitHub Pages

```sh
cd web
npm ci
npm test
npm run build
npm run preview
```

构建好，按终端显示的本机地址打开。平时调试运行 `npm run dev`。装好 Playwright 和 Chromium 后，运行 `npm run test:ui`，检查 8 个页面在 8 种宽度下的布局、书架比例和相册文件往返。`PLAYWRIGHT` 用来指定 Playwright 包路径，`TEST_BROWSER` 指向 Chromium 可执行文件。

部署只需要 `web/dist`。仓库 Settings → Pages 选 GitHub Actions，后续改动命中[发布脚本](../.github/workflows/pages.yml)里的路径就会重建。静态文件用相对路径，也可以把这个目录放在自己的 HTTPS 服务上。
