#pragma once

#include <filesystem>
#include <string>

#include "nexus/Nexus.h"

/* Loads icons in the background and keeps them in the addon folder. All functions return nullptr as long as the icon is not there. */
namespace Icons
{
    Texture_t *FromItem(int item_id);
    /* The name has to be unique and is also the file name. */
    Texture_t *FromUrl(const std::string &name, const std::string &url);
    bool IsLoading(const std::string &name);
    /* Requests the icon and sets the path to its file. Returns false as long as it is loading. */
    bool Load(const std::string &name, const std::string &url, std::filesystem::path &path);
    /* The file of the icon, it only exists if the icon was loaded. */
    std::filesystem::path Path(const std::string &name);
}
