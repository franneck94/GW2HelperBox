#pragma once

/* Times the fights in raids and strikes and keeps the personal bests. */
namespace FightTimer
{
    void Load();   // needs Globals::APIDefs
    void Unload(); // must run before the addon is unloaded
    void Update(); // every frame, also while the window is hidden
    void Render();

    bool IsRaidOrStrikeMap(int map_id);
}
