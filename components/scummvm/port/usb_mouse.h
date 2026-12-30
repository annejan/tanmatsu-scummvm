// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Start the USB host for a mouse, keyboard or gamepad in the USB-A port.
// Returns at once: the host starts a few seconds later, on a task of its own.
void usb_mouse_start(void);

// What the mouse did since the last call. `buttons` has bit 0 for the left
// button, bit 1 for the right and bit 2 for the middle. `changed` has the
// same bits for the buttons that went down or up since the last call: a
// button that is in `changed` and the same as before did both. False when
// there is no mouse, or nothing changed.
bool usb_mouse_poll(int* dx, int* dy, int* wheel, uint8_t* buttons, uint8_t* changed);

// The buttons of a gamepad, by their place on the pad: A is the bottom one of
// the four, B the right one, X the left one, Y the top one.
enum {
    PAD_A       = 1 << 0,
    PAD_B       = 1 << 1,
    PAD_X       = 1 << 2,
    PAD_Y       = 1 << 3,
    PAD_BACK    = 1 << 4,
    PAD_START   = 1 << 5,
    PAD_L1      = 1 << 6,
    PAD_R1      = 1 << 7,
    PAD_L3      = 1 << 8,
    PAD_R3      = 1 << 9,
    PAD_BUTTONS = 10,  // how many of them
};

typedef struct {
    uint32_t buttons;  // PAD_ bits that are down
    uint32_t changed;  // bits that went down or up since the last poll
    bool     up, down, left, right;  // the d-pad alone
    uint8_t  lx, ly;                 // the left stick, 128 in the middle
} usb_pad_t;

// What the gamepad does now. With no pad nothing is down, and the stick is
// in the middle.
void usb_pad_poll(usb_pad_t* pad);

#ifdef __cplusplus
}
#endif
