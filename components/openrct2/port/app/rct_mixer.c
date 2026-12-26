// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The mixer (rct_mixer.h). Three kinds of work, on three tasks:
//
// - The game's task asks for sounds (rct_host_snd_*). It never waits for the
//   card: an effect that is not in memory and a music file that is not open
//   start silent and begin when the feeder has them.
// - The codec's task mixes (rct_mix_render): effects from memory, music from
//   a ring of decoded frames for each open file.
// - The feeder (rct_mix_feed) reads the card: it loads effects, opens music
//   files and keeps their rings full.
//
// The volume, pan and rate of a channel work as in upstream's
// openrct2-ui/audio/AudioMixer.cpp: a change of volume is spread over one
// block, a new channel starts from silence, a stopped one fades in one block.
//
// The sound files are the player's own and are read as untrusted data: every
// size from a file is checked before it is used.

#include "rct_mixer.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "rct_host.h"

#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_PUSHDATA_API
#include "../../stb/stb_vorbis.c"

// From the platform (rct_audio.c on the badge): one lock for the tables.
void rct_mix_lock(void);
void rct_mix_unlock(void);

void (*rct_mix_log)(const char* line);

#define CHANNELS    48
#define STREAMS     6
#define EFFECTS     63
#define RING_FRAMES 16384  // 0.74 s at 22050 Hz; a power of two
#define RING_MASK   (RING_FRAMES - 1)
#define CHUNK       1024   // frames that the feeder decodes at a time
#define FEED_MOST   4096   // frames for one file in one round, so that every file gets its turn
#define PRIME       8192   // frames that a file has in its ring before its first one is played
#define BLOCK_MOST  1024
#define EFFECT_MOST (4u * 1024 * 1024)  // bytes of one effect; the largest of the game is 0.9 MB
#define IO_BUFFER   4096

enum { CH_FREE, CH_PENDING, CH_PLAY, CH_DONE };
enum { KIND_EFFECT, KIND_STREAM };
enum { FX_NONE, FX_WANTED, FX_READY, FX_FAILED };

typedef struct {
    uint8_t  state, kind, group, delete_on_done, stopping;
    int      loop;
    uint16_t gen;
    int16_t  source;        // the effect's number, or the place in streams[]
    int      volume;        // 0 to 128
    int      pan_l, pan_r;  // 32768 is full
    uint32_t rate;          // 65536 is the sound's own speed
    int      old_l, old_r;  // the gains at the end of the block before
    uint32_t pos, frac;     // effects: the frame and the part of a frame
} channel_t;

typedef struct {
    int16_t* pcm;
    uint32_t frames, rate, bytes, stamp;
    uint16_t users;
    uint8_t  channels, state;
} effect_t;

typedef struct {
    // Written by the game's task, under the lock.
    uint8_t  used, closing;
    uint8_t  parked;  // open and not played: kept for the next time this file is asked for
    uint32_t park_stamp;
    int      loop;
    char     path[192];
    uint32_t seek_epoch;
    uint64_t seek_offset;
    // Written by the feeder.
    uint8_t     opened, failed, eof, started, primed;
    uint8_t     busy;  // one of the two reading tasks works on it; the other one leaves it
    uint32_t    fed_epoch;
    FILE*       file;
    char*       io_buffer;
    stb_vorbis* vorbis;
    uint32_t    wav_data, wav_at;  // the place of the sound data in the file, and the next frame to read
    uint8_t     wav_align, wav_bits, wav_channels;
    uint32_t    rate, total_frames, bytes_per_frame;
    uint32_t    base;  // the file's frame at ring place 0
    // The ring: the feeder writes at wr, the mixer reads at rd.
    int16_t*          ring;
    volatile uint32_t wr, rd;
    uint32_t          frac;
} stream_t;

// A music file that plays has less than a third of its ring: the reader is
// behind. Over when every file has half a ring again.
static bool          any_low, all_high;
static volatile bool hungry;
// The game asked for a music file and every place was taken, with one or
// more only waiting for the reader to close them: the reader must hurry.
static volatile bool place_wanted;

bool rct_mix_hungry(void) {
    return hungry || place_wanted;
}

static channel_t channels[CHANNELS];
static effect_t  effects[EFFECTS];
static stream_t  streams[STREAMS];
static char      data_dir[128];
static bool      ready, have_css1;
static size_t    cache_budget, cache_total;
static uint32_t  clock_stamp;
static uint16_t  next_gen;
static int       gain_effects = 32768, gain_music = 32768;
static uint32_t  missing[64];
static unsigned  missing_count;
static rct_mix_stats_t stats;
static int32_t   acc[BLOCK_MOST * 2];

