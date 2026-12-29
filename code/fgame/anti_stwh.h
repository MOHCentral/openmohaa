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

#include "../qcommon/q_shared.h"

class Entity;
class Vector;
class Weapon;

namespace AntiSTWH
{
    constexpr int TraceMask = CONTENTS_SOLID | CONTENTS_WEAPONCLIP | CONTENTS_FENCE;

    constexpr bool ShouldCheck(int enabled, bool multiplayer, bool player)
    {
        return enabled != 0 && multiplayer && player;
    }

    inline bool BlocksMuzzle(const trace_t& trace, bool brushModel)
    {
        if (trace.contents & CONTENTS_TRIGGER) {
            return false;
        }

        // A trace leaving solid world geometry can report fraction 1 and ENTITYNUM_NONE.
        if (trace.entityNum != ENTITYNUM_WORLD && trace.entityNum != ENTITYNUM_NONE && !brushModel) {
            return false;
        }

        if (trace.startsolid || trace.allsolid) {
            return true;
        }

        constexpr int passThrough = SURF_FOLIAGE | SURF_GLASS | SURF_PUDDLE | SURF_PAPER | SURF_NONSOLID;
        return trace.fraction < 1.0f && !(trace.surfaceFlags & passThrough);
    }

    bool BlockShot(Entity *owner, const Weapon *weapon, const Vector& start);
} // namespace AntiSTWH
