// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Input for the engine: a task takes the badge's keys from the BSP's queue
// and the USB mouse from the HID host, and puts both in one queue that the
// engine empties with rct_host_input(). From tanmatsu-settlers2's
// s2_input.cpp.

#include "bsp/input.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "rct_app.h"
#include "rct_host.h"
#include "usb_mouse.h"

static const char TAG[] = "rct-input";

#define PLACES 256
static QueueHandle_t          items;
static volatile TaskHandle_t  task;
static volatile bool          stopping;
static volatile bool          lost;
static volatile int           power_presses;

static void put(const rct_input_t* item) {
    if (xQueueSend(items, item, 0) != pdTRUE) {
        lost = true;
    }
}

static bool translate(const bsp_input_event_t* event, rct_input_t* item) {
    switch (event->type) {
        case INPUT_EVENT_TYPE_SCANCODE:
            item->kind = RCT_IN_SCANCODE;
            item->code = event->args_scancode.scancode;
            return true;
        case INPUT_EVENT_TYPE_NAVIGATION:
            item->code = event->args_navigation.state;
            switch (event->args_navigation.key) {
                case BSP_INPUT_NAVIGATION_KEY_SPACE_L: item->kind = RCT_IN_SPACE_L; return true;
                case BSP_INPUT_NAVIGATION_KEY_SPACE_M: item->kind = RCT_IN_SPACE_M; return true;
                case BSP_INPUT_NAVIGATION_KEY_SPACE_R: item->kind = RCT_IN_SPACE_R; return true;
                case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
                    if (event->args_navigation.state) {
                        rct_audio_volume_step(5);
                    }
                    return false;
                case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
                    if (event->args_navigation.state) {
                        rct_audio_volume_step(-5);
                    }
                    return false;
                default: return false;
            }
        case INPUT_EVENT_TYPE_ACTION:
            item->kind = RCT_IN_POWER;
            return event->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event->args_action.state;
        default: return false;
    }
}

static void input_task(void* arg) {
    const QueueHandle_t source = (QueueHandle_t)arg;
    int                 move_x = 0, move_y = 0;  // of the mouse, not in the queue yet
    while (!stopping) {
        bsp_input_event_t event;
        const bool        got  = xQueueReceive(source, &event, pdMS_TO_TICKS(8)) == pdTRUE;
        rct_input_t       item = {0};
        item.t                 = esp_timer_get_time();
        if (got && translate(&event, &item)) {
            rct_autotest_person();
            // The first press asks the game to end; the second one does not
            // wait for a game that no longer listens.
            if (item.kind == RCT_IN_POWER && ++power_presses > 1) {
                rct_leave_now();
            }
            put(&item);
        }
        int     dx, dy, wheel;
        uint8_t buttons, changed;
        if (usb_mouse_poll(&dx, &dy, &wheel, &buttons, &changed)) {
            static uint8_t last_buttons;
            move_x += dx;
            move_y += dy;
            if (changed != 0 || wheel != 0 || buttons != last_buttons || uxQueueSpacesAvailable(items) > PLACES / 2) {
                item.kind    = RCT_IN_MOUSE;
                item.dx      = (int16_t)move_x;
                item.dy      = (int16_t)move_y;
                item.wheel   = (int8_t)wheel;
                item.buttons = last_buttons = buttons;
                item.changed                = changed;
                if (changed != 0) {
                    rct_autotest_person();
                }
                put(&item);
                move_x = move_y = 0;
            }
        }
    }
    task = NULL;
    vTaskDelete(NULL);
}

void rct_input_start(void) {
    QueueHandle_t source = NULL;
    if (bsp_input_get_queue(&source) != ESP_OK || source == NULL) {
        ESP_LOGE(TAG, "No input queue");
        return;
    }
    items               = xQueueCreateWithCaps(PLACES, sizeof(rct_input_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    TaskHandle_t handle = NULL;
    if (items == NULL || xTaskCreatePinnedToCore(input_task, "rct-input", 3072, source, 6, &handle, 1) != pdPASS) {
        ESP_LOGE(TAG, "The input task did not start");
        return;
    }
    task = handle;
    usb_mouse_start();
}

void rct_input_stop(void) {
    stopping = true;
    for (int i = 0; i < 20 && task != NULL; ++i) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// From the test script (rct_script.c): as an event of the keyboard or the mouse.
void rct_input_inject(const rct_input_t* item) {
    if (items != NULL) {
        put(item);
    }
}

bool rct_host_input(rct_input_t* out) {
    if (lost) {
        lost = false;
        ESP_LOGW(TAG, "Input events were lost");
    }
    return items != NULL && xQueueReceive(items, out, 0) == pdTRUE;
}