// The files of RollerCoaster Tycoon Classic, in the order of css1.dat. From
// the object rct2.audio.base.rctc of OpenRCT2's objects package.
static const char* const classic_names[EFFECTS] = {
    "CLIMB4", "TRACKS1", "TRACKS3", "COASTER4", "BCLICK2", "BRELESE1", "BUILDLAN", "COASTER2", "COASTER3", "COASTER5",
    "COASTER7", "COASTER8", "TRACKS2", "BUY1", "EXPLOS1", "SPLOSH1", "BSPLASH2", "SSPLASH1", "STEAMWH6",
    "train+steamwhistle", "coaster_splash1", "kart4", "Rocket_launch1", "Rocket_launch2", "Vomit1", "Vomit2", "Vomit3",
    "Vomit4", "Rain4_stereo", "Thunder1", "Thunder2", "Train_tracks", "Water_river", "Balloonpop2", "Metal_Hammer3",
    "Screams1", "toilet3", "BCLICK3", "duck2", "warning1", "window1", "Laugh6", "Laugh8", "Laugh17", "Applause",
    "Horror_effect3", "Scream_3", "Scream_2", "airbrakes4", "airbrakes3", "error_1", "airbrakes2a",
    "Dragon_Fyre_lift_hill_(Arrow_steel)", "Comet_lift_hill_(woodie)_2", "Zachs_Zoomer_running_(woodie)_2",
    "Arrow_wild_mouse_lift_hill_2", "Raging_Bull_lift_hill_(B&M_steel)_2", "Chang_running_roar_2", "Scream_1a",
    "bell5_streetcar_double_2", "doorcreak6", "doorcreak6r", "portcullis1",
};

static void say(const char* format, const char* a, const char* b) {
    if (rct_mix_log != NULL) {
        char line[320];
        snprintf(line, sizeof(line), format, a, b);
        rct_mix_log(line);
    }
}

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t hash_of(const char* text) {
    uint32_t h = 2166136261u;
    for (; *text != 0; text++) {
        h = (h ^ (uint8_t)(*text | 0x20)) * 16777619u;
    }
    return h | 1;
}

// ---------------------------------------------------------------- the files

// Opens `path`; when there is no such file and the name ends in ".dat", the
// file with ".ogg" there (RollerCoaster Tycoon Classic).
static FILE* open_sound(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f != NULL) {
        return f;
    }
    const size_t n = strlen(path);
    char         other[200];
    if (n < 5 || n >= sizeof(other) || strcasecmp(path + n - 4, ".dat") != 0) {
        return NULL;
    }
    memcpy(other, path, n + 1);
    memcpy(other + n - 4, ".ogg", 4);
    return fopen(other, "rb");
}

typedef struct {
    uint32_t data, bytes, rate;
    uint8_t  align, bits, channels;
} wav_t;

// The "fmt " and "data" parts of a RIFF file whose first 4 bytes were read.
static bool wav_head(FILE* f, wav_t* w) {
    uint8_t b[24];
    memset(w, 0, sizeof(*w));
    if (fseek(f, 0, SEEK_END) != 0) {
        return false;
    }
    const long size = ftell(f);
    long       at   = 12;
    bool       fmt  = false;
    while (at + 8 <= size) {
        if (fseek(f, at, SEEK_SET) != 0 || fread(b, 1, 8, f) != 8) {
            return false;
        }
        const uint32_t length = rd32(b + 4);
        if (memcmp(b, "fmt ", 4) == 0) {
            if (length < 16 || fread(b, 1, 16, f) != 16) {
                return false;
            }
            const unsigned tag = b[0] | b[1] << 8;
            w->channels        = b[2];
            w->rate            = rd32(b + 4);
            w->bits            = b[14];
            if (tag != 1 || b[3] != 0 || (w->channels != 1 && w->channels != 2) || (w->bits != 8 && w->bits != 16)
                || w->rate < 4000 || w->rate > 96000) {
                return false;
            }
            w->align = (uint8_t)(w->channels * (w->bits / 8));
            fmt      = true;
        } else if (memcmp(b, "data", 4) == 0) {
            if (!fmt) {
                return false;
            }
            w->data  = (uint32_t)at + 8;
            w->bytes = length;
            if ((long)w->bytes > size - (long)w->data) {
                w->bytes = (uint32_t)(size - (long)w->data);
            }
            w->bytes -= w->bytes % w->align;
            return w->bytes > 0;
        }
        if (length > 0x7fffff00u) {
            return false;
        }
        at += 8 + (long)length + (long)(length & 1);
    }
    return false;
}

// The number of frames of an Ogg Vorbis file: the place of its last page.
static uint64_t ogg_frames(FILE* f) {
    if (fseek(f, 0, SEEK_END) != 0) {
        return 0;
    }
    const long size = ftell(f);
    for (long tail = 8192; tail <= 131072; tail *= 4) {
        const long take = size < tail ? size : tail;
        uint8_t*   b    = malloc((size_t)take);
        if (b == NULL) {
            return 0;
        }
        uint64_t frames = 0;
        if (fseek(f, size - take, SEEK_SET) == 0 && fread(b, 1, (size_t)take, f) == (size_t)take) {
            for (long i = take - 27; i >= 0; i--) {
                if (memcmp(b + i, "OggS", 4) == 0 && b[i + 4] == 0) {
                    frames = (uint64_t)rd32(b + i + 6) | (uint64_t)rd32(b + i + 10) << 32;
                    break;
                }
            }
        }
        free(b);
        if (frames != 0 && frames < 0x40000000u) {
            return frames;
        }
        if (take == size) {
            break;
        }
    }
    return 0;
}

uint64_t rct_host_snd_length(const char* path) {
    FILE* f = open_sound(path);
    if (f == NULL) {
        return 0;
    }
    uint8_t  magic[4] = {0};
    uint64_t length   = 0;
    if (fread(magic, 1, 4, f) == 4) {
        wav_t w;
        if (memcmp(magic, "RIFF", 4) == 0 && wav_head(f, &w)) {
            length = w.bytes;
        } else if (memcmp(magic, "OggS", 4) == 0) {
            length = ogg_frames(f) * 2;
        }
    }
    fclose(f);
    return length;
}

