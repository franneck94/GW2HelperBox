#pragma once

#include <string>
#include <vector>

/* Picks a raid or strike boss and a specialization, for one player or for the whole squad. */
namespace BossWheel
{
    struct Boss
    {
        std::string name;
        bool is_strike = false;
        bool is_done = false; // this week
        int wingman_id = 0;   // 0 if Wingman does not know the boss
    };

    struct Player
    {
        std::string name;
        int subgroup = 0; // 0 for parties
        bool is_self = false;
    };

    /* The hints tell why it is not known which bosses are done and who is in the squad, empty if it is known. */
    void Render(float width, const std::vector<Boss> &bosses, const std::string &done_hint, const std::vector<Player> &squad, const std::string &squad_hint);
    /* Empty until the wheel has stopped for the first time and while it is spinning */
    std::string RolledBoss();
}
