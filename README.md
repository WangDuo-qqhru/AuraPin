<div align="center">
  <img src="data/img/app/flameshot.svg" width="96" height="96" alt="AuraPin 极光贴图" />
  <h1>AuraPin（极光贴图）</h1>
  <p><strong>轻量、高颜值的 Windows 本地离线智能截图、多类型贴图、OCR 识别、长截图与录屏工作台</strong></p>
  <p>
    基于开源 <a href="https://github.com/flameshot-org/flameshot">Flameshot</a> 深度定制 · Windows 10 / 11 (x64) · Qt 6.9 · 100% 本地离线零广告 · GPLv3
  </p>
  <p>
    <a href="https://github.com/WangDuo-qqhru/AuraPin"><strong>GitHub 主页</strong></a> ·
    <a href="https://github.com/WangDuo-qqhru/AuraPin/releases"><strong>下载最新 Windows 安装包 (Releases)</strong></a> ·
    <a href="https://github.com/WangDuo-qqhru/AuraPin/issues">问题反馈 / 建议</a>
  </p>
</div>

---

## 核心亮点

- **首次启动液态玻璃新手引导**：安装完成或首次手动运行立即弹出 4 步交互式引导（支持试截一次、系统环境一键配置与托盘常驻指引），拒绝“装完不知去哪了”；安装器配置的 `--autostart` 开机自启默认安静常驻托盘。
- **整体通透液态玻璃 UI**：基于 Windows 11 原生 DWM Acrylic (`DWMSBT_TRANSIENTWINDOW`) 与高折射镜面高光绘制，统一采用晶莹冷白 **通透液态玻璃** 视觉风格，配备底部淡入淡出 `GlassToast` 轻反馈。
- **智能悬停吸附 + 任意位置自适应**：Win32 窗口树 + UIAutomation 控件树 + `Alt` 视觉边缘射线识别；支持 `Tab` / 滚轮切父子层级、`F` 键任意位置内容自适应贴边；悬停态支持单击锁定、双击直接复制，或按 `Enter` / `Ctrl+C` / `Ctrl+S` / 任意标注键直接按吸附框截取。
- **像素级放大镜 & 精密选区操控**：实时高清网格放大镜（`Shift` 切换 `HEX/RGB/HSV/HSL`、`C` 复制颜色、`P` 切全局/相对坐标、`W/A/S/D` 1px 移动或缩放），搭配选区 `1px` 四向移动、单边/对称 `2px` 缩放、`Ctrl+A` 全屏选区与独立侧边工具面板。
- **多类型桌面悬浮贴图 (`Ctrl+2` / `Ctrl+T`)**：自动识别剪贴板 **图像 / 颜色卡片（色值互转）/ 文件卡片（支持拖出）/ 文本便签** 并置顶显示，支持滚轮缩放实时百分比胶囊、透明度调节、90° 旋转、鼠标穿透与一键恢复、双击快速关闭。
- **全套本地离线工具引擎**：内嵌 **RapidOCR-json (PP-OCRv4 中英通用模型)**（`Shift+C`，双栏对照或静默直接复制）、**滚动长截图**（`L`，自动滚轮与粘性栏去重）、**Windows 原生 Media Foundation H.264 MP4 / 内置 GIF 录屏**（`G`，`WDA_EXCLUDEFROMCAPTURE` 免疫自绘框拍入）、**截图美化导出**（`B`，极光渐变/圆角/立体阴影）与 **延迟截图**（`3s / 5s / 10s` 环形倒计时浮窗）。
- **局域网跨电脑加密快传 (`Ctrl+3` / `Shift+S`)**：同一 Wi-Fi/内网零配置自动发现设备，支持在电脑之间手动互传**高清图片**与**纯文本**（不监听日常剪贴板、零后台轮询）；支持陌生设备首次确认防骚扰、信任后自动绑定 256-bit 密钥以及可选团队共享口令，全程采用 Win32 CNG **AES-256-GCM** 加密，接收后直接写入对方剪贴板并弹出轻提示。
- **全量快捷键自定义 & Windows 系统集成**：支持自定义全局系统热键与 50+ 软件内快捷键（分作用域自动防冲突、搜索与一键重置），支持直接在设置页解除 Windows 对 `PrintScreen` 键的强占，并可选注册为系统 `ms-screenclip` 默认截图应用。
- **2.0 后台低内存与零轮询架构**：全配置与 UI 状态常驻内存缓存消除常态磁盘探测、`RapidOCR-json` 闲置 60 秒自动退出释放数百 MB ONNX 内存、全进程无任何周期性后台轮询，截图/设置关闭后按需整理堆与工作集（设置页支持查看实时内存与一键释放）。

