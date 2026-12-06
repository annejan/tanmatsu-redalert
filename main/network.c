// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wi-Fi for network play, the way ssh-konsool does it: power the ESP32-C6
// radio, start ESP-Hosted and join whatever network the launcher has stored.
// All of that waits until the player starts network play: with the radio on,
// SD card reads stall now and then (see network.h).
// The game's network mode (IPX emulated over UDP broadcast, see
// common/wspudp.cpp) finds the interface through getifaddrs().

#include "network.h"

#include "bsp/power.h"
#include "esp_heap_caps.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include <stdlib.h>
#include <string.h>
#include "esp_wifi_types.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "wifi_connection.h"
#include "wifi_remote.h"
#include "wifi_settings.h"
#include "crashlog.h"
#include "vc_tanmatsu.h"

static char const TAG[] = "network";

static bool radio_ready = false;

static void on_disconnected(void* arg, esp_event_base_t base, int32_t id, void* data);

void network_radio_off(void) {
    bsp_radio_state_t state = BSP_POWER_RADIO_STATE_OFF;
    bsp_power_get_radio_state(&state);
    if (state != BSP_POWER_RADIO_STATE_OFF) {
        bsp_power_set_radio_state(BSP_POWER_RADIO_STATE_OFF);
    }
}

static bool start_radio(void) {
    ESP_LOGW(TAG, "Starting the radio");
    bsp_radio_state_t previous = BSP_POWER_RADIO_STATE_OFF;
    bsp_power_get_radio_state(&previous);
    if (previous != BSP_POWER_RADIO_STATE_OFF) {
        // ESP-Hosted does not survive being re-opened on a live link.
        bsp_power_set_radio_state(BSP_POWER_RADIO_STATE_OFF);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    bsp_power_set_radio_state(BSP_POWER_RADIO_STATE_APPLICATION);

    if (wifi_remote_initialize() != ESP_OK) {
        ESP_LOGE(TAG, "The radio is not responding");
        return false;
    }
    radio_ready = true;
    return true;
}

// Joins a stored network. Not at start-up: a Wi-Fi link that keeps trying to
// connect keeps the shared SD/MMC controller busy, and the game loads its data
// from the SD card. When no network answers, disconnect, so the link goes
// quiet again. Runs on join_task (see network_join).
// Scans, and returns the slot of the stored network with the strongest
// signal, or -1 when none is in range.
static int find_best_stored_network(void) {
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();

    int               best    = -1;
    int               best_rssi = -1000;
    uint16_t          count   = 0;
    wifi_ap_record_t* records = calloc(32, sizeof(wifi_ap_record_t));
    // The first scan right after the network stack starts can come back
    // empty: scan once more then. (esp_wifi_scan_get_ap_num() always says 0
    // over ESP-Hosted, so count the records.)
    for (int scan = 0; records != NULL && scan < 2 && count == 0; scan++) {
        count = 32;
        if (esp_wifi_scan_start(NULL, true) != ESP_OK || esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) {
            count = 0;
        }
    }
    for (int index = 0; index < WIFI_SETTINGS_MAX && count > 0; index++) {
        wifi_settings_t settings;
        if (wifi_settings_get((uint8_t)index, &settings) != ESP_OK) {
            continue;
        }
        for (int r = 0; r < count; r++) {
            if (strncmp((const char*)records[r].ssid, settings.ssid, sizeof(settings.ssid)) == 0 &&
                records[r].rssi > best_rssi) {
                best      = index;
                best_rssi = records[r].rssi;
            }
        }
    }
    free(records);
    ESP_LOGW(TAG, "Scan found %u networks; best stored one is slot %d (%d dBm)", count, best, best_rssi);

    // Stop now and let the events of that arrive before connecting.
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(800));
    return best;
}

static bool join_stored_network(void) {
    static bool stack_ready = false;

    // The stack first: wifi_connection_is_connected() reads an event group
    // that only exists once the stack is up.
    if (!stack_ready) {
        ESP_LOGW(TAG, "Starting the network stack");
        if (wifi_connection_init_stack() != ESP_OK) {
            ESP_LOGE(TAG, "Failed to start the network stack");
            return false;
        }
        stack_ready = true;
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_disconnected, NULL);
    }
    if (wifi_connection_is_connected()) {
        return true;
    }

    // Pick the strongest stored network that is in range, and try only that.
    // Trying the stored networks one after the other does not work over
    // ESP-Hosted: wifi_connection_connect() starts by stopping the previous
    // attempt, those events arrive late, and the library takes them as the
    // new attempt failing.
    int best = find_best_stored_network();
    if (best < 0) {
        ESP_LOGW(TAG, "None of the stored networks is in range");
        return false;
    }

    for (int attempt = 0; attempt < 2; attempt++) {
        if (wifi_connection_connect((uint16_t)best, 3) != ESP_OK) {
            break;
        }
        int64_t started = esp_timer_get_time();
        if (wifi_connection_await(15000)) {
            esp_netif_ip_info_t* ip = wifi_get_ip_info();
            if (ip != NULL) {
                ESP_LOGW(TAG, "Connected, address " IPSTR ", netmask " IPSTR, IP2STR(&ip->ip), IP2STR(&ip->netmask));
            }
            return true;
        }
        if (esp_timer_get_time() - started > 2000000) {
            break;  // a real failure, not a late event
        }
        vTaskDelay(pdMS_TO_TICKS(1000));  // let the late events arrive, then once more
    }

    ESP_LOGW(TAG, "Could not join a stored network");
    wifi_connection_disconnect();
    return false;
}

// Why the access point let us go (wifi_err_reason_t: 15 is a wrong password,
// 201 no access point with that name, 202 authentication failed, ...).
static void on_disconnected(void* arg, esp_event_base_t base, int32_t id, void* data) {
    (void)arg;
    (void)base;
    (void)id;
    const wifi_event_sta_disconnected_t* event = data;
    ESP_LOGW(TAG, "Disconnected from '%.*s', reason %d, signal %d dBm", event->ssid_len, (const char*)event->ssid,
             event->reason, event->rssi);
}

static SemaphoreHandle_t join_done   = NULL;
static volatile bool     join_result = false;

static void join_task(void* arg) {
    (void)arg;
    join_result = (radio_ready || start_radio()) && join_stored_network();
    xSemaphoreGive(join_done);
    vTaskDelete(NULL);
}

// The hook the game calls when the player starts network play. The game task
// has its stack in PSRAM, and Wi-Fi setup reads the stored networks from
// flash (NVS); while flash is busy the cache is off and a PSRAM stack cannot
// be used. So do the work on a task with its stack in internal RAM, and wait.
static bool network_join(void) {
    if (join_done == NULL) {
        join_done = xSemaphoreCreateBinary();
    }
    ESP_LOGW(TAG, "Network play: joining Wi-Fi; internal %u free (largest %u)",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    if (xTaskCreatePinnedToCore(join_task, "wifi-join", 8192, NULL, 5, NULL, 1) != pdPASS) {
        return false;
    }
    crashlog_pause(true);  // the game waits for this on purpose
    xSemaphoreTake(join_done, portMAX_DELAY);
    crashlog_pause(false);
    return join_result;
}

void network_enable(void) {
    vc_set_network_hook(network_join);
}
