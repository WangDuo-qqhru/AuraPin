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
BrandingText "${APP_DISPLAY} · 本地离线版"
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
!define MUI_WELCOMEPAGE_TEXT "${APP_DISPLAY} 是一款轻量、零广告、完全本地离线运行的屏幕捕捉与桌面贴图工具。$\r$\n$\r$\n核心能力：$\r$\n  •  窗口/控件智能吸附截图与像素放大镜$\r$\n  •  剪贴板图像、颜色、文本与文件悬浮贴图$\r$\n  •  内置离线 RapidOCR 文字识别与长截图、录屏 GIF$\r$\n$\r$\n点击 [下一步] 选择安装位置并完成快捷选项配置。"

!define MUI_FINISHPAGE_TITLE "${APP_DISPLAY} 安装完成"
!define MUI_FINISHPAGE_TEXT "${APP_DISPLAY} 已成功安装到您的计算机。$\r$\n$\r$\n首次启动将自动展示 4 步通透液态玻璃新手引导，帮助您快速体验智能吸附截图、多类型贴图、本地 OCR 与原生高清录屏；您也可随时通过系统托盘或全局快捷键（默认 Ctrl+1 截图 / Ctrl+2 贴图）唤起使用。"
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
Var HSpaceLabel
Var HChkDesktop
Var HChkStartMenu
Var HChkAutostart

Var OptDesktop
Var OptStartMenu
Var OptAutostart

Function .onInit
  IfSilent 0 +4
    StrCpy $OptDesktop 0
    StrCpy $OptStartMenu 0
    StrCpy $OptAutostart 0
    Goto +4
  StrCpy $OptDesktop 1
  StrCpy $OptStartMenu 1
  StrCpy $OptAutostart 0

  ; 若目标进程已在运行，静默结束旧进程防止覆盖失败
  nsExec::ExecToStack 'taskkill /F /IM AuraPin.exe'
  Pop $0
  Pop $1
  nsExec::ExecToStack 'taskkill /F /IM flameshot.exe'
  Pop $0
  Pop $1
FunctionEnd

Section "核心程序与本地离线引擎" SecCore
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

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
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

; 根据目录路径实时刷新所需空间与目标盘可用空间（置于 SecCore 之后以引用 ${SecCore}）
Function UpdateSpaceLabel
  ${NSD_GetText} $HDirEdit $0
  SectionGetSize ${SecCore} $R0
  IntOp $R1 $R0 / 1024
  ${If} $R1 < 1
    StrCpy $R1 "1"
  ${EndIf}

  ${GetRoot} "$0" $1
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
  nsDialogs::SelectFolderDialog "选择 ${APP_DISPLAY} 安装目录" "$0"
  Pop $1
  ${If} $1 != "error"
  ${AndIf} $1 != ""
    ${NSD_SetText} $HDirEdit "$1"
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
  ${NSD_CreateGroupBox} 0u 2u 100% 62u "安装位置"
  Pop $0

  ${NSD_CreateLabel} 10u 16u 278u 12u "将把 ${APP_DISPLAY} 及本地离线引擎安装到以下目录："
  Pop $0

  ${NSD_CreateText} 10u 31u 218u 14u "$INSTDIR"
  Pop $HDirEdit
  ${NSD_OnChange} $HDirEdit OnDirTextChange

  ${NSD_CreateButton} 234u 30u 54u 16u "浏览(&B)..."
  Pop $HBrowseBtn
  ${NSD_OnClick} $HBrowseBtn OnBrowseDir

  ${NSD_CreateLabel} 10u 49u 278u 11u ""
  Pop $HSpaceLabel

  ; 分区 2：快捷方式与启动选项（全宽显示，无截断）
  ${NSD_CreateGroupBox} 0u 72u 100% 64u "快捷方式与启动"
  Pop $0

  ${NSD_CreateCheckbox} 12u 87u 276u 13u "创建桌面快捷方式"
  Pop $HChkDesktop
  ${If} $OptDesktop == 1
    ${NSD_Check} $HChkDesktop
  ${EndIf}

  ${NSD_CreateCheckbox} 12u 103u 276u 13u "创建「开始」菜单快捷方式与卸载入口"
  Pop $HChkStartMenu
  ${If} $OptStartMenu == 1
    ${NSD_Check} $HChkStartMenu
  ${EndIf}

  ${NSD_CreateCheckbox} 12u 119u 276u 13u "开机自动启动（登录后在后台就绪截图与贴图热键）"
  Pop $HChkAutostart
  ${If} $OptAutostart == 1
    ${NSD_Check} $HChkAutostart
  ${EndIf}

  Call UpdateSpaceLabel
  nsDialogs::Show
FunctionEnd

Function OptionsPageLeave
  ${NSD_GetText} $HDirEdit $0

  ; 去除首尾空白
  StrCpy $1 ""
  LoopTrimLeft:
    StrCpy $2 $0 1
    ${If} $2 == " "
    ${OrIf} $2 == "$\t"
      StrCpy $0 $0 "" 1
      Goto LoopTrimLeft
    ${EndIf}
  LoopTrimRight:
    StrLen $2 $0
    ${If} $2 > 0
      IntOp $3 $2 - 1
      StrCpy $4 $0 1 $3
      ${If} $4 == " "
      ${OrIf} $4 == "$\t"
        StrCpy $0 $0 $3
        Goto LoopTrimRight
      ${EndIf}
    ${EndIf}

  ${If} $0 == ""
    MessageBox MB_ICONEXCLAMATION|MB_OK "安装目录不能为空，请选择有效的安装文件夹。"
    Abort
  ${EndIf}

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

  RMDir /r "$INSTDIR"
SectionEnd