// ---------------------------------------------------------------- the channels

static channel_t* channel_of(uint32_t handle) {
    const unsigned place = (handle & 0xff) - 1;
    if (handle == 0 || place >= CHANNELS || channels[place].gen != (uint16_t)(handle >> 8) || channels[place].state == CH_FREE) {
        return NULL;
    }
    return &channels[place];
}

static uint32_t handle_of(const channel_t* c) {
    return (uint32_t)c->gen << 8 | (uint32_t)(c - channels + 1);
}

static channel_t* channel_new(void) {
    for (int i = 0; i < CHANNELS; i++) {
        channel_t* c = &channels[i];
        if (c->state == CH_FREE) {
            memset(c, 0, sizeof(*c));
            if (++next_gen == 0) {
                next_gen = 1;
            }
            c->gen    = next_gen;
            c->volume = 128;
            c->pan_l = c->pan_r = 32768;
            c->rate             = 65536;
            return c;
        }
    }
    stats.refused++;
    return NULL;
}

// A music file that is stopped stays open for a while. The set-up of a
// Vorbis decoder is the costly part (0.2 s of work, seconds of waiting
// below the painters), and the game stops and starts a ride's music each
// time the ride leaves and enters the view. PARKED_MOST of them are kept.
#define PARKED_MOST 2

static void stream_park(stream_t* s) {
    if (!s->opened || s->failed) {
        s->closing = 1;
        return;
    }
    stream_t* oldest = NULL;
    int       parked = 0;
    for (int i = 0; i < STREAMS; i++) {
        stream_t* o = &streams[i];
        if (o->used && o->parked && !o->closing) {
            parked++;
            if (oldest == NULL || o->park_stamp < oldest->park_stamp) {
                oldest = o;
            }
        }
    }
    if (parked >= PARKED_MOST) {
        oldest->parked  = 0;
        oldest->closing = 1;
    }
    s->parked     = 1;
    s->park_stamp = ++clock_stamp;
}

static void channel_free(channel_t* c) {
    if (c->kind == KIND_EFFECT) {
        if (effects[c->source].users > 0) {
            effects[c->source].users--;
        }
    } else {
        stream_park(&streams[c->source]);
    }
    c->state = CH_FREE;
}

uint32_t rct_host_snd_effect(int id, int loop, int delete_when_done) {
    if (!ready || id < 0 || id >= EFFECTS) {
        return 0;
    }
    uint32_t handle = 0;
    rct_mix_lock();
    effect_t* e = &effects[id];
    if (e->state != FX_FAILED) {
        channel_t* c = channel_new();
        if (c != NULL) {
            c->kind           = KIND_EFFECT;
            c->source         = (int16_t)id;
            c->loop           = loop;
            c->delete_on_done = delete_when_done != 0;
            e->users++;
            e->stamp = ++clock_stamp;
            if (e->state == FX_READY) {
                c->state = CH_PLAY;
            } else {
                c->state = CH_PENDING;
                e->state = FX_WANTED;
                stats.effects_late++;
            }
            stats.effects_played++;
            handle = handle_of(c);
        }
    }
    rct_mix_unlock();
    return handle;
}

int rct_host_snd_missing(void) {
    return (int)missing_count;
}

uint32_t rct_host_snd_file(const char* path, int loop) {
    if (!ready || path == NULL || strlen(path) >= sizeof(streams[0].path)) {
        return 0;
    }
    const uint32_t hash   = hash_of(path);
    uint32_t       handle = 0;
    rct_mix_lock();
    bool known_missing = false;
    for (unsigned i = 0; i < missing_count; i++) {
        known_missing = known_missing || missing[i] == hash;
    }
    stream_t* s = NULL;
    // The same file, still open from the last time.
    for (int i = 0; i < STREAMS && !known_missing; i++) {
        stream_t* o = &streams[i];
        if (o->used && o->parked && !o->closing && strcmp(o->path, path) == 0) {
            channel_t* c = channel_new();
            if (c != NULL) {
                o->parked      = 0;
                o->loop        = loop;
                o->seek_offset = 0;
                o->seek_epoch++;  // the reader empties the ring and starts at the file's begin
                c->kind   = KIND_STREAM;
                c->source = (int16_t)i;
                c->loop   = loop;
                c->group  = 1;
                c->state  = CH_PLAY;
                handle    = handle_of(c);
                stats.streams_reused++;
            }
            rct_mix_unlock();
            return handle;
        }
    }
    for (int i = 0; i < STREAMS && !known_missing; i++) {
        if (!streams[i].used) {
            s = &streams[i];
            break;
        }
    }
    if (s == NULL && !known_missing) {
        // No place: one that only waits gives its place, for the game's next try.
        stream_t* oldest = NULL;
        for (int i = 0; i < STREAMS; i++) {
            stream_t* o = &streams[i];
            if (o->used && o->parked && !o->closing && (oldest == NULL || o->park_stamp < oldest->park_stamp)) {
                oldest = o;
            }
        }
        if (oldest != NULL) {
            oldest->parked  = 0;
            oldest->closing = 1;
        }
        for (int i = 0; i < STREAMS; i++) {
            place_wanted = place_wanted || (streams[i].used && streams[i].closing);
        }
        stats.refused++;
        stats.refused_files++;
    }
    channel_t* c = s != NULL ? channel_new() : NULL;
    if (c != NULL) {
        memset(s, 0, sizeof(*s));
        s->used = 1;
        s->loop = loop;
        strcpy(s->path, path);
        s->bytes_per_frame = 2;
        c->kind            = KIND_STREAM;
        c->source          = (int16_t)(s - streams);
        c->loop            = loop;
        c->group           = 1;
        c->state           = CH_PLAY;
        handle             = handle_of(c);
        stats.streams_opened++;
    }
    rct_mix_unlock();
    return handle;
}

