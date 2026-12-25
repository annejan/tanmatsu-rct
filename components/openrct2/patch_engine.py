#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
"""Makes the engine tree that is compiled; the submodule stays as upstream has it.

    patch_engine.py <output folder> [--all]

Copies OpenRCT2/src (with --all the whole checkout, for the PC build with
upstream's own CMake) to the output folder, lays port/overlay over it and
applies the edits below. An edit is (old text, new text, count): the old text
must be in the upstream file exactly `count` times, or this stops, so a
submodule update that moves the text is seen at once. A file is written only
when its content changes, so a second run compiles nothing again.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ENGINE = os.path.join(HERE, "OpenRCT2")
OVERLAY = os.path.join(HERE, "port", "overlay")

PATCHES = {
    # --- Sprite pixels stay on the card (port/overlay/.../rct_store.h) ---
    "src/openrct2/drawing/Drawing.Sprite.cpp": [
        ('#include <vector>\n', '#include <vector>\n#include "rct_store.h"\n', 1),
        # g1.dat: keep the index, leave the 16.5 MB of pixels in the file
        ("""        _g1.data = fs.ReadArray<uint8_t>(_g1.header.total_size);

        // Fix entry data offsets
        for (uint32_t i = 0; i < _g1.header.num_entries; i++)
        {
            _g1.elements[i].offset += reinterpret_cast<uintptr_t>(_g1.data.get());
        }
""", """        rct_store_adopt_file(
            path.c_str(), fs.GetPosition(), _g1.header.total_size, _g1.elements.data(), _g1.header.num_entries);
""", 1),
        ("""        _g2.data = fs.ReadArray<uint8_t>(_g2.header.total_size);

        // Fix entry data offsets
        for (uint32_t i = 0; i < _g2.header.num_entries; i++)
        {
            _g2.elements[i].offset += reinterpret_cast<uintptr_t>(_g2.data.get());
        }
""", """        rct_store_adopt_file(path, fs.GetPosition(), _g2.header.total_size, _g2.elements.data(), _g2.header.num_entries);
""", 1),
        ("const rct_g1_element* gfx_get_g1_element(int32_t image_id)\n{",
         """static const rct_g1_element* gfx_get_g1_element_stored(int32_t image_id);
const rct_g1_element* gfx_get_g1_element(int32_t image_id)
{
    return rct_store_resolve(gfx_get_g1_element_stored(image_id));
}
static const rct_g1_element* gfx_get_g1_element_stored(int32_t image_id)
{""", 1),
    ],
    "src/openrct2/object/ImageTable.cpp": [
        ('#include "ObjectFactory.h"', '#include "ObjectFactory.h"\n#include "../drawing/rct_store.h"', 1),
        ("""    RequiredImage(const rct_g1_element& orig)
    {
""", """    RequiredImage(const rct_g1_element& stored)
    {
        const rct_g1_element& orig = *rct_store_resolve(&stored);
""", 1),
        ("        auto orig = getter(idx);", "        auto orig = rct_store_resolve(getter(idx));", 1),
        # The sprites of a loaded object go to the pack file, not to the heap
        ("""        newg1.offset = new uint8_t[length];
        std::copy_n(g1->offset, length, newg1.offset);
""", """        newg1.offset = rct_store_put(g1->offset, length);
""", 1),
        ("            delete[] entry.offset;\n        }\n    }\n}", "            rct_store_release(entry.offset);\n        }\n    }\n}", 1),
    ],
}


def read(path):
    with open(path, "rb") as f:
        return f.read()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if len(args) != 1:
        sys.exit(__doc__)
    out = os.path.abspath(args[0])
    whole = "--all" in sys.argv
    top = ENGINE if whole else os.path.join(ENGINE, "src")
    if not os.path.isdir(os.path.join(ENGINE, "src")):
        sys.exit(f"{ENGINE} is empty. Run: git submodule update --init")

    files = {}
    for folder, dirs, names in os.walk(top):
        dirs[:] = [d for d in dirs if d != ".git"]
        for name in names:
            path = os.path.join(folder, name)
            if os.path.islink(path):
                continue
            files[os.path.relpath(path, ENGINE)] = read(path)
    for folder, _, names in os.walk(OVERLAY):
        for name in names:
            path = os.path.join(folder, name)
            files[os.path.relpath(path, OVERLAY)] = read(path)

    wrong = 0
    for rel, edits in PATCHES.items():
        if rel not in files:
            print(f"patch_engine: {rel} is not in the tree", file=sys.stderr)
            wrong += 1
            continue
        text = files[rel].decode("utf-8")
        for old, new, count in edits:
            found = text.count(old)
            if found != count:
                print(f"patch_engine: {rel}: expected {count}, found {found}: {old[:70]!r}", file=sys.stderr)
                wrong += 1
                continue
            text = text.replace(old, new)
        files[rel] = text.encode("utf-8")
    if wrong:
        sys.exit(1)

    written = 0
    for rel, data in files.items():
        path = os.path.join(out, rel)
        if os.path.isfile(path) and read(path) == data:
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
        if os.access(os.path.join(ENGINE, rel), os.X_OK):
            os.chmod(path, 0o755)
        written += 1
    # Files of an older run that are no longer made
    for folder, dirs, names in os.walk(os.path.join(out, "src")):
        for name in names:
            rel = os.path.relpath(os.path.join(folder, name), out)
            if rel not in files:
                os.remove(os.path.join(folder, name))
    print(f"patch_engine: {len(files)} files, {written} written")


if __name__ == "__main__":
    main()
