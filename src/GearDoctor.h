#pragma once

#include <string>
#include <vector>

#include "nlohmann/json.hpp"

#include "Types.h"

/* Looks for missing runes, sigils and infusions in the equipment templates of an account. */
namespace GearDoctor
{
    /* Shows the last check of the account, also from an earlier session. */
    void Render(const std::string &api_key);

    /* The arguments are the answers of the API, the most played characters are first. */
    std::vector<GearReport> Examine(const nlohmann::json &characters, const nlohmann::json &items);
    void RenderReports(const std::vector<GearReport> &reports);
}
