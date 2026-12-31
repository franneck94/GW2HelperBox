#pragma once

#include <string>
#include <vector>

#include "imgui.h"

/* The statistics of a player on Wingman. */
namespace WingmanTab
{
    /* own_account can be empty, the name is loaded with the API key then. */
    void Render(const std::string &own_account, const std::vector<std::string> &squad);

    /* Starts a table row with a stripe at the left side, both in the color of a group, and enters its first column. */
    void BeginGroupRow(const ImVec4 &color, float background_alpha);
}
