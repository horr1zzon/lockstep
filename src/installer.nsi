; Lockstep | by horr1zzon - установщик (NSIS 3)
; С 2.5.0 программа называется Lockstep (раньше - Arc Sync): своя папка, exe, ярлыки и автозапуск.
; При обновлении со старой версии настройки переносятся, а все следы Arc Sync убираются.
Unicode true
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!define APPNAME "Lockstep"
!define APPFULL "Lockstep | by horr1zzon"
!define VERSION "2.8.4"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Lockstep"
!define OLDUNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ArcSync"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"

Name "${APPFULL}"
Caption "$(capt)"
OutFile "Lockstep-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\Lockstep"
InstallDirRegKey HKCU "Software\Lockstep" "InstallDir"
Var HadDesk  ; был ли ярлык на рабочем столе (Lockstep или Arc Sync) до установки (1/0)
Var HadRun   ; был ли автозапуск (Lockstep или Arc Sync)
Var ArcDir   ; папка установленного Arc Sync (если был) - переносим из нее и удаляем

; после тихого обновления (из программы) - запустить новую версию.
; /splash - обновлялись из заставки: новая версия снова показывает свою заставку (уже без обновлений - обычный запуск)
Function .onInstSuccess
  ${If} ${Silent}
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/splash" $1
    ${If} ${Errors}
      Exec '"$INSTDIR\Lockstep.exe" --nosplash'
    ${Else}
      Exec '"$INSTDIR\Lockstep.exe"'
    ${EndIf}
  ${EndIf}
FunctionEnd

Function .onInit
  ; где стоял Arc Sync: из реестра, иначе стандартные папки
  ReadRegStr $ArcDir HKCU "Software\ArcSync" "InstallDir"
  ${If} $ArcDir == ""
  ${OrIfNot} ${FileExists} "$ArcDir\ArcSync.exe"
    StrCpy $ArcDir ""
    ${If} ${FileExists} "$LOCALAPPDATA\Programs\ArcSync by horr1zzon\ArcSync.exe"
      StrCpy $ArcDir "$LOCALAPPDATA\Programs\ArcSync by horr1zzon"
    ${ElseIf} ${FileExists} "$LOCALAPPDATA\Programs\ArcSync\ArcSync.exe"
      StrCpy $ArcDir "$LOCALAPPDATA\Programs\ArcSync"
    ${EndIf}
  ${EndIf}
FunctionEnd
RequestExecutionLevel user          ; без прав администратора и без UAC
BrandingText "Cadenta Studio · by horr1zzon"

VIProductVersion "2.8.4.12"
VIAddVersionKey "ProductName" "Lockstep"
VIAddVersionKey "CompanyName" "Cadenta Studio"
VIAddVersionKey "FileDescription" "Lockstep Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "horr1zzon, Cadenta Studio"

!define MUI_ICON "arcsync.ico"
!define MUI_UNICON "arcsync.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_WELCOMEPAGE_TITLE "$(wTitle)"
!define MUI_WELCOMEPAGE_TEXT "$(wText)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Lockstep.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(fRun)"
!define MUI_FINISHPAGE_TEXT "$(fText)"

!insertmacro MUI_PAGE_WELCOME
!define MUI_LICENSEPAGE_CHECKBOX
!define MUI_LICENSEPAGE_CHECKBOX_TEXT "$(lCheck)"
!define MUI_PAGE_HEADER_TEXT "$(lHead)"
!define MUI_PAGE_HEADER_SUBTEXT "$(lSub)"
!define MUI_LICENSEPAGE_TEXT_TOP "$(lTop)"
!define MUI_LICENSEPAGE_TEXT_BOTTOM "$(lBottom)"
!insertmacro MUI_PAGE_LICENSE "$(licFile)"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
; язык установщика - по языку Windows (GetUserDefaultUILanguage): русский на русской системе, иначе английский (первый в списке)
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Russian"

