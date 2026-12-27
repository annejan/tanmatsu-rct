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
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unistd.h>
#include <unordered_map>
#include "../core/rct_pair.h"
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
    // The most bytes of list records that wait in memory for rct_store_sync().
    constexpr size_t kListPendingMost = 128 * 1024;
    constexpr uint32_t kRefsMax = 15;
    constexpr uint32_t kNoPixels = 0xFFFFFFFFu; // in a list record: a sprite without pixels
    constexpr uint32_t kListVersion = 1;
    constexpr size_t kListImage = 24; // bytes of one sprite in a list record

    struct Entry
    {
        uint32_t fileOffset; // in the file (pack: from its start)
        uint32_t length : 24;
        uint32_t file : 4; // kPack, or 1 + index in _files
        uint32_t used : 4; // how many hold the handle; 0: free; kRefsMax: for ever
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

#ifdef RCT_TANMATSU
    // On the badge two tasks draw, each on its own core (core/rct_pair.h).
    // A pthread mutex around every sprite was 12 % of the time of a picture
    // there, so this is a flag that the other core waits for. It is held for
    // a few instructions, or for one read from the card.
    struct SpinLock
    {
        std::atomic_flag flag = ATOMIC_FLAG_INIT;
        void lock()
        {
            while (flag.test_and_set(std::memory_order_acquire))
            {
            }
        }
        void unlock()
        {
            flag.clear(std::memory_order_release);
        }
    };
    using StoreLock = SpinLock;
#else
    // Not a recursive one: what would wait for ever on the badge waits for ever here too.
    using StoreLock = std::mutex;
#endif
    // What the store uses of a vector, over pieces of 8192 that never move:
    // a vector asks for its new size in one block beside the old one (1.9 MB
    // beside 1 MB for a park with 100,000 sprites), and keeps up to half of
    // it unused.
    template<typename T> class Pieces
    {
    public:
        static constexpr size_t kPiece = 8192;
        size_t size() const
        {
            return _size;
        }
        size_t capacity() const
        {
            return _pieces.size() * kPiece;
        }
        void reserve(size_t)
        {
        }
        void push_back(const T& value)
        {
            if (_size == capacity())
            {
                _pieces.push_back(std::make_unique<T[]>(kPiece));
            }
            _pieces[_size / kPiece][_size % kPiece] = value;
            _size++;
        }
        T& operator[](size_t index)
        {
            return _pieces[index / kPiece][index % kPiece];
        }

    private:
        std::vector<std::unique_ptr<T[]>> _pieces;
        size_t _size = 0;
    };

    StoreLock _lock;
    bool _ready;
    Pieces<Entry> _entries;
    std::vector<uint32_t> _free;
    std::vector<FILE*> _files;
    FILE* _pack;
    char _packPath[256];
    uint64_t _packSize;
    uint32_t _packHandles;
    std::vector<uint8_t> _writeBuffer;
    uint64_t _writeBufferAt;

    bool _small; // rct_store_small(): the next ring is the smallest one
    uint8_t* _ring;
    uint32_t _ringSize, _head;
    std::deque<InRing> _inRing;
    std::vector<Big> _bigs;

    // The list file: which sprites of which object file are in the pack
    // already, and small notes (a ride's measured vehicle sizes). Records
    // are only ever added. In RAM: where each record's sprites start.
    struct Listed
    {
        uint32_t at; // of the sprite records in the list file
        uint32_t count;
    };
    FILE* _list;
    char _listPath[256 + 8];
    uint32_t _listSize;
    std::unordered_map<std::string, Listed> _listed;
    std::unordered_map<std::string, std::string> _notes;
    std::vector<uint8_t> _listPending; // records not in the file yet
    std::vector<std::pair<std::string, Listed>> _listedPending;

    // One row for each of the two threads that draw.
    rct_g1_element _resolved[2][64];
    uint32_t _resolvedNext[2];

    // The last sprites that each thread took from the ring. One thread
    // cannot run over its own (RCT_STORE_SAFE_BYTES), but while it draws one
    // sprite the other thread may bring any number in: the head goes around
    // the other thread's last ones instead of over them.
    struct Pin
    {
        uint32_t pos, length;
    };
    Pin _pins[2][4];
    uint32_t _pinNext[2];
    uint32_t _pinSkips;
    int _self; // the thread that holds the lock: 0, or 1 for the second painter
    rct_store_stats _stats;

    void Fail(const char* what)
    {
#ifdef RCT_TANMATSU
        char line[96];
        snprintf(line, sizeof(line), "rct_store: %s", what);
        rct_host_log(line);
#endif
        fprintf(stderr, "rct_store: %s\n", what);
        abort();
    }

    uint32_t Get32(const uint8_t* p)
    {
        return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
    }
    void Put32(std::vector<uint8_t>& v, uint32_t x)
    {
        for (int i = 0; i < 4; i++)
            v.push_back(static_cast<uint8_t>(x >> (8 * i)));
    }

    // The pack and its list of an earlier run. A record is: type ('O' the
    // sprites of an object file, 'N' a note), key length, key, then for 'O'
    // the sprite count, the pack's size after them, and 24 bytes a sprite;
    // for 'N' a length and the bytes. False: start both files again.
    bool OpenKept()
    {
        if (getenv("RCT_STORE_FRESH") != nullptr)
            return false;
        FILE* list = fopen(_listPath, "rb+");
        if (list == nullptr)
            return false;
        FILE* pack = fopen(_packPath, "rb+");
        long packFile = 0;
        if (pack != nullptr && fseek(pack, 0, SEEK_END) == 0)
            packFile = ftell(pack);
        std::vector<uint8_t> all;
        uint8_t block[4096];
        size_t n;
        while ((n = fread(block, 1, sizeof(block), list)) > 0)
            all.insert(all.end(), block, block + n);
        bool ok = pack != nullptr && all.size() >= 8 && memcmp(all.data(), "RCTL", 4) == 0 && all[4] == kListVersion
            && all[5] == sizeof(void*);
        size_t pos = 8;
        uint32_t packEnd = 0;
        size_t good = pos;
        while (ok && pos + 2 <= all.size())
        {
            // A record that is cut off, or that names more pack than there is,
            // ends the list: what is before it stays.
            const uint8_t type = all[pos];
            const size_t keyLength = all[pos + 1];
            if (pos + 2 + keyLength + 4 > all.size())
                break;
            std::string key(reinterpret_cast<const char*>(&all[pos + 2]), keyLength);
            pos += 2 + keyLength;
            if (type == 'O')
            {
                if (pos + 8 > all.size())
                    break;
                const uint32_t count = Get32(&all[pos]);
                const uint32_t end = Get32(&all[pos + 4]);
                pos += 8;
                if (count > 0x00100000u || pos + static_cast<size_t>(count) * kListImage > all.size()
                    || end > static_cast<uint32_t>(packFile) || end < packEnd)
                    break;
                _listed[key] = { static_cast<uint32_t>(pos), count };
                packEnd = end;
                pos += static_cast<size_t>(count) * kListImage;
            }
            else if (type == 'N')
            {
                const uint32_t length = Get32(&all[pos]);
                pos += 4;
                if (length > 4096 || pos + length > all.size())
                    break;
                _notes[key].assign(reinterpret_cast<const char*>(&all[pos]), length);
                pos += length;
            }
            else
            {
                break;
            }
            good = pos;
        }
        if (!ok)
        {
            fclose(list);
            if (pack != nullptr)
                fclose(pack);
            return false;
        }
        _list = list;
        _listSize = static_cast<uint32_t>(good);
        _pack = pack;
        _packSize = packEnd;
        return true;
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
#ifndef RCT_TANMATSU
        // A test of the pins only: a ring so small that the head meets the
        // other thread's sprites all the time. Not safe for large sprites.
        if (const char* tiny = getenv("RCT_STORE_TEST_RING_KB"))
            _ringSize = static_cast<uint32_t>(atoi(tiny)) * 1024u;
#endif
        snprintf(_listPath, sizeof(_listPath), "%s.idx", _packPath);
        if (!OpenKept())
        {
            // No list, or a list that does not fit the pack: both start again.
            _listed.clear();
            _notes.clear();
            _pack = fopen(_packPath, "wb+");
            if (_pack == nullptr)
                Fail("cannot make the pack file");
            _list = fopen(_listPath, "wb+");
            if (_list == nullptr)
                Fail("cannot make the list of the pack file");
            uint8_t header[8] = { 'R', 'C', 'T', 'L', static_cast<uint8_t>(kListVersion), sizeof(void*), 0, 0 };
            if (fwrite(header, 1, sizeof(header), _list) != sizeof(header))
                Fail("cannot write the list of the pack file");
            _listSize = sizeof(header);
            _packSize = 0;
        }
        setvbuf(_pack, nullptr, _IONBF, 0);
        _stats.packBytes = _packSize;
        _stats.packKept = _packSize;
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
        for (int tries = 0; tries < 16; tries++)
        {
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
            // Not over a sprite that the other thread may still draw: the
            // head jumps past it. What lies before it there is given up.
            uint32_t past = 0;
#ifndef RCT_TANMATSU
            // The test's control: without the pins the fault must show.
            static const bool noPins = getenv("RCT_STORE_TEST_NO_PINS") != nullptr;
            if (noPins)
                break;
#endif
            for (const Pin& pin : _pins[_self ^ 1])
            {
                if (pin.length != 0 && _head < pin.pos + pin.length && pin.pos < _head + length)
                    past = std::max(past, (pin.pos + pin.length + 3u) & ~3u);
            }
            if (past == 0)
                break;
            while (!_inRing.empty() && _inRing.front().pos >= _head && _inRing.front().pos < past)
            {
                Evict(_inRing.front());
                _inRing.pop_front();
            }
            _head = past;
            _pinSkips++;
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

    const uint8_t* Pinned(uint32_t pos, uint32_t length)
    {
        _pins[_self][_pinNext[_self]++ % std::size(_pins[_self])] = { pos, length };
        return _ring + pos;
    }

    const uint8_t* Pixels(uint32_t index)
    {
        // The cache is made at the first read: while a park's file is
        // decoded, which is when memory is shortest, nothing is drawn.
        if (_ring == nullptr)
        {
            // A park that is opened from inside a game leaves the memory in
            // pieces: a smaller cache then, which is slower but draws the
            // same (the test with a ring of 64 KB).
            static uint32_t wanted;
            if (wanted == 0)
                wanted = _ringSize;
            // While a park's game state is imported (rct_store_small) only
            // a ride's vehicles are drawn to measure them and the palette is
            // read. 512 KB: a sprite of the largest size that the ring takes
            // (RCT_STORE_BIG_BYTES) cannot land on the palette that was
            // handed out just before it.
            const uint32_t first = _small ? std::min<uint32_t>(wanted, 512u * 1024u) : wanted;
            for (_ringSize = first;; _ringSize -= 256u * 1024u)
            {
                _ring = static_cast<uint8_t*>(RCT_STORE_ALLOC(_ringSize));
                if (_ring != nullptr || _ringSize < 768u * 1024u)
                    break;
            }
            if (_ring == nullptr)
                Fail("no memory for the cache");
            _stats.cacheBytes = _ringSize;
#ifdef RCT_TANMATSU
            if (_ringSize != first)
                rct_host_log("rct_store: a smaller sprite cache, the memory is in pieces");
#endif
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
                return Pinned(e.cachePos, e.length);
            }
            const uint32_t old = e.cachePos;
            const uint32_t length = e.length;
            const uint32_t pos = RingAlloc(length); // may mark this entry as not cached; its bytes are still there
            memmove(_ring + pos, _ring + old, length);
            _entries[index].cachePos = pos;
            _inRing.push_back({ index, pos });
            _stats.hits++;
            return Pinned(pos, length);
        }
        const uint32_t pos = RingAlloc(e.length);
        ReadPixels(_entries[index], _ring + pos);
        _entries[index].cachePos = pos;
        _inRing.push_back({ index, pos });
        _stats.misses++;
        return Pinned(pos, _entries[index].length);
    }
} // namespace

const char* rct_store_temp_path()
{
    static char path[sizeof(_packPath) + 8];
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    snprintf(path, sizeof(path), "%s.tmp", _packPath);
    return path;
}

void rct_store_init(const char* packPath, size_t cacheBytes)
{
    std::lock_guard<StoreLock> guard(_lock);
    if (packPath != nullptr)
        snprintf(_packPath, sizeof(_packPath), "%s", packPath);
    if (cacheBytes != 0)
        _ringSize = static_cast<uint32_t>(cacheBytes);
    Ready();
}

void rct_store_adopt_file(const char* path, uint64_t dataStart, uint32_t dataSize, rct_g1_element* elements, uint32_t count)
{
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    FILE* f = fopen(path, "rb");
    if (f == nullptr)
        Fail("cannot open a sprite file again");
    setvbuf(f, nullptr, _IONBF, 0);
    _files.push_back(f);
    if (_files.size() > 14)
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
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    if (length >= (1u << 24))
        Fail("a sprite of 16 MB or more");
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
    std::lock_guard<StoreLock> guard(_lock);
    const uint32_t index = ToIndex(offset);
    if (index >= _entries.size() || !_entries[index].used)
        Fail("a handle released twice");
    Entry& e = _entries[index];
    if (e.used == kRefsMax)
        return;
    if (e.used > 1)
    {
        e.used--;
        return;
    }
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

namespace
{
    const uint8_t* PixelsOf(const uint8_t* offset);
}

const uint8_t* rct_store_pixels(const uint8_t* offset)
{
    if (!rct_store_is_handle(offset))
        return offset;
    const int self = gRctTwoThreads ? RctPairSelf() : 0;
    std::lock_guard<StoreLock> guard(_lock);
    _self = self;
    return PixelsOf(offset);
}

namespace
{
const uint8_t* PixelsOf(const uint8_t* offset)
{
    const uint32_t index = ToIndex(offset);
    if (index >= _entries.size() || !_entries[index].used)
    {
        fprintf(stderr, "rct_store: handle %u of %u\n", static_cast<unsigned>(index + 1), static_cast<unsigned>(_entries.size()));
        Fail("a sprite handle that is not in use");
    }
    return Pixels(index);
}
} // namespace

const rct_g1_element* rct_store_resolve(const rct_g1_element* element)
{
    if (element == nullptr || !rct_store_is_handle(element->offset))
        return element;
    const int self = gRctTwoThreads ? RctPairSelf() : 0;
    std::lock_guard<StoreLock> guard(_lock);
    _self = self;
    rct_g1_element& out = _resolved[self][_resolvedNext[self]++ % std::size(_resolved[self])];
    out = *element;
    out.offset = const_cast<uint8_t*>(PixelsOf(element->offset));
    return &out;
}

uint8_t* rct_store_retain(uint8_t* offset)
{
    if (!rct_store_is_handle(offset))
        Fail("a real pointer cannot be held twice");
    std::lock_guard<StoreLock> guard(_lock);
    const uint32_t index = ToIndex(offset);
    if (index >= _entries.size() || !_entries[index].used)
        Fail("a sprite handle that is not in use");
    if (_entries[index].used < kRefsMax)
        _entries[index].used++;
    return offset;
}

uint32_t rct_store_length(const uint8_t* offset)
{
    std::lock_guard<StoreLock> guard(_lock);
    const uint32_t index = ToIndex(offset);
    if (index >= _entries.size() || !_entries[index].used)
        Fail("a sprite handle that is not in use");
    return _entries[index].length;
}

bool rct_store_list_find(const char* key, std::vector<rct_g1_element>& images)
{
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    auto it = _listed.find(key);
    if (it == _listed.end())
        return false;
    const Listed listed = it->second;
    std::vector<uint8_t> raw(static_cast<size_t>(listed.count) * kListImage);
    if (!raw.empty()
        && (fseek(_list, static_cast<long>(listed.at), SEEK_SET) != 0 || fread(raw.data(), 1, raw.size(), _list) != raw.size()))
        Fail("cannot read the list of the pack file");
    images.clear();
    images.resize(listed.count);
    for (uint32_t i = 0; i < listed.count; i++)
    {
        const uint8_t* r = &raw[static_cast<size_t>(i) * kListImage];
        rct_g1_element& g1 = images[i];
        g1.width = static_cast<int16_t>(r[0] | (r[1] << 8));
        g1.height = static_cast<int16_t>(r[2] | (r[3] << 8));
        g1.x_offset = static_cast<int16_t>(r[4] | (r[5] << 8));
        g1.y_offset = static_cast<int16_t>(r[6] | (r[7] << 8));
        g1.flags = static_cast<uint16_t>(r[8] | (r[9] << 8));
        g1.zoomed_offset = static_cast<int32_t>(Get32(r + 12));
        const uint32_t at = Get32(r + 16);
        const uint32_t length = Get32(r + 20);
        g1.offset = nullptr;
        if (at != kNoPixels)
        {
            const uint32_t index = NewEntry();
            Entry& e = _entries[index];
            e.file = kPack;
            e.fileOffset = at;
            e.length = length;
            _packHandles++;
            g1.offset = ToHandle(index);
        }
    }
    _stats.listHits++;
    _stats.tableBytes = static_cast<uint32_t>(_entries.capacity() * sizeof(Entry));
    return true;
}

static void SyncLocked();

void rct_store_list_add(const char* key, const rct_g1_element* images, uint32_t count)
{
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    const size_t keyLength = strlen(key);
    if (keyLength == 0 || keyLength > 255 || _listed.count(key) != 0)
        return;
    for (auto& p : _listedPending)
        if (p.first == key)
            return;
    // Only when every sprite is in the pack file.
    for (uint32_t i = 0; i < count; i++)
    {
        if (images[i].offset == nullptr)
            continue;
        if (!rct_store_is_handle(images[i].offset))
            return;
        const uint32_t index = ToIndex(images[i].offset);
        if (index >= _entries.size() || !_entries[index].used || _entries[index].file != kPack)
            return;
    }
    std::vector<uint8_t>& v = _listPending;
    v.push_back('O');
    v.push_back(static_cast<uint8_t>(keyLength));
    v.insert(v.end(), key, key + keyLength);
    Put32(v, count);
    Put32(v, static_cast<uint32_t>(_packSize));
    const uint32_t at = _listSize + static_cast<uint32_t>(v.size());
    for (uint32_t i = 0; i < count; i++)
    {
        const rct_g1_element& g1 = images[i];
        const uint16_t meta[6] = { static_cast<uint16_t>(g1.width),    static_cast<uint16_t>(g1.height),
                                   static_cast<uint16_t>(g1.x_offset), static_cast<uint16_t>(g1.y_offset),
                                   g1.flags,                           0 };
        for (uint16_t m : meta)
        {
            v.push_back(static_cast<uint8_t>(m));
            v.push_back(static_cast<uint8_t>(m >> 8));
        }
        Put32(v, static_cast<uint32_t>(g1.zoomed_offset));
        if (g1.offset == nullptr)
        {
            Put32(v, kNoPixels);
            Put32(v, 0);
        }
        else
        {
            const Entry& e = _entries[ToIndex(g1.offset)];
            Put32(v, e.fileOffset);
            Put32(v, e.length);
        }
    }
    _listedPending.push_back({ key, { at, count } });
    _stats.listAdds++;
    // Not without end: a caller that lists thousands of objects before its
    // rct_store_sync() had 6.5 MB here on the badge.
    if (_listPending.size() >= kListPendingMost)
        SyncLocked();
}

bool rct_store_note_get(const char* key, void* data, size_t length)
{
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    auto it = _notes.find(key);
    if (it == _notes.end() || it->second.size() != length)
        return false;
    memcpy(data, it->second.data(), length);
    return true;
}

void rct_store_note_put(const char* key, const void* data, size_t length)
{
    std::lock_guard<StoreLock> guard(_lock);
    Ready();
    const size_t keyLength = strlen(key);
    if (keyLength == 0 || keyLength > 255 || length > 4096)
        return;
    _notes[key].assign(static_cast<const char*>(data), length);
    std::vector<uint8_t>& v = _listPending;
    v.push_back('N');
    v.push_back(static_cast<uint8_t>(keyLength));
    v.insert(v.end(), key, key + keyLength);
    Put32(v, static_cast<uint32_t>(length));
    v.insert(v.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + length);
}

static void SyncLocked()
{
    if (!_ready || _listPending.empty())
        return;
    // The pack first: a list record may never name sprites that are not on the card.
    FlushPack();
    if (fflush(_pack) != 0 || fsync(fileno(_pack)) != 0)
        Fail("cannot write the pack file (card full?)");
    if (fseek(_list, static_cast<long>(_listSize), SEEK_SET) != 0
        || fwrite(_listPending.data(), 1, _listPending.size(), _list) != _listPending.size() || fflush(_list) != 0
        || fsync(fileno(_list)) != 0)
        Fail("cannot write the list of the pack file (card full?)");
    _listSize += static_cast<uint32_t>(_listPending.size());
    _listPending.clear();
    _listPending.shrink_to_fit();
    for (auto& p : _listedPending)
        _listed[p.first] = p.second;
    _listedPending.clear();
    _stats.packKept = _packSize;
}

void rct_store_sync()
{
    std::lock_guard<StoreLock> guard(_lock);
    SyncLocked();
}

void rct_store_rest()
{
    std::lock_guard<StoreLock> guard(_lock);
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
    _resolvedNext[0] = _resolvedNext[1] = 0;
    memset(_pins, 0, sizeof(_pins));
    free(_ring);
    _ring = nullptr;
}

void rct_store_small(bool small)
{
    rct_store_rest();
    std::lock_guard<StoreLock> guard(_lock);
    _small = small;
}

// Times the head went around a sprite of the other thread.
uint32_t rct_store_pin_skips()
{
    return _pinSkips;
}

void rct_store_get_stats(rct_store_stats* stats)
{
    std::lock_guard<StoreLock> guard(_lock);
    *stats = _stats;
}