---

## 完整功能清单

### 1. 截图捕获与选区控制
- **多种触发方式**：全局热键（`Ctrl+1` / `PrtSc`）、系统托盘左键单击、多显示器分屏截取、延迟截图（`3s / 5s / 10s` 环形进度倒计时浮窗，可按 `Esc` 取消）、CLI 命令行触发。
- **智能悬停吸附与层级切换**：悬停实时识别窗口、弹出菜单、工具栏与页面元素；`Tab` / 鼠标滚轮切换祖先与子控件层级；按住 `Alt` 强制使用视觉边缘射线算法；按 `F` 对已锁选区做任意位置自适应收缩/外扩。
- **精细选区微调**：支持 8 手柄拖拽、拖动选区位置 (`Ctrl+M`)、`Ctrl+A` 全屏选区、键盘 1px 四向移动与单边缩放、`2px` 水平/垂直对称缩放、按住 `Ctrl` 保持纵横比拉伸、按住 `Shift` 中心对称拉框，以及自定义透明度暗化遮罩。
- **光标与重选**：支持 `` ` `` 键开关是否把鼠标指针录进截图；按下 `Ctrl+Backspace` 退回悬停重新探测；截图支持固定保存路径与中文时间占位符自动命名。

### 2. 矢量标注绘制与对象编辑
- **绘制工具**：矩形选框/轮廓、实心矩形填充、椭圆/圆环、自由画笔、直线、箭头（支持反向箭头与样式切换）、荧光高亮笔、文字标注（`Ctrl+Enter` 提交）、数字自动递增步骤序号圈、马赛克/像素化隐私打码、区域反色。
- **样式与属性调节**：工具条同步弹出二级液态玻璃属性栏，支持切换实心/空心、预设色板、**右键实时呼出颜色选择器（或快捷键调出取色吸管）**、键盘数字键或 **鼠标滚轮实时增减画笔/字体尺寸**、最大 999 步 Undo (`Ctrl+Z`) / Redo (`Ctrl+Y`)。
- **对象级图层操作**：选中已绘制标注后支持拖动整体位移、单独修改颜色或粗细、在左侧辅助面板（`Space` 切换显示）调整前后层级、按 `Del` 删除单个选中标注，或按 `Ctrl+Shift+Z` 一键清空全部标注。

### 3. 辅助视觉与取色放大镜
- 实时显示当前光标位置 `15×15` 放大像素网格与中心十字准星、支持 `W/A/S/D` 像素级移动光标（或锁定后 `Shift+WASD` 调整边框）。
- 短按 `Shift` 切换 `HEX / RGB / HSV / HSL` 格式，`C` 一键复制色值到剪贴板并弹出 `GlassToast` 提示，`P` 切换屏幕全局坐标 / 选区相对坐标。

### 4. 贴图、OCR、长截图、录屏与美化导出
- **剪贴板悬浮贴图**：图像贴图支持滚轮缩放（附带实时居中百分比胶囊）、透明度、90° 旋转、OCR 取字、美化导出、鼠标穿透、可选双击快速关闭；颜色/文件/文本各自拥有专属交互卡片，托盘支持一键「取消所有贴图鼠标穿透」与「关闭所有贴图」。
- **本地离线 RapidOCR (`Shift+C`)**：双栏对照窗支持译文与原图检测框联动高亮，提供「保留换行」「智能合并段落」「去除多余空格」三种排版模式；托盘与设置页均支持切换「静默识别直接复制」。
- **滚动长截图 (`L`)**：点击穿透高亮框，可一边手动滚动或开启自动向下滚轮（`Space`），实时去重拼接、剔除固定导航顶/底栏并预览长图条，完成后支持直接复制、保存或贴图。
- **区域录屏 / GIF (`G`)**：独立录制框自动通过 `WDA_EXCLUDEFROMCAPTURE` 免疫自身框体入画，采用 Windows 原生 Media Foundation (`H.264`) 硬件加速编码 MP4（15/30/60 FPS）与纯 C++ 内置 GIF89a 流式编码器（10/15/20 FPS）一键导出，无需外置 FFmpeg。
- **截图美化导出 (`B`)**：6 套极光渐变 / 纯净透明背景预设、圆角裁剪、阴影扩散、画布内边距与极简窗口装饰栏开关，支持从截图工具条星辉按钮、`B` 键或贴图右键菜单直达。

### 5. 外观主题、首次引导与 Windows 系统集成
- **通透液态玻璃统一视觉 & 轻量提示**：所有界面共享 `ui-config.ini` 通透液态玻璃配色，复制/保存/取色触发底部 `GlassToast`。
- **首次启动前端引导 (`--welcome`)**：4 步无边框液态玻璃向导，支持随时通过托盘右键菜单「新手引导与功能概览...」重开。
- **Windows 系统集成**：偏好设置支持一键关闭系统「按 PrtSc 打开截图工具」（修改 HKCU 注册表），并支持将 AuraPin 注册为 Windows `ms-screenclip` 默认截图应用（需要以管理员身份运行一次）。

---

## 与原版 Flameshot 的同异

| 维度 | 原版 Flameshot | AuraPin v2.0 |
| --- | --- | --- |
| **底层基因** | C++ / Qt 6 / GPLv3 / 工具对象撤销栈 / 单实例托盘 | 完整保留 Flameshot 核心标注工具、8 手柄微调、撤销重做、对象图层编辑与 CLI |
| **选区识别** | 仅手动拖选矩形 | **Win32 + UIA + 视觉射线智能吸附**、`Tab`/滚轮切层、`F` 自适应、悬停态一键截取 |
| **放大镜与贴图** | 无放大镜，仅基础图片钉图 | **实时网格放大镜取色** + **图像/色卡/文件/文本 4 类贴图**（鼠标穿透、缩放胶囊、双击关闭） |
| **效率扩展引擎** | 无 | **本地离线 RapidOCR** + **滚动长截图** + **MP4/GIF 录屏** + **美化导出** + **延迟截图** |
| **UI 与首次体验** | 传统原生控件 + 紫色外观；安装启动直接进托盘无引导 | **4 套整体液态玻璃 / 赛博主题** + Win11 DWM Acrylic + **4 步首次启动前端引导界面** |
| **快捷键与系统集成** | Windows 易受 `Shift+数字` 失效影响；系统热键较少且设置分散 | **全量 50+ 快捷键自定义与防冲突检测**（修复 Windows 符号键），集成 `PrtSc` 解除与 `ms-screenclip` 注册 |
| **联网与后台开销** | 含在线 Imgur 上传、更新检查；无本地配置热缓存与工作集按需裁剪 | **100% 本地离线零代理/更新网络初始化**，全配置内存缓存、OCR 空闲自动释放、无轮询按需工作集治理 |

---

## 默认快捷键速查（全部可自定义）

> 以下全部全局热键与软件内快捷键均可在「偏好设置 -> 快捷键与系统」中搜索、修改或清空禁用（支持 `Shift+数字` 跨键盘符号兼容，文字工具输入期间不抢占单字母输入）。

### 1. 全局热键与系统触发
| 默认按键 | 功能说明 | 内部标识 |
| --- | --- | --- |
| `Ctrl+1` | 唤起智能吸附截图（可在全局热键栏自定义） | `GlobalHotkey/Capture` |
| `PrtSc` (`PrintScreen`) | 快速唤起智能吸附截图（可在设置中独立开关并解除系统强占） | `GlobalHotkey/PrintScreenEnabled` |
| `Ctrl+2` | 将剪贴板内容贴在屏幕（图像 / 颜色 / 文件 / 文本） | `GlobalHotkey/Pin` |
| `Ctrl+3` | 打开局域网跨电脑快传浮窗（发送剪贴板图片/文字或手打文字） | `GlobalHotkey/LanSend` |

### 2. 截图通用与效率动作
| 默认按键 | 功能说明 | 内部标识 |
| --- | --- | --- |
| `Tab` / `鼠标滚轮` / `Alt` | 悬停态切换吸附层级 / 强制视觉边缘射线识别 | 内建悬停交互 |
| `双击左键` / `Enter` | 悬停或锁定态完成截图并复制到剪贴板 | `TYPE_ACCEPT` / `copyOnDoubleClick` |
| `Ctrl+C` / `Ctrl+S` | 复制当前选区截图到剪贴板 / 保存到本地文件 | `TYPE_COPY` / `TYPE_SAVE` |
| `Ctrl+T` / `Ctrl+O` | 将当前选区贴图到桌面 / 选择外部应用打开截图 | `TYPE_PIN` / `TYPE_OPEN_APP` |
| `Shift+C` / `L` / `G` / `B` / `Shift+S` | 本地离线 OCR / 滚动长截图 / 区域录屏 GIF / 截图美化导出 / 局域网发送到其他电脑 | `TYPE_OCR` / `TYPE_LONG_CAPTURE` / `TYPE_RECORD_SCREEN` / `TYPE_BEAUTIFY` / `TYPE_LAN_SEND` |
| `F` / `Ctrl+A` / `` ` `` | 任意位置自适应贴合内容 / 选区扩大至全屏 / 显示或隐藏鼠标光标 | `TYPE_AUTO_FIT` / `TYPE_SELECT_ALL` / `TYPE_TOGGLE_CURSOR` |
| `Ctrl+Backspace` / `Ctrl+Q` / `Esc` | 取消当前选区退回悬停 / 退出截图界面 / 退出编辑框或关闭截图 | `TYPE_CANCEL` / `TYPE_EXIT` |

