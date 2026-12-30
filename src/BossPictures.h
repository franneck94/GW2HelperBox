#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"
#include "nexus/Nexus.h"

/* Pictures about bosses to share, for example on Discord. */
namespace BossPictures
{
    inline const auto RAID_COLOR = ImVec4(0.45f, 0.68f, 0.95f, 1.0f);
    inline const auto STRIKE_COLOR = ImVec4(0.80f, 0.55f, 0.92f, 1.0f);
    constexpr auto CARD_WIDTH = 208;
    constexpr auto CARD_HEIGHT = 264;

    struct Boss
    {
        std::string name;
        bool is_strike = false;
        std::filesystem::path art;
    };

    struct Bounties
    {
        std::string date;
        std::array<Boss, 4> bosses;
        ImVec4 accent_color;
    };

    struct Day
    {
        std::string weekday;
        std::string date;
        std::array<Boss, 4> bosses;
    };

    /* The bounties of more than one day */
    struct Preview
    {
        std::string dates;
        std::vector<Day> days;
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
        std::string role; // like "Quick Heal", can be empty
        ImVec4 role_color;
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
    /* The artwork in the size of a card, dark at the bottom to put the name there. Returns nullptr as long as it is not there. */
    Texture_t *CardTexture(const std::string &name);

    bool Copy(const Bounties &content);
    bool Copy(const Preview &content);
    bool Copy(const Roll &content);
    /* The bytes of a PNG file, empty if it did not work */
    std::string Draw(const Roll &content, int scale);
}
