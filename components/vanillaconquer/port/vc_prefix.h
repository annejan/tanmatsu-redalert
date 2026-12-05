// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Force-included before every engine source file (see CMakeLists.txt).
//
// Fixes clashes between the engine's POSIX fallbacks and ESP-IDF's newlib
// without touching the upstream sources.
#pragma once

#include <string.h>

// common/wwstd.h defines its own static strupr(); newlib already declares an
// extern one. Rename the engine's after newlib's declaration is in.
#define strupr vc_strupr

// Claim common/sockets.h's include guard with a version that leaves lwIP out
// (see shim/vc_sockets.h).
#include "../shim/vc_sockets.h"
