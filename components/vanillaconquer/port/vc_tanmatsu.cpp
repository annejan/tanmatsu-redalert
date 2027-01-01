// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Starts the engine on its own task and gives it a way out.

#include "vc_tanmatsu.h"

#include <SDL.h>

#include "badge_script.h"
#include "crashlog.h"
#include "dircache.h"
#include "display.h"
#include "profiler.h"
#include "sdlog.h"

#include "bsp/device.h"
#include "bsp/input.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <unistd.h>

static const char TAG[] = "redalert";

// redalert/startup.cpp
int main(int argc, char* argv[]);

// The engine's call chains run deep (it was written for a 32-bit DOS
// extender with a large stack). The stack lives in PSRAM.
#define GAME_STACK_SIZE (256 * 1024)

static void game_task(void* arg)
{
    static char arg0[] = VC_DATA_DIR "/vanillara";
    static char* argv[] = {arg0, nullptr};

    ESP_LOGI(TAG, "Starting Red Alert, data in %s", VC_DATA_DIR);
    int result = main(1, argv);
    ESP_LOGI(TAG, "Red Alert returned %d", result);
    vc_tanmatsu_quit();
}

static TaskHandle_t game_handle = nullptr;

// A failed allocation is logged at once (warnings reach the SD card before
// anything else can go wrong): what was asked for, and what was left.
static void alloc_failed(size_t size, uint32_t caps, const char* function)
{
    ESP_LOGW(TAG,
             "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free (largest %u), PSRAM %u free",
             (unsigned)size,
             (unsigned)caps,
             function ? function : "?",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

#ifndef VC_RELEASE
// Every two seconds: is the game task alive, and how much memory is left.
static void heartbeat_task(void* arg)
{
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        ESP_LOGI(TAG,
                 "alive: internal %u free (largest %u, DMA %u), PSRAM %u free (largest %u), game stack %u words left",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                 game_handle ? (unsigned)uxTaskGetStackHighWaterMark(game_handle) : 0u);
        sdlog_sync();
    }
}
#endif

extern "C" void vc_tanmatsu_start(void)
{
    heap_caps_register_failed_alloc_callback(alloc_failed);
    // A debug build restarts into the game after a crash or a stall, so that
    // this run can log the report (see crashlog.c). Then go to the launcher.
    bool crashed = crashlog_report();
    crashed = crashlog_report_stall() || crashed;
    if (crashed) {
        ESP_LOGW(TAG, "Report written to the log; back to the launcher");
        sdlog_stop();
        bsp_device_restart_to_launcher();
    }
    crashlog_watch();
    esp_reset_reason_t reason = esp_reset_reason();
    if (reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT) {
        ESP_LOGW(TAG, "The previous run crashed (reset reason %d)", (int)reason);
    }

#ifndef VC_RELEASE
    badge_script_t script = {VC_DATA_DIR, nullptr, display_dump, vc_input_mouse_move};
    if (bsp_input_get_queue(&script.events) == ESP_OK) {
        badge_script_start(&script);
    }
#endif
    TaskHandle_t& handle = game_handle;
    BaseType_t res = xTaskCreatePinnedToCoreWithCaps(
        game_task, "redalert", GAME_STACK_SIZE, nullptr, 5, &handle, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (res != pdPASS) {
        ESP_LOGE(TAG, "Could not start the game task");
    }
#ifndef VC_RELEASE
    xTaskCreatePinnedToCore(heartbeat_task, "ra-heartbeat", 3072, nullptr, 2, nullptr, 1);
#endif
#ifdef VC_PROFILE_STARTUP
    profiler_start(handle, 0);  // until the main menu: see trace.cpp
#endif
}

void vc_tanmatsu_quit(void)
{
    ESP_LOGI(TAG, "Quitting to the launcher");
    fflush(stderr);
    sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

// redalert/startup.cpp pushes SDL_QUIT to end the event loop on exit.
int SDL_PushEvent(SDL_Event* event)
{
    if (event != nullptr && event->type == SDL_QUIT) {
        vc_tanmatsu_quit();
    }
    return 1;
}

// The engine calls exit() when it is done or gives up. On the badge that
// means going back to the launcher (linked with -Wl,--wrap=exit).
extern "C" [[noreturn]] void __wrap_exit(int status)
{
    ESP_LOGI(TAG, "exit(%d)", status);
    vc_tanmatsu_quit();
}

// The engine sleeps with nanosleep() (common/mssleep.h); ESP-IDF's libc has
// usleep(), which sleeps through FreeRTOS and busy-waits the remainder.
extern "C" int nanosleep(const struct timespec* req, struct timespec* rem)
{
    if (req == nullptr || req->tv_nsec < 0 || req->tv_nsec >= 1000000000L) {
        errno = EINVAL;
        return -1;
    }
    uint64_t us = (uint64_t)req->tv_sec * 1000000u + (uint64_t)req->tv_nsec / 1000u;
    while (us > 0) {
        useconds_t chunk = us > 1000000u ? 1000000u : (useconds_t)us;
        usleep(chunk);
        us -= chunk;
    }
    if (rem != nullptr) {
        rem->tv_sec = 0;
        rem->tv_nsec = 0;
    }
    return 0;
}

// Upstream turns on the Remastered Collection's "big shape buffer" here: every
// sprite frame is kept uncompressed, in a 12 MB buffer plus 2 MB per theater.
// That does not fit in the badge's PSRAM next to the game, so leave it off and
// decompress frames when they are drawn, as the 1996 game did
// (linked with -Wl,--wrap=_Z27Check_Use_Compressed_Shapesv).
extern "C" void __wrap__Z27Check_Use_Compressed_Shapesv(void)
{
    ESP_LOGI(TAG, "Keeping sprites compressed (no big shape buffer)");
}

// The engine counts an expansion as installed when its EXPAND.MIX or
// EXPAND2.MIX is there, and then asks for the expansion's CD when it needs
// it. Without the CD (the MAIN.MIX in /redalert/counterstrike or
// /redalert/aftermath) a skirmish quits at once: on a PC the game would have
// asked to insert the CD. Count an expansion only with its CD folder too.
// Linked with -Wl,--wrap for both functions.
static bool expansion_cd_present(const char* folder)
{
    char path[96];
    snprintf(path, sizeof(path), VC_DATA_DIR "/%s/MAIN.MIX", folder);
    dircache_resolve(path);  // the names on the card may be in lower case
    bool present = access(path, F_OK) == 0;
    if (!present) {
        ESP_LOGW(TAG, "No %s: the expansion is off without it", path);
    }
    return present;
}

extern "C" bool __real__Z26Is_Counterstrike_Installedv(void);
extern "C" bool __wrap__Z26Is_Counterstrike_Installedv(void)
{
    static int cd = -1;
    if (!__real__Z26Is_Counterstrike_Installedv()) {
        return false;
    }
    if (cd < 0) {
        cd = expansion_cd_present("counterstrike");
    }
    return cd;
}

extern "C" bool __real__Z22Is_Aftermath_Installedv(void);
extern "C" bool __wrap__Z22Is_Aftermath_Installedv(void)
{
    static int cd = -1;
    if (!__real__Z22Is_Aftermath_Installedv()) {
        return false;
    }
    if (cd < 0) {
        cd = expansion_cd_present("aftermath");
    }
    return cd;
}

// Network play: join Wi-Fi only when the player asks for it (see
// vc_set_network_hook). The radio's SDIO link shares the SD/MMC controller
// with the SD card, and a Wi-Fi link that keeps trying to connect in the
// background starves the card. Linked with -Wl,--wrap=_Z12Init_Networkv.
static bool (*network_hook)(void) = nullptr;

extern "C" void vc_set_network_hook(bool (*connect)(void))
{
    network_hook = connect;
}

extern "C" bool __real__Z12Init_Networkv(void);
extern "C" bool __wrap__Z12Init_Networkv(void)
{
    if (network_hook == nullptr || !network_hook()) {
        ESP_LOGW(TAG, "No network: network play is not available");
        return false;
    }
    return __real__Z12Init_Networkv();
}
