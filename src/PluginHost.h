#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "PluginApi.h"

/* Loads the plugins of the addon. */
namespace PluginHost
{
    struct File
    {
        std::string name; // like "GW2HB_SquadNotes.dll"
        bool is_enabled;
        bool is_loaded; // false for an enabled one if it cannot be loaded
    };

    /* Finds the plugins in this folder and loads those that are not disabled. */
    void Load(const std::filesystem::path &folder, AddonAPI_t *nexus);
    /* Must run before the addon is unloaded. */
    void Unload();

    std::vector<File> Files();
    std::vector<std::string> OtherFiles(); // the other DLLs in the folder, which can be added
    void Add(const std::string &name);
    /* Loads or unloads the plugin and saves the choice, an added one is removed from the list when disabled. Not while code of the plugin runs. */
    void SetEnabled(const std::string &name, bool is_enabled);

    std::vector<const Plugin *> Plugins(); // the loaded ones
    void Update(float &popup_offset_y);
    void RenderTab(const Plugin &plugin);
}
