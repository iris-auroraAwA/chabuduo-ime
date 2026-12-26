#!/usr/bin/env bash
# 构建 Windows TSF 输入法：ChabuduoTSF.dll + NSIS 安装包
# 依赖：MinGW-w64 g++ / windres（默认使用 ~/w64devkit）、NSIS makensis
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"

MINGW="${MINGW_PREFIX:-$HOME/w64devkit}"
CXX="$MINGW/bin/g++"
WINDRES="$MINGW/bin/windres"
MAKENSIS="$MINGW/bin/makensis.exe"

mkdir -p build
cp installer/icon.ico src/icon.ico

echo "[1/4] windres"
"$WINDRES" -I src src/chabuduo.rc -O coff -o build/chabuduo.res.o

echo "[2/5] g++ -> ChabuduoTSF.dll"
"$CXX" -std=c++17 -O2 -s -shared -static-libgcc -static-libstdc++ \
  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 \
  -I src \
  src/engine.cpp src/candidate_window.cpp src/text_service.cpp src/dllmain.cpp \
  src/cloud_client.cpp src/cloud_sync.cpp \
  build/chabuduo.res.o src/chabuduo.def \
  -o build/ChabuduoTSF.dll \
  -lole32 -luuid -loleaut32 -luser32 -lgdi32 -ladvapi32 -lwinhttp

cp ../core/dict/chabuduo.dict.tsv ../core/dict/chabuduo.rules.tsv build/
cp installer/icon.ico build/

echo "[3/5] g++ -> chabuduo-login.exe & chabuduo-settings.exe"
"$CXX" -std=c++17 -O2 -s -municode -static-libgcc -static-libstdc++ \
  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 \
  -I src \
  src/login_main.cpp src/cloud_client.cpp src/cloud_sync.cpp \
  -o build/chabuduo-login.exe \
  -lwinhttp -ladvapi32 -lshell32 -lole32

"$CXX" -std=c++17 -O2 -s -municode -mwindows -static-libgcc -static-libstdc++ \
  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0A00 \
  -I src \
  src/settings_main.cpp \
  -o build/chabuduo-settings.exe \
  -lole32 -luuid -lshell32 -luser32 -lgdi32 -ladvapi32 -ldwmapi

echo "[4/5] tests"
"$CXX" -std=c++17 -O2 -municode -static-libgcc -static-libstdc++ -DUNICODE -D_UNICODE -I src \
  test/engine_test.cpp src/engine.cpp -o build/engine_test.exe -lole32
./build/engine_test.exe build

"$CXX" -std=c++17 -O2 -municode -static-libgcc -static-libstdc++ -DUNICODE -D_UNICODE \
  test/tsf_smoke.cpp -o build/tsf_smoke.exe -lole32 -luuid
./build/tsf_smoke.exe "build\\ChabuduoTSF.dll"

echo "[5/5] NSIS installer"
cp build/chabuduo-login.exe installer/chabuduo-login.exe
( cd installer && "$MAKENSIS" -V2 chabuduo.nsi )

ls -la build/ChabuduoTSF.dll build/chabuduo-login.exe build/ChabuduoIME-Setup-*.exe
