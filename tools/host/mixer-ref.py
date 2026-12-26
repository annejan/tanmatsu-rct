#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""PC only: a second mixer, to check the badge's (port/app/rct_mixer.c).

Plays a scene of tools/host/test-mixer.c with the rules of upstream's
openrct2-ui/audio (volume 0 to 128, a pan gain for each side, a rate, a
change of volume spread over one block, a start from silence, a stop that
fades in one block), in floating point, with the sound files decoded by
ffmpeg, and compares the result with the WAV that test-mixer wrote.

  mixer-ref.py <data folder> <scene> <wav of test-mixer> [most difference]
"""
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np

BLOCK = 256
RATE = 22050
NAMES = """CLIMB4 TRACKS1 TRACKS3 COASTER4 BCLICK2 BRELESE1 BUILDLAN COASTER2 COASTER3 COASTER5 COASTER7 COASTER8 TRACKS2 BUY1
EXPLOS1 SPLOSH1 BSPLASH2 SSPLASH1 STEAMWH6 train+steamwhistle coaster_splash1 kart4 Rocket_launch1 Rocket_launch2 Vomit1
Vomit2 Vomit3 Vomit4 Rain4_stereo Thunder1 Thunder2 Train_tracks Water_river Balloonpop2 Metal_Hammer3 Screams1 toilet3
BCLICK3 duck2 warning1 window1 Laugh6 Laugh8 Laugh17 Applause Horror_effect3 Scream_3 Scream_2 airbrakes4 airbrakes3
error_1 airbrakes2a Dragon_Fyre_lift_hill_(Arrow_steel) Comet_lift_hill_(woodie)_2 Zachs_Zoomer_running_(woodie)_2
Arrow_wild_mouse_lift_hill_2 Raging_Bull_lift_hill_(B&M_steel)_2 Chang_running_roar_2 Scream_1a
bell5_streetcar_double_2 doorcreak6 doorcreak6r portcullis1""".split()


def decode(path):
    """Frames as a float array (n, channels), the rate, and the bytes a frame counts for in the engine."""
    head = path.open("rb").read(4)
    probe = subprocess.run(
        ["ffprobe", "-v", "error", "-show_entries", "stream=channels,sample_rate,bits_per_sample", "-of", "csv=p=0", str(path)],
        capture_output=True, text=True, check=True).stdout.strip().split(",")
    rate, channels, bits = int(probe[0]), int(probe[1]), int(probe[2])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "s16le", "-"], capture_output=True, check=True).stdout
    pcm = np.frombuffer(raw, dtype="<i2").reshape(-1, channels).astype(np.float64)
    if head == b"OggS":
        # ffmpeg gives the whole last block; the file's last page says where the sound ends.
        data = path.read_bytes()
        last = data.rfind(b"OggS\0")
        pcm = pcm[:struct.unpack_from("<q", data, last + 6)[0]]
    return pcm, rate, (channels * bits // 8 if head == b"RIFF" else 2)


def find(folder, name):
    path = folder / name
    if not path.exists() and name.lower().endswith(".dat"):
        path = folder / (name[:-4] + ".ogg")
    return path


def effect(folder, number):
    css1 = folder / "css1.dat"
    if css1.exists():
        data = css1.read_bytes()
        at = struct.unpack_from("<I", data, 4 + 4 * number)[0]
        size, _, channels, rate = struct.unpack_from("<IHHI", data, at)
        pcm = np.frombuffer(data, dtype="<i2", count=size // 2, offset=at + 22).reshape(-1, channels).astype(np.float64)
        return pcm, rate
    pcm, rate, _ = decode(folder / (NAMES[number] + ".ogg"))
    return pcm, rate


class Channel:
    def __init__(self, pcm, rate, loop, stream, per_frame=2):
        self.pcm, self.source_rate, self.loop, self.stream, self.per_frame = pcm, rate, loop, stream, per_frame
        self.volume, self.left, self.right, self.rate = 128, 32768, 32768, 65536
        self.old = (0, 0)
        self.pos, self.frac = 0, 0
        self.done = self.stopping = self.gone = False
        self.group = 1 if stream else 0

    def mix(self, acc, gains):
        if self.done or self.gone:
            return
        gain = 0 if self.stopping else (self.volume * gains[self.group]) >> 7
        new = ((gain * self.left) >> 15, (gain * self.right) >> 15)
        step = self.rate * self.source_rate // RATE
        n = len(self.pcm)
        stereo = self.pcm.shape[1] == 2
        for i in range(BLOCK):
            if self.pos >= n:
                if self.loop == 0:
                    self.done = True
                    break
                if self.loop > 0 and not self.stream:
                    self.loop -= 1
                self.pos %= n
            nxt = self.pos + 1
            if nxt >= n:
                nxt = 0 if (self.loop != 0) else self.pos
            f = self.frac / 65536.0
            a, b = self.pcm[self.pos], self.pcm[nxt]
            left = a[0] + (b[0] - a[0]) * f
            right = a[1] + (b[1] - a[1]) * f if stereo else left
            acc[i, 0] += left * (self.old[0] + (new[0] - self.old[0]) * i / BLOCK) / 32768.0
            acc[i, 1] += right * (self.old[1] + (new[1] - self.old[1]) * i / BLOCK) / 32768.0
            self.frac += step
            self.pos += self.frac >> 16
            self.frac &= 0xffff
        self.old = new
        if self.stopping:
            self.gone = True


def main():
    folder, scene, wav = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    most = float(sys.argv[4]) if len(sys.argv) > 4 else 24.0
    channels, gains, blocks, block = {}, [32768, 32768], [], 0
    cache = {}
    for line in scene.read_text().splitlines():
        words = line.split()
        if not words or words[0].startswith("#"):
            continue
        at, command, rest = int(words[0]), words[1], words[2:]
        while block < at:
            acc = np.zeros((BLOCK, 2))
            for c in channels.values():
                c.mix(acc, gains)
            blocks.append(acc)
            block += 1
        if command == "effect":
            name, number, loop, volume, left, right, rate = rest[0], *map(int, rest[1:])
            if ("e", number) not in cache:
                cache[("e", number)] = effect(folder, number)
            c = Channel(*cache[("e", number)], loop, False)
            c.volume, c.left, c.right, c.rate = volume, left, right, rate
            channels[name] = c
        elif command == "file":
            name, path = rest[0], rest[1]
            loop, volume, left, right, rate, seek = map(int, rest[2:])
            if path not in cache:
                cache[path] = decode(find(folder, path))
            pcm, source_rate, per_frame = cache[path]
            c = Channel(pcm, source_rate, loop, True, per_frame)
            c.volume, c.left, c.right, c.rate = volume, left, right, rate
            c.pos = seek // per_frame if seek // per_frame < len(pcm) else 0
            channels[name] = c
        elif command == "volume":
            channels[rest[0]].volume = int(rest[1])
        elif command == "pan":
            channels[rest[0]].left, channels[rest[0]].right = int(rest[1]), int(rest[2])
        elif command == "rate":
            channels[rest[0]].rate = int(rest[1])
        elif command == "stop":
            c = channels[rest[0]]
            if c.done or c.old == (0, 0):
                c.gone = True
            else:
                c.stopping = True
        elif command == "gains":
            gains = [int(rest[0]), int(rest[1])]
        elif command == "offset":
            c = channels[rest[0]]
            print(f"offset {rest[0]} {c.pos * c.per_frame if c.stream else c.pos * 2 * c.pcm.shape[1]} playing {int(not c.done)}")
        elif command == "end":
            break
    want = np.clip(np.concatenate(blocks), -32768, 32767)
    data = wav.read_bytes()[44:]
    got = np.frombuffer(data, dtype="<i2").reshape(-1, 2).astype(np.float64)
    if len(got) != len(want):
        print(f"DIFFERENT length: {len(got)} frames, expected {len(want)}")
        return 1
    difference = np.abs(got - want)
    worst = difference.max()
    where = int(difference.max(axis=1).argmax())
    rms = float(np.sqrt((difference ** 2).mean()))
    loud = float(np.sqrt((want ** 2).mean()))
    print(f"{len(want)} frames, level {loud:.1f} rms, peak {np.abs(want).max():.0f}; difference: most {worst:.1f} "
          f"(frame {where}, block {where // BLOCK}), rms {rms:.2f}")
    return 0 if worst <= most and loud > 100 else 1


sys.exit(main())
