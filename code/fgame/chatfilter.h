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

#include <set>
#include <string>
#include <string_view>

class ChatFilter
{
public:
    bool Add(std::string_view word);
    bool Remove(std::string_view word);
    void Load(std::string_view contents);
    std::string Save() const;
    bool Matches(std::string_view text) const;

    const std::set<std::string>& Words() const { return words; }

private:
    std::set<std::string> words;
};

enum class ChatResult {
    Allow,
    Muted,
    Warn,
    Kick
};

struct PlayerChatState {
    bool m_bChatMuted       = false;
    bool m_bTauntMuted      = false;
    int  m_iBadChatWarnings = 0;

    bool CanTaunt(bool enabled) const { return enabled && !m_bTauntMuted; }
    ChatResult CheckText(const ChatFilter& filter, std::string_view text, int limit);
};

class Player;

void G_InitChatFilter();
bool G_ChatFilterCommand(const char *cmd);
bool G_AllowChat(Player& player, const char *text);
