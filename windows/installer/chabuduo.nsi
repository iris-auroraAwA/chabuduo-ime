Unicode True
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

!define APP_NAME "差不多输入法"
!define APP_VERSION "1.2.0"
!define APP_PUBLISHER "ChabuduoIME"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChabuduoIME"

Name "${APP_NAME} ${APP_VERSION}"
OutFile "..\build\ChabuduoIME-Setup-${APP_VERSION}.exe"
InstallDir "$PROGRAMFILES64\ChabuduoIME"
InstallDirRegKey HKLM "${UNINST_KEY}" "InstallLocation"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

!define MUI_ICON "icon.ico"
!define MUI_UNICON "icon.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_TITLE "差不多输入法安装完成"
!define MUI_FINISHPAGE_TEXT "差不多输入法已安装并自动添加到语言栏。$\r$\n$\r$\n使用方法：$\r$\n1. 按 Win + 空格 切换到「差不多输入法」；$\r$\n2. 输入拼音，空格或数字选词。$\r$\n$\r$\n如果切换列表里没有，打开「差不多输入法设置」点「启用输入法」，或注销后重试。$\r$\n$\r$\n打对是意外，改错是常态。"
!define MUI_FINISHPAGE_RUN "$INSTDIR\chabuduo-settings.exe"
!define MUI_FINISHPAGE_RUN_TEXT "打开差不多输入法设置"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "差不多输入法仅支持 64 位 Windows 10 / 11。"
    Abort
  ${EndIf}
FunctionEnd

Section "Install"
  SetRegView 64
  SetOutPath "$INSTDIR"
  File "..\build\ChabuduoTSF.dll"
  File "..\build\chabuduo-login.exe"
  File "..\build\chabuduo-settings.exe"
  File "..\build\icon.ico"
  File "..\..\core\dict\chabuduo.dict.tsv"
  File "..\..\core\dict\chabuduo.rules.tsv"
  File "license.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; 开始菜单快捷方式（云端登录入口已隐藏，仅保留设置）
  CreateDirectory "$SMPROGRAMS\差不多输入法"
  CreateShortcut "$SMPROGRAMS\差不多输入法\差不多输入法设置.lnk" "$INSTDIR\chabuduo-settings.exe"
  ; 清理旧版本留下的「云同步登录」快捷方式
  Delete "$SMPROGRAMS\差不多输入法\云同步登录.lnk"

  ; 注册 TSF 文本服务（安装包是 32 位进程，用 Sysnative 调 64 位 regsvr32）
  ExecWait '"$WINDIR\Sysnative\regsvr32.exe" /s "$INSTDIR\ChabuduoTSF.dll"'

  ; 安装后自动启用：添加到语言栏（写 InputMethodTips + SortOrder + EnableLanguageProfile）
  ExecWait '"$INSTDIR\chabuduo-settings.exe" --enable'

  ; 默认设置：档位 1（差不多）、开启「越用越不懂你」
  WriteRegDWORD HKCU "Software\ChabuduoIME" "Level" 1
  WriteRegDWORD HKCU "Software\ChabuduoIME" "Smart" 1

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\icon.ico"
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetRegView 64
  ExecWait '"$WINDIR\Sysnative\regsvr32.exe" /s /u "$INSTDIR\ChabuduoTSF.dll"'
  Delete /REBOOTOK "$INSTDIR\ChabuduoTSF.dll"
  Delete /REBOOTOK "$INSTDIR\chabuduo-login.exe"
  Delete /REBOOTOK "$INSTDIR\chabuduo-settings.exe"
  Delete "$SMPROGRAMS\差不多输入法\差不多输入法设置.lnk"
  Delete "$SMPROGRAMS\差不多输入法\云同步登录.lnk"
  RMDir "$SMPROGRAMS\差不多输入法"
  Delete "$INSTDIR\icon.ico"
  Delete "$INSTDIR\chabuduo.dict.tsv"
  Delete "$INSTDIR\chabuduo.rules.tsv"
  Delete "$INSTDIR\license.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINST_KEY}"
  DeleteRegKey HKCU "Software\ChabuduoIME"
SectionEnd
