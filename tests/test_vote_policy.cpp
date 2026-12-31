/*
===========================================================================
Copyright (C) 2015 the OpenMoHAA team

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

#include "vote_policy.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace VotePolicy;

#define CHECK(condition)                                                                \
    do {                                                                                \
        if (!(condition)) {                                                             \
            std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #condition); \
            std::exit(1);                                                               \
        }                                                                               \
    } while (false)

static void TestRules()
{
    Rules      rules;
    Proposal   proposal;
    const auto allowed = [&](std::string_view command, std::string_view argument = "", std::string_view next = "")
    {
        return !rules.Build(command, argument, 8, 7, next, proposal);
    };

    rules.LoadCommands(nullptr);
    rules.LoadMaps(nullptr);
    CHECK(!rules.Configured());
    CHECK(allowed("restart"));
    CHECK(allowed("nextmap"));
    CHECK(allowed("nextmap", "dm/mohdm2"));
    CHECK(allowed("MAP", "dm/mohdm1", "obj/obj_team1"));
    CHECK(proposal.command == "map dm/mohdm1; set nextmap \"obj/obj_team1\"");
    CHECK(proposal.description == "map dm/mohdm1");
    CHECK(allowed("map", "dm/mohdm1", "unsafe;value"));
    CHECK(proposal.command == "map dm/mohdm1");
    CHECK(!allowed("gamemap", "dm/mohdm1"));
    CHECK(allowed("kick", "Two Words"));
    CHECK(proposal.command == "kick \"Two Words\"");
    CHECK(!allowed("kick", "ALL"));
    CHECK(!allowed("kick", "allbots"));
    CHECK(!allowed("kick"));
    CHECK(!allowed("restart", "extra"));
    CHECK(!allowed("exec", "file"));
    CHECK(rules.MapPage(1).find("No map whitelist") == 0);

    rules.LoadCommands("  // comment\r\n\tMaP // note\r\ngamemap\nnextmap\nexec\nrestart arg\n");
    CHECK(rules.Configured());
    CHECK(!allowed("restart"));
    CHECK(!allowed("timelimit", "5"));
    CHECK(!allowed("exec", "file"));
    CHECK(allowed("GameMap", "dm/map-1"));
    rules.LoadMaps(" // comment\r\n DM/Map-1 \t// note\nobj/obj_team1\rdm/map-1\n../bad\ninvalid args");
    CHECK(rules.MapPage(1) == "Allowed maps: dm/map-1 obj/obj_team1\n");
    CHECK(allowed("map", "DM/MAP-1"));
    CHECK(allowed("gamemap", "OBJ/obj_team1"));
    for (auto cmd : {"map", "gamemap", "nextmap"}) {
        CHECK(!allowed(cmd, "dm/map-10"));
        CHECK(!allowed(cmd, "dm/map"));
    }

    for (auto empty : {"", "  // empty\n\t"}) {
        rules.LoadMaps(empty);
        CHECK(!allowed("map", "dm/map-1"));
        CHECK(!allowed("gamemap", "dm/map-1"));
        CHECK(rules.MapPage(1) == "No maps allowed.\n");
        rules.LoadMaps(nullptr);
        CHECK(allowed("map", "dm/map-1"));
        rules.LoadCommands(empty);
        CHECK(!allowed("restart"));
        CHECK(!allowed("map", "dm/map-1"));
        rules.LoadCommands(nullptr);
    }

    std::string maps;
    for (int i = 0; i < 140; ++i) {
        maps += "dm/map_" + std::to_string(i) + "\n";
    }
    rules.LoadMaps(maps.c_str());
    CHECK(rules.MapPage(1).size() < 900);
    CHECK(rules.MapPage(1).find("More: allowedmaps 2") != std::string::npos);
    CHECK(rules.MapPage(2).find("dm/map_139") != std::string::npos);
    CHECK(rules.MapPage(3) == "No such map page.\n");
}

static void TestArguments()
{
    Rules      rules;
    Proposal   proposal;
    const auto allowed = [&](std::string_view cmd, std::string_view arg)
    {
        return !rules.Build(cmd, arg, 8, 7, "", proposal);
    };
    for (char ch : std::string(";\n\r\"$\t")) {
        const auto value = std::string("player") + ch + "abc";
        CHECK(!SafeArgument(value));
        CHECK(!allowed("kick", value));
        CHECK(!allowed(std::string("map") + ch, "dm/a"));
        CHECK(!allowed("map", value));
    }
    for (auto value : {"foo/*bar*/baz", "foo//bar", "foo*/bar", "/*comment", "comment//"}) {
        CHECK(!SafeArgument(value));
        CHECK(!allowed("kick", value));
    }
    CHECK(ValidMap("obj/obj_team2"));
    CHECK(ValidMap("m1l1"));
    CHECK(ValidMap(std::string(242, 'a')));
    CHECK(!ValidMap(std::string(243, 'a')));
    for (auto map : {"", "/dm/a", "dm/", "dm//a", "dm/../a", "dm/./a", "dm\\a", "a.bsp", "a:b", "a b", "a%"}) {
        CHECK(!allowed("map", map));
        CHECK(!allowed("nextmap", *map ? map : "../"));
    }

    CHECK(allowed("g_gametype", "1"));
    CHECK(allowed("G_GAMETYPE", "06"));
    CHECK(proposal.command == "g_gametype 6");
    CHECK(!allowed("g_gametype", "0"));
    CHECK(!allowed("g_gametype", "7"));
    CHECK(allowed("clientkick", "0"));
    CHECK(allowed("clientkick", "7"));
    CHECK(!allowed("clientkick", "8"));
    CHECK(allowed("fraglimit", "0"));
    CHECK(allowed("fraglimit", "10000"));
    CHECK(!allowed("fraglimit", "10001"));
    CHECK(allowed("timelimit", "0"));
    CHECK(allowed("timelimit", "10800"));
    CHECK(!allowed("timelimit", "10801"));
    for (auto cmd : {"g_gametype", "clientkick", "fraglimit", "timelimit"}) {
        for (auto value : {"", "-1", "-0", "+1", " 1", "1 ", "1.5", "1a", "1;2", "1e2", "2147483648", "4294967297"}) {
            CHECK(!allowed(cmd, value));
        }
    }
}

