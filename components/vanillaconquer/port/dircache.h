// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Answers "does this file exist?" from cached directory listings. The engine
// looks for hundreds of files that are not there (loose overrides of files
// in its MIX archives, music, movies), and on the SD card each failed open
// costs 5 to 15 ms.
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/// True when `path` (an absolute path) is certainly not there. False when it
/// may exist, or the cache cannot tell.
bool dircache_missing(const char* path);

/// Forget all listings: call when a file may be created.
void dircache_forget(void);

#ifdef __cplusplus
}
#endif
