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
//  Sample active clients using server time and the existing snapshot ping.

#include "server.h"

static cvar_t *sv_kickping;
static cvar_t *sv_kickping_grace;
static cvar_t *sv_kickping_samples;

void SV_InitPingKick(void)
{
    sv_kickping         = Cvar_Get("sv_kickping", "0", CVAR_ARCHIVE);
    sv_kickping_grace   = Cvar_Get("sv_kickping_grace", "15", CVAR_ARCHIVE);
    sv_kickping_samples = Cvar_Get("sv_kickping_samples", "10", CVAR_ARCHIVE);
}

void SV_ResetPingKick(client_t *cl)
{
    cl->pingKick.activeSince    = svs.time;
    cl->pingKick.lastSampleTime = svs.time - 1000;
    cl->pingKick.violations     = 0;
}

void SV_CheckPingKick(client_t *cl, int acknowledgedFrames)
{
    pingKickState_t *state = &cl->pingKick;
    int              limit = sv_kickping->integer;

    // Recovery between samples also breaks the streak. A missing ACK history
    // produces the same 999 as a real (capped) high ping.
    if (limit <= 0 || !acknowledgedFrames || cl->ping <= limit || cl->state != CS_ACTIVE || !cl->gentity
        || (cl->gentity->r.svFlags & (SVF_MONSTER | SVF_BOT)) || cl->netchan.remoteAddress.type == NA_BOT) {
        state->violations = 0;
        return;
    }

    // Compare in whole seconds to avoid overflowing large grace settings.
    if ((svs.time - state->activeSince) / 1000 < Q_max(0, sv_kickping_grace->integer)) {
        state->violations = 0;
        return;
    }

    // Count at most one observation after a stall, regardless of sv_fps.
    if (svs.time - state->lastSampleTime < 1000) {
        return;
    }
    state->lastSampleTime = svs.time;

    if (NET_IsLocalAddress(cl->netchan.remoteAddress) || Sys_IsLANAddress(cl->netchan.remoteAddress)) {
        state->violations = 0;
        return;
    }

    if (++state->violations >= Q_max(1, sv_kickping_samples->integer)) {
        const char *detail = va("high ping (%d ms, limit %d ms)", cl->ping, limit);
        char        reason[128];

        // SV_DropClient already broadcasts the reason and echoes it on dedicated servers.
        Com_sprintf(reason, sizeof(reason), "was kicked for %s", detail);
        SV_NET_OutOfBandPrint(
            &svs.netprofile, cl->netchan.remoteAddress, "droperror\nKicked from server for:\n%s", detail
        );
        SV_DropClient(cl, reason);
    }
}
