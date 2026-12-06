// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The part of OpenAL 1.1 that upstream's backends use (see shim/al.h), with a
// small software mixer behind it.
//
// The game thread queues buffers on sources and starts and stops them. The
// audio task (audio.c, core 1) calls mix() for each block of 44100 Hz stereo
// frames. One mutex keeps the two apart; nothing holds it for long.
//
// Semantics follow the OpenAL specification where the backends depend on
// them: alBufferData copies the data, a source that plays past its last
// queued buffer goes to AL_STOPPED with all buffers processed, and
// alSourceStop marks all queued buffers processed.
//
// One deliberate difference: a source that runs out of buffers plays silence
// for STARVE_FRAMES before it stops, if it is a stream (more than one buffer). Upstream streams speech and music
// through two buffers per source, and takes AL_STOPPED as the end of the
// sound. On the badge the game loop can stall longer than one buffer (an SD
// card read), and in OpenAL proper that cuts off the rest of the sentence.

#include "al.h"
#include "alc.h"
#include "audio.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include <cstdint>
#include <cstring>

static const char TAG[] = "minial";

enum
{
    MAX_BUFFERS = 64,
    MAX_SOURCES = 16,
    MAX_QUEUE = 8,
    STARVE_FRAMES = AUDIO_SAMPLE_RATE / 2, // 0.5 s
};

struct Buffer
{
    bool used;
    uint8_t* data;
    size_t size;
    size_t capacity;
    int frames;   // sample frames in data
    int channels; // 1 or 2
    int bits;     // 8 (unsigned) or 16 (signed)
    int freq;
};

struct Source
{
    bool used;
    ALint state;
    int gain;           // 1.0 is 256
    ALuint queue[MAX_QUEUE];
    int queued;         // buffers in the queue, processed ones included
    int processed;      // buffers at the front of the queue that have played
    uint32_t position;  // in the current buffer, 16.16 frames
    int starved;        // frames of silence since the queue ran out
    int fed;            // buffers queued since the last play: 2 or more is a stream
};

static Buffer buffers[MAX_BUFFERS];
static Source sources[MAX_SOURCES];
static SemaphoreHandle_t lock = nullptr;
static ALenum last_error = AL_NO_ERROR;
static volatile bool suspended = false;

// The device and context are only names: there is one of each.
struct ALCdevice
{
    int unused;
};
struct ALCcontext
{
    int unused;
};
static ALCdevice device;
static ALCcontext context;
static bool audio_running = false;

