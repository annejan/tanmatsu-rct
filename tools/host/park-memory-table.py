#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
"""The verdict for each park from a result file of park-memory.sh.

    park-memory-table.py <result file> [-v]

The model is two numbers, from six parks that were tried on the badge on
2026-12-27 with the build before the memory work: Dynamite Dunes, the largest
that fitted, had a peak of 19.91 MB on the PC and Evergreen Gardens, the
smallest that did not, 22.20 MB. A park at or under FITS is "fits", at or over
NO is "no", between them nobody knows. The PC counts 64-bit sizes, so these
are not the badge's megabytes; only the order of the parks is used.
"""
import sys

FITS, NO = 19.95, 22.15

rows = []
for line in open(sys.argv[1]):
    p = line.rstrip("\n").split("|")
    if len(p) < 5:
        continue
    f = p[3].split()
    d = dict(zip(f[0::2], f[1::2]))
    rows.append((p[0], p[1], int(p[2]), int(d.get("peak", 0)), int(d.get("largest", 0))))
count = {}
for edition, park, rc, peak, largest in sorted(rows, key=lambda r: (r[0], r[3])):
    mb = peak / 1e6
    verdict = "fits" if mb <= FITS else ("no" if mb >= NO else "unknown")
    why = ""
    if verdict != "fits":
        why = "total"
        if largest > 5e6:
            # The file as stored and decoded, both in memory: 11.4 MB that are not the park's own.
            why = "one block of %.1f MB" % (largest / 1e6) + (" and total" if mb - 11.4 > FITS else "")
    if rc != 0 or peak == 0:
        verdict, why = "PC run failed", ""
    count[(edition, verdict)] = count.get((edition, verdict), 0) + 1
    if "-v" in sys.argv:
        print(f"{edition:8} {mb:6.2f} {verdict:8} {why:30} {park}")
for key in sorted(count):
    print(key[0], key[1], count[key])
