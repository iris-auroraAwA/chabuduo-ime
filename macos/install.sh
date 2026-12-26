#!/bin/bash
# 安装到当前用户：~/Library/Input Methods/ChabuduoIM.app
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/build/ChabuduoIM.app"
DEST="$HOME/Library/Input Methods"

if [ ! -d "$SRC" ]; then
  echo "还没构建：请先运行 ./build.sh"
  exit 1
fi

mkdir -p "$DEST"
rm -rf "$DEST/ChabuduoIM.app"
cp -R "$SRC" "$DEST/"
open "$DEST/ChabuduoIM.app" || true

echo "已安装到 $DEST/ChabuduoIM.app"
echo "接下来：系统设置 → 键盘 → 输入源 → 编辑 → + → 简体中文 → 差不多输入法 → 添加"
echo "如果没出现，注销并重新登录一次。"
