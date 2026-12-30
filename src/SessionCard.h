#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/* The picture of the fights of a session, to share it */
namespace SessionCard
{
    struct Fight
    {
        std::string boss;
        bool is_kill = false;
        std::int64_t ms = 0;
        std::optional<std::int64_t> difference; // to the best before it
        std::string log;                        // spec and DPS of the Wingman log, empty without one
    };

    bool Copy(const std::vector<Fight> &fights); // oldest first
}
