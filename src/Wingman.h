#pragma once

#include <compare>
#include <limits>
#include <map>
#include <string>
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
        std::string error;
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

    struct PatchKills : Answer
    {
        std::map<std::string, KillsByBoss> by_patch; // like "26-11"
    };

    struct BossRecord
    {
        int dps = 0;
        const Specialization *spec = nullptr;
        std::string character;
        std::string dps_log;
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
        std::string global;
        std::map<std::string, std::string> by_category;
        std::map<BossKey, std::map<std::string, std::string>> by_boss; // also by category
    };

    struct RankedPlayer
    {
        std::string account;
        int score = 0;
    };

    struct Leaderboard : Answer
    {
        std::map<std::string, std::vector<RankedPlayer>> by_type; // as in Boss, best first
    };

    /* All of them load the data on the first call. */
    const Bosses &AllBosses();
    /* The 100 best players of raids, strikes, and fractals in the current patch */
    const Leaderboard &TopPlayers();
    const PlayerKills &KillsOf(const std::string &account);
    /* Needs all data of the player, which are some MB. */
    const PatchKills &PatchKillsOf(const std::string &account);
    const PlayerRecords &RecordsOf(const std::string &account, bool all_patches);
    const PlayerRanks &RanksOf(const std::string &account);
    /* The next calls load everything of this player again. */
    void Forget(const std::string &account);

    /* Most played first, all difficulties together. For more than one boss they are added up. */
    std::vector<SpecKills> SpecsAt(const PlayerKills &player, const std::vector<int> &boss_ids);

    std::string ProfileUrl(const std::string &account);
    std::string LogUrl(const std::string &log);
}
