// Starts the engine on its own task and gives it a way out.

#include "vc_tanmatsu.h"

#include <SDL.h>

#include "bsp/device.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

#include <cerrno>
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

extern "C" void vc_tanmatsu_start(void)
{
    TaskHandle_t handle = nullptr;
    BaseType_t res = xTaskCreatePinnedToCoreWithCaps(
        game_task, "redalert", GAME_STACK_SIZE, nullptr, 5, &handle, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (res != pdPASS) {
        ESP_LOGE(TAG, "Could not start the game task");
    }
}

void vc_tanmatsu_quit(void)
{
    ESP_LOGI(TAG, "Quitting to the launcher");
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
