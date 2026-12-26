#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
# PC only: the badge's mixer (port/app/rct_mixer.c) against a second mixer in
# Python (mixer-ref.py), with the owner's sound files: the .ogg files of
# RollerCoaster Tycoon Classic, and css1.dat with WAV music of RollerCoaster
# Tycoon 1 (the format of RollerCoaster Tycoon 2). Built with the address and
# undefined-behaviour checks of the compiler. Each scene also runs with a
# cache of 100 KB, so that effects are dropped and loaded again.
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
P=$R/components/openrct2/port
mkdir -p "$R/host/mix/rct1"
# The files of RollerCoaster Tycoon 1 have names in capitals: links with small letters.
for f in "$R"/gamedata/rct1/Data/*; do
  ln -sf "$f" "$R/host/mix/rct1/$(basename "$f" | tr A-Z a-z)"
done
cd "$R/host/mix" || exit 1
taskset -c 3 gcc -O2 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$P" -I"$P/app" \
  "$R/tools/host/test-mixer.c" "$P/app/rct_mixer.c" "$P/app/rct_vorbis.c" -lm -o test-mixer || exit 1
bad=0
for k in "classic:$R/gamedata/classic/Assets" "wav:$R/host/mix/rct1"; do
  n=${k%%:*}; d=${k#*:}
  for cache in 2097152 100000; do
    taskset -c 3 ./test-mixer "$d" "$R/tools/host/mixer-scene-$n.txt" "$n.wav" $cache >"$n.out" 2>"$n.err" || { echo "$n: test-mixer failed"; cat "$n.err"; bad=1; }
    tail -1 "$n.out"
    taskset -c 3 python3 -I "$R/tools/host/mixer-ref.py" "$d" "$R/tools/host/mixer-scene-$n.txt" "$n.wav" >"$n.ref" || bad=1
    echo "$n, cache $cache: $(tail -1 "$n.ref")"
    # The places in the files that the engine asks for must be the same in both.
    diff <(grep ^offset "$n.out") <(grep ^offset "$n.ref") >/dev/null || { echo "$n: the offsets differ"; bad=1; }
  done
done
[ $bad -eq 0 ] && echo "mixer-test: PASS" || echo "mixer-test: FAIL"
exit $bad
