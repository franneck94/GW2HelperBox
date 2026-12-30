#include <chrono>
#include <future>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "KillProof.h"

using json = nlohmann::json;

namespace
{
    struct BossItems
    {
        std::vector<int> normal;
        std::vector<int> challenge; // empty if it is the same item
    };

    /* By the boss ids of Wingman. Some coffers were replaced by a new item, the old ones still count. */
    const std::map<int, BossItems> BOSS_ITEMS = {
        {15438, {{77705}, {}}},                          // Vale Guardian
        {15429, {{77751}, {}}},                          // Gorseval
        {15375, {{77728}, {}}},                          // Sabetha
        {16123, {{77706}, {}}},                          // Slothasor
        {16088, {{12251}, {}}},                          // Bandit Trio, bananas
        {16115, {{77679}, {}}},                          // Matthias Gabrel
        {16253, {{78873}, {}}},                          // Siege the Stronghold
        {16235, {{78902}, {}}},                          // Keep Construct
        {16246, {{78942}, {}}},                          // Xera
        {17194, {{80623}, {}}},                          // Cairn
        {17172, {{80269}, {}}},                          // Mursaat Overseer
        {17188, {{80087}, {}}},                          // Samarog
        {17154, {{80542}, {}}},                          // Deimos
        {19767, {{85993}, {}}},                          // Soulless Horror
        {19828, {{85785}, {}}},                          // River of Souls
        {19691, {{85800}, {}}},                          // Broken King, one item for all three statues
        {19536, {{85800}, {}}},                          // Eater of Souls
        {19651, {{85800}, {}}},                          // Eyes
        {19450, {{85633}, {}}},                          // Dhuum
        {43974, {{88543}, {}}},                          // Conjured Amalgamate
        {21105, {{88860}, {}}},                          // Twin Largos
        {20934, {{88645}, {}}},                          // Qadim
        {22006, {{91246}, {}}},                          // Cardinal Adina
        {21964, {{91270}, {}}},                          // Cardinal Sabir
        {22000, {{91175}, {}}},                          // Qadim the Peerless
        {26725, {{104047}, {104399, 107171}}},           // Greer
        {26774, {{103754}, {104246, 106934}}},           // Decima
        {26712, {{103996}, {104355, 106938}}},           // Ura
        {22521, {{93781}, {}}},                          // Boneskinner
        {24033, {{95638, 107067}, {106935}}},            // Captain Mai Trin
        {23957, {{95982, 106954}, {106999}}},            // Ankka
        {24485, {{107026}, {96419, 107028}}},            // Minister Li
        {24375, {{106956}, {95986, 106910}}},            // Harvest Temple
        {25413, {{106951}, {107132}}},                   // Old Lion's Court
        {25705, {{100068, 107087}, {101172, 106940}}},   // Dagda
        {25989, {{100858, 107114}, {101542, 107065}}},   // Cerus
        {27124, {{106994}, {107608}}},                   // Kela
        {28106, {{110231}, {110245}}},                   // Vloxx
    };

    struct Request
    {
        std::optional<std::future<std::string>> future;
        KillProof::Player player;
    };
    std::map<std::string, Request> requests; // by account

    KillProof::Player parse_player(const std::string &response)
    {
        KillProof::Player player;
        try
        {
            const auto data = json::parse(response);
            if (data.contains("error"))
            {
                player.error = "This player is not on KillProof.me.";
                return player;
            }
            for (const auto *key : {"tokens", "killproofs"})
            {
                const auto items = data.find(key);
                if (items == data.end() || !items->is_array())
                    continue;
                for (const auto &item : *items)
                {
                    /* only trust real numbers */
                    if (const auto amount = item.find("amount"); amount != item.end() && amount->is_number_integer())
                        player.items[item.at("id").get<int>()] = KillProof::Item{item.at("name").get<std::string>(), amount->get<int>()};
                }
            }
        }
        catch (const std::exception &)
        {
            player.items.clear();
            player.error = "KillProof.me could not be reached.";
        }
        return player;
    }
}

const KillProof::Player &KillProof::Of(const std::string &account)
{
    const auto [entry, is_new] = requests.try_emplace(account);
    auto &[future, player] = entry->second;
    if (is_new)
    {
        const auto url = "https://killproof.me/api/kp/" + HTTPClient::EncodeUrl(account) + "?lang=en";
        future = HTTPClient::GetRequestAsync(std::wstring(url.begin(), url.end()));
        player.is_loading = true;
    }
    else if (future.has_value() && future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        player = parse_player(future->get());
        future.reset();
    }
    return player;
}

void KillProof::Forget(const std::string &account)
{
    requests.erase(account);
}

std::vector<KillProof::Item> KillProof::ItemsAt(const Player &player, const Wingman::BossKey &boss)
{
    const auto boss_items = BOSS_ITEMS.find(boss.id);
    if (boss_items == BOSS_ITEMS.end())
        return {};

    const auto &[normal, challenge] = boss_items->second;
    std::vector<Item> items;
    for (const auto id : boss.mode == Wingman::Mode::Normal || challenge.empty() ? normal : challenge)
    {
        if (const auto item = player.items.find(id); item != player.items.end())
            items.push_back(item->second);
    }
    return items;
}
