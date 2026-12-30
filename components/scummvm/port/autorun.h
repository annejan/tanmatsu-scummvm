// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Test runs with nobody at the badge, in a test build only (make TEST=1).
// The file autorun.txt in the test folder names a game and what to press:
//
//   game eob1            the folder in /scummvm-test: ScummVM starts it
//                        (or /scummvm/eob1: from the root of the card)
//   game list            no game: ScummVM's own list, as after a normal start
//   3000 key RETURN      3000 ms after the line before: press and release
//   500 key a            a character
//   200 down UP          press and hold, until "up UP"
//   100 move 160 100     the pointer, in game pixels
//   100 click            left button (rclick: right button)
//   1000 shot title      the picture as it is shown, to shot-title.565
//   0 pad A              a tap on a button of a gamepad: A B X Y BACK START L1
//                        R1 L3 R3, or UP DOWN LEFT RIGHT for the d-pad
//   0 paddown A          press and hold, until "padup A"
//   0 stick 50 -100      the left stick, right and up, in percent (0 0: middle)
//   0 quit               the end of this game's run
//
// A file can hold several games, each from its "game" line to the next. After
// each one the app starts again with the next game, also when a game crashed,
// hung or stopped with an error; after the last it goes back to the badge's
// launcher. A game that is not done 60 s after its steps counts as hung. Each game n has its own log-<n>.txt, and results.txt gets a line
// for each: time to the first picture, pictures shown, how long
// the engine waited for its next picture (what it has left), time that the
// mixer takes for a sound block of 23.2 ms, how many blocks came too late (a
// gap in the sound; the ones during a "shot" count apart), how long there was
// sound and how loud (of 32767), lowest free memory.
//
// More steps, to look into one thing:
//
//   0 power 1            the power button goes down (0: up), as an event in the
//                        BSP's own input queue
//   0 rec 40             keeps what the mixer makes, in mono, for 40 s
//   0 recsave voice      writes it to rec-voice.raw (44100 Hz, 16 bit)
//
// trace-<n>.txt then says what the game read from its voice files, when the
// mixer had speech, and when ScummVM's menu was up.
//
// A scripted run makes no sound: the figures are taken before the codec. With
// a line "sound 60" before the first game it does, at that volume.
//
// tools/autorun_pc.py plays the same file on a PC.
#pragma once

#ifdef SCUMMVM_TEST

#include "common/events.h"
#include "common/queue.h"

#include "scummvm_tanmatsu.h"  // autorun_game() and the like
#include "usb_mouse.h"

class TanmatsuGraphicsManager;

/// Queues what is due now. True when the run asks to quit.
bool autorun_poll(TanmatsuGraphicsManager* gfx, Common::Queue<Common::Event>& queue);

/// Adds the gamepad of the script to what a real one does.
void autorun_pad(usb_pad_t* pad);

#endif
