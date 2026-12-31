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

// Transient state for one door use per continuous press. A press still goes
// through the ordinary impulse path; only subsequent held frames may retry.
class PlayerHeldDoorUse
{
    bool used = false;

public:
    void ButtonChanged(bool held)
    {
        if (!held) {
            used = false;
        }
    }

    bool ShouldTry(bool enabled, bool held, bool pressed) const
    {
        return enabled && held && !pressed && !used;
    }

    void DoorUsed() { used = true; }

    // Saving a game does not add a new archive field. A held press loaded from
    // a save is treated as consumed until the player releases use.
    void Restore(bool held) { used = held; }
};
