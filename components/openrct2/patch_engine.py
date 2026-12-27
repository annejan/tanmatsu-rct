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
        # The list of the objects' sprites is a list of pieces of 8192 (128 KB),
        # not one block that moves when it grows. Crazy Castle has 102,392 of
        # them: as one vector the last step asked for 1.6 MB in one block beside
        # the 1.5 MB that it had, and the badge had 1.9 MB free in pieces.
        ("static std::vector<rct_g1_element> _imageListElements;",
         """namespace
{
    // What the engine uses of a vector, over pieces that never move.
    class ImageListElements
    {
    public:
        static constexpr size_t kPiece = 8192;
        size_t size() const
        {
            return _pieces.size() * kPiece;
        }
        void resize(size_t count)
        {
            while (size() < count)
            {
                _pieces.push_back(std::make_unique<rct_g1_element[]>(kPiece));
            }
        }
        rct_g1_element& operator[](size_t index)
        {
            return _pieces[index / kPiece][index % kPiece];
        }

    private:
        std::vector<std::unique_ptr<rct_g1_element[]>> _pieces;
    };
} // namespace
static ImageListElements _imageListElements;

// The sprite of an object as the list holds it: its pixels are a handle of
// the store, not a pointer. For ImageTable::TakeBack().
const rct_g1_element* rct_image_list_raw(uint32_t imageId)
{
    const size_t idx = static_cast<size_t>(imageId) - SPR_IMAGE_LIST_BEGIN;
    return imageId >= SPR_IMAGE_LIST_BEGIN && idx < _imageListElements.size() ? &_imageListElements[idx] : nullptr;
}""", 1),
        ("_imageListElements.resize(std::max<size_t>(256, _imageListElements.size() * 2));",
         "_imageListElements.resize(_imageListElements.size() + ImageListElements::kPiece);", 1),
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
        # Upstream builds a two-colour sprite's palette in a global array:
        # two threads that draw would mix their colours. Each call has its own.
        ("static std::optional<PaletteMap> FASTCALL gfx_draw_sprite_get_palette(ImageId imageId)\n{",
         "static std::optional<PaletteMap> FASTCALL gfx_draw_sprite_get_palette(ImageId imageId, uint8_t (&scratch)[256])\n{", 1),
        ("    auto paletteMap = PaletteMap(gPeepPalette);\n    if (imageId.HasTertiary())\n    {\n        paletteMap = PaletteMap(gOtherPalette);\n",
         "    std::memcpy(scratch, imageId.HasTertiary() ? gOtherPalette : gPeepPalette, 256);\n    auto paletteMap = PaletteMap(scratch);\n    if (imageId.HasTertiary())\n    {\n", 1),
        ("        auto palette = gfx_draw_sprite_get_palette(imageId);\n",
         "        uint8_t scratch[256];\n        auto palette = gfx_draw_sprite_get_palette(imageId, scratch);\n", 1),
        ("const rct_g1_element* gfx_get_g1_element(int32_t image_id)\n{",
         """const rct_g1_element* gfx_get_g1_element(int32_t image_id)
{
    return rct_store_resolve(gfx_get_g1_element_stored(image_id));
}
const rct_g1_element* gfx_get_g1_element_stored(int32_t image_id)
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
        # One look at the directory for a file that is opened, not three
        # (stat, fopen, file_size): on the card each reads the directory from
        # its start, 26 ms in a folder of 260 files.
        ("""            struct stat fileStat;
            // Only allow regular files to be opened as its possible to open directories.
            if (stat(path, &fileStat) == 0 && S_ISREG(fileStat.st_mode))
            {
                _file = fopen(path, mode);
            }
""", """            // Only allow regular files to be opened as its possible to open directories.
            _file = fopen(path, mode);
            if (_file != nullptr && (fstat(fileno(_file), &openStat) != 0 || !S_ISREG(openStat.st_mode)))
            {
                fclose(_file);
                _file = nullptr;
            }
""", 1),
        ("""        // Make sure the directory exists before writing to a file inside it
        if (_canWrite)
""", """#ifndef _WIN32
        struct stat openStat
        {
        };
#endif
        // Make sure the directory exists before writing to a file inside it
        if (_canWrite)
""", 1),
        ("""        std::error_code ec;
        _fileSize = fs::file_size(fs::u8path(path), ec);
""", """        if (fileMode == FILE_MODE_OPEN)
        {
            _fileSize = static_cast<uint64_t>(openStat.st_size);
        }
        else
        {
            std::error_code ec;
            _fileSize = fs::file_size(fs::u8path(path), ec);
        }
""", 1),
    ],
    # --- An index file is checked by the count and the names of the files ---
    "src/openrct2/core/FileScanner.cpp": [
        ('#include "FileScanner.h"\n', '#include "FileScanner.h"\n\n#include "rct_port.h"\n', 1),
        ("""            result.Type = DIRECTORY_CHILD_TYPE::DC_FILE;

            // Get the full path of the file
""", """            result.Type = DIRECTORY_CHILD_TYPE::DC_FILE;
            if (gRctLightScan && node->d_type == DT_REG)
            {
                return result;
            }

            // Get the full path of the file
""", 1),
    ],
    "src/openrct2/core/FileIndex.hpp": [
        # Progress every 20 files: an object takes 0.7 s on the badge, and the
        # stall detector ends an app that shows none for 240 s.
        ("            size_t stepSize = 100; // Handpicked, seems to work well with 4/8 cores.\n",
         "#ifdef RCT_TANMATSU\n            size_t stepSize = 20;\n#else\n            size_t stepSize = 100; // Handpicked, seems to work well with 4/8 cores.\n#endif\n", 1),
        # The start screen shows how far a list is (port/app/rct_app.c).
        ("""                Console::WriteFormat("File %5zu of %zu, done %3d%%\\r", completed, totalCount, completed * 100 / totalCount);
""", """                Console::WriteFormat("File %5zu of %zu, done %3d%%\\r", completed, totalCount, completed * 100 / totalCount);
#ifdef RCT_TANMATSU
                rct_host_loading(
                    _name == "scenario index" ? "parks" : _name == "track design index" ? "track designs" : "objects",
                    static_cast<unsigned>(completed), static_cast<unsigned>(totalCount));
#endif
""", 1),
        ('#pragma once\n', '#pragma once\n\n#ifdef RCT_TANMATSU\nextern "C" void rct_host_loading(const char* what, unsigned done, unsigned total);\n#endif\n', 1),
        ('#include "FileScanner.h"\n', '#include "FileScanner.h"\n#include "rct_port.h"\n', 1),
        ("""        DirectoryStats stats{};
        std::vector<std::string> files;
        for (const auto& directory : SearchPaths)
""", """        DirectoryStats stats{};
        std::vector<std::string> files;
        struct LightScan
        {
            bool before = gRctLightScan;
            LightScan()
            {
#ifdef RCT_TANMATSU
                gRctLightScan = true;
#else
                gRctLightScan = getenv("RCT_LIGHT_SCAN") != nullptr;
#endif
            }
            ~LightScan()
            {
                gRctLightScan = before;
            }
        } lightScan;
        for (const auto& directory : SearchPaths)
""", 1),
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
            size_t capacity = RleRepeatSize(src8, header.length) + 16;
            buffer = allocate(capacity);
            length = DecodeChunkRLERepeat(buffer, capacity, src, header.length);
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
        # The two steps of this encoding in one pass: upstream writes the
        # first step's result to a buffer (2.56 MB for a park's map), and
        # a park that is opened from inside a running game found no block
        # of that size.
        ("""    auto immBuffer = std::unique_ptr<uint8_t, decltype(&FreeLargeTempBuffer)>(
        static_cast<uint8_t*>(AllocateLargeTempBuffer()), &FreeLargeTempBuffer);
    auto immLength = DecodeChunkRLE(immBuffer.get(), MAX_UNCOMPRESSED_CHUNK_SIZE, src, srcLength);
    auto size = DecodeChunkRepeat(dst, dstCapacity, immBuffer.get(), immLength);
    return size;
""", """    auto dst8 = static_cast<uint8_t*>(dst);
    auto dstEnd = dst8 + dstCapacity;
    RleBytes in(static_cast<const uint8_t*>(src), srcLength);
    uint8_t code;
    while (in.Next(code))
    {
        if (code == 0xFF)
        {
            uint8_t value;
            if (!in.Next(value))
            {
                throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE);
            }
            if (dst8 >= dstEnd)
            {
                throw SawyerChunkException(EXCEPTION_MSG_DESTINATION_TOO_SMALL);
            }
            *dst8++ = value;
        }
        else
        {
            // As DecodeChunkRepeat(), but a chunk may fill its destination
            // to the last byte: upstream refuses that, and the map of a
            // scenario (2,560,076 bytes) then went through a second block.
            size_t count = (code & 7) + 1;
            const uint8_t* copySrc = dst8 + static_cast<int32_t>(code >> 3) - 32;
            if (dst8 + count > dstEnd || copySrc + count > dstEnd)
            {
                throw SawyerChunkException(EXCEPTION_MSG_DESTINATION_TOO_SMALL);
            }
            if (copySrc < dst)
            {
                throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE);
            }
            if ((copySrc < (dst8 + count) && copySrc >= dst8)
                || ((copySrc + count) <= (dst8 + count) && (copySrc + count) > dst8))
            {
                throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE);
            }
            std::memcpy(dst8, copySrc, count);
            dst8 += count;
        }
    }
    return reinterpret_cast<uintptr_t>(dst8) - reinterpret_cast<uintptr_t>(dst);
""", 1),
        ("constexpr size_t MAX_UNCOMPRESSED_CHUNK_SIZE = 16 * 1024 * 1024;\n", """constexpr size_t MAX_UNCOMPRESSED_CHUNK_SIZE = 16 * 1024 * 1024;

// The size that DecodeChunkRLE() will write.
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

constexpr const char* EXCEPTION_MSG_CORRUPT_RLE_STEP = "Corrupt RLE compression data.";

