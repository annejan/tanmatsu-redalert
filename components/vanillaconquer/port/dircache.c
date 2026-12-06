// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See dircache.h. FAT names are case-insensitive, so names are compared that
// way. Only the game task uses this; a mutex keeps it safe anyway.

#include "dircache.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define MAX_DIRS  16
#define MAX_PATH  128

typedef struct {
    char   path[MAX_PATH];  // without a trailing slash
    bool   exists;          // false: the directory itself is not there
    int    count;
    char** names;
} dir_listing_t;

static dir_listing_t     dirs[MAX_DIRS];
static int               dir_count = 0;
static SemaphoreHandle_t lock      = NULL;

static void free_listing(dir_listing_t* d) {
    for (int i = 0; i < d->count; i++) {
        free(d->names[i]);
    }
    free(d->names);
    memset(d, 0, sizeof(*d));
}

static dir_listing_t* load_listing(const char* path) {
    if (dir_count == MAX_DIRS) {
        return NULL;
    }
    dir_listing_t* d = &dirs[dir_count];
    memset(d, 0, sizeof(*d));
    strlcpy(d->path, path, sizeof(d->path));

    DIR* dir = opendir(path);
    if (dir != NULL) {
        d->exists    = true;
        int capacity = 0;
        struct dirent* entry;
        while ((entry = readdir(dir)) != NULL) {
            if (d->count == capacity) {
                capacity      = capacity ? capacity * 2 : 32;
                char** larger = heap_caps_realloc(d->names, capacity * sizeof(char*), MALLOC_CAP_SPIRAM);
                if (larger == NULL) {
                    closedir(dir);
                    free_listing(d);
                    return NULL;
                }
                d->names = larger;
            }
            d->names[d->count] = strdup(entry->d_name);
            if (d->names[d->count] == NULL) {
                closedir(dir);
                free_listing(d);
                return NULL;
            }
            d->count++;
        }
        closedir(dir);
    }
    dir_count++;
    return d;
}

bool dircache_missing(const char* path) {
    if (path == NULL || path[0] != '/') {
        return false;
    }

    // Split into the directory (duplicate slashes removed) and the name.
    char dir_path[MAX_PATH];
    int  len = 0;
    for (const char* c = path; *c != '\0'; c++) {
        if (*c == '/' && len > 0 && dir_path[len - 1] == '/') {
            continue;
        }
        if (len == MAX_PATH - 1) {
            return false;
        }
        dir_path[len++] = *c;
    }
    dir_path[len] = '\0';
    char* slash = strrchr(dir_path, '/');
    if (slash == NULL || slash == dir_path || slash[1] == '\0') {
        return false;
    }
    *slash           = '\0';
    const char* name = slash + 1;

    if (lock == NULL) {
        lock = xSemaphoreCreateMutex();
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    dir_listing_t* d = NULL;
    for (int i = 0; i < dir_count; i++) {
        if (strcasecmp(dirs[i].path, dir_path) == 0) {
            d = &dirs[i];
            break;
        }
    }
    if (d == NULL) {
        d = load_listing(dir_path);
    }
    bool missing = false;
    if (d != NULL) {
        missing = true;
        for (int i = 0; d->exists && i < d->count; i++) {
            if (strcasecmp(d->names[i], name) == 0) {
                missing = false;
                break;
            }
        }
    }
    xSemaphoreGive(lock);
    return missing;
}

void dircache_forget(void) {
    if (lock == NULL) {
        lock = xSemaphoreCreateMutex();
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    for (int i = 0; i < dir_count; i++) {
        free_listing(&dirs[i]);
    }
    dir_count = 0;
    xSemaphoreGive(lock);
}
