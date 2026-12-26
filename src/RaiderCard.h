#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"

/* A trading card of a player as a picture. Raids, strikes, and fractals each have their own design. */
namespace RaiderCard
{
    constexpr auto WIDTH = 600;
    constexpr auto HEIGHT = 864;

    enum class Design
    {
        Raid,
        Strike,
        Fractal
    };

    struct Rank
    {
        std::string label;
        std::string value; // from F to SSS
        ImVec4 color;
    };

    struct Row
    {
        std::string label;
        std::string title;
        std::string subtitle;
        std::string value;
        std::filesystem::path icon;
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
        Design design = Design::Raid;
        std::string title; // like "RAIDS"
        ImVec4 color;
        std::filesystem::path art;
        std::string account;
        std::string place; // on the leaderboard, can be empty
        Rank rank;         // without a value if the player has none
        std::vector<Rank> category_ranks;
        std::string spec;
        std::string spec_details;
        std::filesystem::path spec_icon;
        std::vector<Row> rows;
        std::vector<Group> groups;
    };

    /* The bytes of a PNG file, empty if it did not work. With a scale of 2 the picture has twice the width and height. */
    std::string Draw(const Content &content, int scale = 1);
    bool Copy(const Content &content);
}
