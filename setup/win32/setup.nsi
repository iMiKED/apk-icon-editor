!include MUI2.nsh
!include FileFunc.nsh
!include nsProcess.nsh

!define APPNAME "APK Icon Editor Reborn"
!define COMPANYNAME "Alexander Gorishnyak / iMiKED"
!define VERSIONMAJOR 3
!define VERSIONMINOR 0
!define VERSIONPATCH 7
!define VERSION "${VERSIONMAJOR}.${VERSIONMINOR}.${VERSIONPATCH}"
!define VERSIONDISPLAY "${VERSION}"
!define ABOUTURL "https://github.com/iMiKED/apk-icon-editor"
!define UPDATEURL "https://github.com/iMiKED/apk-icon-editor/releases"
!define EXE "$INSTDIR\apk-icon-editor-reborn.exe"

Name "${APPNAME} v${VERSIONDISPLAY}"
OutFile "apk-icon-editor-reborn_${VERSIONDISPLAY}.exe"
InstallDir "$PROGRAMFILES\${APPNAME}"
InstallDirRegKey HKCU "Software\apk-icon-editor-reborn" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

!define MUI_ICON "..\..\res\icons\win32\icon.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "gfx\welcome.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "gfx\header.bmp"

# Before Install:

Function .onInit
	${nsProcess::FindProcess} "apk-icon-editor-reborn.exe" $R0
	${If} $R0 == 0
		MessageBox MB_YESNO "${APPNAME} is currently running. Close?" IDYES close IDNO abort
	${Else}
		Goto continue
	${EndIf}
abort:
	MessageBox MB_OK "${APPNAME} needs to be closed before installation."
	Abort
close:
	${nsProcess::KillProcess} "apk-icon-editor-reborn.exe" $R5
continue:
FunctionEnd

# Before Uninstall:

Function un.onInit
	${nsProcess::FindProcess} "apk-icon-editor-reborn.exe" $R0
	${If} $R0 == 0
		MessageBox MB_YESNO "${APPNAME} is currently running. Close?" IDYES close IDNO abort
	${Else}
		Goto continue
	${EndIf}
abort:
	MessageBox MB_OK "${APPNAME} needs to be closed before uninstalling."
	Abort
close:
	${nsProcess::KillProcess} "apk-icon-editor-reborn.exe" $R5
continue:
FunctionEnd

# Installer Pages:

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

# Uninstaller Pages:

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_COMPONENTS
!insertmacro MUI_UNPAGE_INSTFILES

# Setup Language:

!insertmacro MUI_LANGUAGE "English"

### INSTALL ###

