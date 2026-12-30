#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <ranges>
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
    using Requests = std::map<std::string, Request<T>>; // by account or patch

    Requests<Wingman::Bosses> boss_requests; // only one, without an account
    Requests<Wingman::Patch> patch_requests;
    Requests<Wingman::PlayerKills> kill_requests;
    Requests<Wingman::PlayerStats> stats_requests;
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
    void start(Request<T> &request, const std::string &path, void (*parse)(T &, const json &))
    {
        const auto promise = std::make_shared<std::promise<T>>();
        request.future = promise->get_future();
        const auto url = BASE_URL + path;
        HTTPClient::GetRequestAsync(std::wstring(url.begin(), url.end()), [promise, parse](const std::string &response)
                                    { promise->set_value(parse_answer(response, parse)); });
    }

    template <typename T>
    const T &get(Requests<T> &requests, const std::string &key, const std::string &path, void (*parse)(T &, const json &))
    {
        const auto [entry, is_new] = requests.try_emplace(key);
        auto &[future, answer] = entry->second;
        if (is_new)
        {
            answer.is_loading = true;
            start(entry->second, path, parse);
        }
        else if (future.has_value() && future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            /* a failed update does not replace a good answer */
            auto new_answer = future->get();
            if (new_answer.error.empty() || !answer.is_updating || !answer.error.empty())
                answer = std::move(new_answer);
            answer.is_updating = false;
            answer.loaded_at = std::chrono::steady_clock::now();
            future.reset();
        }
        return answer;
    }

    /* Keeps the old answer until the new one is there. */
    template <typename T>
    void update(Requests<T> &requests, const std::string &key, const std::string &path, void (*parse)(T &, const json &))
    {
        const auto entry = requests.find(key);
        if (entry == requests.end() || entry->second.future.has_value())
            return;
        entry->second.answer.is_updating = true;
        start(entry->second, path, parse);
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

    /* 0 if it is missing or null */
    double decimal_of(const json &object, const char *key)
    {
        const auto entry = object.find(key);
        return entry != object.end() && entry->is_number() ? entry->get<double>() : 0.0;
    }

    int number_of(const json &object, const char *key)
    {
        return static_cast<int>(decimal_of(object, key));
    }

    bool is_true(const json &object, const char *key)
    {
        const auto entry = object.find(key);
        return entry != object.end() && entry->is_boolean() && entry->get<bool>();
    }

    /* An empty object if it is missing or something else */
    const json &object_of(const json &object, const std::string &key)
    {
        static const auto empty = json::object();
        const auto entry = object.find(key);
        return entry != object.end() && entry->is_object() ? *entry : empty;
    }

    /* Some names have an underscore instead of the dot. */
    std::string account_of(std::string name)
    {
        if (const auto separator = name.rfind('_'); separator != std::string::npos)
            name[separator] = '.';
        return name;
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
            const auto banner = text_of(entry, "bg").empty() ? text_of(entry, "bgCM") : text_of(entry, "bg");
            boss.banner_url = banner.empty() ? "" : BASE_URL + banner;
            boss.wing = entry.value("wing", boss.wing);
            boss.fractal = entry.value("fracType", boss.fractal);
            boss.order = entry.value("sort", boss.order);
            bosses.by_id[std::atoi(id.c_str())] = std::move(boss);
        }
    }

    /* "*" stands for all specs together */
    constexpr auto ALL_SPECS = "*";

    Wingman::TopLog parse_top_log(const json &boss, const std::string &key, const std::string &spec)
    {
        const auto &names = object_of(boss, key + "_names");
        return Wingman::TopLog{number_of(object_of(boss, key), spec.c_str()),
                               find_spec(spec == ALL_SPECS ? text_of(names, "*_prof") : spec),
                               account_of(text_of(names, spec.c_str())),
                               text_of(object_of(boss, key + "_links"), spec.c_str())};
    }

    std::map<const Specialization *, Wingman::TopLog> parse_top_logs(const json &boss, const std::string &key)
    {
        std::map<const Specialization *, Wingman::TopLog> by_spec;
        for (const auto &entry : object_of(boss, key).items())
        {
            if (const auto *spec = find_spec(entry.key()); spec != nullptr)
                by_spec[spec] = parse_top_log(boss, key, entry.key());
        }
        return by_spec;
    }

    void parse_patch(Wingman::Patch &patch, const json &data)
    {
        patch.id = text_of(data, "era");
        for (const auto &[id, boss] : data.at("bosses").items())
        {
            auto &tops = patch.tops[parse_boss_key(id)];
            tops.overall = parse_top_log(boss, "professions_top", ALL_SPECS);
            tops.by_spec = parse_top_logs(boss, "professions_top");
            tops.by_boon_spec = parse_top_logs(boss, "professions_support_top");
            tops.duration_ms = number_of(boss, "duration_top");
        }
        for (const auto *type : {"raid", "strike", "fractal", "support", "supportS", "supportF"}) // "support..." is boon DPS
        {
            auto &players = patch.by_type[type];
            for (const auto &[name, score] : object_of(object_of(object_of(data, "profession_leaderboard"), type), ALL_SPECS).items())
                players.push_back(Wingman::RankedPlayer{account_of(name), score.get<int>()});
            std::ranges::stable_sort(players, std::greater{}, &Wingman::RankedPlayer::score);
        }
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

    /* Like "2026-12-25 23:10:32 +01:00" */
    std::time_t parse_time(const std::string &text)
    {
        auto stream = std::istringstream(text);
        std::chrono::sys_seconds time;
        return stream >> std::chrono::parse("%F %T %Ez", time) ? std::chrono::system_clock::to_time_t(time) : std::time_t{0};
    }

    /* Wingman counts the DPS of these players by the uptime of the boon in their subgroup.
       It is not part of this data, so the one of the whole squad has to be good enough. */
    int boon_dps_of(const json &log, const json &player)
    {
        constexpr auto MIN_SHARE = 30.0;
        const auto &generation = object_of(player, "boonGeneration");
        const auto quickness = decimal_of(generation, "Quickness");
        const auto alacrity = decimal_of(generation, "Alacrity");
        auto share = (std::max)(quickness, alacrity);
        if (share < MIN_SHARE)
            return 0;
        if (share > 50.0)
            share = (std::max)(share, decimal_of(object_of(log, "boonUptimes"), alacrity > quickness ? "30328" : "1187"));
        return static_cast<int>(number_of(player, "dps") * (std::min)(share, 100.0) / 100.0);
    }

    /* Several players can upload the same fight. */
    bool is_same_fight(const Wingman::PlayerLog &lhs, const Wingman::PlayerLog &rhs)
    {
        return lhs.boss == rhs.boss && lhs.is_kill == rhs.is_kill && std::abs(lhs.end - rhs.end) < 30 && std::abs(lhs.duration_ms - rhs.duration_ms) < 1000;
    }

    void parse_logs(std::vector<Wingman::PlayerLog> &logs, const json &data)
    {
        const auto entries = data.find("latestLogs");
        if (entries == data.end() || !entries->is_array())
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

        for (const auto &entry : *entries)
        {
            const auto &players = entry.at("players");
            const auto player = std::ranges::find_if(players, [&accounts](const json &member)
                                                     { return std::ranges::contains(accounts, text_of(member, "account")); });
            if (player == players.end())
                continue;

            Wingman::PlayerLog log;
            log.id = text_of(entry, "html");
            log.boss.id = number_of(entry, "triggerID");
            log.boss.mode = is_true(entry, "isLegendaryCM") ? Wingman::Mode::Legendary : (is_true(entry, "isCM") ? Wingman::Mode::Challenge : Wingman::Mode::Normal);
            log.patch = text_of(entry, "era");
            log.is_kill = is_true(entry, "success");
            log.boss_health = number_of(entry, "leftoverHP");
            log.duration_ms = number_of(entry, "durationMS");
            log.end = parse_time(text_of(entry, "timeEnd"));
            const auto spec = text_of(*player, "profession");
            log.spec = find_spec(spec);
            log.character = text_of(*player, "name");
            log.dps = number_of(*player, "dps");
            log.boon_dps = boon_dps_of(entry, *player);
            if (log.is_kill && log.dps > 0)
            {
                const auto boss = std::string(static_cast<size_t>(log.boss.mode), '-') + std::to_string(log.boss.id);
                const auto &best = object_of(object_of(object_of(object_of(data, "topPerformances"), log.patch), boss), spec);
                log.is_personal_best = log.dps >= number_of(best, "topDPS");
            }
            if (std::ranges::none_of(logs, [&log](const Wingman::PlayerLog &other)
                                     { return is_same_fight(log, other); }))
                logs.push_back(std::move(log));
        }
        std::ranges::stable_sort(logs, std::greater{}, &Wingman::PlayerLog::end);
    }

    void parse_stats(Wingman::PlayerStats &player, const json &data)
    {
        parse_logs(player.logs, data);
        for (const auto &[patch, bosses] : object_of(data, "topBossTimesPerProfession").items())
        {
            for (const auto &[boss, specs] : bosses.items())
            {
                for (const auto &[name, time] : specs.items())
                {
                    if (const auto *spec = find_spec(name); spec != nullptr)
                        player.times[patch][parse_boss_key(boss)][spec] = Wingman::BestTime{time.value("durationMS", 0), text_of(time, "link")};
                }
            }
        }
        const auto patches = data.find("kpPerPatch");
        if (patches == data.end() || !patches->is_object())
        {
            player.error = "Wingman only knows the kills of all time.";
            return;
        }
        for (const auto &[patch, kills] : patches->items())
            player.by_patch[patch] = parse_kills_by_boss(kills);
    }

    /* The answer has one entry per patch, "all" is the best of them. */
    std::string find_patch(const json &data, const char *key)
    {
        const auto patches = data.find(key);
        if (patches == data.end() || !patches->is_object() || patches->empty())
            return {};
        return patches->contains("all") ? "all" : patches->begin().key();
    }

    void parse_spec_records(std::map<const Specialization *, Wingman::SpecRecord> &records, const json &specs)
    {
        for (const auto &[name, best] : specs.items())
        {
            if (const auto *spec = find_spec(name); spec != nullptr) // not "overall"
                records[spec] = Wingman::SpecRecord{best.value("topDPS", 0), text_of(best, "name"), text_of(best, "link")};
        }
    }

    void parse_records(Wingman::PlayerRecords &player, const json &data)
    {
        if (const auto patch = find_patch(data, "topPerformances"); !patch.empty())
        {
            for (const auto &[boss, specs] : data.at("topPerformances").at(patch).items())
            {
                parse_spec_records(player.by_boss[parse_boss_key(boss)].by_spec, specs);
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
        if (const auto patch = find_patch(data, "topPerformancesSupport"); !patch.empty())
        {
            for (const auto &[boss, specs] : data.at("topPerformancesSupport").at(patch).items())
            {
                parse_spec_records(player.by_boss[parse_boss_key(boss)].by_boon_spec, specs);
                const auto best = specs.find("overall");
                if (best == specs.end())
                    continue;
                auto &record = player.by_boss[parse_boss_key(boss)];
                record.boon_dps = best->value("topDPS", 0);
                record.boon_spec = find_spec(text_of(*best, "profession"));
                record.boon_character = text_of(*best, "name");
                record.boon_log = text_of(*best, "link");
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
            player.is_unranked = true;
            player.error = "Wingman has not ranked this player in the current patch yet.";
            return;
        }
        for (const auto &category : data.at("ranksByCategory").items())
            player.by_category[category.key()] = text_of(data.at("ranksByCategory"), category.key().c_str());
        for (const auto &[boss, ranks] : data.at("bestPerBoss").items())
        {
            for (const auto &category : ranks.items())
                player.by_boss[parse_boss_key(boss)][category.key()] = text_of(ranks, category.key().c_str());
        }
    }

    const std::string CURRENT_PATCH_PATH = "/api/eraCache?era=latest&includeLeaderboard=true";

    std::string stats_path(const std::string &account)
    {
        return "/api/playerStats?account=" + HTTPClient::EncodeUrl(account);
    }
}

const Wingman::Bosses &Wingman::AllBosses()
{
    return get(boss_requests, "", "/api/bosses", parse_bosses);
}

const Wingman::Patch &Wingman::CurrentPatch()
{
    return get(patch_requests, "", CURRENT_PATCH_PATH, parse_patch);
}

void Wingman::UpdateCurrentPatch()
{
    update(patch_requests, "", CURRENT_PATCH_PATH, parse_patch);
}

const Wingman::Patch &Wingman::PatchOf(const std::string &id)
{
    const auto &current = CurrentPatch();
    if (current.is_loading || !current.error.empty() || current.id == id)
        return current;
    return get(patch_requests, id, "/api/eraCache?era=" + HTTPClient::EncodeUrl(id), parse_patch);
}

const Wingman::PlayerKills &Wingman::KillsOf(const std::string &account)
{
    return get(kill_requests, account, "/api/kp?account=" + HTTPClient::EncodeUrl(account), parse_kills);
}

const Wingman::PlayerStats &Wingman::StatsOf(const std::string &account)
{
    return get(stats_requests, account, stats_path(account), parse_stats);
}

void Wingman::RefreshKills(const std::string &account)
{
    if (kill_requests.contains(account))
        update(kill_requests, account, "/api/kp?account=" + HTTPClient::EncodeUrl(account), parse_kills);
    else
        KillsOf(account);
}

void Wingman::UpdateStats(const std::string &account)
{
    update(stats_requests, account, stats_path(account), parse_stats);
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
    stats_requests.erase(account);
    patch_record_requests.erase(account);
    all_record_requests.erase(account);
    rank_requests.erase(account);
    if (!AllBosses().error.empty())
        boss_requests.clear();
    std::erase_if(patch_requests, [](const auto &request)
                  { return !request.second.answer.error.empty(); });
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

int Wingman::PlaceOf(const Patch &patch, const std::string_view type, const std::string &account)
{
    constexpr auto TOP_SIZE = 100;
    const auto players = patch.by_type.find(std::string{type});
    if (players == patch.by_type.end())
        return 0;
    auto place = 0;
    for (const auto &player : players->second | std::views::take(TOP_SIZE))
    {
        ++place;
        if (player.account == account)
            return place;
    }
    return 0;
}

std::string Wingman::ProfileUrl(const std::string &account)
{
    return BASE_URL + "/profile/" + HTTPClient::EncodeUrl(account);
}

std::string Wingman::LogUrl(const std::string &log)
{
    return BASE_URL + "/log/" + HTTPClient::EncodeUrl(log);
}
