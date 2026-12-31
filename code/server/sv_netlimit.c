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

#include "sv_netlimit.h"

#ifdef _WIN32
#    include <winsock2.h>
#    include <ws2tcpip.h>
#else
#    include <arpa/inet.h>
#endif

client_t *SV_FindReconnectClient(netadr_t from, int qport)
{
    for (int i = 0; i < svs.iNumClients; ++i) {
        client_t *client = &svs.clients[i];
        if (client->state != CS_FREE && NET_CompareBaseAdr(from, client->netchan.remoteAddress)
            && (client->netchan.qport == qport || client->netchan.remoteAddress.port == from.port)) {
            return client;
        }
    }
    return NULL;
}

qboolean SV_ConnectionLimitReached(netadr_t from)
{
    int limit = sv_maxconnperip->integer;
    int count = 0;

    if (limit <= 0 || NET_IsLocalAddress(from) || Sys_IsLANAddress(from)) {
        return qfalse;
    }

    for (int i = 0; i < svs.iNumClients; ++i) {
        const client_t *client = &svs.clients[i];
        if (client->state == CS_FREE || client->netchan.remoteAddress.type == NA_BOT) {
            continue;
        }
        if (NET_CompareBaseAdr(from, client->netchan.remoteAddress) && ++count >= limit) {
            return qtrue;
        }
    }
    return qfalse;
}

// Cmd_ArgsFrom uses BIG_INFO_STRING. The shortest literal ("::") needs two characters plus a separator.
static netadr_t toolAddresses[(BIG_INFO_STRING + 1) / 3];
static size_t   numToolAddresses;

static void SV_ParseRemoteToolAddresses(const char *list)
{
    const char *separators = ", \t\r\n\v\f";

    numToolAddresses = 0;
    while (numToolAddresses < ARRAY_LEN(toolAddresses)) {
        char     token[NET_ADDRSTRMAXLEN];
        netadr_t address = {0};

        list += strspn(list, separators);
        size_t length = strcspn(list, separators);
        if (!length) {
            break;
        }
        if (length >= sizeof(token)) {
            list += length;
            continue;
        }
        memcpy(token, list, length);
        token[length] = '\0';
        list += length;

        // Some platforms silently strip IPv6 scope IDs. Accept only bare literals.
        if (strspn(token, "0123456789abcdefABCDEF.:") != length) {
            continue;
        }

        // Never resolve hostnames on the packet path.
        if (inet_pton(AF_INET, token, address.ip) == 1) {
            // Reject ambiguous zero-padded octets even on platforms that accept them.
            char canonical[INET_ADDRSTRLEN];
            if (!inet_ntop(AF_INET, address.ip, canonical, sizeof(canonical)) || strcmp(token, canonical)) {
                continue;
            }
            address.type = NA_IP;
        } else if (inet_pton(AF_INET6, token, address.ip6) == 1) {
            address.type = NA_IP6;
        } else {
            continue;
        }
        toolAddresses[numToolAddresses++] = address;
    }
}

qboolean SV_IsRemoteToolAddress(netadr_t from)
{
    if (sv_remotetoolip->modified) {
        SV_ParseRemoteToolAddresses(sv_remotetoolip->string);
        sv_remotetoolip->modified = qfalse;
    }

    for (size_t i = 0; i < numToolAddresses; ++i) {
        if (NET_CompareBaseAdr(from, toolAddresses[i])) {
            return qtrue;
        }
    }
    return qfalse;
}