void rct_host_snd_stop(uint32_t handle) {
    rct_mix_lock();
    channel_t* c = channel_of(handle);
    if (c != NULL) {
        if (c->state == CH_PLAY && (c->old_l != 0 || c->old_r != 0)) {
            c->stopping = 1;  // the mixer fades it out in one block
        } else {
            channel_free(c);
        }
    }
    rct_mix_unlock();
}

void rct_host_snd_volume(uint32_t handle, int volume) {
    rct_mix_lock();
    channel_t* c = channel_of(handle);
    if (c != NULL) {
        c->volume = volume < 0 ? 0 : volume > 128 ? 128 : volume;
    }
    rct_mix_unlock();
}

void rct_host_snd_pan(uint32_t handle, int left, int right) {
    rct_mix_lock();
    channel_t* c = channel_of(handle);
    if (c != NULL) {
        c->pan_l = left < 0 ? 0 : left > 32768 ? 32768 : left;
        c->pan_r = right < 0 ? 0 : right > 32768 ? 32768 : right;
    }
    rct_mix_unlock();
}

void rct_host_snd_rate(uint32_t handle, uint32_t rate) {
    rct_mix_lock();
    channel_t* c = channel_of(handle);
    if (c != NULL) {
        c->rate = rate < 66 ? 66 : rate > 8 * 65536 ? 8 * 65536 : rate;
    }
    rct_mix_unlock();
}

void rct_host_snd_group(uint32_t handle, int group) {
    rct_mix_lock();
    channel_t* c = channel_of(handle);
    if (c != NULL) {
        c->group = (uint8_t)group;
    }
    rct_mix_unlock();
}

int rct_host_snd_playing(uint32_t handle) {
    rct_mix_lock();
    const channel_t* c       = channel_of(handle);
    const int        playing = c != NULL && c->state != CH_DONE;
    rct_mix_unlock();
    return playing;
}

uint64_t rct_host_snd_offset(uint32_t handle) {
    uint64_t offset = 0;
    rct_mix_lock();
    const channel_t* c = channel_of(handle);
    if (c != NULL && c->kind == KIND_STREAM) {
        const stream_t* s = &streams[c->source];
        if (!s->opened || s->fed_epoch != s->seek_epoch) {
            offset = s->seek_offset;
        } else {
            uint64_t frame = (uint64_t)s->base + s->rd;
            if (s->total_frames != 0 && frame >= s->total_frames) {
                frame = s->loop != 0 ? frame % s->total_frames : s->total_frames;
            }
            offset = frame * s->bytes_per_frame;
        }
    } else if (c != NULL) {
        offset = (uint64_t)c->pos * 2 * (effects[c->source].channels != 0 ? effects[c->source].channels : 1);
    }
    rct_mix_unlock();
    return offset;
}

int rct_host_snd_seek(uint32_t handle, uint64_t offset) {
    int done = 0;
    rct_mix_lock();
    channel_t* c = channel_of(handle);
    if (c != NULL && c->kind == KIND_STREAM) {
        stream_t* s = &streams[c->source];
        if (!s->opened || s->total_frames == 0 || offset / s->bytes_per_frame < s->total_frames) {
            s->seek_offset = offset;
            s->seek_epoch++;
            done = 1;
        }
    } else if (c != NULL) {
        const effect_t* e     = &effects[c->source];
        const uint64_t  frame = offset / (2 * (e->channels != 0 ? e->channels : 1));
        if (e->state == FX_READY && frame < e->frames) {
            c->pos  = (uint32_t)frame;
            c->frac = 0;
            done    = 1;
        }
    }
    rct_mix_unlock();
    return done;
}

void rct_host_snd_gains(int effects_gain, int music_gain) {
    gain_effects = effects_gain < 0 ? 0 : effects_gain > 32768 ? 32768 : effects_gain;
    gain_music   = music_gain < 0 ? 0 : music_gain > 32768 ? 32768 : music_gain;
}

// ---------------------------------------------------------------- the mixing

// Mixes an effect; false when it came to its end.
static bool mix_effect(channel_t* c, const effect_t* e, int frames, int l0, int r0, int l1, int r1) {
    const uint32_t step   = (uint32_t)((uint64_t)c->rate * e->rate / RCT_MIX_RATE);
    const int16_t* pcm    = e->pcm;
    const uint32_t n      = e->frames;
    const bool     stereo = e->channels == 2;
    int32_t        gl = l0 * 4096, gr = r0 * 4096;
    const int32_t  dl = (l1 - l0) * 4096 / frames, dr = (r1 - r0) * 4096 / frames;
    uint32_t       pos = c->pos, frac = c->frac;
    bool           more = true;
    for (int i = 0; i < frames; i++) {
        if (pos >= n) {
            if (c->loop == 0) {
                more = false;
                break;
            }
            if (c->loop > 0) {
                c->loop--;
            }
            pos %= n;
        }
        const uint32_t next = pos + 1 < n ? pos + 1 : c->loop != 0 ? 0 : pos;
        const int      f    = (int)(frac >> 1);  // 15 bits: the product stays in 32 bits
        int            left, right;
        if (stereo) {
            left  = pcm[2 * pos] + (((pcm[2 * next] - pcm[2 * pos]) * f) >> 15);
            right = pcm[2 * pos + 1] + (((pcm[2 * next + 1] - pcm[2 * pos + 1]) * f) >> 15);
        } else {
            left = right = pcm[pos] + (((pcm[next] - pcm[pos]) * f) >> 15);
        }
        acc[2 * i]     += (left * (gl >> 12)) >> 15;
        acc[2 * i + 1] += (right * (gr >> 12)) >> 15;
        gl += dl;
        gr += dr;
        frac += step;
        pos  += frac >> 16;
        frac &= 0xffff;
    }
    c->pos  = pos;
    c->frac = frac;
    return more;
}

