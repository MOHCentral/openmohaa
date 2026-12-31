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
#pragma once

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// PBKDF2-HMAC-SHA256 with a single 32-byte output block. Keep only the
// precomputed HMAC states between frames, never a copy of the password.
typedef struct {
    uint32_t inner[8], outer[8];
    uint8_t u[32], digest[32];
    unsigned remaining;
} adminHash_t;

void SV_AdminHashStart(adminHash_t *job, const char *password, const uint8_t *salt, size_t saltLen, unsigned rounds);
void SV_AdminHashStep(adminHash_t *job, unsigned budget);
int SV_AdminDigestEqual(const uint8_t a[32], const uint8_t b[32]);
void SV_AdminWipe(void *data, size_t len);

#ifdef __cplusplus
}
#endif
