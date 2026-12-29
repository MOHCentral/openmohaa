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

// Added in OPM
//  Per-client state for sustained high-ping enforcement.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

    struct client_s;

    typedef struct {
        int activeSince;
        int lastSampleTime;
        int violations;
    } pingKickState_t;

    void SV_InitPingKick(void);
    void SV_ResetPingKick(struct client_s *cl);
    void SV_CheckPingKick(struct client_s *cl, int acknowledgedFrames);

#ifdef __cplusplus
}
#endif
