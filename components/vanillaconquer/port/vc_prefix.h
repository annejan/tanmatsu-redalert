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
#endif
