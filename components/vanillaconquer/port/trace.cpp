// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Logs the engine's big steps without changing its sources. Each engine
// function below is linked with -Wl,--wrap=<mangled name>, so calls to it
// from other files land here first. The log goes to the SD card (sdlog.c).

#include "esp_log.h"

static const char TAG[] = "trace";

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

// File access: totals per phase, and every open and read
// that takes longer than 300 ms. A stall on the SD card shows up here.
#include <cstdio>
#include "crashlog.h"
#include "dircache.h"
#include <cerrno>
#include <cstring>
#include "esp_timer.h"

extern "C" FILE* __real_fopen(const char* path, const char* mode);
extern "C" size_t __real_fread(void* ptr, size_t size, size_t count, FILE* stream);

// Totals since the last file_stats() call.
static unsigned stat_opens, stat_missing;
static int64_t stat_open_us, stat_read_us;
static uint64_t stat_read_bytes;

// Logs the file access since the last call, under `phase`.
static void file_stats(const char* phase)
{
    ESP_LOGI("file",
             "%s: %u opens (%u missing) in %d ms, %u KB read in %d ms",
             phase,
             stat_opens,
             stat_missing,
             (int)(stat_open_us / 1000),
             (unsigned)(stat_read_bytes / 1024),
             (int)(stat_read_us / 1000));
    stat_opens = stat_missing = 0;
    stat_open_us = stat_read_us = 0;
    stat_read_bytes = 0;
}

extern "C" FILE* __wrap_fopen(const char* path, const char* mode)
{
    static unsigned opens = 0;
    int64_t start = esp_timer_get_time();
    FILE* f;
    bool reading = mode != nullptr && mode[0] == 'r' && strchr(mode, '+') == nullptr && strchr(mode, 'w') == nullptr;
    if (!reading) {
        dircache_forget(); // a file may appear
        f = __real_fopen(path, mode);
    } else if (dircache_missing(path)) {
        errno = ENOENT;
        f = nullptr;
    } else {
        f = __real_fopen(path, mode);
    }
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

extern "C" size_t __wrap_fread(void* ptr, size_t size, size_t count, FILE* stream)
{
    int64_t start = esp_timer_get_time();
    size_t res = __real_fread(ptr, size, count, stream);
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
