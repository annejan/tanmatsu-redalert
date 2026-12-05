// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wi-Fi for network play.
#pragma once

#include <stdbool.h>

/// Power the radio and start ESP-Hosted. Call this before mounting the SD
/// card: ESP-Hosted's SDIO link to the radio shares the SD/MMC controller with
/// the card, and the BSP expects ESP-Hosted to set the controller up first.
/// Returns false when the radio does not answer.
bool network_start_radio(void);

/// Let the game join a network the launcher has stored when the player starts
/// network play (not before: see network.c).
void network_enable(void);
