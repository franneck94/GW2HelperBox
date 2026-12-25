#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <optional>
#include <string>

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "Icons.h"
#include "Shared.h"

using json = nlohmann::json;

namespace
{
    struct IconState
    {
        std::optional<std::future<std::string>> item_info_future; // only for items, it contains the URL of the image
        std::optional<std::future<std::string>> image_future;
        bool has_image = false; // the texture for it is created some frames later
    };

    std::map<std::string, IconState> states;                      // by name, exists as soon as the icon was requested
    std::map<std::string, std::future<std::string>> file_futures; // the same for icons without a texture

    bool is_ready(const std::optional<std::future<std::string>> &future)
    {
        return future.has_value() && future->wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    std::future<std::string> request(const std::string &url)
    {
        return HTTPClient::GetRequestAsync(std::wstring(url.begin(), url.end()));
    }

    /* The response can also be an error page. */
    bool is_image(const std::string &data)
    {
        return data.starts_with("\x89PNG") || data.starts_with("\xFF\xD8\xFF");
    }

    std::string identifier_of(const std::string &name)
    {
        return "GW2HB_ICON_" + name;
    }

    /* Returns false if there is no image in the response. */
    bool store_image(const std::string &name, const std::string &identifier, const std::string &image)
    {
        if (!is_image(image))
            return false;

        Icons::Save(name, image); /* caching is best-effort, the texture is loaded from memory */
        Globals::APIDefs->Textures_LoadFromMemory(identifier.c_str(), (void *)image.data(), image.size(), nullptr);
        return true;
    }

    Texture_t *get_texture(const std::string &name, const std::string &url, const bool is_item_url)
    {
        const auto identifier = identifier_of(name);
        const auto cache_path = Icons::Path(name);
        const auto [entry, is_new] = states.try_emplace(name);
        auto &state = entry->second;

        if (is_new)
        {
            /* reuse the icon already downloaded on a previous session instead of hitting the network again */
            if (std::filesystem::exists(cache_path))
            {
                Globals::APIDefs->Textures_LoadFromFile(identifier.c_str(), cache_path.string().c_str(), nullptr);
                state.has_image = true;
            }
            else if (!url.empty())
                (is_item_url ? state.item_info_future : state.image_future) = request(url);
        }
        else if (is_ready(state.item_info_future))
        {
            try
            {
                const auto icon_url = json::parse(state.item_info_future->get()).value("icon", std::string{});
                if (!icon_url.empty())
                    state.image_future = request(icon_url);
            }
            catch (const std::exception &)
            {
                /* no icon available for this item */
            }
            state.item_info_future.reset();
        }
        else if (is_ready(state.image_future))
        {
            state.has_image = store_image(name, identifier, state.image_future->get());
            state.image_future.reset();
        }
        return Globals::APIDefs->Textures_Get(identifier.c_str());
    }
}

Texture_t *Icons::FromItem(const int item_id)
{
    const auto id = std::to_string(item_id);
    return get_texture(id, "https://api.guildwars2.com/v2/items/" + id, true);
}

Texture_t *Icons::FromUrl(const std::string &name, const std::string &url)
{
    return get_texture(name, url, false);
}

std::filesystem::path Icons::Path(const std::string &name)
{
    return Globals::AddonPath / "item_icons" / (name + ".png");
}

bool Icons::IsLoading(const std::string &name)
{
    const auto entry = states.find(name);
    if (entry == states.end())
        return false;

    const auto &state = entry->second;
    const auto creates_texture = state.has_image && Globals::APIDefs->Textures_Get(identifier_of(name).c_str()) == nullptr;
    return state.item_info_future.has_value() || state.image_future.has_value() || creates_texture;
}

bool Icons::Load(const std::string &name, const std::string &url, std::filesystem::path &path)
{
    const auto [entry, is_new] = file_futures.try_emplace(name);
    auto &future = entry->second;
    path = Path(name);
    if (is_new && !std::filesystem::exists(path))
        future = request(url);
    if (!future.valid())
        return true;
    if (future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;

    if (const auto image = future.get(); is_image(image))
        Save(name, image);
    return true;
}

void Icons::Save(const std::string &name, const std::string &image)
{
    const auto path = Path(name);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary);
    file.write(image.data(), static_cast<std::streamsize>(image.size()));
}
