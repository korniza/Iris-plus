; The Windows installer, lifted from SSTVAE. Driven by tools/make_installer.sh:
;
;   makensis -DVERSION=x.y.z -DSRCDIR=<staged tree> -DOUTFILE=<setup.exe> installer.nsi
;
; NSIS rather than WiX: what is installed is "whatever windeployqt decided",
; which changes with the Qt version, so the honest description is a
; directory (File /r), not an MSI component list. Per-machine, so admin.

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\QRQ-Delta HF"

!ifndef VERSION
  !error "VERSION is required (see tools/make_installer.sh)"
!endif
; VERSION's x.y.z without a pre-release suffix: VIProductVersion takes numbers only.
!ifndef VERSION_CORE
  !error "VERSION_CORE is required (see tools/make_installer.sh)"
!endif
!ifndef SRCDIR
  !error "SRCDIR is required (see tools/make_installer.sh)"
!endif
!ifndef OUTFILE
  !error "OUTFILE is required (see tools/make_installer.sh)"
!endif

; The Start Menu entry opens the GUI when the build has one; a host-only
; build gets a shortcut that opens a console running qrq-delta-hf-host.
!if /FileExists "${SRCDIR}\qrq-delta-hf-gui.exe"
  !define MAINEXE "qrq-delta-hf-gui.exe"
!else
  !define MAINEXE "qrq-delta-hf-host.exe"
!endif
; The FM profile's GUI, when the package holds it (tools/package_app.sh): its own shortcut.
!if /FileExists "${SRCDIR}\qrq-delta.exe"
  !define FMEXE "qrq-delta.exe"
!endif

Name "QRQ-Delta HF ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\QRQ-Delta HF"
InstallDirRegKey HKLM "Software\QRQ-Delta HF" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

VIProductVersion "${VERSION_CORE}.0"
; Same placeholder publisher as qrq-delta.rc.in; both must match the signing
; certificate's subject once there is one.
VIAddVersionKey "CompanyName" "QRQ-Delta"
VIAddVersionKey "ProductName" "QRQ-Delta HF"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION_CORE}.0"
VIAddVersionKey "FileDescription" "QRQ-Delta installer"

!define MUI_ICON "${__FILEDIR__}\qrq-delta.ico"
!define MUI_UNICON "${__FILEDIR__}\qrq-delta.ico"
!define MUI_ABORTWARNING

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
; The uninstaller removes $INSTDIR recursively, so the install folder is always
; one of ours: a picked "C:\Tools" becomes "C:\Tools\QRQ-Delta HF".
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE DirLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
; Launched through explorer.exe so the app gets the user's token, not this
; elevated installer's (SSTVAE: wrong LOCALAPPDATA, UIPI-blocked drops).
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Run QRQ-Delta HF"
!define MUI_FINISHPAGE_RUN_FUNCTION LaunchAsUser
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Function DirLeave
  StrCpy $0 $INSTDIR 13 -13  ; the length of "\QRQ-Delta HF"
  StrCmp $0 "\QRQ-Delta HF" +2
  StrCpy $INSTDIR "$INSTDIR\QRQ-Delta HF"
FunctionEnd

Section "QRQ-Delta (required)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  ; `\*`, not `\*.*`: the latter skips files without an extension.
  ; The marker makes a portable copy keep its logs beside the program (app/log_dir.cpp).
  File /r /x qrq-delta-hf-portable "${SRCDIR}\*"

  WriteRegStr HKLM "Software\QRQ-Delta HF" "InstallDir" "$INSTDIR"

  CreateDirectory "$SMPROGRAMS\QRQ-Delta HF"
  CreateShortcut "$SMPROGRAMS\QRQ-Delta HF\QRQ-Delta HF.lnk" "$INSTDIR\${MAINEXE}"
  CreateShortcut "$SMPROGRAMS\QRQ-Delta HF\Uninstall QRQ-Delta HF.lnk" "$INSTDIR\uninstall.exe"
!ifdef FMEXE
  CreateShortcut "$SMPROGRAMS\QRQ-Delta HF\QRQ-Delta.lnk" "$INSTDIR\${FMEXE}"
!endif

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "QRQ-Delta HF"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${MAINEXE}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "QRQ-Delta"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKLM "${UNINST_KEY}" "EstimatedSize" "$0"

  WriteUninstaller "$INSTDIR\uninstall.exe"
SectionEnd

Section /o "Desktop shortcut" SecDesktop
  CreateShortcut "$DESKTOP\QRQ-Delta HF.lnk" "$INSTDIR\${MAINEXE}"
!ifdef FMEXE
  CreateShortcut "$DESKTOP\QRQ-Delta.lnk" "$INSTDIR\${FMEXE}"
!endif
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "The application, Qt and Hamlib."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "A desktop shortcut as well as the Start Menu entry."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "QRQ-Delta needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function LaunchAsUser
  SetOutPath "$INSTDIR"
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\${MAINEXE}"'
FunctionEnd

Section "Uninstall"
  SetRegView 64
  Delete "$DESKTOP\QRQ-Delta HF.lnk"
  Delete "$DESKTOP\QRQ-Delta.lnk"
  Delete "$SMPROGRAMS\QRQ-Delta HF\QRQ-Delta HF.lnk"
  Delete "$SMPROGRAMS\QRQ-Delta HF\QRQ-Delta.lnk"
  Delete "$SMPROGRAMS\QRQ-Delta HF\Uninstall QRQ-Delta HF.lnk"
  RMDir "$SMPROGRAMS\QRQ-Delta HF"
  ; Guarded: an empty $INSTDIR would make this delete the drive root.
  ${If} $INSTDIR != ""
    RMDir /r "$INSTDIR"
  ${EndIf}
  DeleteRegKey HKLM "${UNINST_KEY}"
  DeleteRegKey HKLM "Software\QRQ-Delta HF"
SectionEnd
