#pragma once

#include <string>

#include "Wingman.h"
#include "WingmanContent.h"

/* The latest logs of a player, and how close each one is to the best log of the same boss in the same patch */
namespace WingmanLogs
{
    void Render(const std::string &account, const Wingman::Bosses &bosses, const WingmanContent::Content &content);
}
