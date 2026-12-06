// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Logs the engine's big steps without changing its sources. Each engine
// function below is linked with -Wl,--wrap=<mangled name>, so calls to it
// from other files land here first. The log goes to the SD card (sdlog.c).

#include "profiler.h"
#include "vc_tanmatsu.h"
#include "esp_log.h"

static const char TAG[] = "trace";

#ifndef VC_RELEASE
extern "C" {

// bool Init_Game(int, char**)
bool __real__Z9Init_GameiPPc(int argc, char** argv);
static void file_stats(const char* phase);

bool __wrap__Z9Init_GameiPPc(int argc, char** argv)
{
    file_stats("before Init_Game");
    ESP_LOGI(TAG, "Init_Game start");
    bool ok = __real__Z9Init_GameiPPc(argc, argv);
    ESP_LOGI(TAG, "Init_Game done: %d", ok);
    return ok;
}

// bool Select_Game(bool)
bool __real__Z11Select_Gameb(bool fade);
bool __wrap__Z11Select_Gameb(bool fade)
{
    ESP_LOGI(TAG, "Select_Game start");
    bool ok = __real__Z11Select_Gameb(fade);
    ESP_LOGI(TAG, "Select_Game done: %d", ok);
    return ok;
}

// int Main_Menu(unsigned)
int __real__Z9Main_Menuj(unsigned timeout);
int __wrap__Z9Main_Menuj(unsigned timeout)
{
    file_stats("before the main menu");
#ifdef VC_PROFILE_STARTUP
    profiler_stop(VC_DATA_DIR "/profile.bin");
#endif
    ESP_LOGI(TAG, "Main_Menu start");
    int choice = __real__Z9Main_Menuj(timeout);
    ESP_LOGI(TAG, "Main_Menu done: %d", choice);
    return choice;
}

// void Play_Movie(char const*, ThemeType, bool, bool)
void __real__Z10Play_MoviePKc9ThemeTypebb(const char* name, int theme, bool clrscrn, bool immediate);
void __wrap__Z10Play_MoviePKc9ThemeTypebb(const char* name, int theme, bool clrscrn, bool immediate)
{
    ESP_LOGI(TAG, "Play_Movie %s start", name ? name : "(null)");
    __real__Z10Play_MoviePKc9ThemeTypebb(name, theme, clrscrn, immediate);
    ESP_LOGI(TAG, "Play_Movie %s done", name ? name : "(null)");
}

// void Play_Movie(VQType, ThemeType, bool, bool)
void __real__Z10Play_Movie6VQType9ThemeTypebb(int movie, int theme, bool clrscrn, bool immediate);
void __wrap__Z10Play_Movie6VQType9ThemeTypebb(int movie, int theme, bool clrscrn, bool immediate)
{
    file_stats("before the movie");
    ESP_LOGI(TAG, "Play_Movie #%d start", movie);
    __real__Z10Play_Movie6VQType9ThemeTypebb(movie, theme, clrscrn, immediate);
    file_stats("the movie");
    ESP_LOGI(TAG, "Play_Movie #%d done", movie);
}

// void Emergency_Exit(int)
void __real__Z14Emergency_Exiti(int code);
void __wrap__Z14Emergency_Exiti(int code)
{
    ESP_LOGE(TAG, "Emergency_Exit(%d)", code);
    __real__Z14Emergency_Exiti(code);
}

// void Print_Error_Exit(char*), void Print_Error_End_Exit(char*)
void __real__Z16Print_Error_ExitPc(char* message);
void __wrap__Z16Print_Error_ExitPc(char* message)
{
    ESP_LOGE(TAG, "Print_Error_Exit: %s", message ? message : "(null)");
    __real__Z16Print_Error_ExitPc(message);
}

void __real__Z20Print_Error_End_ExitPc(char* message);
void __wrap__Z20Print_Error_End_ExitPc(char* message)
{
    ESP_LOGE(TAG, "Print_Error_End_Exit: %s", message ? message : "(null)");
    __real__Z20Print_Error_End_ExitPc(message);
}

// int WWMessageBox::Process(char const* msg, char const* b1, char const* b2, char const* b3, bool)
int __real__ZN12WWMessageBox7ProcessEPKcS1_S1_S1_b(void* self, const char* msg, const char* b1, const char* b2,
                                                  const char* b3, bool preserve);
int __wrap__ZN12WWMessageBox7ProcessEPKcS1_S1_S1_b(void* self, const char* msg, const char* b1, const char* b2,
                                                  const char* b3, bool preserve)
{
    ESP_LOGW(TAG, "Message box: %s", msg ? msg : "(null)");
    int result = __real__ZN12WWMessageBox7ProcessEPKcS1_S1_S1_b(self, msg, b1, b2, b3, preserve);
    ESP_LOGW(TAG, "Message box answer: %d", result);
    return result;
}

} // extern "C"
#endif // VC_RELEASE

