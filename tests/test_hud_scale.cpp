#include "../code/qcommon/hud_layout.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

static bool near(float actual, float expected)
{
    return std::fabs(actual - expected) < 0.001f;
}

static void checkBottomRight(float screenWidth, float screenHeight, float scale)
{
    // HUD offsets and dimensions are transformed around the same edge anchor.
    float x = screenWidth - 80.0f;
    float y = screenHeight - 40.0f;
    float width = 64.0f;
    float height = 32.0f;
    hud_layout::ScaleRect(x, y, width, height, screenWidth, screenHeight, scale);
    CHECK(near(screenWidth - x, 80.0f * scale));
    CHECK(near(screenHeight - y, 40.0f * scale));
    CHECK(near(width, 64.0f * scale));
    CHECK(near(height, 32.0f * scale));
}

int main()
{
    CHECK(near(hud_layout::BoundedScale(1.0f), 1.0f));
    CHECK(near(hud_layout::BoundedScale(0.1f), 0.5f));
    CHECK(near(hud_layout::BoundedScale(3.0f), 1.5f));
    CHECK(near(hud_layout::BoundedScale(std::numeric_limits<float>::quiet_NaN()), 1.0f));
    CHECK(near(hud_layout::BoundedScale(std::numeric_limits<float>::infinity()), 1.0f));

    // Widget scale follows the resolution's existing base scale.
    CHECK(near(hud_layout::Scaled(1.0f, 1.25f), 1.25f));
    CHECK(near(hud_layout::Scaled(2.0f, 1.25f), 2.5f));
    CHECK(near(hud_layout::Scaled(2.0f, 0.5f), 1.0f));

    for (const float scale : {0.5f, 1.0f, 1.5f}) {
        checkBottomRight(640, 480, scale);
        checkBottomRight(1920, 1080, scale);
        checkBottomRight(2560, 1080, scale);

        float x = 320.0f - 32.0f;
        float y = 240.0f - 16.0f;
        float width = 64.0f;
        float height = 32.0f;
        hud_layout::ScaleRect(x, y, width, height, 320, 240, scale);
        CHECK(near(x + width * 0.5f, 320.0f));
        CHECK(near(y + height * 0.5f, 240.0f));
    }
}
