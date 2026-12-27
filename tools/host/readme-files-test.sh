#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
# Does the engine start and draw a park with exactly the files that the README
# tells a player to copy? For each edition in gamedata/ it makes a folder of
# links with only Data/g1.dat, ObjData and Scenarios (no sound, no Tracks, no
# other file of the game), a new user folder, and draws two parks with the
# patched PC build (host/pceng, or $RCT_PCENG). A test folder that holds the
# whole game hides a file that the list forgot.
set -u
R=$(cd "$(dirname "$0")/../.." && pwd)
E=$R/${RCT_PCENG:-host/pceng}
T=$R/host/readme-test
bad=0
rm -rf "${R:?}/host/readme-test"
mkdir -p "$T"
view() {  # name; makes gamedata/readme-<name>
  V=$R/gamedata/readme-$1
  rm -rf "${R:?}/gamedata/readme-${1:?}"
  mkdir -p "$V/Data" "$V/ObjData" "$V/Scenarios"
}
draw() {  # edition, park file
  local e=$1 park=$2 k rc faults
  k=$(basename "$park" | tr ' .' '__')
  mkdir -p "$T/$e/OpenRCT2"
  sed "s|^game_path = .*|game_path = \"$R/gamedata/readme-$e\"|" "$R/host/xdg0351/OpenRCT2/config.ini" > "$T/$e/OpenRCT2/config.ini"
  (cd "$E" && XDG_CONFIG_HOME=$T/$e HOME=$T/$e RCT_STORE_PACK=$T/$e-$k.pak \
     ./openrct2-cli screenshot "$R/gamedata/readme-$e/Scenarios/$park" "$T/$e-$k.png" 800 480 > "$T/$e-$k.log" 2>&1)
  rc=$?
  faults=$(grep -ci 'not found\|missing\|bad image\|unable to open' "$T/$e-$k.log")
  if [ $rc -eq 0 ] && [ -s "$T/$e-$k.png" ] && [ "$faults" -eq 0 ]; then
    echo "PASS $e: $park"
  else
    echo "FAIL $e: $park (rc=$rc, $faults lines of faults, see $T/$e-$k.log)"; bad=1
  fi
}
A=$R/gamedata/classic/Assets
if [ -f "$A/g1.dat" ]; then
  view classic
  ln -s "$A/g1.dat" "$V/Data/g1.dat"
  for f in "$A"/*.pob; do ln -s "$f" "$V/ObjData/"; done
  for f in "$A"/*.sea; do ln -s "$f" "$V/Scenarios/"; done
  draw classic "forest frontiers.sea"
  draw classic "dynamite dunes.sea"
else
  echo "skip classic: no gamedata/classic/Assets"
fi
B=$R/gamedata/rct2
if [ -f "$B/Data/g1.dat" ]; then
  view rct2
  ln -s "$B/Data/g1.dat" "$V/Data/g1.dat"
  rmdir "$V/ObjData" "$V/Scenarios"
  ln -s "$B/ObjData" "$V/ObjData"; ln -s "$B/Scenarios" "$V/Scenarios"
  draw rct2 "Crazy Castle.SC6"
  draw rct2 "Electric Fields.SC6"
else
  echo "skip rct2: no gamedata/rct2"
fi
exit $bad
