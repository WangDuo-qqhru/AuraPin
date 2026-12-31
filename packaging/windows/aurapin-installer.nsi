; AuraPin Windows Installer Script (NSIS 3.x Unicode)
Unicode True
ManifestDPIAware true
ManifestSupportedOS all

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinMessages.nsh"

!define APP_NAME "AuraPin"
!define APP_DISPLAY "AuraPin 极光贴图"
!ifndef APP_VERSION
  !define APP_VERSION "1.0.0"
!endif
!define APP_PUBLISHER "AuraPin Studio"
!define APP_EXE "AuraPin.exe"
!define DIST_DIR "..\..\dist"
!define ICON_PATH "..\..\data\img\app\flameshot.ico"
!define UNINSTALL_REG_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\AuraPin"
!define APP_PATHS_REG_KEY "Software\Microsoft\Windows\CurrentVersion\App Paths\AuraPin.exe"

Name "${APP_DISPLAY} ${APP_VERSION}"
OutFile "..\..\release\AuraPin-Setup-${APP_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\AuraPin"
InstallDirRegKey HKCU "${UNINSTALL_REG_KEY}" "InstallLocation"
RequestExecutionLevel user
BrandingText "${APP_DISPLAY}"
ShowInstDetails hide
ShowUninstDetails hide
SetCompressor /SOLID lzma
SetCompressorDictSize 32

; 极光液态玻璃安装图标与高分辨率侧边图/顶栏图
!define MUI_ICON "${ICON_PATH}"
!define MUI_UNICON "${ICON_PATH}"
!define MUI_ABORTWARNING

!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "assets\header.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "assets\header.bmp"
!define MUI_HEADERIMAGE_BITMAP_STRETCH AspectFitHeight
!define MUI_HEADERIMAGE_UNBITMAP_STRETCH AspectFitHeight

!define MUI_WELCOMEFINISHPAGE_BITMAP "assets\welcome.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "assets\welcome.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP_STRETCH AspectFitHeight
!define MUI_UNWELCOMEFINISHPAGE_BITMAP_STRETCH AspectFitHeight

; 欢迎页与完成页定制文案
!define MUI_WELCOMEPAGE_TITLE "欢迎安装 ${APP_DISPLAY}"
!define MUI_WELCOMEPAGE_TEXT "${APP_DISPLAY} 是一款轻量、零广告的屏幕捕捉与桌面贴图工具。$\r$\n$\r$\n核心能力：$\r$\n  •  窗口/控件智能吸附截图与像素放大镜$\r$\n  •  剪贴板图像、颜色、文本与文件悬浮贴图$\r$\n  •  局域网跨电脑加密快传图片与文字 (Ctrl+3)$\r$\n  •  内置 RapidOCR 文字识别与长截图、录屏 GIF$\r$\n$\r$\n点击 [下一步] 选择安装位置并完成快捷选项配置。"

!define MUI_FINISHPAGE_TITLE "${APP_DISPLAY} 安装完成"
!define MUI_FINISHPAGE_TEXT "${APP_DISPLAY} 已成功安装到您的计算机。$\r$\n$\r$\n首次启动将自动展示 4 步通透液态玻璃新手引导，帮助您快速体验智能吸附截图、多类型贴图、局域网快传、本地 OCR 与原生高清录屏；您也可随时通过系统托盘或全局快捷键（Ctrl+1 截图 / Ctrl+2 贴图 / Ctrl+3 跨电脑快传）唤起使用。"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "立即启动 ${APP_DISPLAY}"

!insertmacro MUI_PAGE_WELCOME
Page custom OptionsPageCreate OptionsPageLeave
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

!insertmacro MUI_LANGUAGE "SimpChinese"
SetFont /LANG=${LANG_SIMPCHINESE} "Microsoft YaHei UI" 9

VIProductVersion "${APP_VERSION}.0"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "ProductName" "${APP_DISPLAY}"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "FileDescription" "${APP_DISPLAY} 安装程序"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "FileVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "LegalCopyright" "Copyright (C) 2026 ${APP_PUBLISHER} (GPLv3)"

; 自定义选项页变量与控件句柄
Var DialogOptions
Var HDirEdit
Var HBrowseBtn
Var HFinalDirLabel
Var HSpaceLabel
Var HChkDesktop
Var HChkStartMenu
Var HChkAutostart

Var OptDesktop
Var OptStartMenu
Var OptAutostart

