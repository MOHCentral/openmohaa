#include "../code/client/snd_dialog_gain.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

static bool Equal(float a, float b)
{
    return std::fabs(a - b) < 0.00001f;
}

int main()
{
    for (int channel : {CHAN_DIALOG, CHAN_DIALOG_SECONDARY}) {
        CHECK(Equal(S_ScaledDialogVolume(channel, 0.8f, 0.0f), 0.0f));
        CHECK(Equal(S_ScaledDialogVolume(channel, -1.0f, 0.0f), 0.0f));
        CHECK(Equal(S_ScaledDialogVolume(channel, 0.8f, 0.5f), 0.4f));
        CHECK(Equal(S_ScaledDialogVolume(channel, 0.8f, 1.0f), 0.8f));
        CHECK(Equal(S_ScaledDialogVolume(channel, 0.8f, 1.5f), 1.2f));
        CHECK(Equal(S_ScaledDialogVolume(channel, -1.0f, 1.5f), 1.5f));
        CHECK(Equal(S_ScaledDialogVolume(channel, 0.8f, -1.0f), 0.0f));
        CHECK(Equal(S_ScaledDialogVolume(channel, -1.0f, 1.5f) * 0.5f, 0.75f));
        CHECK(Equal(S_ScaledDialogVolume(channel, 0.8f, std::numeric_limits<float>::infinity()), 0.0f));
        CHECK(Equal(S_ScaledDialogVolume(channel, 2.0f, std::numeric_limits<float>::max()), 0.0f));
    }

    CHECK(Equal(S_ScaledDialogVolume(CHAN_MENU, 0.8f, 0.0f), 0.8f));
    CHECK(Equal(S_ScaledDialogVolume(CHAN_LOCAL, -1.0f, 1.5f), -1.0f));
}
