/*
 * Dialogue gain policy, kept separate from the audio device so it can be
 * checked with offline numeric tests.
 */
#pragma once

#include "../qcommon/q_shared.h"

#include <cmath>

inline bool S_IsDialogChannel(int channel)
{
    return channel == CHAN_DIALOG || channel == CHAN_DIALOG_SECONDARY;
}

inline float S_ScaledDialogVolume(int channel, float volume, float scale)
{
    if (!S_IsDialogChannel(channel)) {
        return volume;
    }

    // Negative sound volumes mean the normal (unity) alias volume.  Convert
    // that sentinel before scaling, including when dialogue is muted.
    if (!(scale > 0.0f) || !std::isfinite(scale)) {
        return 0.0f;
    }

    const float scaled = (volume < 0.0f ? 1.0f : volume) * scale;
    return std::isfinite(scaled) ? scaled : 0.0f;
}
