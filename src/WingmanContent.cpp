#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <numeric>
#include <ranges>

#include "RaidWings.h"
#include "WingmanContent.h"

namespace
{
    /* Best first */
    constexpr auto RANKS = std::array<std::string_view, 12>{"SSS", "SS", "S", "A+", "A", "B+", "B", "C+", "C", "D", "E", "F"};

    /* Strikes have no wings, so they are grouped by expansion. */
    struct StrikeGroup
    {
        const char *name;
        const char *tag;
        ImVec4 color;
        std::vector<int> boss_ids;
    };
    const auto STRIKE_GROUPS = std::array{
        StrikeGroup{"The Icebrood Saga", "IBS", ImVec4(0.50f, 0.76f, 0.95f, 1.0f), {22154, 22343, 22492, 22521, 22711}},
        StrikeGroup{"End of Dragons", "EoD", ImVec4(0.36f, 0.78f, 0.66f, 1.0f), {24033, 23957, 24485, 24375}},
        StrikeGroup{"Secrets of the Obscure", "SotO", ImVec4(0.88f, 0.76f, 0.42f, 1.0f), {25705, 25989}},
        StrikeGroup{"Visions of Eternity", "VoE", ImVec4(0.90f, 0.54f, 0.44f, 1.0f), {27124, 28106}},
        StrikeGroup{"Core Game", "Core", ImVec4(0.76f, 0.79f, 0.84f, 1.0f), {25413, 21333}},
    };

    struct FractalGroup
    {
        const char *name;
        const char *tag;
        ImVec4 color;
    };
    /* The first one is fractal 1 of Wingman. */
    const auto FRACTAL_GROUPS = std::array{
        FractalGroup{"Nightmare", "Nightmare", ImVec4(0.74f, 0.80f, 0.36f, 1.0f)},
        FractalGroup{"Shattered Observatory", "Shattered", ImVec4(0.62f, 0.56f, 0.95f, 1.0f)},
        FractalGroup{"Sunqua Peak", "Sunqua", ImVec4(0.94f, 0.56f, 0.62f, 1.0f)},
        FractalGroup{"Silent Surf", "Surf", ImVec4(0.34f, 0.80f, 0.72f, 1.0f)},
        FractalGroup{"Lonely Tower", "Tower", ImVec4(0.80f, 0.55f, 0.86f, 1.0f)},
        FractalGroup{"Kinfall", "Kinfall", ImVec4(0.42f, 0.72f, 0.98f, 1.0f)},
    };
    constexpr auto FULL_AI = 232543; // both phases in one log, they are bosses of their own too

    const std::map<int, const char *> ART_NAMES = {
        {15438, "Vale Guardian"},
        {15415, "Spirit Woods"},
        {15429, "Gorseval"},
        {15375, "Sabetha"},
        {16123, "Slothasor"},
        {16088, "Bandit Trio"},
        {16115, "Matthias"},
        {16253, "Escort"},
        {16235, "Keep Construct"},
        {16247, "Twisted Castle"},
        {16246, "Xera"},
        {17194, "Cairn"},
        {17172, "Mursaat Overseer"},
        {17188, "Samarog"},
        {17154, "Deimos"},
        {19767, "Soulless Horror"},
        {19828, "River of Souls"},
        {19691, "Statues of Grenth"},
        {19536, "Statues of Grenth"},
        {19651, "Statues of Grenth"},
        {19450, "Dhuum"},
        {43974, "Conjured Amalgamate"},
        {21105, "Twin Largos"},
        {20934, "Qadim"},
        {22006, "Cardinal Adina"},
        {21964, "Cardinal Sabir"},
        {22000, "Qadim the Peerless"},
        {26725, "Greer"},
        {26774, "Decima"},
        {26712, "Ura"},
        {22154, "Shiverpeaks Pass"},
        {22343, "Voice and Claw of the Fallen"},
        {22492, "Fraenir of Jormag"},
        {22521, "Boneskinner"},
        {22711, "Whisper of Jormag"},
        {21333, "Freezie"},
        {24033, "Aetherblade Hideout"},
        {23957, "Xunlai Jade Junkyard"},
        {24485, "Kaineng Overlook"},
        {24375, "Harvest Temple"},
        {25413, "Old Lion's Court"},
        {25705, "Cosmic Observatory"},
        {25989, "Temple of Febe"},
        {27124, "Kela"},
        {28106, "Vloxx"},
        {17021, "MAMA"},
        {17028, "Siax"},
        {16948, "Ensolyss"},
        {17632, "Skorvald"},
        {17949, "Artsariiv"},
        {17759, "Arkk"},
        {23254, "Elemental Ai"},
        {232542, "Dark Ai"},
        {232543, "Dark Ai"},
        {25577, "Kanaxai"},
        {26231, "Eparch"},
        {27010, "Whispering Shadow"},
    };