// Mixes a music file from its ring; false when the file came to its end.
static bool mix_stream(channel_t* c, stream_t* s, int frames, int l0, int r0, int l1, int r1) {
    const uint32_t step  = (uint32_t)((uint64_t)c->rate * s->rate / RCT_MIX_RATE);
    const uint32_t rd    = s->rd;
    const uint32_t avail = s->wr - rd;
    const bool     eof   = s->eof;
    const int16_t* ring  = s->ring;
    int32_t        gl = l0 * 4096, gr = r0 * 4096;
    const int32_t  dl = (l1 - l0) * 4096 / frames, dr = (r1 - r0) * 4096 / frames;
    uint32_t       k = 0, frac = s->frac;
    bool           more = true;
    if (!s->primed) {
        // A file that begins, or that went to another place: wait for a
        // stock, so that it does not stutter while the reader is behind.
        if (avail < PRIME && !eof) {
            return true;
        }
        s->primed = 1;
    }
    if (s->started && !eof && avail < stats.lowest_fill) {
        stats.lowest_fill = avail;
    }
    if (!eof) {
        if (avail < RING_FRAMES / 3) {
            any_low = true;
        }
        if (avail < RING_FRAMES / 2) {
            all_high = false;
        }
    }
    for (int i = 0; i < frames; i++) {
        if (k + 1 >= avail) {
            if (eof && k >= avail) {
                more = false;
                break;
            }
            if (!eof) {
                if (s->started) {
                    stats.underruns++;
                }
                break;
            }
        }
        const int16_t* a = &ring[((rd + k) & RING_MASK) * 2];
        const int16_t* b = k + 1 < avail ? &ring[((rd + k + 1) & RING_MASK) * 2] : a;
        const int      f = (int)(frac >> 1);
        const int      left  = a[0] + (((b[0] - a[0]) * f) >> 15);
        const int      right = a[1] + (((b[1] - a[1]) * f) >> 15);
        acc[2 * i]     += (left * (gl >> 12)) >> 15;
        acc[2 * i + 1] += (right * (gr >> 12)) >> 15;
        gl += dl;
        gr += dr;
        frac += step;
        k    += frac >> 16;
        frac &= 0xffff;
    }
    if (k > 0) {
        s->started = 1;
    }
    s->rd   = rd + (k < avail ? k : avail);
    s->frac = frac;
    return more;
}

void rct_mix_render(int16_t* out, int frames) {
    if (frames > BLOCK_MOST) {
        frames = BLOCK_MOST;
    }
    if (frames <= 0) {
        return;
    }
    const int64_t t0 = rct_host_time_us();
    any_low  = false;
    all_high = true;
    memset(acc, 0, sizeof(acc[0]) * 2 * (size_t)frames);
    if (ready) {
        rct_mix_lock();
        unsigned in_use = 0;
        for (int i = 0; i < CHANNELS; i++) {
            channel_t* c = &channels[i];
            if (c->state == CH_FREE) {
                continue;
            }
            in_use++;
            if (c->state == CH_PENDING) {
                const uint8_t state = effects[c->source].state;
                if (state == FX_READY) {
                    c->state = CH_PLAY;
                } else if (state == FX_FAILED || c->stopping) {
                    c->state = CH_DONE;
                }
            }
            bool more = true;
            if (c->state == CH_PLAY) {
                const int group = c->group == 0 ? gain_effects : gain_music;
                const int gain  = c->stopping ? 0 : (c->volume * group) >> 7;
                const int l1 = (gain * c->pan_l) >> 15, r1 = (gain * c->pan_r) >> 15;
                if (c->kind == KIND_EFFECT) {
                    more = mix_effect(c, &effects[c->source], frames, c->old_l, c->old_r, l1, r1);
                } else {
                    stream_t* s = &streams[c->source];
                    if (s->failed) {
                        more = false;
                    } else if (s->opened && s->fed_epoch == s->seek_epoch) {
                        more = mix_stream(c, s, frames, c->old_l, c->old_r, l1, r1);
                    } else {
                        continue;  // not open yet, or on its way to another place: silent
                    }
                }
                c->old_l = l1;
                c->old_r = r1;
                if (!more) {
                    c->state = CH_DONE;
                }
            }
            if (c->stopping || (c->state == CH_DONE && c->delete_on_done)) {
                channel_free(c);
            }
        }
        stats.channels = in_use;
        rct_mix_unlock();
    }
    int peak = stats.peak;
    for (int i = 0; i < 2 * frames; i++) {
        int v = acc[i];
        if (v > 32767) {
            v = 32767;
            stats.clipped++;
        } else if (v < -32768) {
            v = -32768;
            stats.clipped++;
        }
        const int size = v < 0 ? -v : v;
        if (size > peak) {
            peak = size > 32767 ? 32767 : size;
        }
        out[i] = (int16_t)v;
    }
    if (any_low) {
        hungry = true;
    } else if (all_high) {
        hungry = false;
    }
    stats.peak    = peak;
    stats.mix_us += (unsigned)(rct_host_time_us() - t0);
}

