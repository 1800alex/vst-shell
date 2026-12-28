#!/usr/bin/env bash
# Quick look at some items: 3 frames each, few samples, then one contact sheet (build-blender/preview.png).
#   tools/blender/preview.sh [item ...]     no items = everything but the panels
set -euo pipefail
cd "$(dirname "$0")/../.."
PY=$(ls .tools/blender/5.2/python/bin/python3.?? | head -1)
rm -rf build-blender/preview && mkdir -p build-blender/preview
names=("$@")
((${#names[@]})) || mapfile -t names < <(grep -A1 '^@item' tools/blender/items.py | sed -n 's/^def \([a-z_]*\).*/\1/p' | grep -v panel_)
tools/blender/render.sh build-blender/preview "${names[@]}" -- --samples 32 --frames 3
"$PY" tools/blender/contact_sheet.py build-blender/preview build-blender/preview.png "${names[@]}"
