#include "../code/cgame/cg_crosshair_layout.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

using crosshair_layout::Calculate;

static bool near(float actual, float expected)
{
    return std::fabs(actual - expected) < 0.001f;
}

static void checkCentered(const crosshair_layout::Rect& rect, float screenWidth, float screenHeight)
{
    CHECK(near(rect.x + rect.width * 0.5f, screenWidth * 0.5f));
    CHECK(near(rect.y + rect.height * 0.5f, screenHeight * 0.5f));
}

int main()
{
    // Stock defaults retain each texture's original dimensions.
    const auto normal = Calculate(640, 480, 16, 16, 1, 1, 0, -1, false);
    const auto friendDefault = Calculate(640, 480, 32, 24, 1, 1, 0, -1, true);
    CHECK(near(normal.width, 16) && near(normal.height, 16));
    CHECK(near(friendDefault.width, 32) && near(friendDefault.height, 24));
    checkCentered(normal, 640, 480);
    checkCentered(friendDefault, 640, 480);

    // An explicit size no longer depends on the artwork resolution.
    const auto smallArtwork = Calculate(1920, 1080, 16, 16, 1, 1, 24, -1, false);
    const auto largeArtwork = Calculate(1920, 1080, 128, 128, 1, 1, 24, -1, false);
    const auto friendInherited = Calculate(1920, 1080, 64, 32, 1, 1, 24, -1, true);
    CHECK(near(smallArtwork.width, 24) && near(largeArtwork.width, 24));
    CHECK(near(friendInherited.width, 24) && near(friendInherited.height, 12));
    checkCentered(smallArtwork, 1920, 1080);
    checkCentered(friendInherited, 1920, 1080);

    const auto friendOverride = Calculate(2560, 1080, 64, 32, 1.5f, 1.5f, 24, 32, true);
    const auto normalUnchanged = Calculate(2560, 1080, 64, 32, 1.5f, 1.5f, 24, 32, false);
    CHECK(near(friendOverride.width, 48) && near(friendOverride.height, 24));
    CHECK(near(normalUnchanged.width, 36) && near(normalUnchanged.height, 18));
    checkCentered(friendOverride, 2560, 1080);
    checkCentered(normalUnchanged, 2560, 1080);

    const auto friendNative = Calculate(640, 480, 64, 32, 1, 1, 24, 0, true);
    const auto lowerBound = Calculate(640, 480, 64, 64, 1, 1, 0.1f, -1, false);
    const auto upperBound = Calculate(640, 480, 64, 64, 1, 1, 999, -1, false);
    CHECK(near(friendNative.width, 64) && near(friendNative.height, 32));
    CHECK(near(lowerBound.width, 4) && near(upperBound.width, 128));
}
