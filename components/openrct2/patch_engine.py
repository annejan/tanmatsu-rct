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
        # The list of the objects' sprites grows by 8192, not to twice its size.
        ("_imageListElements.resize(std::max<size_t>(256, _imageListElements.size() * 2));",
         """#ifdef RCT_TANMATSU
                    _imageListElements.reserve(_imageListElements.size() + 8192);
                    _imageListElements.resize(_imageListElements.size() + 8192);
#else
                    _imageListElements.resize(std::max<size_t>(256, _imageListElements.size() * 2));
#endif""", 1),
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
    # pages and 4 MB free when a park loads: the size that a chunk decodes
    # to is counted first, every block is that large, and a chunk with a
    # known destination is decoded straight into it.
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
    auto src8 = static_cast<const uint8_t*>(src);
    auto allocate = [](size_t capacity) {
        if (capacity > MAX_UNCOMPRESSED_CHUNK_SIZE)
        {
            throw SawyerChunkException(EXCEPTION_MSG_DESTINATION_TOO_SMALL);
        }
        auto block = static_cast<uint8_t*>(std::malloc(capacity));
        if (block == nullptr)
        {
            throw std::runtime_error("Unable to allocate large temporary buffer.");
        }
        return block;
    };
    uint8_t* buffer = nullptr;
    try
    {
        if (header.encoding == CHUNK_ENCODING_RLECOMPRESSED)
        {
            // The first step's result once, and from it the size of the second.
            size_t immCapacity = RleSize(src8, header.length) + 16;
            auto imm = std::unique_ptr<uint8_t, decltype(&std::free)>(allocate(immCapacity), &std::free);
            size_t immLength = DecodeChunkRLE(imm.get(), immCapacity, src, header.length);
            size_t capacity = RepeatSize(imm.get(), immLength) + 16;
            buffer = allocate(capacity);
            length = DecodeChunkRepeat(buffer, capacity, imm.get(), immLength);
        }
        else
        {
            size_t capacity = (header.encoding == CHUNK_ENCODING_RLE ? RleSize(src8, header.length) : header.length) + 16;
            buffer = allocate(capacity);
            length = DecodeChunk(buffer, capacity, src, header);
        }
    }
    catch (const std::exception&)
    {
        std::free(buffer);
        throw;
    }
    return buffer;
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
""", """        static_cast<uint8_t*>(std::malloc(immCapacity)), &FreeLargeTempBuffer);
    if (immBuffer == nullptr)
    {
        throw std::runtime_error("Unable to allocate large temporary buffer.");
    }
    auto immLength = DecodeChunkRLE(immBuffer.get(), immCapacity, src, srcLength);
