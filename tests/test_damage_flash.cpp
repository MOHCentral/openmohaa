#include "fgame/player_feedback.h"

#include <cmath>
#include <cstdio>

static bool near(float actual, float expected)
{
    return std::fabs(actual - expected) < 0.00001f;
}

int main()
{
    const struct { const char *input; float expected; } scales[] = {
        {nullptr, 1.0f}, {"", 1.0f}, {"0", 0.0f}, {"0.25", 0.25f},
        {"1", 1.0f}, {"-1", 0.0f}, {"2", 1.0f}, {"nan", 1.0f},
        {"0.5x", 1.0f}
    };
    for (const auto& test : scales) {
        if (!near(PlayerDamageFlashScale(test.input), test.expected)) {
            std::fprintf(stderr, "scale failed for %s\n", test.input ? test.input : "(null)");
            return 1;
        }
    }

    // Water and lava remain when damage flashing is disabled.
    const struct { float environment, damage, scale, expected; } blends[] = {
        {0.3f, 0.5f, 0.0f, 0.3f}, {0.8f, 0.5f, 0.0f, 0.8f},
        {0.3f, 0.5f, 1.0f, 0.65f}, {0.0f, 0.5f, 0.25f, 0.125f}
    };
    for (const auto& test : blends) {
        if (!near(PlayerDamageFlashAlpha(test.environment, test.damage, test.scale), test.expected)) {
            std::fputs("damage/environment blend failed\n", stderr);
            return 1;
        }
    }
    return 0;
}
