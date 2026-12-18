<div align="center">
  <img src="data/img/app/flameshot.svg" width="96" height="96" alt="AuraPin 极光贴图" />
  <h1>AuraPin（极光贴图）</h1>
  <p><strong>轻量、高颜值的 Windows 本地离线截图、多类型贴图、OCR 识别与录屏工作台</strong></p>
  <p>
    基于开源 <a href="https://github.com/flameshot-org/flameshot">Flameshot</a> 深度定制 · Windows 10 / 11 (x64) · Qt 6.9 · 100% 本地离线零广告 · GPLv3
  </p>
</div>

---

## 核心特性

- **整体液态玻璃与多主题外观**：依托 Windows 11 原生 DWM Acrylic 模糊混色与曲面高光绘制，内置 **深邃液态玻璃（默认）**、**通透液态玻璃**、**霓虹赛博**、**量子深空** 4 套主题，并配备底部轻量 `GlassToast` 提示。
- **智能悬停吸附与任意位置自适应**：自动识别桌面窗口、弹出层与子控件（Win32 + UIAutomation + `Alt` 视觉射线边缘识别）；支持 `Tab` / 滚轮切换层级与 `F` 键任意位置自适应内容边框；悬停高亮状态下可直接单击锁定、双击复制或按下 `Enter` / `Ctrl+C` / `Ctrl+S` 按吸附框截取。
- **像素级放大镜与精细取色**：实时跟随的高清像素网格放大镜，支持 `Shift` 切换 `HEX / RGB / HSV / HSL`、单键复制色值、切换全局/相对选区坐标以及 `W/A/S/D` 1px 步进微调。
- **剪贴板多类型悬浮贴图 (`Ctrl+2` / `Ctrl+T`)**：支持截图贴在桌面最前，并智能识别剪贴板中的 **图像 / 色卡 / 文件卡片（可拖出）/ 文本便签**；支持滚轮缩放（附带缩放百分比胶囊）、透明调节、旋转、鼠标穿透以及双击快速关闭。
- **本地离线 RapidOCR 文字识别 (`Shift+C`)**：集成 PP-OCRv4 ONNX 模型与多语言支持，提供双栏对照编辑窗（支持框图联动高亮与三种排版模式）及「静默识别直接复制」模式。
- **滚动长截图 (`L`) 与局部录屏 / GIF (`G`)**：
  - 长截图支持自动向下发送滚轮或手动滚动，内置粘性顶栏/底栏剔除、去重与实时拼接预览条；
  - 区域录屏集成便携版 FFmpeg，支持 `H.264 MP4`（15/30/60 FPS）与两遍调色板高清 `GIF`（10/15/20 FPS），高亮框体自动通过 `WDA_EXCLUDEFROMCAPTURE` 免疫被录进画面。
- **截图美化导出 (`B`)**：支持 6 套极光/赛博/透明背景预设、圆角裁剪、立体阴影扩散、内边距调整与可选极简窗口装饰顶栏，一键复制、贴图或保存 PNG。
- **延迟截图 (`3s / 5s / 10s`)**：托盘右键菜单触发，右下角弹出环形进度倒计时浮窗，适合截取右键菜单或悬浮提示。
- **全量快捷键自定义**：支持自定义全局系统热键以及 50+ 截图核心动作、标注工具、辅助视觉、贴图与长截图窗口快捷键，按作用域自动防冲突检测并支持搜索与一键重置。

---

## 默认快捷键速查

> 所有热键与软件内快捷键均可在「偏好设置 -> 快捷键与系统」中自由修改或清空禁用。