// File access: totals per phase, and every open and read
// that takes longer than 300 ms. A stall on the SD card shows up here.
#include <cstdio>
#include "crashlog.h"
#include "dircache.h"
#include "filepool.h"
#include <cerrno>
#include <cstring>
#include <cstdint>
#include <unistd.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"

extern "C" FILE* __real_fopen(const char* path, const char* mode);
extern "C" size_t __real_fread(void* ptr, size_t size, size_t count, FILE* stream);
extern "C" int __real_fseek(FILE* stream, long offset, int whence);

// Totals since the last file_stats() call.
static unsigned stat_opens, stat_missing;
static int64_t stat_open_us, stat_read_us, stat_seek_us;
static unsigned stat_seeks;
static uint64_t stat_read_bytes;

// Logs the file access since the last call, under `phase`.
static void file_stats(const char* phase)
{
    ESP_LOGI("file",
             "%s: %u opens (%u missing) in %d ms, %u KB read in %d ms, %u seeks in %d ms",
             phase,
             stat_opens,
             stat_missing,
             (int)(stat_open_us / 1000),
             (unsigned)(stat_read_bytes / 1024),
             (int)(stat_read_us / 1000),
             stat_seeks,
             (int)(stat_seek_us / 1000));
    stat_opens = stat_missing = stat_seeks = 0;
    stat_open_us = stat_read_us = stat_seek_us = 0;
    stat_read_bytes = 0;
}

extern "C" FILE* __wrap_fopen(const char* path, const char* mode)
{
    static unsigned opens = 0;
    int64_t start = esp_timer_get_time();
    FILE* f;
    bool reading = mode != nullptr && mode[0] == 'r' && strchr(mode, '+') == nullptr && strchr(mode, 'w') == nullptr;
    profiler_io = PROFILER_IO_OPEN;
    if (!reading) {
        dircache_forget(); // a file may appear
        filepool_flush();  // and kept files may change
        f = __real_fopen(path, mode);
    } else if (dircache_missing(path)) {
        errno = ENOENT;
        f = nullptr;
    } else if ((f = filepool_take(path)) == nullptr) {
        f = __real_fopen(path, mode);
        filepool_opened(f, path);
    }
    profiler_io = PROFILER_IO_NONE;
    int64_t took_us = esp_timer_get_time() - start;
    int took = (int)(took_us / 1000);
    stat_opens++;
    stat_missing += f == nullptr;
    stat_open_us += took_us;
    opens++;
    if (took > 300) {
        ESP_LOGI("file", "open #%u %s (%s): %s, %d ms", opens, path, mode, f ? "ok" : "missing", took);
    }
    return f;
}

extern "C" int __real_fclose(FILE* stream);

extern "C" int __wrap_fclose(FILE* stream)
{
    if (filepool_closed(stream)) {
        return 0;
    }
    return __real_fclose(stream);
}

