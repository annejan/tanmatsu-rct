// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// Sprite store: the pixels of every sprite stay on the card, and a small cache
// in RAM holds the ones that were drawn last. OpenRCT2 keeps all sprite pixels
// in RAM (g1.dat 16.5 MB, the sprites of the loaded objects 23 MB and more),
// which the badge does not have.
//
// A stored sprite's rct_g1_element::offset is not a pointer but a handle, a
// small number. gfx_get_g1_element() hands every element to rct_store_resolve(),
// which returns a copy whose offset points at the pixels in the cache.
//
// How long a resolved pointer lives: until RCT_STORE_SAFE_BYTES more sprite
// bytes were brought into the cache, and until 64 more elements were resolved.
// The engine uses a sprite at once (one draw call takes up to three), so that
// is enough; nothing may keep such a pointer.
//
// Two threads may draw (core/rct_pair.h): each has its own 64 elements, and a
// flag guards the cache. The bytes are counted for both threads together.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

struct rct_g1_element;

// Sprites larger than this are kept on the heap while they are in use.
#define RCT_STORE_BIG_BYTES (192 * 1024)
#define RCT_STORE_SAFE_BYTES (4 * RCT_STORE_BIG_BYTES)

struct rct_store_stats
{
    uint32_t handles;      // live handles
    uint32_t fileSprites;  // of them, sprites of g1.dat and g2.dat
    uint64_t packBytes;    // size of the pack file now
    uint64_t packWritten;  // bytes written to the pack since the start
    uint32_t cacheBytes;   // size of the cache
    uint32_t hits, misses; // resolves
    uint64_t readBytes;    // bytes read from the card into the cache
    uint32_t bigBytes;     // bytes of large sprites on the heap now
    uint32_t tableBytes;   // RAM of the handle table
    uint64_t packKept;     // bytes of the pack that the list file names
    uint32_t listHits;     // object files whose sprites were in the pack already
    uint32_t listAdds;     // object files whose sprites were added to the list
};

// Optional: the pack file and the cache size. Without it the first use takes
// $RCT_STORE_PACK or RCT_STORE_PACK_DEFAULT, and $RCT_STORE_CACHE_KB or 4096.
void rct_store_init(const char* packPath, size_t cacheBytes);

inline bool rct_store_is_handle(const uint8_t* offset)
{
    // No program has data below 4 MB: not the badge (RAM from 0x40000000), not a PC (ELF from 0x400000).
    return offset != nullptr && reinterpret_cast<uintptr_t>(offset) < 0x00400000u;
}

// Take over the pixel data of a g1 file that stays on the card: `count`
// elements whose offsets are positions in the data area, which starts at
// `dataStart` in the file and has `dataSize` bytes. The offsets become handles.
void rct_store_adopt_file(const char* path, uint64_t dataStart, uint32_t dataSize, rct_g1_element* elements, uint32_t count);

// A file name beside the pack for a file that lives for one call: a large
// object is decoded to it and read from there in pieces.
const char* rct_store_temp_path();

// Copy `length` bytes of sprite pixels to the pack file; returns the handle.
uint8_t* rct_store_put(const uint8_t* data, size_t length);
// Give a handle of rct_store_put() back. A real pointer is deleted with delete[].
void rct_store_release(uint8_t* offset);

// One more holder of a handle: rct_store_release() once more. Returns the handle.
uint8_t* rct_store_retain(uint8_t* offset);
// The bytes of a handle's pixels.
uint32_t rct_store_length(const uint8_t* offset);

// The pack file stays on the card, with a list file beside it (<pack>.idx):
// the sprites of an object file are decoded and written once.
// rct_store_list_add() notes that the `count` sprites of the object file
// `key` are in the pack; rct_store_list_find() in a later run gives them back
// as handles, each to be released. Notes are a few bytes under a key (the
// measured sizes of a ride's vehicles). Nothing of this is on the card before
// rct_store_sync(). Delete both files when the game's files change.
bool rct_store_list_find(const char* key, std::vector<rct_g1_element>& images);
void rct_store_list_add(const char* key, const rct_g1_element* images, uint32_t count);
bool rct_store_note_get(const char* key, void* data, size_t length);
void rct_store_note_put(const char* key, const void* data, size_t length);
void rct_store_sync();

// A sprite's element as the engine's tables hold it: its offset may be a
// handle. For code that reads sizes only, or that passes the sprite on.
// (In drawing/Drawing.Sprite.cpp; gfx_get_g1_element() is this, resolved.)
const rct_g1_element* gfx_get_g1_element_stored(int32_t image_id);

// The element with its pixels in RAM. Returns `element` itself when its offset
// is a real pointer (or null).
const rct_g1_element* rct_store_resolve(const rct_g1_element* element);
// The pixels of a handle, in RAM. Same lifetime as a resolved element.
const uint8_t* rct_store_pixels(const uint8_t* offset);

// Gives the cache's memory back; the next sprite that is drawn makes it
// again. For the moments when memory is shortest: a park that loads.
void rct_store_rest();
// As rct_store_rest(), and with `small` the cache that the next sprite makes
// is the smallest one. For the import of a park's game state, which reads
// only the palette while the park's 4.6 MB are in memory: call it again
// with false when that is over.
void rct_store_small(bool small);

void rct_store_get_stats(rct_store_stats* stats);
