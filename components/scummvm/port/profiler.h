// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sampling profiler for the debug build (profiler.c).

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Starts sampling the core this is called on, 1000 times a second.
void profiler_start(void);
// Appends the samples taken since the last call to the profile file.
void profiler_flush(void);

#ifdef __cplusplus
}
#endif
