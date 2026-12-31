/*
===========================================================================
Copyright (C) 2026 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
#include "sv_admin_hash.h"
#include <string.h>

void SV_AdminWipe(void *data, size_t len)
{
    volatile uint8_t *p = data;
    while (len--) {
        *p++ = 0;
    }
}

int SV_AdminDigestEqual(const uint8_t a[32], const uint8_t b[32])
{
    volatile unsigned diff = 0;
    for (int i = 0; i < 32; ++i) {
        diff |= a[i] ^ b[i];
    }
    return diff == 0;
}

// RFC 6234, sections 5.2 and 6.2.
static const uint32_t initial[8] = {
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
};

static uint32_t Rotate(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32 - n));
}

static void Compress(uint32_t state[8], const uint8_t block[64])
{
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t w[64];
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

    for (int i = 0; i < 16; ++i) {
        const uint8_t *p = block + i * 4;
        w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t x = w[i - 15], y = w[i - 2];
        uint32_t s0 = Rotate(x, 7) ^ Rotate(x, 18) ^ (x >> 3);
        uint32_t s1 = Rotate(y, 17) ^ Rotate(y, 19) ^ (y >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    for (int i = 0; i < 64; ++i) {
        uint32_t sum1 = Rotate(e, 6) ^ Rotate(e, 11) ^ Rotate(e, 25);
        uint32_t sum0 = Rotate(a, 2) ^ Rotate(a, 13) ^ Rotate(a, 22);
        uint32_t t1 = h + sum1 + ((e & f) ^ (~e & g)) + k[i] + w[i];
        uint32_t t2 = sum0 + ((a & b) ^ (b & c) ^ (a & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

// Finish a SHA-256 hash after zero or more complete prefix blocks.
static void Finish(const uint32_t prefix[8], size_t prefixLen, const uint8_t *data, size_t len, uint8_t out[32])
{
    uint64_t bits = ((uint64_t)prefixLen + len) * 8;
    uint32_t state[8];
    uint8_t block[64] = {0};

    memcpy(state, prefix, sizeof(state));
    while (len >= 64) {
        Compress(state, data);
        data += 64;
        len -= 64;
    }
    memcpy(block, data, len);
    block[len] = 0x80;
    if (len >= 56) {
        Compress(state, block);
        memset(block, 0, sizeof(block));
    }
    for (int i = 0; i < 8; ++i) {
        block[63 - i] = (uint8_t)(bits >> (8 * i));
    }
    Compress(state, block);
    for (int i = 0; i < 32; ++i) {
        out[i] = (uint8_t)(state[i / 4] >> (24 - 8 * (i % 4)));
    }
}

static void Hmac(adminHash_t *job, const uint8_t *data, size_t len)
{
    Finish(job->inner, 64, data, len, job->u);
    Finish(job->outer, 64, job->u, sizeof(job->u), job->u);
}

void SV_AdminHashStart(adminHash_t *job, const char *password, const uint8_t *salt, size_t saltLen, unsigned rounds)
{
    uint8_t block[64] = {0};
    size_t len = strlen(password);
    memset(job, 0, sizeof(*job));
    if (!rounds || saltLen > sizeof(block) - 4) {
        return;
    }
    if (len > sizeof(block)) {
        Finish(initial, 0, (const uint8_t *)password, len, block);
    } else {
        memcpy(block, password, len);
    }
    memcpy(job->inner, initial, sizeof(initial));
    memcpy(job->outer, initial, sizeof(initial));
    for (int i = 0; i < 64; ++i) {
        block[i] ^= 0x36;
    }
    Compress(job->inner, block);
    for (int i = 0; i < 64; ++i) {
        block[i] ^= 0x36 ^ 0x5c;
    }
    Compress(job->outer, block);
    SV_AdminWipe(block, sizeof(block));

    // U1 = PRF(password, salt || INT_32_BE(1)).
    memcpy(block, salt, saltLen);
    block[saltLen + 3] = 1;
    Hmac(job, block, saltLen + 4);
    memcpy(job->digest, job->u, sizeof(job->digest));
    job->remaining = rounds - 1;
}

void SV_AdminHashStep(adminHash_t *job, unsigned budget)
{
    while (job->remaining && budget--) {
        Hmac(job, job->u, sizeof(job->u));
        for (int i = 0; i < 32; ++i) {
            job->digest[i] ^= job->u[i];
        }
        --job->remaining;
    }
}
