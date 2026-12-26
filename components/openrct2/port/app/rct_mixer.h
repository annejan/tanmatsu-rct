// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The mixer: what openrct2-ui/audio does with SDL on a PC, in plain C for the
// badge. It has no task of its own: rct_audio.c calls rct_mix_render() from
// the codec's task and rct_mix_feed() from a task that may wait for the card.
// tools/host/test-mixer.c runs the same file on a PC.
//
// The calls that the engine makes are in rct_host.h (rct_host_snd_*).
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The rate that the mixer works at: the rate of the game's own sounds.
#define RCT_MIX_RATE 22050

// data_dir: the folder with css1.dat and the css*.dat music of RollerCoaster
// Tycoon 2, or the .ogg files of RollerCoaster Tycoon Classic.
// cache_bytes: the most memory for effects that are not playing.
void rct_mix_init(const char* data_dir, size_t cache_bytes);
void rct_mix_close(void);

// `frames` stereo frames at RCT_MIX_RATE. Never waits for the card.
void rct_mix_render(int16_t* out, int frames);

// The reader's round: decodes the music files that play into their rings.
// Returns 1 when there was work.
int rct_mix_feed(void);
// The slow task's step: opens one music file or moves in one (1 to 2 s on the
// card), or loads one effect. A task of its own, so that the reader goes on.
int rct_mix_feed_slow(void);

typedef struct {
    unsigned effects_played;    // since the start
    unsigned effects_loaded;    // loads from the card since the start
    unsigned effects_late;      // effects that waited for their load
    unsigned cache_bytes;       // effects in memory now
    unsigned channels;          // in use now
    unsigned streams;           // music files open now
    unsigned streams_opened;    // since the start
    unsigned streams_reused;    // a file that was still open from the time before, since the start
    unsigned underruns;         // blocks in which a music file had no data, since the start
    unsigned lowest_fill;       // the lowest fill of a music ring in frames since the last call (0xffffffff: no music played)
    unsigned ring_frames;       // the size of a music ring
    unsigned refused;           // sounds that found no free channel or no place for a file, since the start
    unsigned refused_files;     // of those: a music file with no place
    int      peak;              // the highest sample since the last call, 0 to 32767
    unsigned clipped;           // samples that were cut off, since the start
    unsigned mix_us;            // time in rct_mix_render() since the last call
    unsigned feed_us;           // time in rct_mix_feed() with work, since the last call
    unsigned feed_longest_us;   // the longest step of the reader since the last call: one file opened, one effect loaded
    unsigned open_longest_us;   // the longest opening of a music file since the last call
    unsigned seek_longest_us;   // the longest move to another place in a music file since the last call
} rct_mix_stats_t;
void rct_mix_stats(rct_mix_stats_t* out);

// True while a music file that plays is short of data: the platform lets the
// task that calls rct_mix_feed() go before the game then.
bool rct_mix_hungry(void);

// Set by the platform: one line for the log.
extern void (*rct_mix_log)(const char* line);

#ifdef __cplusplus
}
#endif
