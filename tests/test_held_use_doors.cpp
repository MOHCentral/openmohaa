#include "fgame/player_held_use.h"

#include <cstdio>

int main()
{
    PlayerHeldDoorUse use;
    auto check = [](bool actual, bool expected, const char *step) {
        if (actual != expected) {
            std::fprintf(stderr, "held door use failed at %s\n", step);
            return false;
        }
        return true;
    };

    // Without opt-in, a held press never starts a door retry.
    use.ButtonChanged(true);
    if (!check(use.ShouldTry(false, true, false), false, "default")) return 1;

    // The initial press is handled by the regular impulse path. Subsequent
    // frames may keep looking until a door comes into reach.
    if (!check(use.ShouldTry(true, true, true), false, "press")) return 1;
    if (!check(use.ShouldTry(true, true, false), true, "out of reach")) return 1;
    if (!check(use.ShouldTry(true, true, false), true, "still approaching")) return 1;
    use.DoorUsed();
    if (!check(use.ShouldTry(true, true, false), false, "door already used")) return 1;

    use.ButtonChanged(false);
    if (!check(use.ShouldTry(true, false, false), false, "released")) return 1;
    use.ButtonChanged(true);
    if (!check(use.ShouldTry(true, true, false), true, "new press")) return 1;
    use.Restore(true);
    if (!check(use.ShouldTry(true, true, false), false, "loaded held press")) return 1;
    return 0;
}
