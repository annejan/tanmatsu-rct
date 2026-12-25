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
import re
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
    # --- The engine's log lines go to the port (the card on the badge) ---
    "src/openrct2/Diagnostic.cpp": [
        ("static void diagnostic_print(", 'extern "C" void rct_host_log(const char* line);\nstatic void diagnostic_print(', 1),
        ("""    auto stream = diagnostic_get_stream(level);
    if (stream == stdout)
        Console::WriteLine("%s%s", prefix.c_str(), msg.c_str());
    else
        Console::Error::WriteLine("%s%s", prefix.c_str(), msg.c_str());
""", """#ifdef RCT_TANMATSU
    rct_host_log((prefix + msg).c_str());
#else
    auto stream = diagnostic_get_stream(level);
    if (stream == stdout)
        Console::WriteLine("%s%s", prefix.c_str(), msg.c_str());
    else
        Console::Error::WriteLine("%s%s", prefix.c_str(), msg.c_str());
#endif
""", 1),
    ],
    # --- The C library of the badge ---
    "src/openrct2/core/FileStream.cpp": [
        ("#if defined(__linux__) && !defined(__ANDROID__)", "#if defined(__linux__) && !defined(__ANDROID__) && !defined(RCT_TANMATSU)", 1),
    ],
    # std::random_device has no source on the badge and throws there.
    "src/openrct2/util/Util.cpp": [
        ("    static std::mt19937 _prng(std::random_device{}());", """#ifdef RCT_TANMATSU
    static std::mt19937 _prng(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
#else
    static std::mt19937 _prng(std::random_device{}());
#endif""", 1),
        ("#include <random>", "#include <chrono>\n#include <random>", 1),
    ],
    "src/openrct2/platform/Platform.Posix.cpp": [
        ("#    include <sys/stat.h>\n", """#    include <sys/stat.h>

#    ifdef RCT_TANMATSU
// No other programs to run.
static FILE* popen(const char*, const char*)
{
    return nullptr;
}
static int pclose(FILE*)
{
    return -1;
}
#    endif
""", 1),
    ],
    # --- No 16 MB block for every chunk that is decoded ---
    # Upstream allocates the largest size a chunk may have and lets the
    # operating system leave the unused pages out. The badge has no such
    # pages: a chunk gets a block of twice its packed size, doubled until it
    # fits, and a chunk with a known destination is decoded straight into it.
    "src/openrct2/rct12/SawyerChunkReader.h": [
        ("    static void* AllocateLargeTempBuffer();",
         """    static void* AllocateLargeTempBuffer();
    static uint8_t* DecodeGrowing(const void* src, const sawyercoding_chunk_header& header, size_t& length);""", 1),
    ],
    "src/openrct2/rct12/SawyerChunkReader.cpp": [
        ("""                auto buffer = static_cast<uint8_t*>(AllocateLargeTempBuffer());
                try
                {
                    size_t uncompressedLength = DecodeChunk(buffer, MAX_UNCOMPRESSED_CHUNK_SIZE, compressedData.get(), header);
""", """                size_t uncompressedLength = 0;
                auto buffer = DecodeGrowing(compressedData.get(), header, uncompressedLength);
                try
                {
""", 1),
        ("""        auto buffer = static_cast<uint8_t*>(AllocateLargeTempBuffer());
        sawyercoding_chunk_header header{ CHUNK_ENCODING_RLE, compressedDataLength };
        size_t uncompressedLength = DecodeChunk(buffer, MAX_UNCOMPRESSED_CHUNK_SIZE, compressedData.get(), header);
        if (uncompressedLength == 0)
        {
            throw SawyerChunkException(EXCEPTION_MSG_ZERO_SIZED_CHUNK);
        }
""", """        sawyercoding_chunk_header header{ CHUNK_ENCODING_RLE, compressedDataLength };
        size_t uncompressedLength = 0;
        auto buffer = DecodeGrowing(compressedData.get(), header, uncompressedLength);
        if (uncompressedLength == 0)
        {
            FreeLargeTempBuffer(buffer);
            throw SawyerChunkException(EXCEPTION_MSG_ZERO_SIZED_CHUNK);
        }
""", 1),
        ("""void SawyerChunkReader::ReadChunk(void* dst, size_t length)
{
    auto chunk = ReadChunk();
""", """uint8_t* SawyerChunkReader::DecodeGrowing(const void* src, const sawyercoding_chunk_header& header, size_t& length)
{
    for (size_t capacity = std::max<size_t>(header.length * 2, 4096);; capacity *= 2)
    {
        capacity = std::min(capacity, MAX_UNCOMPRESSED_CHUNK_SIZE);
        auto buffer = static_cast<uint8_t*>(std::malloc(capacity));
        if (buffer == nullptr)
        {
            throw std::runtime_error("Unable to allocate large temporary buffer.");
        }
        try
        {
            length = DecodeChunk(buffer, capacity, src, header);
            if (length != 0 && length < capacity)
            {
                auto fitted = static_cast<uint8_t*>(std::realloc(buffer, length));
                if (fitted != nullptr)
                    buffer = fitted;
            }
            return buffer;
        }
        catch (const SawyerChunkException&)
        {
            std::free(buffer);
            if (capacity >= MAX_UNCOMPRESSED_CHUNK_SIZE)
                throw;
        }
    }
}

void SawyerChunkReader::ReadChunk(void* dst, size_t length)
{
    // Straight into the destination when the chunk fits there: the park's
    // 4.6 MB of game state is not in memory twice.
    {
        uint64_t originalPosition = _stream->GetPosition();
        try
        {
            auto header = _stream->ReadValue<sawyercoding_chunk_header>();
            if (header.length < MAX_UNCOMPRESSED_CHUNK_SIZE && header.encoding <= CHUNK_ENCODING_ROTATE)
            {
                auto compressedData = std::make_unique<uint8_t[]>(header.length);
                if (_stream->TryRead(compressedData.get(), header.length) == header.length)
                {
                    size_t decoded = DecodeChunk(dst, length, compressedData.get(), header);
                    if (decoded != 0)
                    {
                        std::fill_n(static_cast<uint8_t*>(dst) + decoded, length - decoded, 0x00);
                        return;
                    }
                }
            }
        }
        catch (const std::exception&)
        {
        }
        _stream->SetPosition(originalPosition);
    }
    auto chunk = ReadChunk();
""", 1),
        ("""        static_cast<uint8_t*>(AllocateLargeTempBuffer()), &FreeLargeTempBuffer);
    auto immLength = DecodeChunkRLE(immBuffer.get(), MAX_UNCOMPRESSED_CHUNK_SIZE, src, srcLength);
""", """        static_cast<uint8_t*>(std::malloc(std::min(MAX_UNCOMPRESSED_CHUNK_SIZE, dstCapacity * 2 + 4096))), &FreeLargeTempBuffer);
    if (immBuffer == nullptr)
    {
        throw std::runtime_error("Unable to allocate large temporary buffer.");
    }
    auto immLength = DecodeChunkRLE(immBuffer.get(), std::min(MAX_UNCOMPRESSED_CHUNK_SIZE, dstCapacity * 2 + 4096), src, srcLength);
""", 1),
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

    # The engine is one task on the badge and a plugin there has no
    # thread-local storage: these variables become plain ones. Inside a
    # function "thread_local" also means "static", so that word takes its
    # place there. The painting threads stay off (multi_threading in
    # config.ini, off by default).
    for rel, data in files.items():
        if rel.startswith("src/openrct2") and rel.endswith((".cpp", ".h", ".hpp")) and b"thread_local " in data:
            data = data.replace(b"static thread_local ", b"static ").replace(b"extern thread_local ", b"extern ")
            data = re.sub(rb"(?m)^([ \t]+)thread_local ", rb"\1static ", data)
            files[rel] = data.replace(b"thread_local ", b"")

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
