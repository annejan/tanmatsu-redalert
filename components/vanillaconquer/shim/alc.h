// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// alc.h stand-in for the Tanmatsu build of Vanilla Conquer. See al.h.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ALCdevice ALCdevice;
typedef struct ALCcontext ALCcontext;
typedef char ALCboolean;
typedef char ALCchar;
typedef int ALCint;
typedef int ALCenum;

ALCdevice* alcOpenDevice(const ALCchar* devicename);
ALCboolean alcCloseDevice(ALCdevice* device);
ALCcontext* alcCreateContext(ALCdevice* device, const ALCint* attrlist);
void alcDestroyContext(ALCcontext* context);
ALCboolean alcMakeContextCurrent(ALCcontext* context);
ALCdevice* alcGetContextsDevice(ALCcontext* context);
void alcProcessContext(ALCcontext* context);
void alcSuspendContext(ALCcontext* context);

#ifdef __cplusplus
}
#endif
