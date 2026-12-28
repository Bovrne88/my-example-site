#!/bin/sh
# Instructions per stereo sample for every effect and for heavy chains.   sh tests/cost.sh <sdk folder>
cd "$(dirname "$0")/.." || exit 1
SDK=${1:?path to mpc-plugin-builder-sdk}; O=${TMPDIR:-/tmp}/pr2cost; rm -rf "$O"; mkdir -p "$O"
clang++ -std=c++17 -O2 -g -I"$SDK/framework" -Isrc -Itests tests/cost.cpp -o "$O/t" || exit 1
for x in 0 1 2 3 chain; do (cd "$O" && valgrind --tool=callgrind --collect-atstart=no --callgrind-out-file="$O/cg.$x" ./t $x > "$O/$x.log" 2>&1) & done; wait
python3 - "$O" <<'PY'
import glob, re, sys
n = 8192
for f in sorted(glob.glob(sys.argv[1] + "/cg.*.*")):
    t = open(f).read(); nm = re.search(r"desc: Trigger: Client Request: (.*)", t); tot = re.search(r"^(?:totals|summary): (\d+)", t, re.M)
    if nm and tot: print("%7.0f instructions/sample   %s" % (int(tot.group(1)) / n, nm.group(1)))
PY
