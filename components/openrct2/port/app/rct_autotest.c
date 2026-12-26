// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Debug builds: a run that nobody watches must end by itself, or the badge
// stays out of reach of badgelink. After the time limit the picture on the
// panel is saved (shot.ppm, half size) and the app goes back to the
// launcher. A key or a mouse button means that a person plays: no limit.
// RCT_GAME_DIR/autotest.txt can hold another limit in seconds; it is renamed
// to autotest.done when read. From tanmatsu-settlers2's s2_autotest.cpp.

#ifndef RCT_RELEASE

#include <stdio.h>
#include <stdlib.h>

#include "bsp/device.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_tanmatsu.h"
#include "tpk_sdlog.h"

static const char TAG[] = "rct-autotest";

#define DEFAULT_LIMIT_S 300

static esp_timer_handle_t guard, limit;
static volatile bool      person;
static int64_t            limit_at;  // the time of the limit, in microseconds since the start

// Over esp_restart(): the seconds that were left of the time limit.
#define CARRY_MAGIC 0x52435431u
static RTC_NOINIT_ATTR struct {
    uint32_t magic, seconds;
} carry;

void rct_autotest_carry(void) {
    const int64_t left = limit_at - esp_timer_get_time();
    carry.seconds      = person ? 0u : left > 5000000 ? (uint32_t)(left / 1000000) : 5u;
    carry.magic        = CARRY_MAGIC;
}

bool rct_autotest_carried(void) {
    return carry.magic == CARRY_MAGIC;
}

static void restart(void* arg) {
    (void)arg;
    bsp_device_restart_to_launcher();
}

static void end_task(void* arg) {
    (void)arg;
    ESP_LOGI(TAG, "The time limit: saving the picture and leaving");
    ESP_LOGI(TAG, "Picture saved: %s", rct_video_save(RCT_GAME_DIR "/shot.ppm") ? "yes" : "no");
    tpk_sdlog_flush();
    rct_tanmatsu_quit();
}

static void limit_reached(void* arg) {
    (void)arg;
    if (!person) {
        xTaskCreatePinnedToCore(end_task, "rct-end", 8192, NULL, 7, NULL, 1);
    }
}

// Before anything else can hang: a hard restart well after the limit.
void rct_autotest_guard(void) {
    const esp_timer_create_args_t args = {.callback = restart, .name = "rct-guard"};
    if (esp_timer_create(&args, &guard) == ESP_OK) {
        esp_timer_start_once(guard, (uint64_t)(DEFAULT_LIMIT_S + 60) * 1000000);
    }
}

void rct_autotest_load(void) {
    unsigned seconds = DEFAULT_LIMIT_S;
    FILE*    f       = fopen(RCT_GAME_DIR "/autotest.txt", "r");
    if (f != NULL) {
        char line[32] = "";
        if (fgets(line, sizeof(line), f) != NULL && atoi(line) > 0) {
            seconds = (unsigned)atoi(line);
        }
        fclose(f);
        remove(RCT_GAME_DIR "/autotest.done");
        rename(RCT_GAME_DIR "/autotest.txt", RCT_GAME_DIR "/autotest.done");
    }
    bool no_limit = false;
    if (carry.magic == CARRY_MAGIC) {
        // A start for another park: the same limit runs on. 0: a person played.
        carry.magic = 0;
        no_limit    = carry.seconds == 0;
        seconds     = no_limit ? seconds : carry.seconds;
    }
    if (no_limit) {
        rct_autotest_person();
        return;
    }
    limit_at = esp_timer_get_time() + (int64_t)seconds * 1000000;
    ESP_LOGI(TAG, "Time limit %u s; a key ends it", seconds);
    if (guard != NULL) {
        esp_timer_stop(guard);
        esp_timer_start_once(guard, (uint64_t)(seconds + 60) * 1000000);
    }
    const esp_timer_create_args_t args = {.callback = limit_reached, .name = "rct-limit"};
    if (esp_timer_create(&args, &limit) == ESP_OK) {
        esp_timer_start_once(limit, (uint64_t)seconds * 1000000);
    }
}

void rct_autotest_person(void) {
    if (person) {
        return;
    }
    person = true;
    if (guard != NULL) {
        esp_timer_stop(guard);
    }
    ESP_LOGI(TAG, "A person plays: no time limit");
}

#else

void rct_autotest_person(void) {
}

void rct_autotest_carry(void) {
}

bool rct_autotest_carried(void) {
    return false;
}

#endif
