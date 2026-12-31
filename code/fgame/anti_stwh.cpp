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

#include "anti_stwh.h"
#include "player.h"

namespace AntiSTWH
{
    bool BlockShot(Entity *owner, const Weapon *weapon, const Vector& start)
    {
        if (!ShouldCheck(
                sv_antistwh->integer, g_gametype->integer != GT_SINGLE_PLAYER, owner && owner->IsSubclassOfPlayer()
            )) {
            return false;
        }

        Player *player = static_cast<Player *>(owner);
        if ((weapon && weapon->IsSubclassOfTurretGun()) || player->GetTurret() || player->GetVehicle()) {
            return false;
        }

        // EyePosition() returns m_vViewPos, which is already the bullet start. Anchor
        // the check at the server's origin plus stance height, independent of lean.
        Vector eye;
        player->GetPlayerView(&eye, nullptr);

        trace_t trace = G_Trace(eye, vec_zero, vec_zero, start, player, TraceMask, qfalse, "AntiSTWH");
        if (BlocksMuzzle(trace, trace.ent && trace.ent->r.bmodel)) {
            return true;
        }

        // A pass-through surface can hide a wall on the muzzle side of the segment.
        if (trace.fraction < 1.0f) {
            trace = G_Trace(start, vec_zero, vec_zero, eye, player, TraceMask, qfalse, "AntiSTWH reverse");
            return BlocksMuzzle(trace, trace.ent && trace.ent->r.bmodel);
        }

        return false;
    }
} // namespace AntiSTWH
