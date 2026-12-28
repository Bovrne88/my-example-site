#!/bin/sh
# sh tools/preview.sh <sdk> <out folder> [--set "Name=value" ...]   draws the three pages with the SDK's previewer
cd "$(dirname "$0")/.." || exit 1; S=$1; O=$2; shift 2
python3 "$S/tools/preview_ui.py" "build/Brito Worx - VST - Prism Rack 2" --params build/params.json --out "$O" --no-states "$@"
