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

#include "../code/server/sv_netlimit.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
            std::abort();                                                                \
        }                                                                                \
    } while (false)

// Keep the engine's large client structs off the stack.
static client_t slots[7];
static cvar_t   maxConnections, toolList;

extern "C" {
    serverStatic_t svs;
    cvar_t        *sv_maxconnperip = &maxConnections;
    cvar_t        *sv_remotetoolip = &toolList;

    qboolean NET_IsLocalAddress(netadr_t address)
    {
        return address.type == NA_LOOPBACK;
    }

    qboolean Sys_IsLANAddress(netadr_t address)
    {
        return address.type == NA_IP && address.ip[0] == 10;
    }

    qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b)
    {
        if (a.type != b.type) {
            return qfalse;
        }
        switch (a.type) {
        case NA_LOOPBACK:
            return qtrue;
        case NA_IP:
            return !std::memcmp(a.ip, b.ip, sizeof(a.ip));
        case NA_IP6:
            return !std::memcmp(a.ip6, b.ip6, sizeof(a.ip6));
        default:
            return qfalse;
        }
    }
}

static netadr_t IPv4(byte last)
{
    netadr_t address {};
    address.type  = NA_IP;
    address.ip[0] = 192;
    address.ip[2] = 2;
    address.ip[3] = last;
    address.port  = 12203;
    return address;
}

static netadr_t IPv6(byte last)
{
    netadr_t address {};
    address.type    = NA_IP6;
    address.ip6[0]  = 0x20;
    address.ip6[1]  = 0x01;
    address.ip6[2]  = 0x0d;
    address.ip6[3]  = 0xb8;
    address.ip6[15] = last;
    address.port    = 12203;
    return address;
}

static void SetSlot(int index, clientState_t state, netadr_t address)
{
    slots[index].state                      = state;
    slots[index].netchan.remoteAddress      = address;
    slots[index].netchan.remoteAddress.port = 20000 + index;
    slots[index].netchan.qport              = 100 + index;
}

static void TestSlots()
{
    netadr_t from   = IPv4(1);
    netadr_t bot    = from;
    bot.type        = NA_BOT;
    svs.iNumClients = ARRAY_LEN(slots);
    SetSlot(0, CS_FREE, from);
    SetSlot(1, CS_ACTIVE, bot);
    SetSlot(2, CS_ACTIVE, IPv4(2));
    SetSlot(3, CS_ZOMBIE, from);
    SetSlot(4, CS_CONNECTED, from);
    SetSlot(5, CS_PRIMED, from);
    SetSlot(6, CS_ACTIVE, from);

    for (int limit : {-1, 0, 5}) {
        maxConnections.integer = limit;
        CHECK(!SV_ConnectionLimitReached(from));
    }
    maxConnections.integer = 4;
    CHECK(SV_ConnectionLimitReached(from));
    CHECK(!SV_ConnectionLimitReached(IPv4(2)));
    maxConnections.integer = 1;
    CHECK(SV_ConnectionLimitReached(from));
    CHECK(!SV_ConnectionLimitReached(IPv4(3)));

    // Even above the cap, either port can identify an existing slot.
    CHECK(SV_FindReconnectClient(from, 106) == &slots[6]);
    CHECK(!SV_FindReconnectClient(from, 100)); // Free slot
    CHECK(!SV_FindReconnectClient(from, 102)); // Different IP
    from.port = 20004;
    CHECK(SV_FindReconnectClient(from, 999) == &slots[4]);
    from.port = 20002;
    CHECK(!SV_FindReconnectClient(from, 999));

    SetSlot(0, CS_CONNECTED, IPv6(1));
    CHECK(SV_ConnectionLimitReached(IPv6(1)));
    CHECK(!SV_ConnectionLimitReached(IPv6(2)));
    CHECK(SV_FindReconnectClient(IPv6(1), 100) == &slots[0]);

    netadr_t local {};
    local.type = NA_LOOPBACK;
    SetSlot(0, CS_ACTIVE, local);
    CHECK(!SV_ConnectionLimitReached(local));
    netadr_t lan = IPv4(1);
    lan.ip[0]    = 10;
    SetSlot(0, CS_ACTIVE, lan);
    CHECK(!SV_ConnectionLimitReached(lan));
}

static void SetTools(const std::string& list)
{
    static std::string value;
    value             = list;
    toolList.string   = value.data();
    toolList.modified = qtrue;
}

static void TestToolAddresses()
{
    svs.iNumClients = 1;
    SetSlot(0, CS_ACTIVE, IPv4(1));
    maxConnections.integer = 1;

    SetTools("");
    CHECK(!SV_IsRemoteToolAddress(IPv4(1)));
    SetTools("192.0.2.1");
    CHECK(SV_IsRemoteToolAddress(IPv4(1)));
    CHECK(!SV_IsRemoteToolAddress(IPv4(10)));
    CHECK(!SV_IsRemoteToolAddress(IPv6(1)));
    netadr_t otherPort = IPv4(1);
    otherPort.port     = 45000;
    CHECK(SV_IsRemoteToolAddress(otherPort));
    CHECK(SV_ConnectionLimitReached(otherPort)); // Tool access does not exempt player slots.

    SetTools("::ffff:192.0.2.1");
    CHECK(!SV_IsRemoteToolAddress(IPv4(1)));
    netadr_t mapped {};
    mapped.type    = NA_IP6;
    mapped.ip6[10] = mapped.ip6[11] = 0xff;
    std::memcpy(mapped.ip6 + 12, otherPort.ip, sizeof(otherPort.ip));
    CHECK(SV_IsRemoteToolAddress(mapped));

    SetTools(" ,,,192.0.2.2,\t  ,invalid,2001:0DB8:0:0:0:0:0:1  2001:db8::2\r\n192.0.2.3,, ");
    CHECK(!SV_IsRemoteToolAddress(IPv4(1)));
    CHECK(SV_IsRemoteToolAddress(IPv4(2)));
    CHECK(SV_IsRemoteToolAddress(IPv4(3)));
    CHECK(SV_IsRemoteToolAddress(IPv6(1)));
    CHECK(SV_IsRemoteToolAddress(IPv6(2)));
    CHECK(!SV_IsRemoteToolAddress(IPv6(3)));

    SetTools(
        "localhost * 192.0.2.1:1234 192.0.2.1/32 192.0.2.1x 192.0.2.256 192.0.2.001 192.0.2 "
        "[2001:db8::1] 2001:db8::1/128 2001:db8:::1 2001:db8::1%1"
    );
    CHECK(!SV_IsRemoteToolAddress(IPv4(1)));
    CHECK(!SV_IsRemoteToolAddress(IPv6(1)));
    CHECK(!SV_IsRemoteToolAddress(netadr_t {}));
    SetTools(std::string(200, 'a') + "192.0.2.1,2001:db8::1");
    CHECK(!SV_IsRemoteToolAddress(IPv4(1)));
    CHECK(SV_IsRemoteToolAddress(IPv6(1)));
    SetTools("");
    CHECK(!SV_IsRemoteToolAddress(IPv6(1)));
    SetTools(" , \t ,,, ");
    CHECK(!SV_IsRemoteToolAddress(IPv4(1)));
}

int main()
{
    svs.clients = slots;
    TestSlots();
    TestToolAddresses();
    return 0;
}
