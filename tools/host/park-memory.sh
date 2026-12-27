#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
# Which parks should fit on the badge: the patched PC build loads every park
# of both editions (the folders of tools/host/readme-files-test.sh) with a new
# sprite pack and the badge's cache of 2 MB, under tools/host/heap-peak.c,
# which counts the most bytes that are allocated at the same time.
#   tools/host/park-memory.sh <out file> [park ...]   (after build.sh and readme-files-test.sh)
#   tools/host/park-memory-table.py <out file> [-v]
# A line: edition|park|exit code|peak .. largest .. live_then ..|pack size.
# RCT_CLI: another build of openrct2-cli (its folder needs `data`).
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
T=$R/host/parks
out=$1; shift
mkdir -p "$T"
[ -f "$T/heap-peak.so" ] || cc -O2 -shared -fPIC -o "$T/heap-peak.so" "$R/tools/host/heap-peak.c" || exit 1
one() {  # edition, park file
  local e=$1 park=$2 rc
  mkdir -p "$T/xdg-$e/OpenRCT2"
  [ -f "$T/xdg-$e/OpenRCT2/config.ini" ] || sed "s|^game_path = .*|game_path = \"$R/gamedata/readme-$e\"|" "$R/host/xdg0351/OpenRCT2/config.ini" > "$T/xdg-$e/OpenRCT2/config.ini"
  : > "$T/one.pak"; : > "$T/one.pak.idx"; : > "$T/one.txt"
  (cd "$R/host/pceng" && XDG_CONFIG_HOME=$T/xdg-$e HOME=$T/xdg-$e RCT_STORE_PACK=$T/one.pak RCT_STORE_FRESH=1 RCT_STORE_CACHE_KB=2048 \
     HEAP_PEAK_OUT=$T/one.txt LD_PRELOAD=$T/heap-peak.so \
     "${RCT_CLI:-./openrct2-cli}" screenshot "$R/gamedata/readme-$e/Scenarios/$park" "$T/one.png" 400 240 > "$T/one.log" 2>&1)
  rc=$?
  echo "$e|$park|$rc|$(cat "$T/one.txt")|pack $(stat -c %s "$T/one.pak")" >> "$out"
  : > "$T/one.pak"; : > "$T/one.pak.idx"
}
: > "$out"
if [ $# -gt 0 ]; then
  for p in "$@"; do case "$p" in *.SC6) one rct2 "$p";; *) one classic "$p";; esac; done
else
  for f in "$R"/gamedata/readme-classic/Scenarios/*.sea; do one classic "$(basename "$f")"; done
  for f in "$R"/gamedata/readme-rct2/Scenarios/*.SC6; do one rct2 "$(basename "$f")"; done
fi