namespace {

struct Locked
{
    Locked()
    {
        xSemaphoreTake(lock, portMAX_DELAY);
    }
    ~Locked()
    {
        xSemaphoreGive(lock);
    }
};

Buffer* Get_Buffer(ALuint id)
{
    if (id == 0 || id > MAX_BUFFERS || !buffers[id - 1].used) {
        return nullptr;
    }
    return &buffers[id - 1];
}

Source* Get_Source(ALuint id)
{
    if (id == 0 || id > MAX_SOURCES || !sources[id - 1].used) {
        return nullptr;
    }
    return &sources[id - 1];
}

void Set_Error(ALenum error)
{
    if (last_error == AL_NO_ERROR) {
        last_error = error;
    }
}

// Reads frame `index` of a buffer as signed 16-bit left and right.
inline void Read_Frame(const Buffer* b, int index, int& left, int& right)
{
    if (b->bits == 16) {
        const int16_t* s = (const int16_t*)b->data + index * b->channels;
        left = s[0];
        right = s[b->channels - 1];
    } else {
        const uint8_t* s = b->data + index * b->channels;
        left = ((int)s[0] - 128) << 8;
        right = ((int)s[b->channels - 1] - 128) << 8;
    }
}

// Adds a playing source into `acc`. Called with the lock held.
void Mix_Source(Source* src, int32_t* acc, int frames)
{
    int out = 0;
    while (out < frames && src->processed < src->queued) {
        const Buffer* b = Get_Buffer(src->queue[src->processed]);
        if (b == nullptr || b->frames == 0) {
            src->processed++;
            src->position = 0;
            continue;
        }
        src->starved = 0;

        uint32_t step = ((uint32_t)b->freq << 16) / AUDIO_SAMPLE_RATE;
        uint32_t end = (uint32_t)b->frames << 16;
        int gain = src->gain;

        while (out < frames && src->position < end) {
            int index = src->position >> 16;
            int frac = (src->position >> 4) & 0xFFF;
            int l0, r0, l1, r1;
            Read_Frame(b, index, l0, r0);
            if (index + 1 < b->frames) {
                Read_Frame(b, index + 1, l1, r1);
            } else {
                l1 = l0;
                r1 = r0;
            }
            int left = l0 + (((l1 - l0) * frac) >> 12);
            int right = r0 + (((r1 - r0) * frac) >> 12);
            acc[out * 2] += (left * gain) >> 8;
            acc[out * 2 + 1] += (right * gain) >> 8;
            src->position += step;
            out++;
        }

        if (src->position >= end) {
            src->position -= end;
            src->processed++;
            if (src->processed < src->queued) {
                // The next buffer may run at another rate; restart at its first frame.
                src->position = 0;
            }
        }
    }

    if (src->processed >= src->queued) {
        // Out of buffers: wait a little for the game to queue more.
        src->position = 0;
        src->starved += frames - out;
        if (src->fed < 2 || src->starved >= STARVE_FRAMES) {
            src->state = AL_STOPPED;
            src->starved = 0;
        }
    }
}

// The audio task's fill callback.
void Mix(int16_t* samples, int frames)
{
    static int32_t acc[512 * 2];
    if (frames > 512) {
        frames = 512;
    }
    memset(acc, 0, sizeof(int32_t) * frames * 2);

    if (!suspended) {
        Locked guard;
        for (auto& src : sources) {
            if (src.used && src.state == AL_PLAYING) {
                Mix_Source(&src, acc, frames);
            }
        }
    }

    // Twice as loud as the game asks: its defaults (sound 40%, music 25%) were
    // set for PC speakers, and the badge's small speaker needs more.
    for (int i = 0; i < frames * 2; i++) {
        int32_t v = acc[i] * 2;
        samples[i] = (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
    }
}

} // namespace

/*
** ALC
*/

ALCdevice* alcOpenDevice(const ALCchar*)
{
    if (lock == nullptr) {
        lock = xSemaphoreCreateMutex();
    }
    if (!audio_running) {
        esp_err_t res = audio_start(Mix);
        if (res != ESP_OK) {
            ESP_LOGE(TAG, "No audio output: %s", esp_err_to_name(res));
            return nullptr;
        }
        audio_running = true;
        ESP_LOGI(TAG, "Audio output running at %d Hz", AUDIO_SAMPLE_RATE);
    }
    return &device;
}

ALCboolean alcCloseDevice(ALCdevice*)
{
    return AL_TRUE;
}

ALCcontext* alcCreateContext(ALCdevice*, const ALCint*)
{
    return &context;
}

void alcDestroyContext(ALCcontext*)
{
}

ALCboolean alcMakeContextCurrent(ALCcontext*)
{
    return AL_TRUE;
}

ALCdevice* alcGetContextsDevice(ALCcontext*)
{
    return &device;
}

void alcProcessContext(ALCcontext*)
{
    suspended = false;
}

void alcSuspendContext(ALCcontext*)
{
    suspended = true;
}

/*
** AL
*/

ALenum alGetError(void)
{
    ALenum error = last_error;
    last_error = AL_NO_ERROR;
    return error;
}

void alGenBuffers(ALsizei n, ALuint* ids)
{
    Locked guard;
    for (ALsizei i = 0; i < n; i++) {
        ids[i] = 0;
        for (int b = 0; b < MAX_BUFFERS; b++) {
            if (!buffers[b].used) {
                buffers[b].used = true;
                buffers[b].size = 0;
                buffers[b].frames = 0;
                ids[i] = b + 1;
                break;
            }
        }
        if (ids[i] == 0) {
            Set_Error(AL_OUT_OF_MEMORY);
        }
    }
}

void alDeleteBuffers(ALsizei n, const ALuint* ids)
{
    Locked guard;
    for (ALsizei i = 0; i < n; i++) {
        Buffer* b = Get_Buffer(ids[i]);
        if (b != nullptr) {
            heap_caps_free(b->data);
            *b = Buffer{};
        }
    }
}

void alBufferData(ALuint id, ALenum format, const ALvoid* data, ALsizei size, ALsizei freq)
{
    int channels, bits;
    switch (format) {
    case AL_FORMAT_MONO8:
        channels = 1;
        bits = 8;
        break;
    case AL_FORMAT_MONO16:
        channels = 1;
        bits = 16;
        break;
    case AL_FORMAT_STEREO8:
        channels = 2;
        bits = 8;
        break;
    case AL_FORMAT_STEREO16:
        channels = 2;
        bits = 16;
        break;
    default:
        Set_Error(AL_INVALID_ENUM);
        return;
    }

    Locked guard;
    Buffer* b = Get_Buffer(id);
    if (b == nullptr || size < 0 || freq <= 0) {
        Set_Error(b == nullptr ? AL_INVALID_NAME : AL_INVALID_VALUE);
        return;
    }
    if ((size_t)size > b->capacity) {
        void* grown = heap_caps_realloc(b->data, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (grown == nullptr) {
            Set_Error(AL_OUT_OF_MEMORY);
            return;
        }
        b->data = (uint8_t*)grown;
        b->capacity = size;
    }
    memcpy(b->data, data, size);
    b->size = size;
    b->channels = channels;
    b->bits = bits;
    b->freq = freq;
    b->frames = size / (channels * bits / 8);
}

void alGenSources(ALsizei n, ALuint* ids)
{
    Locked guard;
    for (ALsizei i = 0; i < n; i++) {
        ids[i] = 0;
        for (int s = 0; s < MAX_SOURCES; s++) {
            if (!sources[s].used) {
                sources[s] = Source{};
                sources[s].used = true;
                sources[s].state = AL_INITIAL;
                sources[s].gain = 256;
                ids[i] = s + 1;
                break;
            }
        }
        if (ids[i] == 0) {
            Set_Error(AL_OUT_OF_MEMORY);
        }
    }
}

void alDeleteSources(ALsizei n, const ALuint* ids)
{
    Locked guard;
    for (ALsizei i = 0; i < n; i++) {
        Source* s = Get_Source(ids[i]);
        if (s != nullptr) {
            *s = Source{};
        }
    }
}

ALboolean alIsSource(ALuint id)
{
    if (lock == nullptr) {
        return AL_FALSE;
    }
    Locked guard;
    return Get_Source(id) != nullptr ? AL_TRUE : AL_FALSE;
}

void alSourcef(ALuint id, ALenum param, ALfloat value)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s == nullptr) {
        Set_Error(AL_INVALID_NAME);
        return;
    }
    if (param != AL_GAIN) {
        Set_Error(AL_INVALID_ENUM);
        return;
    }
    if (value < 0.0f) {
        value = 0.0f;
    } else if (value > 4.0f) {
        value = 4.0f;
    }
    s->gain = (int)(value * 256.0f);
}