Section
	SetOutPath "$INSTDIR"
	File /r /x "*.manifest" /x "*.bak" "..\..\bin\win64\"
	SetOutPath "$INSTDIR\gfx"
	File "..\..\res\icons\win32\icon.ico"
	WriteUninstaller "$INSTDIR\uninstall.exe"
	SetOutPath "$INSTDIR"
	CreateShortCut "$SMPROGRAMS\${APPNAME}.lnk" ${EXE} "" "" "" "" "" "${APPNAME} v${VERSIONDISPLAY}"
	${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
	IntFmt $0 "0x%08X" $0
	WriteRegStr HKCU "Software\apk-icon-editor-reborn" "InstallDir" "$INSTDIR"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "DisplayName" "${APPNAME}"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "DisplayVersion" "${VERSIONDISPLAY}"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "DisplayIcon" "$\"$INSTDIR\gfx\icon.ico$\""
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "UninstallString" "$\"$INSTDIR\uninstall.exe$\""
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "Publisher" "${COMPANYNAME}"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "URLInfoAbout" "${ABOUTURL}"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "URLUpdateInfo" "${UPDATEURL}"
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "VersionMajor" "${VERSIONMAJOR}"
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "VersionMinor" "${VERSIONMINOR}"
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "NoModify" 1
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "NoRepair" 1
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "EstimatedSize" "$0"
SectionEnd

Section "Desktop Shortcut" SEC_DESKTOP
	SetOutPath "$INSTDIR"
	CreateShortCut "$DESKTOP\${APPNAME}.lnk" ${EXE} "" "" "" "" "" "${APPNAME} v${VERSIONDISPLAY}"
SectionEnd

Section "Associate APK" SEC_ASSOCIATE
	WriteRegStr HKCU "Software\Classes\apk-icon-editor-reborn.apk\DefaultIcon" "" "${EXE},1"
	WriteRegStr HKCU "Software\Classes\apk-icon-editor-reborn.apk\Shell\Open\Command" "" "${EXE} $\"%1$\""
	WriteRegStr HKCU "Software\Classes\.apk" "" "apk-icon-editor-reborn.apk"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
	!insertmacro MUI_DESCRIPTION_TEXT ${SEC_DESKTOP} "Create $\"${APPNAME}$\" desktop shortcut."
	!insertmacro MUI_DESCRIPTION_TEXT ${SEC_ASSOCIATE} "Associate APK files with $\"${APPNAME}$\"."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

### UNINSTALL ###

Section "-un.Uninstall"
	Delete "${EXE}"
	Delete "$INSTDIR\apk-icon-editor-reborn.visualelementsmanifest.xml"
	Delete "$INSTDIR\authors.txt"
	Delete "$INSTDIR\android-api.ini"
	Delete "$INSTDIR\icon-size-presets.json"
	Delete "$INSTDIR\devices.json"
	Delete "$INSTDIR\faq.txt"
	Delete "$INSTDIR\versions.txt"
	Delete "$INSTDIR\Qt5Core.dll"
	Delete "$INSTDIR\Qt5Gui.dll"
	Delete "$INSTDIR\Qt5Network.dll"
	Delete "$INSTDIR\Qt5Widgets.dll"
	Delete "$INSTDIR\Qt5WinExtras.dll"
	Delete "$INSTDIR\Qt5Xml.dll"
	Delete "$INSTDIR\icudt51.dll"
	Delete "$INSTDIR\icuin51.dll"
	Delete "$INSTDIR\icuuc51.dll"
	Delete "$INSTDIR\libeay32.dll"
	Delete "$INSTDIR\msvcp100.dll"
	Delete "$INSTDIR\msvcr100.dll"
	Delete "$INSTDIR\ssleay32.dll"
	Delete "$INSTDIR\zipalign.exe"
	Delete "$INSTDIR\apktool.jar"
	Delete "$INSTDIR\gfx\icon.ico"
	Delete "$INSTDIR\gfx\devices\amazon.png"
	Delete "$INSTDIR\gfx\devices\android.png"
	Delete "$INSTDIR\gfx\devices\blackberry.png"
	Delete "$INSTDIR\gfx\tiles\70x70.png"
	Delete "$INSTDIR\gfx\tiles\150x150.png"
	Delete "$INSTDIR\imageformats\qgif.dll"
	Delete "$INSTDIR\imageformats\qico.dll"
	Delete "$INSTDIR\imageformats\qjpeg.dll"
	Delete "$INSTDIR\imageformats\qwebp.dll"
	Delete "$INSTDIR\lang\apk-icon-editor.de.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.el.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.es.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.fr.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.hu.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.it.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.nl.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.pt.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.ro.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.ru.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.tr.qm"
	Delete "$INSTDIR\lang\apk-icon-editor.zh.qm"
	Delete "$INSTDIR\lang\qt.de.qm"
	Delete "$INSTDIR\lang\qt.es.qm"
	Delete "$INSTDIR\lang\qt.fr.qm"
	Delete "$INSTDIR\lang\qt.hu.qm"
	Delete "$INSTDIR\lang\qt.it.qm"
	Delete "$INSTDIR\lang\qt.pt.qm"
	Delete "$INSTDIR\lang\qt.ru.qm"
	Delete "$INSTDIR\lang\qt.zh.qm"
	Delete "$INSTDIR\lang\flag.de.png"
	Delete "$INSTDIR\lang\flag.el.png"
	Delete "$INSTDIR\lang\flag.en.png"
	Delete "$INSTDIR\lang\flag.es.png"
	Delete "$INSTDIR\lang\flag.fr.png"
	Delete "$INSTDIR\lang\flag.hu.png"
	Delete "$INSTDIR\lang\flag.it.png"
	Delete "$INSTDIR\lang\flag.nl.png"
	Delete "$INSTDIR\lang\flag.pt.png"
	Delete "$INSTDIR\lang\flag.ro.png"
	Delete "$INSTDIR\lang\flag.ru.png"
	Delete "$INSTDIR\lang\flag.tr.png"
	Delete "$INSTDIR\lang\flag.zh.png"
	Delete "$INSTDIR\licenses\android.txt"
	Delete "$INSTDIR\licenses\apk-icon-editor.txt"
	Delete "$INSTDIR\licenses\apktool.txt"
	Delete "$INSTDIR\licenses\opensans.txt"
	Delete "$INSTDIR\licenses\simplecrypt.txt"
	Delete "$INSTDIR\licenses\zipalign.txt"
	Delete "$INSTDIR\platforms\qwindows.dll"
	Delete "$INSTDIR\signer\apksigner.jar"
	Delete "$INSTDIR\signer\certificate.pem"
	Delete "$INSTDIR\signer\key.pk8"
	Delete "$INSTDIR\signer\signapk.jar"
	Delete "$INSTDIR\uninstall.exe"
	# Previous versions
	Delete "$INSTDIR\7za.exe"
	Delete "$INSTDIR\aapt.exe"
	Delete "$INSTDIR\libGLESv2.dll"
	Delete "$INSTDIR\libEGL.dll"
	Delete "$INSTDIR\licenses\7za.txt"
	Delete "$INSTDIR\licenses\aapt.txt"
	Delete "$INSTDIR\licenses\quazip.txt"
	Delete "$PROFILE\apktool\framework\1.apk"
	RMDir "$PROFILE\apktool\framework"
	RMDir "$PROFILE\apktool"
	# Previous versions END
	RMDir "$INSTDIR\gfx\tiles"
	RMDir "$INSTDIR\gfx\devices"
	RMDir "$INSTDIR\gfx"
	RMDir "$INSTDIR\imageformats"
	RMDir "$INSTDIR\lang"
	RMDir "$INSTDIR\licenses"
	RMDir "$INSTDIR\platforms"
	RMDir "$INSTDIR\signer"
	RMDir "$INSTDIR"
	Delete "$DESKTOP\${APPNAME}.lnk"
	Delete "$SMPROGRAMS\${APPNAME}.lnk"
	DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}"
	DeleteRegKey HKCU "Software\apk-icon-editor-reborn"
SectionEnd

Section "un.Remove settings" SEC_DELETE
	RMDir /r "$APPDATA\apk-icon-editor-reborn"
	RMDir /r "$TEMP\apk-icon-editor-reborn"
	DeleteRegKey HKCU "Software\Classes\apk-icon-editor-reborn.apk"
	DeleteRegKey HKCU "Software\Classes\.apk"
SectionEnd

!insertmacro MUI_UNFUNCTION_DESCRIPTION_BEGIN
	!insertmacro MUI_DESCRIPTION_TEXT ${SEC_DELETE} "Remove $\"${APPNAME}$\" configuration files, user data and temporary information."
!insertmacro MUI_UNFUNCTION_DESCRIPTION_END
