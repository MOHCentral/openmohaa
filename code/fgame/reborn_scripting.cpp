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

#include "reborn_scripting.h"
#include "md5.h"

#include <charconv>

scriptedEvType_t EventNameToType(std::string_view name)
{
    static constexpr std::string_view names[] = {
        "", "connected", "disconnected", "spawn", "damage", "kill",
        "keypress", "intermission", "servercommand", "changeteam"
    };
    static_assert(sizeof(names) / sizeof(names[0]) == SE_MAX);

    for (int i = SE_DEFAULT + 1; i < SE_MAX; ++i) {
        if (name == names[i]) {
            return static_cast<scriptedEvType_t>(i);
        }
    }

    return SE_DEFAULT;
}

namespace reborn
{
static bool ValidGamePath(std::string_view path)
{
    if (path.empty() || path.size() >= MAX_QPATH || path.front() == '/' || path.front() == '\\') {
        return false;
    }

    for (unsigned char c : path) {
        if (c < 32 || c == 127 || c == ':') {
            return false;
        }
    }

    // Match FS_FOpenFileReadDir's rejection of ".." anywhere in a qpath.
    return path.find("..") == path.npos && path.back() != '/' && path.back() != '\\'
        && path.substr(path.find_last_of("/\\") + 1) != ".";
}

bool HashBytes(const void *data, size_t length, char *dest, size_t destSize)
{
    if (!dest || destSize < HashSize || (!data && length)) {
        return false;
    }

    md5_state_t state;
    md5_byte_t  digest[16];
    md5_init(&state);
    md5_append(&state, static_cast<const md5_byte_t *>(data), length);
    md5_finish(&state, digest);

    static constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(digest); ++i) {
        dest[2 * i]     = hex[digest[i] >> 4];
        dest[2 * i + 1] = hex[digest[i] & 15];
    }
    dest[HashSize - 1] = '\0';
    return true;
}

bool HashFile(
    std::string_view path, char *dest, size_t destSize,
    long (*readFile)(const char *, void **, qboolean), void (*freeFile)(void *)
)
{
    if (!dest || destSize < HashSize || !ValidGamePath(path)) {
        return false;
    }

    void      *buffer = nullptr;
    const long length = readFile(std::string(path).c_str(), &buffer, qtrue);
    if (!buffer) {
        return false;
    }

    const bool success = length >= 0 && HashBytes(buffer, length, dest, destSize);
    freeFile(buffer);
    return success;
}

int ParseKeyId(std::string_view token)
{
    if (token.empty()) {
        return 0;
    }
    if (token.front() == '+') {
        token.remove_prefix(1);
        if (token.empty() || token.front() == '-') {
            return 0;
        }
    }

    int         id;
    const char *end    = token.data() + token.size();
    const auto  result = std::from_chars(token.data(), end, id);
    return result.ec == std::errc() && result.ptr == end ? id : 0;
}
} // namespace reborn
