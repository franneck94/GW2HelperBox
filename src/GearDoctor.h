#pragma once

#include <string>
#include <vector>

#include "nlohmann/json.hpp"

/* Looks for missing runes, sigils and infusions in the equipment templates of an account. */
namespace GearDoctor
{
    struct Report
    {
        std::string character;
        std::string profession;
        std::string template_name;
        bool is_active = false;
        std::vector<std::string> findings; // empty if nothing is missing
    };

    void Render(const std::string &api_key);

    /* The arguments are the answers of the API, the most played characters are first. */
    std::vector<Report> Examine(const nlohmann::json &characters, const nlohmann::json &items);
    void RenderReports(const std::vector<Report> &reports);
}
