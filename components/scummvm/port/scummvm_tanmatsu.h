// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What main/main.c needs of ScummVM.

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Where the BSP mounts the SD card.
#define SCUMMVM_SD_MOUNT "/sd"
/// ScummVM's folder as the player sees it on the card: settings, saves,
/// logs, and one folder for each game.
/// A test build (make TEST=1) has a folder and a slug of its own, so that it
/// touches nothing of an installed ScummVM.
#ifdef SCUMMVM_TEST
#define SCUMMVM_FOLDER "/scummvm-test"
#define SCUMMVM_SLUG   "com.annejan.scummvm-test"
#else
#define SCUMMVM_FOLDER "/scummvm"
#define SCUMMVM_SLUG   "com.annejan.scummvm"
#endif
#define SCUMMVM_DIR    SCUMMVM_SD_MOUNT SCUMMVM_FOLDER

/// Shows a message on the panel and goes back to the launcher.
typedef void (*scummvm_fatal_fn)(const char* message);

/// Starts ScummVM on a task of its own with the given command line (argv[0]
/// included) and returns. When ScummVM ends, the badge goes back to the
/// launcher.
void scummvm_tanmatsu_start(int argc, const char* const* argv, scummvm_fatal_fn fatal);

/// Called once, the first time ScummVM saves scummvm.ini over an existing
/// one. With --add that is right after the search for games: main/main.c then
/// keeps the fingerprint of the folders it searched. NULL for none.
typedef void (*scummvm_config_saved_fn)(void);
void scummvm_tanmatsu_on_config_saved(scummvm_config_saved_fn fn);

/// Shows a message with the app's own screen, waits for a key and goes back
/// to the launcher. For a stop that ScummVM would report with words that do
/// not help. The message is a title, an empty line and the text; it also goes
/// to error.txt in ScummVM's folder.
void scummvm_tanmatsu_fatal(const char* message);

/// Memory for the app's own screens, aligned for the display: the engine
/// plugin's area, so that an error screen also shows when the heap is full.
/// Only before ScummVM starts, or when it will not go on.
void* scummvm_tanmatsu_screen_memory(size_t size);

#ifdef SCUMMVM_TEST
/// The game folder of a test run (port/autorun.h), or NULL. The first call
/// reads the file and moves on to its next game.
const char* autorun_game(void);
/// Which game of the file this is, from 0.
int autorun_index(void);
/// The file has had all its games (the last one crashed): only report that.
bool autorun_over(void);
/// The app should start again for the next game, not go to the launcher.
bool autorun_more(void);
/// The volume of the run's "sound" line, or -1: silent.
int autorun_volume(void);
/// A line for trace-<n>.txt, with the time. Kept in memory until the game
/// ends or its script writes a recording.
void autorun_trace(const char* format, ...) __attribute__((format(printf, 1, 2)));
/// The app goes back to the launcher: the result of a run that was not
/// ended by its script, and the trace.
void autorun_leaving(void);
#endif

#ifdef __cplusplus
}
#endif