### 3. 标注绘制与编辑工具
| 默认按键 | 功能说明 | 内部标识 |
| --- | --- | --- |
| `Shift+1` | 矩形 / 形状轮廓工具（可在工具属性栏切实心/空心） | `TYPE_SELECTION` |
| `Shift+2` | 椭圆 / 圆形工具 | `TYPE_CIRCLE` |
| `Shift+3` | 自由画笔工具 | `TYPE_PENCIL` |
| `Shift+4` | 箭头标注工具 | `TYPE_ARROW` |
| `Shift+5` | 直线绘制工具 | `TYPE_DRAWER` |
| `Shift+6` | 文字标注工具（输入完成后按 `Ctrl+Enter` 提交） | `TYPE_TEXT` / `TYPE_COMMIT_CURRENT_TOOL` |
| `Shift+7` | 数字自动递增步骤序号标记 | `TYPE_CIRCLECOUNT` |
| `Shift+8` | 马赛克 / 像素化隐私模糊工具 | `TYPE_PIXELATE` |
| `未绑定（可自定义）` | 实心矩形 / 荧光高亮笔 / 区域反色 | `TYPE_RECTANGLE` / `TYPE_MARKER` / `TYPE_INVERT` |
| `Ctrl+M` | 拖动整体选区位置 | `TYPE_MOVESELECTION` |
| `Ctrl+Z` / `Ctrl+Y` | 撤销上一步标注 / 重做下一步标注 | `TYPE_UNDO` / `TYPE_REDO` |
| `Del` / `Ctrl+Shift+Z` | 删除当前选中的标注对象 / 一键清除全部标注 | `TYPE_DELETE_CURRENT_TOOL` / `TYPE_CLEAR_ANNOTATIONS` |
| `右键菜单` / `鼠标滚轮` | 显示颜色选择器 / 实时更改画笔或文字大小（也可绑定尺寸快捷键） | `TYPE_SIZEINCREASE` / `TYPE_SIZEDECREASE` |

