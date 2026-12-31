/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <limits.h>
#include <stdio.h>
#include "frame_pacing.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "line %d: %s\n", __LINE__, #test); return 1; } } while (0)

static int check_cap(int fps)
{
    framePacing_t pacing = {0};
    int elapsed = 0;
    int now = 0;

    for (int frame = 1; frame <= 60 * fps; ++frame) {
        elapsed = Com_FrameInterval(&pacing, fps, elapsed);
        now += elapsed;
        CHECK(now == (frame * 1000 + fps - 1) / fps);
    }
    CHECK(now == 60000);
    printf("%d frames in %d ms at %d FPS\n", 60 * fps, now, fps);
    return 0;
}

int main(void)
{
    framePacing_t pacing = {0};
    const int caps[] = {1, 60, 85, 100, 144, 240, 999, 1000};

    for (unsigned int i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i) {
        CHECK(check_cap(caps[i]) == 0);
    }

    CHECK(Com_FrameInterval(&pacing, 100, 0) == 10);
    CHECK(Com_FrameInterval(&pacing, 100, 11) == 9);
    CHECK(Com_FrameInterval(&pacing, 100, 9) == 10);
    CHECK(Com_FrameInterval(&pacing, 100, 250) == 10);
    CHECK(Com_FrameInterval(&pacing, 100, UINT_MAX) == 10);
    CHECK(Com_FrameInterval(&pacing, 85, 10) == 12);
    CHECK(Com_FrameInterval(&pacing, 144, 12) == 7);
    CHECK(Com_FrameInterval(&pacing, 0, 7) == 1);
    CHECK(Com_FrameInterval(&pacing, -1, 1) == 1);
    CHECK(Com_FrameInterval(&pacing, INT_MAX, 1) == 0);
    CHECK(Com_FrameInterval(&pacing, 240, 0) == 5);
    return 0;
}
