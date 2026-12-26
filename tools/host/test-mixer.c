// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// PC only (tools/host/mixer-test.sh): plays a scene with the badge's mixer
// (port/app/rct_mixer.c) and writes what it mixed to a WAV file.
//
//   test-mixer <data folder> <scene> <out.wav> [cache bytes]
//
// A scene is lines of "<block> <command> ...", a block is 256 frames:
//   effect <name> <id> <loop> <volume> <left> <right> <rate>
//   file <name> <path in the data folder> <loop> <volume> <left> <right> <rate> <seek bytes>
//   volume <name> <volume> | pan <name> <left> <right> | rate <name> <rate> | stop <name>
//   gains <effects> <music> | end
// The feeder runs until it has no work before every block, so that the
// result does not depend on the speed of the machine.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rct_host.h"
#include "rct_mixer.h"

int64_t rct_host_time_us(void) {
    return 0;
}

void rct_mix_lock(void) {}
void rct_mix_unlock(void) {}

static void log_line(const char* line) {
    fprintf(stderr, "%s\n", line);
}

#define BLOCK 256
#define NAMES 64
static char     names[NAMES][24];
static uint32_t handles[NAMES];

static uint32_t* handle(const char* name) {
    for (int i = 0; i < NAMES; i++) {
        if (strcmp(names[i], name) == 0) {
            return &handles[i];
        }
    }
    for (int i = 0; i < NAMES; i++) {
        if (names[i][0] == 0) {
            snprintf(names[i], sizeof(names[i]), "%s", name);
            return &handles[i];
        }
    }
    fprintf(stderr, "too many names\n");
    exit(2);
}

int main(int argc, char** argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: test-mixer <data folder> <scene> <out.wav> [cache bytes]\n");
        return 2;
    }
    FILE* scene = fopen(argv[2], "r");
    FILE* out   = fopen(argv[3], "wb");
    if (scene == NULL || out == NULL) {
        perror("open");
        return 2;
    }
    rct_mix_log = log_line;
    rct_mix_init(argv[1], argc > 4 ? (size_t)atol(argv[4]) : 2 * 1024 * 1024);
    uint8_t head[44] = "RIFF....WAVEfmt ";
    fwrite(head, 1, 44, out);
    char line[512];
    long block = 0, frames = 0;
    int  ended = 0;
    while (!ended && fgets(line, sizeof(line), scene) != NULL) {
        long at;
        char command[16], name[24], path[256];
        int  a, b, c, d, e;
        unsigned rate;
        unsigned long long seek;
        int  used = 0;
        if (line[0] == '#' || sscanf(line, "%ld %15s %n", &at, command, &used) < 2) {
            continue;
        }
        const char* rest = line + used;
        for (; block < at; block++) {
            int16_t pcm[BLOCK * 2];
            // RCT_SLOW_EVERY=n: the slow task gets one step in n blocks, as on a
            // card that takes long; the reader runs at every block.
            static int slow_every = -1;
            if (slow_every < 0) {
                slow_every = getenv("RCT_SLOW_EVERY") != NULL ? atoi(getenv("RCT_SLOW_EVERY")) : 0;
            }
            if (slow_every > 0) {
                if (block % slow_every == 0) {
                    rct_mix_feed_slow();
                }
                while (rct_mix_feed()) {
                }
            } else {
                while (rct_mix_feed() || rct_mix_feed_slow()) {
                }
            }
            rct_mix_render(pcm, BLOCK);
            fwrite(pcm, 4, BLOCK, out);
            frames += BLOCK;
        }
        if (strcmp(command, "effect") == 0 && sscanf(rest, "%23s %d %d %d %d %d %u", name, &a, &b, &c, &d, &e, &rate) == 7) {
            uint32_t* h = handle(name);
            *h          = rct_host_snd_effect(a, b, 0);
            rct_host_snd_volume(*h, c);
            rct_host_snd_pan(*h, d, e);
            rct_host_snd_rate(*h, rate);
        } else if (strcmp(command, "file") == 0
                   && sscanf(rest, "%23s %200s %d %d %d %d %u %llu", name, path, &a, &b, &c, &d, &rate, &seek) == 8) {
            char full[512];
            snprintf(full, sizeof(full), "%s/%s", argv[1], path);
            uint32_t* h = handle(name);
            *h          = rct_host_snd_file(full, a);
            if (seek != 0) {
                rct_host_snd_seek(*h, seek);
            }
            rct_host_snd_volume(*h, b);
            rct_host_snd_pan(*h, c, d);
            rct_host_snd_rate(*h, rate);
        } else if (strcmp(command, "volume") == 0 && sscanf(rest, "%23s %d", name, &a) == 2) {
            rct_host_snd_volume(*handle(name), a);
        } else if (strcmp(command, "pan") == 0 && sscanf(rest, "%23s %d %d", name, &a, &b) == 3) {
            rct_host_snd_pan(*handle(name), a, b);
        } else if (strcmp(command, "rate") == 0 && sscanf(rest, "%23s %u", name, &rate) == 2) {
            rct_host_snd_rate(*handle(name), rate);
        } else if (strcmp(command, "stop") == 0 && sscanf(rest, "%23s", name) == 1) {
            rct_host_snd_stop(*handle(name));
        } else if (strcmp(command, "gains") == 0 && sscanf(rest, "%d %d", &a, &b) == 2) {
            rct_host_snd_gains(a, b);
        } else if (strcmp(command, "offset") == 0 && sscanf(rest, "%23s", name) == 1) {
            printf("offset %s %llu playing %d\n", name, (unsigned long long)rct_host_snd_offset(*handle(name)),
                   rct_host_snd_playing(*handle(name)));
        } else if (strcmp(command, "end") == 0) {
            ended = 1;
        } else {
            fprintf(stderr, "bad line: %s", line);
            return 2;
        }
    }
    rct_mix_stats_t s;
    rct_mix_stats(&s);
    printf("frames %ld, effects played %u loaded %u late %u, cache %u bytes, channels %u, files open %u opened %u, underruns %u, "
           "lowest fill %u, refused %u, peak %d, clipped %u\n",
           frames, s.effects_played, s.effects_loaded, s.effects_late, s.cache_bytes, s.channels, s.streams, s.streams_opened,
           s.underruns, s.lowest_fill, s.refused, s.peak, s.clipped);
    rct_mix_close();
    const uint32_t bytes = (uint32_t)frames * 4, riff = bytes + 36, rate = RCT_MIX_RATE, byte_rate = RCT_MIX_RATE * 4;
    const uint8_t  fmt[] = {16, 0, 0, 0, 1, 0, 2, 0};
    memcpy(head + 4, &riff, 4);
    memcpy(head + 16, fmt, 8);
    memcpy(head + 24, &rate, 4);
    memcpy(head + 28, &byte_rate, 4);
    head[32] = 4;
    head[33] = 0;
    head[34] = 16;
    head[35] = 0;
    memcpy(head + 36, "data", 4);
    memcpy(head + 40, &bytes, 4);
    fseek(out, 0, SEEK_SET);
    fwrite(head, 1, 44, out);
    fclose(out);
    return 0;
}
