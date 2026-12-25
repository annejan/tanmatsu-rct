#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
# The badge's zip and PNG readers (port/plugin/rct_mini.cpp) against Python's
# zipfile and Pillow, on the PC:   tools/host/test-mini.sh <.parkobj>...
set -eu
R=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$R/host/mini"
taskset -c 3 g++ -std=gnu++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -I"$R/components/openrct2/port/plugin" \
  "$R/tools/host/test-mini.cpp" "$R/components/openrct2/port/plugin/rct_mini.cpp" -lz -o "$R/host/mini/test-mini"
taskset -c 3 python3 -I "$R/tools/host/test-mini.py" "$R/host/mini/test-mini" "$R/host/mini/work" "$@"
