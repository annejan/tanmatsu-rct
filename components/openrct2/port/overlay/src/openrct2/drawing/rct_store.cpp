// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// See rct_store.h. The cache is one block used as a ring: a new sprite goes
// at the head and pushes out the oldest ones in its way. A sprite that is
// asked for again while it lies less than RCT_STORE_SAFE_BYTES before the
// head is copied to the head first, so that a pointer that was just handed
// out is never overwritten by the next few loads.
#include "rct_store.h"

#ifdef RCT_TANMATSU
extern "C" void rct_host_log(const char* line);
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include "Drawing.h"
#include <vector>

#ifndef RCT_STORE_PACK_DEFAULT
#    define RCT_STORE_PACK_DEFAULT "sprites.pak"
#endif
#ifndef RCT_STORE_ALLOC
#    define RCT_STORE_ALLOC(n) malloc(n)
#endif

namespace
{
    constexpr uint32_t kNotCached = 0xFFFFFFFFu;
    constexpr uint32_t kBig = 0xFFFFFFFEu;
    constexpr uint8_t kPack = 0;
    constexpr size_t kWriteBuffer = 64 * 1024;

    struct Entry
    {
        uint32_t fileOffset; // in the file (pack: from its start)
        uint32_t length : 24;
        uint32_t file : 7; // kPack, or 1 + index in _files
        uint32_t used : 1;
        uint32_t cachePos; // in the ring, kNotCached, or kBig (then bigData)
    };
    struct InRing
    {
        uint32_t index;
        uint32_t pos;
    };
    struct Big
    {
        uint32_t index;
        uint8_t* data;
    };

    std::recursive_mutex _lock;
    bool _ready;
    std::vector<Entry> _entries;
    std::vector<uint32_t> _free;
    std::vector<FILE*> _files;
    FILE* _pack;
    char _packPath[256];
    uint64_t _packSize;
    uint32_t _packHandles;
    std::vector<uint8_t> _writeBuffer;
    uint64_t _writeBufferAt;

    uint8_t* _ring;
    uint32_t _ringSize, _head;
    std::deque<InRing> _inRing;
    std::vector<Big> _bigs;

    rct_g1_element _resolved[64];
    uint32_t _resolvedNext;
    rct_store_stats _stats;

    void Fail(const char* what)
    {
#ifdef RCT_TANMATSU
        rct_host_log("rct_store:");
        rct_host_log(what);
#endif
        fprintf(stderr, "rct_store: %s\n", what);
        abort();
    }

    void Ready()
    {
        if (_ready)
            return;
        if (_packPath[0] == 0)
        {
            const char* p = getenv("RCT_STORE_PACK");
            snprintf(_packPath, sizeof(_packPath), "%s", p != nullptr ? p : RCT_STORE_PACK_DEFAULT);
        }
        if (_ringSize == 0)
        {
            const char* kb = getenv("RCT_STORE_CACHE_KB");
            _ringSize = (kb != nullptr ? static_cast<uint32_t>(atoi(kb)) : 4096u) * 1024u;
        }
        if (_ringSize < 2 * RCT_STORE_SAFE_BYTES)
            _ringSize = 2 * RCT_STORE_SAFE_BYTES;
        _pack = fopen(_packPath, "wb+");
        if (_pack == nullptr)
            Fail("cannot make the pack file");
        setvbuf(_pack, nullptr, _IONBF, 0);
        _writeBuffer.reserve(kWriteBuffer);
        _entries.reserve(40000);
        _stats.cacheBytes = _ringSize;
        _ready = true;
    }

    uint32_t NewEntry()
    {
        uint32_t index;
        if (!_free.empty())
        {
            index = _free.back();
            _free.pop_back();
        }
        else
        {
            index = static_cast<uint32_t>(_entries.size());
            if (index >= 0x003FFFFEu)
                Fail("too many sprites");
            _entries.push_back({});
        }
        _entries[index] = {};
        _entries[index].used = 1;
        _entries[index].cachePos = kNotCached;
        _stats.handles++;
        return index;
    }