// Big reads skip stdio. The SD card controller can only DMA into buffers
// that are aligned to the cache line; for any other buffer the driver reads
// through a 2 KB bounce buffer, four sectors per command. So read into an
// aligned buffer of our own, placed so that the whole sectors FatFS reads
// straight into it land aligned, and copy from there.
#define BIG_READ     (16 * 1024)
#define BOUNCE_SIZE  (128 * 1024)
#define BOUNCE_ALIGN 128
#define FAT_SECTOR   4096 // CONFIG_FATFS_SECTOR_4096

static size_t big_read(void* ptr, size_t want, FILE* stream)
{
    static uint8_t* bounce = nullptr;
    if (bounce == nullptr) {
        bounce = (uint8_t*)heap_caps_aligned_alloc(BOUNCE_ALIGN, BOUNCE_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
        if (bounce == nullptr) {
            return SIZE_MAX;
        }
    }
    long pos = ftell(stream);
    int fd = fileno(stream);
    if (pos < 0 || fd < 0 || lseek(fd, pos, SEEK_SET) != pos) {
        return SIZE_MAX;
    }
    size_t done = 0;
    while (done < want) {
        // FatFS reads up to the next sector boundary through its own cache,
        // and the whole sectors after that straight into the buffer.
        size_t head = (FAT_SECTOR - (pos + done) % FAT_SECTOR) % FAT_SECTOR;
        size_t shift = (BOUNCE_ALIGN - head % BOUNCE_ALIGN) % BOUNCE_ALIGN;
        size_t n = want - done < BOUNCE_SIZE - shift ? want - done : BOUNCE_SIZE - shift;
        ssize_t got = read(fd, bounce + shift, n);
        if (got <= 0) {
            break;
        }
        memcpy((uint8_t*)ptr + done, bounce + shift, got);
        done += got;
        if ((size_t)got < n) {
            break;
        }
    }
    // Put stdio where the file now is.
    __real_fseek(stream, pos + done, SEEK_SET);
    return done;
}

extern "C" size_t __wrap_fread(void* ptr, size_t size, size_t count, FILE* stream)
{
    int64_t start = esp_timer_get_time();
    profiler_io = PROFILER_IO_READ;
    size_t res = SIZE_MAX;
    if (size > 0 && size * count >= BIG_READ) {
        res = big_read(ptr, size * count, stream);
        if (res != SIZE_MAX) {
            res /= size;
        }
    }
    if (res == SIZE_MAX) {
        res = __real_fread(ptr, size, count, stream);
    }
    profiler_io = PROFILER_IO_NONE;
    int64_t took_us = esp_timer_get_time() - start;
    int took = (int)(took_us / 1000);
    crashlog_progress();
    stat_read_us += took_us;
    stat_read_bytes += res * size;
    if (took > 300) {
        ESP_LOGW("file", "slow read of %u bytes: %d ms", (unsigned)(size * count), took);
    }
    return res;
}


extern "C" int __wrap_fseek(FILE* stream, long offset, int whence)
{
    int64_t start = esp_timer_get_time();
    profiler_io = PROFILER_IO_SEEK;
    int res = __real_fseek(stream, offset, whence);
    profiler_io = PROFILER_IO_NONE;
    int64_t took_us = esp_timer_get_time() - start;
    stat_seeks++;
    stat_seek_us += took_us;
    if (took_us > 300000) {
        ESP_LOGW("file", "slow seek to %ld: %d ms", offset, (int)(took_us / 1000));
    }
    return res;
}

// The engine looks up the on-disk spelling of every file name it sets (see
// Resolve_File in common/file.cpp): it lists each directory of the path,
// every time. Cached listings do the same without the SD card.
extern "C" void __real__Z12Resolve_FilePc(char* fname);

extern "C" void __wrap__Z12Resolve_FilePc(char* fname)
{
    // A relative name: there is no current directory here, so upstream
    // would not find it either.
    if (fname == nullptr || fname[0] != '/') {
        return;
    }
    if (!dircache_resolve(fname)) {
        __real__Z12Resolve_FilePc(fname);
    }
}
