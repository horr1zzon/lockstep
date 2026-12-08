#!/bin/sh
# Тестовая сборка: ./build_test.sh -> out/Lockstep-TEST_v<версия>.exe (один exe без установщика).
# Ходит на тестовый сервер (test.cadentastudio.com), без обновлений, автозапуск не трогает.
# При запуске копирует себя в %LOCALAPPDATA%\Lockstep-Test\Lockstep-TEST.exe, а скачанный файл удаляет.
set -e
cd "$(dirname "$0")/src"
VER=$(grep -o 'APP_VERSION = L"v[0-9.]*"' arc_sync.cpp | grep -o '[0-9][0-9.]*[0-9]')
mkdir -p ../out
x86_64-w64-mingw32-windres arcsync.rc -O coff -o /tmp/arcsync_res_t.o
x86_64-w64-mingw32-g++ -O2 -std=c++17 -municode -mwindows -DUNICODE -D_UNICODE -DTEST_BUILD arc_sync.cpp /tmp/arcsync_res_t.o -o /tmp/test_sym.exe -static \
  -lgdiplus -lcomctl32 -lwinhttp -lws2_32 -lshlwapi -lole32 -lwinmm -ldwmapi -luxtheme -lcomdlg32 -lshell32 -luser32 -lgdi32 -lbcrypt -lcrypt32 -ladvapi32 -lmsimg32 -ld2d1 -ldwrite
x86_64-w64-mingw32-strip -o ../out/Lockstep-TEST_v$VER.exe /tmp/test_sym.exe
sha256sum ../out/Lockstep-TEST_v$VER.exe
