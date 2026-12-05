// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wi-Fi for network play, the way ssh-konsool does it: power the ESP32-C6
// radio, start ESP-Hosted and join whatever network the launcher has stored.
// Joining waits until the player starts network play.
// The game's network mode (IPX emulated over UDP broadcast, see
// common/wspudp.cpp) finds the interface through getifaddrs().

#include "network.h"

#include "bsp/power.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "wifi_connection.h"
#include "wifi_remote.h"
#include "vc_tanmatsu.h"

static char const TAG[] = "network";

static bool radio_ready = false;

bool network_start_radio(void) {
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

// Joins a stored network, on the game task (the game shows its "please stand
// by" screen meanwhile). Not at start-up: a Wi-Fi link that keeps trying to
// connect keeps the shared SD/MMC controller busy, and the game loads its data
// from the SD card. When no network answers, disconnect, so the link goes
// quiet again.
static bool network_join(void) {
    static bool stack_ready = false;

    if (wifi_connection_is_connected()) {
        return true;
    }
    if (!stack_ready) {
        if (wifi_connection_init_stack() != ESP_OK) {
            ESP_LOGE(TAG, "Failed to start the network stack");
            return false;
        }
        stack_ready = true;
    }

    ESP_LOGI(TAG, "Joining a stored network");
    if ((wifi_connect_try_all() != ESP_OK && !wifi_connection_is_connected()) || !wifi_connection_await(10000)) {
        ESP_LOGW(TAG, "Could not join a network");
        wifi_connection_disconnect();
        return false;
    }

    esp_netif_ip_info_t* ip = wifi_get_ip_info();
    if (ip != NULL) {
        ESP_LOGI(TAG, "Connected, address " IPSTR ", netmask " IPSTR, IP2STR(&ip->ip), IP2STR(&ip->netmask));
    }
    return true;
}

void network_enable(void) {
    if (radio_ready) {
        vc_set_network_hook(network_join);
    }
}