; 规范化安装路径：统一反斜杠、去除末尾斜杠，并确保末尾固定为独立的 \AuraPin 文件夹（避免重复套娃）
Function NormalizeInstallDir
  Exch $R0
  Push $R1
  Push $R2
  Push $R3
  Push $R4
  Push $R5

  ; 1. 去除首尾空白
  _NormTrimL:
    StrCpy $R1 $R0 1
    ${If} $R1 == " "
    ${OrIf} $R1 == "$\t"
      StrCpy $R0 $R0 "" 1
      Goto _NormTrimL
    ${EndIf}
  _NormTrimR:
    StrLen $R1 $R0
    ${If} $R1 > 0
      IntOp $R2 $R1 - 1
      StrCpy $R3 $R0 1 $R2
      ${If} $R3 == " "
      ${OrIf} $R3 == "$\t"
        StrCpy $R0 $R0 $R2
        Goto _NormTrimR
      ${EndIf}
    ${EndIf}

  ${If} $R0 == ""
    Goto _NormDone
  ${EndIf}

  ; 2. 统一将 '/' 替换为 '\'
  StrLen $R1 $R0
  StrCpy $R2 0
  StrCpy $R3 ""
  ${DoWhile} $R2 < $R1
    StrCpy $R4 $R0 1 $R2
    ${If} $R4 == "/"
      StrCpy $R3 "$R3\"
    ${Else}
      StrCpy $R3 "$R3$R4"
    ${EndIf}
    IntOp $R2 $R2 + 1
  ${Loop}
  StrCpy $R0 $R3

  ; 3. 循环去除末尾所有 '\'
  _NormStripSlash:
    StrLen $R1 $R0
    ${If} $R1 > 0
      IntOp $R2 $R1 - 1
      StrCpy $R3 $R0 1 $R2
      ${If} $R3 == "\"
        StrCpy $R0 $R0 $R2
        Goto _NormStripSlash
      ${EndIf}
    ${EndIf}

  ${If} $R0 == ""
    Goto _NormDone
  ${EndIf}

  ; 4. 若为纯盘符（如 "D:"），直接补全为 "D:\AuraPin"
  StrLen $R1 $R0
  ${If} $R1 == 2
    StrCpy $R2 $R0 1 1
    ${If} $R2 == ":"
      StrCpy $R0 "$R0\AuraPin"
      Goto _NormDone
    ${EndIf}
  ${EndIf}

  ; 5. 提取最后一级目录名，若不为 "AuraPin"（不区分大小写）则追加 "\AuraPin"
  StrCpy $R2 $R1
  StrCpy $R5 -1
  ${DoWhile} $R2 > 0
    IntOp $R2 $R2 - 1
    StrCpy $R3 $R0 1 $R2
    ${If} $R3 == "\"
      StrCpy $R5 $R2
      ${Break}
    ${EndIf}
  ${Loop}

  ${If} $R5 >= 0
    IntOp $R2 $R5 + 1
    StrCpy $R4 $R0 "" $R2
  ${Else}
    StrCpy $R4 $R0
  ${EndIf}

  StrCmp $R4 "AuraPin" _NormDone 0
  StrCpy $R0 "$R0\AuraPin"

  _NormDone:
  Pop $R5
  Pop $R4
  Pop $R3
  Pop $R2
  Pop $R1
  Exch $R0
FunctionEnd

Function .onInit
  ${If} ${Silent}
    StrCpy $OptDesktop 0
    StrCpy $OptStartMenu 0
    StrCpy $OptAutostart 0
  ${Else}
    StrCpy $OptDesktop 1
    StrCpy $OptStartMenu 1
    StrCpy $OptAutostart 0
  ${EndIf}

  ; 规范化初始安装目录（同时覆盖旧版异常注册表路径与静默 /D= 参数）
  Push "$INSTDIR"
  Call NormalizeInstallDir
  Pop $0
  ${If} $0 == ""
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\AuraPin"
  ${Else}
    StrCpy $INSTDIR "$0"
  ${EndIf}

  ${IfNot} ${Silent}
    ${GetRoot} "$INSTDIR" $1
    ${If} $1 == ""
    ${OrIfNot} ${FileExists} "$1\*.*"
      StrCpy $INSTDIR "$LOCALAPPDATA\Programs\AuraPin"
    ${EndIf}
  ${EndIf}

  ; 若目标进程已在运行，静默结束旧进程防止覆盖失败
  nsExec::ExecToStack 'taskkill /F /IM AuraPin.exe'
  Pop $0
  Pop $1
  nsExec::ExecToStack 'taskkill /F /IM flameshot.exe'
  Pop $0
  Pop $1
