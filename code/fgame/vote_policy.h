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

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace VotePolicy
{
    constexpr int StockDuration = 30000;

    bool SafeArgument(std::string_view value);
    bool ParseInteger(std::string_view value, int& number);
    bool ValidMap(std::string_view name);

    struct Proposal {
        std::string command;
        std::string description;
        int         number = -1;
    };

    class Rules
    {
    public:
        // The engine supplies null for a missing file and "" for an empty one.
        void LoadCommands(const char *contents);
        void LoadMaps(const char *contents);

        bool Configured() const { return restrictCommands || restrictMaps; }

        // Return a player-facing error, or nullptr with the complete proposal.
        const char *Build(
            std::string_view command,
            std::string_view argument,
            int              maxClients,
            int              maxGameType,
            std::string_view nextMap,
            Proposal&        proposal
        ) const;
        std::string MapPage(int page) const;

    private:
        bool                     restrictCommands = false;
        bool                     restrictMaps     = false;
        std::vector<std::string> commands;
        std::vector<std::string> maps;
    };

    enum class Result {
        Pending,
        Passed,
        Failed,
        Expired
    };

    struct Tally {
        Result result;
        int    yesPercent;
        int    noPercent;
        int    secondsLeft;
    };

    int   Duration(float minutes);
    int   ClientStartTime(int start, int duration);
    Tally Evaluate(int yes, int no, int voters, int remaining);
} // namespace VotePolicy
