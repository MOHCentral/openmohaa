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

#include <algorithm>
#include <cmath>

namespace crosshair_layout {

struct Rect {
    float x;
    float y;
    float width;
    float height;
};

// Zero keeps the artwork's native dimensions. A negative friendly setting
// inherits the normal setting, including its native-size default.
inline Rect Calculate(
    float screenWidth,
    float screenHeight,
    float artworkWidth,
    float artworkHeight,
    float uiScaleX,
    float uiScaleY,
    float normalSize,
    float friendlySize,
    bool  friendly
)
{
    float size = friendly && std::isfinite(friendlySize) && friendlySize >= 0 ? friendlySize : normalSize;
    float width = artworkWidth;
    float height = artworkHeight;

    if (std::isfinite(size) && size > 0 && artworkWidth > 0 && artworkHeight > 0) {
        const float edge = std::max(artworkWidth, artworkHeight);
        const float boundedSize = std::max(4.0f, std::min(size, 128.0f));
        width *= boundedSize / edge;
        height *= boundedSize / edge;
    }

    width *= uiScaleX;
    height *= uiScaleY;

    return {(screenWidth - width) * 0.5f, (screenHeight - height) * 0.5f, width, height};
}

} // namespace crosshair_layout
