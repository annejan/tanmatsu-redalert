// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Force-included before every source file of the component (see
// CMakeLists.txt).
//
// Fixes clashes between the engine's POSIX fallbacks and ESP-IDF's newlib
// without touching the upstream sources.
#pragma once

#include <string.h>

// common/wwstd.h defines its own static strupr(); newlib already declares an
// extern one. Rename the engine's after newlib's declaration is in.
#define strupr vc_strupr

#if defined(VC_ENGINE_SOURCE) && defined(__cplusplus)
// Upstream's common/sockets.h includes the lwIP socket headers, which include
// FreeRTOS. FreeRTOS's list.h and queue.h use the include guards LIST_H and
// QUEUE_H, the same as the engine's redalert/list.h and common/queue.h, and
// would hide them. So bring sockets.h (and with it FreeRTOS) in first, then
// release the two guards for the engine's headers. Engine sources do not
// include FreeRTOS themselves, so nothing reads those headers a second time.
// Port sources include FreeRTOS directly and do not get this.
#include "sockets.h"
#undef LIST_H
#undef QUEUE_H

// common/wsproto.cpp sets SO_RCVBUF and SO_SNDBUF and asserts that it worked.
// lwIP has no SO_SNDBUF, and SO_RCVBUF only when configured. The sizes are a
// hint, so let those two pass when lwIP does not know them.
static inline int vc_setsockopt(int s, int level, int optname, const void* optval, socklen_t optlen)
{
    int res = lwip_setsockopt(s, level, optname, optval, optlen);
    if (res != 0 && level == SOL_SOCKET && (optname == SO_SNDBUF || optname == SO_RCVBUF)) {
        return 0;
    }
    return res;
}
#define setsockopt vc_setsockopt

// Network play diagnostics: log the first packets in each direction and the
// first failures (common/wspudp.cpp clears socket errors silently).
#include "esp_log.h"
static inline ssize_t vc_sendto(int s, const void* data, size_t size, int flags, const struct sockaddr* to, socklen_t tolen)
{
    static unsigned sent = 0, failed = 0;
    ssize_t res = lwip_sendto(s, data, size, flags, to, tolen);
    const struct sockaddr_in* in = (const struct sockaddr_in*)to;
    if (res < 0 ? failed++ < 5 : sent++ < 5) {
        ESP_LOGW("udp", "sendto %s:%u, %u bytes: %d (errno %d)", inet_ntoa(in->sin_addr), (unsigned)ntohs(in->sin_port),
                 (unsigned)size, (int)res, res < 0 ? errno : 0);
    }
    return res;
}
static inline ssize_t vc_recvfrom(int s, void* mem, size_t len, int flags, struct sockaddr* from, socklen_t* fromlen)
{
    static unsigned received = 0;
    ssize_t res = lwip_recvfrom(s, mem, len, flags, from, fromlen);
    if (res > 0 && received++ < 5) {
        ESP_LOGW("udp", "recvfrom %s, %d bytes", inet_ntoa(((struct sockaddr_in*)from)->sin_addr), (int)res);
    }
    return res;
}
#define sendto vc_sendto
#define recvfrom vc_recvfrom
#endif
