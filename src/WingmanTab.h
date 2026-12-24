#pragma once

#include <string>
#include <vector>

#include "Wingman.h"

/* The statistics of a player on Wingman, the player is shared with the Roulette tab. */
namespace WingmanTab
{
    void Render(const std::vector<std::string> &squad);

    void RenderPlayerInput(const std::vector<std::string> &squad);
    void RenderSpecs(const std::vector<Wingman::SpecKills> &specs, float width);
}