FunctionEnd

Section "核心程序" SecCore
  SectionIn RO
  SetOutPath "$INSTDIR"

  File /r "${DIST_DIR}\*.*"

  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; 写入标准 Windows 添加/删除程序与 App Paths 注册表项
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "DisplayName" "${APP_DISPLAY}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE},0"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "URLInfoAbout" "https://github.com/WangDuo-qqhru/AuraPin"
  WriteRegStr HKCU "${UNINSTALL_REG_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTALL_REG_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_REG_KEY}" "NoRepair" 1

  SectionGetSize ${SecCore} $0
  WriteRegDWORD HKCU "${UNINSTALL_REG_KEY}" "EstimatedSize" $0

  WriteRegStr HKCU "${APP_PATHS_REG_KEY}" "" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKCU "${APP_PATHS_REG_KEY}" "Path" "$INSTDIR"

  IfSilent DoneShortcuts 0
  ${If} $OptStartMenu == 1
    CreateDirectory "$SMPROGRAMS\${APP_DISPLAY}"
    CreateShortCut "$SMPROGRAMS\${APP_DISPLAY}\${APP_DISPLAY}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
    CreateShortCut "$SMPROGRAMS\${APP_DISPLAY}\卸载 ${APP_DISPLAY}.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\Uninstall.exe" 0
  ${EndIf}

  ${If} $OptDesktop == 1
    CreateShortCut "$DESKTOP\${APP_DISPLAY}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  ${EndIf}

  ${If} $OptAutostart == 1
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "AuraPin" '"$INSTDIR\${APP_EXE}" --autostart'
  ${EndIf}
  DoneShortcuts:
SectionEnd

; 根据目录路径实时刷新实际安装目录预览、所需空间与目标盘可用空间（置于 SecCore 之后以引用 ${SecCore}）
Function UpdateSpaceLabel
  ${NSD_GetText} $HDirEdit $0
  Push "$0"
  Call NormalizeInstallDir
  Pop $6
  ${If} $6 != ""
    ${NSD_SetText} $HFinalDirLabel "实际安装目录：$6"
  ${Else}
    ${NSD_SetText} $HFinalDirLabel "实际安装目录：请输入或选择有效路径"
  ${EndIf}

  SectionGetSize ${SecCore} $R0
  IntOp $R1 $R0 / 1024
  ${If} $R1 < 1
    StrCpy $R1 "1"
  ${EndIf}

  ${GetRoot} "$6" $1
  StrCpy $2 ""
  ${If} $1 != ""
    ${DriveSpace} "$1\" "/D=F /S=M" $2
  ${EndIf}

  ${If} $2 != ""
    ${If} $2 >= 1024
      IntOp $3 $2 / 1024
      IntOp $4 $2 % 1024
      IntOp $4 $4 * 10
      IntOp $4 $4 / 1024
      StrCpy $5 "$3.$4 GB"
    ${Else}
      StrCpy $5 "$2 MB"
    ${EndIf}
    ${NSD_SetText} $HSpaceLabel "所需空间：约 $R1 MB   |   目标盘可用：$5"
  ${Else}
    ${NSD_SetText} $HSpaceLabel "所需空间：约 $R1 MB   |   目标盘可用：待选择有效盘符"
  ${EndIf}
FunctionEnd

Function OnDirTextChange
  Call UpdateSpaceLabel
FunctionEnd

Function OnBrowseDir
  ${NSD_GetText} $HDirEdit $0
  ${IfNot} ${FileExists} "$0\*.*"
    ${GetParent} "$0" $2
    ${If} ${FileExists} "$2\*.*"
      StrCpy $0 "$2"
    ${EndIf}
  ${EndIf}
  nsDialogs::SelectFolderDialog "选择 ${APP_DISPLAY} 安装目录或目标盘符" "$0"
  Pop $1
  ${If} $1 != "error"
  ${AndIf} $1 != ""
    Push "$1"
    Call NormalizeInstallDir
    Pop $2
    ${NSD_SetText} $HDirEdit "$2"
    Call UpdateSpaceLabel
  ${EndIf}
FunctionEnd