    /* The average of the ten best ones, like Wingman does it */
    std::string average_rank(std::vector<int> indices)
    {
        constexpr auto BEST_RANKS = size_t{10};
        if (indices.empty())
            return {};
        std::ranges::sort(indices);
        if (indices.size() > BEST_RANKS)
            indices.resize(BEST_RANKS);
        const auto average = static_cast<double>(std::accumulate(indices.begin(), indices.end(), 0)) / static_cast<double>(indices.size());
        return std::string{RANKS[static_cast<size_t>(std::nearbyint(average))]};
    }

    std::vector<int> bosses_of(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const WingmanContent::Content &content)
    {
        std::vector<int> boss_ids;
        for (const auto &boss : player.by_boss | std::views::keys)
        {
            if (content.type.empty() || WingmanContent::Contains(content, bosses, boss.id))
                boss_ids.push_back(boss.id);
        }
        return boss_ids;
    }
}

bool WingmanContent::Contains(const Content &content, const Wingman::Bosses &bosses, const int boss_id)
{
    const auto boss = bosses.by_id.find(boss_id);
    if (boss == bosses.by_id.end())
        return content.type.empty();
    const auto &type = boss->second.type;
    return content.type.empty() ? type == RAIDS.type || type == STRIKES.type || type == FRACTALS.type : type == content.type;
}

WingmanContent::Group WingmanContent::GroupOf(const int boss_id, const Wingman::Boss &boss)
{
    if (boss.type == RAIDS.type && boss.wing > 0)
    {
        const auto tag = std::format("W{}", boss.wing);
        const auto index = static_cast<size_t>(boss.wing) - 1;
        if (index >= RaidWings::WINGS.size())
            return Group{boss.wing, std::format("Wing {}", boss.wing), tag, Theme::SILVER_COLOR};
        return Group{boss.wing, std::format("Wing {} - {}", boss.wing, RaidWings::WINGS[index].name), tag, RaidWings::WINGS[index].color};
    }
    if (boss.type == STRIKES.type)
    {
        const auto group = std::ranges::find_if(STRIKE_GROUPS, [boss_id](const StrikeGroup &entry)
                                                { return std::ranges::contains(entry.boss_ids, boss_id); });
        const auto order = static_cast<int>(group - STRIKE_GROUPS.begin());
        if (group == STRIKE_GROUPS.end())
            return Group{order, "Other Strikes", "", Theme::SILVER_COLOR};
        return Group{order, group->name, group->tag, group->color};
    }
    if (boss.type == FRACTALS.type)
    {
        const auto index = static_cast<size_t>(boss.fractal) - 1;
        if (boss.fractal <= 0 || index >= FRACTAL_GROUPS.size())
            return Group{static_cast<int>(FRACTAL_GROUPS.size()) + 1, "Other Fractals", "", Theme::SILVER_COLOR};
        return Group{boss.fractal, FRACTAL_GROUPS[index].name, FRACTAL_GROUPS[index].tag, FRACTAL_GROUPS[index].color};
    }
    return {};
}

std::vector<Wingman::SpecKills> WingmanContent::SpecsOf(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content)
{
    return Wingman::SpecsAt(player, bosses_of(player, bosses, content));
}

