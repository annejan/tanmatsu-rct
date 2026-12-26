// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The engine's picture on the panel. The engine draws 8 bits a pixel; here
// each picture is turned into RGB565 through the palette, the pointer is
// drawn over it, and tpk_display puts it on the panel (which stands on its
// side) from its own task. Two pictures: the engine's next one is made
// while the panel still reads the last.

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_host.h"
#include "rct_tanmatsu.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"

static const char TAG[] = "rct-video";

static uint16_t* pictures[2];
static int       drawing;
static int       width, height;
static bool      ready;
static uint16_t  palette[256];

static uint8_t      cursor_data[128], cursor_mask[128];
static bool         cursor_on;
static int          cursor_hot_x, cursor_hot_y;
static volatile int cursor_x, cursor_y;

static rct_video_stats_t stats;
static int64_t           last_present;

bool rct_video_ready(void) {
    return ready;
}

bool rct_host_video_start(int w, int h) {
    if (ready) {
        return w == width && h == height;
    }
    // The start screen's buffer goes first: its text stays on the panel.
    rct_screen_end();
    for (int i = 0; i < 2; i++) {
        pictures[i] = tpk_display_alloc_buffer((size_t)w, (size_t)h);
        if (pictures[i] == NULL) {
            ESP_LOGE(TAG, "No memory for the pictures");
            return false;
        }
    }
    const esp_err_t res = tpk_display_init((size_t)w, (size_t)h);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "The display did not start: %s", esp_err_to_name(res));
        return false;
    }
    width  = w;
    height = h;
    ready  = true;
    ESP_LOGI(TAG, "Picture %dx%d", w, h);
    return true;
}

void rct_host_palette(const uint8_t* rgbx, int first, int count) {
    for (int i = 0; i < count && first + i < 256; i++) {
        const uint8_t* c   = rgbx + i * 4;
        palette[first + i] = (uint16_t)(((c[0] & 0xF8) << 8) | ((c[1] & 0xFC) << 3) | (c[2] >> 3));
    }
}

void rct_host_cursor_shape(const uint8_t* data, const uint8_t* mask, int hot_x, int hot_y) {
    if (data == NULL || mask == NULL) {
        cursor_on = false;
        return;
    }
    memcpy(cursor_data, data, sizeof(cursor_data));
    memcpy(cursor_mask, mask, sizeof(cursor_mask));
    cursor_hot_x = hot_x;
    cursor_hot_y = hot_y;
    cursor_on    = true;
}

void rct_host_cursor_at(int x, int y) {
    cursor_x = x;
    cursor_y = y;
}

static void draw_cursor(uint16_t* picture) {
    const int left = cursor_x - cursor_hot_x, top = cursor_y - cursor_hot_y;
    for (int y = 0; y < 32; y++) {
        const int py = top + y;
        if (py < 0 || py >= height) {
            continue;
        }
        for (int x = 0; x < 32; x++) {
            const int     px  = left + x;
            const uint8_t bit = (uint8_t)(0x80 >> (x & 7));
            if (px < 0 || px >= width || (cursor_mask[y * 4 + x / 8] & bit) == 0) {
                continue;
            }
            picture[py * width + px] = (cursor_data[y * 4 + x / 8] & bit) != 0 ? 0x0000 : 0xFFFF;
        }
    }
}

// The largest cost of a picture (14 ms of 32 at the first measurement, as a
// plain loop at -Os): four pixels a step, and optimised for speed.
__attribute__((optimize("O3"))) static void convert_rows(uint16_t* picture, const uint8_t* bits, int pitch, int first,
                                                         int end) {
    const uint16_t* const pal = palette;
    for (int y = first; y < end; y++) {
        const uint8_t* src = bits + (size_t)y * (size_t)pitch;
        uint16_t*      dst = picture + (size_t)y * (size_t)width;
        int            x   = 0;
        for (; x + 4 <= width; x += 4) {
            const uint16_t a = pal[src[x]], b = pal[src[x + 1]], c = pal[src[x + 2]], d = pal[src[x + 3]];
            dst[x]           = a;
            dst[x + 1]       = b;
            dst[x + 2]       = c;
            dst[x + 3]       = d;
        }
        for (; x < width; x++) {
            dst[x] = pal[src[x]];
        }
    }
}

// The rows in two halves, one on each core (rct_pair.c).
typedef struct {
    uint16_t*      picture;
    const uint8_t* bits;
    int            pitch;
} convert_job_t;

static int convert_cores = 2;

static void convert_half(void* arg, int part) {
    const convert_job_t* job = arg;
    const int            mid = height / 2;
    convert_rows(job->picture, job->bits, job->pitch, part == 0 ? 0 : mid, part == 0 ? mid : height);
}

static void convert(uint16_t* picture, const uint8_t* bits, int pitch) {
    if (convert_cores == 2) {
        convert_job_t job = {picture, bits, pitch};
        rct_host_both(convert_half, &job);
    } else {
        convert_rows(picture, bits, pitch, 0, height);
    }
}

void rct_host_convert_cores(int cores) {
    convert_cores = cores == 2 ? 2 : 1;
}

void rct_host_present(const uint8_t* bits, int pitch) {
    tpk_crashlog_progress();
    if (!ready) {
        return;
    }
    int64_t   t0      = esp_timer_get_time();
    uint16_t* picture = pictures[drawing];
    // The panel must have let go of the picture before it is written.
    while (tpk_display_picture_busy(picture)) {
        vTaskDelay(1);
    }
    int64_t t1     = esp_timer_get_time();
    stats.wait_us += (uint32_t)(t1 - t0);
    convert(picture, bits, pitch);
    if (cursor_on) {
        draw_cursor(picture);
    }
    tpk_display_present_async(picture);
    drawing          ^= 1;
    const int64_t t2  = esp_timer_get_time();
    stats.convert_us += (uint32_t)(t2 - t1);
    stats.pictures++;
    if (last_present != 0 && (uint32_t)(t2 - last_present) > stats.between_us) {
        stats.between_us = (uint32_t)(t2 - last_present);
    }
    last_present = t2;
}

bool rct_video_running(void) {
    return ready && last_present != 0;
}

void rct_video_take_stats(rct_video_stats_t* out) {
    *out = stats;
    memset(&stats, 0, sizeof(stats));
}

void rct_video_stop(void) {
    if (ready) {
        tpk_display_present_wait_ms(500);
    }
}

bool rct_video_save(const char* path) {
    if (!ready) {
        return false;
    }
    FILE* f = fopen(path, "wb");
    if (f == NULL) {
        return false;
    }
    // The picture that was offered last: the engine may be writing the other.
    const uint16_t* picture = pictures[drawing ^ 1];
    fprintf(f, "P6\n%d %d\n255\n", width / 2, height / 2);
    static uint8_t row[400 * 3];
    for (int y = 0; y < height; y += 2) {
        int n = 0;
        for (int x = 0; x < width && n + 3 <= (int)sizeof(row); x += 2) {
            const uint16_t c = picture[y * width + x];
            row[n++]         = (uint8_t)((c >> 8) & 0xF8);
            row[n++]         = (uint8_t)((c >> 3) & 0xFC);
            row[n++]         = (uint8_t)((c << 3) & 0xF8);
        }
        fwrite(row, 1, (size_t)n, f);
    }
    return fclose(f) == 0;
}
