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

// Reborn access masks. BADCMD and ADMINPROCMD are reserved. RCON only
// authorizes ad_rcon, it is not a wildcard for individual commands.
enum {
    ACCESSLEVEL_PROTECTNAME = 1,
    ACCESSLEVEL_MAPCHANGE = 2,
    ACCESSLEVEL_RESTART = 4,
    ACCESSLEVEL_GAMETYPE = 8,
    ACCESSLEVEL_FRAGLIMIT = 16,
    ACCESSLEVEL_TIMELIMIT = 16,
    ACCESSLEVEL_KICK = 32,
    ACCESSLEVEL_BADCMD = 64,
    ACCESSLEVEL_BAN = 128,
    ACCESSLEVEL_REMOVEBAN = 256,
    ACCESSLEVEL_CHATFILTER = 512,
    ACCESSLEVEL_ADMINPROCMD = 1024,
    ACCESSLEVEL_LISTADMINS = 2048,
    ACCESSLEVEL_RCON = 4096,
    ACCESSLEVEL_MAX = 16383
};

struct client_s;
void SV_AdminRegister(void);
void SV_AdminStartup(void);
void SV_AdminFrame(void);
void SV_AdminReset(struct client_s *cl);
void SV_AdminSync(struct client_s *cl);
void SV_AdminStripUserinfo(char *info);
int SV_AdminNameAllowed(const struct client_s *cl, const char *name);
int SV_AdminClientCommand(struct client_s *cl, int clientOK);
int SV_AdminAllowed(const char *command, int rights);