### 4. 选区微调、放大镜与独立浮窗
| 默认按键 | 功能说明 | 内部标识 |
| --- | --- | --- |
| `Left` / `Right` / `Up` / `Down` | 将当前选区向对应方向移动 `1px` | `TYPE_MOVE_LEFT/RIGHT/UP/DOWN` |
| `Shift + Left/Right/Up/Down` | 将选区右/下边缘向对应方向调整 `1px` | `TYPE_RESIZE_LEFT/RIGHT/UP/DOWN` |
| `Ctrl+Shift + Left/Right` | 水平对称减少 / 增加选区宽度 `2px` | `TYPE_SYM_RESIZE_LEFT/RIGHT` |
| `Ctrl+Shift + Up/Down` | 垂直对称增加 / 减少选区高度 `2px` | `TYPE_SYM_RESIZE_UP/DOWN` |
| `W / A / S / D` | 悬停态 1px 移动光标；锁定选区移动 1px（`Shift+WASD` 调整尺寸） | 内建高精度微调 |
| `Shift` / `C` / `P` | 放大镜切换颜色格式 / 复制当前像素色值 / 切换全局与相对坐标 | `TYPE_COPY_COLOR` / `TYPE_TOGGLE_COORD_MODE` |
| `Space` / `F1` | 显示或隐藏左侧属性工具面板 / 显示或隐藏左下角快捷键提示卡 | `TYPE_TOGGLE_PANEL` / `TYPE_TOGGLE_SHORTCUT_HELP` |
| `未绑定（可自定义）` | 弹出独立吸管取色面板 | `TYPE_GRAB_COLOR` |
| `贴图窗口: Ctrl+Q` / `长截图: Space` | 关闭当前激活贴图窗口 / 切换长截图自动滚轮滚动 | `TYPE_CLOSE_ACTIVE_PIN_WINDOW` / `TYPE_LONG_AUTO_SCROLL` |

