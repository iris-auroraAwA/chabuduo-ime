#!/bin/bash
# 卸载 macOS 输入法
set -euo pipefail
pkill -f "ChabuduoIM.app/Contents/MacOS/ChabuduoIM" 2>/dev/null || true
rm -rf "$HOME/Library/Input Methods/ChabuduoIM.app"
defaults delete com.chabuduo.inputmethod 2>/dev/null || true
echo "已卸载差不多输入法。若输入源列表里还有残留，请在 系统设置 → 键盘 → 输入源 中移除。"
