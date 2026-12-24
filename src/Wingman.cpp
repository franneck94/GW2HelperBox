#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "Wingman.h"

using json = nlohmann::json;

namespace
{
    struct Request
    {
        std::optional<std::future<std::string>> future;
        Wingman::PlayerKills kills;
    };
    std::map<std::string, Request> requests; // by account

    void store_kills(Wingman::PlayerKills &player, const std::string &response)
    {
        const auto data = json::parse(response);
        if (!data.contains("kp"))
        {
            player.error = "Wingman does not know this player. Check the name, it needs the four digits.";
            return;
        }
        for (const auto &[boss, kills] : data.at("kp").items())
        {
            /* "-1" is the challenge mode and "--1" the legendary one of boss 1 */
            const auto boss_id = std::atoi(boss.c_str() + boss.find_first_not_of('-'));
            for (const auto &spec : Professions::Specializations())
            {
                if (const auto count = kills.value(spec.name, 0); count > 0)
                    player.by_boss[boss_id][&spec] += count;
            }
        }
    }
}

const Wingman::PlayerKills &Wingman::KillsOf(const std::string &account)
{
    const auto [entry, is_new] = requests.try_emplace(account);
    auto &[future, kills] = entry->second;
    if (is_new)
    {
        const auto url = "https://gw2wingman.nevermindcreations.de/api/kp?account=" + HTTPClient::EncodeUrl(account);
        future = HTTPClient::GetRequestAsync(std::wstring(url.begin(), url.end()));
        kills.is_loading = true;
    }
    else if (future.has_value() && future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        kills.is_loading = false;
        try
        {
            store_kills(kills, future->get());
        }
        catch (const std::exception &)
        {
            kills.error = "Wingman could not be reached.";
        }
        future.reset();
    }
    return kills;
}

void Wingman::Forget(const std::string &account)
{
    requests.erase(account);
}

std::vector<Wingman::SpecKills> Wingman::SpecsAt(const PlayerKills &player, const std::vector<int> &boss_ids)
{
    std::map<const Specialization *, int> kills;
    for (const auto boss_id : boss_ids)
    {
        if (const auto entry = player.by_boss.find(boss_id); entry != player.by_boss.end())
        {
            for (const auto &[spec, count] : entry->second)
                kills[spec] += count;
        }
    }

    std::vector<SpecKills> specs;
    for (const auto &[spec, count] : kills)
        specs.push_back(SpecKills{spec, count});
    std::ranges::stable_sort(specs, std::greater{}, &SpecKills::kills);
    return specs;
}
