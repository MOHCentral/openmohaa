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

#include "../qcommon/qcommon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SERVER_MAXBANS 1024
#define MAX_REASON_LENGTH 128
#define BAN_MAX_PAGES 20
#define BANS_PER_PAGE ((SERVER_MAXBANS + BAN_MAX_PAGES - 1) / BAN_MAX_PAGES)

typedef struct serverBan_s {
	netadr_t ip;
	int subnet;         // 1..32 or 1..128 for CIDR, 0 for explicit IPv4 wildcards
	byte octetMask[4];  // IPv4 bits to compare, including partial CIDR octets
	qboolean isexception;
	char reason[MAX_REASON_LENGTH];
} serverBan_t;

extern serverBan_t serverBans[SERVER_MAXBANS];
extern int serverBansCount;

// Returns -1 for an empty, non-decimal or out-of-range argument.
int SV_ParseBanNumber(const char *text, int maximum);
void SV_SetBanPrefix(serverBan_t *ban, int bits);
qboolean SV_ParseBanAddress(serverBan_t *ban, const char *address, qboolean strict);
qboolean SV_ParseBanLine(serverBan_t *ban, char *line);
void SV_FormatBan(const serverBan_t *ban, char *buffer, size_t size, qboolean file);
qboolean SV_BanMatches(const serverBan_t *ban, const netadr_t *address);
const serverBan_t *SV_FindBan(const netadr_t *address);
qboolean SV_InsertBan(const serverBan_t *ban);
void SV_RemoveBan(int index);
qboolean SV_BanDeletionMatches(const serverBan_t *filter, const serverBan_t *entry, qboolean exact);

#ifdef __cplusplus
}
#endif
