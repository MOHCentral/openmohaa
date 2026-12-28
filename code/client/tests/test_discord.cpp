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

#include "../cl_discord_security.h"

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

static void TestValidateJoinDestination()
{
    char out[128];

    // Valid destinations
    const char *valid[] = {
        "198.51.100.10",
        "198.51.100.10:12203",
        "example.com",
        "moh.example-server.org:12203",
        "a:1",
        "a:65535",
        "[2001:db8::1]",
        "[2001:db8::1]:12203",
        "[2001:0db8:0000:0000:0000:ff00:0042:8329]:12203",
        "[::ffff:198.51.100.10]:12203",
    };
    for (const char *dest : valid) {
        CHECK(CL_DiscordValidateJoinDestination(dest, out, sizeof(out)));
        CHECK(std::strcmp(out, dest) == 0);
    }

    // Invalid / blocked destinations
    const char *invalid[] = {
        nullptr,
        "",
        "198.51.100.10; quit",
        "198.51.100.10\"; quit",
        "198.51.100.10' && id",
        "198.51.100.10\nquit",
        "198.51.100.10 12203",
        "http://example.com",
        "example.com/path",
        "example.com\\path",
        "example.com%20",
        "$(whoami).example.com",
        "`id`.example.com",
        "-4 198.51.100.10",
        "-example.com",
        ".example.com",
        "example.com.",
        "example..com",
        "---",
        "example.com:0",
        "example.com:65536",
        "example.com:999999",
        "example.com:abc",
        "example.com:",
        ":12203",
        "a:b:c",
        "localhost",
        "LOCALHOST:12203",
        "foo.localhost",
        "foo.LOCALHOST:12203",
        "loopback",
        "loopback:12203",
        "bot",
        "127.0.0.1",
        "127.0.0.1:12203",
        "127.255.255.254:12203",
        "0.0.0.0",
        "0.1.2.3:12203",
        "256.1.1.1",
        "1.2.3",
        "1.2.3.4.5",
        "[::]",
        "[::]:12203",
        "[::1]",
        "[::1]:12203",
        "[0:0:0:0:0:0:0:1]:12203",
        "[::ffff:127.0.0.1]",
        "[::ffff:127.0.0.1]:12203",
        "[::ffff:0.0.0.0]:12203",
        "[::127.0.0.1]:12203",
        "[2001:db8::1",
        "2001:db8::1]",
        "[2001:db8::1]abc",
        "[2001:db8::1]:0",
        "[2001:db8:::1]",
        "[gggg::1]",
        "[]",
    };
    for (const char *dest : invalid) {
        CHECK(!CL_DiscordValidateJoinDestination(dest, out, sizeof(out)));
        CHECK(out[0] == '\0');
    }

    // Length and output buffer boundary checks
    const std::string maxHost(120, 'a');
    CHECK(CL_DiscordValidateJoinDestination(maxHost.c_str(), out, sizeof(out)));
    const std::string overHost(121, 'a');
    CHECK(!CL_DiscordValidateJoinDestination(overHost.c_str(), out, sizeof(out)));
    const std::string overTotal = maxHost + ":12345678";
    CHECK(!CL_DiscordValidateJoinDestination(overTotal.c_str(), out, sizeof(out)));

    char small[8];
    CHECK(!CL_DiscordValidateJoinDestination("198.51.100.10", small, sizeof(small)));
    CHECK(small[0] == '\0');
}

static void TestSanitizeText()
{
    char out[32];

    CL_DiscordSanitizeText("  ^1Hello\t\t^7World!\r\n  ", out, sizeof(out));
    CHECK(std::strcmp(out, "Hello World!") == 0);

    CL_DiscordSanitizeText("^3Server\x01\x02Name\x7fHere", out, sizeof(out));
    CHECK(std::strcmp(out, "ServerNameHere") == 0);

    CL_DiscordSanitizeText("A ^ B", out, sizeof(out));
    CHECK(std::strcmp(out, "A ^ B") == 0);

    CL_DiscordSanitizeText("A^^1B", out, sizeof(out));
    CHECK(std::strcmp(out, "A^B") == 0);

    CL_DiscordSanitizeText("", out, sizeof(out));
    CHECK(out[0] == '\0');

    CL_DiscordSanitizeText(nullptr, out, sizeof(out));
    CHECK(out[0] == '\0');

    char tiny[6];
    CL_DiscordSanitizeText("1234567890", tiny, sizeof(tiny));
    CHECK(std::strcmp(tiny, "12345") == 0);

    CL_DiscordSanitizeText("a    b    c", tiny, sizeof(tiny));
    CHECK(std::strcmp(tiny, "a b c") == 0);
}

