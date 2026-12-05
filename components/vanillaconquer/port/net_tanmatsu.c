// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// getifaddrs() for lwIP (see shim/ifaddrs.h): one entry per network interface
// that is up and has an IPv4 address, with its directed broadcast address.

#include "ifaddrs.h"

#include <stdlib.h>
#include <string.h>

#include "esp_netif.h"
#include "lwip/inet.h"

struct ifaddrs_entry {
    struct ifaddrs     ifa;
    struct sockaddr_in addr;
    struct sockaddr_in netmask;
    struct sockaddr_in broadcast;
    char               name[8];
};

static void set_address(struct sockaddr_in* sa, uint32_t address) {
    memset(sa, 0, sizeof(*sa));
    sa->sin_len         = sizeof(*sa);
    sa->sin_family      = AF_INET;
    sa->sin_addr.s_addr = address;
}

int getifaddrs(struct ifaddrs** ifap) {
    *ifap = NULL;
    struct ifaddrs* last = NULL;

    esp_netif_t* netif = NULL;
    while ((netif = esp_netif_next_unsafe(netif)) != NULL) {
        esp_netif_ip_info_t info;
        if (!esp_netif_is_netif_up(netif) || esp_netif_get_ip_info(netif, &info) != ESP_OK || info.ip.addr == 0) {
            continue;
        }

        struct ifaddrs_entry* entry = calloc(1, sizeof(*entry));
        if (entry == NULL) {
            break;
        }
        set_address(&entry->addr, info.ip.addr);
        set_address(&entry->netmask, info.netmask.addr);
        set_address(&entry->broadcast, info.ip.addr | ~info.netmask.addr);
        esp_netif_get_netif_impl_name(netif, entry->name);

        entry->ifa.ifa_name      = entry->name;
        entry->ifa.ifa_addr      = (struct sockaddr*)&entry->addr;
        entry->ifa.ifa_netmask   = (struct sockaddr*)&entry->netmask;
        entry->ifa.ifa_broadaddr = (struct sockaddr*)&entry->broadcast;

        if (last == NULL) {
            *ifap = &entry->ifa;
        } else {
            last->ifa_next = &entry->ifa;
        }
        last = &entry->ifa;
    }
    return 0;
}

void freeifaddrs(struct ifaddrs* ifa) {
    while (ifa != NULL) {
        struct ifaddrs* next = ifa->ifa_next;
        free(ifa);  // ifa is the first member of its ifaddrs_entry
        ifa = next;
    }
}

// redalert/stats.cpp puts the host name in its statistics packet. newlib
// declares gethostname() but has none: answer with the Wi-Fi host name.
int gethostname(char* name, size_t len) {
    const char*  hostname = NULL;
    esp_netif_t* netif    = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif == NULL || esp_netif_get_hostname(netif, &hostname) != ESP_OK || hostname == NULL) {
        hostname = "tanmatsu";
    }
    strlcpy(name, hostname, len);
    return 0;
}
