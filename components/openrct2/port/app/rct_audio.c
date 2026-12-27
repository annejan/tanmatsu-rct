// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sound on the badge: the mixer (rct_mixer.c) between the engine and the
// codec. The codec's task (tpk_audio, core 1) asks for blocks and so keeps
// the time; a second task reads the sound files from the card. The mixer
// works at the game's 22050 Hz and the codec plays 44100 Hz: every frame
// goes out twice, the second time halfway to the next one.
// The pattern is tanmatsu-julius's jl_sound.c.

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_host.h"
#include "rct_mixer.h"
#include "rct_tanmatsu.h"
#include "tpk_audio.h"
#include "bsp/audio.h"

static const char TAG[] = "rct-audio";

#define VOLUME_FILE  RCT_GAME_DIR "/user/volume.txt"
#define FEEDER_PRIORITY       4
#define FEEDER_PRIORITY_SHORT 6
#define FEEDER_STACK (32 * 1024)  // stb_vorbis keeps its work buffers on the stack
#define EFFECT_CACHE (2 * 1024 * 1024)

static SemaphoreHandle_t     lock;
static volatile TaskHandle_t feeder;
static volatile TaskHandle_t opener;
static volatile bool         stopping, started;
static int                   volume = -1;
static atomic_bool           volume_dirty;

void rct_mix_lock(void) {
    if (lock != NULL) {
        xSemaphoreTake(lock, portMAX_DELAY);
    }
}

void rct_mix_unlock(void) {
    if (lock != NULL) {
        xSemaphoreGive(lock);
    }
}

static void log_line(const char* line) {
    ESP_LOGI(TAG, "%s", line);
}

#ifndef RCT_RELEASE
static volatile int tone_hz;

void rct_audio_tone(int hz) {
    tone_hz = hz;
}

static int clamp16(int v) {
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}
#endif

// The codec's task: `frames` stereo frames at 44100 Hz.
static void fill(int16_t* samples, int frames) {
    static int16_t half[512 * 2];
    static int16_t last_l, last_r;
    while (frames > 0) {
        int n = frames / 2;
        if (n > 512) {
            n = 512;
        }
        if (n == 0) {
            samples[0] = last_l;
            samples[1] = last_r;
            return;
        }
        rct_mix_render(half, n);
        // Volume 0 is silence, not "very soft": the mixer runs, the codec
        // gets zeros and the amplifier is off (rct_audio_volume_step).
        if (volume == 0) {
            memset(half, 0, (size_t)n * 2 * sizeof(half[0]));
        }
#ifndef RCT_RELEASE
        // A test tone over the mix (the script's "tone <Hz>"): a microphone
        // finds one frequency at a volume at which it does not hear the game.
        if (tone_hz > 0) {
            static uint32_t phase;
            const uint32_t  step = (uint32_t)(((uint64_t)tone_hz << 32) / RCT_MIX_RATE);
            for (int i = 0; i < n; i++) {
                // A triangle wave: its harmonics are weak, and it needs no sine table.
                const uint32_t p = phase >> 16;
                const int      v = (p < 32768 ? (int)p - 16384 : 49152 - (int)p) / 2;
                half[2 * i]     = (int16_t)clamp16(half[2 * i] + v);
                half[2 * i + 1] = (int16_t)clamp16(half[2 * i + 1] + v);
                phase          += step;
            }
        }
#endif
        for (int i = 0; i < n; i++) {
            const int16_t l = half[2 * i], r = half[2 * i + 1];
            samples[4 * i]     = (int16_t)((last_l + l) / 2);
            samples[4 * i + 1] = (int16_t)((last_r + r) / 2);
            samples[4 * i + 2] = l;
            samples[4 * i + 3] = r;
            last_l             = l;
            last_r             = r;
        }
        samples += 4 * n;
        frames  -= 2 * n;
    }
    // The reader runs below the painters, so that the set-up of a decoder
    // (0.2 s) does not hold a picture. While the park scrolls the painters
    // take both cores, and the music ran dry: the reader goes above them for
    // as long as a file that plays is short of data.
    static bool        boosted;
    const bool         want   = rct_mix_hungry();
    const TaskHandle_t reader = feeder;
    if (reader != NULL && want != boosted) {
        vTaskPrioritySet(reader, want ? FEEDER_PRIORITY_SHORT : FEEDER_PRIORITY);
        boosted = want;
    }
}