LicenseLangString licFile ${LANG_ENGLISH} "license_en.txt"
LicenseLangString licFile ${LANG_RUSSIAN} "license_ru.txt"
LangString capt ${LANG_ENGLISH} "${APPFULL} Setup"
LangString capt ${LANG_RUSSIAN} "${APPFULL} - установка"
LangString wTitle ${LANG_ENGLISH} "Lockstep Setup"
LangString wTitle ${LANG_RUSSIAN} "Установка Lockstep"
LangString wText ${LANG_ENGLISH} "LOCKSTEP (formerly Arc Sync) is an overlay timer for starting raids at the same time in Arc Raiders, with a friends list.$\r$\n$\r$\nEveryone running the overlay sees the same seconds: time is synced with precise NTP servers.$\r$\n$\r$\nSign-in with Steam or Discord is required. The program never sees your password.$\r$\n$\r$\nIf the overlay is not visible over the game, switch the game to $\"Borderless window$\" mode.$\r$\n$\r$\nHave good raids."
LangString wText ${LANG_RUSSIAN} "LOCKSTEP (раньше - Arc Sync) - оверлей-таймер для одновременного старта рейдов в Arc Raiders, со списком друзей.$\r$\n$\r$\nСекунды у всех, кто запустил оверлей, идут синхронно: время сверяется с точными NTP-серверами.$\r$\n$\r$\nДля работы нужен вход через Steam или Discord - пароль программа не видит.$\r$\n$\r$\nЕсли оверлей не виден поверх игры, включите в игре режим $\"Оконный без рамки$\" (Borderless).$\r$\n$\r$\nПриятной игры и успешных рейдов!"
LangString fRun ${LANG_ENGLISH} "Run Lockstep"
LangString fRun ${LANG_RUSSIAN} "Запустить Lockstep"
LangString fText ${LANG_ENGLISH} "Lockstep is installed.$\r$\n$\r$\nCtrl+Alt+O - settings (keys, start second, size, opacity, theme)$\r$\nCtrl+Alt+L - lock/unlock the overlay$\r$\nCtrl+Alt+H - hide/show$\r$\nCtrl+Alt+Q - exit$\r$\n$\r$\nMenu: right-click the tray icon."
LangString fText ${LANG_RUSSIAN} "Lockstep установлен.$\r$\n$\r$\nCtrl+Alt+O - настройки (клавиши, секунда старта, размер, прозрачность, тема)$\r$\nCtrl+Alt+L - закрепить/открепить оверлей$\r$\nCtrl+Alt+H - скрыть/показать$\r$\nCtrl+Alt+Q - выход$\r$\n$\r$\nМеню - правой кнопкой по значку в трее."
LangString lCheck ${LANG_ENGLISH} "I accept the terms of the user agreement"
LangString lCheck ${LANG_RUSSIAN} "Я принимаю условия пользовательского соглашения"
LangString lHead ${LANG_ENGLISH} "User Agreement"
LangString lHead ${LANG_RUSSIAN} "Пользовательское соглашение"
LangString lSub ${LANG_ENGLISH} "Please read the terms before installing Lockstep."
LangString lSub ${LANG_RUSSIAN} "Прочитайте условия перед установкой Lockstep."
LangString lTop ${LANG_ENGLISH} "Scroll down to read the whole agreement."
LangString lTop ${LANG_RUSSIAN} "Прокрутите текст, чтобы прочитать соглашение полностью."
LangString lBottom ${LANG_ENGLISH} "To continue, accept the terms of the agreement."
LangString lBottom ${LANG_RUSSIAN} "Чтобы продолжить, отметьте согласие с условиями."
LangString sDesk ${LANG_ENGLISH} "Desktop shortcut"
LangString sDesk ${LANG_RUSSIAN} "Ярлык на рабочем столе"
LangString sRun ${LANG_ENGLISH} "Start with Windows"
LangString sRun ${LANG_RUSSIAN} "Запускать вместе с Windows"
LangString dMain ${LANG_ENGLISH} "The program itself (required)."
LangString dMain ${LANG_RUSSIAN} "Сама программа (обязательно)."
LangString dDesk ${LANG_ENGLISH} "Lockstep icon on the desktop."
LangString dDesk ${LANG_RUSSIAN} "Значок Lockstep на рабочем столе."
LangString dRun ${LANG_ENGLISH} "The overlay will start when you sign in to Windows."
LangString dRun ${LANG_RUSSIAN} "Оверлей будет запускаться при входе в Windows."
LangString lnkSet ${LANG_ENGLISH} "Lockstep Settings"
LangString lnkSet ${LANG_RUSSIAN} "Настройки Lockstep"
LangString lnkUn ${LANG_ENGLISH} "Uninstall Lockstep"
LangString lnkUn ${LANG_RUSSIAN} "Удалить Lockstep"


