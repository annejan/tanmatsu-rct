// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A second pair of hands on the other core: the engine paints a view in
// columns, and the palette conversion is rows; half of either can go to
// core 1 while the game's task (core 0) does the other half.

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "rct_app.h"

// Measured while a park scrolled: 2.3 KB of it used (the game's own task: 6.5 KB of its 256 KB).
#define PAIR_STACK (64 * 1024)

static const char TAG[] = "rct-pair";

static TaskHandle_t      helper;
static SemaphoreHandle_t go, done;
static bool              failed;
static void              (*job)(void* arg, int part);
static void*             job_arg;

static void helper_task(void* arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(go, portMAX_DELAY);
        job(job_arg, 1);
        xSemaphoreGive(done);
    }
}

static bool start(void) {
    if (helper != NULL) {
        return true;
    }
    if (failed) {
        return false;
    }
    go   = xSemaphoreCreateBinary();
    done = xSemaphoreCreateBinary();
    if (go == NULL || done == NULL ||
        xTaskCreatePinnedToCoreWithCaps(helper_task, "rct-pair", PAIR_STACK, NULL, 5, &helper, 1,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        ESP_LOGW(TAG, "No second task: one core paints");
        helper = NULL;
        failed = true;
        return false;
    }
    return true;
}

void rct_host_both(void (*work)(void* arg, int part), void* arg) {
    if (!start()) {
        work(arg, 0);
        return;
    }
    job     = work;
    job_arg = arg;
    xSemaphoreGive(go);
    work(arg, 0);
    xSemaphoreTake(done, portMAX_DELAY);
}

unsigned rct_pair_stack_left(void) {
    return helper != NULL ? (unsigned)uxTaskGetStackHighWaterMark(helper) : 0u;
}

int rct_host_pair_self(void) {
    return helper != NULL && xTaskGetCurrentTaskHandle() == helper;
}
