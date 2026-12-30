#pragma once

#include <chrono>
#include <compare>
#include <ctime>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "Professions.h"

/* Public player statistics from https://gw2wingman.nevermindcreations.de */
namespace Wingman
{
    enum class Mode
    {
        Normal,
        Challenge,
        Legendary
    };

    struct BossKey
    {
        int id = 0;
        Mode mode = Mode::Normal;

        auto operator<=>(const BossKey &) const = default;
    };

    struct Answer
    {
        bool is_loading = false;
        bool is_updating = false; // this answer is still the old one
        std::string error;
        std::chrono::steady_clock::time_point loaded_at;
    };

    struct Boss
    {
        std::string name;
        std::string type; // "raid", "strike", "fractal" or "golem"
        std::string icon_url;
        std::string banner_url; // a wide picture of the place, can be empty
        int wing = 0;           // only for raids
        int fractal = 0;        // only for fractals, 1 is Nightmare
        int order = (std::numeric_limits<int>::max)();
    };

    struct Bosses : Answer
    {
        std::map<int, Boss> by_id;
    };

    struct SpecKills
    {
        const Specialization *spec;
        int kills;
    };

    using KillsByBoss = std::map<BossKey, std::map<const Specialization *, int>>;

    struct PlayerKills : Answer
    {
        bool is_outdated = false;
        std::vector<std::string> groups;
        KillsByBoss by_boss;
    };

    struct PlayerLog
    {
        std::string id;
        BossKey boss;
        std::string patch; // like "26-11"
        bool is_kill = false;
        int boss_health = 0; // in percent
        int duration_ms = 0;
        std::time_t end = 0;
        const Specialization *spec = nullptr;
        std::string character;
        int dps = 0;
        int boon_dps = 0; // the DPS times the share of quickness or alacrity, only for players who give one of them
        bool is_personal_best = false;
    };

    struct BestTime
    {
        int duration_ms = 0;
        std::string log;
    };

    struct PlayerStats : Answer
    {
        std::map<std::string, std::map<BossKey, std::map<const Specialization *, BestTime>>> times; // by patch, "all" too
        std::map<std::string, KillsByBoss> by_patch;                                                // like "26-11"
        std::vector<PlayerLog> logs;                                                                // up to 250, latest first
    };

    struct SpecRecord
    {
        int dps = 0;
        std::string character;
        std::string log;
    };

    struct BossRecord
    {
        std::map<const Specialization *, SpecRecord> by_spec;
        std::map<const Specialization *, SpecRecord> by_boon_spec;
        int dps = 0;
        const Specialization *spec = nullptr;
        std::string character;
        std::string dps_log;
        /* the best log with quickness or alacrity */
        int boon_dps = 0;
        const Specialization *boon_spec = nullptr;
        std::string boon_character;
        std::string boon_log;
        int duration_ms = 0;
        std::string duration_log;
    };

    struct PlayerRecords : Answer
    {
        std::string patch; // "all" for all of them, empty if there are no kills
        std::map<BossKey, BossRecord> by_boss;
    };

    /* From F to SSS, for the current patch */
    struct PlayerRanks : Answer
    {
        bool is_unranked = false; // Wingman has not calculated them yet, this is an error, too
        std::string global;
        std::map<std::string, std::string> by_category;
        std::map<BossKey, std::map<std::string, std::string>> by_boss; // also by category
    };

    struct RankedPlayer
    {
        std::string account;
        int score = 0;
    };

    struct TopLog
    {
        int dps = 0;
        const Specialization *spec = nullptr;
        std::string account;
        std::string log; // can be empty
    };

    struct BossTops
    {
        TopLog overall;
        std::map<const Specialization *, TopLog> by_spec;
        std::map<const Specialization *, TopLog> by_boon_spec; // with the boon DPS as in PlayerLog
        int duration_ms = 0;
    };

    struct Patch : Answer
    {
        std::string id;                                           // like "26-11"
        std::map<std::string, std::vector<RankedPlayer>> by_type; // as in Boss, the 100 best players first, only for the current patch
        std::map<BossKey, BossTops> tops;
    };

    /* In the Top 100 of this type, 0 if the player is not among them or if they are not loaded */
    int PlaceOf(const Patch &patch, std::string_view type, const std::string &account);

    /* All of them load the data on the first call. */
    const Bosses &AllBosses();
    const Patch &CurrentPatch();
    /* Loads it again and keeps the old one until then. */
    void UpdateCurrentPatch();
    const Patch &PatchOf(const std::string &id);
    const PlayerKills &KillsOf(const std::string &account);
    /* Needs all data of the player, which are some MB. */
    const PlayerStats &StatsOf(const std::string &account);
    /* Loads them again and keeps the old ones until then. */
    void UpdateStats(const std::string &account);
    /* Loads the kills, or loads them again and keeps the old ones until then. */
    void RefreshKills(const std::string &account);
    const PlayerRecords &RecordsOf(const std::string &account, bool all_patches);
    const PlayerRanks &RanksOf(const std::string &account);
    /* The next calls load everything of this player again. */
    void Forget(const std::string &account);

    /* Most played first, all difficulties together. For more than one boss they are added up. */
    std::vector<SpecKills> SpecsAt(const PlayerKills &player, const std::vector<int> &boss_ids);

    std::string ProfileUrl(const std::string &account);
    std::string LogUrl(const std::string &log);
}
