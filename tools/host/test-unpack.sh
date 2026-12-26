#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
# The app's unpacker (port/app/unpack.c) on the PC, with zlib: unpacks an
# archive of tools/make-openrct2-data.py from one folder into another, as the
# app does with the archive that the app repository put next to the engine,
# and compares the result with the files that were packed.
#   tools/host/test-unpack.sh <rct-openrct2.tgz> <the folder that was packed (work/openrct2)>
set -eu
R=$(cd "$(dirname "$0")/../.." && pwd)
T=$R/host/unpack-test
rm -rf "$T" && mkdir -p "$T/store" "$T/card"
cat > "$T/main.c" <<'C'
#include <stdio.h>
#include "unpack.h"
static unsigned calls;
static void progress(const char* name, unsigned percent) { (void)name; (void)percent; calls++; }
int main(int argc, char** argv) {
    if (argc != 4) return 2;
    bool ok = rct_unpack_archive_kept(argv[1], argv[2], argv[3], progress);
    printf("unpacked %d, progress calls %u%s%s\n", ok, calls, ok ? "" : ": ", ok ? "" : rct_unpack_error());
    return ok && calls > 50 ? 0 : 1;
}
C
cc -O1 -Wall -DRCT_HOST -I"$R/components/openrct2/port/app" -o "$T/test" "$T/main.c" "$R/components/openrct2/port/app/unpack.c" -lz
cp "$1" "$T/store/"
"$T/test" "$T/store" "$(basename "$1")" "$T/card"
diff -r "$T/card/openrct2" "$2"
# The archive stays, under its name.
cmp "$1" "$T/store/$(basename "$1")"
echo "PASS: $(find "$T/card" -type f | wc -l) files as packed"
rm -rf "$T"
