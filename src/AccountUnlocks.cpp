#include <algorithm>
#include <array>
#include <chrono>
#include <future>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "nlohmann/json.hpp"

#include "Theme.h"

#include "AccountUnlocks.h"

namespace
{
    /* from /v2/mounts/types of the GW2 API */
    constexpr auto MOUNTS = std::array<std::pair<const char *, const char *>, 9>{{
        {"raptor", "Raptor"},
        {"springer", "Springer"},
        {"skimmer", "Skimmer"},
        {"jackal", "Jackal"},
        {"griffon", "Griffon"},
        {"roller_beetle", "Roller Beetle"},
        {"warclaw", "Warclaw"},
        {"skyscale", "Skyscale"},
        {"turtle", "Siege Turtle"},
    }};

    struct Account
    {
        std::optional<std::future<std::string>> future;
        std::set<std::string> unlocked;
        std::string error;
        std::optional<std::future<std::string>> level_future;
        std::optional<int> fractal_level; // empty without the permission "progression"
    };
    std::map<std::string, Account> accounts; // by API key

    void request(Account &account, const std::string &api_key)
    {
        account.error.clear();
        account.future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/mounts/types?access_token=" +
                                                     std::wstring(api_key.begin(), api_key.end()));
    }

    void request_level(Account &account, const std::string &api_key)
    {
        account.level_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account?access_token=" +
                                                           std::wstring(api_key.begin(), api_key.end()));
    }

    void receive_level(Account &account)
    {
        if (!account.level_future.has_value() || account.level_future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        const auto response = nlohmann::json::parse(account.level_future->get(), nullptr, false);
        account.level_future.reset();
        account.fractal_level.reset();
        if (response.is_object() && response.contains("fractal_level") && response["fractal_level"].is_number_integer())
            account.fractal_level = response["fractal_level"].get<int>();
    }

    void render_level(const Account &account)
    {
        ImGui::TextColored(Theme::AccentColor(), "Fractal Level");
        ImGui::SameLine();
        if (account.level_future.has_value())
            ImGui::TextDisabled("Loading...");
        else if (account.fractal_level.has_value())
            ImGui::Text("%d", *account.fractal_level);
        else
            ImGui::TextDisabled("Not available, the API key needs the permission \"progression\".");
    }

    void receive(Account &account)
    {
        if (!account.future.has_value() || account.future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        const auto response = nlohmann::json::parse(account.future->get(), nullptr, false);
        account.future.reset();
        if (response.is_array() && std::ranges::all_of(response, [](const nlohmann::json &entry)
                                                       { return entry.is_string(); }))
            account.unlocked = response.get<std::set<std::string>>();
        else if (response.is_object() && response.contains("text") && response["text"].is_string())
            account.error = response["text"].get<std::string>();
        else
            account.error = "The mounts could not be loaded.";
    }
}

void AccountUnlocks::Render(const std::string &api_key)
{
    if (api_key.empty())
        return;
    const auto [entry, is_new] = accounts.try_emplace(api_key);
    auto &account = entry->second;
    if (is_new)
    {
        request(account, api_key);
        request_level(account, api_key);
    }
    receive(account);
    receive_level(account);
    render_level(account);

    ImGui::TextColored(Theme::AccentColor(), "Mounts");
    ImGui::SameLine();
    if (account.future.has_value())
    {
        ImGui::TextDisabled("Loading...");
        ImGui::Separator();
        return;
    }
    if (!account.error.empty())
    {
        ImGui::TextColored(Theme::WARNING_TEXT_COLOR, "%s", account.error.c_str());
        ImGui::SameLine();
        if (Theme::SmallButton("Retry##Mounts"))
            request(account, api_key);
        ImGui::Separator();
        return;
    }
    ImGui::TextDisabled("%zu of %zu unlocked", std::ranges::count_if(MOUNTS, [&account](const auto &mount)
                                                                     { return account.unlocked.contains(mount.first); }),
                        MOUNTS.size());
    ImGui::SameLine();
    if (Theme::SmallButton("Refresh##Mounts"))
    {
        request(account, api_key);
        request_level(account, api_key);
    }
    ImGui::Separator();

    const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const auto spacing = Theme::Scaled(16.0f);
    for (auto index = size_t{0}; index < MOUNTS.size(); ++index)
    {
        const auto &[id, name] = MOUNTS[index];
        if (index > 0 && ImGui::GetItemRectMax().x + spacing + ImGui::CalcTextSize(name).x <= line_end)
            ImGui::SameLine(0.0f, spacing);
        if (account.unlocked.contains(id))
            ImGui::TextUnformatted(name);
        else
        {
            ImGui::TextDisabled("%s", name);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Not unlocked");
        }
    }
}
