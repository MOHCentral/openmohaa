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

#include <algorithm>
#include <charconv>
#include <cmath>

namespace VotePolicy
{
    static std::string Lower(std::string_view value)
    {
        std::string result(value);
        for (char& ch : result) {
            if (ch >= 'A' && ch <= 'Z') {
                ch += 'a' - 'A';
            }
        }
        return result;
    }

    bool SafeArgument(std::string_view value)
    {
        for (unsigned char ch : value) {
            if (ch < 32 || ch == 127 || ch == ';' || ch == '"' || ch == '$') {
                return false;
            }
        }
        if (value.find("//") != std::string_view::npos
            || value.find("/*") != std::string_view::npos
            || value.find("*/") != std::string_view::npos) {
            return false;
        }
        return true;
    }

    bool ParseInteger(std::string_view value, int& number)
    {
        if (value.empty()) {
            return false;
        }
        const auto end    = value.data() + value.size();
        const auto parsed = std::from_chars(value.data(), end, number);
        return parsed.ec == std::errc() && parsed.ptr == end;
    }

    bool ValidMap(std::string_view name)
    {
        // Leave room for "maps/" and "_sml.bsp" in the engine's 256-byte path.
        if (name.empty() || name.size() > 242 || name.front() == '/' || name.back() == '/'
            || name.find("//") != std::string_view::npos) {
            return false;
        }
        return name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/")
            == std::string_view::npos;
    }

    static bool KnownCommand(std::string_view command)
    {
        return command == "restart" || command == "nextmap" || command == "map" || command == "gamemap"
            || command == "g_gametype" || command == "kick" || command == "clientkick" || command == "fraglimit"
            || command == "timelimit";
    }

    static std::vector<std::string> ParseList(const char *contents, bool (*valid)(std::string_view))
    {
        std::vector<std::string> entries;
        std::string_view         text(contents ? contents : "");
        while (!text.empty()) {
            const auto end  = text.find_first_of("\r\n");
            auto       line = text.substr(0, end);
            text.remove_prefix(end == text.npos ? text.size() : end + 1);
            line             = line.substr(0, line.find("//"));
            const auto first = line.find_first_not_of(" \t");
            if (first == line.npos) {
                continue;
            }
            const auto entry = Lower(line.substr(first, line.find_last_not_of(" \t") - first + 1));
            if (valid(entry) && std::find(entries.begin(), entries.end(), entry) == entries.end()) {
                entries.push_back(entry);
            }
        }
        return entries;
    }

    void Rules::LoadCommands(const char *contents)
    {
        restrictCommands = contents != nullptr;
        commands         = ParseList(contents, KnownCommand);
    }

    void Rules::LoadMaps(const char *contents)
    {
        restrictMaps = contents != nullptr;
        maps         = ParseList(contents, ValidMap);
    }

    const char *Rules::Build(
        std::string_view command,
        std::string_view argument,
        int              maxClients,
        int              maxGameType,
        std::string_view nextMap,
        Proposal&        proposal
    ) const
    {
        proposal       = {};
        const auto cmd = Lower(command);
        if (!KnownCommand(cmd) || !SafeArgument(argument)) {
            return "Invalid vote string.";
        }
        // A file can narrow the built-ins and explicitly enable gamemap, never arbitrary console commands.
        if (restrictCommands ? std::find(commands.begin(), commands.end(), cmd) == commands.end() : cmd == "gamemap") {
            return "Vote command not allowed.";
        }

        std::string value(argument);
        if (cmd == "restart" || (cmd == "nextmap" && value.empty())) {
            if (!value.empty()) {
                return "Unexpected vote argument.";
            }
        } else if (cmd == "map" || cmd == "gamemap" || cmd == "nextmap") {
            if (!ValidMap(value)) {
                return "Invalid map name.";
            }
            if (restrictMaps && std::find(maps.begin(), maps.end(), Lower(value)) == maps.end()) {
                return "Map not allowed. Use allowedmaps to list maps.";
            }
        } else if (cmd == "kick") {
            if (value.empty() || Lower(value) == "all" || Lower(value) == "allbots") {
                return "Invalid player name.";
            }
        } else {
            int number;
            if (!ParseInteger(value, number) || value.front() == '-'
                || (cmd == "g_gametype" && (number == 0 || number >= maxGameType))
                || (cmd == "clientkick" && number >= maxClients)
                // Match the limits in DM_Manager::CheckEndMatch.
                || (cmd == "fraglimit" && number > 10000) || (cmd == "timelimit" && number > 10800)) {
                return "Invalid numeric vote argument.";
            }
            proposal.number = number;
            value           = std::to_string(number);
        }

        proposal.description = value.empty() ? cmd : cmd + " " + value;
        proposal.command     = cmd == "kick" ? "kick \"" + value + "\"" : proposal.description;
        if ((cmd == "map" || cmd == "gamemap") && !nextMap.empty() && SafeArgument(nextMap)) {
            proposal.command += "; set nextmap \"" + std::string(nextMap) + "\"";
        }
        return nullptr;
    }

    std::string Rules::MapPage(int page) const
    {
        if (!restrictMaps) {
            return "No map whitelist configured.\n";
        }
        if (maps.empty()) {
            return "No maps allowed.\n";
        }
        // Keep each response within a single stock server print command.
        int         current = 1;
        std::string message = "Allowed maps:";
        for (const auto& map : maps) {
            if (message.size() + map.size() > 800) {
                if (current == page) {
                    return message + "\nMore: allowedmaps " + std::to_string(current + 1) + "\n";
                }
                ++current;
                message = "Allowed maps:";
            }
            message += " " + map;
        }
        return current == page ? message + "\n" : "No such map page.\n";
    }

    int Duration(float minutes)
    {
        if (!std::isfinite(minutes)) {
            return StockDuration;
        }
        return static_cast<int>(std::lround(std::clamp(minutes, 0.1f, 5.0f) * 60000));
    }

    int ClientStartTime(int start, int duration)
    {
        // SH/BT calculate the end as start + 30s. Zero clears the vote HUD.
        const int adjusted = start + (duration - StockDuration);
        return adjusted ? adjusted : 1;
    }

    Tally Evaluate(int yes, int no, int voters, int remaining)
    {
        if (voters <= 0) {
            return {Result::Failed, 0, 0, 0};
        }
        Result result = Result::Pending;
        if (remaining <= 0) {
            result = Result::Expired;
        } else if (yes > voters / 2) {
            result = Result::Passed;
        } else if (no >= voters / 2) {
            // Keep the stock integer threshold, including for odd voter counts.
            result = Result::Failed;
        }
        return {result, yes * 100 / voters, no * 100 / voters, (std::max(0, remaining) + 999) / 1000};
    }
} // namespace VotePolicy
