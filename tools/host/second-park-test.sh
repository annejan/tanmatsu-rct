#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
# A park that is loaded after another park in the same run must give the
# picture that it gives alone (host/cmp/<park>.old.png, upstream's). The first
# park's objects are unloaded in between, which gives each object its sprite
# table back from the engine's list (ImageTable::TakeBack) and frees the
# handles of the sprite store. On the badge every start does this: the title
# screen's park is loaded first.
#   tools/host/second-park-test.sh     (after tools/host/build.sh openrct2-cli and compare.sh)
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
export XDG_CONFIG_HOME=$R/host/xdg0351 HOME=$R/host/xdg0351 RCT_STORE_PACK=$R/host/cmp/second.pak RCT_STORE_CACHE_KB=2048
A=$R/gamedata/classic/Assets
bad=0
cd "$R/${RCT_PCENG:-host/pceng}" || exit 1
for pair in "megaworld park.sea>ff:forest frontiers.sea" "forest frontiers.sea>mw:megaworld park.sea" "diamond heights.sea>dh:diamond heights.sea"; do
  first=${pair%%>*}; rest=${pair#*>}; k=${rest%%:*}; f=${rest#*:}
  RCT_LOAD_FIRST="$A/$first" ./openrct2-cli screenshot "$A/$f" "$R/host/cmp/$k.second.png" 800 480 > "$R/host/cmp/$k.second.log" 2>&1
  rc=$?
  r=$(python3 -I -c "
import sys
from PIL import Image
try:
    a=Image.open(sys.argv[1]).convert('RGB'); b=Image.open(sys.argv[2]).convert('RGB')
    print('equal' if a.tobytes()==b.tobytes() else 'DIFFERENT')
except Exception as e:
    print('DIFFERENT', e)" "$R/host/cmp/$k.old.png" "$R/host/cmp/$k.second.png")
  left=$(grep -c "images were not freed" "$R/host/cmp/$k.second.log")
  echo "$first, then $f: rc=$rc $r; 'images were not freed' lines: $left"
  case "$r" in equal) ;; *) bad=1;; esac
done
exit $bad
