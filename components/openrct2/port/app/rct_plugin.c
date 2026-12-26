// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The loader of the engine. OpenRCT2 is 5 to 6 MB of code, an app in flash
// can be 3.2 MB: so the engine is a file on the SD card (rct.plg), a raw
// image linked to run at the address of rct_plugin_area, with the app's own
// functions at their fixed addresses (plugin/plugin.ld, link_plugin.py).
// Loading is a copy, a cache sync and the engine's constructors. The image's
// head names the app build it was linked against: with any other it would
// call into the wrong places, so it is refused.
// After tanmatsu-scummvm's port/tanmatsu_plugins.cpp.

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_plugin_head.h"
#include "rct_tanmatsu.h"
#include "tpk_crashlog.h"

static const char TAG[] = "rct-plugin";

// Code, data and .bss of the engine. In PSRAM, which the ESP32-P4 can run
// code from. link_plugin.py reads the address and the size from the app's
// ELF file.
EXT_RAM_BSS_ATTR __attribute__((aligned(128))) uint8_t rct_plugin_area[RCT_PLUGIN_AREA_KB * 1024];

typedef struct {
    const char*  path;
    char*        error;
    size_t       error_size;
    bool         ok;
    TaskHandle_t waiter;
} load_job_t;

// libgcc's record of one set of unwind tables (unwind-dw2-fde.h), as
// ESP-IDF's startup.c declares it for the app's own.
struct object {
    long placeholder[10];
};
void __register_frame_info(const void* begin, struct object* ob);

static const rct_plugin_head_t* head(void) {
    return (const rct_plugin_head_t*)rct_plugin_area;
}

static bool load(load_job_t* job) {
    FILE* f = fopen(job->path, "rb");
    if (f == NULL) {
        snprintf(job->error, job->error_size, "The engine is missing:\n%s\n\nInstall the app again from the app repository,\nor copy rct.plg of this release to the folder\n%s",
                 job->path, RCT_FOLDER);
        return false;
    }
    // No buffer of the C library between the card and the area.
    setvbuf(f, NULL, _IONBF, 0);
    rct_plugin_head_t h;
    char              sha[65];
    esp_app_get_elf_sha256(sha, sizeof(sha));
    const bool head_ok = fread(&h, 1, sizeof(h), f) == sizeof(h) && h.magic == RCT_PLUGIN_MAGIC &&
                         h.head_version == RCT_PLUGIN_HEAD_VERSION;
    // ESP-IDF gives the first CONFIG_APP_RETRIEVE_LEN_ELF_SHA characters (9
    // by default): those are compared.
    if (!head_ok || strlen(sha) < 8 || strncmp(h.app_elf_sha256, sha, strlen(sha)) != 0) {
        ESP_LOGE(TAG, "%s is of app %.16s, this app is %.16s", job->path, head_ok ? h.app_elf_sha256 : "(no plugin)", sha);
        snprintf(job->error, job->error_size,
                 "The engine file does not belong to this app:\n%s\n\nInstall the app again from the app repository,\nor copy "
                 "rct.plg of the same release as the app to the folder\n%s",
                 job->path, RCT_FOLDER);
        fclose(f);
        return false;
    }
    const size_t file_size = h.file_end - h.link_address;
    const size_t mem_size  = h.end - h.link_address;
    if (h.link_address != (uint32_t)rct_plugin_area || mem_size > sizeof(rct_plugin_area) || file_size > mem_size) {
        ESP_LOGE(TAG, "%s: linked at 0x%08x with %u bytes, the area is at %p with %u", job->path, (unsigned)h.link_address,
                 (unsigned)mem_size, rct_plugin_area, (unsigned)sizeof(rct_plugin_area));
        snprintf(job->error, job->error_size, "The engine file does not fit this app:\n%s", job->path);
        fclose(f);
        return false;
    }
    const int64_t t0 = esp_timer_get_time();
    rewind(f);
    size_t got = 0;
    while (got < file_size) {
        const size_t want = file_size - got < 256 * 1024 ? file_size - got : 256 * 1024;
        const size_t n    = fread(rct_plugin_area + got, 1, want, f);
        if (n == 0) {
            break;
        }
        got += n;
        tpk_crashlog_progress();
        rct_screen_progress("Loading the game...", NULL, (unsigned)(got * 100 / file_size));
    }
    fclose(f);
    if (got != file_size) {
        snprintf(job->error, job->error_size, "The engine file could not be read:\n%s", job->path);
        memset(rct_plugin_area, 0, sizeof(rct_plugin_head_t));
        return false;
    }
    memset(rct_plugin_area + file_size, 0, mem_size - file_size);
    // The code went in through the data cache: write it out to PSRAM, and
    // drop whatever the instruction cache has of these addresses. Through
    // esp_cache_msync(), which holds the lock that the SD card driver uses
    // too. The size is rounded up to 128 bytes, which fits either L2 cache
    // line.
    const size_t sync_size = (mem_size + 127) & ~(size_t)127;
    __asm__ volatile("fence rw, rw" ::: "memory");
    if (esp_cache_msync(rct_plugin_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA) != ESP_OK ||
        esp_cache_msync(rct_plugin_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST) != ESP_OK) {
        snprintf(job->error, job->error_size, "The engine could not be made ready (cache sync).");
        memset(rct_plugin_area, 0, sizeof(rct_plugin_head_t));
        return false;
    }
    __asm__ volatile("fence.i" ::: "memory");
    ESP_LOGI(TAG, "%s: %u bytes in %u ms, %u bytes with .bss, area %u", job->path, (unsigned)file_size,
             (unsigned)((esp_timer_get_time() - t0) / 1000), (unsigned)mem_size, (unsigned)sizeof(rct_plugin_area));
    return true;
}

static void load_task(void* arg) {
    load_job_t* job = arg;
    job->ok         = load(job);
    xTaskNotifyGive(job->waiter);
    vTaskDelete(NULL);
}

bool rct_plugin_load(const char* path, char* error, size_t error_size) {
    // On a stack in internal RAM, as tanmatsu-scummvm does it: the caller's
    // stack is in PSRAM, the memory whose cache is synced here.
    load_job_t job = {path, error, error_size, false, xTaskGetCurrentTaskHandle()};
    if (xTaskCreatePinnedToCore(load_task, "rct-load", 8192, &job, 5, NULL, 0) != pdPASS) {
        snprintf(error, error_size, "Not enough memory to load the game.");
        return false;
    }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (!job.ok) {
        return false;
    }
    // An exception that passes through the engine's code needs its unwind
    // tables; the app's own were registered at start-up.
    static struct object tables;
    __register_frame_info(head()->eh_frame, &tables);
    const int64_t t0 = esp_timer_get_time();
    unsigned      n  = 0;
    for (const rct_plugin_func_t* c = head()->ctors; c < head()->ctors_end; c++, n++) {
        (*c)();
    }
    ESP_LOGI(TAG, "%u constructors in %u ms", n, (unsigned)((esp_timer_get_time() - t0) / 1000));
    return true;
}

int rct_plugin_run(void) {
    return head()->entry();
}