""", 1),
        ("""    auto immBuffer = std::unique_ptr<uint8_t, decltype(&FreeLargeTempBuffer)>(
""", """    size_t immCapacity = std::min(MAX_UNCOMPRESSED_CHUNK_SIZE, RleSize(static_cast<const uint8_t*>(src), srcLength) + 16);
    auto immBuffer = std::unique_ptr<uint8_t, decltype(&FreeLargeTempBuffer)>(
""", 1),
        ("constexpr size_t MAX_UNCOMPRESSED_CHUNK_SIZE = 16 * 1024 * 1024;\n", """constexpr size_t MAX_UNCOMPRESSED_CHUNK_SIZE = 16 * 1024 * 1024;

// The size that DecodeChunkRLE() and DecodeChunkRepeat() will write.
static size_t RleSize(const uint8_t* src, size_t srcLength)
{
    size_t size = 0;
    for (size_t i = 0; i < srcLength; i++)
    {
        uint8_t code = src[i];
        if (code & 128)
        {
            i++;
            size += 257 - code;
        }
        else
        {
            size += code + 1;
            i += code + 1;
        }
    }
    return size;
}

static size_t RepeatSize(const uint8_t* src, size_t srcLength)
{
    size_t size = 0;
    for (size_t i = 0; i < srcLength; i++)
    {
        if (src[i] == 0xFF)
        {
            i++;
            size++;
        }
        else
        {
            size += (src[i] & 7) + 1;
        }
    }
    return size;
}
""", 1),
    ],
    # --- An entity slot of 320 bytes on the badge ---
    # 10,000 slots of 512 bytes are 5.1 MB. The largest entity, a guest, is
    # 304 bytes on the badge (port/plugin/rct_stubs.cpp checks it).
    "src/openrct2/world/Sprite.h": [
        ("    uint8_t pad_00[0x200];", "    uint8_t pad_00[RCT_ENTITY_BYTES];", 1),
        ("assert_struct_size(rct_sprite, 0x200);", "assert_struct_size(rct_sprite, RCT_ENTITY_BYTES);", 1),
        ("#pragma pack(push, 1)\n", """#ifdef RCT_TANMATSU
#    define RCT_ENTITY_BYTES 0x140
#else
#    define RCT_ENTITY_BYTES 0x200
#endif

#pragma pack(push, 1)
""", 1),
    ],
    # --- The map's elements: the count that the park has, not a doubling ---
    # A vector that grows by emplace_back() holds the old and the new block
    # at each step (1 MB + 2 MB at the last one) and ends with up to twice
    # the park's elements. The park's count is known before the first one.
    "src/openrct2/rct2/S6Importer.cpp": [
        ("""        std::vector<TileElement> tileElements;
        for (TileCoordsXY coords = { 0, 0 }; coords.y < MAXIMUM_MAP_SIZE_TECHNICAL; coords.y++)
""", """        std::vector<TileElement> tileElements;
        {
            size_t count = 0;
            for (TileCoordsXY coords = { 0, 0 }; coords.y < RCT2_MAXIMUM_MAP_SIZE_TECHNICAL; coords.y++)
            {
                for (coords.x = 0; coords.x < RCT2_MAXIMUM_MAP_SIZE_TECHNICAL; coords.x++)
                {
                    count++;
                    auto element = tilePointerIndex.GetFirstElementAt(coords);
                    if (element != nullptr)
                    {
                        while (!(element++)->IsLastForTile())
                        {
                            count++;
                        }
                    }
                }
            }
            // Room to build for a while before the first reorganisation.
            tileElements.reserve(count + 4096);
        }
        for (TileCoordsXY coords = { 0, 0 }; coords.y < MAXIMUM_MAP_SIZE_TECHNICAL; coords.y++)
""", 1),
    ],
    "src/openrct2/world/Map.cpp": [
        ("    auto newCapacity = _tileElements.capacity() * 2;", """#ifdef RCT_TANMATSU
    // Not twice: the old and the new block are both there for a moment.
    auto newCapacity = _tileElements.capacity() + 8192;
#else
    auto newCapacity = _tileElements.capacity() * 2;
#endif""", 1),
    ],
    # --- A park that loads gets the sprite cache's memory ---
    "src/openrct2/Context.cpp": [
        ("""        bool LoadParkFromStream(IStream* stream, const std::string& path, bool loadTitleScreenFirstOnFail) final override
        {
""", """        bool LoadParkFromStream(IStream* stream, const std::string& path, bool loadTitleScreenFirstOnFail) final override
        {
            rct_store_rest();
""", 1),
        # Loading a ride's object draws its vehicles to measure them.
        ("""                _objectManager->LoadObjects(result.RequiredObjects);
                parkImporter->Import();
                gScenarioSavePath = path;
""", """                _objectManager->LoadObjects(result.RequiredObjects);
                rct_store_rest();
                parkImporter->Import();
                gScenarioSavePath = path;
""", 1),
        ('#include "Context.h"\n', '#include "Context.h"\n\n#include "drawing/rct_store.h"\n', 1),
    ],
    # --- Objects are loaded one after the other, not by a thread a core ---
    "src/openrct2/object/ObjectManager.cpp": [
        ('    template<typename T, typename TFunc> static void ParallelFor(const std::vector<T>& items, TFunc func)\n    {\n        auto partitions = std::thread::hardware_concurrency();\n        auto partitionSize = (items.size() + (partitions - 1)) / partitions;\n        std::vector<std::thread> threads;\n        for (size_t n = 0; n < partitions; n++)\n        {\n            auto begin = n * partitionSize;\n            auto end = std::min(items.size(), begin + partitionSize);\n            threads.emplace_back(\n                [func](size_t pbegin, size_t pend) {\n                    for (size_t i = pbegin; i < pend; i++)\n                    {\n                        func(i);\n                    }\n                },\n                begin, end);\n        }\n        for (auto& t : threads)\n        {\n            t.join();\n        }\n    }\n\n',
         '    template<typename T, typename TFunc> static void ParallelFor(const std::vector<T>& items, TFunc func)\n    {\n        // No threads. Upstream divides by std::thread::hardware_concurrency(),\n        // which may be 0: a RISC-V division by zero does not trap, the loop\n        // then runs no thread at all, and no object is loaded without any\n        // error.\n        for (size_t i = 0; i < items.size(); i++)\n        {\n            func(i);\n        }\n    }\n\n', 1),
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
