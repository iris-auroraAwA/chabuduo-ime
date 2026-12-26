#!/bin/bash
# 构建 macOS 输入法：ChabuduoIM.app + zip 分发包
# 需在 macOS 上运行（Xcode 命令行工具即可，无需完整 Xcode 工程）
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"

APP="build/ChabuduoIM.app"
rm -rf build
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"

echo "[1/6] swiftc -> ChabuduoIM"
xcrun swiftc -O -module-name ChabuduoIM \
  -framework Cocoa -framework InputMethodKit \
  Sources/main.swift Sources/Engine.swift Sources/CandidatePanel.swift \
  Sources/CloudSync.swift Sources/ChabuduoInputController.swift \
  -o "$APP/Contents/MacOS/ChabuduoIM"

echo "[2/6] swiftc -> chabuduo-login"
xcrun swiftc -O -module-name ChabuduoLoginCLI \
  -framework AppKit -framework Foundation \
  Sources/CloudSync.swift Sources/CloudLoginCLI.swift \
  -o "$APP/Contents/MacOS/chabuduo-login"
cp "$APP/Contents/MacOS/chabuduo-login" build/chabuduo-login

echo "[3/6] Info.plist & resources"
cp Resources/Info.plist "$APP/Contents/Info.plist"
cp ../core/dict/chabuduo.dict.tsv ../core/dict/chabuduo.rules.tsv "$APP/Contents/Resources/"
cp Resources/menu_icon.pdf "$APP/Contents/Resources/" 2>/dev/null || true

echo "[4/6] icon -> icns"
ICONSET="build/Chabuduo.iconset"
mkdir -p "$ICONSET"
for s in 16 32 128 256 512; do
  sips -z "$s" "$s" Resources/icon_1024.png --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
  d=$((s * 2))
  sips -z "$d" "$d" Resources/icon_1024.png --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/Chabuduo.icns"
rm -rf "$ICONSET"

echo "[5/6] ad-hoc sign"
codesign --force --deep --sign - "$APP"

echo "[6/6] zip"
( cd build && ditto -c -k --sequesterRsrc --keepParent ChabuduoIM.app ChabuduoIM-1.1.0-macOS.zip )

echo "built: $HERE/$APP"
echo "login: $HERE/build/chabuduo-login"
echo "zip:   $HERE/build/ChabuduoIM-1.1.0-macOS.zip"
