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

#include <cmath>

namespace hud_layout {

inline float BoundedScale(float requested)
{
    if (!std::isfinite(requested)) {
        return 1.0f;
    }
    if (requested < 0.5f) {
        return 0.5f;
    }
    if (requested > 1.5f) {
        return 1.5f;
    }
    return requested;
}

inline float Scaled(float base, float requested)
{
    return base * BoundedScale(requested);
}

// Positions are offsets from the element's screen anchor; scale those offsets
// as well as the size so edge-aligned HUD elements remain at the same edge.
inline void ScaleRect(
    float& x, float& y, float& width, float& height, float anchorX, float anchorY, float scale
)
{
    x = anchorX + (x - anchorX) * scale;
    y = anchorY + (y - anchorY) * scale;
    width *= scale;
    height *= scale;
}

} // namespace hud_layout
