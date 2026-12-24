#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "Wingman.h"

using json = nlohmann::json;

namespace
{
    const std::string BASE_URL = "https://gw2wingman.nevermindcreations.de";

    template <typename T>
    struct Request
    {
        std::optional<std::future<T>> future;
        T answer;
    };

    template <typename T>
    using Requests = std::map<std::string, Request<T>>; // by account

    Requests<Wingman::Bosses> boss_requests; // only one, without an account
    Requests<Wingman::LatestPatch> latest_patch_requests; // only one, without an account
    Requests<Wingman::PlayerKills> kill_requests;
    Requests<Wingman::PatchKills> patch_kill_requests;
    Requests<Wingman::PlayerRecords> patch_record_requests;
    Requests<Wingman::PlayerRecords> all_record_requests;
    Requests<Wingman::PlayerRanks> rank_requests;

    /* Runs in the background, as the records can be 1 MB. */
    template <typename T>
    T parse_answer(const std::string &response, void (*parse)(T &, const json &))
    {
        try
        {
            T answer;
            parse(answer, json::parse(response));
            return answer;
        }
        catch (const std::exception &)
        {
            T answer;
            answer.error = "Wingman could not be reached.";
            return answer;
        }
    }

    template <typename T>
    const T &get(Requests<T> &requests, const std::string &account, const std::string &path, void (*parse)(T &, const json &))
    {
        const auto [entry, is_new] = requests.try_emplace(account);
        auto &[future, answer] = entry->second;
        if (is_new)
        {
            const auto promise = std::make_shared<std::promise<T>>();
            future = promise->get_future();
            answer.is_loading = true;
            const auto url = BASE_URL + path;
            HTTPClient::GetRequestAsync(std::wstring(url.begin(), url.end()), [promise, parse](const std::string &response)
                                        { promise->set_value(parse_answer(response, parse)); });
        }
        else if (future.has_value() && future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            answer = future->get();
            future.reset();
        }
        return answer;
    }

    /* "-1" is the challenge mode and "--1" the legendary one of boss 1 */
    Wingman::BossKey parse_boss_key(const std::string &text)
    {
        const auto dashes = (std::min)(text.find_first_not_of('-'), text.size());
        return Wingman::BossKey{std::atoi(text.c_str() + dashes), static_cast<Wingman::Mode>((std::min)(dashes, size_t{2}))};
    }

    /* Empty if it is missing or null */
    std::string text_of(const json &object, const char *key)
    {
        const auto entry = object.find(key);
        return entry != object.end() && entry->is_string() ? entry->get<std::string>() : std::string{};
    }

    const Specialization *find_spec(const std::string &name)
    {
        const auto specs = Professions::Specializations();
        const auto spec = std::ranges::find(specs, name, &Specialization::name);
        return spec != specs.end() ? &*spec : nullptr;
    }

    void parse_bosses(Wingman::Bosses &bosses, const json &data)
    {
        for (const auto &[id, entry] : data.items())
        {
            Wingman::Boss boss;
            boss.name = text_of(entry, "displayName");
            if (boss.name.empty())
                boss.name = text_of(entry, "name");
            boss.type = text_of(entry, "type");
            boss.icon_url = BASE_URL + text_of(entry, "icon");
            boss.wing = entry.value("wing", boss.wing);
            boss.order = entry.value("sort", boss.order);
            bosses.by_id[std::atoi(id.c_str())] = std::move(boss);
        }
    }

    /* 0 if it is missing or null */
    double number_of(const json &object, const char *key)
    {
        const auto entry = object.find(key);
        return entry != object.end() && entry->is_number() ? entry->get<double>() : 0.0;
    }

    std::map<const Specialization *, int> parse_dps_by_spec(const json &statistics, const char *key)
    {
        std::map<const Specialization *, int> dps_by_spec;
        const auto entry = statistics.find(key);
        if (entry == statistics.end() || !entry->is_object())
            return dps_by_spec;
        for (const auto &[name, dps] : entry->items())
        {
            /* 0 if nobody has played it */
            if (const auto *spec = find_spec(name); spec != nullptr && dps.is_number() && dps.get<int>() > 0)
                dps_by_spec[spec] = dps.get<int>();
        }
        return dps_by_spec;
    }

    void parse_boss_dps(Wingman::LatestPatch &patch, const json &data)
    {
        const auto bosses = data.find("bosses");
        if (bosses == data.end() || !bosses->is_object())
            return;
        for (const auto &[boss, statistics] : bosses->items())
        {
            auto &dps = patch.dps_at[parse_boss_key(boss)];
            if (const auto medians = statistics.find("professions_med"); medians != statistics.end())
                dps.median = static_cast<int>(number_of(*medians, "*"));
            dps.top = parse_dps_by_spec(statistics, "professions_top");
            dps.top_boon = parse_dps_by_spec(statistics, "professions_support_top");
        }
    }

