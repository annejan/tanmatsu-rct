#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Scout tool: draw a park from a grid of camera positions with the sprite-log build
# (scout/patches/v0.3.5.1-sprite-log.patch) and print how the set of sprites grows.
# Usage: sprite-sweep.sh <scenario> <tag> <width> <height> [step in tiles, default 12]
set -u
R=$(cd "$(dirname "$0")/.." && pwd)
export XDG_CONFIG_HOME=$R/host/xdg0351 HOME=$R/host/xdg0351
S=$1; T=$2; W=$3; H=$4; STEP=${5:-12}
D=$R/host/sprlog/sweep.$T.${W}x$H; mkdir -p "$D"; : > "$D/all.txt"
cd "$R/host/pc0351"
i=0
for ((ty = 6; ty < 256; ty += STEP)); do
  for ((tx = 6; tx < 256; tx += STEP)); do
    RCT_SPRLOG=$D/one.txt ./openrct2-cli screenshot "$S" "$D/one.png" $W $H $((tx*32+16)) $((ty*32+16)) 0 0 >/dev/null 2>&1
    cat "$D/one.txt" >> "$D/all.txt"
    one=$(awk '{b+=$2} END{print NR, b+0}' "$D/one.txt")
    cum=$(sort -u "$D/all.txt" | awk '{b+=$2} END{print NR, b+0}')
    echo "$i $tx $ty $one $cum"
    i=$((i+1))
  done
done > "$D/growth.txt"
sort -u "$D/all.txt" > "$D/union.txt"; rm -f "$D/all.txt" "$D/one.txt" "$D/one.png"
