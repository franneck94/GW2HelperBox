#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "imgui.h"
#include "nexus/Nexus.h"

#include "SkinPictures.h"

/* A picture of an outfit to share, for example on Discord */
namespace OutfitCard
{
    struct Piece
    {
        std::string slot;
        std::string name;
        std::string price;
        ImVec4 rarity_color;
        int skin_id = 0;
        std::string icon_url;
        SkinPictures::Picture picture; // without a file only the icon is shown
    };

    struct Dye
    {
        std::string name;
        std::array<int, 3> color = {};
    };

    struct Content
    {
        std::string title;
        std::string subtitle;
        std::string price;
        std::string price_note; // can be empty
        std::string profession;
        ImVec4 accent_color;
        std::vector<Piece> pieces;
        std::vector<Dye> dyes;
    };

    /* The card on the screen. The previous one stays as long as the pictures are loading, nullptr if there is none yet. */
    Texture_t *Texture(const Content &content, bool &is_loading);
    /* Nothing as long as the pictures are loading, afterwards whether it worked */
    std::optional<bool> Copy(const Content &content);
}
