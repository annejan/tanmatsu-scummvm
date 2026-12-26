// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM for Tanmatsu: brings up the badge and the SD card, then starts
// ScummVM (components/scummvm). ScummVM adds every game it finds in
// /scummvm on the card to its list, and opens its own launcher.
//
// Built from tanmatsu-shadowwarrior (main/main.c) and tanmatsu-descent (the
// crash report run).

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/storage.h"
#include "crashlog.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "pax_fonts.h"
#include "pax_gfx.h"
#include "pax_text.h"
#include "scummvm_tanmatsu.h"
#include "sdlog.h"

static char const TAG[] = "main";

// Makes a picture as large as the panel, turned the way the panel is, with
// the title on it. Only used before ScummVM owns the display.
static bool screen_begin(pax_buf_t* fb, size_t* h_res, size_t* v_res) {
    bsp_display_color_format_t format = 0;
    bsp_display_endianness_t   endian = 0;
    if (bsp_display_get_parameters(h_res, v_res, &format, &endian) != ESP_OK) {
        return false;
    }
    pax_buf_init(fb, NULL, *h_res, *v_res, PAX_BUF_16_565RGB);
    pax_buf_reversed(fb, endian == BSP_DISPLAY_ENDIAN_BIG);
    switch (bsp_display_get_default_rotation()) {
        case BSP_DISPLAY_ROTATION_90:
            pax_buf_set_orientation(fb, PAX_O_ROT_CCW);
            break;
        case BSP_DISPLAY_ROTATION_180:
            pax_buf_set_orientation(fb, PAX_O_ROT_HALF);
            break;
        case BSP_DISPLAY_ROTATION_270:
            pax_buf_set_orientation(fb, PAX_O_ROT_CW);
            break;
        default:
            break;
    }
    pax_background(fb, 0xFF000000);
    pax_draw_text(fb, 0xFF40C0FF, pax_font_sky_mono, 24, 48, 40, "ScummVM");
    return true;
}

// Puts the picture on the panel. It stays up until ScummVM draws.
static void screen_end(pax_buf_t* fb, size_t h_res, size_t v_res, const char* footer) {
    pax_draw_text(fb, 0xFFA0A0A0, pax_font_sky_mono, 16, 48, pax_buf_get_height(fb) - 56, footer);
    bsp_display_blit(0, 0, h_res, v_res, pax_buf_get_pixels(fb));
    // The panel driver copies the picture after the call: wait for that
    // before the picture goes away.
    bsp_display_wait(UINT32_MAX);
    pax_buf_destroy(fb);
}

static void show_screen(const char* message, const char* footer) {
    pax_buf_t fb    = {0};
    size_t    h_res = 0, v_res = 0;
    if (screen_begin(&fb, &h_res, &v_res)) {
        pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 16, 48, 80, message);
        screen_end(&fb, h_res, v_res, footer);
    }
}

// Shows a message on the panel until a key is pressed, then returns to the
// launcher.
static void fatal_message(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    show_screen(message, "Press any key to return to the launcher");

    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) == ESP_OK) {
        bsp_input_event_t event;
        // A key that was down a moment ago is released about now: that is
        // not an answer. Nor is a USB mouse, whose buttons come as
        // navigation keys. Every key sends a scancode when it goes down.
        vTaskDelay(pdMS_TO_TICKS(500));
        xQueueReset(queue);
        while (xQueueReceive(queue, &event, portMAX_DELAY) == pdTRUE) {
            if (event.type == INPUT_EVENT_TYPE_KEYBOARD) {
                break;
            }
            if (event.type == INPUT_EVENT_TYPE_SCANCODE &&
                (event.args_scancode.scancode & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0) {
                break;
            }
        }
    }
#ifndef SCUMMVM_RELEASE
    sdlog_stop();
#endif
    bsp_device_restart_to_launcher();
}

#define SCUMMVM_SD_MAX_FILES 24

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        // Some engines keep all their data files open: Teen Agent has 12.
        err = bsp_storage_mount_advanced(BSP_STORAGE_TYPE_SDCARD, SCUMMVM_SD_MOUNT, SCUMMVM_SD_MAX_FILES, false);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

#define GAME_FOLDERS_STAMP SCUMMVM_DIR "/.folders"

// A fingerprint of the folder names in /scummvm and of this build of the
// app (a new one can have engines for folders that were there before),
// compared with the one of the last search. It is saved only once that search has ended (ScummVM
// then saves scummvm.ini, see folders_searched()): a search that crashed or
// was cut short by a restart runs again at the next start.
static uint32_t folders_hash;

static void folders_searched(void) {
    FILE* f = fopen(GAME_FOLDERS_STAMP, "wb");
    if (f != NULL) {
        fwrite(&folders_hash, sizeof(folders_hash), 1, f);
        fclose(f);
    }
    ESP_LOGI(TAG, "Search for games done: fingerprint saved");
}

static bool game_folders_changed(void) {
    uint32_t hash  = 2166136261u;  // FNV-1a, over the sum of the name hashes
    uint32_t sum   = 0;
    int      count = 0;
    DIR*     dir   = opendir(SCUMMVM_DIR);
    if (dir == NULL) {
        return true;
    }
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_type != DT_DIR || entry->d_name[0] == '.') {
            continue;
        }
        // The order of readdir is not fixed: add up a hash of each name.
        uint32_t h = 2166136261u;
        for (const char* c = entry->d_name; *c; c++) {
            h = (h ^ (uint8_t)*c) * 16777619u;
        }
        sum += h;
        count++;
    }
    closedir(dir);
    hash = (hash ^ sum) * 16777619u ^ (uint32_t)count;
    const esp_app_desc_t* app = esp_app_get_description();
    for (size_t i = 0; i < sizeof(app->app_elf_sha256); i++) {
        hash = (hash ^ app->app_elf_sha256[i]) * 16777619u;
    }

    struct stat st;
    bool        have_config = stat(SCUMMVM_DIR "/scummvm.ini", &st) == 0;
    uint32_t    old         = 0;
    FILE*       f           = fopen(GAME_FOLDERS_STAMP, "rb");
    if (f != NULL) {
        if (fread(&old, sizeof(old), 1, f) != 1) {
            old = 0;
        }
        fclose(f);
    }
    if (have_config && old == hash) {
        return false;
    }
    folders_hash = hash;
    ESP_LOGI(TAG, "%d game folders, or this build of the app, are new since the last search", count);
    return true;
}

