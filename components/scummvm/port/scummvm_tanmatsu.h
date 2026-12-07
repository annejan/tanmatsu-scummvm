// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What main/main.c needs of ScummVM.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/// Where the BSP mounts the SD card.
#define SCUMMVM_SD_MOUNT "/sd"
/// ScummVM's folder as the player sees it on the card: settings, saves,
/// logs, and one folder for each game.
#define SCUMMVM_FOLDER "/scummvm"
#define SCUMMVM_DIR    SCUMMVM_SD_MOUNT SCUMMVM_FOLDER

/// Shows a message on the panel and goes back to the launcher.
typedef void (*scummvm_fatal_fn)(const char* message);

/// Starts ScummVM on a task of its own with the given command line (argv[0]
/// included) and returns. When ScummVM ends, the badge goes back to the
/// launcher.
void scummvm_tanmatsu_start(int argc, const char* const* argv, scummvm_fatal_fn fatal);

#ifdef __cplusplus
}
#endif
