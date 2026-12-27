// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The game's task on the badge: unpacks the archives on the card, looks for
// the game data, loads the engine (rct_plugin.c) and runs it. Around it: a
// heartbeat line every 10 s, the small services that the engine asks of the
// app (rct_host.h), and the way back to the launcher.
// From tanmatsu-settlers2's s2_tanmatsu.cpp.

#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/power.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pthread.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_host.h"
#include "rct_mixer.h"
#include "rct_tanmatsu.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"
#include "unpack.h"

static const char TAG[] = "rct";

// The engine was written for a PC's stack: 8 MB there. Paths of 260 bytes
// and a few nested loaders are the deepest it goes.
#define GAME_STACK    (256 * 1024)
#define QUIT_TIMEOUT  10000000

static TaskHandle_t game_task;
static rct_fatal_fn show_fatal;
static uint32_t     frame_tick_us, frame_draw_us, frame_count, frame_updates;

// ---- What the engine asks of the app (rct_host.h) ----

// The engine reads every park and every track design once to make its
// lists (a minute for RollerCoaster Tycoon Classic's 139 parks): the start
// screen says so, with a bar.
void rct_host_loading(const char* what, unsigned done, unsigned total) {
    static int64_t last;
    // A list of 2,144 objects takes 25 minutes on the badge with no picture
    // drawn: this is the progress that the stall detector waits for.
    tpk_crashlog_progress();
    if (rct_video_ready() || total == 0) {
        return;
    }
    const int64_t now = esp_timer_get_time();
    if (done < total && now - last < 500000) {
        return;
    }
    last = now;
    if (done >= total) {
        rct_screen_show("Loading the park...", "Power button: leave the game");
    } else {
        char name[64];
        snprintf(name, sizeof(name), "%s: %u of %u", what, done, total);
        const bool park = strncmp(what, "objects of", 10) == 0;
        rct_screen_progress(park ? "Loading the park. The first time it takes some minutes: its pictures are copied to a cache."
                                 : "Reading the game's files. This is done once and takes a minute or two.",
                            name, done * 100 / total);
    }
    rct_screen_end();
}

void rct_host_log(const char* line) {
    ESP_LOGI("openrct2", "%s", line);
    // The sprite store says this before it gives up: the line must reach the card.
    if (strncmp(line, "rct_store:", 10) == 0) {
        tpk_sdlog_flush();
    }
}

int64_t rct_host_time_us(void) {
    return esp_timer_get_time();
}

