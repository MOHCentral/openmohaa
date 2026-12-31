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

// Store a live objective for each team. A pointer-like TargetRef allows the
// game to use SafePtr while keeping the selection logic independently testable.
template<class TargetRef, class Position>
class TowCompassSelection
{
    TargetRef m_axis;
    TargetRef m_allies;

    TargetRef& ForTeam(bool allies) { return allies ? m_allies : m_axis; }
    const TargetRef& ForTeam(bool allies) const { return allies ? m_allies : m_axis; }

public:
    void Select(bool allies, const TargetRef& target) { ForTeam(allies) = target; }
    void Clear(bool allies) { ForTeam(allies) = TargetRef(); }

    bool ClearIfSelected(bool allies, const TargetRef& target)
    {
        TargetRef& selected = ForTeam(allies);
        if (!selected || selected != target) {
            return false;
        }

        selected = TargetRef();
        return true;
    }

    bool GetPosition(bool allies, Position& position) const
    {
        const TargetRef& selected = ForTeam(allies);
        if (!selected) {
            return false;
        }

        position = selected->GetOrigin();
        return true;
    }
};
