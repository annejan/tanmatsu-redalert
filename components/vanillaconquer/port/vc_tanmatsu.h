// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Glue between the ESP-IDF app (main/) and the Vanilla Conquer engine.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Mount point of the SD card and the folder the game data lives in.
#define VC_SD_MOUNT "/sd"
#define VC_DATA_DIR VC_SD_MOUNT "/redalert"

// Run the game on a task with a large PSRAM stack. Returns once the task has
// started; the game restarts the badge into the launcher when it quits.
void vc_tanmatsu_start(void);

#ifdef __cplusplus
}

// Engine side (C++ only).

// Feed a relative mouse movement / button from a USB mouse (any task).
void vc_input_mouse_move(int dx, int dy);
void vc_input_mouse_button(int button, bool pressed); // 0 left, 1 right, 2 middle
void vc_input_mouse_wheel(int steps);

// The game asked to quit.
[[noreturn]] void vc_tanmatsu_quit(void);
#endif