    uint8_t* ToHandle(uint32_t index)
    {
        return reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(index + 1));
    }
    uint32_t ToIndex(const uint8_t* offset)
    {
        return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(offset)) - 1;
    }

    void FlushPack()
    {
        if (_writeBuffer.empty())
            return;
        if (fseek(_pack, static_cast<long>(_writeBufferAt), SEEK_SET) != 0
            || fwrite(_writeBuffer.data(), 1, _writeBuffer.size(), _pack) != _writeBuffer.size())
            Fail("cannot write the pack file (card full?)");
        _writeBuffer.clear();
    }

    void ReadPixels(const Entry& e, uint8_t* dst)
    {
        FILE* f = _pack;
        if (e.file == kPack)
        {
            if (!_writeBuffer.empty() && e.fileOffset + e.length > _writeBufferAt)
            {
                if (e.fileOffset >= _writeBufferAt)
                {
                    memcpy(dst, _writeBuffer.data() + (e.fileOffset - _writeBufferAt), e.length);
                    return;
                }
                FlushPack();
            }
        }
        else
        {
            f = _files[e.file - 1];
        }
        if (fseek(f, static_cast<long>(e.fileOffset), SEEK_SET) != 0 || fread(dst, 1, e.length, f) != e.length)
            Fail("cannot read sprite pixels");
        _stats.readBytes += e.length;
    }

    void Evict(const InRing& r)
    {
        if (r.index < _entries.size() && _entries[r.index].used && _entries[r.index].cachePos == r.pos)
            _entries[r.index].cachePos = kNotCached;
    }

    // Room for `length` bytes at the head; pushes out what is in the way.
    uint32_t RingAlloc(uint32_t length)
    {
        length = (length + 3u) & ~3u;
        if (_head + length > _ringSize)
        {
            // The oldest sprites are the ones between the head and the end.
            while (!_inRing.empty() && _inRing.front().pos >= _head)
            {
                Evict(_inRing.front());
                _inRing.pop_front();
            }
            _head = 0;
        }
        const uint32_t pos = _head;
        while (!_inRing.empty() && _inRing.front().pos >= pos && _inRing.front().pos < pos + length)
        {
            Evict(_inRing.front());
            _inRing.pop_front();
        }
        _head += length;
        return pos;
    }

    const uint8_t* Pixels(uint32_t index)
    {
        // The cache is made at the first read: while a park's file is
        // decoded, which is when memory is shortest, nothing is drawn.
        if (_ring == nullptr)
        {
            _ring = static_cast<uint8_t*>(RCT_STORE_ALLOC(_ringSize));
            if (_ring == nullptr)
                Fail("no memory for the cache");
        }
        Entry& e = _entries[index];
        if (e.length == 0)
            return _ring;
        if (e.cachePos == kBig)
        {
            for (auto& b : _bigs)
                if (b.index == index)
                    return b.data;
            Fail("lost a large sprite");
        }
        if (e.length > RCT_STORE_BIG_BYTES)
        {
            // Rare (a title logo): kept on the heap until it is released, at most 4 of them.
            if (_bigs.size() >= 4)
            {
                _entries[_bigs.front().index].cachePos = kNotCached;
                _stats.bigBytes -= _entries[_bigs.front().index].length;
                free(_bigs.front().data);
                _bigs.erase(_bigs.begin());
            }
            auto data = static_cast<uint8_t*>(RCT_STORE_ALLOC(e.length));
            if (data == nullptr)
                Fail("no memory for a large sprite");
            ReadPixels(e, data);
            _bigs.push_back({ index, data });
            e.cachePos = kBig;
            _stats.bigBytes += e.length;
            _stats.misses++;
            return data;
        }
        if (e.cachePos != kNotCached)
        {
            // Safe as it is, unless the head is about to run over it.
            const uint32_t ahead = e.cachePos >= _head ? e.cachePos - _head : e.cachePos + _ringSize - _head;
            if (ahead >= RCT_STORE_SAFE_BYTES)
            {
                _stats.hits++;
                return _ring + e.cachePos;
            }
            const uint32_t old = e.cachePos;
            const uint32_t length = e.length;
            const uint32_t pos = RingAlloc(length); // may mark this entry as not cached; its bytes are still there
            memmove(_ring + pos, _ring + old, length);
            _entries[index].cachePos = pos;
            _inRing.push_back({ index, pos });
            _stats.hits++;
            return _ring + pos;
        }
        const uint32_t pos = RingAlloc(e.length);
        ReadPixels(_entries[index], _ring + pos);
        _entries[index].cachePos = pos;
        _inRing.push_back({ index, pos });
        _stats.misses++;
        return _ring + pos;
    }
} // namespace

void rct_store_init(const char* packPath, size_t cacheBytes)
{
    std::lock_guard<std::recursive_mutex> guard(_lock);
    if (packPath != nullptr)
        snprintf(_packPath, sizeof(_packPath), "%s", packPath);
    if (cacheBytes != 0)
        _ringSize = static_cast<uint32_t>(cacheBytes);
    Ready();
}

void rct_store_adopt_file(const char* path, uint64_t dataStart, uint32_t dataSize, rct_g1_element* elements, uint32_t count)
{
    std::lock_guard<std::recursive_mutex> guard(_lock);
    Ready();
    FILE* f = fopen(path, "rb");
    if (f == nullptr)
        Fail("cannot open a sprite file again");
    setvbuf(f, nullptr, _IONBF, 0);
    _files.push_back(f);
    if (_files.size() > 100)
        Fail("too many sprite files");
    const uint8_t file = static_cast<uint8_t>(_files.size());

    // A sprite ends where the next one starts.
    std::vector<uint32_t> starts;
    starts.reserve(count + 1);
    for (uint32_t i = 0; i < count; i++)
        starts.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(elements[i].offset)));
    starts.push_back(dataSize);
    std::sort(starts.begin(), starts.end());
    starts.erase(std::unique(starts.begin(), starts.end()), starts.end());

    for (uint32_t i = 0; i < count; i++)
    {
        const auto start = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(elements[i].offset));
        uint32_t length = 0;
        if (start < dataSize)
        {
            auto next = std::upper_bound(starts.begin(), starts.end(), start);
            length = (next != starts.end() ? *next : dataSize) - start;
        }
        const uint32_t index = NewEntry();
        Entry& e = _entries[index];
        e.file = file;
        e.fileOffset = static_cast<uint32_t>(dataStart) + start;
        e.length = length;
        elements[i].offset = ToHandle(index);
        _stats.fileSprites++;
    }
    _stats.tableBytes = static_cast<uint32_t>(_entries.capacity() * sizeof(Entry));
}

