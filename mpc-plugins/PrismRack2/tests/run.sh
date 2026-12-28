#!/bin/sh
# Builds the tests and runs every part side by side.   sh tests/run.sh <sdk folder> [parts...]
cd "$(dirname "$0")/.." || exit 1
SDK=${1:?path to mpc-plugin-builder-sdk}; shift; O=${TMPDIR:-/tmp}/pr2test; mkdir -p "$O"
clang++ -std=c++17 -O2 -Wall -Wextra -I"$SDK/framework" -Isrc tests/test_all.cpp -o "$O/t" || exit 1
P=${*:-fx0 fx1 fx2 fx3 clicks features silence accuracy presets fuzz}
for x in $P; do (timeout 240 "$O/t" "$x" > "$O/$x.txt" 2>&1; echo "exit $?" >> "$O/$x.txt") & done; wait
for x in $P; do cat "$O/$x.txt"; done; ! grep -hqE "^FAIL|^exit [1-9]" "$O"/*.txt
