// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the files of port/app share.
#pragma once

#include "rct_host.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void rct_input_start(void);
void rct_input_stop(void);
// An event from the test script (rct_script.c), as one of the keyboard or the mouse.
void rct_input_inject(const rct_input_t* item);

// Back to the launcher on a task of its own (the power button's second press).
void rct_leave_now(void);
// Debug builds: the rest of the time limit goes along over a restart of the
// app for another park; true in main when this start is such a restart.
void rct_autotest_carry(void);
bool rct_autotest_carried(void);

// Loads the engine from `path` into the plugin area and runs its
// constructors. On failure: false, with a text for the player in `error`.
bool rct_plugin_load(const char* path, char* error, size_t error_size);
// Runs the loaded engine until the game ends; its return value.
int  rct_plugin_run(void);

// Pictures since the last call, and the time the app spent on them.
typedef struct {
    uint32_t pictures;
    uint32_t convert_us;  // 8 bits to the panel's colours, all pictures
    uint32_t wait_us;     // waiting for the panel to let go of a picture
    uint32_t between_us;  // the longest time between two pictures
} rct_video_stats_t;
void rct_video_take_stats(rct_video_stats_t* out);
void rct_video_stop(void);
// Writes the picture on the panel, at half size, as a PPM file.
bool rct_video_save(const char* path);
// The least that was ever free of the second painter's stack (rct_pair.c); 0 before it started.
unsigned rct_pair_stack_left(void);
// True from the game's first picture on.
bool rct_video_running(void);

// Debug builds (rct_autotest.c). A key or a mouse button: a person plays,
// no time limit.
void rct_autotest_person(void);

// Sound (rct_audio.c). The volume is the speaker's, 0 to 100, kept in
// user/volume.txt on the card.
void     rct_audio_start(void);
void     rct_audio_stop(void);
int      rct_audio_volume(void);
void     rct_audio_volume_step(int step);
void     rct_audio_volume_save(void);
unsigned rct_audio_stack_left(void);
// Debug builds: a tone of `hz` over the sound, 0 for none.
void rct_audio_tone(int hz);
// True once the engine draws: the start screen is gone.
bool rct_video_ready(void);
