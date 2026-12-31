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
//  Exercise the server ping policy with controlled times and client addresses.

#include "../code/server/server.h"

#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
            std::abort();                                                                \
        }                                                                                \
    } while (false)

static cvar_t    limit, grace, samples;
static client_t  client;
static gentity_t entity;
static int       kicks;
static char      kickReason[128];
static char      dropMessage[128];

extern "C" {
    serverStatic_t svs;

    cvar_t *Cvar_Get(const char *name, const char *value, int flags)
    {
        CHECK(flags == CVAR_ARCHIVE);
        cvar_t *var = nullptr;
        if (!std::strcmp(name, "sv_kickping")) {
            var = &limit;
        } else if (!std::strcmp(name, "sv_kickping_grace")) {
            var = &grace;
        } else if (!std::strcmp(name, "sv_kickping_samples")) {
            var = &samples;
        }
        CHECK(var);
        var->integer = std::atoi(value);
        return var;
    }

    qboolean NET_IsLocalAddress(netadr_t address)
    {
        return address.type == NA_LOOPBACK;
    }

    qboolean Sys_IsLANAddress(netadr_t address)
    {
        return address.type == NA_IP && address.ip[0] == 10;
    }

    void SV_NET_OutOfBandPrint(netprofclient_t *profile, netadr_t address, const char *format, ...)
    {
        CHECK(profile == &svs.netprofile);
        CHECK(address.type == NA_IP && address.ip[0] == 192);
        CHECK(!dropMessage[0]);
        va_list args;
        va_start(args, format);
        std::vsnprintf(dropMessage, sizeof(dropMessage), format, args);
        va_end(args);
    }

    void SV_DropClient(client_t *cl, const char *reason)
    {
        CHECK(cl == &client);
        CHECK(cl->state == CS_ACTIVE);
        CHECK(!std::strncmp(dropMessage, "droperror\n", 10));
        ++kicks;
        Q_strncpyz(kickReason, reason, sizeof(kickReason));
        cl->state = CS_ZOMBIE;
    }
}

static void start(int threshold = 150, int graceSeconds = 0, int required = 3)
{
    limit.integer                      = threshold;
    grace.integer                      = graceSeconds;
    samples.integer                    = required;
    kicks                              = 0;
    dropMessage[0]                     = '\0';
    svs.time                           = 12345;
    entity.r.svFlags                   = 0;
    client.state                       = CS_ACTIVE;
    client.gentity                     = &entity;
    client.netchan.remoteAddress.type  = NA_IP;
    client.netchan.remoteAddress.ip[0] = 192;
    SV_ResetPingKick(&client);
}

static void observe(int elapsed, int ping = 200, int count = 1)
{
    svs.time    = 12345 + elapsed;
    client.ping = ping;
    SV_CheckPingKick(&client, count);
}

static void testConfig()
{
    SV_InitPingKick();
    CHECK(limit.integer == 0 && grace.integer == 15 && samples.integer == 10);

    for (int threshold : {0, -1, INT_MIN, 999, INT_MAX}) {
        start(threshold, 0, 1);
        for (int i = 0; i < 30; ++i) {
            observe(i * 1000, 999);
        }
        CHECK(kicks == 0 && client.pingKick.violations == 0);
    }

    for (int required : {0, -1, INT_MIN, 1}) {
        start(998, INT_MIN, required);
        observe(0, 999);
        CHECK(kicks == 1);
    }

    start(150, INT_MAX, 1);
    observe(1000000000);
    CHECK(kicks == 0 && client.pingKick.violations == 0);
    start(150, 0, INT_MAX);
    observe(0);
    CHECK(kicks == 0 && client.pingKick.violations == 1);
}

