// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Debug builds: a test with nobody at the badge. RCT_GAME_DIR/script.txt is
// read at the start (and renamed to script.done, so that a run after a crash
// does not repeat it). Its lines run one after the other from the first
// picture of the game on; mouse and key events go into the same queue as
// the real ones (rct_input.c):
//
//   wait <ms>
//   move <x> <y>                    the pointer to a place on the 800x480 picture
//   down <button>, up <button>      1 left, 2 right, 4 middle
//   click <x> <y>                   move, left button down, 120 ms, up
//   drag <button> <x1> <y1> <x2> <y2> <ms>
//   key <scancode in hex> <ms>      the keyboard's set-1 code, held for <ms>
//   volume <0 to 100>               the speaker's volume
//   tone <Hz>                       a test tone over the game's sound, 0 for none
//   shot <name>                     the picture to RCT_GAME_DIR/<name>.ppm, half size
//   mark <text>                     a line in the log, with the free memory
//   engine <text>                   a line for the engine (rct_host_command())
//   loop <n>                        the lines from here to "endloop", n times
//   power                           as the power button: the game ends by itself
//   end                             back to the launcher, without the game
//
// The time limit of rct_autotest.c stays the net under it.

#ifndef RCT_RELEASE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_host.h"
#include "rct_tanmatsu.h"
#include "tpk_sdlog.h"

static const char TAG[] = "rct-script";

#define SCRIPT_MAX 8192
static char*             script;
static char              engine_line[200];
static volatile bool     engine_waiting;
static SemaphoreHandle_t engine_lock;

bool rct_host_command(char* line, size_t size) {
    if (!engine_waiting || engine_lock == NULL) {
        return false;
    }
    xSemaphoreTake(engine_lock, portMAX_DELAY);
    snprintf(line, size, "%s", engine_line);
    engine_waiting = false;
    xSemaphoreGive(engine_lock);
    return true;
}

static void mouse(int dx, int dy, uint8_t buttons, uint8_t changed) {
    rct_input_t item = {0};
    item.t           = esp_timer_get_time();
    item.kind        = RCT_IN_MOUSE;
    item.dx          = (int16_t)dx;
    item.dy          = (int16_t)dy;
    item.buttons     = buttons;
    item.changed     = changed;
    rct_input_inject(&item);
}

static uint8_t held;

static void move_to(int x, int y) {
    // To the top left corner (the engine keeps the pointer on the picture), then to the place.
    mouse(-4000, -4000, held, 0);
    mouse(x, y, held, 0);
}

static void button(int which, bool down) {
    held = down ? (uint8_t)(held | which) : (uint8_t)(held & ~which);
    mouse(0, 0, held, (uint8_t)which);
}

static void pause_ms(int ms) {
    vTaskDelay(pdMS_TO_TICKS(ms > 0 ? ms : 1));
}

