// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// common/sockets.h stand-in for the Tanmatsu build. Force-included through
// port/vc_prefix.h so that its include guard is set before upstream's file
// is reached.
//
// redalert/function.h includes sockets.h everywhere. Upstream's version pulls
// in lwIP, which pulls in FreeRTOS, whose list.h and queue.h use the same
// include guards (LIST_H, QUEUE_H) as the engine's own list.h and queue.h and
// so hide them. Networking is not built yet, so only the names remain.
#ifndef COMMON_SOCKETS_H
#define COMMON_SOCKETS_H

#ifdef NETWORKING
#error "Networking needs a sockets.h that does not clash with FreeRTOS"
#endif

#include <errno.h>
#include <sys/types.h>
#include <unistd.h>

typedef int SOCKET;
#define INVALID_SOCKET  (-1)
#define SOCKET_ERROR    (-1)
#define LastSocketError (errno)

static inline int socket_startup(void)
{
    return 0;
}
static inline int socket_cleanup(void)
{
    return 0;
}

#endif /* COMMON_SOCKETS_H */