static void TestTimingAndTally()
{
    CHECK(Duration(0.5f) == 30000);
    CHECK(Duration(0.33f) == 19800);
    CHECK(Duration(1.5f) == 90000);
    CHECK(Duration(-1) == 6000);
    CHECK(Duration(0) == 6000);
    CHECK(Duration(6) == 300000);
    CHECK(Duration(std::numeric_limits<float>::quiet_NaN()) == StockDuration);
    CHECK(Duration(std::numeric_limits<float>::infinity()) == StockDuration);
    CHECK(ClientStartTime(12345, 30000) == 12345);
    CHECK(ClientStartTime(1000, 90000) + 30000 == 91000);
    CHECK(ClientStartTime(1000, 6000) + 30000 == 7000);
    CHECK(ClientStartTime(24000, 6000) != 0);

    const auto pending = Evaluate(2, 1, 6, 1001);
    CHECK(pending.result == Result::Pending);
    CHECK(pending.yesPercent == 33 && pending.noPercent == 16);
    CHECK(pending.secondsLeft == 2);
    CHECK(Evaluate(2, 0, 4, 1000).secondsLeft == 1);
    CHECK(Evaluate(2, 0, 4, 1).result == Result::Pending);
    CHECK(Evaluate(3, 0, 4, 1).result == Result::Passed);
    CHECK(Evaluate(1, 0, 1, 1).result == Result::Passed);
    CHECK(Evaluate(2, 2, 4, 1).result == Result::Failed);
    CHECK(Evaluate(1, 1, 3, 1).result == Result::Failed);
    CHECK(Evaluate(2, 0, 3, 0).result == Result::Expired);
    CHECK(Evaluate(1, 0, 2, -1).secondsLeft == 0);
    const auto empty = Evaluate(0, 0, 0, 100);
    CHECK(empty.result == Result::Failed && empty.yesPercent == 0 && empty.noPercent == 0);
}

int main()
{
    TestRules();
    TestArguments();
    TestTimingAndTally();
    return 0;
}