static void run_line(char* line) {
    int  a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
    char word[16] = "";
    if (sscanf(line, "%15s", word) != 1 || word[0] == '#') {
        return;
    }
    const char* rest = line + strspn(line, " \t");
    rest            += strlen(word);
    rest            += strspn(rest, " \t");
    if (strcmp(word, "wait") == 0 && sscanf(rest, "%d", &a) == 1) {
        pause_ms(a);
    } else if (strcmp(word, "move") == 0 && sscanf(rest, "%d %d", &a, &b) == 2) {
        move_to(a, b);
        pause_ms(60);
    } else if (strcmp(word, "down") == 0 && sscanf(rest, "%d", &a) == 1) {
        button(a, true);
        pause_ms(60);
    } else if (strcmp(word, "up") == 0 && sscanf(rest, "%d", &a) == 1) {
        button(a, false);
        pause_ms(60);
    } else if (strcmp(word, "click") == 0 && sscanf(rest, "%d %d", &a, &b) == 2) {
        move_to(a, b);
        pause_ms(150);
        button(1, true);
        pause_ms(120);
        button(1, false);
        pause_ms(150);
    } else if (strcmp(word, "drag") == 0 && sscanf(rest, "%d %d %d %d %d %d", &a, &b, &c, &d, &e, &f) == 6) {
        move_to(b, c);
        pause_ms(150);
        button(a, true);
        pause_ms(100);
        const int steps = f / 40 > 0 ? f / 40 : 1;
        int       x = b, y = c;
        for (int i = 1; i <= steps; i++) {
            const int nx = b + (d - b) * i / steps, ny = c + (e - c) * i / steps;
            mouse(nx - x, ny - y, held, 0);
            x = nx;
            y = ny;
            pause_ms(40);
        }
        button(a, false);
        pause_ms(100);
    } else if (strcmp(word, "key") == 0 && sscanf(rest, "%x %d", (unsigned*)&a, &b) == 2) {
        rct_input_t item = {0};
        item.kind        = RCT_IN_SCANCODE;
        item.t           = esp_timer_get_time();
        item.code        = (uint32_t)a;
        rct_input_inject(&item);
        pause_ms(b);
        item.t    = esp_timer_get_time();
        item.code = (uint32_t)a | 0x80;
        rct_input_inject(&item);
        pause_ms(60);
    } else if (strcmp(word, "shot") == 0 && rest[0] != '\0') {
        char path[96];
        snprintf(path, sizeof(path), RCT_GAME_DIR "/%.40s.ppm", rest);
        pause_ms(300);
        ESP_LOGI(TAG, "shot %s: %s", rest, rct_video_save(path) ? "saved" : "NOT saved");
    } else if (strcmp(word, "tone") == 0 && sscanf(rest, "%d", &a) == 1) {
        rct_audio_tone(a);
    } else if (strcmp(word, "volume") == 0 && sscanf(rest, "%d", &a) == 1) {
        rct_audio_volume_step(a - rct_audio_volume());
    } else if (strcmp(word, "mark") == 0) {
        ESP_LOGI(TAG, "mark %s: PSRAM %u free (block %u, lowest %u), internal %u", rest,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    } else if (strcmp(word, "engine") == 0 && rest[0] != '\0') {
        xSemaphoreTake(engine_lock, portMAX_DELAY);
        snprintf(engine_line, sizeof(engine_line), "%s", rest);
        engine_waiting = true;
        xSemaphoreGive(engine_lock);
        // Until the engine took it; a load of a park may follow.
        for (int i = 0; i < 3000 && engine_waiting; i++) {
            pause_ms(20);
        }
    } else if (strcmp(word, "power") == 0) {
        // As the power button: the engine ends the game by itself.
        rct_input_t item = {0};
        item.kind        = RCT_IN_POWER;
        item.t           = esp_timer_get_time();
        ESP_LOGI(TAG, "The power button, from the script");
        rct_input_inject(&item);
        pause_ms(100);
    } else if (strcmp(word, "end") == 0) {
        ESP_LOGI(TAG, "The script ends: leaving");
        tpk_sdlog_flush();
        rct_tanmatsu_quit();
    } else {
        ESP_LOGW(TAG, "Not understood: %s", line);
    }
}

// Runs the lines from `text` to its end or to "endloop"; returns where it stopped.
static char* run_block(char* text, bool run) {
    while (*text != '\0') {
        char* end  = text + strcspn(text, "\r\n");
        char* next = end + strspn(end, "\r\n");
        char  line[200];
        snprintf(line, sizeof(line), "%.*s", (int)(end - text), text);
        int times = 0;
        if (strncmp(line, "endloop", 7) == 0) {
            return next;
        }
        if (sscanf(line, "loop %d", &times) == 1) {
            char* after = next;
            for (int i = 0; i < (run ? times : 0); i++) {
                after = run_block(next, true);
            }
            if (!run || times <= 0) {
                after = run_block(next, false);
            }
            text = after;
            continue;
        }
        if (run) {
            run_line(line);
        }
        text = next;
    }
    return text;
}

static void script_task(void* arg) {
    (void)arg;
    rct_video_stats_t seen;
    // The first picture of the game: the park is loaded.
    while (!rct_video_running()) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    (void)seen;
    ESP_LOGI(TAG, "The first picture: the script starts");
    run_block(script, true);
    ESP_LOGI(TAG, "The script is done");
    tpk_sdlog_flush();
    vTaskDelete(NULL);
}

void rct_script_load(void) {
    // script.txt, or else script2.txt and then script3.txt: a test that
    // changes the park goes on in the next file after the app's restart.
    static const char* const names[] = {RCT_GAME_DIR "/script.txt", RCT_GAME_DIR "/script2.txt", RCT_GAME_DIR "/script3.txt"};
    const char*              name    = NULL;
    FILE*                    f       = NULL;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]) && f == NULL; i++) {
        name = names[i];
        f    = fopen(name, "r");
    }
    if (f == NULL) {
        return;
    }
    script = heap_caps_calloc(1, SCRIPT_MAX, MALLOC_CAP_SPIRAM);
    if (script != NULL) {
        const size_t n = fread(script, 1, SCRIPT_MAX - 1, f);
        script[n]      = '\0';
    }
    fclose(f);
    remove(RCT_GAME_DIR "/script.done");
    rename(name, RCT_GAME_DIR "/script.done");
    ESP_LOGI(TAG, "%s", name);
    engine_lock = xSemaphoreCreateMutex();
    if (script == NULL || engine_lock == NULL
        || xTaskCreatePinnedToCore(script_task, "rct-script", 6144, NULL, 5, NULL, 1) != pdPASS) {
        ESP_LOGE(TAG, "The script did not start");
        return;
    }
    ESP_LOGI(TAG, "A script of %u bytes waits for the first picture", (unsigned)strlen(script));
}

#else

#include <stdbool.h>
#include <stddef.h>

bool rct_host_command(char* line, size_t size) {
    (void)line;
    (void)size;
    return false;
}

#endif