void app_main(void) {
#ifndef SCUMMVM_RELEASE
    const bool crashed = crashlog_pending();
#endif
    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize BSP: %s", esp_err_to_name(res));
        return;
    }

    // The C6 radio shares the SD card's SDMMC controller: with it on, SD
    // reads hang for up to a minute. ScummVM has no use for it.
    bsp_radio_state_t radio = BSP_POWER_RADIO_STATE_OFF;
    bsp_power_get_radio_state(&radio);
    if (radio != BSP_POWER_RADIO_STATE_OFF) {
        ESP_LOGI(TAG, "Radio was on (state %d): switching it off", (int)radio);
        bsp_power_set_radio_state(BSP_POWER_RADIO_STATE_OFF);
    }

    if (mount_sd_card() != ESP_OK) {
        fatal_message("No SD card found.\n\nPut each game in a folder of its own\nin " SCUMMVM_FOLDER
                      " on the SD card.");
        return;
    }

    // The app repository may have put the app, and its engines, in internal
    // flash: /int/apps/<slug>/engines. Without it, the engines come from the
    // SD card.
    esp_err_t int_res = bsp_storage_mount(BSP_STORAGE_TYPE_INTERNAL, "/int");

    mkdir(SCUMMVM_DIR, 0777);
#ifndef SCUMMVM_RELEASE
    // The P4 has no serial console on the Tanmatsu: keep the log on the card.
    const char* log_path    = SCUMMVM_DIR "/log.txt";
    const char* stdout_path = SCUMMVM_DIR "/stdout.txt";
    bool        report_only = crashed;
#ifdef SCUMMVM_TEST
    // A scripted run has a log for each game, and goes on after a crash.
    static char test_log[48], test_stdout[48];
    if (autorun_game() != NULL || autorun_over()) {
        snprintf(test_log, sizeof(test_log), SCUMMVM_DIR "/log-%d.txt", autorun_index());
        snprintf(test_stdout, sizeof(test_stdout), SCUMMVM_DIR "/stdout-%d.txt", autorun_index());
        log_path    = test_log;
        stdout_path = test_stdout;
        report_only = autorun_over();
    }
#endif
    sdlog_start(log_path, SCUMMVM_DIR "/log.old.txt");
    // ScummVM's own messages, on stdout and stderr. With picolibc, stderr
    // is a plain global pointer that shares one static stream with stdout,
    // and freopen() on that does not take: point them at a new stream
    // instead. sdlog keeps the console it saw at the start. A run that only
    // reports a crash keeps the crashed run's file.
    FILE* engine_log = report_only ? NULL : fopen(stdout_path, "w");
    if (engine_log != NULL) {
        setvbuf(engine_log, NULL, _IOLBF, 512);
        stderr = engine_log;
        stdout = engine_log;
    }
    ESP_LOGI(TAG, "ScummVM for Tanmatsu starting");
    // A crash early in start-up must not take its own report with it: write
    // the previous one now, and get it onto the card.
    crashlog_report();
    crashlog_report_stall();
    sdlog_flush();
    if (report_only) {
        // This run only reports the crash of the previous one (crashlog.c).
        sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
#endif

    show_screen("Looking for games...", "Purple diamond: menu, with Quit");
    if (int_res != ESP_OK) {
        ESP_LOGW(TAG, "No internal storage at /int: %s", esp_err_to_name(int_res));
    }
    ESP_LOGI(TAG, "Starting ScummVM");
#ifndef SCUMMVM_RELEASE
    sdlog_flush();
#endif

    // ScummVM adds the games in /scummvm and its folders to its list (a
    // game that is on the list already is skipped), then opens its
    // launcher instead of exiting. So "Return to Launcher" in ScummVM's
    // menu has the games, and each game keeps its own settings.
    // That search runs detection on every folder: with 70 games it takes
    // half a minute. So it runs only when the folders in /scummvm changed.
    static const char* argv_add[] = {
        "scummvm", "--add", "--recursive", "--no-exit", "--path=" SCUMMVM_DIR, NULL,
    };
    static const char* argv_launcher[] = {"scummvm", NULL};
#ifdef SCUMMVM_TEST
    const char* test_game = autorun_game();
    if (test_game != NULL) {
        static char        path[96];
        static const char* argv_test[] = {"scummvm", path, "--auto-detect", NULL};
        // A full path is on the card, such as a game of the installed ScummVM.
        snprintf(path, sizeof(path), "--path=%s/%s", test_game[0] == '/' ? SCUMMVM_SD_MOUNT : SCUMMVM_DIR,
                 test_game[0] == '/' ? test_game + 1 : test_game);
        scummvm_tanmatsu_start(3, argv_test, fatal_message);
        return;
    }
#endif
    if (game_folders_changed()) {
        scummvm_tanmatsu_on_config_saved(folders_searched);
        scummvm_tanmatsu_start(5, argv_add, fatal_message);
    } else {
        ESP_LOGI(TAG, "No new game folders: no search");
        scummvm_tanmatsu_start(1, argv_launcher, fatal_message);
    }
}
