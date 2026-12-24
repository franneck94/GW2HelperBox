#pragma once

#include <string>

#include "nexus/Nexus.h"

/* Loads icons in the background and keeps them in the addon folder. All functions return nullptr as long as the icon is not there. */
namespace Icons
{
    Texture_t *FromItem(int item_id);
    /* The name has to be unique and is also the file name. */
    Texture_t *FromUrl(const std::string &name, const std::string &url);
    bool IsLoading(const std::string &name);
}
