#pragma once

#include <string>

#include "Wingman.h"
#include "WingmanContent.h"

/* The latest logs of a player, and how close each one is to the best log of the same boss in the same patch */
namespace WingmanLogs
{
    /* The same as the row of a log in the table, for a popup. Returns false as long as the top logs are loading. */
    bool RenderSummary(const Wingman::PlayerLog &log);
    void Render(const std::string &account, const Wingman::Bosses &bosses, const WingmanContent::Content &content, bool is_own);
}
