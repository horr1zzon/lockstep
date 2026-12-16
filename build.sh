#!/bin/sh
# Сборка установщика: ./build.sh  -> out/Lockstep-Setup_v<версия>.exe (Linux, mingw-w64 + NSIS)
set -e
cd "$(dirname "$0")/src"
VER=$(grep -o 'APP_VERSION = L"v[0-9.]*"' arc_sync.cpp | grep -o '[0-9][0-9.]*[0-9]')
N=/tmp/lockstep_nsis; rm -rf $N; mkdir -p $N ../out
x86_64-w64-mingw32-windres $LS_RCFLAGS arcsync.rc -O coff -o /tmp/arcsync_res.o
x86_64-w64-mingw32-g++ -c -O2 -std=c++17 -D_M_X64 -DUNICODE -D_UNICODE third_party/webview2/WebView2Loader.cpp -o /tmp/wv2loader.o  # загрузчик WebView2 (окно YouTube)
x86_64-w64-mingw32-g++ -O2 -std=c++17 -municode -mwindows -DUNICODE -D_UNICODE $LS_CFLAGS arc_sync.cpp /tmp/arcsync_res.o /tmp/wv2loader.o -o /tmp/rel_sym.exe -static \
  -lgdiplus -lcomctl32 -lwinhttp -lws2_32 -lshlwapi -lole32 -lwinmm -ldwmapi -luxtheme -lcomdlg32 -lshell32 -luser32 -lgdi32 -lbcrypt -lcrypt32 -ladvapi32 -lmsimg32 -ld2d1 -ldwrite -lversion
x86_64-w64-mingw32-strip -o $N/Lockstep.exe /tmp/rel_sym.exe
cp installer.nsi license*.txt Fonts-OFL.txt arcsync.ico welcome.bmp $N/
(cd $N && makensis -V2 installer.nsi)
cp $N/Lockstep-Setup.exe ../out/Lockstep-Setup_v$VER.exe
sha256sum ../out/Lockstep-Setup_v$VER.exe
