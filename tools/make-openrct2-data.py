#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes rct-openrct2.tgz: OpenRCT2's own data for the badge's SD card.

    make-openrct2-data.py --cli <openrct2-cli of tools/host/build.sh> --out <folder>
                          [--release <OpenRCT2-0.3.5.1-linux-i686.tar.gz>] [--work <folder>]
                          [--no-sandbox]

The engine needs the folder "data" of OpenRCT2 0.3.5.1 next to the game's
files: g2.dat (its own sprites), language/ (its texts) and object/ (2,144
descriptions of the game's objects). The player had to copy that folder, and
the engine then made a list of the objects at its first start, which takes
17 minutes on the badge. This tool takes the folder from OpenRCT2's own
release, makes the list on the PC with this port's build of the engine, and
packs both. The app unpacks the archive at its next start, to /sd/rct:

    openrct2/g2.dat, language/, object/   as in OpenRCT2's release
    openrct2/objects.idx                  the list; the app copies it to the user folder
    openrct2/version.txt                  what the app compares, to unpack only once
    openrct2/licence.txt, contributors.md, OBJECTS.txt   whose work this is

It also writes rct-openrct2.zip: the same files as a folder rct/openrct2, for
copying to the card with a card reader, which saves the 5 minutes that the
badge needs to unpack 2,175 small files.

No file of the game is in it: OpenRCT2's data is GPL-3.0 (g2.dat, the texts)
and CC BY 4.0 (the objects, github.com/OpenRCT2/objects).

The list holds the paths of the files as the badge sees them, so it is made
with the folder at /sd/rct/openrct2: in a bubblewrap sandbox when there is
`bwrap`, or else (and with --no-sandbox, as in CI) with a copy in /sd/rct
itself, which this user must be able to make or write.
"""
import argparse
import gzip
import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

VERSION = "0.3.5.1"
OBJECTS = "1.0.21"
# Raise the last number when the archive changes for the same OpenRCT2: the app
# (RCT_DATA_VERSION in rct_tanmatsu.h) unpacks again when this differs.
DATA_VERSION = VERSION + "-1"
RELEASE = "OpenRCT2-%s-linux-i686.tar.gz" % VERSION
URL = "https://github.com/OpenRCT2/OpenRCT2/releases/download/v%s/%s" % (VERSION, RELEASE)
SHA256 = "87a2acd358cfc17cf0345de1678488c36a6b48877ceab1cd2791f552cb546cf3"
CARD = "/sd/rct"

OBJECTS_TXT = """The folder "object" holds the official objects for OpenRCT2, version %s,
unchanged, as they are in the release of OpenRCT2 %s.

  Source:  https://github.com/OpenRCT2/objects
  Licence: Creative Commons Attribution 4.0 International (CC BY 4.0),
           https://creativecommons.org/licenses/by/4.0/
  By:      the OpenRCT2 developers and contributors (contributors.md)

g2.dat and the folder "language" are part of OpenRCT2 %s itself
(https://github.com/OpenRCT2/OpenRCT2), GNU General Public License version 3:
licence.txt.

objects.idx is a list of the objects, made from these files with the Tanmatsu
port's build of OpenRCT2 (https://github.com/annejan/tanmatsu-rct).
""" % (OBJECTS, VERSION, VERSION)


def fetch(path):
    if not os.path.isfile(path):
        print("downloading", URL)
        urllib.request.urlretrieve(URL, path + ".part")
        os.replace(path + ".part", path)
    with open(path, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest != SHA256:
        sys.exit("%s: sha256 %s, expected %s" % (path, digest, SHA256))


def stage(release, work):
    """Unpacks data/g2.dat, data/language and data/object of the release into work/openrct2."""
    root = os.path.join(work, "openrct2")
    shutil.rmtree(root, ignore_errors=True)
    os.makedirs(root)
    keep = ("OpenRCT2/data/g2.dat", "OpenRCT2/data/language/", "OpenRCT2/data/object/")
    docs = {"OpenRCT2/doc/licence.txt": "licence.txt", "OpenRCT2/doc/contributors.md": "contributors.md"}
    with tarfile.open(release) as tar:
        for member in tar:
            if not member.isfile():
                continue
            name = member.name
            if name in docs:
                to = docs[name]
            elif name.startswith(keep) and not name.endswith("/zipversion"):
                to = name[len("OpenRCT2/data/"):]
            else:
                continue
            if ".." in to.split("/") or to.startswith("/"):
                sys.exit("unexpected name in the release: " + name)
            path = os.path.join(root, to)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                shutil.copyfileobj(tar.extractfile(member), f)
    with open(os.path.join(root, "OBJECTS.txt"), "w") as f:
        f.write(OBJECTS_TXT)
    with open(os.path.join(root, "version.txt"), "w") as f:
        f.write(DATA_VERSION + "\n")
    return root


def scan(cli, root, work, sandbox):
    """Runs the port's PC build of the engine over root as /sd/rct/openrct2; returns objects.idx."""
    user = os.path.join(work, "user")
    shutil.rmtree(user, ignore_errors=True)
    os.makedirs(user)
    # The badge's language: the list is made again for another one.
    with open(os.path.join(user, "config.ini"), "w") as f:
        f.write("[general]\nlanguage = en-GB\n")
    cli = os.path.realpath(cli)
    run = [cli, "scan-objects", CARD, "--user-data-path=" + CARD + "/user", "--openrct2-data-path=" + CARD + "/openrct2"]
    env = dict(os.environ, RCT_LIGHT_SCAN="1", HOME=CARD + "/user")
    env.pop("XDG_CONFIG_HOME", None)
    if sandbox and shutil.which("bwrap"):
        binds = []
        for d in ("/usr", "/lib", "/lib64", "/etc", "/bin", "/sbin", "/opt"):
            if os.path.exists(d):
                binds += ["--ro-bind", d, d]
        run = (["bwrap"] + binds + ["--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp", "--dir", CARD,
               "--ro-bind", root, CARD + "/openrct2", "--bind", user, CARD + "/user",
               "--ro-bind", os.path.dirname(cli), os.path.dirname(cli)] + run)
    else:
        # Real folders, not links: the engine resolves a link, and the list
        # would hold the paths of this PC.
        os.makedirs(CARD, exist_ok=True)
        for name, source in (("openrct2", root), ("user", user)):
            shutil.rmtree(os.path.join(CARD, name), ignore_errors=True)
            shutil.copytree(source, os.path.join(CARD, name))
        user = os.path.join(CARD, "user")
    subprocess.run(run, env=env, check=True, stdout=subprocess.DEVNULL)
    path = os.path.join(user, "objects.idx")
    with open(path, "rb") as f:
        head = f.read(0x30)
    count = int.from_bytes(head[0x28:0x2c], "little")
    files = sum(len([n for n in names if n.endswith((".json", ".parkobj"))]) for _, _, names in os.walk(os.path.join(root, "object")))
    if head[4:8] != b"OIDX" or count != files or int.from_bytes(head[0x0a:0x0c], "little") != 8:
        sys.exit("objects.idx: not a list of the %d objects in en-GB (count %d)" % (files, count))
    with open(path, "rb") as f:
        named = f.read().count((CARD + "/openrct2/object/").encode())
    if named != files:
        sys.exit("objects.idx: %d of %d paths are the badge's (%s/openrct2/object/...)" % (named, files, CARD))
    # The header has padding that the engine does not set or read (after the
    # language, in the folder's numbers and after the count): zero, so that
    # the same files give the same archive.
    with open(path, "r+b") as f:
        for at in (0x0c, 0x14, 0x2c):
            f.seek(at)
            f.write(bytes(4))
    return path, count


def pack(root, out):
    """One archive in the form the app's unpacker reads: ustar, names under 100 characters."""
    names = []
    for folder, dirs, files in os.walk(root):
        dirs.sort()
        for name in sorted(files):
            names.append(os.path.relpath(os.path.join(folder, name), os.path.dirname(root)))
    path = os.path.join(out, "rct-openrct2.tgz")
    raw = io.BytesIO()
    # version.txt last: after a power cut the archive is unpacked again.
    names.sort(key=lambda n: n == "openrct2/version.txt")
    with gzip.GzipFile(fileobj=raw, mode="wb", compresslevel=9, mtime=0) as packed, tarfile.open(
        fileobj=packed, mode="w", format=tarfile.USTAR_FORMAT
    ) as tar:
        for name in names:
            if len(name) > 99:
                sys.exit("name too long for the unpacker: " + name)
            info = tarfile.TarInfo(name)
            with open(os.path.join(os.path.dirname(root), name), "rb") as f:
                data = f.read()
            info.size = len(data)
            info.mode = 0o644
            tar.addfile(info, io.BytesIO(data))
    with open(path, "wb") as f:
        f.write(raw.getvalue())
    # The same files as a plain folder, for a player who has the card in a
    # card reader anyway (for the game's files): unpack it on the PC and copy
    # the folder "rct" to the card. The app then finds version.txt and does
    # not unpack the archive, which takes it 5 minutes.
    with zipfile.ZipFile(os.path.join(out, "rct-openrct2.zip"), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in names:
            info = zipfile.ZipInfo("rct/" + name, date_time=(2021, 7, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            with open(os.path.join(os.path.dirname(root), name), "rb") as f:
                z.writestr(info, f.read())
    return path, len(names)


def check_version():
    """The app unpacks by this number: the header must name the same one."""
    header = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "components", "openrct2", "port", "rct_tanmatsu.h")
    with open(header) as f:
        if '#define RCT_DATA_VERSION "%s"' % DATA_VERSION not in f.read():
            sys.exit("RCT_DATA_VERSION in rct_tanmatsu.h is not %s" % DATA_VERSION)


def main():
    check_version()
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--release")
    ap.add_argument("--work")
    ap.add_argument("--no-sandbox", action="store_true", help="use /sd/rct itself, not bubblewrap")
    a = ap.parse_args()
    out = os.path.realpath(a.out)
    work = os.path.realpath(a.work or os.path.join(out, "work"))
    os.makedirs(work, exist_ok=True)
    release = a.release or os.path.join(work, RELEASE)
    fetch(release)
    root = stage(release, work)
    idx, count = scan(a.cli, root, work, not a.no_sandbox)
    shutil.copyfile(idx, os.path.join(root, "objects.idx"))
    path, files = pack(root, out)
    print("%s: %d files, %d bytes, a list of %d objects, data version %s" % (path, files, os.path.getsize(path), count, DATA_VERSION))


if __name__ == "__main__":
    main()
