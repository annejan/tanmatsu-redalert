// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See filepool.h. fopen and fclose come here from the wrappers in trace.cpp;
// remove, rename and unlink are wrapped here (-Wl,--wrap).

#include "filepool.h"

#include <string.h>

#include "dircache.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Each kept file holds a FatFS file object with its own sector cache (4 KB
// of internal RAM): keep few.
#define POOL_SIZE 4
#define MAX_PATH  128

typedef struct {
    FILE*    file;  // NULL: the slot is free
    bool     open;  // the engine has it open now
    unsigned used;  // when it was last given out, for eviction
    char     path[MAX_PATH];
} slot_t;

static slot_t            pool[POOL_SIZE];
static unsigned          clock_now = 0;
static SemaphoreHandle_t lock      = NULL;

extern int __real_fclose(FILE* file);

static void take_lock(void) {
    if (lock == NULL) {
        lock = xSemaphoreCreateMutex();
    }
    xSemaphoreTake(lock, portMAX_DELAY);
}

FILE* filepool_take(const char* path) {
    FILE* file = NULL;
    take_lock();
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file != NULL && !pool[i].open && strcmp(pool[i].path, path) == 0) {
            pool[i].open = true;
            pool[i].used = ++clock_now;
            file         = pool[i].file;
            break;
        }
    }
    xSemaphoreGive(lock);
    if (file != NULL) {
        rewind(file);  // also clears the end-of-file and error flags
    }
    return file;
}

void filepool_opened(FILE* file, const char* path) {
    if (file == NULL || strlen(path) >= MAX_PATH) {
        return;
    }
    FILE* evicted = NULL;
    take_lock();
    // A free slot, or else the least recently used kept file.
    slot_t* slot = NULL;
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file == NULL) {
            slot = &pool[i];
            break;
        }
        if (!pool[i].open && (slot == NULL || pool[i].used < slot->used)) {
            slot = &pool[i];
        }
    }
    if (slot != NULL) {
        evicted    = slot->file;
        slot->file = file;
        slot->open = true;
        slot->used = ++clock_now;
        strcpy(slot->path, path);
    }
    xSemaphoreGive(lock);
    if (evicted != NULL) {
        __real_fclose(evicted);
    }
}

bool filepool_closed(FILE* file) {
    bool kept = false;
    take_lock();
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file == file && pool[i].open) {
            pool[i].open = false;
            kept         = true;
            break;
        }
    }
    xSemaphoreGive(lock);
    return kept;
}

void filepool_flush(void) {
    FILE* closing[POOL_SIZE];
    int   count = 0;
    take_lock();
    for (int i = 0; i < POOL_SIZE; i++) {
        if (pool[i].file == NULL) {
            continue;
        }
        // A file the engine has open now stays open; it is no longer kept
        // when the engine closes it.
        if (!pool[i].open) {
            closing[count++] = pool[i].file;
        }
        pool[i].file = NULL;
    }
    xSemaphoreGive(lock);
    for (int i = 0; i < count; i++) {
        __real_fclose(closing[i]);
    }
}

extern int __real_remove(const char* path);
extern int __real_rename(const char* from, const char* to);
extern int __real_unlink(const char* path);

int __wrap_remove(const char* path) {
    filepool_flush();
    dircache_forget();
    return __real_remove(path);
}

int __wrap_rename(const char* from, const char* to) {
    filepool_flush();
    dircache_forget();
    return __real_rename(from, to);
}

int __wrap_unlink(const char* path) {
    filepool_flush();
    dircache_forget();
    return __real_unlink(path);
}
