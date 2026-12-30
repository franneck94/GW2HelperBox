#pragma once

#include "nexus/Nexus.h"
#include "rtapi/RTAPI.hpp"

/* The interface between the addon and its plugins, DLLs next to GW2HB.dll,
   named GW2HB_*.dll or added in the settings. Only plain types cross it, so
   each DLL keeps its own globals and memory. Raise the version whenever something here changes. */
constexpr auto PLUGIN_API_VERSION = 1;

/* What a plugin needs from the addon, only valid during the call */
struct PluginFrame
{
    RTAPI::RealTimeData *rtapi; // nullptr without RTAPI
    const char *theme;
    int font_size_percent;
    int popup_seconds;
    bool hide_notifications_in_combat;
};

struct Plugin
{
    const char *tab_name;
    void (*load)(AddonAPI_t *nexus);
    void (*unload)(); // must end all threads and remove all callbacks, as the DLL is freed afterwards
    /* Every frame, also while the window is hidden. Popups are placed from offset_y on. */
    void (*update)(const PluginFrame &frame, float &popup_offset_y);
    void (*render_tab)(const PluginFrame &frame);
};

/* Each plugin exports "GetPlugin". Returns nullptr if it was built for another version of this interface. */
using GetPluginFunction = const Plugin *(*)(int api_version);
