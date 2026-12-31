#pragma once

/* Times the fights in raids, strikes, and fractals and keeps the personal bests. */
namespace FightTimer
{
    void Load();   // needs Globals::APIDefs
    void Unload(); // must run before the addon is unloaded
    void Update(); // every frame, also while the window is hidden
    void Render();
    void RenderPopup(float &offset_y); // the difference to the best after a kill, and the pace

    bool IsRaidOrStrikeMap(int map_id);
}
