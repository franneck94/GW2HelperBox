#include <algorithm>
#include <format>
#include <string>

#include <Windows.h>

#include "PluginHost.h"
#include "Settings.h"
#include "Shared.h"

namespace
{
    struct Found
    {
        std::filesystem::path path;
        std::string name; // the file name, as UTF-8
        HMODULE module = nullptr;
        const Plugin *plugin = nullptr; // nullptr while not loaded
    };
    std::vector<Found> found;
    AddonAPI_t *api = nullptr;
    std::filesystem::path plugin_folder;

    bool is_own_plugin(const std::string &name)
    {
        return name.starts_with("GW2HB_");
    }

    std::vector<std::string> dll_names()
    {
        std::vector<std::string> names;
        std::error_code error;
        for (const auto &entry : std::filesystem::directory_iterator(plugin_folder, error))
        {
            if (entry.path().extension() != L".dll")
                continue;
            const auto name = entry.path().filename().u8string();
            names.emplace_back(name.begin(), name.end());
        }
        return names;
    }

    void load(Found &file)
    {
        const auto module = LoadLibraryW(file.path.c_str());
        const auto get_plugin = module != nullptr ? reinterpret_cast<GetPluginFunction>(GetProcAddress(module, "GetPlugin")) : nullptr;
        const auto *plugin = get_plugin != nullptr ? get_plugin(PLUGIN_API_VERSION) : nullptr;
        if (plugin == nullptr)
        {
            api->Log(LOGL_WARNING, Globals::ADDON_NAME, std::format("The plugin {} cannot be loaded, it may be from another version.", file.name).c_str());
            if (module != nullptr)
                FreeLibrary(module);
            return;
        }

        plugin->load(api);
        file.module = module;
        file.plugin = plugin;
        api->Log(LOGL_INFO, Globals::ADDON_NAME, std::format("Loaded the plugin {}.", file.name).c_str());
    }

    void unload(Found &file)
    {
        if (file.plugin == nullptr)
            return;

        file.plugin->unload();
        FreeLibrary(file.module);
        file.module = nullptr;
        file.plugin = nullptr;
    }

    Found &remember(const std::string &name)
    {
        return found.emplace_back(Found{plugin_folder / std::u8string(name.begin(), name.end()), name});
    }

    PluginFrame current_frame()
    {
        return PluginFrame{Globals::RTAPIData, Settings::ThemeName.c_str(), Settings::FontSizePercent, Settings::PopupSeconds,
                           Settings::HideNotificationsInCombat};
    }
}

void PluginHost::Load(const std::filesystem::path &folder, AddonAPI_t *nexus)
{
    api = nexus;
    plugin_folder = folder;
    /* the folder also has other addons, which are only loaded if the user added them */
    for (const auto &name : dll_names())
    {
        if (!is_own_plugin(name) && !Settings::AddedPlugins.contains(name))
            continue;

        auto &file = remember(name);
        if (!Settings::DisabledPlugins.contains(file.name))
            load(file);
    }
}

std::vector<std::string> PluginHost::OtherFiles()
{
    const auto addon = Globals::AddonPath.filename().u8string();
    auto names = dll_names();
    std::erase_if(names, [&addon](const std::string &name)
                  { return name == std::string(addon.begin(), addon.end()) || std::ranges::contains(found, name, &Found::name); });
    return names;
}

void PluginHost::Add(const std::string &name)
{
    Settings::AddedPlugins.insert(name);
    Settings::DisabledPlugins.erase(name);
    Settings::Save(Globals::SettingsPath);
    load(remember(name));
}

void PluginHost::Unload()
{
    for (auto &file : found)
        unload(file);
    found.clear();
}

std::vector<PluginHost::File> PluginHost::Files()
{
    std::vector<File> files;
    for (const auto &file : found)
        files.push_back(File{file.name, !Settings::DisabledPlugins.contains(file.name), file.plugin != nullptr});
    return files;
}

void PluginHost::SetEnabled(const std::string &name, const bool is_enabled)
{
    const auto file = std::ranges::find(found, name, &Found::name);
    if (file == found.end())
        return;

    if (!is_enabled)
        unload(*file);
    else if (file->plugin == nullptr)
        load(*file);

    if (is_enabled)
        Settings::DisabledPlugins.erase(name);
    else if (is_own_plugin(name))
        Settings::DisabledPlugins.insert(name);
    else
    {
        Settings::AddedPlugins.erase(name);
        found.erase(file);
    }
    Settings::Save(Globals::SettingsPath);
}

std::vector<const Plugin *> PluginHost::Plugins()
{
    std::vector<const Plugin *> plugins;
    for (const auto &file : found)
    {
        if (file.plugin != nullptr)
            plugins.push_back(file.plugin);
    }
    return plugins;
}

void PluginHost::Update(float &popup_offset_y)
{
    const auto frame = current_frame();
    for (const auto &file : found)
    {
        if (file.plugin != nullptr)
            file.plugin->update(frame, popup_offset_y);
    }
}

void PluginHost::RenderTab(const Plugin &plugin)
{
    plugin.render_tab(current_frame());
}
