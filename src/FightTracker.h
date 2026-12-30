#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

/* Finds the start and the end of boss fights. Times are in milliseconds. */
struct FightTracker
{
    static constexpr std::int64_t COMBAT_GAP = 8000; // some bosses leave the combat for a moment
    static constexpr std::int64_t MIN_FIGHT = 30000; // shorter ones without a kill are not a boss

    struct Fight
    {
        std::string boss; // empty if not known
        std::int64_t start = 0;
        std::int64_t end = 0;
        bool is_kill = false;
    };

    std::optional<Fight> current;
    std::int64_t last_combat = 0;

    void OnBossHit(const std::string &boss)
    {
        if (current.has_value() && current->boss.empty())
            current->boss = boss;
    }

    /* shortcut: the first death of the boss ends the fight, fights with two bosses of one species need a rule of their own */
    void OnBossDeath(const std::string &boss, const std::int64_t now)
    {
        if (current.has_value() && !current->is_kill && current->boss == boss)
        {
            current->is_kill = true;
            current->end = now;
        }
    }

    /* The index of the log that ended with the fight, the clocks of the uploader and of this computer can differ a bit */
    static std::optional<std::size_t> Closest(const std::span<const std::int64_t> ends, const std::int64_t end)
    {
        std::optional<std::size_t> closest;
        auto best = std::int64_t{121}; // seconds
        for (std::size_t index = 0; index < ends.size(); ++index)
        {
            if (const auto distance = ends[index] < end ? end - ends[index] : ends[index] - end; distance < best)
            {
                best = distance;
                closest = index;
            }
        }
        return closest;
    }

    /* Returns the fight once it is over. */
    std::optional<Fight> Update(const std::int64_t now, const bool is_in_combat)
    {
        if (is_in_combat)
        {
            if (!current.has_value())
                current = Fight{{}, now};
            last_combat = now;
            return std::nullopt;
        }
        if (!current.has_value() || (!current->is_kill && now - last_combat < COMBAT_GAP))
            return std::nullopt;

        auto fight = *current;
        current.reset();
        if (!fight.is_kill)
            fight.end = last_combat;
        if (!fight.is_kill && fight.end - fight.start < MIN_FIGHT)
            return std::nullopt;
        return fight;
    }
};
