#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"

/* A trading card of a player as a picture. */
namespace RaiderCard
{
    constexpr auto WIDTH = 600;
    constexpr auto HEIGHT = 840;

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

    struct Content
    {
        std::string account;
        Rank rank; // without a value if the player has none
        std::vector<Rank> category_ranks;
        std::string spec;
        std::string spec_details;
        ImVec4 spec_color;
        std::filesystem::path spec_icon;
        std::vector<Row> rows;
    };

    /* The bytes of a PNG file, empty if it did not work. With a scale of 2 the picture has twice the width and height. */
    std::string Draw(const Content &content, int scale = 1);
    bool CopyToClipboard(const std::string &png);
}
