#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
# PC check of paint/rct_paint_bound.h: many views of three parks (four
# directions of travel, four rotations, 40 places each) are drawn with the
# port's tile test and as upstream; the pictures must be equal. Then the
# same with less room below a tile (RCT_PAINT_PAD), to show at which value
# pictures begin to differ.
#   tools/host/scroll-check.sh            (after tools/host/build.sh openrct2-cli)
# With RCT_PAIR_CHECK=1 the tested pictures are also painted by two threads
# (core/rct_pair.h), against upstream's order on one thread:
#   RCT_PAIR_CHECK=1 PADS=default tools/host/scroll-check.sh
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$R/host/scroll"
export XDG_CONFIG_HOME=$R/host/xdg0351 HOME=$R/host/xdg0351 RCT_STORE_PACK=$R/host/cmp/sprites.pak RCT_STORE_CACHE_KB=${RCT_STORE_CACHE_KB:-2048}
cd "$R/${RCT_PCENG:-host/pceng}" || exit 1
for pad in ${PADS:-default 68 52 36 20 0}; do
    if [ "$pad" = default ]; then unset RCT_PAINT_PAD; else export RCT_PAINT_PAD=$pad; fi
    total=0; views=0
    for park in "forest frontiers.sea" "diamond heights.sea" "megaworld park.sea"; do
        for v in "200,-40,40" "-130,-70,40" "160,80,40" "-120,150,40"; do
            line=$(RCT_SCROLL_BENCH="$v,check" taskset -c 3 ./openrct2-cli screenshot "$R/gamedata/classic/Assets/$park" "$R/host/scroll/chk.png" 800 480 2>&1 | grep "cull check")
            d=$(echo "$line" | sed 's/.*views, \([0-9]*\) pixels.*/\1/'); n=$(echo "$line" | sed 's/.*check: \([0-9]*\) views.*/\1/')
            total=$((total + ${d:-999999})); views=$((views + ${n:-0}))
        done
    done
    echo "room below a tile $pad: $views views, $total pixels differ"
done
