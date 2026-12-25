#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Scout tool: compile OpenRCT2 (engine + UI) as RV32 objects at -Os, to measure
# code size for the ESP32-P4. Not a port build: headers of the host's zip, png,
# zstd, ICU and SDL2 are borrowed from host/rv32/inc, nothing is linked to them.
# Usage: taskset -c 3 scout/rv32-objects.sh   (one job, restartable)
# For another source tree: SRC=<tree>/src OUT=<dir> STD=gnu++17 DEFS="..." scout/rv32-objects.sh
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
TC=$HOME/.espressif/tools/riscv32-esp-elf/esp-15.2.0_20251204/riscv32-esp-elf/bin
CXX=$TC/riscv32-esp-elf-g++
OUT=${OUT:-$ROOT/host/rv32/obj}
INC=$ROOT/host/rv32/inc
SRC=${SRC:-$ROOT/upstream/src}
STD=${STD:-gnu++20}
DEFS=${DEFS:--DDISABLE_HTTP -DDISABLE_NETWORK -DDISABLE_TTF -DDISABLE_VERSION_CHECKER -DDISABLE_OPENGL -DDISABLE_FLAC -DDISABLE_VORBIS -DJSON_HAS_FILESYSTEM=0}
mkdir -p "$OUT"
: > "$OUT/../fail.log"
FLAGS="-march=rv32imafc_zicsr_zifencei -mabi=ilp32f -Os -std=$STD -fno-char8_t
 -ffunction-sections -fdata-sections -fstrict-aliasing -w
 -U__INT32_TYPE__ -D__INT32_TYPE__=int -U__UINT32_TYPE__ -D__UINT32_TYPE__=unsigned\ int
 -D_GNU_SOURCE
 $DEFS -DDOCDIR=\"/sd/rct\" -DDEBUG=0 -DNDEBUG
 -I$SRC -isystem $INC -isystem $INC/SDL2 -isystem $SRC/thirdparty"
cd "$SRC"
find openrct2 openrct2-ui -name '*.cpp' \
    ! -path '*/scripting/*' ! -path '*/network/*' ! -name '*Android*' ! -name '*Win32*' \
    ! -name '*macOS*' ! -name '*AVX2*' ! -name '*SSE41*' ! -name '*_pch.cpp' \
    ! -path '*/opengl/*' | sort | while read -r f; do
    o=$OUT/$(echo "$f" | tr '/' '_').o
    [ -s "$o" ] && continue
    if ! eval "$CXX" $FLAGS -c "$f" -o "$o" 2> "$o.err"; then
        echo "$f" >> "$OUT/../fail.log"
        rm -f "$o"
    else
        rm -f "$o.err"
    fi
done
echo done
