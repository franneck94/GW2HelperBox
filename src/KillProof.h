#pragma once

#include <map>
#include <string>
#include <vector>

#include "Wingman.h"

/* The kill proofs that a player shows on https://killproof.me */
namespace KillProof
{
    struct Item
    {
        std::string name;
        int amount = 0;
    };

    struct Player : Wingman::Answer
    {
        std::map<int, Item> items; // by item id
    };

    /* Loads the data on the first call. */
    const Player &Of(const std::string &account);
    /* The next call loads this player again. */
    void Forget(const std::string &account);

    /* The items that this boss drops. Empty if it has none, or if the player is not loaded.
       Most raid bosses have the same item in all difficulties. */
    std::vector<Item> ItemsAt(const Player &player, const Wingman::BossKey &boss);
}
