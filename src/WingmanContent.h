#pragma once

#include <array>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "imgui.h"

#include "BossPictures.h"
#include "Theme.h"
#include "Wingman.h"

/* Raids, strikes, and fractals: their colors, how their bosses are grouped, and the numbers of a player in each of them */
namespace WingmanContent
{
    struct Content
    {
        const char *label;
        std::string_view type; // as in Wingman::Boss, empty for raids, strikes and fractals together
        ImVec4 color;
    };
    inline const auto ALL = Content{"All", "", Theme::SILVER_COLOR};
    inline const auto RAIDS = Content{"Raids", "raid", BossPictures::RAID_COLOR};
    inline const auto STRIKES = Content{"Strikes", "strike", BossPictures::STRIKE_COLOR};
    inline const auto FRACTALS = Content{"Fractals", "fractal", ImVec4(0.34f, 0.87f, 0.66f, 1.0f)};
    inline const auto GOLEMS = Content{"Golems", "golem", Theme::COPPER_COLOR};

    /* A raid wing, the strikes of an expansion, or a fractal */
    struct Group
    {
        int order = 0;
        std::string name; // empty for bosses without a group
        std::string tag;  // short, like "W1"
        ImVec4 color;
    };

    struct GroupProgress
    {
        Group group;
        int kills = 0;
        int killed_bosses = 0;
        int bosses = 0;
    };

    /* From F to SSS, empty if there are none */
    struct Ranks
    {
        std::string overall;
        std::map<std::string, std::string> by_category;
    };

    bool Contains(const Content &content, const Wingman::Bosses &bosses, int boss_id);
    Group GroupOf(int boss_id, const Wingman::Boss &boss);
    /* All bosses together include the golems here, as on the website of Wingman. */
    std::vector<Wingman::SpecKills> SpecsOf(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content);
    std::map<int, int> KillsByBoss(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content);
    /* Also the groups without a kill */
    std::vector<GroupProgress> ProgressOf(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content);
    /* Wingman only ranks all content together, this is the same calculation for a part of the bosses. */
    Ranks RanksIn(const Wingman::PlayerRanks &ranks, const Wingman::Bosses &bosses, const Content &content);

    /* Higher is better, 0 if there is no rank */
    int RankValue(const std::string &rank);
    ImVec4 RankColor(const std::string &rank);

    int TotalOf(const std::vector<Wingman::SpecKills> &specs);
    const char *ModeSuffix(Wingman::Mode mode);
    std::string NameOf(const Wingman::Bosses &bosses, int boss_id);
    /* The name for BossPictures::LoadArt, empty if there is none */
    std::string ArtOf(int boss_id);
    /* These names of all bosses in the content */
    std::set<std::string> ArtNamesOf(const Wingman::Bosses &bosses, const Content &content);
    std::string WithSeparators(int number);
}
