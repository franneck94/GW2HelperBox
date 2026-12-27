#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "imgui.h"

#include "BossCutouts.h"

/* A trading card of a player as a picture */
namespace RaiderCard
{
    /* 3:4 as the prepared cards in resources/boss_cards, so that their frame fits. */
    constexpr auto WIDTH = 600;
    constexpr auto HEIGHT = 800;

    struct Rank
    {
        std::string label;
        std::string value; // from F to SSS
        ImVec4 color;
    };

    /* How many bosses of a wing, an expansion, or a fractal are done */
    struct Group
    {
        std::string label;
        std::string value;
        ImVec4 color;
        int done = 0;
        int count = 0;
    };

    struct Content
    {
        ImVec4 color;     // only used without a rank or a cutout
        std::string boss; // the name of the one in the background
        std::filesystem::path art; // of a boss
        const BossCutouts::Cutout *cutout = nullptr; // without it, the whole artwork is the background
        std::span<const unsigned char> picture; // a prepared card with a frame, instead of the drawn one
        std::string account;
        std::string code; // for a card game, like "7B" for the second card of the seventh quartet, can be empty
        Rank rank;        // without a value if the player has none
        std::vector<Rank> category_ranks;
        std::string spec;
        std::string spec_details;
        std::filesystem::path spec_icon;
        std::vector<Group> groups;
    };

    /* The bytes of a PNG file, empty if it did not work. With a scale of 2 the picture has twice the width and height. */
    std::string Draw(const Content &content, int scale = 1);
    bool Copy(const Content &content);
}
