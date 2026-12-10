#!/bin/sh
# Онлайн-установщик: ./build_stub.sh -> out/Lockstep-Setup.exe (маленький, меняется редко - так копится его репутация)
set -e
cd "$(dirname "$0")/src/stub"
mkdir -p ../../out
x86_64-w64-mingw32-windres stub.rc -O coff -o /tmp/stub_res.o
x86_64-w64-mingw32-g++ -Os -std=c++17 -municode -mwindows -DUNICODE -D_UNICODE stub.cpp /tmp/stub_res.o -o /tmp/stub_sym.exe -static \
  -lgdiplus -lwinhttp -lshlwapi -lshell32 -luser32 -lgdi32 -lbcrypt -ldwmapi -lole32
x86_64-w64-mingw32-strip -o ../../out/Lockstep-Setup.exe /tmp/stub_sym.exe
ls -la ../../out/Lockstep-Setup.exe | awk '{print $5, $9}'
sha256sum ../../out/Lockstep-Setup.exe
