#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Packs the files that one park needs into archives for the badge's SD card.

    make-data.py --list files.txt --assets <RCT Classic's Assets or an RCT2 folder>
                 --openrct2 <OpenRCT2's data folder> --out <folder> [--part-mb 12]

All of RollerCoaster Tycoon Classic's Assets is 357 MB, and over badgelink a
megabyte takes 15 seconds. A park needs a tenth of it. files.txt is the list
of the files that the PC build of this port opened while it loaded the park
and drew it once (made with strace on the PC build: the paths it opened). This tool sorts
those files into the folders that OpenRCT2 0.3.5.1 looks in and writes them
as rct-1.tgz, rct-2.tgz, ... of at most --part-mb megabytes each. Copy the
archives to /sd/rct; the app unpacks them at its next start.

    Data/g1.dat                 the game's sprites
    ObjData/*.pob, *.DAT        the game's objects
    Data/css*.dat, *.ogg        the game's sounds and music (with --add: a second set of
                                archives for a card that has a park, as for one more park)
    Scenarios/*.sea, *.sc6      the park
    openrct2/                   OpenRCT2's own g2.dat, texts and objects

The game's files are the owner's copy: the archives hold them, so they are
not for a repository or a release.
"""
import argparse
import io
import os
import sys
import tarfile


def place(path, assets, openrct2):
    """The path on the card for a file of the PC, or None for a file that stays."""
    real = os.path.realpath(path)
    if not os.path.isfile(real):
        return None
    if real.startswith(openrct2 + os.sep):
        return "openrct2/" + os.path.relpath(real, openrct2)
    if real.startswith(assets + os.sep):
        rel = os.path.relpath(real, assets)
        name = os.path.basename(rel)
        low = name.lower()
        if os.sep in rel:
            # An RCT2 folder has the three folders already.
            top = rel.split(os.sep)[0].lower()
            folder = {"data": "Data", "objdata": "ObjData", "scenarios": "Scenarios"}.get(top)
            return f"{folder}/{name}" if folder else None
        if low.endswith((".sea", ".sc6", ".sv6")):
            return "Scenarios/" + name
        if low.endswith(".pob"):
            return "ObjData/" + name
        if low.endswith((".dat", ".ogg")):
            return "Data/" + name
    return None


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--list", required=True)
    p.add_argument("--assets", required=True)
    p.add_argument("--openrct2", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--part-mb", type=float, default=12)
    p.add_argument("--name", default="rct", help="the archives are <name>-1.tgz, <name>-2.tgz, ...")
    p.add_argument("--add", action="store_true", help="files for a card that has a park already: no g1.dat or park needed")
    a = p.parse_args()
    assets, openrct2 = os.path.realpath(a.assets), os.path.realpath(a.openrct2)

    files = {}
    for line in open(a.list, encoding="utf-8"):
        path = line.rstrip("\n")
        to = place(path, assets, openrct2)
        if to:
            files[to] = os.path.realpath(path)
    if not files:
        sys.exit("make-data: the list names no file of the game")
    if not a.add and (not any(t.startswith("Data/") for t in files) or not any(t.startswith("Scenarios/") for t in files)):
        sys.exit("make-data: the list names no g1.dat or no park")

    os.makedirs(a.out, exist_ok=True)
    limit = int(a.part_mb * 1024 * 1024)
    total, part, tar, raw = 0, 0, None, None
    # Large files first: g1.dat fills a part of its own.
    for to in sorted(files, key=lambda t: (-os.path.getsize(files[t]) // limit, t)):
        size = os.path.getsize(files[to])
        if tar is None or (raw.tell() > 0 and raw.tell() + size // 2 > limit):
            if tar:
                tar.close()
                raw.close()
            part += 1
            raw = open(os.path.join(a.out, f"{a.name}-{part}.tgz"), "wb")
            tar = tarfile.open(fileobj=raw, mode="w:gz", compresslevel=9, format=tarfile.USTAR_FORMAT)
        info = tarfile.TarInfo(to)
        info.size = size
        info.mode = 0o644
        with open(files[to], "rb") as f:
            tar.addfile(info, f)
        raw.flush()
        total += size
    tar.close()
    raw.close()
    packed = 0
    for n in range(1, part + 1):
        size = os.path.getsize(os.path.join(a.out, f"{a.name}-{n}.tgz"))
        packed += size
        print(f"{a.name}-{n}.tgz  {size / 1e6:6.2f} MB")
    print(f"{len(files)} files, {total / 1e6:.2f} MB; {part} archives, {packed / 1e6:.2f} MB")


if __name__ == "__main__":
    main()