static void TestSanitizeMapKey()
{
    char out[64];

    CHECK(CL_DiscordSanitizeMapKey("maps/obj/Obj_Team1.BSP", out, sizeof(out)));
    CHECK(std::strcmp(out, "obj_team1") == 0);

    CHECK(CL_DiscordSanitizeMapKey("maps\\dm\\mohdm6.bsp", out, sizeof(out)));
    CHECK(std::strcmp(out, "mohdm6") == 0);

    CHECK(CL_DiscordSanitizeMapKey("mp_berlin-tow", out, sizeof(out)));
    CHECK(std::strcmp(out, "mp_berlin-tow") == 0);

    const char *bad[] = {
        nullptr,
        "",
        "maps/",
        ".bsp",
        "maps/../secret",
        "maps/bad name.bsp",
        "maps/bad?x=1.bsp",
        "maps/a..b.bsp",
        "maps/a%2fb.bsp",
    };
    for (const char *name : bad) {
        CHECK(!CL_DiscordSanitizeMapKey(name, out, sizeof(out)));
        CHECK(out[0] == '\0');
    }

    char small[4];
    CHECK(!CL_DiscordSanitizeMapKey("mohdm1.bsp", small, sizeof(small)));
    CHECK(small[0] == '\0');
}

static void TestSanitizeCdnUrl()
{
    char out[128];

    CHECK(CL_DiscordSanitizeCdnUrl("https://storage.moh-db.com/discord/", out, sizeof(out)));
    CHECK(std::strcmp(out, "https://storage.moh-db.com/discord") == 0);

    CHECK(CL_DiscordSanitizeCdnUrl("HTTP://cdn.example.com/assets///", out, sizeof(out)));
    CHECK(std::strcmp(out, "HTTP://cdn.example.com/assets") == 0);

    const char *bad[] = {
        nullptr,
        "",
        "ftp://example.com/discord",
        "javascript:alert(1)",
        "https://",
        "https:///",
        "https://example.com/a b",
        "https://example.com/\"x",
        "https://example.com/'x",
        "https://example.com/\nx",
    };
    for (const char *url : bad) {
        CHECK(!CL_DiscordSanitizeCdnUrl(url, out, sizeof(out)));
        CHECK(out[0] == '\0');
    }
}

static void TestFormatUserDisplay()
{
    char out[64];

    CL_DiscordFormatUserDisplay("alice", "0", out, sizeof(out));
    CHECK(std::strcmp(out, "alice") == 0);

    CL_DiscordFormatUserDisplay("alice", "0000", out, sizeof(out));
    CHECK(std::strcmp(out, "alice") == 0);

    CL_DiscordFormatUserDisplay("alice", nullptr, out, sizeof(out));
    CHECK(std::strcmp(out, "alice") == 0);

    CL_DiscordFormatUserDisplay("alice", "1234", out, sizeof(out));
    CHECK(std::strcmp(out, "alice#1234") == 0);

    CL_DiscordFormatUserDisplay("^1bob\n", "42", out, sizeof(out));
    CHECK(std::strcmp(out, "bob#42") == 0);

    CL_DiscordFormatUserDisplay("", "1234", out, sizeof(out));
    CHECK(std::strcmp(out, "Unknown user") == 0);

    CL_DiscordFormatUserDisplay(nullptr, nullptr, out, sizeof(out));
    CHECK(std::strcmp(out, "Unknown user") == 0);
}

int main()
{
    TestValidateJoinDestination();
    TestSanitizeText();
    TestSanitizeMapKey();
    TestSanitizeCdnUrl();
    TestFormatUserDisplay();
    std::puts("PASS all test_discord checks");
    return 0;
}
