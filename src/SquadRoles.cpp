#include <algorithm>
#include <format>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>

#include "SquadRoles.h"

namespace
{
    using SquadRoles::Boon;
    using SquadRoles::Role;
    using SquadRoles::Slot;

    constexpr auto SUBGROUP_SIZE = size_t{5};

    enum Ability
    {
        QUICK_HEAL = 1,
        ALAC_HEAL = 2,
        QUICK_DPS = 4,
        ALAC_DPS = 8
    };

    /* From the raid builds of snowcrows.com and metabattle.com, December 2026. All others are only DPS. */
    const std::map<std::string_view, int> ABILITIES = {
        {"Firebrand", QUICK_HEAL | QUICK_DPS},
        {"Willbender", ALAC_HEAL | ALAC_DPS},
        {"Luminary", ALAC_HEAL | ALAC_DPS},
        {"Berserker", QUICK_HEAL | QUICK_DPS},
        {"Bladesworn", ALAC_HEAL | ALAC_DPS},
        {"Paragon", ALAC_HEAL | ALAC_DPS},
        {"Scrapper", QUICK_HEAL | QUICK_DPS},
        {"Mechanist", ALAC_HEAL | ALAC_DPS},
        {"Amalgam", ALAC_HEAL | ALAC_DPS},
        {"Druid", ALAC_HEAL | ALAC_DPS},
        {"Untamed", QUICK_HEAL | QUICK_DPS},
        {"Galeshot", QUICK_DPS},
        {"Deadeye", QUICK_DPS},
        {"Specter", ALAC_HEAL | ALAC_DPS},
        {"Antiquary", ALAC_DPS},
        {"Tempest", ALAC_HEAL | ALAC_DPS},
        {"Catalyst", QUICK_HEAL | QUICK_DPS},
        {"Evoker", QUICK_HEAL | ALAC_HEAL | QUICK_DPS | ALAC_DPS},
        {"Chronomancer", QUICK_HEAL | ALAC_HEAL | QUICK_DPS | ALAC_DPS},
        {"Mirage", ALAC_HEAL | ALAC_DPS},
        {"Troubadour", QUICK_HEAL | QUICK_DPS},
        {"Scourge", ALAC_HEAL | ALAC_DPS},
        {"Harbinger", QUICK_DPS},
        {"Ritualist", QUICK_HEAL | QUICK_DPS},
        {"Herald", QUICK_HEAL | QUICK_DPS},
        {"Renegade", ALAC_HEAL | ALAC_DPS},
        {"Vindicator", ALAC_HEAL},
        {"Conduit", QUICK_HEAL | QUICK_DPS},
    };

    /* A healer or a boon DPS that a subgroup needs */
    struct Place
    {
        int subgroup = 0;
        Slot slot;
    };

    using Members = std::vector<SquadRoles::Member>;
    using Places = std::vector<Place>;
    using Owners = std::vector<std::optional<size_t>>; // the member for each place

    /* The subgroups of the squad, or new ones if they are too large, not full, or not known */
    std::vector<int> find_subgroups(const Members &members, bool &are_fixed)
    {
        std::map<int, size_t> sizes;
        for (const auto &member : members)
            ++sizes[member.subgroup];
        const auto count = (members.size() + SUBGROUP_SIZE - 1) / SUBGROUP_SIZE;
        are_fixed = !sizes.contains(0) && sizes.size() == count && std::ranges::all_of(sizes | std::views::values, [](const size_t size)
                                                                                       { return size <= SUBGROUP_SIZE; });
        if (are_fixed)
            return sizes | std::views::keys | std::ranges::to<std::vector>();
        return std::views::iota(1, static_cast<int>(count) + 1) | std::ranges::to<std::vector>();
    }

