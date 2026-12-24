#pragma once

#include <string>
#include <vector>

#include "BossWheel.h"

/* What a player would play at a boss, going by the kills on Wingman. */
namespace PlayerWheel
{
    void Render(float width, const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &squad);
}
