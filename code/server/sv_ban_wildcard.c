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

#include "sv_ban_wildcard.h"

int SV_ParseBanNumber(const char *text, int maximum)
{
	if (!*text || strspn(text, "0123456789") != strlen(text))
		return -1;
	long value = strtol(text, NULL, 10);
	return value > maximum ? -1 : (int)value;
}

void SV_SetBanPrefix(serverBan_t *ban, int bits)
{
	int maxBits = ban->ip.type == NA_IP ? 32 : 128;

	// Stock banaddr treats an omitted or out-of-range subnet as a single host.
	ban->subnet = bits > 0 && bits <= maxBits ? bits : maxBits;
	if (ban->ip.type == NA_IP) {
		for (int i = 0; i < 4; i++) {
			int remaining = ban->subnet - 8 * i;
			if (remaining >= 8)
				ban->octetMask[i] = 255;
			else if (remaining > 0)
				ban->octetMask[i] = (byte)(255 << (8 - remaining));
			else
				ban->octetMask[i] = 0;
		}
	}
}

// A star replaces one whole octet. Never pass a pattern to the hostname resolver.
static qboolean SV_ParseIPv4Mask(serverBan_t *ban, const char *p)
{
	qboolean wildcard = qfalse;

	ban->ip.type = NA_IP;
	for (int i = 0; i < 4; i++) {
		if (*p == '*') {
			wildcard = qtrue;
			p++;
		} else {
			const char *start = p;
			int n = 0;
			while (*p >= '0' && *p <= '9') {
				n = n * 10 + (*p++ - '0');
				if (n > 255 || p - start > 3)
					return qfalse;
			}
			if (start == p)
				return qfalse;
			ban->ip.ip[i] = (byte)n;
			ban->octetMask[i] = 255;
		}
		if (*p++ != (i == 3 ? '\0' : '.'))
			return qfalse;
	}
	ban->subnet = wildcard ? 0 : 32;
	return qtrue;
}

qboolean SV_ParseBanAddress(serverBan_t *ban, const char *address, qboolean strict)
{
	char host[MAX_STRING_CHARS];
	char *suffix;

	memset(ban, 0, sizeof(*ban));
	if (!*address || strlen(address) >= sizeof(host))
		return qfalse;
	if (strchr(address, '*'))
		return SV_ParseIPv4Mask(ban, address);

	Q_strncpyz(host, address, sizeof(host));
	suffix = strchr(host, '/');
	if (suffix)
		*suffix++ = '\0';

	// Keep the stock resolver for banaddr. Reborn IP commands take numeric addresses only.
	if (strict && !strchr(host, ':')) {
		if (!SV_ParseIPv4Mask(ban, host))
			return qfalse;
	} else {
		// NA_UNSPEC filters by net_enabled. Keep numeric records even when
		// their protocol family is disabled on this server.
		netadrtype_t family = NA_UNSPEC;
		if (Q_CountChar(host, ':') > 1)
			family = NA_IP6;
		else if (strspn(host, "0123456789.") == strlen(host))
			family = NA_IP;
		if (strict && (family != NA_IP6 || strspn(host, "0123456789abcdefABCDEF:.") != strlen(host)))
			return qfalse;
		if (!NET_StringToAdr(host, &ban->ip, family) || (ban->ip.type != NA_IP && ban->ip.type != NA_IP6))
			return qfalse;
	}

	int bits = suffix ? SV_ParseBanNumber(suffix, ban->ip.type == NA_IP ? 32 : 128) : 0;
	if (strict && suffix && bits < 1)
		return qfalse;
	SV_SetBanPrefix(ban, bits);
	return qtrue;
}

// The existing "exception address prefix[:reason]" format reserves prefix 0 for
// star patterns. A legacy numeric address with prefix 0 still means a single host.
qboolean SV_ParseBanLine(serverBan_t *ban, char *line)
{
	char *mask, *reason;

	if ((line[0] != '0' && line[0] != '1') || line[1] != ' ')
		return qfalse;
	line[strcspn(line, "\r\n")] = '\0';
	mask = strchr(line + 2, ' ');
	if (!mask)
		return qfalse;
	*mask++ = '\0';
	reason = strchr(mask, ':');
	if (reason)
		*reason++ = '\0';
	int bits = SV_ParseBanNumber(mask, 999);
	if (bits < 0 || strchr(line + 2, '/') || !SV_ParseBanAddress(ban, line + 2, qfalse))
		return qfalse;
	if (ban->subnet)
		SV_SetBanPrefix(ban, bits);
	else if (strcmp(mask, "0"))
		return qfalse;

	ban->isexception = line[0] == '1';
	if (reason)
		Q_strncpyz(ban->reason, reason, sizeof(ban->reason));
	return qtrue;
}

