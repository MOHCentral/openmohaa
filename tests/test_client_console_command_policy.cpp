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

#include "../code/fgame/gamecmds_client_policy.h"

int main()
{
    // Multiplayer access must not depend on the number of client slots.
    if (G_ClientConsoleCommandAllowed(false, false)) {
        return 1;
    }
    if (!G_ClientConsoleCommandAllowed(false, true)) {
        return 2;
    }

    if (!G_ClientConsoleCommandAllowed(true, false)) {
        return 3;
    }
    if (!G_ClientConsoleCommandAllowed(true, true)) {
        return 4;
    }
    return 0;
}
