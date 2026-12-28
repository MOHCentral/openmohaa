/*
 * Loading-menu map names come from server info as well as local commands.
 * Reject an overlong name instead of truncating it into a different map.
 */
#pragma once

#include <cstddef>
#include <cstring>

inline bool CL_CopyLoadingMapName(char *dest, size_t destSize, const char *name)
{
    if (!dest || !destSize || !name || !*name) {
        return false;
    }

    const size_t length = std::strlen(name);
    if (length >= destSize) {
        return false;
    }

    std::memcpy(dest, name, length + 1);
    return true;
}