| 作用域 | 默认按键 | 功能说明 |
| --- | --- | --- |
| **全局热键** | `Ctrl+1` / `PrtSc` | 唤起智能吸附截图 |
| **全局热键** | `Ctrl+2` | 将剪贴板内容贴在屏幕（图像 / 颜色 / 文件 / 文本） |
| **截图通用** | `Tab` / `滚轮` / `Alt` | 切换窗口/控件吸附层级 / 强制视觉边缘吸附 |
| **截图通用** | `F` / `Ctrl+A` / `` ` `` | 任意位置自适应贴边 / 全屏选区 / 显示或隐藏鼠标光标 |
| **截图通用** | `Shift+C` / `L` / `G` / `B` | 本地 OCR / 滚动长截图 / 区域录屏 GIF / 截图美化导出 |
| **截图通用** | `Ctrl+T` / `Ctrl+C` / `Ctrl+S` / `Enter` | 贴图到桌面 / 复制 / 保存 / 确认并复制退出 |
| **放大镜与微调** | `Shift` / `C` / `P` / `WASD` | 切换颜色格式 / 复制像素颜色 / 相对坐标 / 1px 移动或缩放 |
| **截图辅助** | `Ctrl+Shift+Z` / `F1` / `Esc` | 一键清除全部标注 / 显示或隐藏快捷键卡 / 取消或退出 |
| **贴图 / 长截图** | `Ctrl+Q` / `Space` | 关闭当前激活贴图 / 切换长截图自动滚动 |

---

## 项目目录结构

```text
E:\code\flameshot-custom\
├── VERSION                     # 单一版本号源 (X.Y.Z)，驱动 CMake 与安装包
├── CHANGELOG.md                # 语义化版本变更记录
├── packaging/windows/          # NSIS 高 DPI 安装脚本与极光液态玻璃界面素材
├── scripts/
│   ├── run-tests.ps1           # 独立编译并运行全部 Qt Test 单元测试
│   ├── build-release.ps1       # 离线部署 Release 产物至 dist/ (含 OCR & FFmpeg)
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
│   ├── utils/                  # SmartRegionDetector、LiquidGlassTheme、ShortcutMatcher、ConfigHandler
│   └── widgets/                # CaptureWidget、GlassToast、DelayCountdownWidget、放大镜与托盘菜单
└── tests/                      # 覆盖核心引擎的 9 组 Qt Test 单元测试套件
```

---

## 版本管理与历史版本保留策略

- **单调递增，每改必升**：本项目通过根目录 `VERSION` 文件作为唯一版本号源（驱动 CMake、`AuraPin.exe` 文件属性、`AuraPin-cli --version` 与 NSIS 安装包命名）；**每次更新功能均严格升级版本号（遵循 SemVer `MAJOR.MINOR.PATCH`），禁止覆盖既有版本。**
- **历史版本完整保留**：每次执行打包或发版脚本，旧版本单文件安装程序均完整保留在 `release/` 目录中（例如 `AuraPin-Setup-1.0.0.exe` 与 `AuraPin-Setup-1.1.0.exe` 共存），`release/SHA256SUMS.txt` 自动汇总所有留存版本的 SHA256 校验值；Git 仓库中每个正式版本均保留对应的 Annotated Tag（如 `v1.1.0`）。

### 已归档版本一览

| 版本 | 发布日期 | 核心变更摘要 | 安装包产物 |
| --- | --- | --- | --- |
| **v1.1.0** | 2026-12-18 | 新增液态玻璃 `GlassToast`、贴图缩放百分比胶囊与双击关闭、`3s/5s/10s` 延迟截图倒计时、截图美化导出 (`B`)、版本管理与全项目审查优化 | `release/AuraPin-Setup-1.1.0.exe` |
| **v1.0.0** | 2026-12-18 | 首个 AuraPin 正式基线：智能吸附截图、多类型贴图、本地离线 RapidOCR、滚动长截图、MP4/GIF 录屏、整体液态玻璃 4 主题、全量快捷键自定义 | `release/AuraPin-Setup-1.0.0.exe` |

> 完整更新细节请查阅 [CHANGELOG.md](CHANGELOG.md)。

---

## 构建、测试与版本管理

### 环境依赖（均置于独立工具盘，零系统全局污染）
- **编译器**：MSVC 2022 (`E:\tools\msvc\setup_x64.bat`) + Windows 11 SDK
- **框架与构建**：Qt 6.9.3 (`E:\tools\Qt\6.9.3\msvc2022_64`)、CMake、Ninja
- **内置运行组件**：`RapidOCR-json`（`E:\tools\RapidOCR-json`）、便携版 FFmpeg（`E:\tools\ffmpeg`）、NSIS 3.11（`E:\tools\nsis`）

### 常用命令（PowerShell）

```powershell
# 1. 运行全部 9 组单元测试
powershell -ExecutionPolicy Bypass -File E:\code\flameshot-custom\scripts\run-tests.ps1

# 2. 编译 Release 并打包绿色目录 dist/ 与单文件安装程序 release/AuraPin-Setup-<ver>.exe
powershell -ExecutionPolicy Bypass -File E:\code\flameshot-custom\scripts\build-installer.ps1 -Reconfigure

# 3. 功能更新时升级版本号并保留旧版本（自动更新 VERSION、跑单测、重打包、汇总 SHA256SUMS.txt，可选提交与打 Tag）
powershell -ExecutionPolicy Bypass -File E:\code\flameshot-custom\scripts\release.ps1 -Version 1.1.0 -Commit -Tag
```

---

## 开源许可与致谢

- 本项目遵循 **GNU General Public License v3.0 (GPLv3)** 开源协议，详见 [LICENSE](LICENSE)。
- 鸣谢上游与生态项目：[Flameshot](https://github.com/flameshot-org/flameshot)、[RapidOCR-json](https://github.com/hiroi-sora/RapidOCR-json)、[FFmpeg](https://ffmpeg.org/) 与 [NSIS](https://nsis.sourceforge.io/)。