    void parse_latest_patch(Wingman::LatestPatch &patch, const json &data)
    {
        constexpr auto TOP_PLAYERS = size_t{10};

        patch.name = text_of(data, "era");
        parse_boss_dps(patch, data);

        /* "*" is the ranking over all specs. Its names have an underscore instead of the dot. */
        for (const auto &[name, score] : data.at("profession_leaderboard").at("raid").at("*").items())
        {
            auto account = name;
            if (const auto separator = account.rfind('_'); separator != std::string::npos)
                account[separator] = '.';
            patch.players.push_back(Wingman::RankedPlayer{account, score.get<int>()});
        }
        std::ranges::stable_sort(patch.players, std::greater{}, &Wingman::RankedPlayer::score);
        if (patch.players.size() > TOP_PLAYERS)
            patch.players.resize(TOP_PLAYERS);
    }

    Wingman::KillsByBoss parse_kills_by_boss(const json &data)
    {
        Wingman::KillsByBoss by_boss;
        for (const auto &[boss, kills] : data.items())
        {
            for (const auto &[name, count] : kills.items())
            {
                if (const auto *spec = find_spec(name); spec != nullptr && count.get<int>() > 0)
                    by_boss[parse_boss_key(boss)][spec] = count.get<int>();
            }
        }
        return by_boss;
    }

    void parse_kills(Wingman::PlayerKills &player, const json &data)
    {
        if (!data.contains("kp"))
        {
            player.error = "Wingman does not know this player. Check the name, it needs the four digits and the right capital letters.";
            return;
        }
        player.is_outdated = data.contains("warnings") && !data.at("warnings").empty();
        if (const auto groups = data.find("groups"); groups != data.end() && groups->is_array())
        {
            for (const auto &group : *groups)
            {
                if (group.is_string() && group != "Not Assigned")
                    player.groups.push_back(group.get<std::string>());
            }
        }
        player.by_boss = parse_kills_by_boss(data.at("kp"));
    }

    /* The accounts are the player and the other accounts of the same person, as Wingman counts their kills together. */
    void parse_latest_kills(Wingman::PatchKills &player, const json &data)
    {
        const auto logs = data.find("latestLogs");
        if (logs == data.end() || !logs->is_array())
            return;

        std::vector<std::string> accounts{text_of(data, "account")};
        if (const auto others = data.find("altAccounts"); others != data.end() && others->is_array())
        {
            for (const auto &account : *others)
            {
                if (account.is_string())
                    accounts.push_back(account.get<std::string>());
            }
        }

        const auto is_true = [](const json &log, const char *key)
        {
            const auto entry = log.find(key);
            return entry != log.end() && entry->is_boolean() && entry->get<bool>();
        };
        for (const auto &log : *logs)
        {
            const auto boss_id = log.find("triggerID");
            const auto members = log.find("players");
            if (!is_true(log, "success") || boss_id == log.end() || !boss_id->is_number() || members == log.end() || !members->is_array())
                continue;

            for (const auto &account : accounts)
            {
                const auto member = std::ranges::find_if(*members, [&account](const json &entry)
                                                         { return text_of(entry, "account") == account; });
                if (member == members->end())
                    continue;
                const auto *spec = find_spec(text_of(*member, "profession"));
                const auto dps = member->find("dps");
                if (spec != nullptr && dps != member->end() && dps->is_number())
                {
                    const auto boons = member->find("boonGeneration");
                    const auto given_boons = boons != member->end() ? (std::max)(number_of(*boons, "Quickness"), number_of(*boons, "Alacrity")) : 0.0;
                    const auto mode = is_true(log, "isLegendaryCM") ? Wingman::Mode::Legendary : (is_true(log, "isCM") ? Wingman::Mode::Challenge : Wingman::Mode::Normal);
                    player.latest.push_back(Wingman::Kill{Wingman::BossKey{boss_id->get<int>(), mode}, spec, dps->get<int>(), given_boons, text_of(log, "era")});
                }
                break;
            }
        }
    }

    void parse_patch_kills(Wingman::PatchKills &player, const json &data)
    {
        const auto patches = data.find("kpPerPatch");
        if (patches == data.end() || !patches->is_object())
        {
            player.error = "Wingman only knows the kills of all time.";
            return;
        }
        for (const auto &[patch, kills] : patches->items())
            player.by_patch[patch] = parse_kills_by_boss(kills);
        parse_latest_kills(player, data);
    }

