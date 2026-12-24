#pragma once

#include <map>
#include <string>
#include <vector>

#include "Professions.h"

/* Public kill statistics from https://gw2wingman.nevermindcreations.de */
namespace Wingman
{
    struct SpecKills
    {
        const Specialization *spec;
        int kills;
    };

    struct PlayerKills
    {
        bool is_loading = false;
        std::string error;
        std::map<int, std::map<const Specialization *, int>> by_boss; // by boss ID, all difficulties together
    };

    /* Loads them on the first call for an account. */
    const PlayerKills &KillsOf(const std::string &account);
    /* The next call of KillsOf loads them again. */
    void Forget(const std::string &account);

    /* Most played first, for more than one boss they are added up. */
    std::vector<SpecKills> SpecsAt(const PlayerKills &player, const std::vector<int> &boss_ids);
}
