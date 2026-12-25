#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
"""Compare rct_mini (the badge's zip and PNG readers) with Python's zipfile and
Pillow. Usage: test-mini.py <test-mini binary> <work folder> <.parkobj>..."""
import io, os, subprocess, sys, zipfile, zlib
from PIL import Image

exe, work, archives = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(work, exist_ok=True)
bad = 0
checked = 0

def decode(path, expand):
    raw = os.path.join(work, "out.raw")
    r = subprocess.run([exe, "png", path, raw, "1" if expand else "0"], capture_output=True, text=True)
    if r.returncode != 0:
        return None, r.stdout.strip()
    w, h, rgba = (int(v) for v in r.stdout.split())
    return (w, h, rgba, open(raw, "rb").read()), ""

def check_png(name, blob):
    global bad, checked
    path = os.path.join(work, "in.png")
    open(path, "wb").write(blob)
    im = Image.open(io.BytesIO(blob))
    got, why = decode(path, True)
    want = im.convert("RGBA").tobytes()
    if im.mode in ("I;16", "I;16B", "I"):
        # Pillow does not scale 16 bits to 8 the way libpng's STRIP_16 does.
        want = Image.merge("RGBA", [im.point(lambda v: v >> 8).convert("L")] * 3 + [Image.new("L", im.size, 255)]).tobytes()
    checked += 1
    if got is None or got[:3] != (im.width, im.height, 1) or got[3] != want:
        bad += 1
        print("DIFFERENT (32)", name, im.mode, why)
    if im.mode in ("P", "L", "1"):
        got, why = decode(path, False)
        want = im.tobytes() if im.mode != "1" else bytes(1 if v else 0 for v in im.convert("L").tobytes())
        if im.mode == "L" and im.info.get("_bits", 8) < 8:
            want = bytes(v >> (8 - im.info["_bits"]) for v in want)
        checked += 1
        if got is None or got[:3] != (im.width, im.height, 0) or got[3] != want:
            bad += 1
            print("DIFFERENT (index)", name, im.mode, why)

for a in archives:
    r = subprocess.run([exe, "zip", a], capture_output=True, text=True)
    mine = r.stdout.splitlines()
    with zipfile.ZipFile(a) as z:
        theirs = []
        for i in z.infolist():
            data = z.read(i)
            theirs.append("%s %d %08x" % (i.filename, len(data), zlib.crc32(data)))
            if i.filename.lower().endswith(".png"):
                check_png(a + ":" + i.filename, data)
    checked += 1
    if mine != theirs:
        bad += 1
        print("DIFFERENT (zip)", a)

# Pictures of every kind that the reader takes, with every row filter.
import random
random.seed(1)
base = Image.new("RGBA", (37, 23))
base.putdata([(random.randrange(256), (x * 7) % 256, (x // 37) * 11 % 256, random.choice((0, 128, 255))) for x in range(37 * 23)])
variants = {"RGBA": base, "RGB": base.convert("RGB"), "L": base.convert("L"), "LA": base.convert("LA"),
            "P": base.convert("RGB").quantize(200), "P16": base.convert("RGB").quantize(16),
            "P4": base.convert("RGB").quantize(4), "P2": base.convert("RGB").quantize(2), "1": base.convert("1")}
for name, im in variants.items():
    for kw in ({}, {"optimize": True}, {"compress_level": 0}):
        b = io.BytesIO()
        extra = dict(kw)
        if name.startswith("P") and name != "P":
            extra["bits"] = {"P16": 4, "P4": 2, "P2": 1}[name]
        im.save(b, "PNG", **extra)
        check_png("made:%s%s" % (name, kw), b.getvalue())
pt = base.convert("RGB").quantize(64)
b = io.BytesIO()
pt.save(b, "PNG", transparency=bytes([0, 128, 255] * 21 + [7]))
check_png("made:P+tRNS", b.getvalue())

print("%d checks, %d different" % (checked, bad))
sys.exit(1 if bad else 0)
