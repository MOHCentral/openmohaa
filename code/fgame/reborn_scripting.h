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

#include <string>
#include <string_view>

#include "../qcommon/q_shared.h"

typedef enum scriptedEvType_e {
    SE_DEFAULT,
    SE_CONNECTED,
    SE_DISCONNECTED,
    SE_SPAWN,
    SE_DAMAGE,
    SE_KILL,
    SE_KEYPRESS,
    SE_INTERMISSION,
    SE_SERVERCOMMAND,
    SE_CHANGETEAM,
    SE_MAX

} scriptedEvType_t;

scriptedEvType_t EventNameToType(std::string_view name);

namespace reborn
{
constexpr size_t HashSize = 33; // 32 hex digits and the terminator

bool HashBytes(const void *data, size_t length, char *dest, size_t destSize);
bool HashFile(
    std::string_view path, char *dest, size_t destSize,
    long (*readFile)(const char *, void **, qboolean), void (*freeFile)(void *)
);

enum class UnregisterResult { Invalid, NotRegistered, Removed };

template<typename ScriptEventType>
UnregisterResult UnregisterEvent(scriptedEvType_t evType, ScriptEventType (&events)[SE_MAX])
{
    if (evType == SE_DEFAULT || evType >= SE_MAX) {
        return UnregisterResult::Invalid;
    }
    if (!events[evType].IsRegistered()) {
        return UnregisterResult::NotRegistered;
    }

    events[evType].label.Clear();
    return UnregisterResult::Removed;
}

int ParseKeyId(std::string_view token);

// ConsoleEvent tokens have already been unquoted by the command tokenizer.
template<typename Args>
bool ParseServerCommand(const Args& input, std::string& command, std::string& args)
{
    if (!input.NumArgs()) {
        return false;
    }

    command = input.GetString(1).c_str();
    if (command.empty()) {
        return false;
    }

    args.clear();
    for (int i = 2; i <= input.NumArgs(); ++i) {
        if (i > 2) {
            args += ' ';
        }
        args += input.GetString(i).c_str();
    }

    return true;
}
} // namespace reborn
