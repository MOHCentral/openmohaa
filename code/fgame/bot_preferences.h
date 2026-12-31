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

#include <cstddef>

namespace bot_preferences {

struct SkillSettings {
    const char *name;
    float       reaction;
    float       spread;
    float       turn;
};

inline bool ValidSkill(int skill)
{
    return skill >= 1 && skill <= 5;
}

inline int ParseSkill(const char *value)
{
    return value && value[0] >= '1' && value[0] <= '5' && !value[1] ? value[0] - '0' : 0;
}

inline SkillSettings GetSkillSettings(int skill)
{
    static constexpr SkillSettings levels[] = {
        {"Novice", 2.0f, 2.0f, 0.6f},
        {"Easy", 1.5f, 1.5f, 0.8f},
        {"Average", 1.0f, 1.0f, 1.0f},
        {"Hard", 0.6f, 0.6f, 1.3f},
        {"Expert", 0.3f, 0.3f, 1.8f},
    };

    return levels[ValidSkill(skill) ? skill - 1 : 2];
}

enum TeamPreference { PREFER_AUTO, PREFER_ALLIES, PREFER_AXIS };

inline bool SameWord(const char *word, std::size_t length, const char *expected)
{
    std::size_t i = 0;
    for (; i < length && expected[i]; ++i) {
        const char a = word[i] >= 'A' && word[i] <= 'Z' ? word[i] + ('a' - 'A') : word[i];
        if (a != expected[i]) {
            return false;
        }
    }
    return i == length && !expected[i];
}

inline TeamPreference ParseTeam(const char *value)
{
    if (!value) {
        return PREFER_AUTO;
    }

    std::size_t length = 0;
    while (value[length]) {
        ++length;
    }
    if (SameWord(value, length, "allies")) {
        return PREFER_ALLIES;
    }
    if (SameWord(value, length, "axis")) {
        return PREFER_AXIS;
    }
    return PREFER_AUTO;
}

// Matches Player::EventPrimaryDMWeapon's six non-mine primary classes.
inline const char *SelectPrimary(const char *list, unsigned int allowed, unsigned int pick)
{
    static constexpr const char *weapons[] = {"rifle", "sniper", "smg", "mg", "heavy", "shotgun"};
    unsigned int selected[6];
    unsigned int count = 0;

    if (!list) {
        return nullptr;
    }

    while (*list) {
        while (*list == ' ' || *list == '\t' || *list == ',' || *list == '\n') {
            ++list;
        }
        const char *word = list;
        while (*list && *list != ' ' && *list != '\t' && *list != ',' && *list != '\n') {
            ++list;
        }
        const std::size_t length = list - word;
        if (!length) {
            continue;
        }

        for (unsigned int i = 0; i < 6; ++i) {
            if ((allowed & (1u << i)) && SameWord(word, length, weapons[i])) {
                bool duplicate = false;
                for (unsigned int j = 0; j < count; ++j) {
                    duplicate |= selected[j] == i;
                }
                if (!duplicate) {
                    selected[count++] = i;
                }
                break;
            }
        }
    }

    return count ? weapons[selected[pick % count]] : nullptr;
}

} // namespace bot_preferences
