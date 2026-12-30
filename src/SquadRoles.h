#pragma once

#include <array>
#include <random>
#include <string>
#include <vector>

#include "imgui.h"

#include "Professions.h"

/* Who plays healer, boon DPS, and DPS. Each subgroup of five gets one healer and one boon DPS, one of them gives quickness and the other one alacrity. */
namespace SquadRoles
{
    enum class Role
    {
        Any, // only as a wish
        Heal,
        BoonDps,
        Dps
    };

    enum class Boon
    {
        Any, // only as a wish, or if the role has no boon
        Quickness,
        Alacrity
    };

    struct Slot
    {
        Role role = Role::Dps;
        Boon boon = Boon::Any;

        bool operator==(const Slot &) const = default;
    };

    /* What a player can be set to, the names are also used for the settings. */
    struct Wish
    {
        const char *name;
        Slot slot;
    };
    inline constexpr auto WISHES = std::array{
        Wish{"Any", {Role::Any, Boon::Any}},
        Wish{"Heal", {Role::Heal, Boon::Any}},
        Wish{"Quick Heal", {Role::Heal, Boon::Quickness}},
        Wish{"Alac Heal", {Role::Heal, Boon::Alacrity}},
        Wish{"Boon DPS", {Role::BoonDps, Boon::Any}},
        Wish{"Quick DPS", {Role::BoonDps, Boon::Quickness}},
        Wish{"Alac DPS", {Role::BoonDps, Boon::Alacrity}},
        Wish{"DPS", {Role::Dps, Boon::Any}},
    };

    struct Member
    {
        std::string name;
        int subgroup = 0; // 0 if it is not known
        Slot wish = {Role::Any, Boon::Any};
        std::vector<const Specialization *> specs;
    };

    struct Assignment
    {
        Slot slot;
        int subgroup = 0; // the one of the squad if they fit, otherwise a new one
    };

    struct Plan
    {
        std::vector<Assignment> assignments; // for each member
        std::vector<std::string> problems;
    };

    /* Everybody can be DPS. */
    bool CanPlay(const Specialization &spec, const Slot &slot);
    /* Whether it can keep the boon up for a subgroup, in any role. */
    bool CanGive(const Specialization &spec, Boon boon);
    /* One line per boon with the roles it can be given in */
    std::string DescribeBoons(const Specialization &spec);
    /* For a single player: heal, boon DPS, or DPS with the same chance, as far as the spec can play them. */
    Slot DrawSlot(const Specialization &spec, std::mt19937 &random_engine);
    Plan Draw(const std::vector<Member> &members, std::mt19937 &random_engine);

    const char *NameOf(const Slot &slot);
    ImVec4 ColorOf(const Slot &slot);
    ImVec4 ColorOf(Boon boon);
}
