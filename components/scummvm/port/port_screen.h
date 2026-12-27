// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Drawing for the app's own screens (the start and error screens of main/main.c): the letters
// of unscii-16 (port/port_font.h) on a picture of 800 x 480 pixels in RGB565, the way the
// panel lies in front of the player. White letters on a flat dark ground: a title 32 pixels
// high, text of 24. ScummVM's own launcher and menus do not use this.
//
// From tanmatsu-grim (ea49371), without the parts for its menu.
#pragma once

#include <stdint.h>
#include <string.h>
#include "port_font.h"

#define PORT_SCREEN_W 800
#define PORT_SCREEN_H 480
#define PORT_LEFT     40   // where text starts
#define PORT_BIG      32   // the font doubled: 16 wide
#define PORT_SMALL    24   // one and a half, with smooth edges: 12 wide
#define PORT_SMALL_ROW 28  // the pitch of lines of text
#define PORT_TOP      60   // the first row
#define PORT_FOOT     444  // the line at the bottom

#define PORT_RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define PORT_GROUND       PORT_RGB(0x10, 0x12, 0x16)
#define PORT_WHITE        PORT_RGB(0xFF, 0xFF, 0xFF)
#define PORT_GREY         PORT_RGB(0xB4, 0xB8, 0xC0)

static inline void port_rect(uint16_t* px, uint16_t colour, int x, int y, int w, int h) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < PORT_SCREEN_H; j++) {
        for (int i = x < 0 ? 0 : x; i < x + w && i < PORT_SCREEN_W; i++) {
            px[j * PORT_SCREEN_W + i] = colour;
        }
    }
}

// Text `size` pixels high: 16, 24 or 32. Each pixel takes the share of the letter's own
// pixels that it covers, so 16 and 32 stay sharp. Text that would pass the right edge is cut.
// Answers the x after the last letter.
static inline int port_text(uint16_t* px, uint16_t colour, int size, int x, int y, const char* s) {
    const int cr = colour >> 11, cg = colour >> 5 & 63, cb = colour & 31;
    for (; *s && x + size / 2 <= PORT_SCREEN_W - 8; s++, x += size / 2) {
        const uint8_t* glyph = port_font[(*s >= 32 && *s < 127 ? *s : '?') - 32];
        for (int j = 0; j < size; j++) {
            for (int i = 0; i < size / 2; i++) {
                int on = 0;  // of 16 points
                for (int k = 0; k < 16; k++) {
                    const int u = (8 * i + 2 * (k % 4) + 1) * 2 / size, v = (8 * j + 2 * (k / 4) + 1) * 2 / size;
                    on += glyph[v] >> (7 - u) & 1;
                }
                if (!on || x + i < 0 || y + j < 0 || y + j >= PORT_SCREEN_H) {
                    continue;
                }
                uint16_t* p = &px[(y + j) * PORT_SCREEN_W + x + i];
                if (on == 16) {
                    *p = colour;
                    continue;
                }
                const int r = (cr * on + (*p >> 11) * (16 - on)) / 16;
                const int g = (cg * on + (*p >> 5 & 63) * (16 - on)) / 16;
                const int b = (cb * on + (*p & 31) * (16 - on)) / 16;
                *p          = (uint16_t)(r << 11 | g << 5 | b);
            }
        }
    }
    return x;
}

// A new screen: the ground, and the grey line at the top: the app, what this page is, and a
// note at the right (any of them may be NULL).
static inline void port_screen_begin(uint16_t* px, const char* app, const char* what, const char* right) {
    port_rect(px, PORT_GROUND, 0, 0, PORT_SCREEN_W, PORT_SCREEN_H);
    int x = PORT_LEFT;
    if (app != NULL) {
        x = port_text(px, PORT_GREY, PORT_SMALL, x, 22, app) + 24;
    }
    if (what != NULL) {
        port_text(px, PORT_GREY, PORT_SMALL, x, 22, what);
    }
    if (right != NULL) {
        port_text(px, PORT_GREY, PORT_SMALL, PORT_SCREEN_W - PORT_LEFT - (int)strlen(right) * PORT_SMALL / 2, 22, right);
    }
}

// The one line at the bottom.
static inline void port_screen_foot(uint16_t* px, const char* s) {
    port_text(px, PORT_GREY, PORT_SMALL, PORT_LEFT, PORT_FOOT, s);
}

// A message: a large first line, then small lines; "\n" parts them. For the start and error
// screens. Answers the y under the last line.
static inline int port_screen_message(uint16_t* px, const char* title, const char* text) {
    int y = PORT_TOP + 6;
    port_text(px, PORT_WHITE, PORT_BIG, PORT_LEFT, y, title);
    y += 46;
    char line[64];
    while (text != NULL && *text != 0) {
        size_t n = strcspn(text, "\n");
        size_t c = n < sizeof(line) - 1 ? n : sizeof(line) - 1;
        memcpy(line, text, c);
        line[c] = 0;
        port_text(px, PORT_WHITE, PORT_SMALL, PORT_LEFT, y, line);
        y    += PORT_SMALL_ROW;
        text += n;
        if (*text == '\n') {
            text++;
        }
    }
    return y;
}