---

## 项目目录结构

```text
AuraPin/
├── LICENSE                     # GNU General Public License v3.0 协议正文
├── NOTICE                      # 衍生项目版权声明与独立品牌声明
├── THIRD_PARTY_LICENSES.md     # 第三方开源组件、版本、协议及上游源码清单
├── VERSION                     # 单一版本号源 (X.Y.Z)，驱动 CMake 与安装包
├── CHANGELOG.md                # 语义化版本变更记录
├── packaging/windows/          # NSIS 高 DPI 安装脚本与极光液态玻璃界面素材
├── scripts/
│   ├── run-tests.ps1           # 独立编译并运行全部 Qt Test 单元测试
│   ├── build-release.ps1       # 离线部署 Release 产物至 dist/ (含 OCR、FFmpeg 与协议文件)
│   ├── build-installer.ps1     # 构建单文件安装程序 AuraPin-Setup-<ver>.exe
│   ├── release.ps1             # 一键发版校验（版本号、单测、打包、SHA256、Git Tag）
│   └── render-*.cpp            # 矢量图标与安装器位图资产生成工具
├── src/
│   ├── beautify/               # 截图美化导出引擎与实时预览窗口
│   ├── config/                 # 液态玻璃偏好设置窗口（分栏滚动 + 全量快捷键编辑器）
│   ├── core/                   # 守护进程、多实例通信与 Win32 全局热键过滤器
│   ├── longcapture/            # 滚动长截图去重拼接引擎与穿透控制 HUD
│   ├── ocr/                    # RapidOCR-json 进程封装、排版与双栏对比界面
│   ├── recording/              # FFmpeg gdigrab MP4 / GIF 录制引擎与 HUD
│   ├── tools/pin/              # 图像、颜色、文件、文本贴图浮窗管理
│   ├── utils/                  # SmartRegionDetector、LiquidGlassTheme、MemoryTrimmer、ShortcutMatcher、WinIntegration
│   └── widgets/                # CaptureWidget、WelcomeGuideDialog、GlassToast、DelayCountdownWidget 等
└── tests/                      # 覆盖核心引擎、热键、局域网互传与内存治理的 11 组 Qt Test 单元测试套件
```