static void testGraceAndReset()
{
    start(150, 15, 2);
    observe(0);
    observe(14999);
    CHECK(client.pingKick.violations == 0);
    observe(15000);
    CHECK(client.pingKick.violations == 1);
    SV_ResetPingKick(&client); // Reactivation on map change or slot reuse.
    observe(29999);
    CHECK(kicks == 0 && client.pingKick.violations == 0);
    observe(30000);
    observe(31000);
    CHECK(kicks == 1);
}

static void testPacing()
{
    for (int tickRate : {20, 40}) {
        start(150, 15, 10);
        for (int ms = 0; ms < 24000; ms += 1000 / tickRate) {
            observe(ms);
            CHECK(kicks == 0);
            CHECK(client.pingKick.violations == (ms < 15000 ? 0 : 1 + (ms - 15000) / 1000));
        }
        observe(24000);
        CHECK(kicks == 1);
        CHECK(std::strstr(kickReason, "high ping"));
        CHECK(std::strstr(kickReason, "200 ms"));
        CHECK(std::strstr(kickReason, "150 ms"));
        CHECK(std::strstr(dropMessage, "high ping (200 ms, limit 150 ms)"));
    }

    start();
    observe(0);
    observe(5000); // No catch-up samples after a stalled server frame.
    observe(5000);
    observe(5999);
    CHECK(kicks == 0 && client.pingKick.violations == 2);
    observe(6000);
    CHECK(kicks == 1);
}

static void testRecovery()
{
    for (int ping : {149, 150}) {
        start();
        observe(0);
        observe(1000);
        observe(1025, ping); // Recovery even between two scheduled samples.
        CHECK(client.pingKick.violations == 0);
        observe(2000, 151);
        observe(3000, 151);
        CHECK(kicks == 0);
        observe(4000, 151);
        CHECK(kicks == 1);
    }

    start(150, 0, 2);
    observe(0);
    limit.integer = 0;
    observe(50);
    limit.integer = 150;
    observe(1000);
    CHECK(kicks == 0 && client.pingKick.violations == 1);
}

static void testIndependentClients()
{
    static client_t other;
    start(150, 0, 2);
    observe(0);

    other.state                       = CS_ACTIVE;
    other.gentity                     = &entity;
    other.netchan.remoteAddress.type  = NA_IP;
    other.netchan.remoteAddress.ip[0] = 192;
    other.ping                        = 200;
    SV_ResetPingKick(&other);
    SV_CheckPingKick(&other, 1);
    CHECK(other.pingKick.violations == 1 && kicks == 0);

    other.ping = 100;
    SV_CheckPingKick(&other, 1);
    observe(1000);
    CHECK(other.pingKick.violations == 0 && kicks == 1);
}

static void testExemptions()
{
    for (auto state : {CS_FREE, CS_ZOMBIE, CS_CONNECTED, CS_PRIMED}) {
        start(150, 0, 1);
        client.state = state;
        observe(0);
        CHECK(kicks == 0);
    }

    start(150, 0, 1);
    client.gentity = nullptr;
    observe(0);
    CHECK(kicks == 0);

    for (int flag : {SVF_MONSTER, SVF_BOT}) {
        start(150, 0, 1);
        entity.r.svFlags = flag;
        observe(0);
        CHECK(kicks == 0);
    }

    for (auto address : {NA_BOT, NA_LOOPBACK, NA_IP}) {
        start(150, 0, 1);
        client.netchan.remoteAddress.type  = address;
        client.netchan.remoteAddress.ip[0] = 10;
        observe(0);
        observe(1000);
        CHECK(kicks == 0 && client.pingKick.violations == 0);
    }

    start(150, 0, 2);
    observe(0, 999);
    observe(1000, 999, 0);
    observe(2000, 999);
    CHECK(kicks == 0 && client.pingKick.violations == 1);
    observe(3000, 999);
    CHECK(kicks == 1);
}

int main()
{
    testConfig();
    testGraceAndReset();
    testPacing();
    testRecovery();
    testIndependentClients();
    testExemptions();
    return 0;
}
