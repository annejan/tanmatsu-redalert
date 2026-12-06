// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A faster SHAEngine::Hash (common/sha.cpp). The engine hashes each MIX file
// that it caches (MixFileClass::Cache, through SHAStraw), megabytes at
// start-up, and upstream's block function picks the round function and
// constant with a chain of ifs, every round. This gives the whole blocks to
// the P4's SHA accelerator (by DMA), and leaves the partial blocks to
// upstream. SHAEngine is plain SHA-1, so the digest is the same. A plain
// SHA-1 block function in software stands in where the accelerator cannot
// be used. Linked with -Wl,--wrap.

#include <stdint.h>
#include <string.h>

#include "esp_log.h"
#include "sha/sha_core.h"

// SHAEngine keeps its state private; this file needs it.
#define private public
#include "sha.h"
#undef private

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void sha1_block(uint32_t state[5], const uint8_t* data)
{
    uint32_t w[16];
    for (int i = 0; i < 16; i++) {
        w[i] = (uint32_t)data[4 * i] << 24 | (uint32_t)data[4 * i + 1] << 16 | (uint32_t)data[4 * i + 2] << 8
               | data[4 * i + 3];
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];

#define W(i) (i < 16 ? w[i] : (w[i & 15] = ROL(w[(i + 13) & 15] ^ w[(i + 8) & 15] ^ w[(i + 2) & 15] ^ w[i & 15], 1)))
#define ROUND(f, k, i)                                                                                                 \
    do {                                                                                                               \
        uint32_t t = ROL(a, 5) + (f) + e + (k) + W(i);                                                                 \
        e = d;                                                                                                         \
        d = c;                                                                                                         \
        c = ROL(b, 30);                                                                                                \
        b = a;                                                                                                         \
        a = t;                                                                                                         \
    } while (0)

    for (int i = 0; i < 20; i++) ROUND(d ^ (b & (c ^ d)), 0x5a827999u, i);
    for (int i = 20; i < 40; i++) ROUND(b ^ c ^ d, 0x6ed9eba1u, i);
    for (int i = 40; i < 60; i++) ROUND((b & c) | (d & (b | c)), 0x8f1bbcdcu, i);
    for (int i = 60; i < 80; i++) ROUND(b ^ c ^ d, 0xca62c1d6u, i);
#undef ROUND
#undef W

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

static void sha1_software(uint32_t state[5], const uint8_t* data, size_t length)
{
    for (size_t done = 0; done < length; done += 64) {
        sha1_block(state, data + done);
    }
}

// Continues the hash in `state` over `length` bytes (whole blocks) on the
// accelerator.
static void sha1_hardware(uint32_t state[5], const uint8_t* data, size_t length)
{
    // The accelerator keeps the state as the digest's bytes, so each word
    // big-endian; SHAEngine keeps the words in host order.
    uint32_t words[5];
    for (int i = 0; i < 5; i++) {
        words[i] = __builtin_bswap32(state[i]);
    }
    esp_sha_acquire_hardware();
    esp_sha_set_mode(SHA1);
    esp_sha_write_digest_state(SHA1, words);
    int res = esp_sha_dma(SHA1, data, length, NULL, 0, false);
    if (res == 0) {
        esp_sha_read_digest_state(SHA1, words);
    }
    esp_sha_release_hardware();
    if (res == 0) {
        for (int i = 0; i < 5; i++) {
            state[i] = __builtin_bswap32(words[i]);
        }
    } else {
        sha1_software(state, data, length);
    }
}

// Whether the accelerator gives the same result as the software, tried once
// on a block of test data: -1 not tried yet, 0 no, 1 yes.
static int hardware_ok = -1;

static bool use_hardware(void)
{
    if (hardware_ok < 0) {
        static uint8_t test[256] __attribute__((aligned(4)));
        for (int i = 0; i < (int)sizeof(test); i++) {
            test[i] = (uint8_t)(i * 7 + 3);
        }
        uint32_t soft[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};
        uint32_t hard[5];
        sha1_software(soft, test, 64);
        memcpy(hard, soft, sizeof(hard));
        sha1_software(soft, test + 64, sizeof(test) - 64);
        sha1_hardware(hard, test + 64, sizeof(test) - 64);
        hardware_ok = memcmp(soft, hard, sizeof(soft)) == 0;
        ESP_LOGI("sha", "SHA-1 accelerator %s", hardware_ok ? "in use" : "gives other results: software it is");
    }
    return hardware_ok == 1;
}

extern "C" void __real__ZN9SHAEngine4HashEPKvl(SHAEngine* self, void const* data, int32_t length);

extern "C" void __wrap__ZN9SHAEngine4HashEPKvl(SHAEngine* self, void const* data, int32_t length)
{
    const uint8_t* bytes = (const uint8_t*)data;
    // Fill upstream's partial block first.
    if (self->PartialCount != 0) {
        int32_t fill = SHAEngine::SRC_BLOCK_SIZE - self->PartialCount;
        if (fill > length) {
            fill = length;
        }
        __real__ZN9SHAEngine4HashEPKvl(self, bytes, fill);
        bytes += fill;
        length -= fill;
    }
    if (length >= SHAEngine::SRC_BLOCK_SIZE && self->PartialCount == 0) {
        self->IsCached = false;
        size_t whole = length - length % SHAEngine::SRC_BLOCK_SIZE;
        // DMA wants word-aligned data, and for a few blocks the set-up costs
        // more than it saves.
        if (whole >= 1024 && ((uintptr_t)bytes & 3) == 0 && use_hardware()) {
            sha1_hardware(self->Acc.Long, bytes, whole);
        } else {
            sha1_software(self->Acc.Long, bytes, whole);
        }
        self->Length += whole;
        bytes += whole;
        length -= whole;
    }
    if (length > 0) {
        __real__ZN9SHAEngine4HashEPKvl(self, bytes, length);
    }
}
