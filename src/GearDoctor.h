#pragma once

#include <string>
#include <vector>

#include "nlohmann/json.hpp"

/* Looks for mistakes in the equipment templates of an account, like empty infusion slots or missing runes. */
namespace GearDoctor
{
    enum class Severity
    {
        Problem,
        Check, // can be on purpose
        Hint
    };

    struct Finding
    {
        Severity severity;
        std::string text;
    };

    struct Report
    {
        std::string character;
        std::string profession;
        std::string template_name;
        bool is_active = false;
        std::vector<Finding> findings; // empty if everything is fine
    };

    void Render(const std::string &api_key);

    /* The arguments are the answers of the API, the most played characters are first. */
    std::vector<Report> Examine(const nlohmann::json &characters, const nlohmann::json &items, const nlohmann::json &stats);
    void RenderReports(const std::vector<Report> &reports);
}
