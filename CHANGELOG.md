# 更新日志 (Changelog)

本项目遵循 [语义化版本 (SemVer)](https://semver.org/lang/zh-CN/) 与 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.0.0/) 规范。
**版本保留策略**：每次功能更新均递增版本号，并在 `release/` 目录与 Git Tag 中完整保留历代历史版本安装包。

## [3.1.0] - 2026-12-31

### 全链路稳定性专项加固 (Long-Running Stability & Self-Healing)
- **局域网互传内存安全与连接健壮性 (`LanShareService` / `LanReceivePrompt`)**：
  - 修复 `sendFrameToPeer()` 在超时/报错重入时的 Use-After-Free 裸指针隐患，改用 `std::shared_ptr` 状态与 `QPointer` 生命周期保护；服务停止时主动清理在途出站连接；
  - 入站单帧解析完成后立即断开 `readyRead` 防重入；对端中途断线时自动清理 `m_pendingTransfers` 并发射 `incomingConfirmationCancelled` 自动关闭桌面确认卡；
  - `LanReceivePrompt` 补充 `closeEvent` 兜底拒绝释放并发槽位，并支持多确认卡自下而上垂直错位排布。
- **截图唤醒重入锁与设置窗置顶 (`Flameshot`)**：
  - `Flameshot::gui()` 新增 `m_enteringGui` 重入锁并在发现不可见残留 `CaptureWidget` 时自动销毁重建；已打开且可见的 `config()` / `info()` 窗口再次点击时自动 `showNormal() + raise() + activateWindow()`。
- **吸附引擎后台线程防泄漏与退出保护 (`SmartRegionDetector`)**：
  - 修复 `ElementFromPointBuildCache` 父链遍历循环退出时遗漏 `cur->Release()` 的 COM 引用泄漏；增加 `markApplicationShuttingDown()` 退出原子标志与最多 2 个后台 UIA 工作线程并发限制；修复后台结果早于 `setScreenshotImage()` 到达时被吞掉的竞态。
- **系统状态切换自愈与热插拔适配 (`GlobalShortcutFilter` / `TrayIcon` / `FlameshotDaemon`)**：
  - Windows 热键消息窗口新增 `WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE` 并通过 `WTSRegisterSessionNotification` 监听锁屏解锁 (`WTS_SESSION_UNLOCK`)、本地/远程桌面切回与 `WM_ENDSESSION` 关机落盘；唤醒/解锁后自动重注册全局热键并自检恢复 `LanShareService`；
  - `explorer.exe` 重启收到 `TaskbarCreated` 后，托盘图标按 `800ms -> 2500ms -> 5000ms` 进行最多 3 次可用性重试恢复；
  - `TrayIcon` 监听 `screenAdded` / `screenRemoved` 动态重建多显示器截图子菜单。
- **异步 OCR 休眠、剪贴板占用重试与离线诊断 (`RapidOcrEngine` / `CrashDiag` / `ConfigHandler`)**：
  - `RapidOcrEngine` 空闲自动休眠改用非阻塞管道关闭 + `500ms` 异步超时强杀，彻底消除主线程最高 `1.6s` 的同步阻塞；
  - Windows 剪贴板写入图片与文本新增短暂被占用时的非阻塞重试（`40ms / 100ms / 200ms`），并补齐图片/文本贴图右键菜单 `LiquidGlass::prepareMenuForPopup()`；
  - 新增纯离线轻量诊断日志 `CrashDiag`（`%LOCALAPPDATA%\AuraPin\logs\aurapin-diag.log`，256 KB 滚动上限，绝不记录截图或剪贴板内容）及退出/关机 `ConfigHandler::flushToDisk()` 强制落盘。

## [3.0.2] - 2026-12-31

### 彻底根治主线程 UIA 死锁与唤醒卡顿 (Async MTA UIA & Instant Wakeup)
- **彻底解决截图点击/热键后主线程永久挂死 (`IsHungAppWindow`)**：
  - 将 `SmartRegionDetector` 的全部 `IUIAutomation` 跨进程 COM 采集从主线程彻底剥离至独立 `MTA` 后台线程，启用 `IUIAutomation2` `150ms` RPC 超时熔断（总预算 `180ms`），主线程仅执行 `< 5ms` 的纯 Win32 窗口边界枚举并立即弹出截图遮罩，控件树采集完毕后异步无感刷新悬停框；
  - `enumWindowProc` 新增过滤 Win11 托盘溢出框与系统 XAML 壳窗，彻底避免从右下角溢出面板点截图时 `UIAutomationCore!SendMessageTimeoutW` 卡死整个进程。
- **消除后台长时间挂载冷唤醒卡顿**：`MemoryTrimmer` 自动防抖整理不再主动清空进程 Working Set（保留手动「立即清理空闲内存」按钮的强制整理），防止系统将热代码页换出造成唤醒掉帧。
- **优化托盘右键弹出防瞬时误关**：为 `TrayIcon` 弹出菜单新增 `180ms` 瞬时失焦保护窗口，避免 Win11 托盘溢出框关闭瞬间触发的 `WindowDeactivate` 误关闭刚弹出的菜单。

## [3.0.1] - 2026-12-31

### 稳定性彻底修复 (Win11 Tray Black Popup Fix & Self-Healing Hotkeys)
- **彻底根治 Windows 11 托盘菜单黑屏僵死与左键无响应**：
  - 将 `LiquidGlass::menuStyleSheet` 改为不透明浅蓝白底色 `#F7FAFF` 并配合 `prepareMenuForPopup` 原生圆角，彻底消除 Win11 `SaveBits` 首帧未合成导致的纯黑矩形块；
  - Windows 上改由 `TrayIcon::activated` 显式接管右键弹出（按微软 KB135788 规范调用 `SetForegroundWindow` + `PostMessage(WM_NULL)` 并加装失焦自动隐藏过滤器），左键点击先清残留弹窗再立即触发截图，不再互相卡死。
- **重构全局热键为专属 Win32 隐藏消息窗口 (`GlobalShortcutFilter`)**：
  - 将 `RegisterHotKey(NULL, ...)` 升级为绑定到专属 `0×0` 不可见顶级窗口，彻底杜绝弹窗/模态循环期间 `WM_HOTKEY` 被消息泵丢弃；
  - 监听 `WM_POWERBROADCAST` 休眠唤醒与 `TaskbarCreated` 资源管理器重启广播，自动重注册全局热键与恢复托盘图标；触发热键前自动清理残留弹出菜单。
- **加固截图启动 (`Flameshot::gui`)**：进入截图前主动关闭残留 `activePopupWidget()`，将模态框等待中的 `QThread::msleep` 改为非阻塞事件派发，并在显示截图遮罩后强制置顶激活。

## [3.0.0] - 2026-12-31

### 局域网跨电脑传图与传字 (LAN Cross-Device Drop & AES-256-GCM Security)
- **零配置局域网跨电脑快传 (`src/lanshare/`)**：
  - 同一 Wi-Fi / 办公室 / 宿舍内网自动发现其他 AuraPin 设备（多网卡广播防走偏，支持手动输入 `IP:端口` 跨网段兜底），**零外网服务器、零额外 DLL 安装包体积增量、绝不监听日常剪贴板**；
  - 仅在用户主动打开发送浮窗时按需触发 UDP 探测，后台零轮询、无心跳广播，传输完毕自动触发工作集释放。
- **统一的「局域网快传浮窗」与全场景入口**：
  - 新增全局快传热键 **`Ctrl+3`**（可自定义，默认自动装入剪贴板图片或文字，剪贴板为空也可直接输入文字）；
  - 截图浮动工具栏新增纸飞机发送按钮（默认快捷键 **`Shift+S`**），图片贴图右键、文本贴图右键、OCR 结果弹窗与系统托盘菜单均一键直达；
  - 浮窗支持 `1~9` 数字键与 `Enter` 秒发首位/常用设备。
- **四层端到端安全防护**：
  - 仅放行局域网私网 IP，协议层强制体积封顶（文字 ≤ `2 MB`、图片 ≤ `25 MB`）+ SHA-256 完整性校验 + 5 分钟防重放；
  - 默认「陌生设备首次右下角确认」防骚扰（不抢焦点、15 秒倒计时 + 4 位安全校验码），点击「始终信任并接收」后双方自动绑定独立 256-bit 共享密钥；
  - 已信任设备与填写「团队共享口令」的设备全程采用 Win32 CNG 原生 **AES-256-GCM** 认证加密传输；
  - 接收后直接写入对方系统剪贴板并弹出 `GlassToast` 轻提示，对方直接 `Ctrl+V` 即可粘贴。
- **设置页独立导航栏 `06 跨电脑互传`**：精简提供服务总开关（含本机 `IP:端口` 徽章）、设备昵称、安全接收策略、团队共享口令与已信任设备管理；「快捷键与系统」顺延为 `07`，并移除设置页底部过时的离线/零联网标语。
- **新手引导、F1 辅助卡与 `Esc` 取消优化**：首次启动 4 步新手引导与截图左下角 F1 快捷键辅助卡同步融入局域网跨电脑快传与 `Esc` 取消指引；截图界面仅文字编辑中按 `Esc` 退出编辑框，其余任意状态按一次 `Esc` 即可直接取消并关闭本次截图。
- **工程与测试**：新增第 11 组单元测试 `TestLanTransfer`（7/7 通过），并修复 `.gitignore` 放行 `scripts/build-*.ps1` 以保障 GitHub Actions CI 完整运行。

## [2.1.4] - 2026-12-31

### 安装包优化与安全卸载修复 (Installer Subdir Guard & Safe Uninstall)
- **清理「本地离线版」冗余字样**：移除安装器底部水印与左侧欢迎图中的「本地离线版 / 本地离线工作台」字样，保持安装向导界面简洁统一。
- **强制自动创建独立 `\AuraPin` 软件文件夹**：无论用户在界面手输盘符/父目录、通过「浏览...」选择文件夹、继承旧版注册表安装路径或使用 `/D=` 静默安装，安装器均会自动规范化路径并确保最终安装到独立的 `\AuraPin` 子目录（且不会出现 `AuraPin\AuraPin` 重复套娃），同时在安装选项页实时预览「实际安装目录」。
- **根治卸载程序体积误报与误删风险**：
  - 将注册表 `EstimatedSize` 改为读取安装段精确体积（`SectionGetSize`，约 63 MB），彻底消除因误装入大容量父目录导致的卸载体积虚高（如 21.2 GB）；
  - 打包阶段基于 `dist/` 自动生成白名单精准卸载清单，卸载时逐个删除软件自身文件与空子目录（完全移除危险的 `RMDir /r "$INSTDIR"`），100% 避免误删用户个人文件或父目录文件。
- **修改全局快捷键时「应用热键」按钮醒目高亮提醒**：在「偏好设置 -> 快捷键与系统」中修改全局截图或贴图热键但尚未应用时，「应用热键」按钮自动切换为高对比暖橙色实心渐变并显示「● 应用热键（待生效）」，同步以琥珀边框标出改动项并在右侧提示点击生效，防止用户改完忘记点击应用。

## [2.1.3] - 2026-12-27

### 防频闪修复与视觉统一 (Flicker-Free Block Snapping & Light Magnifier)
- **彻底消除浏览器正文与文件管理器列表的悬停吸附频闪**：
  - 将 UIA 采集收紧为块级容器白名单（最小 `96×64` 门槛），遇到 `List`/`Table`/`Tree`/`ToolBar`/`Tab` 等容器只记录整个区块不再展开内部单行项，彻底消除文件管理器 `29px` 列表行在行缝间来回跳框导致的整屏爆亮/暗化频闪；
  - 默认悬停模式下仅使用确定性块级结构区域，停止对已命中窗口自动触发视觉射线（避免正文文字间隙误判成闭合框）；按住 `Alt` 仍可随时触发精细视觉卡片识别。
- **放大镜信息面板改版为通透浅色液态玻璃**：将 `MagnifierWidget` 底部信息区由深黑底改版为通透浅蓝白玻璃与高对比深色文字，与整体 UI 风格统一。

## [2.1.2] - 2026-12-27

### UI 修复与智能吸附再升级 (Dropdown Popup Fix & Enhanced Snapping)
- **彻底修复 Windows 深色模式下下拉选项黑底黑字与黑边角**：启动期锁定 Qt 浅色 `ColorScheme::Light`，并在设置窗、OCR 结果窗与录屏 HUD 中统一调用 `LiquidGlass::styleComboBox` 显式配置纯白圆角 `QListView` 弹窗，消除直角黑底与对比度失效问题。
- **2K/4K 浅灰细边视觉吸附 + 顶栏/侧栏分块**：`SmartRegionDetector::detectVisualRegionAt` 采用动态射线半径并加入浅灰细边二轮扫描与四边连续性校验，精准识别 GitHub/Notion 风格的浅灰表单与卡片；内容视口同步支持顶栏与左侧导航栏分界线探测。
- **光标 `ElementFromPoint` 穿透与自身窗口过滤**：抓屏阶段跳过 AuraPin 自身进程窗口，并利用 `IUIAutomation::ElementFromPoint` 沿祖先链穿透激活光标下深层网页 DOM 控件。

## [2.1.1] - 2026-12-27

### 智能吸附体验升级 (Smart Region & Viewport Snapping)
- **精准吸附浏览器与软件纯内容视口**：将原先粗暴的 `90%` 面积一刀切改为几何边距判别（任意边内缩 `>= 16px` 即保留为独立吸附层），并融合 Win32 `GetClientRect` 与顶栏分割线视觉探测，悬停网页时可直接扣掉标签栏/地址栏精准框住纯网页视口。
- **UIA 容器优先级队列采集**：为最顶层活跃窗口提供更高节点与深度配额，并使用双端队列优先展开 `Document` / `Pane` / `Group` 等容器型控件，避免浏览器标签图标提前耗光配额导致网页内部元素漏采。
- **无结构化控件时自动融合局部视觉卡片**：光标落在无 UIA 节点覆盖的卡片、表单或输入框上时，无需按住 `Alt` 即可自动识别局部视觉边框，空白区域则稳稳回落至纯内容视口。

## [2.1.0] - 2026-12-27

### 架构重构与极致瘦身 (Native Recording, Single Theme & Slim Bundle)
- **原生录屏引擎重构（彻底移除 105 MB FFmpeg）**：新增纯 C++ `NativeGifEncoder`（256 色调色板 + 4×4 Bayer 抖动 + 帧间脏矩形差分 + 标准 LZW GIF89a 流式编码）与基于 Windows 原生 Media Foundation (`IMFSinkWriter` H.264 硬编优先 + 软编回退) 的 `ScreenRecorder`，MP4/GIF 录制开箱即用且零外部视频进程依赖。
- **主题精简为唯一「通透液态玻璃 (`LiquidLight`)」**：移除暗色与赛博 HUD 等冗余配色分支，全局固定采用通透冷白液态玻璃 + Win11 DWM Acrylic；同步精简偏好设置外观页与首次启动引导第 3 步页面，兼容读取旧配置自动归一化。
- **清理原版旧内核死代码 & 精简运行时部署**：移除 12 组已废弃原版配置页源码（完整保留全部截图标注工具与 Linux 打包骨架）；打包部署自动剔除无用的 `opengl32sw.dll`、`dxcompiler.dll`、`dxil.dll`、冷门翻译与图像插件，OCR 默认仅内置 PP-OCRv4 中英文核心模型（保留 `-BundleAllOcrModels` 全语种开关），单文件安装包体积由 `118.55 MB` 压降至 100 MB 以内。

## [2.0.2] - 2026-12-18

### 仓库工程化与开源体验优化 (CI, Templates & Metadata)
- **重构 GitHub Actions 工作流 (`.github/workflows/ci.yml`)**：移除原版上游 6 个会触发私有镜像/旧格式检查报红的遗留工作流，新建 AuraPin 专属 Windows (MSVC 2022 + Qt 6.9.3) 自动化单测与编译检查，并预留可手动触发的 `Ubuntu 24.04` Linux CMake 预览构建任务，便于后续 Linux 端开发验证。
- **定制 AuraPin 专属 Issue 模板**：重写 `.github/ISSUE_TEMPLATE/` 下的 `bug-report.yaml`、`feature-request.yaml` 与 `question.md`，去除上游官网外链，提供中英双语的 Windows / Linux 环境与版本反馈字段。
- **更新项目主页元数据并保留 Linux 打包底座**：更新 `CMakeLists.txt` (`GIT_API_URL`、`CPACK_PACKAGE_HOMEPAGE_URL`) 与 `packaging/windows/aurapin-installer.nsi` (`URLInfoAbout`) 指向 `https://github.com/WangDuo-qqhru/AuraPin`，在 `README.md` 补充 Releases 下载直达与 Linux 适配规划，完整保留根目录下 `PKGBUILD`、`snapcraft.yaml`、`flake.nix` 与 `packaging/debian|rpm|flatpak` 打包骨架。

## [2.0.1] - 2026-12-18

### 开源合规与工程可移植性 (Open Source & Portability)
- **补齐开源合规声明文件 (`NOTICE` / `THIRD_PARTY_LICENSES.md`)**：明确声明 AuraPin 基于 Flameshot (`GPL-3.0-or-later`) 于 2026 年衍生改造且非上游官方发行版，逐项列出 Qt 6 (`LGPL-3.0`)、KDSingleApplication (`MIT`)、Qt-Color-Widgets (`LGPL-3.0-or-later`)、RapidOCR-json / PP-OCRv4 (`Apache-2.0`)、FFmpeg 9.1 (`GPL-3.0-or-later`) 与 NSIS (`zlib/libpng`) 的协议及上游源码链接，并随构建部署自动随安装程序一并分发。
- **去除本机硬编码路径**：`RapidOcrEngine`、`ScreenRecorder`、`TestScreenRecorder`、图标与位图资产工具以及全部 PowerShell 构建/测试/发版脚本改用环境变量（`AURAPIN_QT_PREFIX`、`AURAPIN_MSVC_SETUP`、`AURAPIN_OCR_DIR`、`AURAPIN_FFMPEG_DIR`、`AURAPIN_MAKENSIS`）与相对路径探测，方便任意环境克隆复现。
- **更新打包元数据**：更新 `CMakeLists.txt` CPack 厂商与说明字段为 AuraPin 自身信息。

## [2.0.0] - 2026-12-18

### 架构升级与性能优化 (Performance & Architecture)
- **按需低内存治理与空闲工作集归还 (`MemoryTrimmer`)**：新增统一内存治理模块，启动期将 `QPixmapCache` 上限从 10 MB 收紧至 4 MB；并在冷启动 5 秒后、截图/设置/长截图/录屏/美化窗口全部退出以及 OCR 引擎休眠后，自动通过 3 秒防抖 + 15 秒冷却按需执行 `QPixmapCache::clear()` + CRT `_heapmin()` + Win32 `SetProcessWorkingSetSizeEx`（无周期性后台轮询定时器）。
- **RapidOCR 子进程空闲自动回收 (`RapidOcrEngine`)**：OCR 识别队列清空后启动 60 秒单次空闲计时器，到期自动关闭管道并释放 `RapidOCR-json.exe`（PP-OCRv4 ONNX 运行时可释放约 150~350 MB 后台常驻内存），触发 `idleStopped()` 联动内存整理；支持通过「立即清理空闲内存」即刻休眠。
- **全链路配置内存缓存（零常态磁盘 syscall）**：重构 `ConfigHandler` 为进程内线程安全共享 `SharedConfigStore`（缓存配置文件路径、底层 `QSettings` 实例、`keyCache` 与 `allKeys`），移除高频路径中的重复文件探测与临时 `.aurapin_write_test` 写入，修复外部变更 watcher 绑定在临时实例上的老问题；同步为 `GlassToast`、`GlobalShortcutFilter`、`WelcomeGuideDialog`、`PinWidget` 与静默 OCR 开关建立内存读缓存。
- **浮窗句柄与离线启动精简**：`GlassToast` 淡出隐藏 8 秒无新消息后自动 `deleteLater()` 释放 Win11 DWM `HWND`；离线版本启动不再初始化 `QNetworkProxyFactory` 系统网络代理栈；CMake 默认开启 `DISABLE_UPDATE_CHECKER` 并停止在 Windows 拉取已废弃的 `QHotkey`。
- **峰值内存与 GDI 系统调用削减**：`CaptureWidget` 对底图仅做一次 `Format_RGB32` 转换，共享给 `SmartRegionDetector` 与 `MagnifierWidget`（移除冗余 `QPixmap m_screenshot` 成员），消除 `paintEvent` 中的 `ConfigHandler()` 临时构造并在析构时释放大位图；`LongCaptureWidget` 复用内存 `HDC + HBITMAP` DIBSection 并采用节流 `Qt::FastTransformation` 预览，大幅降低滚动截图期间 GDI 对象反复创建/销毁开销；修复 `SelectionWidget::setGeometryByKeyboard` 函数内 `static QTimer` 生命周期隐患。

### 新增界面控制与测试 (Added)
- **偏好设置实时内存状态与一键释放**：在「偏好设置 -> 快捷键与系统」底部新增当前进程物理内存占用与 OCR 子进程休眠/运行状态展示（静态打开或点击刷新，零后台轮询），支持点击「立即清理空闲内存」即时释放。
- **新增第 10 组单元测试 (`TestMemoryAndCache`)**：覆盖 `QPixmapCache` 启动上限、15 秒防抖裁剪冷却、共享 RGB32 零 detach 检测以及 `RapidOcrEngine` 空闲超时自动释放。

## [1.2.0] - 2026-12-18

### 新增特性 (Added)
- **首次安装 / 首次启动液态玻璃引导界面 (`WelcomeGuideDialog`)**：首次无参启动不再直接静默挂后台，而是自动弹出 4 步极光液态玻璃前端引导向导，支持一键「立即试截一次」、工具箱全景速览、4 套主题实时换肤预览、开机自启 / PrtSc 快捷选项、系统托盘位置示意，并在托盘右键菜单新增「新手引导与功能概览...」入口；安装器自动配置的 `--autostart` 开机启动项不会重复弹引导。
- **Windows 系统深度集成迁入新版设置页 (`WinIntegration`)**：在「偏好设置 -> 快捷键与系统」中正式新增 **解除 Windows 系统强占 PrintScreen 键**（实时修改 HKCU 注册表）与 **注册 AuraPin 为 Windows 默认截图应用 (`ms-screenclip`)** 两项开关（协议注册更新为 `AuraPin` 专属项，无管理员权限时给出明确引导）。
- **README 完整功能清单与全量快捷键速查**：将智能吸附、全部标注绘制与编辑、选区对称/像素微调、放大镜取色、贴图/OCR/长截图/录屏/美化、系统集成与全部默认快捷键完整归档至 [README.md](README.md)。

### 修复与优化 (Fixed & Improved)
- **统一截图工具快捷键匹配，修复 `Shift+2..8` 失效与文字输入吞键**：移除 `CaptureWidget::initButtons()` 中遗留的原生 `QShortcut` 分支，并将工具切换、标注快捷键、显示面板 (`Space`) 与吸管取色统一接入 `ShortcutMatcher`，在 Windows 下按 `Shift+1..8` 稳定触发且不干扰文本输入。
- **修复悬停态 `Ctrl+Q` 退出与残留幽灵热键**：按 `TYPE_EXIT` (`Ctrl+Q`) 在悬停空白处也能直接退出；移除 Windows 端残留的双重 `QHotkey(Meta+Shift+x)` 注册，统一由 `GlobalShortcutFilter` 管理全部全局系统热键。
- **修正对称缩放中文名称**：修正设置页中 `TYPE_SYM_RESIZE_UP` / `DOWN` 垂直对称调整高度的中文标签与实效相反的问题，并同步更新 `TestShortcutMatcher` 单元测试回归用例。

## [1.1.0] - 2026-12-18

### 新增特性 (Added)
- **液态玻璃轻反馈 Toast (`GlassToast`)**：复制截图/贴图、保存文件或取色完成后在当前屏幕底部弹出柔和淡入淡出玻璃提示，支持在「偏好设置 -> 常规与外观」开关。
- **贴图窗口进阶交互**：滚轮/触控板缩放时实时叠显居中缩放百分比胶囊（如 `125%`）；采用液态玻璃圆角发光边框；支持「双击图片贴图快速关闭」（可在「偏好设置 -> 贴图管理」开关）。
- **延迟截图 (`3s / 5s / 10s`)**：托盘右键菜单新增「延迟截图」二级菜单，右下角显示液态玻璃环形进度倒计时浮窗（支持 `Esc` 或按钮取消）。
- **截图美化导出 (`B`)**：新增 `BeautifyRenderer` 渲染引擎与实时预览对话框 `BeautifyDialog`，支持 6 套极光/赛博/透明背景预设、圆角裁剪、立体扩散阴影、画布内边距与可选极简窗口装饰顶栏，支持一键复制、贴图与保存 PNG，并可从截图工具条、快捷键 `B` 或贴图右键菜单打开。
- **统一版本管理与历史版本留存体系**：新增根目录 `VERSION` 单一版本号源、全版本累积型 `SHA256SUMS.txt` 校验清单、自动化发版脚本 `scripts/release.ps1` 及「复制版本信息」诊断按钮。

### 修复与优化 (Fixed & Improved)
- **版本号与 Git Hash 注入修复**：修复 CMake 获取 `FLAMESHOT_GIT_HASH` 时工作目录未指向仓库根目录导致版本信息括号为空的问题。
- **全项目代码审查与稳定性修复**：重构偏好设置窗口为按页独立透明滚动视图，彻底修复长页面切回短页面空白的问题；为 `LiquidGlass` 增加内存缓存消除绘制期读盘卡顿；修复高分屏贴图初始缩略比例、旋转刷新与「关闭所有贴图」误关工具窗等问题。

## [1.0.0] - 2026-12-18

### 新增特性 (Added)
- **智能悬停吸附与任意位置自适应**：支持桌面窗口、弹出层、子控件实时识别（Win32 + UIAutomation + `Alt` 视觉射线兜底），支持 `Tab` / 滚轮切换父子层级与 `F` 键任意位置自适应内容边框；悬停态下支持单击锁定、双击直接复制以及直接按 `Enter` / `Ctrl+C` / `Ctrl+S` / 标注键按吸附框截取。
- **剪贴板多类型悬浮贴图 (`Ctrl+2` / `Ctrl+T`)**：支持截图原地钉住以及剪贴板图像、颜色值（HEX/RGB/HSV/HSL 实时互转复制）、文件卡片（支持直接拖出）与文本便签悬浮置顶，支持鼠标穿透与托盘一键恢复。
- **本地离线 RapidOCR 文字识别 (`Shift+C`)**：内置 PP-OCRv4 ONNX 模型（中/英/多语种），支持双栏原图比对弹窗与托盘「静默直接复制」模式。
- **滚动长截图 (`L`) 与局部录屏 / GIF (`G`)**：内置 `ImageStitcher` 垂直去重拼接引擎与 `WDA_EXCLUDEFROMCAPTURE` 点击穿透高亮框；集成便携版 FFmpeg 9.1 支持 `libx264` MP4 与两遍调色板高画质 GIF 录制。
- **整体液态玻璃与多主题系统**：基于 Windows 11 原生 DWM Acrylic (`DWMSBT_TRANSIENTWINDOW`) 与自绘镜面高光，内置 4 套主题，并支持 50+ 全量自定义快捷键。
- **专属极简晶透图标与 Windows 单文件安装程序**：重绘全套矢量图标（SVG/PNG/多尺寸 ICO），基于 NSIS v3.11 + `ManifestDPIAware` 构建中文单文件安装程序 `AuraPin-Setup-1.0.0.exe`。
