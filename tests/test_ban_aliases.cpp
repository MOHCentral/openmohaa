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

#ifdef _WIN32
#    include <winsock2.h>
#    include <ws2tcpip.h>
#else
#    include <arpa/inet.h>
#endif

#include "../code/server/sv_ban_wildcard.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition);       \
            std::abort();                                                                      \
        }                                                                                      \
    } while (false)

serverBan_t serverBans[SERVER_MAXBANS];
int serverBansCount;

// Supply only the network primitives used by the ban module, without sockets or DNS.
int NET_StringToAdr(const char *text, netadr_t *out, netadrtype_t family)
{
    CHECK(!std::strchr(text, '*'));
    if (inet_pton(AF_INET, text, out->ip) == 1) {
        CHECK(family == NA_IP);
        out->type = NA_IP;
        return 1;
    }
    if (inet_pton(AF_INET6, text, out->ip6) == 1) {
        CHECK(family == NA_IP6);
        out->type = NA_IP6;
        return 1;
    }
    return 0;
}

const char *NET_AdrToString(netadr_t address)
{
    static char buffer[NET_ADDRSTRMAXLEN];
    return address.type == NA_IP ? inet_ntop(AF_INET, address.ip, buffer, sizeof(buffer))
                                 : inet_ntop(AF_INET6, address.ip6, buffer, sizeof(buffer));
}

qboolean NET_CompareBaseAdrMask(netadr_t a, netadr_t b, int bits)
{
    CHECK(a.type == NA_IP6 && b.type == NA_IP6 && bits > 0 && bits <= 128);
    for (int i = 0; i < bits; ++i) {
        if ((a.ip6[i / 8] ^ b.ip6[i / 8]) & (128 >> (i % 8)))
            return qfalse;
    }
    return qtrue;
}

static serverBan_t parse(const char *address, bool exception = false)
{
    serverBan_t ban{};
    CHECK(SV_ParseBanAddress(&ban, address, qtrue));
    ban.isexception = exception;
    return ban;
}

static bool insert(const char *address, bool exception = false)
{
    auto ban = parse(address, exception);
    return SV_InsertBan(&ban);
}

static const serverBan_t *lookup(const char *address)
{
    auto host = parse(address);
    host.ip.port = 12345;
    return SV_FindBan(&host.ip);
}

static void testCommandNumbers()
{
    CHECK(SV_ParseBanNumber("0", 7) == 0);
    CHECK(SV_ParseBanNumber("7", 7) == 7);
    CHECK(SV_ParseBanNumber("8", 7) == -1);
    CHECK(SV_ParseBanNumber("1", BAN_MAX_PAGES) == 1);
    CHECK(SV_ParseBanNumber("20", BAN_MAX_PAGES) == 20);
    CHECK(BANS_PER_PAGE * BAN_MAX_PAGES >= SERVER_MAXBANS);
    for (const char *bad : {"", "-1", " 1", "1.5", "+2", "10abc", "21", "4294967296", "999999999999999999999"}) {
        CHECK(SV_ParseBanNumber(bad, BAN_MAX_PAGES) == -1);
    }
}

static void testPatterns()
{
    auto pattern = parse("10.*.40.15");
    CHECK(pattern.subnet == 0 && pattern.octetMask[0] == 255 && pattern.octetMask[1] == 0);
    CHECK(pattern.octetMask[2] == 255 && pattern.octetMask[3] == 255);
    CHECK(SV_InsertBan(&pattern));
    CHECK(lookup("10.0.40.15") && lookup("10.255.40.15"));
    CHECK(!lookup("11.0.40.15") && !lookup("10.0.41.15") && !lookup("10.0.40.14"));
    CHECK(insert("*.168.*.*"));
    CHECK(lookup("0.168.0.0") && !lookup("0.167.0.0"));
    CHECK(insert("*.*.*.*") && serverBansCount == 1);
    CHECK(lookup("255.255.255.255") && lookup("0.0.0.0") && !lookup("::1"));
    netadr_t local{};
    local.type = NA_LOOPBACK;
    CHECK(!SV_FindBan(&local));
    local.type = NA_BOT;
    CHECK(!SV_FindBan(&local));

    for (const char *bad : {"", "*", "10.*.40", "10.*.40.", "*.1.2.3.4", "1..*.2", ".2.*.4", "1.*.*.256",
                            "1.0000.*.2", "-1.*.2.3", "+1.*.2.3", "1.2*.3.4", "1.**.3.4", "1.*.x.4",
                            "1.*.3.4 ", "1.2.3.*:12203", "10.*.0.0/8", "*.*.*.*/0", "2001:db8::*",
                            "10.1.2", "1.2.3.4/33", "1.2.3.4/0", "1.2.3.4/16x", "1.2.3.4/", "::1/129",
                            "localhost", "1.2.3.4:123", "192.168.0.1/24/8"}) {
        CHECK(!SV_ParseBanAddress(&pattern, bad, qtrue));
    }
}

