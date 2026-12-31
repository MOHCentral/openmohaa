/*
 * Zoom artwork is selected from the item name already present in CS_WEAPONS.
 * Mods can provide textures/hud/zoom_<normalized item name> as a shader or
 * image; no new snapshot field or client game message is required.
 */
#pragma once

#include <cstddef>

enum class ZoomOverlayType {
    None,
    Generic,
    Kar98,
    Binoculars,
    SpyCamera,
    Custom
};

inline bool CG_ZoomItemNameEquals(const char *a, const char *b)
{
    if (!a || !b) {
        return false;
    }

    while (*a && *b) {
        char left  = *a++;
        char right = *b++;
        if (left >= 'A' && left <= 'Z') left += 'a' - 'A';
        if (right >= 'A' && right <= 'Z') right += 'a' - 'A';
        if (left != right) return false;
    }
    return *a == *b;
}

inline ZoomOverlayType CG_SelectZoomOverlay(const char *itemName, int zoom, bool hasCustomArtwork)
{
    if (CG_ZoomItemNameEquals(itemName, "Spy Camera")) return ZoomOverlayType::SpyCamera;
    if (CG_ZoomItemNameEquals(itemName, "Binoculars")) return ZoomOverlayType::Binoculars;
    if (zoom <= 0 || zoom > 30) return ZoomOverlayType::None;
    if (CG_ZoomItemNameEquals(itemName, "KAR98 - Sniper")) return ZoomOverlayType::Kar98;
    return hasCustomArtwork ? ZoomOverlayType::Custom : ZoomOverlayType::Generic;
}

inline bool CG_BuildZoomOverlayName(const char *itemName, char *out, std::size_t outSize)
{
    constexpr char prefix[] = "textures/hud/zoom_";
    constexpr std::size_t prefixLength = sizeof(prefix) - 1;

    if (!out || outSize <= prefixLength + 1) return false;
    out[0] = '\0';
    if (!itemName || !*itemName) return false;

    std::size_t length = prefixLength;
    for (std::size_t i = 0; i < prefixLength; ++i) out[i] = prefix[i];

    bool separator = false;
    for (const char *p = itemName; *p; ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (separator && length > prefixLength) {
                if (length + 1 >= outSize) { out[0] = '\0'; return false; }
                out[length++] = '_';
            }
            if (length + 1 >= outSize) { out[0] = '\0'; return false; }
            out[length++] = c;
            separator = false;
        } else {
            separator = true;
        }
    }

    if (length == prefixLength) { out[0] = '\0'; return false; }
    out[length] = '\0';
    return true;
}
