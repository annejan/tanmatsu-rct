#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
# PC measurement of a scrolling view (interface/rct_scroll_bench.h): host
# instructions for one step of the view, by callgrind, less the same run
# without steps. One core.
#   tools/host/scroll-bench.sh [park.sea]      (after tools/host/build.sh openrct2-cli)
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
PARK=${1:-$R/gamedata/classic/Assets/forest frontiers.sea}
OUT=$R/host/scroll
mkdir -p "$OUT"
export XDG_CONFIG_HOME=$R/host/xdg0351 HOME=$R/host/xdg0351 RCT_STORE_PACK=$R/host/cmp/sprites.pak RCT_STORE_CACHE_KB=${RCT_STORE_CACHE_KB:-2048}
cd "$R/host/pceng" || exit 1
STEPS=${STEPS:-12}
run() { # name, bench value
    if [ -n "$2" ]; then export RCT_SCROLL_BENCH="$2"; else unset RCT_SCROLL_BENCH; fi
    taskset -c 3 valgrind --tool=callgrind --callgrind-out-file="$OUT/$1.cg" ./openrct2-cli screenshot "$PARK" "$OUT/$1.png" 800 480 > "$OUT/$1.log" 2>&1
    grep -o "refs: *[0-9,]*" "$OUT/$1.log" | tr -d 'refs: ,'
}
base=$(run base "")
echo "base $base"
for t in "right24:24,0" "left24:-24,0" "down24:0,24" "up24:0,-24" "diag12:12,6" "whole:1,0"; do
    n=${t%%:*}; v=${t#*:}
    m=""; [ "$n" = whole ] && m="full"
    new=$(run "$n" "$v,$STEPS,$m")
    old=$(run "$n-old" "$v,$STEPS,${m}old")
    echo "$n: upstream $(( (old - base) / STEPS )), with the early test $(( (new - base) / STEPS )) instructions a step; $(grep 'scroll bench' "$OUT/$n.log" | sed 's/.*; //')"
done