Section "Lockstep" SecMain
  SectionIn RO
  nsExec::Exec 'taskkill /IM ArcSync.exe /F'
  nsExec::Exec 'taskkill /IM Lockstep.exe /F'
  Sleep 400
  SetOutPath "$INSTDIR"

  ; ярлык на рабочем столе и автозапуск: были ли (у Lockstep или у Arc Sync)
  StrCpy $HadDesk 0
  ${If} ${FileExists} "$DESKTOP\Lockstep.lnk"
  ${OrIf} ${FileExists} "$DESKTOP\Arc Sync.lnk"
    StrCpy $HadDesk 1
  ${EndIf}
  StrCpy $HadRun 0
  ReadRegStr $0 HKCU "${RUNKEY}" "Lockstep"
  ReadRegStr $1 HKCU "${RUNKEY}" "ArcSync"
  ${If} $0 != ""
  ${OrIf} $1 != ""
    StrCpy $HadRun 1
  ${EndIf}

  ; --- переезд с Arc Sync: настройки и лог - в новую папку, все старое - удалить ---
  ${If} $ArcDir != ""
  ${AndIf} $ArcDir != $INSTDIR
    ${IfNot} ${FileExists} "$INSTDIR\config.ini"
      CopyFiles /SILENT "$ArcDir\config.ini" "$INSTDIR"
    ${EndIf}
    Delete "$ArcDir\ArcSync.exe"
    Delete "$ArcDir\arcsync.ico"
    Delete "$ArcDir\Unbounded-OFL.txt"
    Delete "$ArcDir\license_ru.txt"
    Delete "$ArcDir\Uninstall.exe"
    Delete "$ArcDir\config.ini"
    Delete "$ArcDir\arcsync.log"
    RMDir /r "$ArcDir\sounds"
    RMDir "$ArcDir"
  ${EndIf}
  ; запасная папка настроек Arc Sync в %APPDATA% (если программа не могла писать рядом с exe)
  ${If} ${FileExists} "$APPDATA\ArcSync\config.ini"
  ${AndIfNot} ${FileExists} "$APPDATA\Lockstep\config.ini"
    CreateDirectory "$APPDATA\Lockstep"
    CopyFiles /SILENT "$APPDATA\ArcSync\config.ini" "$APPDATA\Lockstep"
  ${EndIf}
  RMDir /r "$APPDATA\ArcSync"
  ; ярлыки, автозапуск и запись в "Приложениях" от Arc Sync
  Delete "$SMPROGRAMS\Arc Sync\Arc Sync.lnk"
  Delete "$SMPROGRAMS\Arc Sync\Настройки Arc Sync.lnk"
  Delete "$SMPROGRAMS\Arc Sync\Удалить Arc Sync.lnk"
  RMDir "$SMPROGRAMS\Arc Sync"
  Delete "$DESKTOP\Arc Sync.lnk"
  DeleteRegValue HKCU "${RUNKEY}" "ArcSync"
  DeleteRegKey HKCU "${OLDUNINSTKEY}"
  DeleteRegKey HKCU "Software\ArcSync"
  ; номер компьютера (HKCU\Software\horr1zzon\ArcSync) не трогаем - по нему статистика узнает тот же ПК

  File "Lockstep.exe"
  File /oname=lockstep.ico "arcsync.ico"
  File "Fonts-OFL.txt"
  File "license_en.txt"
  File "license_ru.txt"
  ; лог Arc Sync, если настройки лежали тут же
  ${If} ${FileExists} "$INSTDIR\arcsync.log"
    Rename "$INSTDIR\arcsync.log" "$INSTDIR\lockstep.log"
  ${EndIf}
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateDirectory "$SMPROGRAMS\Lockstep"
  ; старые ярлыки удаляем, иначе Windows покажет значок из кэша
  Delete "$SMPROGRAMS\Lockstep\Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Настройки Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Lockstep Settings.lnk"
  Delete "$SMPROGRAMS\Lockstep\Удалить Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Uninstall Lockstep.lnk"
  Delete "$DESKTOP\Lockstep.lnk"
  ; значок берем из lockstep.ico, а не из exe: другой источник - Windows не подставит старую картинку
  CreateShortcut "$SMPROGRAMS\Lockstep\Lockstep.lnk" "$INSTDIR\Lockstep.exe" "" "$INSTDIR\lockstep.ico" 0
  CreateShortcut "$SMPROGRAMS\Lockstep\$(lnkSet).lnk" "$INSTDIR\Lockstep.exe" "--settings" "$INSTDIR\lockstep.ico" 0
  CreateShortcut "$SMPROGRAMS\Lockstep\$(lnkUn).lnk" "$INSTDIR\Uninstall.exe"
  ; автозапуск был (у Arc Sync или Lockstep) - сохраняем, уже на новый exe
  ${If} $HadRun == 1
    WriteRegStr HKCU "${RUNKEY}" "Lockstep" '"$INSTDIR\Lockstep.exe" --autostart'
  ${EndIf}

  WriteRegStr HKCU "Software\Lockstep" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APPFULL}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "Cadenta Studio"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\Lockstep.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegStr HKCU "${UNINSTKEY}" "URLInfoAbout" "https://cadentastudio.com"
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "EstimatedSize" 2600
SectionEnd

