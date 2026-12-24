#pragma once

#include <string>

/* Knows which pictures of the Guild Wars 2 Wiki show a skin. All functions return an empty string if there is none. */
namespace SkinPictures
{
    struct Look
    {
        int race = 2; // in the order of Mumble::ERace
        bool is_male = false;
        bool from_behind = false;
    };

    /* The skin alone */
    std::string OfPiece(int skin_id, const std::string &skin_name, bool is_armor);
    /* The armor set of the skin on a character, as close to the look as possible */
    std::string OfArmorSet(int skin_id, const Look &look);

    std::string Url(std::string file);
}
