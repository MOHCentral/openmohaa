#include "bot_preferences.h"
#include <cstring>
#include <cstdio>

using namespace bot_preferences;

static int failures = 0;
static void check(bool result, const char *description)
{
    if (!result) {
        std::fprintf(stderr, "FAIL: %s\n", description);
        ++failures;
    }
}

int main()
{
    const SkillSettings novice = GetSkillSettings(1);
    const SkillSettings easy = GetSkillSettings(2);
    const SkillSettings average = GetSkillSettings(3);
    const SkillSettings hard = GetSkillSettings(4);
    const SkillSettings expert = GetSkillSettings(5);
    check(std::strcmp(average.name, "Average") == 0 && average.reaction == 1.0f
          && average.spread == 1.0f && average.turn == 1.0f, "stock skill is unchanged");
    check(novice.reaction > easy.reaction && easy.reaction > average.reaction
          && average.reaction > hard.reaction && hard.reaction > expert.reaction,
          "higher skill reduces reaction delay");
    check(novice.spread > easy.spread && easy.spread > average.spread
          && average.spread > hard.spread && hard.spread > expert.spread,
          "higher skill reduces aim spread");
    check(novice.turn < easy.turn && easy.turn < average.turn
          && average.turn < hard.turn && hard.turn < expert.turn,
          "higher skill increases turn speed");
    check(std::strcmp(GetSkillSettings(0).name, "Average") == 0
          && std::strcmp(GetSkillSettings(6).name, "Average") == 0,
          "invalid skill falls back to Average");
    check(ParseSkill("1") == 1 && ParseSkill("5") == 5
          && ParseSkill("0") == 0 && ParseSkill("6") == 0
          && ParseSkill("3foo") == 0 && ParseSkill(nullptr) == 0,
          "only complete skill levels are accepted");

    constexpr unsigned int all = 0x3f;
    check(SelectPrimary(nullptr, all, 0) == nullptr
          && SelectPrimary("", all, 0) == nullptr, "empty preference uses auto");
    check(SelectPrimary("grenade landmine pistol", all, 0) == nullptr,
          "non primary weapons are rejected");
    check(std::strcmp(SelectPrimary("SNIPER, rifle smg", all, 0), "sniper") == 0
          && std::strcmp(SelectPrimary("SNIPER, rifle smg", all, 1), "rifle") == 0
          && std::strcmp(SelectPrimary("SNIPER, rifle smg", all, 2), "smg") == 0,
          "case insensitive weapon list is selectable");
    check(std::strcmp(SelectPrimary("rifle, rifle, smg", all, 2), "rifle") == 0,
          "duplicate entries do not bias selection");
    check(std::strcmp(SelectPrimary("sniper rifle", 1u << 0, 0), "rifle") == 0
          && SelectPrimary("sniper", 1u << 0, 0) == nullptr,
          "banned classes are excluded and trigger fallback");
    check(ParseTeam("allies") == PREFER_ALLIES && ParseTeam("AXIS") == PREFER_AXIS
          && ParseTeam("spectator") == PREFER_AUTO && ParseTeam(nullptr) == PREFER_AUTO,
          "only playable sides are accepted");
    return failures ? 1 : 0;
}