Section "$(sDesk)" SecDesktop
  ; тихое обновление не возвращает ярлык, если его не было (ни у Lockstep, ни у Arc Sync)
  ${If} ${Silent}
  ${AndIf} $HadDesk == 0
    Return
  ${EndIf}
  CreateShortcut "$DESKTOP\Lockstep.lnk" "$INSTDIR\Lockstep.exe" "" "$INSTDIR\lockstep.ico" 0
SectionEnd

; в конце установки - сбросить кэш значков Проводника
Section "-RefreshIcons"
  nsExec::Exec '"$SYSDIR\ie4uinit.exe" -show'
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section /o "$(sRun)" SecAutostart
  WriteRegStr HKCU "${RUNKEY}" "Lockstep" '"$INSTDIR\Lockstep.exe" --autostart'
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "$(dMain)"
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "$(dDesk)"
  !insertmacro MUI_DESCRIPTION_TEXT ${SecAutostart} "$(dRun)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  nsExec::Exec 'taskkill /IM Lockstep.exe /F /T'
  Sleep 300
  ; статистика: событие "удалено" (см. соглашение, п. 5)
  ExecWait '"$INSTDIR\Lockstep.exe" --stats-uninstall'
  Sleep 400
  Delete "$INSTDIR\Lockstep.exe"
  IfFileExists "$INSTDIR\Lockstep.exe" 0 +4  ; программа еще не закрылась - еще раз
    nsExec::Exec 'taskkill /IM Lockstep.exe /F /T'
    Sleep 1000
    Delete /REBOOTOK "$INSTDIR\Lockstep.exe"
  Delete "$INSTDIR\lockstep.ico"
  Delete "$INSTDIR\license_ru.txt"
  Delete "$INSTDIR\license_en.txt"
  Delete "$INSTDIR\Fonts-OFL.txt"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$INSTDIR\config.ini"
  Delete "$INSTDIR\lockstep.log"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Lockstep\Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Удалить Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Uninstall Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Настройки Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Lockstep Settings.lnk"
  RMDir "$SMPROGRAMS\Lockstep"
  Delete "$DESKTOP\Lockstep.lnk"
  DeleteRegValue HKCU "${RUNKEY}" "Lockstep"
  DeleteRegKey HKCU "Software\Lockstep"
  DeleteRegKey HKCU "${UNINSTKEY}"
  RMDir /r "$APPDATA\Lockstep"
SectionEnd
