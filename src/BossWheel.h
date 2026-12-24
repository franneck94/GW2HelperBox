#pragma once

#include <string>
#include <vector>

/* Picks a raid or strike boss and a class. */
namespace BossWheel
{
    struct Boss
    {
        std::string name;
        bool is_strike = false;
        bool is_done = false; // this week
    };

    /* The hint tells why it is not known which bosses are done, empty if it is known. */
    void Render(float width, const std::vector<Boss> &bosses, const std::string &done_hint);
}
