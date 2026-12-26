#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
# PC test of the park save (the chunk writer in pieces, patch_engine.py):
# the patched build loads a scenario and saves it; then upstream's build and
# the patched build each load that file and draw it. Both pictures must be
# equal, pixel for pixel.
#   tools/host/save-test.sh        (after tools/host/build.sh openrct2-cli)
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$R/host/conv"
rm -f "$R/host/conv/"*
export XDG_CONFIG_HOME=$R/host/xdg0351 HOME=$R/host/xdg0351 RCT_STORE_PACK=$R/host/conv/sprites.pak
for pair in "ff:forest frontiers.sea" "mw:megaworld park.sea"; do
    k=${pair%%:*}; f=${pair#*:}
    (cd "$R/${RCT_PCENG:-host/pceng}" && RCT_SAVE_TEST="$R/host/conv/$k.sv6" taskset -c 3 ./openrct2-cli screenshot "$R/gamedata/classic/Assets/$f" "$R/host/conv/$k.scenario.png" 800 480 2>&1 | grep "save test")
    (cd "$R/${RCT_PCENG:-host/pceng}" && taskset -c 3 ./openrct2-cli screenshot "$R/host/conv/$k.sv6" "$R/host/conv/$k.new.png" 800 480 >/dev/null 2>&1)
    (cd "$R/host/pc0351" && taskset -c 3 ./openrct2-cli screenshot "$R/host/conv/$k.sv6" "$R/host/conv/$k.old.png" 800 480 >/dev/null 2>&1)
    r=$(python3 -I -c "
import sys
from PIL import Image
try:
    a=Image.open(sys.argv[1]).convert('RGB'); b=Image.open(sys.argv[2]).convert('RGB')
    print('equal' if a.tobytes()==b.tobytes() else 'DIFFERENT')
except Exception as e:
    print('DIFFERENT', e)" "$R/host/conv/$k.old.png" "$R/host/conv/$k.new.png")
    echo "$k: $(stat -c %s "$R/host/conv/$k.sv6" 2>/dev/null) bytes; upstream's picture of it against ours: $r"
done
