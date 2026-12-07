// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM for Tanmatsu: brings up the badge, finds the game folders in
// /scummvm on the SD card, lets the player choose when there is more than
// one, and starts ScummVM on that folder (components/scummvm). ScummVM
// itself works out which game it is.
//
// Built from tanmatsu-shadowwarrior (main/main.c) and tanmatsu-descent (the
// crash report run).

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/storage.h"
#include "crashlog.h"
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

#define MAX_GAMES 12

// The game folders on the card, by name, in the order of the list.
static char game_names[MAX_GAMES][64];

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

static void show_games(int count, int selected) {
    pax_buf_t fb    = {0};
    size_t    h_res = 0, v_res = 0;
    if (screen_begin(&fb, &h_res, &v_res)) {
        pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 16, 48, 80, "Which game?");
        for (int i = 0; i < count; i++) {
            char line[72];
            snprintf(line, sizeof(line), "%s %.63s", i == selected ? ">" : " ", game_names[i]);
            pax_draw_text(&fb, i == selected ? 0xFFFFFFFF : 0xFF909090, pax_font_sky_mono, 24, 48, 120 + 30 * i,
                          line);
        }
        screen_end(&fb, h_res, v_res, "Up and down to choose, Enter to start, Esc to leave");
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

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, SCUMMVM_SD_MOUNT);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

static int compare_names(const void* a, const void* b) {
    return strcasecmp((const char*)a, (const char*)b);
}

// Every folder in /scummvm is a game, except ScummVM's own.
static int find_games(void) {
    int  count = 0;
    DIR* dir   = opendir(SCUMMVM_DIR);
    if (dir == NULL) {
        return 0;
    }
    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL && count < MAX_GAMES) {
        const char* name = entry->d_name;
        if (name[0] == '.' || strcasecmp(name, "saves") == 0 || strcasecmp(name, "data") == 0 ||
            strlen(name) >= sizeof(game_names[0])) {
            continue;
        }
        char        path[sizeof(SCUMMVM_DIR) + 1 + sizeof(game_names[0])];
        struct stat st;
        snprintf(path, sizeof(path), SCUMMVM_DIR "/%s", name);
        if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
            continue;
        }
        strlcpy(game_names[count++], name, sizeof(game_names[0]));
    }
    closedir(dir);
    qsort(game_names, count, sizeof(game_names[0]), compare_names);
    return count;
}

// Lets the player choose a game. Returns its place in the list, or -1 when
// the player wants to leave.
static int choose_game(int count) {
    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) != ESP_OK) {
        return 0;
    }
    int selected = 0;
    show_games(count, selected);
    // The key that started the app in the launcher is not an answer.
    vTaskDelay(pdMS_TO_TICKS(300));
    xQueueReset(queue);

    for (;;) {
        bsp_input_event_t event;
        if (xQueueReceive(queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (event.type != INPUT_EVENT_TYPE_NAVIGATION || !event.args_navigation.state) {
            continue;
        }
        switch (event.args_navigation.key) {
            case BSP_INPUT_NAVIGATION_KEY_UP:
                selected = (selected + count - 1) % count;
                show_games(count, selected);
                break;
            case BSP_INPUT_NAVIGATION_KEY_DOWN:
                selected = (selected + 1) % count;
                show_games(count, selected);
                break;
            case BSP_INPUT_NAVIGATION_KEY_RETURN:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
            case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
                return selected;
            case BSP_INPUT_NAVIGATION_KEY_ESC:
                return -1;
            default:
                break;
        }
    }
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

    if (mount_sd_card() != ESP_OK) {
        fatal_message("No SD card found.\n\nPut each game in a folder of its own\nin " SCUMMVM_FOLDER
                      " on the SD card.");
        return;
    }

    mkdir(SCUMMVM_DIR, 0777);
#ifndef SCUMMVM_RELEASE
    // The P4 has no serial console on the Tanmatsu: keep the log on the card.
    sdlog_start(SCUMMVM_DIR "/log.txt", SCUMMVM_DIR "/log.old.txt");
    // ScummVM's own messages, on stdout and stderr. With picolibc, stderr
    // is a plain global pointer that shares one static stream with stdout,
    // and freopen() on that does not take: point them at a new stream
    // instead. sdlog keeps the console it saw at the start. A run that only
    // reports a crash keeps the crashed run's file.
    FILE* engine_log = crashed ? NULL : fopen(SCUMMVM_DIR "/stdout.txt", "w");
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
    if (crashed) {
        // This run only reports the crash of the previous one (crashlog.c).
        sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }
#endif

    int count = find_games();
    if (count == 0) {
        fatal_message("No game found.\n\n"
                      "Put each game in a folder of its own\n"
                      "in " SCUMMVM_FOLDER " on the SD card, for example\n" SCUMMVM_FOLDER
                      "/sky with sky.dsk, sky.dnr\n"
                      "and sky.cpt of Beneath a Steel Sky.");
        return;
    }

    int chosen = 0;
    if (count > 1) {
        chosen = choose_game(count);
        if (chosen < 0) {
#ifndef SCUMMVM_RELEASE
            sdlog_stop();
#endif
            bsp_device_restart_to_launcher();
            return;
        }
    }

    show_screen("Loading...", "Purple diamond: menu, with Quit");
    ESP_LOGI(TAG, "Starting ScummVM on %s", game_names[chosen]);
#ifndef SCUMMVM_RELEASE
    sdlog_flush();
#endif

    // ScummVM finds out which game is in the folder and starts it.
    static char       path_arg[sizeof(SCUMMVM_DIR) + 8 + sizeof(game_names[0])];
    static const char* argv[4];
    snprintf(path_arg, sizeof(path_arg), "--path=" SCUMMVM_DIR "/%.63s", game_names[chosen]);
    argv[0] = "scummvm";
    argv[1] = path_arg;
    argv[2] = "--auto-detect";
    argv[3] = NULL;
    scummvm_tanmatsu_start(3, argv, fatal_message);
}
