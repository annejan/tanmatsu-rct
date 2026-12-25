// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
// The PC side of tools/host/test-mini.sh: prints what rct_mini reads.
#include "rct_mini.h"

#include <cstring>
#include <zlib.h>

int main(int argc, char** argv)
{
    if (argc >= 3 && strcmp(argv[1], "zip") == 0)
    {
        FILE* f = fopen(argv[2], "rb");
        std::vector<rct_mini::ZipEntry> entries;
        if (f == nullptr || !rct_mini::ZipList(f, entries))
        {
            printf("FAIL list\n");
            return 1;
        }
        for (auto& e : entries)
        {
            std::vector<uint8_t> data;
            if (!rct_mini::ZipRead(f, e, data))
            {
                printf("FAIL read %s\n", e.name.c_str());
                return 1;
            }
            printf("%s %zu %08lx\n", e.name.c_str(), data.size(), crc32(0, data.data(), static_cast<uInt>(data.size())));
        }
        return 0;
    }
    if (argc >= 5 && strcmp(argv[1], "png") == 0)
    {
        FILE* f = fopen(argv[2], "rb");
        std::vector<uint8_t> data;
        uint8_t block[4096];
        size_t n;
        while (f != nullptr && (n = fread(block, 1, sizeof(block), f)) > 0)
        {
            data.insert(data.end(), block, block + n);
        }
        rct_mini::Png png;
        const char* error = rct_mini::PngDecode(data.data(), data.size(), argv[4][0] == '1', png);
        if (error != nullptr)
        {
            printf("FAIL %s\n", error);
            return 1;
        }
        FILE* o = fopen(argv[3], "wb");
        fwrite(png.pixels.data(), 1, png.pixels.size(), o);
        fclose(o);
        printf("%u %u %d\n", png.width, png.height, png.rgba ? 1 : 0);
        return 0;
    }
    return 2;
}