void rct_host_sleep_ms(unsigned ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

void rct_host_alive(void) {
    tpk_crashlog_progress();
}

int* rct_host_errno(void) {
    return &errno;
}

void rct_host_memory(unsigned* psram_free, unsigned* psram_block, unsigned* internal_free) {
    *psram_free    = (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    *psram_block   = (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    *internal_free = (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
}

void* rct_host_alloc(size_t bytes) {
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void rct_host_frame_stats(unsigned updates, unsigned tick_us, unsigned draw_us) {
    frame_updates += updates;
    frame_tick_us += tick_us;
    frame_draw_us += draw_us;
    frame_count++;
    rct_audio_volume_save();  // on the game's task: the card may make it wait
}

// ---- The app ----

static void alloc_failed(size_t size, uint32_t caps, const char* function) {
    static int64_t window_us;
    static int     lines;
    const int64_t  now = esp_timer_get_time();
    if (now - window_us > 1000000) {
        window_us = now;
        lines     = 0;
    }
    if (++lines > 5) {
        return;
    }
    ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free, PSRAM %u free (block %u)",
             (unsigned)size, (unsigned)caps, function ? function : "?", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

static void fatal(const char* text) {
    tpk_crashlog_pause(true);
    tpk_sdlog_flush();
    rct_input_stop();
    show_fatal(text);
    rct_tanmatsu_quit();
}

// The folder with the game's files: RCT_GAME_DIR, or a folder in it that
// data.txt names (one word, like "rct2"), for a second edition of the game
// on the same card. A name without game files in it is not used.
const char* rct_host_data_dir(void) {
    static char dir[64];
    if (dir[0] == 0) {
        strcpy(dir, RCT_GAME_DIR);
        FILE* f = fopen(RCT_GAME_DIR "/data.txt", "r");
        if (f != NULL) {
            char name[24] = "";
            if (fscanf(f, "%23s", name) == 1) {
                bool plain = name[0] != 0;
                for (const char* c = name; *c != 0; c++) {
                    plain = plain && ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == '_');
                }
                char probe[96];
                snprintf(probe, sizeof(probe), RCT_GAME_DIR "/%s/Data/g1.dat", name);
                struct stat st;
                if (plain && stat(probe, &st) == 0) {
                    snprintf(dir, sizeof(dir), RCT_GAME_DIR "/%s", name);
                    ESP_LOGI(TAG, "The game's files: %s (data.txt)", dir);
                } else {
                    ESP_LOGW(TAG, "data.txt names \"%s\", which has no Data/g1.dat: %s is used", name, dir);
                }
            }
            fclose(f);
        }
    }
    return dir;
}

static bool exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void unpack_progress(const char* name, unsigned percent) {
    static int64_t last;
    tpk_crashlog_progress();
    const int64_t now = esp_timer_get_time();
    if (now - last < 250000 && percent < 100) {
        return;
    }
    last = now;
    rct_screen_progress("Unpacking files on the SD card. This is done once and takes some minutes.", name, percent);
}

// True when RCT_GAME_DIR/openrct2 is the data of this build of the app.
static bool data_is_current(void) {
    char  have[32] = "";
    FILE* f        = fopen(RCT_GAME_DIR "/openrct2/version.txt", "r");
    if (f != NULL) {
        if (fscanf(f, "%31s", have) != 1) {
            have[0] = 0;
        }
        fclose(f);
    }
    return strcmp(have, RCT_DATA_VERSION) == 0;
}

static bool copy_file(const char* from, const char* to) {
    FILE* in  = fopen(from, "rb");
    FILE* out = in != NULL ? fopen(to, "wb") : NULL;
    bool  ok  = out != NULL;
    if (ok) {
        static char block[4096];
        size_t      n;
        while ((n = fread(block, 1, sizeof(block), in)) > 0) {
            ok = ok && fwrite(block, 1, n, out) == n;
        }
        ok = ok && !ferror(in);
    }
    if (out != NULL) {
        ok = fclose(out) == 0 && ok;
    }
    if (in != NULL) {
        fclose(in);
    }
    if (!ok && out != NULL) {
        unlink(to);
    }
    return ok;
}

// The list of OpenRCT2's objects comes with them (openrct2/objects.idx, made
// on a PC): the engine needs minutes for it on the badge. It reads the list
// in the user folder, and makes its own there when the object folder is
// not the one that the list was made for.
static void prepare_object_list(bool fresh) {
    char user[96], list[112];
    snprintf(user, sizeof(user), "%s/user", rct_host_data_dir());
    snprintf(list, sizeof(list), "%s/objects.idx", user);
    // fresh: the objects were unpacked at this start, so an older list is
    // not theirs.
    if ((exists(list) && !fresh) || !exists(RCT_GAME_DIR "/openrct2/objects.idx")) {
        return;
    }
    mkdir(user, 0777);
    const bool ok = copy_file(RCT_GAME_DIR "/openrct2/objects.idx", list);
    ESP_LOGI(TAG, "The list of objects that came with OpenRCT2's data: %s", ok ? "copied to the user folder" : "could not be copied");
}

#ifndef RCT_RELEASE
// A test's way to a card as a new player has it, without a card reader:
// with a file fresh.txt in the game's folder, OpenRCT2's data and what the
// app made from the files (the lists, the sprite cache) get another name
// (*.wasN). Nothing is deleted, and the game's files and the saved parks
// stay.
static void test_fresh_card(void) {
    if (!exists(RCT_GAME_DIR "/fresh.txt")) {
        return;
    }
    static char paths[6][112];
    snprintf(paths[0], sizeof(paths[0]), RCT_GAME_DIR "/openrct2");
    const char* const made[] = {"objects.idx", "tracks.idx", "scenarios.idx", "sprites.pak", "sprites.pak.idx"};
    for (size_t i = 0; i < 5; i++) {
        snprintf(paths[i + 1], sizeof(paths[0]), "%s/user/%s", rct_host_data_dir(), made[i]);
    }
    for (size_t i = 0; i < 6; i++) {
        char to[128];
        for (int n = 1; n < 100 && exists(paths[i]); n++) {
            snprintf(to, sizeof(to), "%.111s.was%d", paths[i], n);
            if (!exists(to)) {
                const int err = rename(paths[i], to) == 0 ? 0 : errno;
                ESP_LOGI(TAG, "fresh.txt: %s -> %s: %s", paths[i], to, err == 0 ? "done" : strerror(err));
                break;
            }
        }
    }
    unlink(RCT_GAME_DIR "/fresh.txt.done");
    rename(RCT_GAME_DIR "/fresh.txt", RCT_GAME_DIR "/fresh.txt.done");
}

// The way back from fresh.txt, with a file restore.txt: each *.wasN (the
// highest N) gets its own name again, and what has that name now becomes
// *.badN. For a test that died before the card was whole again.
static void test_restore_card(void) {
    if (!exists(RCT_GAME_DIR "/restore.txt")) {
        return;
    }
    static char paths[6][112];
    snprintf(paths[0], sizeof(paths[0]), RCT_GAME_DIR "/openrct2");
    const char* const made[] = {"objects.idx", "tracks.idx", "scenarios.idx", "sprites.pak", "sprites.pak.idx"};
    for (size_t i = 0; i < 5; i++) {
        snprintf(paths[i + 1], sizeof(paths[0]), "%s/user/%s", rct_host_data_dir(), made[i]);
    }
    for (size_t i = 0; i < 6; i++) {
        char was[128], bad[128];
        for (int n = 99; n >= 1; n--) {
            snprintf(was, sizeof(was), "%.111s.was%d", paths[i], n);
            if (!exists(was)) {
                continue;
            }
            int err = 0;
            if (exists(paths[i])) {
                for (int m = 1; m < 100; m++) {
                    snprintf(bad, sizeof(bad), "%.111s.bad%d", paths[i], m);
                    if (!exists(bad)) {
                        err = rename(paths[i], bad) == 0 ? 0 : errno;
                        break;
                    }
                }
            }
            if (err == 0) {
                err = rename(was, paths[i]) == 0 ? 0 : errno;
            }
            ESP_LOGI(TAG, "restore.txt: %s -> %s: %s", was, paths[i], err == 0 ? "done" : strerror(err));
            // The folder that comes back is the same data without the
            // number: with it, the app does not unpack over it again.
            if (err == 0 && i == 0) {
                FILE* f = fopen(RCT_GAME_DIR "/openrct2/version.txt", "w");
                if (f != NULL) {
                    fputs(RCT_DATA_VERSION "\n", f);
                    fclose(f);
                }
            }
            break;
        }
    }
    unlink(RCT_GAME_DIR "/restore.txt.done");
    rename(RCT_GAME_DIR "/restore.txt", RCT_GAME_DIR "/restore.txt.done");
}
#endif

static void prepare_files(void) {
#ifndef RCT_RELEASE
    test_restore_card();
    test_fresh_card();
#endif
    // OpenRCT2's own data. The archive that came with the app stays where
    // the app repository put it, and is unpacked when the card has another
    // version of the data or none; version.txt is the last file in it, so an
    // unpacking that was cut short is done again. A copy that the player put
    // in the game's folder is unpacked like every archive there.
    mkdir(RCT_GAME_DIR, 0777);
    int  unpacked = 0;
    bool fresh    = false;
    if (data_is_current()) {
        if (exists(RCT_GAME_DIR "/" RCT_DATA_ARCHIVE)) {
            unlink(RCT_GAME_DIR "/" RCT_DATA_ARCHIVE ".done");
            rename(RCT_GAME_DIR "/" RCT_DATA_ARCHIVE, RCT_GAME_DIR "/" RCT_DATA_ARCHIVE ".done");
        }
    } else if (exists(RCT_GAME_DIR "/" RCT_DATA_ARCHIVE)) {
        fresh = true;
    } else if (exists(RCT_STORE_DIR "/" RCT_DATA_ARCHIVE)) {
        fresh    = true;
        unpacked = rct_unpack_archive_kept(RCT_STORE_DIR, RCT_DATA_ARCHIVE, RCT_GAME_DIR, unpack_progress) ? 1 : -1;
    }
    if (unpacked >= 0) {
        const int more = rct_unpack_archives(RCT_GAME_DIR, unpack_progress);
        unpacked       = more < 0 ? more : unpacked + more;
    }
    if (unpacked < 0) {
        static char text[320];
        snprintf(text, sizeof(text),
                 "The files on the SD card could not be unpacked:\n%s\n\n"
                 "Is there enough free space on the card? The next start tries it again.",
                 rct_unpack_error());
        fatal(text);
    }
    if (unpacked > 0) {
        ESP_LOGI(TAG, "Unpacked %d archives", unpacked);
        rct_screen_show("Loading...", "Power button: leave the game");
    }
    // What a new player meets first: say which files are not there, and
    // where each comes from.
    static char game_paths[3][96], game_what[3][96];
    const char* dir = rct_host_data_dir();
    snprintf(game_paths[0], sizeof(game_paths[0]), "%s/Data/g1.dat", dir);
    snprintf(game_paths[1], sizeof(game_paths[1]), "%s/ObjData", dir);
    snprintf(game_paths[2], sizeof(game_paths[2]), "%s/Scenarios", dir);
    snprintf(game_what[0], sizeof(game_what[0]), "%s/Data/g1.dat", dir + strlen(RCT_SD_MOUNT));
    snprintf(game_what[1], sizeof(game_what[1]), "%s/ObjData/   (the objects)", dir + strlen(RCT_SD_MOUNT));
    snprintf(game_what[2], sizeof(game_what[2]), "%s/Scenarios/ (the parks)", dir + strlen(RCT_SD_MOUNT));
    const struct {
        const char* path;
        const char* what;
    } game[] = {
        {game_paths[0], game_what[0]},
        {game_paths[1], game_what[1]},
        {game_paths[2], game_what[2]},
    }, engine[] = {
        {RCT_GAME_DIR "/openrct2/g2.dat", RCT_FOLDER "/openrct2/g2.dat"},
        {RCT_GAME_DIR "/openrct2/language/en-GB.txt", RCT_FOLDER "/openrct2/language/"},
        {RCT_GAME_DIR "/openrct2/object", RCT_FOLDER "/openrct2/object/"},
    };
    static char text[640];
    size_t      n       = 0;
    bool        missing = false;
    for (size_t i = 0; i < sizeof(game) / sizeof(game[0]); i++) {
        if (!exists(game[i].path)) {
            if (!missing) {
                n += (size_t)snprintf(text + n, sizeof(text) - n, "Game files are missing on the SD card:\n");
            }
            missing = true;
            n      += (size_t)snprintf(text + n, sizeof(text) - n, "  %s\n", game[i].what);
        }
    }
    if (missing) {
        snprintf(text + n, sizeof(text) - n,
                 "\nThey come from your own RollerCoaster Tycoon 2 (its folders Data, ObjData and Scenarios) or "
                 "RollerCoaster Tycoon Classic (its folder Assets). The app has no game files of its own.\n"
                 "The README says which file goes where:\nhttps://github.com/annejan/tanmatsu-rct");
        fatal(text);
    }
    for (size_t i = 0; i < sizeof(engine) / sizeof(engine[0]); i++) {
        if (!exists(engine[i].path)) {
            if (!missing) {
                n += (size_t)snprintf(text + n, sizeof(text) - n, "Files of OpenRCT2 are missing on the SD card:\n");
            }
            missing = true;
            n      += (size_t)snprintf(text + n, sizeof(text) - n, "  %s\n", engine[i].what);
        }
    }
    if (missing) {
        snprintf(text + n, sizeof(text) - n,
                 "\nThey come with the app, in " RCT_DATA_ARCHIVE ". Install the app again from the app repository, or\n"
                 "copy that file from the app's release page to the folder " RCT_FOLDER " on the SD card:\n"
                 "https://github.com/annejan/tanmatsu-rct/releases");
        fatal(text);
    }
    mkdir(RCT_GAME_DIR "/user", 0777);
    static char user[96];
    snprintf(user, sizeof(user), "%s/user", dir);
    mkdir(user, 0777);
    prepare_object_list(fresh);
}

#ifndef RCT_RELEASE
static void heartbeat_task(void* arg) {
    (void)arg;
    int64_t last = esp_timer_get_time();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        const int64_t now     = esp_timer_get_time();
        const float   seconds = (float)(now - last) / 1e6f;
        last                  = now;
        rct_video_stats_t v;
        rct_video_take_stats(&v);
        const uint32_t n     = frame_count ? frame_count : 1;
        const uint32_t ticks = frame_tick_us, draws = frame_draw_us, updates = frame_updates;
        frame_tick_us = frame_draw_us = frame_count = frame_updates = 0;
        ESP_LOGI(TAG,
                 "alive: %.1f pictures/s, %.1f game updates/s (40 is full speed); ms: one update %.1f, engine draw %.1f a "
                 "picture, to the panel's colours %.1f, wait for the panel %.1f; longest gap %u ms",
                 (double)(v.pictures / seconds), (double)(updates / seconds),
                 (double)(ticks / 1e3f / (updates ? updates : 1)), (double)(draws / 1e3f / n),
                 (double)(v.pictures ? v.convert_us / 1e3f / v.pictures : 0.0f),
                 (double)(v.pictures ? v.wait_us / 1e3f / v.pictures : 0.0f), (unsigned)(v.between_us / 1000));
        ESP_LOGI(TAG, "alive: internal %u free (lowest %u), PSRAM %u free (block %u, lowest %u); stack left: game %u, second painter %u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
                 game_task != NULL ? (unsigned)uxTaskGetStackHighWaterMark(game_task) : 0u, rct_pair_stack_left());
        rct_mix_stats_t m;
        rct_mix_stats(&m);
        ESP_LOGI(TAG,
                 "alive: sound: peak %d of 32767 (%u cut off), channels %u, music files %u (opened %u, used again %u; lowest ring %d of %u frames, %u empty "
                 "blocks), effects played %u, loaded %u, waited %u, kept %u bytes, refused %u (%u files)",
                 m.peak, m.clipped, m.channels, m.streams, m.streams_opened, m.streams_reused, m.lowest_fill == 0xffffffffu ? -1 : (int)m.lowest_fill, m.ring_frames,
                 m.underruns, m.effects_played, m.effects_loaded, m.effects_late, m.cache_bytes, m.refused, m.refused_files);
        // Two lines: the log on the card cuts a long one short.
        ESP_LOGI(TAG,
                 "alive: sound's reader: ms a second: mixing %.1f, reading %.1f; longest step %u ms, opening a music file %u ms, moving in one %u "
                 "ms; stack left %u",
                 (double)(m.mix_us / 1e3f / seconds), (double)(m.feed_us / 1e3f / seconds), m.feed_longest_us / 1000, m.open_longest_us / 1000,
                 m.seek_longest_us / 1000,
                 rct_audio_stack_left());
        tpk_sdlog_sync();
    }
}
#endif

static void game_main(void* arg) {
    (void)arg;
    game_task = xTaskGetCurrentTaskHandle();
    // Threads that the engine or the C++ library start: a stack in PSRAM.
    esp_pthread_cfg_t cfg = esp_pthread_get_default_config();
    cfg.stack_size        = 64 * 1024;
    cfg.stack_alloc_caps  = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    cfg.pin_to_core       = 1;
    cfg.prio              = 4;
    cfg.inherit_cfg       = true;
    esp_pthread_set_cfg(&cfg);

    prepare_files();
    ESP_LOGI(TAG, "Loading the engine: PSRAM %u free (block %u)", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    tpk_sdlog_flush();
    static char error[320];
    // The engine that came with the app from the app repository, or else
    // the one in the game's folder (a build from source). A file of another
    // build is refused by its head, and then the other place is tried.
    bool loaded = exists(RCT_PLUGIN_STORE) && rct_plugin_load(RCT_PLUGIN_STORE, error, sizeof(error));
    if (!loaded && (exists(RCT_PLUGIN) || error[0] == 0)) {
        loaded = rct_plugin_load(RCT_PLUGIN, error, sizeof(error));
    }
    if (!loaded) {
        fatal(error);
    }
    rct_screen_show("Loading the park...", "Power button: leave the game");
    // The text stays on the panel; its 768 KB go to the park that loads.
    rct_screen_end();
#ifndef RCT_RELEASE
    tpk_profiler_start(game_task, 0);  // the last minute, for port-kit/tools/profile_report.py
#endif
    rct_audio_start();
    ESP_LOGI(TAG, "Starting the engine");
    tpk_sdlog_flush();
    const int result = rct_plugin_run();
    ESP_LOGI(TAG, "The engine ended with %d", result);
    if (result != 0) {
        fatal("The game stopped on an error.\n\nThe log on the SD card says more:\n" RCT_FOLDER "/rct-log.txt");
    }
    rct_tanmatsu_quit();
}

static void leave_main(void* arg) {
    (void)arg;
    rct_tanmatsu_quit();
}

void rct_leave_now(void) {
    ESP_LOGW(TAG, "Leaving without the game");
    if (xTaskCreatePinnedToCore(leave_main, "rct-leave", 8192, NULL, 7, NULL, 1) != pdPASS) {
        bsp_device_restart_to_launcher();
    }
}

void rct_tanmatsu_start(rct_fatal_fn fatal_message) {
    show_fatal = fatal_message;
    heap_caps_register_failed_alloc_callback(alloc_failed);
    rct_input_start();
#ifndef RCT_RELEASE
    xTaskCreatePinnedToCore(heartbeat_task, "rct-heartbeat", 6144, NULL, 2, NULL, 1);
#endif
    tpk_crashlog_watch();
    if (xTaskCreatePinnedToCoreWithCaps(game_main, "rct-game", GAME_STACK, NULL, 5, NULL, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) !=
        pdPASS) {
        tpk_crashlog_pause(true);
        rct_input_stop();
        show_fatal("Not enough memory to start the game.");
    }
}

// Set before rct_tanmatsu_quit(): the end is a start of this same app (the
// launcher's choice of app stays in the RTC memory over esp_restart()).
static volatile bool restart_self;

static void restart_now(void* arg) {
    (void)arg;
    if (restart_self) {
        esp_restart();
    }
    bsp_device_restart_to_launcher();
}

void rct_host_open_park(const char* path) {
    ESP_LOGI(TAG, "Another park, by a restart of the app: %s", path);
    FILE* f = fopen(RCT_GAME_DIR "/user/next.txt", "w");
    if (f != NULL) {
        fprintf(f, "%s\n", path);
        fclose(f);
    } else {
        ESP_LOGE(TAG, "user/next.txt could not be written: the app will open what it opened last");
    }
#ifndef RCT_RELEASE
    rct_autotest_carry();
#endif
    restart_self = true;
    rct_tanmatsu_quit();
    for (;;) {
    }
}

void rct_tanmatsu_quit(void) {
    static atomic_flag quitting = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&quitting)) {
        for (;;) {
            vTaskDelay(portMAX_DELAY);
        }
    }
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "%s", restart_self ? "Starting the app again" : "Quitting to the launcher");
    // When a step below hangs, the badge still goes back.
    const esp_timer_create_args_t args  = {.callback = restart_now, .name = "rct-quit"};
    esp_timer_handle_t            timer = NULL;
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        esp_timer_start_once(timer, QUIT_TIMEOUT);
    }
    tpk_sdlog_flush();
#ifndef RCT_RELEASE
    tpk_profiler_stop(RCT_GAME_DIR "/rct-profile.bin");
#endif
    // The game's task must not draw or read the card while the rest stops.
    if (game_task != NULL && game_task != xTaskGetCurrentTaskHandle()) {
        vTaskSuspend(game_task);
    }
    // Before the restart: a restart while the codec plays can leave the panel light blue.
    rct_audio_stop();
    rct_video_stop();
    rct_input_stop();
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    if (restart_self) {
        esp_restart();
    }
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

void __wrap_exit(int status) {
    ESP_LOGI(TAG, "exit(%d)", status);
    rct_tanmatsu_quit();
    for (;;) {
    }
}
