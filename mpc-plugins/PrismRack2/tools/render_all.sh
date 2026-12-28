#!/bin/sh
# Renders all artwork into renders/. About an hour on 4 cores. Skips pictures that already exist.
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-renders}; mkdir -p "$OUT"
for s in 0 1 2 3; do [ -f "$OUT/knob_$s.png" ] || python3 tools/render_scene.py knobs --style $s --out "$OUT" --spp 40; done
[ -f "$OUT/knob_0s.png" ] || python3 tools/render_scene.py knobs --style 0 --small --out "$OUT" --spp 48
for t in 0 1 2 3 4 5 6; do for p in pedals perform setup; do
  [ -f "$OUT/${p}_$t.png" ] || python3 tools/render_scene.py $p --theme $t --out "$OUT" --spp 72
done; done
echo ALL DONE