---

## 版本管理与历史版本保留策略

- **单调递增，每改必升**：本项目通过根目录 `VERSION` 文件作为唯一版本号源（驱动 CMake、`AuraPin.exe` 文件属性、`AuraPin-cli --version` 与 NSIS 安装包命名）；**每次更新功能均严格升级版本号（遵循 SemVer `MAJOR.MINOR.PATCH`），禁止覆盖既有版本。**
- **历史版本完整保留**：每次执行打包或发版脚本，旧版本单文件安装程序均完整保留在 `release/` 目录中（例如 `AuraPin-Setup-1.0.0.exe` ~ `AuraPin-Setup-2.0.1.exe` 共存），`release/SHA256SUMS.txt` 自动汇总所有留存版本的 SHA256 校验值；Git 仓库中每个正式版本均保留对应的 Annotated Tag。

### 已归档版本一览

| 版本 | 发布日期 | 核心变更摘要 | 安装包产物 |
| --- | --- | --- | --- |
| **v3.1.0** | 2026-12-31 | **长挂稳定性专项加固**：修复局域网发送 UAF 崩溃与入站断线清理，新增多确认卡错位与 `closeEvent` 兜底；`Flameshot::gui()` 增设重入锁、隐藏残留自愈及设置窗置顶唤醒；修复后台 UIA `cur` COM 泄漏、退出保护与早到竞态；新增 Windows 锁屏解锁/RDP 热键自愈、Explorer 重启托盘重试与显示器热插拔菜单同步；`RapidOCR` 空闲休眠彻底异步化消除 1.6s 阻塞；加固 Windows 剪贴板占用重试与 `CrashDiag` 纯离线诊断日志 | `release/AuraPin-Setup-3.1.0.exe` |
| **v3.0.2** | 2026-12-31 | **彻底根治主线程 UIA 死锁与唤醒卡顿**：将 `IUIAutomation` 跨进程 COM 采集彻底剥离至独立 MTA 后台线程（`150ms` 超时熔断），截图秒开永不假死；`MemoryTrimmer` 自动整理不再踢出工作集代码页；加固 Win11 托盘溢出框右键弹出稳定性 | `release/AuraPin-Setup-3.0.2.exe` |
| **v3.0.1** | 2026-12-31 | **托盘菜单黑块僵死根治与热键自愈**：重构 `TrayIcon` 右键弹出与不透明圆角样式彻底消除 Win11 纯黑方块僵死；`GlobalShortcutFilter` 改用专属 Win32 隐藏消息窗口并支持休眠唤醒/`explorer` 重启自动恢复热键；`Flameshot::gui` 改用非阻塞弹窗清理 | `release/AuraPin-Setup-3.0.1.exe` |
| **v3.0.0** | 2026-12-31 | **局域网跨电脑加密传图与传字**：新增零配置局域网发现与 TCP 直连（`Ctrl+3` / `Shift+S` / 贴图右键 / OCR 弹窗 / 托盘全入口），支持陌生设备首次确认与信任绑定、Win32 CNG AES-256-GCM 认证加密、接收直接写入剪贴板、设置页独立「06 跨电脑互传」栏与第 11 组单测 | `release/AuraPin-Setup-3.0.0.exe` |
| **v2.1.4** | 2026-12-31 | **安装包路径保护、安全卸载与快捷键生效提醒**：强制自动建立独立 `\AuraPin` 文件夹并实时预览落盘路径；精确写入安装体积（约 63 MB）并改用白名单精准卸载杜绝误删；移除安装器冗余「本地离线版」后缀；设置页修改全局热键未生效时醒目高亮「应用热键」按钮 | `release/AuraPin-Setup-2.1.4.exe` |
| **v2.1.3** | 2026-12-27 | **防频闪块级吸附与浅色放大镜**：收紧 UIA 为块级容器白名单（过滤 `29px` 单行列表项），默认悬停停用自动正文视觉射线彻底消除频闪；放大镜信息区改版为通透浅色液态玻璃 | `release/AuraPin-Setup-2.1.3.exe` |
| **v2.1.2** | 2026-12-27 | **UI 修复与吸附再升级**：彻底修复 Windows 深色模式下下拉选项黑底黑字问题；新增 2K/4K 浅灰细边卡片视觉吸附、顶栏/侧栏分块视口与光标 `ElementFromPoint` 深层控件穿透 | `release/AuraPin-Setup-2.1.2.exe` |
| **v2.1.1** | 2026-12-27 | **智能吸附引擎升级**：支持浏览器/软件纯内容视口（扣掉顶栏/地址栏）精准吸附、UIA 容器优先级队列深层采集、以及无结构化控件时自动融合局部视觉卡片 | `release/AuraPin-Setup-2.1.1.exe` |
| **v2.1.0** | 2026-12-27 | **原生录屏重构与极致瘦身**：Windows 原生 Media Foundation (H.264) + 内置 GIF89a 编码器替换 FFmpeg；主题精简为唯一「通透液态玻璃」；清理旧配置死代码与无用渲染 DLL，OCR 默认内置 PP-OCRv4 中英模型 | `release/AuraPin-Setup-2.1.0.exe` |
| **v2.0.2** | 2026-12-18 | **开源仓库治理与 Linux 预研骨架**：重构 `.github/workflows/ci.yml`（Windows 自动单测/构建 + Ubuntu Linux 预览构建），定制 AuraPin 双语 Issue 模板，更新 CMake / NSIS 主页链接并保留全套 Linux 打包骨架 | `release/AuraPin-Setup-2.0.2.exe` |
| **v2.0.1** | 2026-12-18 | **开源合规与可移植性升级**：补齐 `NOTICE` 与 `THIRD_PARTY_LICENSES.md` 并随包安装分发；全面替换为环境变量构建与探测（零个人硬编码路径）；更新 CPack 元数据 | `release/AuraPin-Setup-2.0.1.exe` |
| **v2.0.0** | 2026-12-18 | **后台低内存与低系统调用架构重构**：`MemoryTrimmer` 按需工作集治理、`RapidOCR` 60s 空闲自动休眠、`ConfigHandler` 全链路内存缓存、`GlassToast` 延迟释放句柄、共享 RGB32 与长截图 GDI DIB 复用、设置页实时内存与一键释放 | `release/AuraPin-Setup-2.0.0.exe` |
| **v1.2.0** | 2026-12-18 | 新增 4 步首次启动液态玻璃引导界面 (`WelcomeGuideDialog`)；迁入 Windows PrtSc 占用解除与 `ms-screenclip` 注册；统一截图快捷键匹配修复 `Shift+2..8` 与悬停 `Ctrl+Q`；完善 README 全功能清单 | `release/AuraPin-Setup-1.2.0.exe` |
| **v1.1.0** | 2026-12-18 | 新增液态玻璃 `GlassToast`、贴图缩放百分比胶囊与双击关闭、`3s/5s/10s` 延迟截图倒计时、截图美化导出 (`B`)、版本管理与全项目审查优化 | `release/AuraPin-Setup-1.1.0.exe` |
| **v1.0.0** | 2026-12-18 | 首个 AuraPin 正式基线：智能吸附截图、多类型贴图、本地离线 RapidOCR、滚动长截图、MP4/GIF 录屏、整体液态玻璃 4 主题、全量快捷键自定义 | `release/AuraPin-Setup-1.0.0.exe` |

