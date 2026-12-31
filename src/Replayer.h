#pragma once

#include "Wingman.h"

/* GW2 Combat Replayer, which the user can have in a folder of PATH */
namespace Replayer
{
    bool IsInstalled();
    /* With the log of arcdps if it is on this computer, else with the one on Wingman */
    void Open(const Wingman::PlayerLog &log);
    void Unload(); // must run before the addon is unloaded
}
