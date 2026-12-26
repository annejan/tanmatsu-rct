// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RollerCoaster Tycoon 2 on the Tanmatsu: what main/ and port/app share.
// From tanmatsu-settlers2's s2_tanmatsu.h.
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RCT_SD_MOUNT "/sd"
// The game's folder as the player sees it on the card.
#define RCT_FOLDER   "/rct"
#define RCT_GAME_DIR RCT_SD_MOUNT RCT_FOLDER
// The engine: too large for the app's place in flash, so it is a file that
// the app loads into PSRAM (port/app/rct_plugin.c).
#define RCT_PLUGIN   RCT_GAME_DIR "/rct.plg"
// The same file where the app repository installs it, with the app. This
// one is tried first.
#define RCT_STORE_DIR    RCT_SD_MOUNT "/apps/com.annejan.rct"
#define RCT_PLUGIN_STORE RCT_STORE_DIR "/rct.plg"
// OpenRCT2's own data (g2.dat, the texts, the objects and a list of them),
// made by tools/make-openrct2-data.py: the app repository puts the archive
// in RCT_STORE_DIR with the app, a player may put it in RCT_GAME_DIR. It is
// unpacked to RCT_GAME_DIR/openrct2 when that folder's version.txt is not
// RCT_DATA_VERSION, which is DATA_VERSION of the tool.
#define RCT_DATA_ARCHIVE "rct-openrct2.tgz"
#define RCT_DATA_VERSION "0.3.5.1-1"

// Shows a message and goes back to the launcher. Does not return.
typedef void (*rct_fatal_fn)(const char* message);

// Starts the game on a task of its own and returns at once. The task unpacks
// the *.tgz files in RCT_GAME_DIR, looks for the game data, loads the engine
// and runs it. The game's end, exit() and the power button lead to the
// launcher.
void rct_tanmatsu_start(rct_fatal_fn fatal);

// Back to the launcher from any task: stops picture, input and USB, closes
// the log. Does not return. When a step hangs, a timer restarts the badge
// after 10 s.
void rct_tanmatsu_quit(void);

// The start and error screens (app/rct_screen.c): text only, and not while
// the game shows pictures. Long lines are broken at 44 characters.
void rct_screen_show(const char* message, const char* footer);
// The same with a bar: name can be NULL, percent is 0 to 100.
void rct_screen_progress(const char* message, const char* name, unsigned percent);
// Gives the screen's memory back. The picture stays on the panel.
void rct_screen_end(void);

#ifndef RCT_RELEASE
// Debug builds, first thing in app_main(): a timer that goes back to the
// launcher after RCT_GAME_DIR/autotest.txt's number of seconds (300 without
// the file), so that badgelink can reach a badge that nobody is at.
void rct_autotest_guard(void);
void rct_autotest_load(void);
// True when this start is a restart of the app for another park.
bool rct_autotest_carried(void);
// RCT_GAME_DIR/script.txt, when there is one: mouse and key events for a
// test with nobody at the badge (rct_script.c).
void rct_script_load(void);
#endif

#ifdef __cplusplus
}
#endif
