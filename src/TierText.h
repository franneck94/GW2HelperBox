#pragma once

#include <map>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

/* The lines like "**S:** name, name" of a copied tier list, chat programs may remove the stars. */
namespace TierText
{
    inline std::map<std::string, std::vector<std::string>> Parse(const std::string_view text)
    {
        std::map<std::string, std::vector<std::string>> ranking;
        std::set<std::string> seen;
        for (const auto part : std::views::split(text, '\n'))
        {
            auto line = std::string{std::string_view{part}};
            std::erase(line, '*');
            std::erase(line, '\r');
            if (line.size() < 3 || std::string_view{"SABCD"}.find(line[0]) == std::string_view::npos || line[1] != ':')
                continue;
            for (const auto entry : std::views::split(std::string_view{line}.substr(2), ','))
            {
                auto name = std::string_view{entry};
                const auto first = name.find_first_not_of(' ');
                if (first == std::string_view::npos)
                    continue;
                name = name.substr(first, name.find_last_not_of(' ') - first + 1);
                if (seen.emplace(name).second)
                    ranking[line.substr(0, 1)].emplace_back(name);
            }
        }
        return ranking;
    }
}
