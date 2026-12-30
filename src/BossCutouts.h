#pragma once

#include <span>
#include <string_view>

#include "imgui.h"

/* Which part of the artwork is the boss itself, to put it in front of another background */
namespace BossCutouts
{
    struct Cutout
    {
        int art_width; // it only fits to a picture of this size
        int art_height;
        int x; // of the boss in the artwork
        int y;
        int width;
        int height;
        std::span<const unsigned char> mask; // a PNG file, white is the boss
        std::span<const unsigned char> art;  // a JPEG file, empty if the artwork is on the wiki
        ImVec4 color;                        // that fits to the boss
        int card_width;                      // of the boss on a RaiderCard, so that all have a similar size
    };

    /* The same names as in BossPictures. Returns nullptr if there is none. */
    const Cutout *Find(std::string_view name);
}
