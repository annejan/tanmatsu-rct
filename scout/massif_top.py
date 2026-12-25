#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Print the peak snapshot of a massif file: top-level allocation sites, with the
first frame that is in OpenRCT2's own sources. Usage: massif_top.py <massif.out> [depth]"""
import re, subprocess, sys
out = subprocess.run(["ms_print", "--threshold=0.3", sys.argv[1]], capture_output=True, text=True).stdout
lines = out.splitlines()
# find the peak snapshot number
m = re.search(r"(\d+) \(peak\)", out)
peak = sys.argv[2] if len(sys.argv) > 2 else m.group(1)
# locate the table row of the peak, then the tree after it
start = None
for i, l in enumerate(lines):
    if re.match(r"\s*%s\s+[\d,]+\s+[\d,]+" % peak, l):
        start = i
        print(l)
        break
i = start + 1
cur = None
while i < len(lines) and not lines[i].startswith("----"):
    l = lines[i]
    if l.startswith("->"):
        cur = l
        m = re.match(r"->([\d.]+)% \(([\d,]+)B\)", l)
        frames = [l]
        j = i + 1
        while j < len(lines) and not lines[j].startswith("->") and not lines[j].startswith("----"):
            frames.append(lines[j]); j += 1
        own = [f for f in frames if re.search(r"\((?!unique_ptr|new_alloc|alloc|stl_|basic_string|vector|IStream|segmented|std_function|hashtable|shared_ptr)[A-Za-z0-9_.]+\.(cpp|h|hpp):\d+\)", f)]
        tag = own[0].split(": ", 1)[-1].strip() if own else frames[0].split(": ", 1)[-1]
        if m:
            print("%12s  %6s%%  %s" % (m.group(2), m.group(1), tag[:150]))
        i = j
    else:
        i += 1