// ---------------------------------------------------------------- the feeder

static void stream_close(stream_t* s) {
    if (s->vorbis != NULL) {
        stb_vorbis_close(s->vorbis);
    }
    if (s->file != NULL) {
        fclose(s->file);
    }
    free(s->io_buffer);
    free(s->ring);
    rct_mix_lock();
    memset(s, 0, sizeof(*s));
    place_wanted = false;
    rct_mix_unlock();
}

static bool stream_open(stream_t* s) {
    s->file = open_sound(s->path);
    if (s->file == NULL) {
        return false;
    }
    s->io_buffer = malloc(IO_BUFFER);
    if (s->io_buffer != NULL) {
        setvbuf(s->file, s->io_buffer, _IOFBF, IO_BUFFER);
    }
    uint8_t  magic[4] = {0};
    uint32_t rate = 0, total = 0, per_frame = 2;
    if (fread(magic, 1, 4, s->file) != 4) {
        return false;
    }
    if (memcmp(magic, "RIFF", 4) == 0) {
        wav_t w;
        if (!wav_head(s->file, &w)) {
            return false;
        }
        s->wav_data     = w.data;
        s->wav_align    = w.align;
        s->wav_bits     = w.bits;
        s->wav_channels = w.channels;
        s->wav_at       = 0;
        rate            = w.rate;
        total           = w.bytes / w.align;
        per_frame       = w.align;
        if (fseek(s->file, (long)w.data, SEEK_SET) != 0) {
            return false;
        }
    } else if (memcmp(magic, "OggS", 4) == 0) {
        int error = 0;
        if (fseek(s->file, 0, SEEK_SET) != 0) {
            return false;
        }
        s->vorbis = stb_vorbis_open_file(s->file, 0, &error, NULL);
        if (s->vorbis == NULL) {
            return false;
        }
        const stb_vorbis_info info = stb_vorbis_get_info(s->vorbis);
        rate                       = info.sample_rate;
        total                      = stb_vorbis_stream_length_in_samples(s->vorbis);
        if (info.channels < 1 || info.channels > 2 || rate < 4000 || rate > 96000) {
            return false;
        }
    } else {
        return false;
    }
    s->ring = malloc(RING_FRAMES * 2 * sizeof(int16_t));
    if (s->ring == NULL) {
        return false;
    }
    rct_mix_lock();
    s->rate            = rate;
    s->total_frames    = total;
    s->bytes_per_frame = per_frame;
    s->opened          = 1;
    rct_mix_unlock();
    return true;
}

static void stream_seek(stream_t* s, uint32_t frame) {
    if (s->vorbis != NULL) {
        stb_vorbis_seek(s->vorbis, frame);
    } else {
        s->wav_at = frame;
        fseek(s->file, (long)(s->wav_data + (uint64_t)frame * s->wav_align), SEEK_SET);
    }
}

// Up to `frames` stereo frames from the file; 0 at its end.
static uint32_t stream_decode(stream_t* s, int16_t* out, uint32_t frames) {
    if (s->vorbis != NULL) {
        const int got = stb_vorbis_get_samples_short_interleaved(s->vorbis, 2, out, (int)frames * 2);
        return got > 0 ? (uint32_t)got : 0;
    }
    uint8_t  raw[CHUNK * 4];
    uint32_t left = s->total_frames - s->wav_at;
    if (frames > left) {
        frames = left;
    }
    if (frames == 0) {
        return 0;
    }
    const uint32_t got = (uint32_t)fread(raw, s->wav_align, frames, s->file);
    for (uint32_t i = 0; i < got; i++) {
        const uint8_t* p = raw + i * s->wav_align;
        int            l, r;
        if (s->wav_bits == 8) {
            l = (p[0] - 128) * 256;
            r = s->wav_channels == 2 ? (p[1] - 128) * 256 : l;
        } else {
            l = (int16_t)(p[0] | p[1] << 8);
            r = s->wav_channels == 2 ? (int16_t)(p[2] | p[3] << 8) : l;
        }
        out[2 * i]     = (int16_t)l;
        out[2 * i + 1] = (int16_t)r;
    }
    s->wav_at += got;
    return got;
}

// One step for a music file. Opening a file and going to another place in it
// take 1 to 2 s on the card while the game scrolls (some fifty reads of 4 KB
// all over the file), and a ring holds 0.74 s: those steps are for the slow
// task (`slow` true), the decoding of files that play for the reader.
static bool stream_step(stream_t* s, bool slow);

static bool stream_feed(stream_t* s, bool slow) {
    rct_mix_lock();
    const bool mine = s->used && !s->busy;
    if (mine) {
        s->busy = 1;
    }
    rct_mix_unlock();
    if (!mine) {
        return false;
    }
    const bool work = stream_step(s, slow);
    rct_mix_lock();
    s->busy = 0;  // also right after stream_close(): the place is empty then
    rct_mix_unlock();
    return work;
}

