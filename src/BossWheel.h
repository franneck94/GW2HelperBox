#pragma once

#include <string>
#include <vector>

/* Picks a raid or strike boss and a specialization, for one player or for the whole squad. */
namespace BossWheel
{
    constexpr auto MAX_SQUAD_SIZE = 10;

    enum class Category
    {
        Raid,
        IbsStrike,
        EodStrike,
        SotoStrike,
        OtherStrike,
    };

    struct Boss
    {
        std::string name;
        Category category = Category::Raid;
        bool has_challenge_mode = false;
        bool is_done = false; // this week

        bool IsStrike() const { return category != Category::Raid; }
    };

    struct Player
    {
        std::string name;
        int subgroup = 0; // 0 for parties
        bool is_self = false;
    };

    /* The specs at the top are the ones of the own player, the others have all of them by default.
       The hints tell why it is not known which bosses are done and who is in the squad, empty if it is known. */
    void Render(float width, const std::vector<Boss> &bosses, const std::string &done_hint, const std::vector<Player> &squad, bool is_squad_shown, const std::string &squad_hint, const std::string &own_account);
}