static void feeder_task(void* arg) {
    (void)arg;
    while (!stopping) {
        if (!rct_mix_feed()) {
            vTaskDelay(pdMS_TO_TICKS(20));
        } else {
            taskYIELD();
        }
    }
    feeder = NULL;
    vTaskDelete(NULL);
}

// Opens music files and loads effects: slow work on the card that the reader
// must not wait for. Below the painters, always.
static void opener_task(void* arg) {
    (void)arg;
    while (!stopping) {
        if (!rct_mix_feed_slow()) {
            vTaskDelay(pdMS_TO_TICKS(20));
        } else {
            taskYIELD();
        }
    }
    opener = NULL;
    vTaskDelete(NULL);
}

int rct_audio_volume(void) {
    if (volume < 0) {
        volume  = 60;
        FILE* f = fopen(VOLUME_FILE, "r");
        if (f != NULL) {
            int v = -1;
            if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 100) {
                volume = v;
            }
            fclose(f);
        }
    }
    return volume;
}

// From the input task: not written to the card here, that can take seconds.
void rct_audio_volume_step(int step) {
    int v  = rct_audio_volume() + step;
    volume = v < 0 ? 0 : v > 100 ? 100 : v;
    if (started) {
        tpk_audio_set_volume(volume);
        bsp_audio_set_amplifier(volume > 0);
    }
    atomic_store(&volume_dirty, true);
}

// From the game's task, now and then.
void rct_audio_volume_save(void) {
    if (!atomic_exchange(&volume_dirty, false)) {
        return;
    }
    FILE* f = fopen(VOLUME_FILE, "w");
    if (f != NULL) {
        fprintf(f, "%d\n", volume);
        fclose(f);
    }
    ESP_LOGI(TAG, "Volume %d%%", volume);
}

void rct_audio_start(void) {
    if (started) {
        return;
    }
    lock = xSemaphoreCreateMutex();
    if (lock == NULL) {
        ESP_LOGE(TAG, "No lock: no sound");
        return;
    }
    rct_mix_log = log_line;
    static char sounds[80];
    snprintf(sounds, sizeof(sounds), "%s/Data", rct_host_data_dir());
    rct_mix_init(sounds, EFFECT_CACHE);
    TaskHandle_t handle = NULL;
    // Below the game (5, core 0) and the second painter (5, core 1), on the
    // core that has time: with priority 6 on core 1 the decoding of one long
    // effect held a picture up for 0.2 s. A music file has 0.74 s in its ring.
    if (xTaskCreatePinnedToCoreWithCaps(feeder_task, "rct-sound", FEEDER_STACK, NULL, FEEDER_PRIORITY, &handle, tskNO_AFFINITY,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        ESP_LOGE(TAG, "The task that reads the sound files did not start: no sound");
        rct_mix_close();
        return;
    }
    feeder = handle;
    handle = NULL;
    if (xTaskCreatePinnedToCoreWithCaps(opener_task, "rct-sound2", FEEDER_STACK, NULL, FEEDER_PRIORITY, &handle, tskNO_AFFINITY,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        ESP_LOGE(TAG, "The task that opens the sound files did not start: no sound");
    } else {
        opener = handle;
    }
    tpk_audio_set_volume(rct_audio_volume());
    if (tpk_audio_start(fill) != ESP_OK) {
        ESP_LOGE(TAG, "The codec did not start: no sound");
        return;
    }
    // tpk_audio_start switches the amplifier on.
    if (volume == 0) {
        bsp_audio_set_amplifier(false);
    }
    started = true;
    ESP_LOGI(TAG, "Sound started, volume %d%%%s", volume, volume == 0 ? ": silent, the amplifier is off" : "");
}

void rct_audio_stop(void) {
    if (started) {
        tpk_audio_stop();
        started = false;
    }
    stopping = true;
    // The opener may be in the middle of a file: up to 5 s.
    for (int i = 0; i < 500 && (feeder != NULL || opener != NULL); i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

unsigned rct_audio_stack_left(void) {
    const TaskHandle_t handle = feeder;
    return handle != NULL ? (unsigned)uxTaskGetStackHighWaterMark(handle) : 0u;
}