static bool stream_step(stream_t* s, bool slow) {
    rct_mix_lock();
    const bool     closing = s->closing;
    const uint32_t epoch   = s->seek_epoch;
    const uint64_t offset  = s->seek_offset;
    rct_mix_unlock();
    if (closing) {
        stream_close(s);
        return true;
    }
    if (s->failed || s->parked) {
        return false;
    }
    bool work = false;
    if (slow != (!s->opened || epoch != s->fed_epoch)) {
        return false;
    }
    if (!s->opened) {
        const int64_t t0     = rct_host_time_us();
        const bool    opened = stream_open(s);
        const unsigned us    = (unsigned)(rct_host_time_us() - t0);
        if (us > stats.open_longest_us) {
            stats.open_longest_us = us;
        }
        if (!opened) {
            say("Sound: %s is missing or not a sound file%s", s->path, "");
            rct_mix_lock();
            if (missing_count < sizeof(missing) / sizeof(missing[0])) {
                missing[missing_count++] = hash_of(s->path);
            }
            s->failed = 1;
            rct_mix_unlock();
            return true;
        }
        work = true;
    }
    if (epoch != s->fed_epoch) {
        uint64_t frame = offset / s->bytes_per_frame;
        if (s->total_frames != 0 && frame >= s->total_frames) {
            frame = 0;
        }
        const int64_t t0 = rct_host_time_us();
        stream_seek(s, (uint32_t)frame);
        const unsigned us = (unsigned)(rct_host_time_us() - t0);
        if (us > stats.seek_longest_us) {
            stats.seek_longest_us = us;
        }
        rct_mix_lock();
        s->wr = s->rd = 0;
        s->frac       = 0;
        s->base       = (uint32_t)frame;
        s->eof        = 0;
        s->primed     = 0;
        s->fed_epoch  = epoch;
        rct_mix_unlock();
        work = true;
    }
    int16_t  chunk[CHUNK * 2];
    uint32_t fed = 0;
    bool     rewound = false;
    while (!s->eof && fed < FEED_MOST && RING_FRAMES - (s->wr - s->rd) >= CHUNK) {
        const uint32_t got = stream_decode(s, chunk, CHUNK);
        if (got == 0) {
            if (s->loop != 0 && s->total_frames != 0 && !rewound) {
                stream_seek(s, 0);
                rewound = true;  // a file that gives nothing after its start is at its end
                continue;
            }
            s->eof = 1;
            break;
        }
        rewound            = false;
        const uint32_t at  = s->wr & RING_MASK;
        const uint32_t one = got < RING_FRAMES - at ? got : RING_FRAMES - at;
        memcpy(&s->ring[at * 2], chunk, one * 2 * sizeof(int16_t));
        memcpy(s->ring, chunk + one * 2, (got - one) * 2 * sizeof(int16_t));
        s->wr += got;
        fed   += got;
        work   = true;
    }
    return work;
}

// One step of the reader took from t0 until now.
static void step_done(int64_t t0) {
    const unsigned us = (unsigned)(rct_host_time_us() - t0);
    stats.feed_us += us;
    if (us > stats.feed_longest_us) {
        stats.feed_longest_us = us;
    }
}

static bool streams_feed(bool slow) {
    bool work = false;
    for (int i = 0; i < STREAMS; i++) {
        if (streams[i].used) {
            const int64_t t0 = rct_host_time_us();
            if (stream_feed(&streams[i], slow)) {
                step_done(t0);
                work = true;
                if (slow) {
                    break;  // one slow step, then the caller looks again
                }
            }
        }
    }
    return work;
}

// Makes room for `bytes` more: effects that nothing plays go, the one that
// was asked for longest ago first.
static void cache_room(size_t bytes) {
    rct_mix_lock();
    while (cache_total + bytes > cache_budget) {
        effect_t* oldest = NULL;
        for (int i = 0; i < EFFECTS; i++) {
            effect_t* e = &effects[i];
            if (e->state == FX_READY && e->users == 0 && (oldest == NULL || e->stamp < oldest->stamp)) {
                oldest = e;
            }
        }
        if (oldest == NULL) {
            break;
        }
        free(oldest->pcm);
        cache_total  -= oldest->bytes;
        oldest->pcm   = NULL;
        oldest->state = FX_NONE;
    }
    rct_mix_unlock();
}

