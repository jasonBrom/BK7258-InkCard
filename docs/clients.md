# 连接和管理卡片

[网页管理台](https://jasonbrom.github.io/BK7258-InkCard/)打开后先显示一张模拟卡片。可以转动[外壳](enclosure.md)、试排一本书、比较几种相片处理效果。看到「模拟预览」时，操作只影响演示数据。

![管理台概览和 ID62R 预览](assets/console.png)

想先玩一局，可以直接开[叠峰 1024](https://jasonbrom.github.io/BK7258-InkCard/1024.html)。在 Windows 和网页上也能从「游戏模块」载入，安卓手机打开「文件 → 游戏」就能滑动棋盘。试玩无需连接设备，写入卡片时再选空闲位置。详见[玩法和文件格式](games.md)。

## 选哪个客户端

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

卡片从空气首页长按中键约 1 秒，松开后下拨到「设置」，选择「连接设备」。安卓、Windows 和网页用同一个入口。进入时卡片开放约 2 分钟的配对窗口。过时在「蓝牙配对」上再按一次中键。

| 方式 | 在管理台上做什么 |
| --- | --- |
| 蓝牙 | 点「连接设备 → 蓝牙 → 搜索蓝牙设备」，选择 InkCard。让浏览器或系统打开设备选择器即可 |
| USB | 插数据线，选「USB」。Windows 和网页选择对应串口。安卓需要 USB Host 和数据线或转接头 |
| Wi-Fi | 先用安卓 App 的「Wi-Fi 配网」，卡片上也进入「连接设备 → Wi-Fi 配网」。完成后回到「连接设备」，在 Windows 或安卓输入卡片显示的局域网地址 |

**对一次数字。** 新设备首次接入时，检查两端显示的六位数字。相同才在卡片上短按中键。配对完成，卡片回到空气首页。客户端会记住授权，不用再选编号。手机、电脑和浏览器分别保存自己的记录。浏览器换站点、清除网站数据或换用户后，需要重新配对。

**家里有几张卡。** 只打开目标卡片的「连接设备」，点搜索后核对数字。已经配过对的卡片如正连着另一端，先在那一端断开。要管理别人的卡片，须由持卡人确认新的连接。

### 安卓碰一碰

<p align="center"><img src="assets/android-connect.png" width="29%" alt="安卓连接设备"> <img src="assets/android-nfc.png" width="29%" alt="标签管理"> <img src="assets/screens/tag_connect.png" width="29%" alt="卡片确认写入入口"></p>

1. 如果背面标签已有连接入口，直接做下一步。否则先在「功能 → NFC 标签 → 查看标签」检查原内容。确定可以覆盖时再选「写入碰一碰入口」，移开手机，在卡片上按中键。
2. 卡片进入「设置 → 连接设备」。手机开启蓝牙、NFC 并解锁，贴近卡片背面的 NFC 标记。部分手机会让你选择应用，选山岚随行，按提示允许访问附近的设备。
3. 通过 NFC 标签进入时，App 启动蓝牙连接流程。首次仍需核对六位数字。碰一碰不传 Wi-Fi 密码或配对凭据。把 `inkcard://connect` 当普通链接打开，只会进入连接页。

也可以把自己的文字或网址保存到 TF 卡的 `NFC.TXT`，再到卡片「功能 → NFC 标签 → 写入 NFC.TXT」确认。想用手机改写外部标签，先读标签，再核对新内容，按提示贴回同一张可写标签。

### 配对和重置

| 目的 | 操作与影响 |
| --- | --- |
| 暂时离开 | 在当前客户端点「断开连接」，下次连接仍可使用 |
| 删除这部手机或当前浏览器里的记录 | 在相应客户端选「忘记本机配对」。卡片上原有授权仍在 |
| 换电脑、手机丢失或配对已满 | 卡片「设置 → 连接设备 → 忘记所有配对设备」。选「确认忘记」后再按中键。所有客户端都要重新配对，Wi-Fi 配网、Home Assistant 配对和 TF 文件保留 |
| 更换路由器 | 在「连接设备」中忘记网络，再用安卓配网。设备原有的管理授权不受影响 |
| 还原卡片设置 | 管理台「恢复默认设置」。还原显示、按键、小智、续航、环境和海拔校准，同时清除 Home Assistant 上报配对。仍保留 TF 文件、路由器资料和管理配对 |

### 连不上怎么查

- **搜不到蓝牙**　先看卡片「蓝牙配对」一行是否写着「可发现」。手机需开启蓝牙并允许应用访问。电脑只有串口时可以直接用 USB。
- **串口打不开**　先关闭串口监视器和占用端口的另一个客户端。更换能传数据的 USB 线。
- **Wi-Fi 已连接但没有读数**　核对「设备信息」中的 IP，检查电脑和卡片能否在同一网络互访。访客网络和终端隔离会拦住局域网连接。管理服务使用私有 IPv4 地址和 TCP 7259。
- **刚连上只有一个点**　等待下一次采样。切换指标时，图表只看这个指标的有效读数。预热、断连和缺测会留空。

## 常用操作

### 在手机上翻页

<p align="center">
<img src="assets/android-bean.png" width="31%" alt="安卓遥控选择小智，模型显示唤醒词和笑脸">
<img src="assets/android-hub.png" width="31%" alt="遥控选择控制中心，模型显示功能和设置">
</p>

打开「设备遥控」，选「小智助手」或「控制中心」，看机身预览跟着换页。图中用的是模拟预览。连上真机后，预览按卡片返回的状态选取示意图，屏幕上的回答和书页内容留在卡片上。

### 显示和按键

卡片上的设置一经选择就保存。管理台可以调整同样的选项。远程改动时，卡片会显示这次要改什么。核对后在卡片上短按中键，长按取消。等待超过 45 秒也会取消。深度清屏需要在卡片上主动发起。

![管理台的显示设置和按键设置](assets/guide/display-settings.png)

### 相框和书架

相片要在屏幕上再调效果，保存为 BKG4。日常用「设置 → 显示设置 → 默认图片」统一管理相框和书封。想单独调整相框，打开全屏照片，向上长拨，修改「图片算法」。详见[相框](frame.md)。

![同一张图使用不同处理方法](assets/gallery-compare.png)

保存文件需要 TF 卡，安卓[临时投屏](frame.md#临时投屏)无需插卡。相框、书架和普通菜单里都能收发文件。正在采集、录音、确认操作或升级时，先等当前任务结束。大文件建议走 USB、Wi-Fi 或读卡器。

把无加密的 EPUB、MOBI 或 AZW3 原件放进 `BOOKS`，卡片自己读封面和目录。[阅读器](reader.md)也支持 UTF-8 文本。要给 `BOOK.TXT` 自选插画可用「TXT 自定义书封」。替换已有书之前先导出需要保留的文件。

### 记录、训练和上报

- 只想看家里的温湿度和气体读数，先[安装 Home Assistant 集成](home-assistant.md)，通过 USB 写入配对资料，再在卡片「设置 → Home Assistant」打开 Wi-Fi 上报。
- 做采集实验时，等卡片返回任务号再断开。采集结束后，按任务号下载原始周期。试采、按批验证、模型写卡见[气味训练](lab.md)。博世的[数据录制教程](https://www.bosch-sensortec.com/software/bme/docs/process-steps/record-data.html)讲了如何在开发板上做同类实验。

### 升级

卡片先接好 USB 电源，停在空气首页。通过蓝牙或局域网连接，打开「固件升级」，用同一份构建的 `ota.json` 和 `app_pack.rbl` 试传，核对目标和版本，再确认安装。升级时保持应用在前台。重启后重新连接，看版本是否更新。首次刷机和从 3.x 迁移请用[有线烧录](firmware.md)。`all-app.bin` 只能用于有线烧录。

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
