// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Keeps closed read-only files open, to give them out again on the next open
// of the same path. The engine opens its MIX archive again for each file it
// reads from it, and on the SD card each open of a big file is slow: FatFS
// walks the file's whole cluster chain to make its fast-seek table
// (CONFIG_FATFS_USE_FASTSEEK).
#pragma once

#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/// A kept file for `path`, rewound, or NULL.
FILE* filepool_take(const char* path);

/// Note that `file`, just opened read-only, belongs to `path`.
void filepool_opened(FILE* file, const char* path);

/// The engine closes `file`. True when it is kept instead.
bool filepool_closed(FILE* file);

/// Close all kept files: call before a file is written, removed or renamed.
void filepool_flush(void);

#ifdef __cplusplus
}
#endif