static bool effect_read(int id, effect_t* out) {
    char path[320];
    memset(out, 0, sizeof(*out));
    if (have_css1) {
        // css1.dat: the number of sounds, the place of each, and at that
        // place the length, an 18-byte WAVEFORMATEX and the samples.
        snprintf(path, sizeof(path), "%s/css1.dat", data_dir);
        FILE* f = fopen(path, "rb");
        if (f == NULL) {
            return false;
        }
        uint8_t b[22];
        bool    good = false;
        if (fread(b, 1, 4, f) == 4 && (uint32_t)id < rd32(b) && fseek(f, 4 + 4 * (long)id, SEEK_SET) == 0
            && fread(b, 1, 4, f) == 4 && fseek(f, (long)rd32(b), SEEK_SET) == 0 && fread(b, 1, 22, f) == 22) {
            const uint32_t bytes    = rd32(b);
            const unsigned channels = b[6] | b[7] << 8;
            const uint32_t rate     = rd32(b + 8);
            const unsigned bits     = b[18] | b[19] << 8;
            if (bytes >= 4 && bytes <= EFFECT_MOST && (channels == 1 || channels == 2) && bits == 16 && rate >= 4000
                && rate <= 96000) {
                cache_room(bytes);
                out->pcm = malloc(bytes);
                if (out->pcm != NULL && fread(out->pcm, 1, bytes, f) == bytes) {
                    out->channels = (uint8_t)channels;
                    out->rate     = rate;
                    out->frames   = bytes / (2 * channels);
                    out->bytes    = bytes;
                    good          = true;
                }
            }
        }
        fclose(f);
        return good;
    }
    snprintf(path, sizeof(path), "%s/%s.ogg", data_dir, classic_names[id]);
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    int         error = 0;
    bool        good  = false;
    stb_vorbis* v     = stb_vorbis_open_file(f, 0, &error, NULL);
    if (v != NULL) {
        const stb_vorbis_info info   = stb_vorbis_get_info(v);
        const uint32_t        frames = stb_vorbis_stream_length_in_samples(v);
        const uint64_t        bytes  = (uint64_t)frames * 2 * (unsigned)info.channels;
        if ((info.channels == 1 || info.channels == 2) && frames > 0 && bytes <= EFFECT_MOST && info.sample_rate >= 4000
            && info.sample_rate <= 96000) {
            cache_room((size_t)bytes);
            out->pcm = malloc((size_t)bytes);
            if (out->pcm != NULL) {
                uint32_t have = 0;
                while (have < frames) {
                    const uint32_t ask = frames - have < 4 * CHUNK ? frames - have : 4 * CHUNK;
                    const int      got = stb_vorbis_get_samples_short_interleaved(
                        v, info.channels, out->pcm + (size_t)have * info.channels, (int)(ask * info.channels));
                    if (got <= 0) {
                        break;
                    }
                    have += (uint32_t)got;
                }
                out->channels = (uint8_t)info.channels;
                out->rate     = info.sample_rate;
                out->frames   = have;
                out->bytes    = (uint32_t)bytes;
                good          = have > 0;
            }
        }
        stb_vorbis_close(v);
    }
    fclose(f);
    return good;
}

static bool effects_feed(void) {
    int id = -1;
    rct_mix_lock();
    for (int i = 0; i < EFFECTS && id < 0; i++) {
        if (effects[i].state == FX_WANTED) {
            id = i;
        }
    }
    rct_mix_unlock();
    if (id < 0) {
        return false;
    }
    effect_t      loaded;
    const int64_t t0   = rct_host_time_us();
    const bool    good = effect_read(id, &loaded);
    step_done(t0);
    if (!good) {
        free(loaded.pcm);
        say("Sound: the effect %s%s is missing or not a sound", have_css1 ? "of css1.dat, number as in " : "", classic_names[id]);
    }
    rct_mix_lock();
    effect_t* e = &effects[id];
    if (good) {
        e->pcm      = loaded.pcm;
        e->frames   = loaded.frames;
        e->rate     = loaded.rate;
        e->channels = loaded.channels;
        e->bytes    = loaded.bytes;
        e->state    = FX_READY;
        cache_total += loaded.bytes;
        stats.effects_loaded++;
    } else {
        e->state = FX_FAILED;
    }
    rct_mix_unlock();
    return true;
}

int rct_mix_feed(void) {
    if (!ready) {
        return 0;
    }
    return streams_feed(false);
}

// The slow task's step: one music file opened or moved, or one effect loaded.
int rct_mix_feed_slow(void) {
    if (!ready) {
        return 0;
    }
    return streams_feed(true) || effects_feed();
}

// ---------------------------------------------------------------- start and end

void rct_mix_init(const char* dir, size_t cache_bytes) {
    char path[320];
    snprintf(data_dir, sizeof(data_dir), "%s", dir);
    cache_budget = cache_bytes;
    snprintf(path, sizeof(path), "%s/css1.dat", data_dir);
    FILE* f = fopen(path, "rb");
    have_css1 = f != NULL;
    if (f != NULL) {
        fclose(f);
    }
    stats.lowest_fill = 0xffffffffu;
    stats.ring_frames = RING_FRAMES;
    say("Sound: effects from %s in %s", have_css1 ? "css1.dat" : "the .ogg files of RollerCoaster Tycoon Classic", data_dir);
    ready = true;
}

void rct_mix_close(void) {
    if (!ready) {
        return;
    }
    rct_mix_lock();
    ready = false;
    for (int i = 0; i < CHANNELS; i++) {
        channels[i].state = CH_FREE;
    }
    rct_mix_unlock();
    for (int i = 0; i < STREAMS; i++) {
        if (streams[i].used) {
            stream_close(&streams[i]);
        }
    }
    for (int i = 0; i < EFFECTS; i++) {
        free(effects[i].pcm);
        memset(&effects[i], 0, sizeof(effects[i]));
    }
    cache_total = 0;
}

void rct_mix_stats(rct_mix_stats_t* out) {
    rct_mix_lock();
    unsigned open = 0;
    for (int i = 0; i < STREAMS; i++) {
        open += streams[i].used && streams[i].opened;
    }
    stats.streams     = open;
    stats.cache_bytes = (unsigned)cache_total;
    *out              = stats;
    stats.peak        = 0;
    stats.lowest_fill = 0xffffffffu;
    stats.mix_us = stats.feed_us = stats.feed_longest_us = stats.open_longest_us = stats.seek_longest_us = 0;
    rct_mix_unlock();
}
