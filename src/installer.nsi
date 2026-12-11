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
Caption "${APPFULL} - установка"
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

VIProductVersion "2.8.4.8"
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
!define MUI_WELCOMEPAGE_TITLE "Установка Lockstep"
!define MUI_WELCOMEPAGE_TEXT "LOCKSTEP (раньше - Arc Sync) - оверлей-таймер для одновременного старта рейдов в Arc Raiders, со списком друзей.$\r$\n$\r$\nСекунды у всех, кто запустил оверлей, идут синхронно: время сверяется с точными NTP-серверами.$\r$\n$\r$\nДля работы нужен вход через Steam или Discord - пароль программа не видит.$\r$\n$\r$\nЕсли оверлей не виден поверх игры, включите в игре режим $\"Оконный без рамки$\" (Borderless).$\r$\n$\r$\nПриятной игры и успешных рейдов!"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Lockstep.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Запустить Lockstep"
!define MUI_FINISHPAGE_TEXT "Lockstep установлен.$\r$\n$\r$\nCtrl+Alt+O - настройки (клавиши, секунда старта, размер, прозрачность, тема)$\r$\nCtrl+Alt+L - закрепить/открепить оверлей$\r$\nCtrl+Alt+H - скрыть/показать$\r$\nCtrl+Alt+Q - выход$\r$\n$\r$\nМеню - правой кнопкой по значку в трее."

!insertmacro MUI_PAGE_WELCOME
!define MUI_LICENSEPAGE_CHECKBOX
!define MUI_LICENSEPAGE_CHECKBOX_TEXT "I accept the agreement / Я принимаю условия соглашения"
!define MUI_PAGE_HEADER_TEXT "User Agreement / Пользовательское соглашение"
!define MUI_PAGE_HEADER_SUBTEXT "Read the terms before installing. Прочитайте условия перед установкой."
!define MUI_LICENSEPAGE_TEXT_TOP "English first, Russian below. Сначала английский текст, ниже русский."
!define MUI_LICENSEPAGE_TEXT_BOTTOM "Чтобы продолжить, отметьте согласие с условиями."
!insertmacro MUI_PAGE_LICENSE "license_ru.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"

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
  Delete "$DESKTOP\Lockstep.lnk"
  ; значок берем из lockstep.ico, а не из exe: другой источник - Windows не подставит старую картинку
  CreateShortcut "$SMPROGRAMS\Lockstep\Lockstep.lnk" "$INSTDIR\Lockstep.exe" "" "$INSTDIR\lockstep.ico" 0
  CreateShortcut "$SMPROGRAMS\Lockstep\Настройки Lockstep.lnk" "$INSTDIR\Lockstep.exe" "--settings" "$INSTDIR\lockstep.ico" 0
  CreateShortcut "$SMPROGRAMS\Lockstep\Удалить Lockstep.lnk" "$INSTDIR\Uninstall.exe"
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

Section "Ярлык на рабочем столе" SecDesktop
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

Section /o "Запускать вместе с Windows" SecAutostart
  WriteRegStr HKCU "${RUNKEY}" "Lockstep" '"$INSTDIR\Lockstep.exe" --autostart'
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "Сама программа (обязательно)."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Значок Lockstep на рабочем столе."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecAutostart} "Оверлей будет запускаться при входе в Windows."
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
  Delete "$INSTDIR\Fonts-OFL.txt"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$INSTDIR\config.ini"
  Delete "$INSTDIR\lockstep.log"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Lockstep\Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Удалить Lockstep.lnk"
  Delete "$SMPROGRAMS\Lockstep\Настройки Lockstep.lnk"
  RMDir "$SMPROGRAMS\Lockstep"
  Delete "$DESKTOP\Lockstep.lnk"
  DeleteRegValue HKCU "${RUNKEY}" "Lockstep"
  DeleteRegKey HKCU "Software\Lockstep"
  DeleteRegKey HKCU "${UNINSTKEY}"
  RMDir /r "$APPDATA\Lockstep"
SectionEnd
