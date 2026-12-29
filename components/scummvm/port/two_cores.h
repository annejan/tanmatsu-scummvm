// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Work in pieces, on both cores. For an engine plugin's drawing.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Calls work(arg, i) once for each i from 0 to count - 1, on this core and on
// the other one, and returns when all are done. The pieces run in any order
// and at the same time. Only the engine's task may call it, and not from
// inside a piece.
void two_cores(void (*work)(void* arg, int piece), void* arg, int count);

#ifdef __cplusplus
}
#endif
