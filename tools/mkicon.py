#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
"""Draws the app's icons: a coaster track with a hill and a loop on its posts,
and one small train. Drawn from nothing: no game artwork.

    tools/mkicon.py            # writes metadata/icon16.png, icon32.png, icon64.png
"""
import math
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "metadata")
BIG = 512  # drawn large, then scaled down
SKY = (86, 170, 232)
GRASS = (62, 150, 62)
TRACK = (214, 48, 40)
POST = (236, 236, 228)
TRAIN = (250, 208, 40)


def track():
    """The centre line: a hill on the left, then a loop, then the run out."""
    points = []
    for i in range(0, 41):  # the hill
        t = i / 40
        points.append((20 + 200 * t, 380 - 250 * math.sin(math.pi * t) ** 2 * (1 - 0.25 * t)))
    cx, cy, r = 330, 250, 120
    for i in range(0, 61):  # the loop, from its foot round to its foot
        a = math.pi / 2 + 2 * math.pi * i / 60
        points.append((cx - 20 + 40 * i / 60 + r * math.cos(a), cy + 10 + r * math.sin(a)))
    for i in range(1, 11):
        points.append((350 + 14 * i, 380))
    return points


def draw():
    image = Image.new("RGB", (BIG, BIG), SKY)
    d = ImageDraw.Draw(image)
    d.rectangle([0, 400, BIG, BIG], fill=GRASS)
    line = track()
    for x, y in line[4:40:6] + line[-8::4]:  # posts under the hill and the run out
        d.line([(x, y), (x, 400)], fill=POST, width=12)
    d.line([(330, 372), (330, 400)], fill=POST, width=12)
    d.line(line, fill=TRACK, width=30, joint="curve")
    x, y = line[16]
    d.ellipse([x - 34, y - 52, x + 34, y + 4], fill=TRAIN, outline=(60, 40, 10), width=6)
    return image


def main():
    big = draw()
    for size in (16, 32, 64):
        big.resize((size, size), Image.LANCZOS).save(os.path.join(OUT, "icon%d.png" % size))
        print("icon%d.png" % size)


if __name__ == "__main__":
    main()