// The bytes that DecodeChunkRLE() would write, one at a time.
class RleBytes
{
public:
    RleBytes(const uint8_t* src, size_t length)
        : _src(src)
        , _length(length)
    {
    }

    bool Next(uint8_t& out)
    {
        if (_run == 0)
        {
            if (_at >= _length)
            {
                return false;
            }
            const uint8_t code = _src[_at++];
            if (code & 128)
            {
                if (_at >= _length)
                {
                    throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE_STEP);
                }
                _run = 257 - code;
                _fill = true;
                _value = _src[_at++];
            }
            else
            {
                if (_at >= _length || _at + code + 1 > _length)
                {
                    throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE_STEP);
                }
                _run = static_cast<size_t>(code) + 1;
                _fill = false;
            }
        }
        _run--;
        out = _fill ? _value : _src[_at++];
        return true;
    }

private:
    const uint8_t* _src;
    size_t _length;
    size_t _at = 0;
    size_t _run = 0;
    bool _fill = false;
    uint8_t _value = 0;
};

// The size that DecodeChunkRLERepeat() will write.
static size_t RleRepeatSize(const uint8_t* src, size_t srcLength)
{
    size_t size = 0;
    RleBytes in(src, srcLength);
    uint8_t code;
    while (in.Next(code))
    {
        if (code == 0xFF)
        {
            in.Next(code);
            size++;
        }
        else
        {
            size += (code & 7) + 1;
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
        # A park that does not fit in the memory: the title screen and a
        # message that says so, in place of "invalid data" or of nothing.
        ("""            catch (const std::exception& e)
            {
                // If loading the SV6 or SV4 failed return to the title screen if requested.
                if (loadTitleScreenFirstOnFail)
                {
                    title_load();
                }
                Console::Error::WriteLine(e.what());
            }
""", """            catch (const std::bad_alloc&)
            {
                Console::Error::WriteLine("Not enough memory for this park");
                title_load();
                _rctNoMemory = true;
                _uiContext->GetWindowManager()->ShowError(
                    std::string_view("Not enough memory for this park"),
                    std::string_view("It is too large for the badge. Choose a smaller park."));
            }
            catch (const std::exception& e)
            {
                // If loading the SV6 or SV4 failed return to the title screen if requested.
                if (loadTitleScreenFirstOnFail)
                {
                    title_load();
                }
                Console::Error::WriteLine(e.what());
            }
""", 1),
        ("""                auto windowManager = _uiContext->GetWindowManager();
                windowManager->ShowError(STR_FAILED_TO_LOAD_FILE_CONTAINS_INVALID_DATA, STR_NONE, {});
""", """                auto windowManager = _uiContext->GetWindowManager();
                if (!_rctNoMemory)
                    windowManager->ShowError(STR_FAILED_TO_LOAD_FILE_CONTAINS_INVALID_DATA, STR_NONE, {});
                _rctNoMemory = false;
""", 1),
        ("""        bool LoadParkFromFile(const std::string& path, bool loadTitleScreenOnFail) final override
""", """        bool _rctNoMemory = false; // the last load ended for want of memory, and said so

        bool LoadParkFromFile(const std::string& path, bool loadTitleScreenOnFail) final override
""", 1),
        # A park that the player chooses (scenario list, load window) opens
        # by a restart of the app: port/plugin/rct_engine.cpp, RctSwitchPark().
        ("""bool context_load_park_from_file(const utf8* path)
{
""", """#ifdef RCT_TANMATSU
void RctSwitchPark(const char* path);
#endif

bool context_load_park_from_file(const utf8* path)
{
#ifdef RCT_TANMATSU
    RctSwitchPark(path);
#endif
""", 1),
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
""", """                // The objects of the park that is left go first: upstream loads
                // the new park's objects beside them, and a park that was opened
                // from inside a game then had 2.5 MB free and failed.
                _objectManager->UnloadAll();
                // A ride that is loaded for the first time draws its vehicles
                // to measure them, and the import reads the palette: a small
                // sprite cache until the park's 4.6 MB are gone.
                rct_store_small(true);
                _objectManager->LoadObjects(result.RequiredObjects);
                rct_store_sync();
                parkImporter->Import();
                // The park's 4.6 MB as the file has them go now, not at the end of this function.
                parkImporter.reset();
                rct_store_small(false);
                gScenarioSavePath = path;
""", 1),
        ('#include "Context.h"\n', '#include "Context.h"\n\n#include "core/rct_port.h"\n#include "drawing/rct_store.h"\n', 1),
        # PC test of saving (tools/host/save-test.sh): the scenario that was
        # loaded goes to the file that RCT_SAVE_TEST names.
        ("""                        throw std::runtime_error(".sea file may have been renamed.");
                    }
                    return true;
""", """                        throw std::runtime_error(".sea file may have been renamed.");
                    }
#ifndef RCT_TANMATSU
                    if (const char* saveTest = getenv("RCT_SAVE_TEST"))
                    {
                        Console::WriteLine("save test: %s", scenario_save(saveTest, 0x80000000) ? "saved" : "FAILED");
                    }
#endif
                    return true;
""", 1),
        # The time of the updates and of the drawing, for the port's log.
        ("""            while (_accumulator >= GAME_UPDATE_TIME_MS)
            {
                Update();

                // Always run this at a fixed rate, Update can cause multiple ticks if the game is speed up.
                window_update_all();

                _accumulator -= GAME_UPDATE_TIME_MS;
            }

            if (!_isWindowMinimised && !gOpenRCT2Headless)
            {
                _drawingEngine->BeginDraw();
                _painter->Paint(*_drawingEngine);
                _drawingEngine->EndDraw();
            }
""", """            const int64_t updateStart = RctPortTimeUs();
            while (_accumulator >= GAME_UPDATE_TIME_MS)
            {
                Update();

                // Always run this at a fixed rate, Update can cause multiple ticks if the game is speed up.
                window_update_all();

                _accumulator -= GAME_UPDATE_TIME_MS;
                gRctPortCounts.updates++;
            }
            const int64_t drawStart = RctPortTimeUs();
            gRctPortCounts.updateUs += static_cast<uint64_t>(drawStart - updateStart);

            if (!_isWindowMinimised && !gOpenRCT2Headless)
            {
                _drawingEngine->BeginDraw();
                _painter->Paint(*_drawingEngine);
                gRctPortCounts.drawUs += static_cast<uint64_t>(RctPortTimeUs() - drawStart);
                gRctPortCounts.frames++;
                _drawingEngine->EndDraw();
            }
""", 1),
    ],
    # --- The list of objects needs no sprites ---
    # Upstream reads every object's sprites while it makes objects.idx, unless
    # it runs without graphics. On the badge that copied the sprites of all
    # 2,144 objects to the sprite store (200 MB written to the card, 17
    # minutes) and kept their list in memory until the engine ended on
    # std::bad_alloc. No field of the list comes from a sprite.
    "src/openrct2/object/ObjectRepository.cpp": [
        ("""        std::unique_ptr<Object> object;
        auto extension = Path::GetExtension(path);
        if (String::Equals(extension, ".json", true))
        {
            object = ObjectFactory::CreateObjectFromJsonFile(_objectRepository, path);
""", """        std::unique_ptr<Object> object;
        struct Indexing
        {
            Indexing()
            {
#ifdef RCT_TANMATSU
                gRctIndexing = true;
#else
                // RCT_INDEX_IMAGES: a test of the PC build, upstream's way.
                gRctIndexing = getenv("RCT_INDEX_IMAGES") == nullptr;
#endif
            }
            ~Indexing()
            {
                gRctIndexing = false;
            }
        } indexing;
        auto extension = Path::GetExtension(path);
        if (String::Equals(extension, ".json", true))
        {
            object = ObjectFactory::CreateObjectFromJsonFile(_objectRepository, path);
""", 1),
        ('#include "../core/FileIndex.hpp"\n', '#include "../core/FileIndex.hpp"\n#include "../core/rct_port.h"\n', 1),
    ],
    "src/openrct2/object/ObjectFactory.cpp": [
        ("auto readContext = ReadObjectContext(objectRepository, id, !gOpenRCT2NoGraphics, fileRetriever);",
         "auto readContext = ReadObjectContext(objectRepository, id, !gOpenRCT2NoGraphics && !gRctIndexing, fileRetriever);", 1),
        ('#include "ObjectFactory.h"\n', '#include "ObjectFactory.h"\n\n#include "../core/rct_port.h"\n', 1),
    ],
    # --- Objects are loaded one after the other, not by a thread a core ---
    "src/openrct2/object/ObjectManager.cpp": [
        ('    template<typename T, typename TFunc> static void ParallelFor(const std::vector<T>& items, TFunc func)\n    {\n        auto partitions = std::thread::hardware_concurrency();\n        auto partitionSize = (items.size() + (partitions - 1)) / partitions;\n        std::vector<std::thread> threads;\n        for (size_t n = 0; n < partitions; n++)\n        {\n            auto begin = n * partitionSize;\n            auto end = std::min(items.size(), begin + partitionSize);\n            threads.emplace_back(\n                [func](size_t pbegin, size_t pend) {\n                    for (size_t i = pbegin; i < pend; i++)\n                    {\n                        func(i);\n                    }\n                },\n                begin, end);\n        }\n        for (auto& t : threads)\n        {\n            t.join();\n        }\n    }\n\n',
         '    template<typename T, typename TFunc> static void ParallelFor(const std::vector<T>& items, TFunc func)\n    {\n        // No threads. Upstream divides by std::thread::hardware_concurrency(),\n        // which may be 0: a RISC-V division by zero does not trap, the loop\n        // then runs no thread at all, and no object is loaded without any\n        // error.\n        for (size_t i = 0; i < items.size(); i++)\n        {\n#ifdef RCT_TANMATSU\n            // The first load of a park copies the sprites of its objects to the sprite\n            // store: minutes. This is the progress that the stall detector\n            // waits for, and the bar of the start screen.\n            rct_host_loading("objects of this park", static_cast<unsigned>(i), static_cast<unsigned>(items.size()));\n#endif\n            func(i);\n        }\n    }\n\n', 1),
        ('#include "ObjectManager.h"\n', '#include "ObjectManager.h"\n\n#ifdef RCT_TANMATSU\nextern "C" void rct_host_loading(const char* what, unsigned done, unsigned total);\n#endif\n', 1),
    ],
    # --- A ride's vehicles are drawn to measure them once, not at every load ---
    "src/openrct2/object/RideObject.cpp": [
        ('#include "ObjectRepository.h"\n', '#include "ObjectRepository.h"\n#include "../drawing/rct_store.h"\n', 1),
        ("""                    set_vehicle_type_image_max_sizes(vehicleEntry, num_images);
""", """                    // Three numbers a vehicle, kept in the store's list file.
                    char noteKey[160];
                    snprintf(
                        noteKey, sizeof(noteKey), "size:%s#%d:%d:%08x", std::string(GetIdentifier()).c_str(), i,
                        static_cast<int>(num_images), static_cast<unsigned>(vehicleEntry->flags));
                    uint8_t note[3];
                    if (rct_store_note_get(noteKey, note, sizeof(note)))
                    {
                        vehicleEntry->sprite_width = note[0];
                        vehicleEntry->sprite_height_negative = note[1];
                        vehicleEntry->sprite_height_positive = note[2];
                    }
                    else
                    {
                        set_vehicle_type_image_max_sizes(vehicleEntry, num_images);
                        note[0] = vehicleEntry->sprite_width;
                        note[1] = vehicleEntry->sprite_height_negative;
                        note[2] = vehicleEntry->sprite_height_positive;
                        rct_store_note_put(noteKey, note, sizeof(note));
                    }
""", 1),
    ],
    # --- Sound: a music track is a file on the card, played from there ---
    # Its length is counted as the engine counts a place in it, also for an
    # .ogg file of RollerCoaster Tycoon Classic (port/plugin/rct_sound.cpp).
    "src/openrct2/object/MusicObject.cpp": [
        ("constexpr size_t DEFAULT_BYTES_PER_TICK = 1378;\n", """constexpr size_t DEFAULT_BYTES_PER_TICK = 1378;
#ifdef RCT_TANMATSU
uint64_t RctAssetSoundLength(const ObjectAsset& asset);
#endif
""", 1),
        ("        track.Size = track.Asset.GetSize();\n", """#ifdef RCT_TANMATSU
        track.Size = RctAssetSoundLength(track.Asset);
#else
        track.Size = track.Asset.GetSize();
#endif
""", 1),
    ],
    "src/openrct2/ride/RideAudio.cpp": [
        # A ride's music that starts within its first 10,000 bytes: upstream's
        # subtraction wraps (size_t) to a place far past the file's end. Until
        # the file was open the port reported that place back, the engine took
        # the tune for finished and chose another one at every update: a new
        # file at each, none of them played ("refused" in the sound's log).
        ("            Offset = std::max<size_t>(0, instance.Offset - 10000);\n",
         "            Offset = instance.Offset > 10000 ? instance.Offset - 10000 : 0;\n", 1),
        ("namespace OpenRCT2::RideAudio\n{\n", """#ifdef RCT_TANMATSU
std::string RctAssetPath(const ObjectAsset& asset);
#endif

namespace OpenRCT2::RideAudio
{
""", 1),
        ("""                    auto stream = track->Asset.GetStream();
                    auto channel = Mixer_Play_Music(std::move(stream), MIXER_LOOP_NONE);
""", """#ifdef RCT_TANMATSU
                    auto channel = Mixer_Play_Music(RctAssetPath(track->Asset).c_str(), MIXER_LOOP_NONE);
#else
                    auto stream = track->Asset.GetStream();
                    auto channel = Mixer_Play_Music(std::move(stream), MIXER_LOOP_NONE);
#endif
""", 1),
    ],
    # --- A character's width is in the index: no pixels are read for it ---
    "src/openrct2/drawing/Font.cpp": [
        ("const rct_g1_element* g1 = gfx_get_g1_element(glyphIndex + SPR_CHAR_START + glyphOffset);",
         "const rct_g1_element* g1 = gfx_get_g1_element_stored(glyphIndex + SPR_CHAR_START + glyphOffset);", 1),
        ("const rct_g1_element* g1 = gfx_get_g1_element(glyphIndex + SPR_G2_CHAR_BEGIN + glyphOffset);",
         "const rct_g1_element* g1 = gfx_get_g1_element_stored(glyphIndex + SPR_G2_CHAR_BEGIN + glyphOffset);", 1),
        ('#include "Font.h"\n', '#include "Font.h"\n\n#include "rct_store.h"\n', 1),
    ],
    # --- Saving: 256 KB of tile pointers were on the stack (a stack
    # protection fault on the badge, whose game stack is 256 KB) ---
    "src/openrct2/rct2/S6Exporter.cpp": [
        ("    RCT12TileElement* tilePointers[MAX_TILE_TILE_ELEMENT_POINTERS];\n",
         "    std::vector<RCT12TileElement*> tilePointers(MAX_TILE_TILE_ELEMENT_POINTERS);\n", 1),
        ("    RCT12TileElement** tile = tilePointers;\n", "    RCT12TileElement** tile = tilePointers.data();\n", 1),
        # The sprite cache (2 MB) is given back for the time of a save: a
        # save takes 4.7 MB, and the autosave of a park with 240 guests
        # failed with 6.4 MB free in pieces.
        ("    auto s6exporter = new S6Exporter();\n    try\n    {\n        if (flags & S6_SAVE_FLAG_EXPORT)",
         "    rct_store_rest();\n    auto s6exporter = new S6Exporter();\n    try\n    {\n        if (flags & S6_SAVE_FLAG_EXPORT)", 1),
        ('#include "S6Exporter.h"\n', '#include "S6Exporter.h"\n\n#include "../drawing/rct_store.h"\n', 1),
        # The checksum of the written file, in pieces (was: the whole file read back into memory).
        ("""    auto data = stream->ReadArray<uint8_t>(fileSize);
    uint32_t checksum = sawyercoding_calculate_checksum(data.get(), fileSize);
""", """    uint32_t checksum = 0;
    {
        constexpr size_t pieceSize = 16 * 1024;
        auto piece = std::make_unique<uint8_t[]>(pieceSize);
        for (size_t done = 0; done < fileSize;)
        {
            const size_t count = std::min(pieceSize, fileSize - done);
            stream->Read(piece.get(), count);
            checksum += sawyercoding_calculate_checksum(piece.get(), count);
            done += count;
        }
    }
""", 1),
    ],
    # --- A chunk is encoded and written in pieces of 32 KB. Upstream takes a
    # buffer of 16 MB for every chunk, and 6 MB plus twice the chunk's size
    # inside the encoder; the park does not have that beside it on the badge.
    # Each piece is encoded by itself (a repeat refers only to bytes of its own
    # piece), so the result decodes as before and is some bytes longer.
    "src/openrct2/util/SawyerCoding.h": [
        ("size_t sawyercoding_write_chunk_buffer(uint8_t* dst_file, const uint8_t* src_buffer, sawyercoding_chunk_header chunkHeader);",
         """size_t sawyercoding_write_chunk_buffer(uint8_t* dst_file, const uint8_t* src_buffer, sawyercoding_chunk_header chunkHeader);
// One piece of a chunk with RLE (and the repeat encoding before it when
// `repeat`). `work` holds 2 * length bytes, `dst` 2 * length + length / 32 + 16.
size_t sawyercoding_encode_piece(const uint8_t* src, uint8_t* work, uint8_t* dst, size_t length, bool repeat);""", 1),
    ],
    "src/openrct2/util/SawyerCoding.cpp": [
        ("""size_t sawyercoding_decode_sv4(const uint8_t* src, uint8_t* dst, size_t length, size_t bufferLength)
""", """size_t sawyercoding_encode_piece(const uint8_t* src, uint8_t* work, uint8_t* dst, size_t length, bool repeat)
{
    if (!repeat)
        return encode_chunk_rle(src, dst, length);
    const size_t repeated = encode_chunk_repeat(src, work, length);
    return encode_chunk_rle(work, dst, repeated);
}

size_t sawyercoding_decode_sv4(const uint8_t* src, uint8_t* dst, size_t length, size_t bufferLength)
""", 1),
    ],
    "src/openrct2/rct12/SawyerChunkWriter.cpp": [
        ('#include "../util/SawyerCoding.h"\n', '#include "../util/SawyerCoding.h"\n\n#include <algorithm>\n#include <memory>\n', 1),
        ("""    auto data = std::make_unique<uint8_t[]>(MAX_COMPRESSED_CHUNK_SIZE);
    size_t dataLength = sawyercoding_write_chunk_buffer(data.get(), static_cast<const uint8_t*>(src), header);
""", """    if (gUseRLE && (encoding == SAWYER_ENCODING::RLE || encoding == SAWYER_ENCODING::RLECOMPRESSED))
    {
        constexpr size_t pieceSize = 32 * 1024;
        auto work = std::make_unique<uint8_t[]>(pieceSize * 2);
        auto encoded = std::make_unique<uint8_t[]>(pieceSize * 2 + pieceSize / 32 + 16);
        const uint64_t headerAt = _stream->GetPosition();
        header.length = 0;
        _stream->Write(&header, sizeof(header));
        const auto* bytes = static_cast<const uint8_t*>(src);
        for (size_t done = 0; done < length;)
        {
            const size_t count = std::min(pieceSize, length - done);
            const size_t written = sawyercoding_encode_piece(
                bytes + done, work.get(), encoded.get(), count, encoding == SAWYER_ENCODING::RLECOMPRESSED);
            _stream->Write(encoded.get(), written);
            header.length += static_cast<uint32_t>(written);
            done += count;
        }
        const uint64_t endAt = _stream->GetPosition();
        _stream->SetPosition(headerAt);
        _stream->Write(&header, sizeof(header));
        _stream->SetPosition(endAt);
        return;
    }
    auto data = std::make_unique<uint8_t[]>(length + sizeof(header) + 16);
    size_t dataLength = sawyercoding_write_chunk_buffer(data.get(), static_cast<const uint8_t*>(src), header);
""", 1),
    ],
    # --- PC only: the scroll benchmark (interface/rct_scroll_bench.h) ---
    "src/openrct2/interface/Screenshot.cpp": [
        ("""        RenderViewport(nullptr, viewport, dpi);
        WriteDpiToFile(outputPath, &dpi, gPalette);
""", """        RenderViewport(nullptr, viewport, dpi);
#ifndef RCT_TANMATSU
        RctScrollBench(viewport, dpi);
#endif
        WriteDpiToFile(outputPath, &dpi, gPalette);
""", 1),
        ('#include "Viewport.h"\n', '#include "Viewport.h"\n#include "rct_scroll_bench.h"\n', 1),
    ],
    # --- A paint struct needs a sprite's size, not its pixels: no read from
    # the card for a sprite that is not drawn, and the painter's first half
    # does not touch the sprite cache ---
    "src/openrct2/world/Sprite.cpp": [
        # paint/rct_paint_bound.h: an entity above the park's highest thing.
        ("""    sprite->SetLocation(spritePos);
}
""", """    sprite->SetLocation(spritePos);
    RctPaintBoundEntity(spritePos.z);
}
""", 1),
        ('#include "Sprite.h"\n', '#include "Sprite.h"\n\n#include "../paint/rct_paint_bound.h"\n', 1),
    ],
    "src/openrct2/actions/GameAction.cpp": [
        # paint/rct_paint_bound.h: an action may change the map's heights.
        ("""    GameActions::Result::Ptr Execute(const GameAction* action)
    {
        return ExecuteInternal(action, true);
""", """    GameActions::Result::Ptr Execute(const GameAction* action)
    {
        RctPaintBoundStale();
        return ExecuteInternal(action, true);
""", 1),
        ("""    GameActions::Result::Ptr ExecuteNested(const GameAction* action)
    {
""", """    GameActions::Result::Ptr ExecuteNested(const GameAction* action)
    {
        RctPaintBoundStale();
""", 1),
        ('#include "GameAction.h"\n', '#include "GameAction.h"\n\n#include "../paint/rct_paint_bound.h"\n', 1),
    ],
    "src/openrct2/Game.cpp": [
        ("""void game_load_init()
{
""", """void game_load_init()
{
    RctPaintBoundStale();
""", 1),
        ('#include "Game.h"\n', '#include "Game.h"\n\n#include "paint/rct_paint_bound.h"\n', 1),
    ],
    # --- The two toolbars are not see-through ---
    # A see-through window makes the view under it be painted again at every
    # step of a scroll (viewport_shift_pixels): two strips of 800 pixels, 3.6
    # to 5.4 million host instructions a step against 0.4 for the strip that
    # the scroll uncovers. With a plain background the view under the
    # toolbars is never painted. seethrough.txt on the card gives upstream's
    # look back (port/plugin/rct_engine.cpp).
    "src/openrct2-ui/windows/TopToolbar.cpp": [
        ("""        WF_STICK_TO_FRONT | WF_TRANSPARENT | WF_NO_BACKGROUND);
    window->widgets = window_top_toolbar_widgets;
""", """        gRctOpaqueToolbars ? (WF_STICK_TO_FRONT | WF_NO_BACKGROUND) : (WF_STICK_TO_FRONT | WF_TRANSPARENT | WF_NO_BACKGROUND));
    window->widgets = window_top_toolbar_widgets;
""", 1),
        ("""static void window_top_toolbar_paint(rct_window* w, rct_drawpixelinfo* dpi)
{
    int32_t imgId;

""", """static void window_top_toolbar_paint(rct_window* w, rct_drawpixelinfo* dpi)
{
    int32_t imgId;

    if (gRctOpaqueToolbars)
        gfx_fill_rect(
            dpi, { w->windowPos, w->windowPos + ScreenCoordsXY{ w->width - 1, w->height - 1 } },
            ColourMapA[NOT_TRANSLUCENT(w->colours[0])].darkest);

""", 1),
        ("static void window_top_toolbar_paint(rct_window* w, rct_drawpixelinfo* dpi);\n",
         "static void window_top_toolbar_paint(rct_window* w, rct_drawpixelinfo* dpi);\nextern bool gRctOpaqueToolbars; // port/plugin/rct_engine.cpp\n", 1),
    ],
    "src/openrct2-ui/windows/GameBottomToolbar.cpp": [
        ("""        WC_BOTTOM_TOOLBAR, WF_STICK_TO_FRONT | WF_TRANSPARENT | WF_NO_BACKGROUND);
    window->widgets = window_game_bottom_toolbar_widgets;
""", """        WC_BOTTOM_TOOLBAR,
        gRctOpaqueToolbars ? (WF_STICK_TO_FRONT | WF_NO_BACKGROUND) : (WF_STICK_TO_FRONT | WF_TRANSPARENT | WF_NO_BACKGROUND));
    window->widgets = window_game_bottom_toolbar_widgets;
""", 1),
        ("""static void window_game_bottom_toolbar_paint(rct_window* w, rct_drawpixelinfo* dpi)
{
""", """static void window_game_bottom_toolbar_paint(rct_window* w, rct_drawpixelinfo* dpi)
{
    if (gRctOpaqueToolbars)
        gfx_fill_rect(
            dpi, { w->windowPos, w->windowPos + ScreenCoordsXY{ w->width - 1, w->height - 1 } },
            ColourMapA[NOT_TRANSLUCENT(w->colours[0])].darkest);
""", 1),
        ("static void window_game_bottom_toolbar_paint(rct_window *w, rct_drawpixelinfo *dpi);\n",
         "static void window_game_bottom_toolbar_paint(rct_window *w, rct_drawpixelinfo *dpi);\nextern bool gRctOpaqueToolbars; // port/plugin/rct_engine.cpp\n", 1),
    ],
    # --- The list of parks reads the head of each .sea file ---
    # RollerCoaster Tycoon Classic's parks are enciphered byte by byte, in
    # the order of the file, and the list needs the first two chunks (the
    # head and the park's name and aim: under 1 KB). Upstream reads and
    # deciphers the whole file, up to 1.4 MB: 61 s for 139 parks on the card.
    "src/openrct2/rct2/SeaDecrypt.cpp": [
        ("""std::vector<uint8_t> DecryptSea(const fs::path& path)
{
""", """std::vector<uint8_t> DecryptSeaHead(const fs::path& path, size_t most)
{
    auto key = GetEncryptionKey(path.filename().u8string());
    std::vector<uint8_t> data(most);
    std::ifstream file(path.u8string(), std::ios::in | std::ios::binary);
    if (!file.is_open())
        throw IOException("Unable to open " + path.u8string());
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(most));
    data.resize(static_cast<size_t>(file.gcount()));
    Decrypt(data, key);
    return data;
}

std::vector<uint8_t> DecryptSea(const fs::path& path)
{
""", 1),
        ('#include "RCT2.h"\n', '#include "RCT2.h"\n\n#include "../core/IStream.hpp"\n\n#include <fstream>\n', 1),
    ],
    "src/openrct2/scenario/ScenarioRepository.cpp": [
        ("""            auto data = DecryptSea(fs::u8path(path));
            auto ms = std::make_unique<MemoryStream>();
""", """            std::vector<uint8_t> DecryptSeaHead(const fs::path& path, size_t most); // rct2/SeaDecrypt.cpp
            auto data = DecryptSeaHead(fs::u8path(path), 16384);
            auto ms = std::make_unique<MemoryStream>();
""", 1),
    ],
    # --- A pixel's colour table is read in place ---
    # Upstream reads the table through a function in another file: a call for
    # every pixel that is drawn (a fifth of the samples of a scroll through a
    # busy park, in the profile of 2026-12-26). The same check, in the header.
    "src/openrct2/drawing/Drawing.h": [
        ("""    uint8_t operator[](size_t index) const;
    uint8_t Blend(uint8_t src, uint8_t dst) const;
""", """    uint8_t operator[](size_t index) const
    {
        return index < _dataLength ? _data[index] : 0;
    }
    uint8_t Blend(uint8_t src, uint8_t dst) const
    {
        // src = 0 would be transparent so there is no blend palette for that, hence (src - 1)
        return (*this)[static_cast<size_t>((src - 1) * 256) + dst];
    }
""", 1),
    ],
    "src/openrct2/drawing/Drawing.cpp": [
        ("""uint8_t PaletteMap::operator[](size_t index) const
{
    assert(index < _dataLength);

    // Provide safety in release builds
    if (index >= _dataLength)
    {
        return 0;
    }

    return _data[index];
}

uint8_t PaletteMap::Blend(uint8_t src, uint8_t dst) const
{
    // src = 0 would be transparent so there is no blend palette for that, hence (src - 1)
    assert(src != 0 && (src - 1) < _numMaps);
    assert(dst < _mapLength);
    auto idx = ((src - 1) * 256) + dst;
    return (*this)[idx];
}
""", "", 1),
    ],
    "src/openrct2/paint/Paint.cpp": [
        # The rows of tiles below a rectangle follow the park's highest thing
        # (paint/rct_paint_bound.h), not the highest that any map can hold.
        ("    uint16_t numVerticalTiles = (session->DPI.height + 2128) >> 5;\n",
         "    uint16_t numVerticalTiles = (session->DPI.height + gRctPaintMargin) >> 5;\n", 1),
        ("template<uint8_t direction> void PaintSessionGenerateRotate(paint_session* session)\n",
         "extern int32_t gRctPaintMargin; // paint/rct_paint_bound.h\n\ntemplate<uint8_t direction> void PaintSessionGenerateRotate(paint_session* session)\n", 1),
        ("    auto* const g1 = gfx_get_g1_element(image_id & 0x7FFFF);\n    if (g1 == nullptr)\n    {\n        return nullptr;\n    }\n\n    const auto swappedRotation",
         "    auto* const g1 = gfx_get_g1_element_stored(image_id & 0x7FFFF);\n    if (g1 == nullptr)\n    {\n        return nullptr;\n    }\n\n    const auto swappedRotation", 1),
        ('#include "Paint.h"\n', '#include "Paint.h"\n\n#include "../drawing/rct_store.h"\n', 1),
    ],
    # --- A view's columns are painted by two threads (core/rct_pair.h) ---
    "src/openrct2/interface/Viewport.cpp": [
        ("""    std::vector<RecordedPaintSession>* recorded_sessions)
{
    uint32_t viewFlags = viewport->flags;
""", """    std::vector<RecordedPaintSession>* recorded_sessions)
{
    void RctPaintBoundRefresh(); // paint/rct_paint_bound.h
    RctPaintBoundRefresh();
    uint32_t viewFlags = viewport->flags;
""", 1),
        ('#include "Viewport.h"\n', '#include "Viewport.h"\n\n#include "../core/rct_pair.h"\n\n#include <atomic>\n', 1),
        ("""    bool useMultithreading = gConfigGeneral.multithreading;
    if (useMultithreading && _paintJobs == nullptr)
    {
        _paintJobs = std::make_unique<JobPool>();
    }
    else if (useMultithreading == false && _paintJobs != nullptr)
    {
        _paintJobs.reset();
    }

    bool useParallelDrawing = false;
    if (useMultithreading && (dpi->DrawingEngine->GetFlags() & DEF_PARALLEL_DRAWING))
    {
        useParallelDrawing = true;
    }

""", "", 1),
        ("""        if (useMultithreading)
        {
            _paintJobs->AddTask(
                [session, recorded_sessions, index]() -> void { viewport_fill_column(session, recorded_sessions, index); });
        }
        else
        {
            viewport_fill_column(session, recorded_sessions, index);
        }
    }

    if (useMultithreading)
    {
        _paintJobs->Join();
    }

    // Paint columns.
    for (auto* session : _paintColumns)
    {
        if (useParallelDrawing)
        {
            _paintJobs->AddTask([session]() -> void { viewport_paint_column(session); });
        }
        else
        {
            viewport_paint_column(session);
        }
    }
    if (useParallelDrawing)
    {
        _paintJobs->Join();
    }
""", """    }

    // Each column is its own session and its own pixels: two threads take
    // columns from one counter, first to fill them, then to draw them.
    RctColumnWork fill{ { 0 }, recorded_sessions, false };
    RctRunColumns(fill);
    RctColumnWork draw{ { 0 }, nullptr, true };
    RctRunColumns(draw);
    // The floating texts (money) use the string buffers: one thread.
    for (auto* session : _paintColumns)
    {
        if (session->PSStringHead != nullptr)
        {
            PaintDrawMoneyStructs(&session->DPI, session->PSStringHead);
        }
    }
""", 1),
        ("""        viewport_paint_weather_gloom(&session->DPI);
    }

    if (session->PSStringHead != nullptr)
    {
        PaintDrawMoneyStructs(&session->DPI, session->PSStringHead);
    }
}
""", """        viewport_paint_weather_gloom(&session->DPI);
    }
}

namespace
{
    struct RctColumnWork
    {
        std::atomic<uint32_t> next;
        std::vector<RecordedPaintSession>* recorded;
        bool draw;
    };

    void RctColumnWorker(void* arg, int)
    {
        auto& work = *static_cast<RctColumnWork*>(arg);
        const uint32_t count = static_cast<uint32_t>(_paintColumns.size());
        for (uint32_t i = work.next.fetch_add(1); i < count; i = work.next.fetch_add(1))
        {
            if (work.draw)
                viewport_paint_column(_paintColumns[i]);
            else
                viewport_fill_column(_paintColumns[i], work.recorded, i);
        }
    }

    void RctRunColumns(RctColumnWork& work)
    {
        if (_paintColumns.size() >= 2)
            RctPairRun(RctColumnWorker, &work);
        else
            RctColumnWorker(&work, 0);
    }
} // namespace
""", 1),
    ],
    # --- A tile that does not reach the drawn rectangle is dropped before
    # it is prepared (paint/rct_paint_bound.h) ---
    "src/openrct2/paint/tile_element/Paint.TileElement.cpp": [
        ("""    if (!map_is_edge(mapCoords))
    {
        paint_util_set_segment_support_height(session, SEGMENTS_ALL, 0xFFFF, 0);
""", """    if (!map_is_edge(mapCoords))
    {
        if (RctPaintTileCulled(session, mapCoords))
            return;
        paint_util_set_segment_support_height(session, SEGMENTS_ALL, 0xFFFF, 0);
""", 1),
        ('#include "Paint.TileElement.h"\n', '#include "Paint.TileElement.h"\n\n#include "../rct_paint_bound.h"\n', 1),
    ],
    "src/openrct2/object/ImageTable.cpp": [
        ('#include "ObjectFactory.h"', '#include "ObjectFactory.h"\n#include "../drawing/rct_store.h"', 1),
        # "$G1" and "$CSG" sprites are taken as they are stored (a handle).
        ("[](uint32_t idx) -> const rct_g1_element* { return gfx_get_g1_element(idx); }",
         "[](uint32_t idx) -> const rct_g1_element* { return gfx_get_g1_element_stored(idx); }", 2),
        # A sprite that is in the store already (of g1.dat, or of an object
        # file that was just read) is not read back, copied and written
        # again: the new table holds the same handle once more.
        ("""    RequiredImage(const rct_g1_element& orig)
    {
""", """    RequiredImage(const rct_g1_element& orig)
    {
        if (rct_store_is_handle(orig.offset))
        {
            g1 = orig;
            rct_store_retain(g1.offset);
            g1.flags &= ~G1_FLAG_HAS_ZOOM_SPRITE;
            return;
        }
""", 1),
        ("""        auto orig = getter(idx);
        if (orig != nullptr)
        {
            auto length = g1_calculate_data_size(orig);
            g1 = *orig;
            g1.offset = new uint8_t[length];
            std::memcpy(g1.offset, orig->offset, length);
""", """        auto orig = getter(idx);
        if (orig != nullptr)
        {
            g1 = *orig;
            if (rct_store_is_handle(orig->offset))
            {
                rct_store_retain(g1.offset);
            }
            else
            {
                auto length = g1_calculate_data_size(orig);
                g1.offset = new uint8_t[length];
                std::memcpy(g1.offset, orig->offset, length);
            }
""", 1),
        ("""    ~RequiredImage()
    {
        delete[] g1.offset;
    }
""", """    ~RequiredImage()
    {
        rct_store_release(g1.offset);
    }
""", 1),
        # The sprites of a loaded object go to the pack file, not to the heap
        ("""    rct_g1_element newg1 = *g1;
    auto length = g1_calculate_data_size(g1);
    if (length == 0)
""", """    rct_g1_element newg1 = *g1;
    if (rct_store_is_handle(g1->offset))
    {
        newg1.offset = rct_store_length(g1->offset) == 0 ? nullptr : rct_store_retain(g1->offset);
        _entries.push_back(std::move(newg1));
        return;
    }
    auto length = g1_calculate_data_size(g1);
    if (length == 0)
""", 1),
        ("""        newg1.offset = new uint8_t[length];
        std::copy_n(g1->offset, length, newg1.offset);
""", """        newg1.offset = rct_store_put(g1->offset, length);
""", 1),
        # An object file whose sprites are in the pack from an earlier run is
        # not opened: the list file has what the object's table would hold.
        ("""    auto objectPath = FindLegacyObject(name);
    auto obj = ObjectFactory::CreateObjectFromLegacyFile(context->GetObjectRepository(), objectPath.c_str());
    if (obj != nullptr)
    {
        auto& imgTable = static_cast<const Object*>(obj.get())->GetImageTable();
        auto numImages = static_cast<int32_t>(imgTable.GetCount());
        auto images = imgTable.GetImages();
""", """    std::vector<rct_g1_element> listed;
    const bool isListed = rct_store_list_find(name.c_str(), listed);
    struct ListedRelease
    {
        std::vector<rct_g1_element>& elements;
        ~ListedRelease()
        {
            for (auto& element : elements)
            {
                if (element.offset != nullptr)
                {
                    rct_store_release(element.offset);
                }
            }
        }
    } listedRelease{ listed };
    std::string objectPath;
    bool haveImages = isListed;
    if (!isListed)
    {
        objectPath = FindLegacyObject(name);
        auto obj = ObjectFactory::CreateObjectFromLegacyFile(context->GetObjectRepository(), objectPath.c_str());
        if (obj != nullptr)
        {
            // All its sprites go to the pack now, and the list notes them.
            auto& table = static_cast<const Object*>(obj.get())->GetImageTable();
            auto legacyImages = table.GetImages();
            listed.assign(legacyImages, legacyImages + table.GetCount());
            for (auto& element : listed)
            {
                if (element.offset != nullptr)
                {
                    // ImageTable::Read() has put them in the store already when the file was one block.
                    element.offset = rct_store_is_handle(element.offset)
                        ? rct_store_retain(element.offset)
                        : rct_store_put(element.offset, g1_calculate_data_size(&element));
                }
            }
            rct_store_list_add(name.c_str(), listed.data(), static_cast<uint32_t>(listed.size()));
            haveImages = true;
        }
    }
    if (haveImages)
    {
        auto numImages = static_cast<int32_t>(listed.size());
        const rct_g1_element* images = listed.data();
""", 1),
        ("            delete[] entry.offset;\n        }\n    }\n}", "            rct_store_release(entry.offset);\n        }\n    }\n}", 1),
    ],
}


# --- An object's sprite table is not kept twice ---
# Every object holds a g1 element (16 bytes) for each of its sprites, and
# Load() copies them all to the engine's list. From then on the object's own
# copy is only needed again when the object is unloaded. Lend() gives the
# table's memory back after the copy and TakeBack() reads it from the
# engine's list before the sprites are freed: 16 bytes a sprite and the
# vector's unused half, 1.6 to 3 MB in a park with 100,000 sprites.
_LEND = {
    "BannerObject": "_legacyType.image", "FootpathSurfaceObject": "PreviewImageId",
    "FootpathObject": "_legacyType.image", "StationObject": "BaseImageId",
    "SmallSceneryObject": "_legacyType.image", "WaterObject": "_legacyType.image_id",
    "EntranceObject": "_legacyType.image_id", "LargeSceneryObject": "_baseImageId",
    "SceneryGroupObject": "_legacyType.image", "TerrainSurfaceObject": "IconImageId",
    "FootpathRailingsObject": "PreviewImageId", "FootpathItemObject": "_legacyType.image",
    "RideObject": "_legacyType.images_offset", "TerrainEdgeObject": "IconImageId",
    "WallObject": "_legacyType.image",
}
for _name, _field in _LEND.items():
    PATCHES.setdefault(f"src/openrct2/object/{_name}.cpp", []).extend([
        ("gfx_object_allocate_images(GetImageTable().GetImages(), GetImageTable().GetCount())",
         "GetImageTable().Lend()", 1),
        (f"gfx_object_free_images({_field}, GetImageTable().GetCount());",
         f"GetImageTable().TakeBack({_field});", 1),
    ])
PATCHES.setdefault("src/openrct2/object/ImageTable.h", []).extend([
    ("""    std::vector<rct_g1_element> _entries;
""", """    std::vector<rct_g1_element> _entries;
    // While the sprites are in the list of the engine (Lend): where, and how many.
    uint32_t _lentBase = 0;
    uint32_t _lentCount = 0;
""", 1),
    ("""        return static_cast<uint32_t>(_entries.size());""",
     """        return _lentCount != 0 ? _lentCount : static_cast<uint32_t>(_entries.size());""", 1),
    ("""    const rct_g1_element* GetImages() const
""", """    uint32_t Lend();
    void TakeBack(uint32_t baseImageId);
    const rct_g1_element* GetImages() const
""", 1),
])
PATCHES.setdefault("src/openrct2/object/ImageTable.cpp", []).extend([
    ('#include "../core/IStream.hpp"', '#include "../core/IStream.hpp"\n#include "../core/MemoryStream.h"', 1),
    # An object file is in memory as one block when its sprites are read.
    # They go from that block to the store; upstream copies them to a second
    # block of the same size first (5.8 MB twice for the largest object).
    ("""        auto dataSize = static_cast<size_t>(imageDataSize);
""", """        if (auto* memory = dynamic_cast<OpenRCT2::MemoryStream*>(stream); memory != nullptr)
        {
            const uint64_t start = memory->GetPosition();
            const uint64_t pixelsAt = start + headerTableSize;
            const uint8_t* pixels = static_cast<const uint8_t*>(memory->GetData()) + pixelsAt;
            std::vector<rct_g1_element> elements;
            elements.reserve(numImages);
            bool whole = remainingBytes >= imageDataSize;
            for (uint32_t i = 0; i < numImages && whole; i++)
            {
                rct_g1_element element{};
                const uint32_t at = stream->ReadValue<uint32_t>();
                element.offset = const_cast<uint8_t*>(pixels + at);
                element.width = stream->ReadValue<int16_t>();
                element.height = stream->ReadValue<int16_t>();
                element.x_offset = stream->ReadValue<int16_t>();
                element.y_offset = stream->ReadValue<int16_t>();
                element.flags = stream->ReadValue<uint16_t>();
                element.zoomed_offset = stream->ReadValue<uint16_t>();
                // The line table of a compressed sprite must be inside the block before it is read.
                const uint64_t least = (element.flags & G1_FLAG_RLE_COMPRESSION) && element.height > 0
                    ? static_cast<uint64_t>(element.height) * 2
                    : 0;
                whole = at <= imageDataSize && at + least <= imageDataSize
                    && at + g1_calculate_data_size(&element) <= imageDataSize;
                elements.push_back(element);
            }
            if (whole)
            {
                for (auto& element : elements)
                {
                    element.offset = rct_store_put(element.offset, g1_calculate_data_size(&element));
                }
                stream->SetPosition(pixelsAt + imageDataSize);
                _entries.insert(_entries.end(), elements.begin(), elements.end());
                return;
            }
            // A file that is shorter than it says: as upstream reads it.
            stream->SetPosition(start);
        }

        auto dataSize = static_cast<size_t>(imageDataSize);
""", 1),
    ("""ImageTable::~ImageTable()
{
""", """const rct_g1_element* rct_image_list_raw(uint32_t imageId);

// From how many bytes of pixels a table that comes from a file is read through a window.
static size_t RctWindowFrom()
{
#ifndef RCT_TANMATSU
    if (const char* from = getenv("RCT_OBJECT_FILE_FROM"))
    {
        return static_cast<size_t>(atol(from));
    }
#endif
    return 256 * 1024;
}

uint32_t ImageTable::Lend()
{
    const uint32_t count = GetCount();
    const uint32_t base = gfx_object_allocate_images(_entries.data(), count);
    // Only a table whose pixels are in the store: its elements are whole in the list.
    if (_data == nullptr && _lentCount == 0 && count != 0 && base != 0 && base != UINT32_MAX
        && rct_image_list_raw(base + count - 1) != nullptr)
    {
        _lentBase = base;
        _lentCount = count;
        std::vector<rct_g1_element>().swap(_entries);
    }
    return base;
}

void ImageTable::TakeBack(uint32_t baseImageId)
{
    if (_lentCount != 0)
    {
        const uint32_t count = _lentCount;
        _entries.resize(count);
        for (uint32_t i = 0; i < count; i++)
        {
            _entries[i] = *rct_image_list_raw(_lentBase + i);
        }
        _lentBase = 0;
        _lentCount = 0;
    }
    gfx_object_free_images(baseImageId, GetCount());
}

ImageTable::~ImageTable()
{
    if (_lentCount != 0)
    {
        // Destroyed without Unload(): the store's handles are in the engine's list.
        for (uint32_t i = 0; i < _lentCount; i++)
        {
            rct_store_release(rct_image_list_raw(_lentBase + i)->offset);
        }
        return;
    }
""", 1),
])


# --- A large object file is decoded from the card in pieces ---
# ReadChunk() reads the whole encoded chunk into one block and decodes it into
# a second one: 5.8 MB and 5.6 MB at the same time for the largest object
# (ARRX), and "Allocation of 5774360 bytes failed" on the badge. An RLE chunk
# of 256 KB and more is read 64 KB at a time, twice: once for its decoded
# size, once into a block of exactly that size.
PATCHES.setdefault("src/openrct2/rct12/SawyerChunkReader.cpp", []).extend([
    ("""std::shared_ptr<SawyerChunk> SawyerChunkReader::ReadChunk()
{
""", """namespace
{
    size_t RlePiecesFrom()
    {
#ifndef RCT_TANMATSU
        if (const char* from = getenv("RCT_RLE_PIECES_FROM"))
        {
            return static_cast<size_t>(atol(from));
        }
#endif
        return 256 * 1024;
    }

    // One pass over an RLE chunk in the stream. Without a destination: only its decoded size.
    size_t RlePass(OpenRCT2::IStream* stream, size_t srcLength, uint8_t* dst, size_t dstCapacity, FILE* file = nullptr)
    {
        auto toFile = [file](const uint8_t* bytes, size_t n) {
            if (file != nullptr && fwrite(bytes, 1, n, file) != n)
            {
                throw std::runtime_error("Unable to write the temporary file of a large object.");
            }
        };
        constexpr size_t kPiece = 64 * 1024;
        auto piece = std::make_unique<uint8_t[]>(kPiece);
        size_t left = srcLength, at = 0, have = 0, out = 0;
        auto more = [&]() {
            if (at < have)
            {
                return true;
            }
            if (left == 0)
            {
                return false;
            }
            have = std::min(left, kPiece);
            if (stream->TryRead(piece.get(), have) != have)
            {
                throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_CHUNK_SIZE);
            }
            left -= have;
            at = 0;
            return true;
        };
        while (more())
        {
            const uint8_t code = piece[at++];
            if (code & 128)
            {
                if (!more())
                {
                    throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE);
                }
                const uint8_t value = piece[at++];
                const size_t count = 257 - code;
                if (dst != nullptr)
                {
                    if (out + count > dstCapacity)
                    {
                        throw SawyerChunkException(EXCEPTION_MSG_DESTINATION_TOO_SMALL);
                    }
                    std::fill_n(dst + out, count, value);
                }
                if (file != nullptr)
                {
                    uint8_t run[130];
                    std::fill_n(run, count, value);
                    toFile(run, count);
                }
                out += count;
            }
            else
            {
                size_t count = static_cast<size_t>(code) + 1;
                if (dst != nullptr && out + count > dstCapacity)
                {
                    throw SawyerChunkException(EXCEPTION_MSG_DESTINATION_TOO_SMALL);
                }
                while (count != 0)
                {
                    if (!more())
                    {
                        throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_RLE);
                    }
                    const size_t n = std::min(count, have - at);
                    if (dst != nullptr)
                    {
                        std::memcpy(dst + out, piece.get() + at, n);
                    }
                    toFile(piece.get() + at, n);
                    at += n;
                    out += n;
                    count -= n;
                }
            }
        }
        return out;
    }

    uint8_t* DecodeRleInPieces(OpenRCT2::IStream* stream, size_t srcLength, size_t& length)
    {
        const uint64_t start = stream->GetPosition();
        const size_t size = RlePass(stream, srcLength, nullptr, 0);
        stream->SetPosition(start);
        if (size == 0)
        {
            throw SawyerChunkException(EXCEPTION_MSG_ZERO_SIZED_CHUNK);
        }
        if (size > MAX_UNCOMPRESSED_CHUNK_SIZE)
        {
            throw SawyerChunkException(EXCEPTION_MSG_DESTINATION_TOO_SMALL);
        }
        auto buffer = static_cast<uint8_t*>(std::malloc(size + 16));
        if (buffer == nullptr)
        {
            throw std::runtime_error("Unable to allocate large temporary buffer.");
        }
        try
        {
            length = RlePass(stream, srcLength, buffer, size);
        }
        catch (const std::exception&)
        {
            std::free(buffer);
            throw;
        }
        return buffer;
    }
} // namespace

size_t SawyerChunkReader::ReadChunkToFile(const char* path, size_t from)
{
    const uint64_t originalPosition = _stream->GetPosition();
    FILE* file = nullptr;
    try
    {
        auto header = _stream->ReadValue<sawyercoding_chunk_header>();
        if (header.encoding == CHUNK_ENCODING_RLE && header.length >= from / 2 && header.length < MAX_UNCOMPRESSED_CHUNK_SIZE)
        {
            const uint64_t start = _stream->GetPosition();
            const size_t size = RlePass(_stream, header.length, nullptr, 0);
            _stream->SetPosition(start);
            if (size >= from && size <= MAX_UNCOMPRESSED_CHUNK_SIZE && (file = fopen(path, "wb")) != nullptr)
            {
                setvbuf(file, nullptr, _IOFBF, 32 * 1024);
                RlePass(_stream, header.length, nullptr, 0, file);
                const bool written = fclose(file) == 0;
                file = nullptr;
                if (written)
                {
                    return size;
                }
                remove(path);
            }
        }
    }
    catch (const std::exception&)
    {
        if (file != nullptr)
        {
            fclose(file);
            remove(path);
        }
    }
    _stream->SetPosition(originalPosition);
    return 0;
}

std::shared_ptr<SawyerChunk> SawyerChunkReader::ReadChunk()
{
""", 1),
    ("""                auto compressedData = std::make_unique<uint8_t[]>(header.length);
                if (_stream->TryRead(compressedData.get(), header.length) != header.length)
                {
                    throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_CHUNK_SIZE);
                }

                size_t uncompressedLength = 0;
                auto buffer = DecodeGrowing(""", """                if (header.encoding == CHUNK_ENCODING_RLE && header.length >= RlePiecesFrom())
                {
                    size_t pieceLength = 0;
                    auto pieceBuffer = DecodeRleInPieces(_stream, header.length, pieceLength);
                    return std::make_shared<SawyerChunk>(SAWYER_ENCODING::RLE, pieceBuffer, pieceLength);
                }
                auto compressedData = std::make_unique<uint8_t[]>(header.length);
                if (_stream->TryRead(compressedData.get(), header.length) != header.length)
                {
                    throw SawyerChunkException(EXCEPTION_MSG_CORRUPT_CHUNK_SIZE);
                }

                size_t uncompressedLength = 0;
                auto buffer = DecodeGrowing(""", 1),
])

# --- An object is loaded as soon as it is made ---
# Upstream makes all objects of a park and then loads them. Until its Load()
# an object holds its own sprite table (Lend(), above), so at the end of the
# first loop all tables were in memory at once: 2 to 3 MB for a large park.
# With one thread the order of the Load() calls is the same.
PATCHES.setdefault("src/openrct2/object/ObjectManager.cpp", []).extend([
    ("""                        _objectRepository.RegisterLoadedObject(requiredObject, std::move(newObject));
                    }
                }
                else
                {
                    object = loadedObject;
                }
""", """                        _objectRepository.RegisterLoadedObject(requiredObject, std::move(newObject));
                        try
                        {
                            object->Load();
                        }
                        catch (const std::bad_alloc&)
                        {
                            badObjects.push_back(ObjectEntryDescriptor(requiredObject->ObjectEntry));
                        }
                    }
                }
                else
                {
                    object = loadedObject;
                }
""", 1),
    ("""        // Load objects
        for (auto* obj : newLoadedObjects)
        {
            obj->Load();
        }

        if (!badObjects.empty())
""", """        if (!badObjects.empty())
""", 1),
])

# --- A large object is decoded to a file and its sprites are read in pieces ---
# The largest object (ARRX) is 5.6 MB decoded, in one block; 35 of the 139
# parks of RollerCoaster Tycoon Classic have it. A chunk of 1 MB and more goes
# to a file beside the sprite pack, and ImageTable::Read() takes each sprite
# from there through a window of 256 KB. The same sprites reach the store in
# the same order, so the pack is the same to the byte.
PATCHES.setdefault("src/openrct2/rct12/SawyerChunkReader.h", []).extend([
    ("""    [[nodiscard]] std::shared_ptr<SawyerChunk> ReadChunkTrack();
""", """    [[nodiscard]] std::shared_ptr<SawyerChunk> ReadChunkTrack();

    /**
     * Decodes the next chunk to a file when it is an RLE chunk of `from` bytes
     * and more (decoded). Returns its decoded length, or 0 with the stream
     * where it was: then ReadChunk() reads it.
     */
    size_t ReadChunkToFile(const char* path, size_t from);
""", 1),
])
PATCHES.setdefault("src/openrct2/object/ObjectFactory.cpp", []).extend([
    ('#include "../core/rct_port.h"\n', '#include "../core/rct_port.h"\n#include "../drawing/rct_store.h"\n', 1),
    ("""                auto chunk = chunkReader.ReadChunk();
                log_verbose("  size: %zu", chunk->GetLength());

                auto chunkStream = OpenRCT2::MemoryStream(chunk->GetData(), chunk->GetLength());
                auto readContext = ReadObjectContext(objectRepository, objectName, !gOpenRCT2NoGraphics, nullptr);
                ReadObjectLegacy(*result, &readContext, &chunkStream);
""", """                size_t largeFrom = 1024 * 1024;
#ifndef RCT_TANMATSU
                if (const char* from = getenv("RCT_OBJECT_FILE_FROM"))
                {
                    largeFrom = static_cast<size_t>(atol(from));
                }
#endif
                auto readContext = ReadObjectContext(objectRepository, objectName, !gOpenRCT2NoGraphics, nullptr);
                const char* largePath = gOpenRCT2NoGraphics || gRctIndexing ? nullptr : rct_store_temp_path();
                if (largePath != nullptr && chunkReader.ReadChunkToFile(largePath, largeFrom) != 0)
                {
                    struct Remove
                    {
                        const char* path;
                        ~Remove()
                        {
                            remove(path);
                        }
                    } removeIt{ largePath };
                    auto chunkStream = OpenRCT2::FileStream(largePath, OpenRCT2::FILE_MODE_OPEN);
                    ReadObjectLegacy(*result, &readContext, &chunkStream);
                }
                else
                {
                    auto chunk = chunkReader.ReadChunk();
                    log_verbose("  size: %zu", chunk->GetLength());

                    auto chunkStream = OpenRCT2::MemoryStream(chunk->GetData(), chunk->GetLength());
                    ReadObjectLegacy(*result, &readContext, &chunkStream);
                }
""", 1),
])
PATCHES.setdefault("src/openrct2/object/ImageTable.cpp", []).extend([
    ("""            // A file that is shorter than it says: as upstream reads it.
            stream->SetPosition(start);
        }
""", """            // A file that is shorter than it says: as upstream reads it.
            stream->SetPosition(start);
        }
        else if (remainingBytes >= imageDataSize && imageDataSize >= RctWindowFrom())
        {
            // A large object from its decoded file (ObjectFactory): no block for all its pixels.
            std::vector<rct_g1_element> elements(numImages);
            std::vector<uint32_t> at(numImages);
            for (uint32_t i = 0; i < numImages; i++)
            {
                at[i] = stream->ReadValue<uint32_t>();
                elements[i].width = stream->ReadValue<int16_t>();
                elements[i].height = stream->ReadValue<int16_t>();
                elements[i].x_offset = stream->ReadValue<int16_t>();
                elements[i].y_offset = stream->ReadValue<int16_t>();
                elements[i].flags = stream->ReadValue<uint16_t>();
                elements[i].zoomed_offset = stream->ReadValue<uint16_t>();
            }
            const uint64_t pixelsAt = stream->GetPosition();
            // A compressed sprite: a table of lines with 16-bit places, then the last line.
            constexpr size_t kMost = 160 * 1024;
            std::vector<uint8_t> window(256 * 1024);
            uint64_t windowAt = 0;
            size_t windowHas = 0;
            for (uint32_t i = 0; i < numImages; i++)
            {
                auto& element = elements[i];
                if (at[i] > imageDataSize)
                {
                    throw std::runtime_error("A sprite outside the image table.");
                }
                const size_t left = imageDataSize - at[i];
                size_t need = std::min(left, kMost);
                if (!(element.flags & G1_FLAG_RLE_COMPRESSION))
                {
                    element.offset = window.data();
                    need = g1_calculate_data_size(&element);
                    if (need > left)
                    {
                        throw std::runtime_error("A sprite outside the image table.");
                    }
                    if (need > window.size())
                    {
                        window.resize(need);
                        windowHas = 0;
                    }
                }
                if (windowHas == 0 || at[i] < windowAt || at[i] + need > windowAt + windowHas)
                {
                    stream->SetPosition(pixelsAt + at[i]);
                    windowAt = at[i];
                    windowHas = static_cast<size_t>(stream->TryRead(window.data(), std::min(left, window.size())));
                    if (windowHas < need)
                    {
                        throw std::runtime_error("The image table is shorter than it says.");
                    }
                }
                element.offset = window.data() + (at[i] - windowAt);
                const size_t length = g1_calculate_data_size(&element);
                if (length > need)
                {
                    throw std::runtime_error("A sprite larger than the window.");
                }
                element.offset = rct_store_put(element.offset, length);
            }
            stream->SetPosition(pixelsAt + imageDataSize);
            _entries.insert(_entries.end(), elements.begin(), elements.end());
            return;
        }
""", 1),
])

# --- PC test: a park loaded after another one in the same run ---
# tools/host/second-park-test.sh: the first park's objects are unloaded
# (ImageTable::TakeBack) before the second one loads, as on the badge, where
# the title screen's park comes first.
PATCHES.setdefault("src/openrct2/interface/Screenshot.cpp", []).extend([
    ("""        if (!context->LoadParkFromFile(inputPath))
        {
            throw std::runtime_error("Failed to load park.");
        }
""", """#ifndef RCT_TANMATSU
        if (const char* first = getenv("RCT_LOAD_FIRST"))
        {
            if (!context->LoadParkFromFile(first))
            {
                throw std::runtime_error("Failed to load the first park.");
            }
        }
#endif
        if (!context->LoadParkFromFile(inputPath))
        {
            throw std::runtime_error("Failed to load park.");
        }
""", 1),
])

# --- A scroll with a window open: the picture moves under the window ---
# Upstream cuts the view in pieces around every window on it and each piece
# paints its own new strip: with one window in the middle of the view that
# is four strips a step in place of one (on the badge 20 to 25 pictures a
# second with the scenario's objective window open, 30 this way). Here a
# plain window that does not reach from side to side or from top to bottom
# of the view is not a reason to cut: its pixels are kept, the whole picture
# moves, the pixels go back, and only the border beside the window where its
# moved copy landed is painted. Windows that span the view (the toolbars)
# are cut around as before: that costs no extra strip.
PATCHES.setdefault("src/openrct2/interface/Viewport.cpp", []).extend([
    ("""static void viewport_redraw_after_shift(
    rct_drawpixelinfo* dpi, rct_window* window, rct_viewport* viewport, const ScreenCoordsXY& coords)
{
""", """bool gRctMoveUnderWindows = true; // the test script: "windows under|around"

namespace
{
    struct RctKeptWindow
    {
        const rct_window* window;
        int32_t left, top, right, bottom;
        size_t offset;
    };
    RctKeptWindow _rctKept[6];
    int _rctKeptCount = 0;
    std::vector<uint8_t> _rctKeptPixels;

    bool RctWindowIsKept(const rct_window* w)
    {
        for (int i = 0; i < _rctKeptCount; i++)
            if (_rctKept[i].window == w)
                return true;
        return false;
    }

    // The windows on this view that the picture may move under, and their
    // pixels. False: do it as upstream.
    bool RctKeepWindows(rct_drawpixelinfo* dpi, rct_window* window, rct_viewport* viewport, int32_t dx, int32_t dy)
    {
        _rctKeptCount = 0;
        if (!gRctMoveUnderWindows || dpi->x != 0 || dpi->y != 0 || dpi->bits == nullptr)
            return false;
        if (abs(dx) >= viewport->width || abs(dy) >= viewport->height)
            return false;
        const int32_t vl = std::max<int32_t>(viewport->pos.x, 0), vt = std::max<int32_t>(viewport->pos.y, 0);
        const int32_t vr = std::min<int32_t>(viewport->pos.x + viewport->width, dpi->width);
        const int32_t vb = std::min<int32_t>(viewport->pos.y + viewport->height, dpi->height);
        size_t bytes = 0;
        for (auto it = window_get_iterator(window); it != g_window_list.end(); it++)
        {
            auto w = it->get();
            if ((w->flags & WF_TRANSPARENT) || w->viewport == viewport)
                continue;
            RctKeptWindow kept{ w, std::max<int32_t>(w->windowPos.x, vl), std::max<int32_t>(w->windowPos.y, vt),
                                std::min<int32_t>(w->windowPos.x + w->width, vr),
                                std::min<int32_t>(w->windowPos.y + w->height, vb), bytes };
            if (kept.left >= kept.right || kept.top >= kept.bottom)
                continue;
            if (kept.left <= viewport->pos.x && kept.right >= viewport->pos.x + viewport->width)
                continue;
            if (kept.top <= viewport->pos.y && kept.bottom >= viewport->pos.y + viewport->height)
                continue;
            bytes += static_cast<size_t>(kept.right - kept.left) * (kept.bottom - kept.top);
            if (_rctKeptCount == static_cast<int>(std::size(_rctKept)) || bytes > 256 * 1024)
            {
                _rctKeptCount = 0;
                return false;
            }
            _rctKept[_rctKeptCount++] = kept;
        }
        if (_rctKeptCount == 0)
            return false;
        try
        {
            if (_rctKeptPixels.size() < bytes)
                _rctKeptPixels.resize(bytes);
        }
        catch (const std::bad_alloc&)
        {
            _rctKeptCount = 0;
            return false;
        }
        const int32_t stride = dpi->width + dpi->pitch;
        for (int i = 0; i < _rctKeptCount; i++)
        {
            const auto& k = _rctKept[i];
            uint8_t* to = _rctKeptPixels.data() + k.offset;
            for (int32_t y = k.top; y < k.bottom; y++, to += k.right - k.left)
                std::memcpy(to, dpi->bits + y * stride + k.left, k.right - k.left);
        }
        return true;
    }

    // After the move: the windows' pixels back, and the view painted where
    // a window's moved copy lies beside it.
    void RctPutWindowsBack(rct_drawpixelinfo* dpi, rct_viewport* viewport, int32_t dx, int32_t dy)
    {
        const int kept = _rctKeptCount;
        _rctKeptCount = 0;
        const int32_t stride = dpi->width + dpi->pitch;
        for (int i = 0; i < kept; i++)
        {
            const auto& k = _rctKept[i];
            const uint8_t* from = _rctKeptPixels.data() + k.offset;
            for (int32_t y = k.top; y < k.bottom; y++, from += k.right - k.left)
                std::memcpy(dpi->bits + y * stride + k.left, from, k.right - k.left);
        }
        const int32_t vl = std::max<int32_t>(viewport->pos.x, 0), vt = std::max<int32_t>(viewport->pos.y, 0);
        const int32_t vr = std::min<int32_t>(viewport->pos.x + viewport->width, dpi->width);
        const int32_t vb = std::min<int32_t>(viewport->pos.y + viewport->height, dpi->height);
        auto draw = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
            left = std::max(left, vl);
            top = std::max(top, vt);
            right = std::min(right, vr);
            bottom = std::min(bottom, vb);
            if (left < right && top < bottom)
                window_draw_all(dpi, left, top, right, bottom);
        };
        for (int i = 0; i < kept; i++)
        {
            const RctKeptWindow k = _rctKept[i];
            const int32_t top = k.top + std::min(dy, 0), bottom = k.bottom + std::max(dy, 0);
            if (dx > 0)
                draw(k.right, top, k.right + dx, bottom);
            else if (dx < 0)
                draw(k.left + dx, top, k.left, bottom);
            if (dy > 0)
                draw(k.left, k.bottom, k.right, k.bottom + dy);
            else if (dy < 0)
                draw(k.left, k.top + dy, k.right, k.top);
        }
    }
} // namespace

static void viewport_redraw_after_shift(
    rct_drawpixelinfo* dpi, rct_window* window, rct_viewport* viewport, const ScreenCoordsXY& coords)
{
""", 1),
        ("""        if (viewport == window->viewport || viewport->pos.x + viewport->width <= window->windowPos.x
""", """        if (viewport == window->viewport || RctWindowIsKept(window)
            || viewport->pos.x + viewport->width <= window->windowPos.x
""", 1),
        ("""    viewport_redraw_after_shift(dpi, window, viewport, { x_diff, y_diff });
}
""", """    const bool rctKept = RctKeepWindows(dpi, window, viewport, x_diff, y_diff);
    viewport_redraw_after_shift(dpi, window, viewport, { x_diff, y_diff });
    if (rctKept)
        RctPutWindowsBack(dpi, viewport, x_diff, y_diff);
}
""", 1),
])


# --- Only a window with a see-through colour is see-through ---
# Upstream marks every window of a theme WF_TRANSPARENT ("there doesn't seem
# to be any side-effects"). The side effect on the badge: at every step of a
# scroll the view is painted again under every open window, and the window
# itself is painted for every strip that touches it (the objective window:
# 14 paints and 50 ms a picture; 9 to 12 pictures a second against 28 to 30).
# It also put the flag back on the toolbars that TopToolbar.cpp makes plain.
# Windows that are made see-through where they are created keep that.
PATCHES.setdefault("src/openrct2-ui/interface/Theme.cpp", []).extend([
    ("""    // Some windows need to be transparent even if the colours aren't.
    // There doesn't seem to be any side-effects for all windows being transparent
    window->flags |= WF_TRANSPARENT;
""", """    extern bool gRctOpaqueToolbars; // port/plugin/rct_engine.cpp
    bool rctSeeThrough = !gRctOpaqueToolbars;
    for (int32_t i = 0; i < 6; i++)
        if (window->colours[i] & COLOUR_FLAG_TRANSLUCENT)
            rctSeeThrough = true;
    if (gRctOpaqueToolbars && (window->classification == WC_TOP_TOOLBAR || window->classification == WC_BOTTOM_TOOLBAR))
        rctSeeThrough = false;
    if (rctSeeThrough)
        window->flags |= WF_TRANSPARENT;
""", 1),
])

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

    # A plugin on the badge has no thread-local storage, and the engine has
    # two threads at most: the game's and the painter's helper
    # (core/rct_pair.h). A thread-local buffer becomes two, chosen by
    # RctPairSelf(): the text buffers, which the painter's first half uses
    # for signs and banners. What has a start value (the two palettes, which
    # the port only reads, and a random generator) becomes a plain variable;
    # inside a function "thread_local" also means "static".
    for rel, data in files.items():
        if rel.startswith("src/openrct2") and rel.endswith((".cpp", ".h", ".hpp")) and b"thread_local " in data:
            before = data
            data = re.sub(rb"(?m)^extern thread_local (\w+) (gCommon\w+)\[(\d+)\];",
                          rb"extern \1 \2Pair[2][\3];\n#define \2 (\2Pair[::RctPairSelf()])", data)
            data = re.sub(rb"(?m)^thread_local (\w+) (gCommon\w+)\[(\d+)\];", rb"\1 \2Pair[2][\3];", data)
            data = re.sub(rb"(?m)^([ \t]+)thread_local ([\w:<>]+) (\w+);",
                          rb"\1static \2 \3Pair[2];\n\1\2& \3 = \3Pair[::RctPairSelf()];", data)
            if data != before:
                data = b"int RctPairSelf();\n" + data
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