std::map<int, int> WingmanContent::KillsByBoss(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content)
{
    std::map<int, int> kills;
    for (const auto &[key, specs] : player.by_boss)
    {
        if (Contains(content, bosses, key.id))
            kills[key.id] += std::ranges::fold_left(specs | std::views::values, 0, std::plus{});
    }
    return kills;
}

std::vector<WingmanContent::GroupProgress> WingmanContent::ProgressOf(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content)
{
    const auto kills = KillsByBoss(player, bosses, content);
    std::map<int, GroupProgress> groups;
    for (const auto &[boss_id, boss] : bosses.by_id)
    {
        if (!Contains(content, bosses, boss_id))
            continue;
        const auto group = GroupOf(boss_id, boss);
        auto &progress = groups.try_emplace(group.order, GroupProgress{group}).first->second;
        const auto boss_kills = kills.find(boss_id);
        const auto is_killed = boss_kills != kills.end();
        progress.kills += is_killed ? boss_kills->second : 0;
        if (boss_id == FULL_AI)
            continue;
        ++progress.bosses;
        progress.killed_bosses += is_killed ? 1 : 0;
    }
    return groups | std::views::values | std::ranges::to<std::vector>();
}

WingmanContent::Ranks WingmanContent::RanksIn(const Wingman::PlayerRanks &ranks, const Wingman::Bosses &bosses, const Content &content)
{
    std::map<std::string, std::vector<int>> indices;
    for (const auto &[boss, categories] : ranks.by_boss)
    {
        if (!Contains(content, bosses, boss.id))
            continue;
        for (const auto &[category, rank] : categories)
        {
            if (const auto value = RankValue(rank); value > 0)
                indices[category].push_back(static_cast<int>(RANKS.size()) - value);
        }
    }

    Ranks result;
    std::vector<int> category_indices;
    for (const auto &[category, values] : indices)
    {
        const auto rank = average_rank(values);
        result.by_category[category] = rank;
        category_indices.push_back(static_cast<int>(RANKS.size()) - RankValue(rank));
    }
    result.overall = average_rank(category_indices);
    return result;
}

int WingmanContent::RankValue(const std::string &rank)
{
    return static_cast<int>(RANKS.end() - std::ranges::find(RANKS, rank));
}

ImVec4 WingmanContent::RankColor(const std::string &rank)
{
    if (rank.starts_with("S"))
        return Theme::GOLD_COLOR;
    if (rank.starts_with("A"))
        return ImVec4(0.55f, 0.85f, 0.5f, 1.0f);
    if (rank.starts_with("B"))
        return ImVec4(0.45f, 0.72f, 0.95f, 1.0f);
    return Theme::MUTED_TEXT_COLOR;
}

int WingmanContent::TotalOf(const std::vector<Wingman::SpecKills> &specs)
{
    return std::accumulate(specs.begin(), specs.end(), 0, [](const int sum, const Wingman::SpecKills &entry)
                           { return sum + entry.kills; });
}

const char *WingmanContent::ModeSuffix(const Wingman::Mode mode)
{
    switch (mode)
    {
    case Wingman::Mode::Challenge:
        return " CM";
    case Wingman::Mode::Legendary:
        return " LCM";
    default:
        return "";
    }
}

std::string WingmanContent::NameOf(const Wingman::Bosses &bosses, const int boss_id)
{
    const auto boss = bosses.by_id.find(boss_id);
    return boss != bosses.by_id.end() ? boss->second.name : std::format("Boss {}", boss_id);
}

std::string WingmanContent::ArtOf(const int boss_id)
{
    const auto name = ART_NAMES.find(boss_id);
    return name != ART_NAMES.end() ? name->second : std::string{};
}

std::set<std::string> WingmanContent::ArtNamesOf(const Wingman::Bosses &bosses, const Content &content)
{
    std::set<std::string> names;
    for (const auto &[boss_id, name] : ART_NAMES)
    {
        if (Contains(content, bosses, boss_id))
            names.insert(name);
    }
    return names;
}

std::string WingmanContent::WithSeparators(const int number)
{
    auto text = std::to_string(number);
    for (auto position = static_cast<int>(text.size()) - 3; position > 0; position -= 3)
        text.insert(position, ",");
    return text;
}