    bool can_take(const SquadRoles::Member &member, const Place &place, const bool are_fixed)
    {
        const auto &[role, boon] = member.wish;
        if (are_fixed && member.subgroup != place.subgroup)
            return false;
        if (role != Role::Any && role != place.slot.role)
            return false;
        if (boon != Boon::Any && boon != place.slot.boon)
            return false;
        return std::ranges::any_of(member.specs, [&place](const Specialization *spec)
                                   { return SquadRoles::CanPlay(*spec, place.slot); });
    }

    /* Whoever has the place already gets another one, if there is one. So nobody loses a place again. */
    bool find_place(const size_t member, const Members &members, const Places &places, const bool are_fixed, Owners &owners, std::set<size_t> &tried)
    {
        for (auto index = size_t{0}; index < places.size(); ++index)
        {
            if (!can_take(members[member], places[index], are_fixed) || !tried.insert(index).second)
                continue;
            if (!owners[index].has_value() || find_place(*owners[index], members, places, are_fixed, owners, tried))
            {
                owners[index] = member;
                return true;
            }
        }
        return false;
    }

    bool wants_place(const SquadRoles::Member &member)
    {
        return member.wish.role == Role::Heal || member.wish.role == Role::BoonDps;
    }

    std::vector<std::string> find_problems(const Members &members, const Places &places, const Owners &owners)
    {
        std::vector<std::string> problems;
        for (auto index = size_t{0}; index < places.size(); ++index)
        {
            if (!owners[index].has_value())
                problems.push_back(std::format("Subgroup {} has no {}.", places[index].subgroup, SquadRoles::NameOf(places[index].slot)));
        }
        for (auto index = size_t{0}; index < members.size(); ++index)
        {
            if (wants_place(members[index]) && std::ranges::find(owners, std::optional{index}) == owners.end())
                problems.push_back(std::format("There was no place for {} as {}.", members[index].name, SquadRoles::NameOf(members[index].wish)));
        }
        return problems;
    }
}

bool SquadRoles::CanPlay(const Specialization &spec, const Slot &slot)
{
    if (slot.role != Role::Heal && slot.role != Role::BoonDps)
        return true;
    const auto abilities = ABILITIES.find(spec.name);
    if (abilities == ABILITIES.end())
        return false;
    const auto quickness = slot.role == Role::Heal ? QUICK_HEAL : QUICK_DPS;
    const auto alacrity = slot.role == Role::Heal ? ALAC_HEAL : ALAC_DPS;
    const auto wanted = slot.boon == Boon::Any ? quickness | alacrity : (slot.boon == Boon::Quickness ? quickness : alacrity);
    return (abilities->second & wanted) != 0;
}

bool SquadRoles::CanGive(const Specialization &spec, const Boon boon)
{
    return CanPlay(spec, Slot{Role::Heal, boon}) || CanPlay(spec, Slot{Role::BoonDps, boon});
}

std::string SquadRoles::DescribeBoons(const Specialization &spec)
{
    std::string text;
    for (const auto &[boon, name] : {std::pair{Boon::Quickness, "Quickness"}, std::pair{Boon::Alacrity, "Alacrity"}})
    {
        if (!CanGive(spec, boon))
            continue;
        const auto can_heal = CanPlay(spec, Slot{Role::Heal, boon});
        const auto can_dps = CanPlay(spec, Slot{Role::BoonDps, boon});
        const auto *healer_text = can_dps ? "Heal or DPS" : "Heal";
        text += std::format("{}{} as {}", text.empty() ? "" : "\n", name, can_heal ? healer_text : "DPS");
    }
    return text.empty() ? "No quickness or alacrity for the subgroup" : text;
}

SquadRoles::Slot SquadRoles::DrawSlot(const Specialization &spec, std::mt19937 &random_engine)
{
    const auto pick = [&](const std::vector<Slot> &slots)
    {
        const auto playable = slots | std::views::filter([&spec](const Slot &slot)
                                                         { return CanPlay(spec, slot); }) |
                              std::ranges::to<std::vector>();
        return playable[std::uniform_int_distribution<size_t>{0, playable.size() - 1}(random_engine)];
    };
    const auto role = pick({Slot{Role::Heal}, Slot{Role::BoonDps}, Slot{Role::Dps}}).role;
    return role == Role::Dps ? Slot{} : pick({Slot{role, Boon::Quickness}, Slot{role, Boon::Alacrity}});
}

