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
#include <algorithm>

static std::string Lowercase(std::string_view text)
{
    std::string result(text);
    for (char& ch : result) {
        if (ch >= 'A' && ch <= 'Z') {
            ch += 'a' - 'A';
        }
    }
    return result;
}

static std::string NormalizeWord(std::string_view word)
{
    const auto first = word.find_first_not_of(" \t");
    if (first == word.npos || word.find("//") != word.npos || word.find_first_of("\r\n\0", 0, 3) != word.npos) {
        return {};
    }
    return Lowercase(word.substr(first, word.find_last_not_of(" \t") - first + 1));
}

bool ChatFilter::Add(std::string_view word)
{
    auto entry = NormalizeWord(word);
    return !entry.empty() && words.insert(std::move(entry)).second;
}

bool ChatFilter::Remove(std::string_view word)
{
    return words.erase(NormalizeWord(word)) != 0;
}

void ChatFilter::Load(std::string_view contents)
{
    words.clear();
    while (!contents.empty()) {
        const auto end = contents.find_first_of("\r\n");
        const auto line = contents.substr(0, end);
        Add(line.substr(0, line.find("//")));
        if (end == contents.npos) {
            break;
        }
        contents.remove_prefix(end + 1);
    }
}

std::string ChatFilter::Save() const
{
    std::string contents;
    for (const auto& word : words) {
        contents += word;
        contents += '\n';
    }
    return contents;
}

bool ChatFilter::Matches(std::string_view text) const
{
    if (words.empty()) {
        return false;
    }

    const auto message = Lowercase(text);
    for (const auto& word : words) {
        if (message.find(word) != message.npos) {
            return true;
        }
    }
    return false;
}

ChatResult PlayerChatState::CheckText(const ChatFilter& filter, std::string_view text, int limit)
{
    if (m_bChatMuted) {
        return ChatResult::Muted;
    }
    if (!filter.Matches(text)) {
        return ChatResult::Allow;
    }

    // The limit counts warnings before a kick. Compare first to avoid overflowing the counter.
    if (m_iBadChatWarnings >= std::max(0, limit)) {
        return ChatResult::Kick;
    }
    ++m_iBadChatWarnings;
    return ChatResult::Warn;
}
