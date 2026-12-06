// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Wi-Fi for network play.
#pragma once

#include <stdbool.h>

/// Switch the radio off at start-up. ESP-Hosted's SDIO link to the radio
/// shares the SD/MMC controller with the card, and a live link makes SD card
/// reads stall now and then, for up to a minute. The radio only comes on when
/// the player starts network play.
void network_radio_off(void);

/// Let the game join a network the launcher has stored when the player starts
/// network play (not before: see network.c).
void network_enable(void);