void alGetSourcei(ALuint id, ALenum param, ALint* value)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s == nullptr) {
        Set_Error(AL_INVALID_NAME);
        return;
    }
    switch (param) {
    case AL_SOURCE_STATE:
        *value = s->state;
        break;
    case AL_BUFFERS_QUEUED:
        *value = s->queued;
        break;
    case AL_BUFFERS_PROCESSED:
        *value = s->processed;
        break;
    default:
        Set_Error(AL_INVALID_ENUM);
        break;
    }
}

void alSourcePlay(ALuint id)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s == nullptr) {
        Set_Error(AL_INVALID_NAME);
        return;
    }
    if (s->state == AL_PAUSED) {
        s->state = AL_PLAYING;
        return;
    }
    // From the start of the queue, as in OpenAL.
    s->processed = 0;
    s->position = 0;
    s->starved = 0;
    s->fed = s->queued;
    s->state = s->queued > 0 ? AL_PLAYING : AL_STOPPED;
}

void alSourcePause(ALuint id)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s != nullptr && s->state == AL_PLAYING) {
        s->state = AL_PAUSED;
    }
}

void alSourceStop(ALuint id)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s == nullptr) {
        Set_Error(AL_INVALID_NAME);
        return;
    }
    s->state = AL_STOPPED;
    s->processed = s->queued;
    s->position = 0;
    s->starved = 0;
}

void alSourceQueueBuffers(ALuint id, ALsizei n, const ALuint* ids)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s == nullptr) {
        Set_Error(AL_INVALID_NAME);
        return;
    }
    for (ALsizei i = 0; i < n; i++) {
        if (s->queued >= MAX_QUEUE || Get_Buffer(ids[i]) == nullptr) {
            Set_Error(AL_INVALID_VALUE);
            return;
        }
        s->queue[s->queued++] = ids[i];
        s->fed++;
    }
}

void alSourceUnqueueBuffers(ALuint id, ALsizei n, ALuint* ids)
{
    Locked guard;
    Source* s = Get_Source(id);
    if (s == nullptr) {
        Set_Error(AL_INVALID_NAME);
        return;
    }
    if (n > s->processed) {
        Set_Error(AL_INVALID_VALUE);
        return;
    }
    for (ALsizei i = 0; i < n; i++) {
        ids[i] = s->queue[i];
    }
    memmove(s->queue, s->queue + n, sizeof(ALuint) * (s->queued - n));
    s->queued -= n;
    s->processed -= n;
}
