// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// A zip reader and a PNG reader on zlib alone, for the .parkobj objects of
// OpenRCT2's objects package (a zip with object.json and images/*.png). They
// replace libzip and libpng, which the badge build does not have. Nothing of
// the engine is used here: tools/host/test-mini.sh builds this file for the
// PC and compares its results with unzip and Pillow.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace rct_mini
{
    struct ZipEntry
    {
        std::string name;
        uint32_t method;       // 0 stored, 8 deflate
        uint32_t packedSize;
        uint32_t size;
        uint32_t headerOffset; // of the local file header
    };

    // The archive's list (its central directory). False: not a zip this reads.
    bool ZipList(FILE* file, std::vector<ZipEntry>& entries);
    // One file's bytes. False: damaged, or a method other than 0 and 8.
    bool ZipRead(FILE* file, const ZipEntry& entry, std::vector<uint8_t>& data);

    struct Png
    {
        uint32_t width;
        uint32_t height;
        bool rgba;                   // 4 bytes a pixel (R, G, B, A); else 1 byte, the palette's index
        std::vector<uint8_t> pixels; // width * height * (rgba ? 4 : 1)
    };

    // expandTo32: always R, G, B, A. Without it a picture with a palette (or
    // a grey one of 8 bits or less) keeps its indices, as libpng does with
    // PNG_TRANSFORM_PACKING, and a picture without a palette becomes R, G, B, A.
    // Returns nullptr, or what is wrong with the file.
    const char* PngDecode(const uint8_t* data, size_t size, bool expandTo32, Png& out);
} // namespace rct_mini
