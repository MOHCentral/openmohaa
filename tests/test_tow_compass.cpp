#include "tow_compass_selection.h"

#include <array>
#include <memory>

#define CHECK(condition) \
    do { \
        if (!(condition)) return __LINE__; \
    } while (false)

struct Target {
    std::array<float, 3> origin;

    std::array<float, 3> GetOrigin() const { return origin; }
};

int main()
{
    TowCompassSelection<std::shared_ptr<Target>, std::array<float, 3>> selection;
    std::array<float, 3> position = {99, 99, 99};

    CHECK(!selection.GetPosition(false, position));
    CHECK(!selection.GetPosition(true, position));
    CHECK((position == std::array<float, 3>{99, 99, 99}));

    auto axis = std::make_shared<Target>(Target{{100, 200, 300}});
    auto allies = std::make_shared<Target>(Target{{400, 500, 600}});
    selection.Select(false, axis);
    selection.Select(true, allies);
    CHECK(selection.GetPosition(false, position));
    CHECK((position == std::array<float, 3>{100, 200, 300}));
    CHECK(selection.GetPosition(true, position));
    CHECK((position == std::array<float, 3>{400, 500, 600}));

    axis->origin = {120, 220, 320};
    CHECK(selection.GetPosition(false, position));
    CHECK((position == std::array<float, 3>{120, 220, 320}));

    auto replacement = std::make_shared<Target>(Target{{700, 800, 900}});
    selection.Select(false, replacement);
    CHECK(!selection.ClearIfSelected(false, axis));
    CHECK(selection.GetPosition(false, position));
    CHECK((position == std::array<float, 3>{700, 800, 900}));

    CHECK(selection.ClearIfSelected(false, replacement));
    CHECK(!selection.GetPosition(false, position));
    CHECK(selection.GetPosition(true, position));
    CHECK((position == std::array<float, 3>{400, 500, 600}));

    selection.Clear(true);
    CHECK(!selection.GetPosition(true, position));
}
