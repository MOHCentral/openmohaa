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

#include "chatfilter.h"
#include <climits>
#include <cstdio>
#include <cstdlib>

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
            std::abort();                                                                \
        }                                                                                \
    } while (false)

static void TestFileFormat()
{
    ChatFilter filter;
    CHECK(!filter.Matches(""));
    CHECK(!filter.Matches("anything"));
    filter.Load("  // skipped\r\n\n\t   \r\n  TeSt   // inline\nTEST\nRush B\rLast");
    CHECK(filter.Words().size() == 3);
    CHECK(!filter.Matches("skipped inline"));
    CHECK(filter.Matches("a TEST!"));
    CHECK(filter.Matches("testing"));
    CHECK(filter.Matches("don't RUSH b now"));
    CHECK(!filter.Matches("rush"));
    CHECK(filter.Matches("last"));
    CHECK(!filter.Add(" test "));
    CHECK(!filter.Add(" \t"));
    CHECK(!filter.Add("a//b"));
    CHECK(!filter.Add("one\ntwo"));
    CHECK(!filter.Add("one\rtwo"));
    CHECK(!filter.Add(std::string_view("one\0two", 7)));

    CHECK(filter.Add(" New phrase "));
    CHECK(filter.Remove("LAST"));
    CHECK(!filter.Remove("last"));
    ChatFilter restored;
    restored.Load(filter.Save());
    CHECK(restored.Words() == filter.Words());
    CHECK(restored.Matches("a NEW PHRASE"));
    CHECK(!restored.Matches("last"));
    restored.Load("// removed all\n");
    CHECK(restored.Save().empty());
    CHECK(!restored.Matches("test"));
    filter.Load("");
    CHECK(!filter.Matches("test"));
}

static void TestWarnings()
{
    PlayerChatState player;
    ChatFilter filter;
    CHECK(player.CheckText(filter, "blocked", 0) == ChatResult::Allow);
    CHECK(filter.Add("blocked"));
    for (int i = 1; i <= 3; ++i) {
        CHECK(player.CheckText(filter, "blocked BLOCKED", 3) == ChatResult::Warn);
        CHECK(player.CheckText(filter, "allowed", 3) == ChatResult::Allow);
        CHECK(player.m_iBadChatWarnings == i);
    }
    CHECK(player.CheckText(filter, "Blocked", 3) == ChatResult::Kick);
    CHECK(player.m_iBadChatWarnings == 3);
    CHECK(player.CheckText(filter, "Blocked", 2) == ChatResult::Kick);

    for (int limit : {0, -1, INT_MIN}) {
        player = {};
        CHECK(player.CheckText(filter, "Blocked", limit) == ChatResult::Kick);
        CHECK(player.m_iBadChatWarnings == 0);
    }
    player.m_iBadChatWarnings = INT_MAX - 1;
    CHECK(player.CheckText(filter, "Blocked", INT_MAX) == ChatResult::Warn);
    CHECK(player.CheckText(filter, "Blocked", INT_MAX) == ChatResult::Kick);
    CHECK(player.m_iBadChatWarnings == INT_MAX);
}

static void TestPlayerIsolation()
{
    ChatFilter filter;
    CHECK(filter.Add("blocked"));
    PlayerChatState first, second;
    first.m_bChatMuted = true;
    second.m_bTauntMuted = true;
    CHECK(first.CanTaunt(true));
    CHECK(!first.CanTaunt(false));
    CHECK(!second.CanTaunt(true));
    CHECK(first.CheckText(filter, "hello", 1) == ChatResult::Muted);
    CHECK(first.CheckText(filter, "blocked", 0) == ChatResult::Muted);
    CHECK(second.CheckText(filter, "hello", 1) == ChatResult::Allow);
    CHECK(second.CheckText(filter, "blocked", 1) == ChatResult::Warn);
    CHECK(first.m_iBadChatWarnings == 0);

    first.m_bChatMuted = false;
    CHECK(first.CheckText(filter, "blocked", 1) == ChatResult::Warn);
    CHECK(second.CheckText(filter, "blocked", 1) == ChatResult::Kick);
    CHECK(!second.CanTaunt(true));
    second = {};
    CHECK(second.CanTaunt(true) && !second.m_bChatMuted && second.m_iBadChatWarnings == 0);
    CHECK(first.m_iBadChatWarnings == 1);
    CHECK(filter.Remove("BLOCKED"));
    CHECK(first.CheckText(filter, "blocked", 1) == ChatResult::Allow);
}

int main()
{
    TestFileFormat();
    TestWarnings();
    TestPlayerIsolation();
}
