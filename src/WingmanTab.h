#pragma once

#include <string>
#include <vector>

/* The statistics of a player on Wingman. */
namespace WingmanTab
{
    /* own_account can be empty, the name is loaded with the API key then. */
    void Render(const std::string &own_account, const std::vector<std::string> &squad);
}
