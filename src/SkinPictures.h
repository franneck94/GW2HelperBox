#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"

#include "Professions.h"

/* Knows which pictures of the Guild Wars 2 Wiki show a skin. The file is empty if there is none. */
namespace SkinPictures
{
    struct Look
    {
        int race = 2; // in the order of Mumble::ERace
        bool is_male = false;
    };

    /* A part of a picture, compared to the height of the picture */
    struct Area
    {
        ImVec2 start;
        ImVec2 end;
    };

    struct Picture
    {
        std::string file;
        std::vector<Area> areas; // the parts that show the skin, empty for the whole picture
        float zoom = 1.0f;       // makes the characters of different pictures equally large
    };

    /* The skin alone, most armor skins do not have such a picture. */
    Picture OfPiece(int skin_id, const std::string &skin_name, bool is_armor);
    /* The armor set of the skin from the front and from the back, on a character as close to the look as possible. Empty if there is none. */
    std::vector<Picture> OfArmorSet(int skin_id, const Look &look);
    /* The same, but only the parts of the pictures where the skin is */
    std::vector<Picture> OfArmorSkin(int skin_id, const Look &look);

    std::string Url(std::string file);
    /* The name of the file for Icons */
    std::string CacheName(const std::string &file);

    /* The icon of a spec, large and colored, to be used in pictures. Returns false as long as it is loading. */
    bool LoadSpecialization(const Specialization &specialization, std::filesystem::path &path);
}