SquadRoles::Plan SquadRoles::Draw(const std::vector<Member> &members, std::mt19937 &random_engine)
{
    constexpr auto TRIES = 60;
    if (members.empty())
        return {};
    auto are_fixed = false;
    const auto subgroups = find_subgroups(members, are_fixed);

    /* The boons of the healers are random. The best try is the one with the most wishes, then the one with the most places. */
    Places best_places;
    Owners best_owners;
    auto best_score = std::pair{-1, -1};
    for (auto attempt = 0; attempt < TRIES; ++attempt)
    {
        Places places;
        for (const auto subgroup : subgroups)
        {
            const auto heals_with_quickness = std::bernoulli_distribution{}(random_engine);
            places.push_back(Place{subgroup, Slot{Role::Heal, heals_with_quickness ? Boon::Quickness : Boon::Alacrity}});
            places.push_back(Place{subgroup, Slot{Role::BoonDps, heals_with_quickness ? Boon::Alacrity : Boon::Quickness}});
        }
        std::ranges::shuffle(places, random_engine);

        auto order = std::views::iota(size_t{0}, members.size()) | std::ranges::to<std::vector>();
        std::ranges::shuffle(order, random_engine);
        std::ranges::stable_partition(order, [&members](const size_t member)
                                      { return wants_place(members[member]); });
        auto owners = Owners(places.size());
        auto score = std::pair{0, 0};
        for (const auto member : order)
        {
            std::set<size_t> tried;
            if (!find_place(member, members, places, are_fixed, owners, tried))
                continue;
            score.first += wants_place(members[member]) ? 1 : 0;
            ++score.second;
        }
        if (score > best_score)
        {
            best_score = score;
            best_places = std::move(places);
            best_owners = std::move(owners);
        }
    }

    Plan plan;
    plan.assignments.resize(members.size());
    std::map<int, size_t> sizes;
    for (const auto subgroup : subgroups)
        sizes[subgroup] = 0;
    for (auto index = size_t{0}; index < best_places.size(); ++index)
    {
        if (!best_owners[index].has_value())
            continue;
        plan.assignments[*best_owners[index]] = Assignment{best_places[index].slot, best_places[index].subgroup};
        ++sizes[best_places[index].subgroup];
    }
    for (auto index = size_t{0}; index < members.size(); ++index)
    {
        auto &[slot, subgroup] = plan.assignments[index];
        if (slot.role != Role::Dps)
            continue;
        subgroup = are_fixed ? members[index].subgroup : std::ranges::min_element(sizes, {}, [](const auto &entry)
                                                                                  { return entry.second; })
                                                             ->first;
        ++sizes[subgroup];
    }
    plan.problems = find_problems(members, best_places, best_owners);
    std::ranges::sort(plan.problems);
    return plan;
}

const char *SquadRoles::NameOf(const Slot &slot)
{
    const auto wish = std::ranges::find(WISHES, slot, &Wish::slot);
    return wish != WISHES.end() ? wish->name : "DPS";
}

ImVec4 SquadRoles::ColorOf(const Boon boon)
{
    return boon == Boon::Alacrity ? ImVec4(0.60f, 0.70f, 1.0f, 1.0f) : ImVec4(0.90f, 0.62f, 0.95f, 1.0f);
}

ImVec4 SquadRoles::ColorOf(const Slot &slot)
{
    switch (slot.role)
    {
    case Role::Heal:
        return ImVec4(0.45f, 0.87f, 0.55f, 1.0f);
    case Role::BoonDps:
        return ColorOf(slot.boon);
    default:
        return ImVec4(0.96f, 0.58f, 0.50f, 1.0f);
    }
}
