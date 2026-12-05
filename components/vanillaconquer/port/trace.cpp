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
bool __wrap__Z9Init_GameiPPc(int argc, char** argv)
{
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
    ESP_LOGI(TAG, "Play_Movie #%d start", movie);
    __real__Z10Play_Movie6VQType9ThemeTypebb(movie, theme, clrscrn, immediate);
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
