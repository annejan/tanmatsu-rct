// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// See rct_mini.h. The files that are read are game data from outside: every
// length is checked against the file and against a limit before it is used.

#include "rct_mini.h"

#include <cstdlib>
#include <cstring>
#include <zlib.h>

namespace rct_mini
{
    namespace
    {
        constexpr uint32_t kMaxEntries = 4096;
        constexpr uint32_t kMaxFileBytes = 8u * 1024 * 1024;
        constexpr uint32_t kMaxPngSide = 4096;

        uint16_t Le16(const uint8_t* p)
        {
            return static_cast<uint16_t>(p[0] | (p[1] << 8));
        }

        uint32_t Le32(const uint8_t* p)
        {
            return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16)
                | (static_cast<uint32_t>(p[3]) << 24);
        }

        uint32_t Be32(const uint8_t* p)
        {
            return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16)
                | (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
        }

        bool ReadAt(FILE* file, long offset, void* dst, size_t length)
        {
            return fseek(file, offset, SEEK_SET) == 0 && fread(dst, 1, length, file) == length;
        }

        // Raw deflate (windowBits -15) or a zlib stream (15) into a block of a known size.
        bool Inflate(const uint8_t* src, size_t srcLength, uint8_t* dst, size_t dstLength, int windowBits)
        {
            z_stream z;
            memset(&z, 0, sizeof(z));
            if (inflateInit2(&z, windowBits) != Z_OK)
            {
                return false;
            }
            z.next_in = const_cast<Bytef*>(src);
            z.avail_in = static_cast<uInt>(srcLength);
            z.next_out = dst;
            z.avail_out = static_cast<uInt>(dstLength);
            int result = inflate(&z, Z_FINISH);
            bool ok = result == Z_STREAM_END && z.total_out == dstLength;
            inflateEnd(&z);
            return ok;
        }
    } // namespace

    bool ZipList(FILE* file, std::vector<ZipEntry>& entries)
    {
        entries.clear();
        if (fseek(file, 0, SEEK_END) != 0)
        {
            return false;
        }
        long fileSize = ftell(file);
        if (fileSize < 22)
        {
            return false;
        }
        // The end record is the last thing in the file, before a comment of at most 64 KB.
        long tailSize = fileSize < 22 + 65535 ? fileSize : 22 + 65535;
        std::vector<uint8_t> tail(static_cast<size_t>(tailSize));
        if (!ReadAt(file, fileSize - tailSize, tail.data(), tail.size()))
        {
            return false;
        }
        long at = -1;
        for (long i = tailSize - 22; i >= 0; i--)
        {
            if (tail[i] == 'P' && tail[i + 1] == 'K' && tail[i + 2] == 5 && tail[i + 3] == 6)
            {
                at = i;
                break;
            }
        }
        if (at < 0)
        {
            return false;
        }
        const uint8_t* end = tail.data() + at;
        uint32_t count = Le16(end + 10);
        uint32_t directorySize = Le32(end + 12);
        uint32_t directoryOffset = Le32(end + 16);
        if (count > kMaxEntries || directorySize > kMaxFileBytes || directoryOffset > static_cast<uint32_t>(fileSize)
            || directorySize > static_cast<uint32_t>(fileSize) - directoryOffset)
        {
            return false;
        }
        std::vector<uint8_t> directory(directorySize);
        if (directorySize != 0 && !ReadAt(file, static_cast<long>(directoryOffset), directory.data(), directorySize))
        {
            return false;
        }
        size_t pos = 0;
        for (uint32_t i = 0; i < count; i++)
        {
            if (pos + 46 > directory.size() || Le32(&directory[pos]) != 0x02014B50)
            {
                return false;
            }
            const uint8_t* h = &directory[pos];
            size_t nameLength = Le16(h + 28);
            size_t extraLength = Le16(h + 30);
            size_t commentLength = Le16(h + 32);
            if (pos + 46 + nameLength + extraLength + commentLength > directory.size())
            {
                return false;
            }
            ZipEntry entry;
            entry.method = Le16(h + 10);
            entry.packedSize = Le32(h + 20);
            entry.size = Le32(h + 24);
            entry.headerOffset = Le32(h + 42);
            entry.name.assign(reinterpret_cast<const char*>(h + 46), nameLength);
            entries.push_back(std::move(entry));
            pos += 46 + nameLength + extraLength + commentLength;
        }
        return true;
    }

    bool ZipRead(FILE* file, const ZipEntry& entry, std::vector<uint8_t>& data)
    {
        data.clear();
        if (entry.size > kMaxFileBytes || entry.packedSize > kMaxFileBytes)
        {
            return false;
        }
        uint8_t h[30];
        if (!ReadAt(file, static_cast<long>(entry.headerOffset), h, sizeof(h)) || Le32(h) != 0x04034B50)
        {
            return false;
        }
        long dataOffset = static_cast<long>(entry.headerOffset) + 30 + Le16(h + 26) + Le16(h + 28);
        if (entry.method == 0)
        {
            if (entry.packedSize != entry.size)
            {
                return false;
            }
            data.resize(entry.size);
            return entry.size == 0 || ReadAt(file, dataOffset, data.data(), entry.size);
        }
        if (entry.method != 8)
        {
            return false;
        }
        std::vector<uint8_t> packed(entry.packedSize);
        if (entry.packedSize == 0 || !ReadAt(file, dataOffset, packed.data(), entry.packedSize))
        {
            return false;
        }
        data.resize(entry.size);
        if (!Inflate(packed.data(), packed.size(), data.data(), data.size(), -15))
        {
            data.clear();
            return false;
        }
        return true;
    }

    namespace
    {
        uint8_t Paeth(uint8_t a, uint8_t b, uint8_t c)
        {
            int p = a + b - c;
            int pa = abs(p - a);
            int pb = abs(p - b);
            int pc = abs(p - c);
            if (pa <= pb && pa <= pc)
            {
                return a;
            }
            return pb <= pc ? b : c;
        }

        // One sample of `depth` bits at pixel x of a row (depth 1, 2, 4, 8; of 16 the high byte).
        uint8_t Sample(const uint8_t* row, uint32_t x, uint32_t depth)
        {
            if (depth == 8)
            {
                return row[x];
            }
            if (depth == 16)
            {
                return row[x * 2];
            }
            uint32_t bit = x * depth;
            return static_cast<uint8_t>((row[bit >> 3] >> (8 - depth - (bit & 7))) & ((1u << depth) - 1));
        }
    } // namespace

    const char* PngDecode(const uint8_t* data, size_t size, bool expandTo32, Png& out)
    {
        static const uint8_t signature[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
        if (size < 8 + 25 || memcmp(data, signature, 8) != 0)
        {
            return "not a PNG file";
        }
        uint32_t width = 0, height = 0, depth = 0, colourType = 0;
        bool header = false;
        uint8_t palette[256][4];
        uint32_t paletteSize = 0;
        for (auto& c : palette)
        {
            c[0] = c[1] = c[2] = 0;
            c[3] = 255;
        }
        bool hasKey = false;
        uint16_t key[3] = { 0, 0, 0 };
        std::vector<uint8_t> packed;

        size_t pos = 8;
        bool ended = false;
        while (!ended)
        {
            if (pos + 12 > size)
            {
                return "the PNG file ends early";
            }
            uint32_t length = Be32(data + pos);
            const uint8_t* type = data + pos + 4;
            const uint8_t* body = data + pos + 8;
            if (length > size || pos + 12 + length > size)
            {
                return "a PNG chunk is longer than the file";
            }
            if (memcmp(type, "IHDR", 4) == 0)
            {
                if (length != 13)
                {
                    return "a wrong PNG header";
                }
                width = Be32(body);
                height = Be32(body + 4);
                depth = body[8];
                colourType = body[9];
                if (body[10] != 0 || body[11] != 0)
                {
                    return "an unknown PNG compression or filter";
                }
                if (body[12] != 0)
                {
                    return "an interlaced PNG is not read";
                }
                header = true;
            }
            else if (memcmp(type, "PLTE", 4) == 0)
            {
                paletteSize = length / 3;
                if (paletteSize > 256)
                {
                    return "a PNG palette of more than 256 colours";
                }
                for (uint32_t i = 0; i < paletteSize; i++)
                {
                    palette[i][0] = body[i * 3];
                    palette[i][1] = body[i * 3 + 1];
                    palette[i][2] = body[i * 3 + 2];
                }
            }
            else if (memcmp(type, "tRNS", 4) == 0)
            {
                if (colourType == 3)
                {
                    for (uint32_t i = 0; i < length && i < 256; i++)
                    {
                        palette[i][3] = body[i];
                    }
                }
                else if (colourType == 0 && length >= 2)
                {
                    hasKey = true;
                    key[0] = key[1] = key[2] = static_cast<uint16_t>((body[0] << 8) | body[1]);
                }
                else if (colourType == 2 && length >= 6)
                {
                    hasKey = true;
                    for (int i = 0; i < 3; i++)
                    {
                        key[i] = static_cast<uint16_t>((body[i * 2] << 8) | body[i * 2 + 1]);
                    }
                }
            }
            else if (memcmp(type, "IDAT", 4) == 0)
            {
                if (packed.size() + length > kMaxFileBytes)
                {
                    return "a PNG file that is too large";
                }
                packed.insert(packed.end(), body, body + length);
            }
            else if (memcmp(type, "IEND", 4) == 0)
            {
                ended = true;
            }
            pos += 12 + length;
        }
        if (!header || width == 0 || height == 0 || width > kMaxPngSide || height > kMaxPngSide)
        {
            return "a PNG picture of a size that is not read";
        }
        uint32_t channels;
        switch (colourType)
        {
            case 0:
                channels = 1;
                break;
            case 2:
                channels = 3;
                break;
            case 3:
                channels = 1;
                break;
            case 4:
                channels = 2;
                break;
            case 6:
                channels = 4;
                break;
            default:
                return "an unknown PNG colour type";
        }
        bool depthOk = depth == 8 || (depth == 16 && colourType != 3)
            || ((depth == 1 || depth == 2 || depth == 4) && (colourType == 0 || colourType == 3));
        if (!depthOk)
        {
            return "a PNG bit depth that is not read";
        }
        uint32_t rowBytes = (width * channels * depth + 7) / 8;
        uint32_t step = channels * depth / 8; // the filters' distance to the pixel on the left
        if (step == 0)
        {
            step = 1;
        }
        std::vector<uint8_t> raw(static_cast<size_t>(rowBytes + 1) * height);
        if (!Inflate(packed.data(), packed.size(), raw.data(), raw.size(), 15))
        {
            return "damaged PNG pixel data";
        }
        packed.clear();
        packed.shrink_to_fit();

        // Take the filters off, in place: the row above is already plain.
        for (uint32_t y = 0; y < height; y++)
        {
            uint8_t* row = &raw[static_cast<size_t>(rowBytes + 1) * y];
            uint8_t filter = row[0];
            uint8_t* cur = row + 1;
            const uint8_t* up = y == 0 ? nullptr : cur - (rowBytes + 1);
            if (filter > 4)
            {
                return "an unknown PNG row filter";
            }
            for (uint32_t i = 0; i < rowBytes; i++)
            {
                uint8_t a = i >= step ? cur[i - step] : 0;
                uint8_t b = up != nullptr ? up[i] : 0;
                uint8_t c = (up != nullptr && i >= step) ? up[i - step] : 0;
                switch (filter)
                {
                    case 1:
                        cur[i] = static_cast<uint8_t>(cur[i] + a);
                        break;
                    case 2:
                        cur[i] = static_cast<uint8_t>(cur[i] + b);
                        break;
                    case 3:
                        cur[i] = static_cast<uint8_t>(cur[i] + ((a + b) >> 1));
                        break;
                    case 4:
                        cur[i] = static_cast<uint8_t>(cur[i] + Paeth(a, b, c));
                        break;
                    default:
                        break;
                }
            }
        }

        bool indexed = !expandTo32 && (colourType == 3 || colourType == 0) && depth <= 8;
        if (!expandTo32 && !indexed && colourType != 2)
        {
            // libpng's rows are 2 or 4 bytes a pixel here, and upstream's reader stops on that.
            return "a PNG picture with alpha where a palette is wanted";
        }
        out.width = width;
        out.height = height;
        out.rgba = !indexed;
        out.pixels.assign(static_cast<size_t>(width) * height * (indexed ? 1 : 4), 0);
        uint8_t* dst = out.pixels.data();
        uint32_t wide = depth == 16 ? 2 : 1; // bytes a sample
        for (uint32_t y = 0; y < height; y++)
        {
            const uint8_t* row = &raw[static_cast<size_t>(rowBytes + 1) * y + 1];
            for (uint32_t x = 0; x < width; x++)
            {
                if (indexed)
                {
                    *dst++ = Sample(row, x, depth);
                    continue;
                }
                uint8_t r, g, b, a = 255;
                switch (colourType)
                {
                    case 3:
                    {
                        const uint8_t* c = palette[Sample(row, x, depth)];
                        r = c[0];
                        g = c[1];
                        b = c[2];
                        a = c[3];
                        break;
                    }
                    case 0:
                    {
                        uint32_t v = Sample(row, x, depth);
                        uint32_t full = depth == 16 ? static_cast<uint32_t>((row[x * 2] << 8) | row[x * 2 + 1]) : v;
                        if (hasKey && full == key[0])
                        {
                            a = 0;
                        }
                        // 1, 2 and 4 bits are spread over 0 to 255.
                        if (depth < 8)
                        {
                            v = v * 255 / ((1u << depth) - 1);
                        }
                        r = g = b = static_cast<uint8_t>(v);
                        break;
                    }
                    case 4:
                        r = g = b = row[x * 2 * wide];
                        a = row[(x * 2 + 1) * wide];
                        break;
                    case 2:
                    {
                        const uint8_t* p = row + x * 3 * wide;
                        r = p[0];
                        g = p[wide];
                        b = p[2 * wide];
                        if (hasKey && expandTo32)
                        {
                            uint16_t full[3];
                            for (int i = 0; i < 3; i++)
                            {
                                full[i] = depth == 16 ? static_cast<uint16_t>((p[i * 2] << 8) | p[i * 2 + 1]) : p[i];
                            }
                            if (full[0] == key[0] && full[1] == key[1] && full[2] == key[2])
                            {
                                a = 0;
                            }
                        }
                        break;
                    }
                    default:
                    {
                        const uint8_t* p = row + x * 4 * wide;
                        r = p[0];
                        g = p[wide];
                        b = p[2 * wide];
                        a = p[3 * wide];
                        break;
                    }
                }
                *dst++ = r;
                *dst++ = g;
                *dst++ = b;
                *dst++ = a;
            }
        }
        return nullptr;
    }
} // namespace rct_mini