void SV_FormatBan(const serverBan_t *ban, char *buffer, size_t size, qboolean file)
{
	char pattern[16];
	const char *address;

	if (!ban->subnet) {
		size_t used = 0;
		for (int i = 0; i < 4; i++) {
			if (i)
				pattern[used++] = '.';
			if (ban->octetMask[i])
				used += Com_sprintf(pattern + used, sizeof(pattern) - used, "%d", ban->ip.ip[i]);
			else
				pattern[used++] = '*';
		}
		pattern[used] = '\0';
		address = pattern;
	} else {
		address = NET_AdrToString(ban->ip);
	}

	if (file)
		Com_sprintf(buffer, size, "%d %s %d%s%s\n", ban->isexception, address, ban->subnet,
			ban->reason[0] ? ":" : "", ban->reason);
	else if (ban->subnet)
		Com_sprintf(buffer, size, "%s/%d", address, ban->subnet);
	else
		Q_strncpyz(buffer, address, size);
}

qboolean SV_BanMatches(const serverBan_t *ban, const netadr_t *address)
{
	if (ban->ip.type != address->type)
		return qfalse;
	if (address->type == NA_IP6)
		return NET_CompareBaseAdrMask(ban->ip, *address, ban->subnet);
	if (address->type != NA_IP)
		return qfalse;
	for (int i = 0; i < 4; i++) {
		if ((ban->ip.ip[i] ^ address->ip[i]) & ban->octetMask[i])
			return qfalse;
	}
	return qtrue;
}

const serverBan_t *SV_FindBan(const netadr_t *address)
{
	const serverBan_t *match = NULL;
	for (int i = 0; i < serverBansCount; i++) {
		const serverBan_t *entry = &serverBans[i];
		if (!SV_BanMatches(entry, address))
			continue;
		if (entry->isexception)
			return NULL;
		if (!match)
			match = entry;
	}
	return match;
}

// Matching one address is insufficient for overlapping masks. Every bit
// constrained by the outer range must also be fixed in the inner range.
static qboolean SV_BanCovers(const serverBan_t *outer, const serverBan_t *inner)
{
	if (!SV_BanMatches(outer, &inner->ip))
		return qfalse;
	if (outer->ip.type == NA_IP6)
		return outer->subnet <= inner->subnet;
	for (int i = 0; i < 4; i++) {
		if (outer->octetMask[i] & ~inner->octetMask[i])
			return qfalse;
	}
	return qtrue;
}

qboolean SV_BanDeletionMatches(const serverBan_t *filter, const serverBan_t *entry, qboolean exact)
{
	return filter->isexception == entry->isexception && SV_BanCovers(filter, entry)
		&& (!exact || SV_BanCovers(entry, filter));
}

void SV_RemoveBan(int index)
{
	if (index < 0 || index >= serverBansCount)
		return;
	serverBansCount--;
	memmove(serverBans + index, serverBans + index + 1, (serverBansCount - index) * sizeof(*serverBans));
}

qboolean SV_InsertBan(const serverBan_t *ban)
{
	if (serverBansCount >= SERVER_MAXBANS)
		return qfalse;

	// Validate the full table before removing superseded entries. An exception
	// may carve out part of a ban, but must not silently cancel an entire ban.
	for (int i = 0; i < serverBansCount; i++) {
		const serverBan_t *entry = &serverBans[i];
		if ((entry->isexception || !ban->isexception) && SV_BanCovers(entry, ban))
			return qfalse;
		if (!entry->isexception && ban->isexception && SV_BanCovers(ban, entry))
			return qfalse;
	}
	for (int i = serverBansCount - 1; i >= 0; i--) {
		if (SV_BanDeletionMatches(ban, &serverBans[i], qfalse))
			SV_RemoveBan(i);
	}
	serverBans[serverBansCount++] = *ban;
	return qtrue;
}
