// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SDL.h stand-in for the Tanmatsu build of Vanilla Conquer.
//
// The build defines SDL_BUILD/SDL2_BUILD to take the engine's portable code
// paths. Outside the SDL backends (which this build does not compile) the
// engine only names the scancode enum and SDL_PushEvent(SDL_QUIT), used by
// redalert/startup.cpp to ask the event loop to quit. port/vc_tanmatsu.cpp
// implements SDL_PushEvent.
#pragma once

#include "SDL_scancode.h"

#define SDL_QUIT 0x100

typedef union SDL_Event
{
    unsigned int type;
    unsigned char padding[56];
} SDL_Event;

int SDL_PushEvent(SDL_Event* event);
