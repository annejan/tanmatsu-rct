#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
# The pixel comparison: three parks drawn by the patched PC build
# (host/pceng, or $RCT_PCENG) against upstream's pictures (host/cmp/<park>.old.png), first
# with a new pack file, then twice with the pack of the run before.
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
export XDG_CONFIG_HOME=$R/host/xdg0351 HOME=$R/host/xdg0351 RCT_STORE_PACK=$R/host/cmp/sprites.pak RCT_STORE_CACHE_KB=${RCT_STORE_CACHE_KB:-2048}
rm -f "$RCT_STORE_PACK" "$RCT_STORE_PACK.idx"
cd "$R/${RCT_PCENG:-host/pceng}" || exit 1
bad=0
for round in new kept kept-again; do
  for p in "ff:forest frontiers.sea" "dh:diamond heights.sea" "mw:megaworld park.sea"; do
    k=${p%%:*}; f=${p#*:}
    rm -f "$R/host/cmp/$k.new.png"
    taskset -c 3 ./openrct2-cli screenshot "$R/gamedata/classic/Assets/$f" "$R/host/cmp/$k.new.png" 800 480 >/dev/null 2>&1
    rc=$?
    r=$(python3 -I -c "
import sys
from PIL import Image
try:
    a=Image.open(sys.argv[1]).convert('RGB'); b=Image.open(sys.argv[2]).convert('RGB')
    print('equal' if a.tobytes()==b.tobytes() else 'DIFFERENT')
except Exception as e:
    print('DIFFERENT', e)" "$R/host/cmp/$k.old.png" "$R/host/cmp/$k.new.png")
    echo "$round $k rc=$rc $r pack=$(stat -c %s "$RCT_STORE_PACK") list=$(stat -c %s "$RCT_STORE_PACK.idx")"
    case "$r" in equal) ;; *) bad=1;; esac
  done
done
exit $bad
