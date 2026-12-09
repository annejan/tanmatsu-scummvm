// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Is this file there?" from a listing of its folder in RAM, not from the SD
// card. ScummVM's FSNode::exists() calls access(path, F_OK). Z-Vision checks
// every file its .zix index names when a game starts: 5353 for Zork Nemesis,
// 7611 for Grand Inquisitor. On the card each check walks the folders from
// the root again, and the start took longer than the stall detector allows.
// After tanmatsu-redalert (components/vanillaconquer/port/dircache.c).
//
// access() is wrapped (-Wl,--wrap=access, components/scummvm/CMakeLists.txt).
// A folder is read once with readdir() and kept as a sorted list of its
// names in lower case: FAT compares names without case. Anything that can
// add or remove a file (fopen or open for writing, unlink, rename, mkdir,
// rmdir) empties the whole cache; ScummVM writes seldom (settings, saves).

#include "dircache.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "crashlog.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define CACHE_DIRS 32
#define PREFIX     "/sd/"

typedef struct {
    char*   path;   // the folder, lower case, without a trailing '/'
    char**  names;  // sorted, lower case; NULL with count 0 for a missing folder
    size_t  count;
    char*   blob;   // the names' text
    uint32_t used;  // for replacing the oldest
} cached_dir_t;

static cached_dir_t      dirs[CACHE_DIRS];
static uint32_t          clock_tick;
static SemaphoreHandle_t lock;
static StaticSemaphore_t lock_buffer;

int __real_access(const char* path, int mode);
FILE* __real_fopen(const char* path, const char* mode);
int __real_open(const char* path, int flags, ...);
int __real_unlink(const char* path);
int __real_rename(const char* from, const char* to);
int __real_mkdir(const char* path, mode_t mode);
int __real_rmdir(const char* path);

static void take(void) {
    if (lock == NULL) {
        lock = xSemaphoreCreateMutexStatic(&lock_buffer);
    }
    xSemaphoreTake(lock, portMAX_DELAY);
}

static void give(void) {
    xSemaphoreGive(lock);
}

static void free_dir(cached_dir_t* d) {
    free(d->path);
    free(d->names);
    free(d->blob);
    memset(d, 0, sizeof(*d));
}

void dircache_clear(void) {
    take();
    for (int i = 0; i < CACHE_DIRS; i++) {
        free_dir(&dirs[i]);
    }
    give();
}

static void lower(char* s) {
    for (; *s; s++) {
        *s = (char)tolower((unsigned char)*s);
    }
}

static int compare(const void* a, const void* b) {
    return strcmp(*(char* const*)a, *(char* const*)b);
}

static void* ps_malloc(size_t n) {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    return p != NULL ? p : malloc(n);
}

// Reads a folder into a slot. False when there is no memory: then the caller
// asks the card.
static bool load(cached_dir_t* d, const char* dir_path, const char* key) {
    size_t count = 0, text = 0;
    DIR*   dir   = opendir(dir_path);
    if (dir != NULL) {
        struct dirent* e;
        while ((e = readdir(dir)) != NULL) {
            count++;
            text += strlen(e->d_name) + 1;
        }
        closedir(dir);
    }
    d->path  = ps_malloc(strlen(key) + 1);
    d->names = count ? ps_malloc(count * sizeof(char*)) : NULL;
    d->blob  = text ? ps_malloc(text) : NULL;
    if (d->path == NULL || (count && (d->names == NULL || d->blob == NULL))) {
        free_dir(d);
        return false;
    }
    strcpy(d->path, key);
    size_t n = 0, at = 0;
    if (count && (dir = opendir(dir_path)) != NULL) {
        struct dirent* e;
        while (n < count && (e = readdir(dir)) != NULL) {
            size_t len = strlen(e->d_name) + 1;
            if (at + len > text) {
                break;  // the folder grew between the two passes
            }
            memcpy(d->blob + at, e->d_name, len);
            lower(d->blob + at);
            d->names[n++] = d->blob + at;
            at += len;
        }
        closedir(dir);
    }
    d->count = n;
    qsort(d->names, n, sizeof(char*), compare);
    return true;
}

// 1: there, 0: not there, -1: ask the card.
static int lookup(const char* path) {
    if (strncmp(path, PREFIX, strlen(PREFIX)) != 0) {
        return -1;
    }
    const char* slash = strrchr(path, '/');
    if (slash == NULL || slash[1] == '\0' || slash - path >= 255 || strlen(slash + 1) >= 255) {
        return -1;
    }
    char dir_path[256], key[256], name[256];
    memcpy(dir_path, path, slash - path);
    dir_path[slash - path] = '\0';
    strcpy(key, dir_path);
    lower(key);
    strcpy(name, slash + 1);
    lower(name);

    take();
    cached_dir_t* d      = NULL;
    cached_dir_t* oldest = &dirs[0];
    for (int i = 0; i < CACHE_DIRS; i++) {
        if (dirs[i].path != NULL && strcmp(dirs[i].path, key) == 0) {
            d = &dirs[i];
            break;
        }
        if (dirs[i].path == NULL || dirs[i].used < oldest->used) {
            oldest = &dirs[i];
        }
    }
    if (d == NULL) {
        free_dir(oldest);
        if (!load(oldest, dir_path, key)) {
            give();
            return -1;
        }
        d = oldest;
    }
    d->used          = ++clock_tick;
    const char*  key_name = name;
    const bool   found    = d->count && bsearch(&key_name, d->names, d->count, sizeof(char*), compare) != NULL;
    give();
    return found ? 1 : 0;
}

int __wrap_access(const char* path, int mode) {
    // Reading the card is progress, also in a long load without a frame.
    crashlog_progress();
    if (mode == F_OK && path != NULL) {
        int r = lookup(path);
        if (r >= 0) {
            if (r == 0) {
                errno = ENOENT;
            }
            return r ? 0 : -1;
        }
    }
    return __real_access(path, mode);
}

FILE* __wrap_fopen(const char* path, const char* mode) {
    if (mode != NULL && (strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+'))) {
        dircache_clear();
    }
    return __real_fopen(path, mode);
}

int __wrap_open(const char* path, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    if (flags & (O_CREAT | O_WRONLY | O_RDWR | O_TRUNC)) {
        dircache_clear();
    }
    return __real_open(path, flags, mode);
}

int __wrap_unlink(const char* path) {
    dircache_clear();
    return __real_unlink(path);
}

int __wrap_rename(const char* from, const char* to) {
    dircache_clear();
    return __real_rename(from, to);
}

int __wrap_mkdir(const char* path, mode_t mode) {
    dircache_clear();
    return __real_mkdir(path, mode);
}

int __wrap_rmdir(const char* path) {
    dircache_clear();
    return __real_rmdir(path);
}
