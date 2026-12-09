// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// access(path, F_OK) answered from folder listings in RAM (dircache.c).

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/// Forget every cached folder listing.
void dircache_clear(void);

#ifdef __cplusplus
}
#endif