Function OptionsPageCreate
  !insertmacro MUI_HEADER_TEXT "安装位置与选项" "选择 ${APP_DISPLAY} 的安装文件夹并勾选快捷方式"

  nsDialogs::Create 1018
  Pop $DialogOptions
  ${If} $DialogOptions == error
    Abort
  ${EndIf}

  ; 主按钮修改为“立即安装”
  GetDlgItem $0 $HWNDPARENT 1
  SendMessage $0 ${WM_SETTEXT} 0 "STR:立即安装(&I)"

  ; 分区 1：安装目录设置
  ${NSD_CreateGroupBox} 0u 2u 100% 70u "安装位置"
  Pop $0

  ${NSD_CreateLabel} 10u 13u 278u 11u "选择目标盘符或目录，安装时将自动创建独立的 AuraPin 文件夹："
  Pop $0

  ${NSD_CreateText} 10u 26u 218u 14u "$INSTDIR"
  Pop $HDirEdit
  ${NSD_OnChange} $HDirEdit OnDirTextChange

  ${NSD_CreateButton} 234u 25u 54u 16u "浏览(&B)..."
  Pop $HBrowseBtn
  ${NSD_OnClick} $HBrowseBtn OnBrowseDir

  ${NSD_CreateLabel} 10u 44u 278u 11u ""
  Pop $HFinalDirLabel

  ${NSD_CreateLabel} 10u 57u 278u 10u ""
  Pop $HSpaceLabel

  ; 分区 2：快捷方式与启动选项（全宽显示，无截断）
  ${NSD_CreateGroupBox} 0u 75u 100% 63u "快捷方式与启动"
  Pop $0

  ${NSD_CreateCheckbox} 12u 88u 276u 13u "创建桌面快捷方式"
  Pop $HChkDesktop
  ${If} $OptDesktop == 1
    ${NSD_Check} $HChkDesktop
  ${EndIf}

  ${NSD_CreateCheckbox} 12u 103u 276u 13u "创建「开始」菜单快捷方式与卸载入口"
  Pop $HChkStartMenu
  ${If} $OptStartMenu == 1
    ${NSD_Check} $HChkStartMenu
  ${EndIf}

  ${NSD_CreateCheckbox} 12u 118u 276u 13u "开机自动启动（登录后在后台就绪截图与贴图热键）"
  Pop $HChkAutostart
  ${If} $OptAutostart == 1
    ${NSD_Check} $HChkAutostart
  ${EndIf}

  Call UpdateSpaceLabel
  nsDialogs::Show
FunctionEnd

Function OptionsPageLeave
  ${NSD_GetText} $HDirEdit $0
  Push "$0"
  Call NormalizeInstallDir
  Pop $0

  ${If} $0 == ""
    MessageBox MB_ICONEXCLAMATION|MB_OK "安装目录不能为空，请选择有效的安装盘符或文件夹。"
    Abort
  ${EndIf}

  ${GetRoot} "$0" $1
  ${If} $1 == ""
  ${OrIfNot} ${FileExists} "$1\*.*"
    MessageBox MB_ICONEXCLAMATION|MB_OK "请选择有效的本地磁盘路径（例如 D:\AuraPin），安装程序会自动建立独立的 AuraPin 文件夹。"
    Abort
  ${EndIf}

  ${NSD_SetText} $HDirEdit "$0"
  StrCpy $INSTDIR "$0"

  ${NSD_GetState} $HChkDesktop $OptDesktop
  ${NSD_GetState} $HChkStartMenu $OptStartMenu
  ${NSD_GetState} $HChkAutostart $OptAutostart
FunctionEnd

Function un.onInit
  nsExec::ExecToStack 'taskkill /F /IM AuraPin.exe'
  Pop $0
  Pop $1
  nsExec::ExecToStack 'taskkill /F /IM flameshot.exe'
  Pop $0
  Pop $1
FunctionEnd

Section "Uninstall"
  Delete "$DESKTOP\${APP_DISPLAY}.lnk"
  Delete "$SMPROGRAMS\${APP_DISPLAY}\${APP_DISPLAY}.lnk"
  Delete "$SMPROGRAMS\${APP_DISPLAY}\卸载 ${APP_DISPLAY}.lnk"
  RMDir "$SMPROGRAMS\${APP_DISPLAY}"

  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "AuraPin"
  DeleteRegKey HKCU "${APP_PATHS_REG_KEY}"
  DeleteRegKey HKCU "${UNINSTALL_REG_KEY}"

  !ifdef UNINSTALL_MANIFEST
    !include "${UNINSTALL_MANIFEST}"
  !else
    !error "UNINSTALL_MANIFEST must be provided by build-installer.ps1"
  !endif

  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
