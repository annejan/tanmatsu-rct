// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the app (in flash) gives the engine (a plugin in PSRAM). The engine
// includes no ESP-IDF header: everything of the badge is behind these calls.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RCT_IN_SCANCODE,  // code: the BSP's scancode, with its release bit
    RCT_IN_SPACE_L,   // code: 1 is down. The three keys below the space bar
    RCT_IN_SPACE_M,
    RCT_IN_SPACE_R,
    RCT_IN_POWER,
    RCT_IN_MOUSE,  // dx, dy, wheel, buttons (1 left, 2 right, 4 middle), changed
};

typedef struct {
    int64_t  t;  // microseconds since start
    uint32_t code;
    int16_t  dx, dy;
    int8_t   wheel;
    uint8_t  buttons, changed;
    uint8_t  kind;
} rct_input_t;

// The next input event; false when there is none.
bool rct_host_input(rct_input_t* out);

// One line to the log on the card.
void    rct_host_log(const char* line);
int64_t rct_host_time_us(void);
void    rct_host_sleep_ms(unsigned ms);
// "Still at work": holds off the stall record during long steps.
void    rct_host_alive(void);
int*    rct_host_errno(void);
void    rct_host_memory(unsigned* psram_free, unsigned* psram_block, unsigned* internal_free);
// Memory from PSRAM, for the sprite cache.
void*   rct_host_alloc(size_t bytes);

// The picture: 8 bits a pixel with a palette of 256 colours (red, green,
// blue, one unused byte each).
bool rct_host_video_start(int width, int height);
void rct_host_palette(const uint8_t* rgbx, int first, int count);
void rct_host_present(const uint8_t* bits, int pitch);
// The conversion of a picture to the panel's colours on one core or on two.
void rct_host_convert_cores(int cores);
// The pointer: 32x32, one bit a pixel, as SDL_CreateCursor() takes it
// (data 1 with mask 1 is black, data 0 with mask 1 white). NULL hides it.
void rct_host_cursor_shape(const uint8_t* data, const uint8_t* mask, int hot_x, int hot_y);
void rct_host_cursor_at(int x, int y);
// Debug builds: a line of the test script for the engine ("save <name>",
// "load <file>"; port/app/rct_script.c). False: there is none.
bool rct_host_command(char* line, size_t size);
// Counts for the heartbeat line.
// For one picture: the game updates before it, their time, the drawing time.
void rct_host_frame_stats(unsigned updates, unsigned update_us, unsigned draw_us);

// Two cores: work(arg, 1) runs on the other core and work(arg, 0) here;
// returns when both are done (port/app/rct_pair.c). Not from two tasks at once.
void rct_host_both(void (*work)(void* arg, int part), void* arg);
// 1 in the task that runs part 1, else 0.
int  rct_host_pair_self(void);

// The engine's entry (port/plugin/rct_entry.cpp), named in the plugin's head.
int rct_engine_main(void);

#ifdef __cplusplus
}
#endif