    /* The answer has one entry per patch, "all" is the best of them. */
    std::string find_patch(const json &data, const char *key)
    {
        const auto patches = data.find(key);
        if (patches == data.end() || !patches->is_object() || patches->empty())
            return {};
        return patches->contains("all") ? "all" : patches->begin().key();
    }

    void parse_records(Wingman::PlayerRecords &player, const json &data)
    {
        if (const auto patch = find_patch(data, "topPerformances"); !patch.empty())
        {
            for (const auto &[boss, specs] : data.at("topPerformances").at(patch).items())
            {
                const auto best = specs.find("overall");
                if (best == specs.end())
                    continue;
                auto &record = player.by_boss[parse_boss_key(boss)];
                record.dps = best->value("topDPS", 0);
                record.spec = find_spec(text_of(*best, "profession"));
                record.character = text_of(*best, "name");
                record.dps_log = text_of(*best, "link");
            }
        }
        player.patch = find_patch(data, "topBossTimes");
        if (!player.patch.empty())
        {
            for (const auto &[boss, time] : data.at("topBossTimes").at(player.patch).items())
            {
                auto &record = player.by_boss[parse_boss_key(boss)];
                record.duration_ms = time.value("durationMS", 0);
                record.duration_log = text_of(time, "link");
            }
        }
    }

    void parse_ranks(Wingman::PlayerRanks &player, const json &data)
    {
        player.global = text_of(data, "globalRank");
        if (player.global.empty())
        {
            player.error = "Wingman has not ranked this player in the current patch yet.";
            return;
        }
        for (const auto &category : data.at("ranksByCategory").items())
            player.by_category[category.key()] = text_of(data.at("ranksByCategory"), category.key().c_str());
        for (const auto &[boss, ranks] : data.at("bestPerBoss").items())
            player.damage_by_boss[parse_boss_key(boss)] = text_of(ranks, "Damage");
    }
}

const Wingman::Bosses &Wingman::AllBosses()
{
    return get(boss_requests, "", "/api/bosses", parse_bosses);
}

const Wingman::LatestPatch &Wingman::CurrentPatch()
{
    return get(latest_patch_requests, "", "/api/eraCache?era=latest&includeLeaderboard=true", parse_latest_patch);
}

const Wingman::PlayerKills &Wingman::KillsOf(const std::string &account)
{
    return get(kill_requests, account, "/api/kp?account=" + HTTPClient::EncodeUrl(account), parse_kills);
}

const Wingman::PatchKills &Wingman::PatchKillsOf(const std::string &account)
{
    return get(patch_kill_requests, account, "/api/playerStats?account=" + HTTPClient::EncodeUrl(account), parse_patch_kills);
}

const Wingman::PlayerRecords &Wingman::RecordsOf(const std::string &account, const bool all_patches)
{
    return get(all_patches ? all_record_requests : patch_record_requests, account,
               "/api/getPlayerProfessionStats?account=" + HTTPClient::EncodeUrl(account) + (all_patches ? "&era=all" : "&era=latest"), parse_records);
}

const Wingman::PlayerRanks &Wingman::RanksOf(const std::string &account)
{
    /* only reads the stored ranks, /api/ratePerformanceOfPlayerForCurrentPatch would calculate them again */
    return get(rank_requests, account, "/api/playerRanks/current/" + HTTPClient::EncodeUrl(account), parse_ranks);
}

void Wingman::Forget(const std::string &account)
{
    kill_requests.erase(account);
    patch_kill_requests.erase(account);
    patch_record_requests.erase(account);
    all_record_requests.erase(account);
    rank_requests.erase(account);
    if (!AllBosses().error.empty())
        boss_requests.clear();
    if (!CurrentPatch().error.empty())
        latest_patch_requests.clear();
}

std::vector<Wingman::SpecKills> Wingman::SpecsAt(const PlayerKills &player, const std::vector<int> &boss_ids)
{
    std::map<const Specialization *, int> kills;
    for (const auto &[boss, specs] : player.by_boss)
    {
        if (!std::ranges::contains(boss_ids, boss.id))
            continue;
        for (const auto &[spec, count] : specs)
            kills[spec] += count;
    }

    std::vector<SpecKills> specs;
    for (const auto &[spec, count] : kills)
        specs.push_back(SpecKills{spec, count});
    std::ranges::stable_sort(specs, std::greater{}, &SpecKills::kills);
    return specs;
}

std::string Wingman::ProfileUrl(const std::string &account)
{
    return BASE_URL + "/profile/" + HTTPClient::EncodeUrl(account);
}

std::string Wingman::LogUrl(const std::string &log)
{
    return BASE_URL + "/log/" + HTTPClient::EncodeUrl(log);
}