> 完整更新细节请查阅 [CHANGELOG.md](CHANGELOG.md)。

---

## 构建、测试与版本管理

### 构建依赖与可选环境变量

脚本默认优先从以下环境变量读取路径（若在 Visual Studio Developer PowerShell / PATH 中已就绪也可直接运行）：

| 环境变量 | 说明 | 示例值 |
| --- | --- | --- |
| `AURAPIN_MSVC_SETUP` | MSVC x64 环境初始化脚本路径（若已在 VS 开发命令行中可省略） | `C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat` |
| `AURAPIN_QT_PREFIX` | Qt 6 (MSVC 2022 64-bit) 安装前缀目录 | `C:\Qt\6.9.3\msvc2022_64` |
| `AURAPIN_OCR_DIR` | 可选：包含 `RapidOCR-json.exe` 与 `models/` 的目录 | `.\vendor\RapidOCR-json` |
| `AURAPIN_FFMPEG_DIR` | 可选：便携版 FFmpeg GPLv3 根目录（含 `bin\ffmpeg.exe` 与 `LICENSE`） | `.\vendor\ffmpeg` |
| `AURAPIN_MAKENSIS` | 可选：`makensis.exe` 路径（已在 `PATH` 中可省略） | `makensis.exe` |

### 常用命令（仓库根目录 PowerShell）

