# Third-Party Open Source Licenses / 第三方开源组件声明

AuraPin（极光贴图）本体遵循 **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**。本文件列出了本项目构建与 Windows 二进制发行包（单文件安装程序 `AuraPin-Setup-*.exe` 及绿色便携目录 `dist/`）所依赖或随包分发的全部第三方开源组件及其许可证与上游源码地址。

## 组件清单

| 组件名称 | 用途说明 | 分发方式 | 许可证 | 上游源码仓库 / 官网 |
| --- | --- | --- | --- | --- |
| **Flameshot** | 截图遮罩、矢量标注工具与撤销栈核心框架 | 衍生源码（修改与扩展） | `GPL-3.0-or-later` | https://github.com/flameshot-org/flameshot |
| **Qt 6 (6.9.3)** | 跨平台 GUI、图形渲染与事件框架 | 动态链接 (`Qt6Core.dll` 等) | `LGPL-3.0-only` / `GPL-3.0-only` | https://code.qt.io/ |
| **KDSingleApplication** | 单实例检测与本地进程间通信 | 静态链接库 (`external/` / FetchContent) | `MIT` | https://github.com/KDAB/KDSingleApplication |
| **Qt-Color-Widgets** | 颜色拾取与色轮控件 | 静态链接库 (FetchContent) | `LGPL-3.0-or-later` | https://gitlab.com/mattbas/Qt-Color-Widgets |
| **RapidOCR-json & PaddleOCR PP-OCRv4 Models** | 本地离线 OCR 识别引擎与 ONNX 模型 | 随包附带独立可执行程序 (`ocr/`) | `Apache-2.0` | https://github.com/hiroi-sora/RapidOCR-json <br> https://github.com/PaddlePaddle/PaddleOCR |
| **FFmpeg 9.1 (gyan.dev essentials)** | 局部录屏 MP4 (`libx264`) 与 GIF 编码引擎（`--enable-gpl --enable-version3`，不含 `nonfree`） | 随包附带独立可执行程序 (`ffmpeg/`) | `GPL-3.0-or-later` | https://ffmpeg.org/ <br> https://www.gyan.dev/ffmpeg/builds/ |
| **NSIS (Nullsoft Scriptable Install System 3.11)** | Windows 单文件安装程序打包器 | 构建打包期工具 | `zlib/libpng` | https://nsis.sourceforge.io/ |

---

## 许可证履约说明

1. **GPLv3 / LGPLv3 源码获取说明（GPLv3 第 6 条 / LGPLv3 第 4 条）**
   - AuraPin 完整源代码托管于本项目代码仓库；Qt 6、FFmpeg 与 Qt-Color-Widgets 的对应上游源码可通过上表链接获取，安装目录中亦随附完整的 `LICENSE` 与 `ffmpeg/LICENSE` 文本。
   - Qt 6 以官方标准动态库形式随包分发，用户可按 LGPLv3 规范自行替换兼容版本的 Qt DLL。
2. **Apache-2.0 声明（Apache-2.0 第 4 条）**
   - 本地 OCR 模块调用随包分发的 `RapidOCR-json` 与 PaddleOCR PP-OCRv4 推理模型，二者保留原上游版权声明与模型配置文件，仅作纯本地命令行/管道调用。
3. **非商业误导与商标声明**
   - AuraPin 为基于 Flameshot 的独立社区分支版本，并非 Flameshot 官方产品，两者各自承担维护与技术支持责任。
