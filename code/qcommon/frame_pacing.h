/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef QCOMMON_FRAME_PACING_H
#define QCOMMON_FRAME_PACING_H

typedef struct {
    int fps;
    int budget;
} framePacing_t;

// Each millisecond costs fps units, so a frame always earns exactly 1000.
// Round the deadline up and carry the excess time into the next frame.
static inline int Com_FrameInterval(framePacing_t *pacing, int fps, unsigned int elapsed)
{
    int excess = 0;

    if (fps <= 0 || fps > 1000) {
        pacing->fps = 0;
        return fps <= 0 ? 1 : 0;
    }

    if (pacing->fps == fps && elapsed <= 1000) {
        excess = (int)elapsed * fps - pacing->budget;
        // Correct rounding and up to one extra millisecond of scheduler
        // jitter. Start fresh after a stall instead of issuing a burst.
        if (excess < 0 || excess >= 2 * fps || excess >= 1000) {
            excess = 0;
        }
    }

    pacing->fps = fps;
    pacing->budget = 1000 - excess;
    return (pacing->budget + fps - 1) / fps;
}

#endif