```powershell
# 1. 运行全部 11 组单元测试
powershell -ExecutionPolicy Bypass -File .\scripts\run-tests.ps1

# 2. 编译 Release 并打包绿色目录 dist/ 与单文件安装程序 release/AuraPin-Setup-<ver>.exe
powershell -ExecutionPolicy Bypass -File .\scripts\build-installer.ps1 -Reconfigure

# 3. 升级版本号并发版（自动更新 VERSION、跑单测、重打包、汇总 SHA256SUMS.txt，可选提交与打 Tag）
powershell -ExecutionPolicy Bypass -File .\scripts\release.ps1 -Version 3.1.0 -Commit -Tag

# 4. 调试或重看首次启动引导向导
.\dist\AuraPin.exe --welcome
```

---

## 后续规划 (Roadmap)

- **Linux 桌面端适配（X11 / Wayland）**：当前已完整保留原版 `packaging/debian/`、`packaging/rpm/`、`packaging/flatpak/`、`PKGBUILD`、`snapcraft.yaml` 与 `flake.nix` 等打包骨架，并在 `.github/workflows/ci.yml` 预留了 `Ubuntu 24.04` Qt 6 CMake 预览构建任务；后续将逐步把智能吸附、多类型贴图、RapidOCR 集成与液态玻璃主题推进至 Linux 平台。

---

## 开源许可、衍生声明与致谢

- **安装提示（Windows SmartScreen）**：个人免费开源安装包未购买商业代码签名证书，首次从 GitHub 下载运行若出现「Windows 已保护你的电脑」提示，可核对 `release/SHA256SUMS.txt` 校验值后点击「更多信息 -> 仍要运行」。

- **开源协议**：本项目遵循 **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)** 开源，完整条款见 [LICENSE](LICENSE)。
- **衍生与商标声明**：AuraPin（极光贴图）是基于开源项目 [Flameshot](https://github.com/flameshot-org/flameshot)（Copyright © 2017-2026 Alejandro Sirgo Rica & Contributors）于 2026 年进行深度功能定制与界面重绘的**独立衍生版本**，并非 Flameshot 官方发行版；详见 [NOTICE](NOTICE)。
- **第三方开源组件**：Windows 安装包中动态链接或随附分发了 Qt 6 (`LGPL-3.0`)、KDSingleApplication (`MIT`)、Qt-Color-Widgets (`LGPL-3.0-or-later`)、RapidOCR-json / PP-OCRv4 (`Apache-2.0`) 与 NSIS (`zlib/libpng`)，各组件版权与上游源码地址详见 [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)。
