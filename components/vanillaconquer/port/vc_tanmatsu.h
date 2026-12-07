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
// The same folder as the user sees it on the card in a card reader.
#define VC_CARD_DIR "/redalert"

// Run the game on a task with a large PSRAM stack. Returns once the task has
// started; the game restarts the badge into the launcher when it quits.
void vc_tanmatsu_start(void);

// Feed a relative mouse movement / button from a USB mouse (any task).
void vc_input_mouse_move(int dx, int dy);
void vc_input_mouse_button(int button, bool pressed); // 0 left, 1 right, 2 middle
void vc_input_mouse_wheel(int steps);

// Called on the game task when the player starts network play, before the
// engine opens its socket. Returns true once there is a network. The app sets
// it (main/network.c), so the engine component does not depend on Wi-Fi.
void vc_set_network_hook(bool (*connect)(void));

#ifdef __cplusplus
}

// Engine side (C++ only).

// The game asked to quit.
[[noreturn]] void vc_tanmatsu_quit(void);
#endif
