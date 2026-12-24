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

    enum class ModeFilter
    {
        All,
        Normal,
        Challenge // with the legendary ones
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

    struct PlayerKills : Answer
    {
        bool is_outdated = false;
        std::vector<std::string> groups;
        std::map<BossKey, std::map<const Specialization *, int>> by_boss;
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
        std::map<BossKey, BossRecord> by_boss;
    };

    /* From F to SSS, for the current patch */
    struct PlayerRanks : Answer
    {
        std::string global;
        std::map<std::string, std::string> by_category;
        std::map<BossKey, std::string> damage_by_boss;
    };

    /* All of them load the data on the first call. */
    const Bosses &AllBosses();
    const PlayerKills &KillsOf(const std::string &account);
    const PlayerRecords &RecordsOf(const std::string &account, bool all_patches);
    const PlayerRanks &RanksOf(const std::string &account);
    /* The next calls load everything of this player again. */
    void Forget(const std::string &account);

    /* Most played first. For more than one boss they are added up. */
    std::vector<SpecKills> SpecsAt(const PlayerKills &player, const std::vector<int> &boss_ids, ModeFilter filter = ModeFilter::All);

    std::string ProfileUrl(const std::string &account);
    std::string LogUrl(const std::string &log);
}