uint8_t* rct_store_put(const uint8_t* data, size_t length)
{
    std::lock_guard<std::recursive_mutex> guard(_lock);
    Ready();
    if (length >= (1u << 24))
        Fail("a sprite of 16 MB or more");
    if (_packHandles == 0)
    {
        // Nothing points into the pack: start it again.
        _writeBuffer.clear();
        _packSize = 0;
    }
    const uint32_t index = NewEntry();
    Entry& e = _entries[index];
    e.file = kPack;
    e.fileOffset = static_cast<uint32_t>(_packSize);
    e.length = static_cast<uint32_t>(length);
    if (_writeBuffer.empty())
        _writeBufferAt = _packSize;
    if (_writeBuffer.size() + length > kWriteBuffer)
    {
        FlushPack();
        _writeBufferAt = _packSize;
    }
    if (length > kWriteBuffer)
    {
        if (fseek(_pack, static_cast<long>(_packSize), SEEK_SET) != 0 || fwrite(data, 1, length, _pack) != length)
            Fail("cannot write the pack file (card full?)");
        _writeBufferAt = _packSize + length;
    }
    else
    {
        _writeBuffer.insert(_writeBuffer.end(), data, data + length);
    }
    _packSize += length;
    if (_packSize > 0xFFFFFFFFull)
        Fail("the pack file is over 4 GB");
    _packHandles++;
    _stats.packBytes = _packSize;
    _stats.packWritten += length;
    _stats.tableBytes = static_cast<uint32_t>(_entries.capacity() * sizeof(Entry));
    return ToHandle(index);
}

void rct_store_release(uint8_t* offset)
{
    if (!rct_store_is_handle(offset))
    {
        delete[] offset;
        return;
    }
    std::lock_guard<std::recursive_mutex> guard(_lock);
    const uint32_t index = ToIndex(offset);
    if (index >= _entries.size() || !_entries[index].used)
        Fail("a handle released twice");
    Entry& e = _entries[index];
    if (e.cachePos == kBig)
    {
        for (size_t i = 0; i < _bigs.size(); i++)
            if (_bigs[i].index == index)
            {
                _stats.bigBytes -= e.length;
                free(_bigs[i].data);
                _bigs.erase(_bigs.begin() + i);
                break;
            }
    }
    if (e.file == kPack)
        _packHandles--;
    else
        _stats.fileSprites--;
    e.used = 0;
    e.cachePos = kNotCached;
    _free.push_back(index);
    _stats.handles--;
}

const uint8_t* rct_store_pixels(const uint8_t* offset)
{
    if (!rct_store_is_handle(offset))
        return offset;
    std::lock_guard<std::recursive_mutex> guard(_lock);
    const uint32_t index = ToIndex(offset);
    if (index >= _entries.size() || !_entries[index].used)
    {
        fprintf(stderr, "rct_store: handle %u of %u\n", static_cast<unsigned>(index + 1), static_cast<unsigned>(_entries.size()));
        Fail("a sprite handle that is not in use");
    }
    return Pixels(index);
}

const rct_g1_element* rct_store_resolve(const rct_g1_element* element)
{
    if (element == nullptr || !rct_store_is_handle(element->offset))
        return element;
    std::lock_guard<std::recursive_mutex> guard(_lock);
    rct_g1_element& out = _resolved[_resolvedNext++ % std::size(_resolved)];
    out = *element;
    out.offset = const_cast<uint8_t*>(rct_store_pixels(element->offset));
    return &out;
}

void rct_store_rest()
{
    std::lock_guard<std::recursive_mutex> guard(_lock);
    for (auto& r : _inRing)
        Evict(r);
    _inRing.clear();
    _inRing.shrink_to_fit();
    _head = 0;
    for (auto& b : _bigs)
    {
        _entries[b.index].cachePos = kNotCached;
        _stats.bigBytes -= _entries[b.index].length;
        free(b.data);
    }
    _bigs.clear();
    _resolvedNext = 0;
    free(_ring);
    _ring = nullptr;
}

void rct_store_get_stats(rct_store_stats* stats)
{
    std::lock_guard<std::recursive_mutex> guard(_lock);
    *stats = _stats;
}
