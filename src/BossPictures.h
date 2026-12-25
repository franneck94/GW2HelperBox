#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"

/* Pictures about raid and strike bosses to share, for example on Discord. */
namespace BossPictures
{
    struct Boss
    {
        std::string name;
        bool is_strike = false;
        std::filesystem::path art;
    };

    struct Bounty
    {
        Boss boss;
        bool is_done = false;
    };

    struct Bounties
    {
        std::string date;
        std::array<Bounty, 4> bounties;
        ImVec4 accent_color;
    };

    struct Player
    {
        std::string name; // empty if the roll is not for a squad
        int subgroup = 0; // 0 for parties
        std::string spec;
        std::string profession;
        ImVec4 color;
        std::filesystem::path icon;
    };

    struct Roll
    {
        Boss boss;
        std::string mode; // NM, CM, or empty if it does not matter
        std::vector<Player> players;
        ImVec4 accent_color;
    };

    /* Returns false as long as the artwork of the boss is loading. */
    bool LoadArt(Boss &boss);

    bool Copy(const Bounties &content);
    bool Copy(const Roll &content);
}