static void testRanges()
{
    serverBansCount = 0;
    CHECK(insert("192.168.*.*"));
    CHECK(!insert("192.168.0.0/16") && !insert("192.168.8.0/21"));
    CHECK(insert("192.168.1.2", true));
    CHECK(!lookup("192.168.1.2") && lookup("192.168.1.3"));
    CHECK(!insert("192.168.*.*", true));
    CHECK(insert("2001:db8::/48"));
    CHECK(!insert("2001:db8:0:1::/64"));
    CHECK(insert("2001:db8::a", true));
    CHECK(!lookup("2001:db8::a") && lookup("2001:db8::b") && !lookup("2001:db8:1::a"));

    auto cidr = parse("192.168.10.5/16");
    CHECK(SV_BanDeletionMatches(&cidr, &serverBans[0], qtrue));
    CHECK(!SV_BanDeletionMatches(&cidr, &serverBans[1], qfalse));
    SV_RemoveBan(0);
    CHECK(!lookup("192.168.1.3") && lookup("2001:db8::b") && serverBansCount == 3);
    CHECK(insert("192.*.*.*"));
    CHECK(!lookup("192.168.1.2") && lookup("192.168.1.3"));

    serverBansCount = 0;
    CHECK(insert("10.8.0.0/13"));
    CHECK(lookup("10.15.255.255") && !lookup("10.16.0.0"));
    CHECK(!insert("10.9.*.*"));
    CHECK(insert("10.*.0.*")); // Overlaps the /13, neither contains the other.
    CHECK(lookup("10.17.0.1") && !lookup("10.17.1.1") && serverBansCount == 2);
    auto host = parse("10.10.0.1");
    CHECK(!SV_BanDeletionMatches(&host, &serverBans[1], qtrue));
    auto broader = parse("10.*.*.*");
    CHECK(!SV_BanDeletionMatches(&broader, &serverBans[1], qtrue));
    CHECK(SV_BanDeletionMatches(&broader, &serverBans[1], qfalse));
    CHECK(SV_InsertBan(&broader) && serverBansCount == 1);
    CHECK(!insert("10.*.*.*"));
    CHECK(insert("10.*.0.15", true));
    CHECK(!lookup("10.255.0.15") && lookup("10.255.0.16"));
    CHECK(!insert("10.1.0.15"));
    CHECK(insert("10.*.0.*", true) && serverBansCount == 2);
    CHECK(!lookup("10.1.0.16"));
}

static void testPersistence()
{
    char line[256];
    char display[64];
    serverBan_t ban{};
    for (const char *record : {"0 10.*.40.15 0:multiple words: more\n", "1 *.168.*.* 0\n", "0 *.*.*.* 0\n",
                               "0 255.255.255.* 0\n", "0 192.168.0.0 16\n", "1 10.1.2.3 32:guest\n",
                               "0 2001:db8:: 64:IPv6 range\n", "1 2001:db8::1 128\n"}) {
        std::strcpy(line, record);
        CHECK(SV_ParseBanLine(&ban, line));
        SV_FormatBan(&ban, line, sizeof(line), qtrue);
        CHECK(!std::strcmp(line, record));
        SV_FormatBan(&ban, display, sizeof(display), qfalse);
        auto copy = parse(display, ban.isexception);
        CHECK(SV_BanDeletionMatches(&copy, &ban, qtrue));
    }
    std::strcpy(line, "0 10.0.0.1 0\r\n");
    CHECK(SV_ParseBanLine(&ban, line) && ban.subnet == 32);
    std::strcpy(line, "0 10.*.40.15 0:rules: 42\r\n");
    CHECK(SV_ParseBanLine(&ban, line) && !std::strcmp(ban.reason, "rules: 42"));
    serverBansCount = 0;
    CHECK(SV_InsertBan(&ban));
    CHECK(lookup("10.1.40.15") && !std::strcmp(lookup("10.1.40.15")->reason, "rules: 42"));
    std::string longRecord = "0 *.*.0.0 0:" + std::string(200, 'a');
    CHECK(SV_ParseBanLine(&ban, longRecord.data()) && std::strlen(ban.reason) == MAX_REASON_LENGTH - 1);
    for (const char *bad : {"", "0", "2 *.*.*.* 0", "0 *.*.*.* 32", "1 *.2.3 0", "0 1.2.3.* ", "0 *.*.*.* x"}) {
        std::strcpy(line, bad);
        CHECK(!SV_ParseBanLine(&ban, line));
    }
}

int main()
{
    testCommandNumbers();
    testPatterns();
    testRanges();
    testPersistence();
    return 0;
}
