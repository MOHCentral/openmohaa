/*
===========================================================================
Copyright (C) 2024 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/

#pragma once

#include <cmath>
#include <cstdlib>

// The setting travels in userinfo so each player's server-side blend can be
// composed before it is sent in the unchanged player-state protocol.
inline float PlayerDamageFlashScale(const char *value)
{
    if (!value || !*value) {
        return 1.0f;
    }

    char *end;
    const float scale = std::strtof(value, &end);
    if (end == value || *end || !std::isfinite(scale)) {
        return 1.0f;
    }

    return scale < 0.0f ? 0.0f : (scale > 1.0f ? 1.0f : scale);
}

inline float PlayerDamageFlashAlpha(float environmentAlpha, float damageAlpha, float scale)
{
    return environmentAlpha + (1.0f - environmentAlpha) * damageAlpha * scale;
}
