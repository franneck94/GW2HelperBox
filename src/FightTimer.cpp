#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <deque>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "imgui.h"

#include "Popup.h"

#include "FightTimer.h"
#include "FightTracker.h"
#include "SessionCard.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanContent.h"

namespace
{
    /* Raids and strikes, from /v2/maps of the GW2 API */
    constexpr auto MAPS = std::array{
        1062, 1149, 1156, 1188, 1264, 1303, 1323, 1564, 1609, 1638,                         // raids
        1332, 1339, 1341, 1346, 1359, 1368, 1374, 1432, 1437, 1450, 1451, 1485, 1515, 1520, // strikes
    };

    /* without the events of the wings */
    const auto WINGS = std::array<std::vector<std::string>, 8>{{
        {"Vale Guardian", "Gorseval", "Sabetha"},
        {"Slothasor", "Matthias"},
        {"Keep Construct", "Xera"},
        {"Cairn", "Mursaat Overseer", "Samarog", "Deimos"},
        {"Soulless Horror", "Dhuum"},
        {"Conjured Amalgamate", "Twin Largos", "Qadim"},
        {"Cardinal Sabir", "Cardinal Adina", "Qadim the Peerless"},
        {"Greer", "Decima", "Ura"},
    }};

    constexpr auto MAX_RECENT = size_t{200}; // a whole night with its wipes

    struct Visit
    {
        int map_id = 0;
        std::int64_t start = 0; // of the first fight
        std::set<std::string> killed;
    };

    struct Recent
    {
        FightTracker::Fight fight;
        Visit visit;                            // as it was at the end of the fight
        std::optional<std::int64_t> difference; // to the best before it, only for kills
        std::string compared_boss;
        std::time_t ended_at = 0;
    };

    struct Comparison
    {
        std::string boss;
        std::int64_t ms = 0;
        std::int64_t difference = 0;
        float shown_seconds = 0.0f;
    };
    std::optional<Comparison> comparison; // for the popup

    bool is_copying = false; // waits for the logs of Wingman
    std::string copy_status;

    std::mutex mutex; // the events come from other threads
    FightTracker tracker;
    std::map<std::uint32_t, std::string> boss_agents;

    Visit visit;
    std::deque<Recent> recent;
    const Mumble::Data *mumble = nullptr;
    int last_flags = -1;

    std::int64_t now_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    std::string time_text(const std::int64_t ms)
    {
        return std::format("{}:{:02}.{}", ms / 60000, ms / 1000 % 60, ms / 100 % 10);
    }

    void on_agent(void *payload)
    {
        const auto *agent = static_cast<const RTAPI::CombatAgent *>(payload);
        if (agent == nullptr || agent->IsPlayer)
            return;
        const auto name = WingmanContent::ArtOf(static_cast<int>(agent->SpeciesID));
        const auto lock = std::scoped_lock{mutex};
        if (name.empty())
            boss_agents.erase(agent->ID); // the ID may be reused
        else
            boss_agents[agent->ID] = name;
    }

    void on_agent_removed(void *payload)
    {
        const auto *agent = static_cast<const RTAPI::CombatAgent *>(payload);
        if (agent == nullptr)
            return;
        const auto lock = std::scoped_lock{mutex};
        boss_agents.erase(agent->ID);
    }

    void on_health(void *payload)
    {
        const auto *event = static_cast<const RTAPI::CombatHealthEvent *>(payload);
        if (event == nullptr || event->Health >= 0.0f)
            return;
        const auto lock = std::scoped_lock{mutex};
        if (const auto boss = boss_agents.find(event->Base.DestinationID); boss != boss_agents.end())
            tracker.OnBossHit(boss->second);
    }

    void on_death(void *payload)
    {
        const auto *event = static_cast<const RTAPI::CombatEvent *>(payload);
        if (event == nullptr)
            return;
        const auto lock = std::scoped_lock{mutex};
        /* which of the two is the one who died is not documented */
        for (const auto id : {event->DestinationID, event->SourceID})
        {
            if (const auto boss = boss_agents.find(id); boss != boss_agents.end())
            {
                Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, std::format("Raid Timer: {} died.", boss->second).c_str());
                tracker.OnBossDeath(boss->second, now_ms());
            }
        }
    }

    constexpr auto EVENTS = std::array<std::pair<const char *, EVENT_CONSUME>, 5>{{
        {EV_RTAPI_COMBAT_AGENT_ADDED, on_agent},
        {EV_RTAPI_COMBAT_AGENT_UPDATED, on_agent},
        {EV_RTAPI_COMBAT_AGENT_REMOVED, on_agent_removed},
        {EV_RTAPI_COMBAT_HEALTH, on_health},
        {EV_RTAPI_COMBAT_DEATH, on_death},
    }};

    bool keep_best(const std::string &key, const std::int64_t ms)
    {
        const auto best = Settings::RaidBestTimes.find(key);
        if (best != Settings::RaidBestTimes.end() && best->second <= ms)
            return false;
        Settings::RaidBestTimes[key] = static_cast<int>(ms);
        return true;
    }

    std::string difference_text(const std::int64_t difference)
    {
        return (difference < 0 ? "-" : "+") + time_text(difference < 0 ? -difference : difference);
    }

    ImVec4 difference_color(const std::int64_t difference)
    {
        return difference < 0 ? ImVec4(0.45f, 0.87f, 0.55f, 1.0f) : Theme::WARNING_TEXT_COLOR;
    }

    /* Saves the bests of a killed boss and of its wing. */
    void count_kill(Recent &entry)
    {
        const auto &fight = entry.fight;
        if (fight.boss.empty())
            return;
        /* not again for the same boss, the best may already be this fight */
        if (entry.compared_boss != fight.boss)
        {
            const auto best = Settings::RaidBestTimes.find(fight.boss);
            entry.compared_boss = fight.boss;
            entry.difference.reset();
            if (best != Settings::RaidBestTimes.end())
                entry.difference = fight.end - fight.start - best->second;
        }
        auto is_new = keep_best(fight.boss, fight.end - fight.start);
        entry.visit.killed.insert(fight.boss);
        if (visit.map_id == entry.visit.map_id && visit.start == entry.visit.start)
            visit.killed.insert(fight.boss);
        for (size_t wing = 0; wing < WINGS.size(); ++wing)
        {
            const auto &bosses = WINGS[wing];
            if (std::ranges::contains(bosses, fight.boss) && std::ranges::all_of(bosses, [&entry](const std::string &boss)
                                                                                 { return entry.visit.killed.contains(boss); }))
                is_new = keep_best(std::format("Wing {}", wing + 1), fight.end - entry.visit.start) || is_new;
        }
        if (is_new)
            Settings::Save(Globals::SettingsPath);
    }

    /* To check in the game that RTAPI and MumbleLink agree on the start and the end of fights */
    void log_combat_flags(const int map_id)
    {
        const auto flags = (Globals::IsInCombat() ? 2 : 0) + (mumble != nullptr && mumble->Context.IsInCombat ? 1 : 0);
        if (flags == last_flags)
            return;
        last_flags = flags;
        Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME,
                              std::format("Raid Timer: map {}, combat RTAPI={} MumbleLink={}", map_id, flags / 2, flags % 2).c_str());
    }

    std::string best_text(const std::string &key)
    {
        const auto best = Settings::RaidBestTimes.find(key);
        return best == Settings::RaidBestTimes.end() ? "-" : time_text(best->second);
    }

    std::string own_account()
    {
        /* like ":Name.1234" for some */
        auto account = std::string{Globals::RTAPIData->AccountName};
        if (account.starts_with(':'))
            account.erase(0, 1);
        return account;
    }

    /* Returns false as long as Wingman is loading. Without its logs the picture only has the fights of the timer. */
    bool copy_session(const std::string &account)
    {
        const auto *stats = account.empty() ? nullptr : &Wingman::StatsOf(account);
        const auto &bosses = Wingman::AllBosses();
        if (bosses.is_loading || (stats != nullptr && (stats->is_loading || stats->is_updating)))
            return false;

        std::vector<std::int64_t> ends;
        if (stats != nullptr)
        {
            for (const auto &log : stats->logs)
                ends.push_back(log.end);
        }

        std::vector<SessionCard::Fight> fights;
        for (auto entry = recent.rbegin(); entry != recent.rend(); ++entry)
        {
            const auto &fight = entry->fight;
            auto row = SessionCard::Fight{fight.boss, fight.is_kill, fight.end - fight.start, entry->difference};
            if (const auto index = FightTracker::Closest(ends, entry->ended_at); index.has_value())
            {
                const auto &log = stats->logs[*index];
                if (row.boss.empty())
                    row.boss = WingmanContent::NameOf(bosses, log.boss.id) + WingmanContent::ModeSuffix(log.boss.mode);
                row.is_kill = row.is_kill || log.is_kill;
                row.log = std::format("{} {} DPS", log.spec == nullptr ? "" : log.spec->name, log.dps);
            }
            if (row.boss.empty())
                row.boss = "Unknown boss";
            fights.push_back(std::move(row));
        }

        const auto is_copied = SessionCard::Copy(fights);
        copy_status = !is_copied                                  ? "The image could not be copied."
                      : stats == nullptr || !stats->error.empty() ? "Copied without Wingman logs. Paste it with Ctrl+V."
                                                                  : "Copied! Paste it with Ctrl+V.";
        return true;
    }

    /* A best that was detected wrongly can be removed. */
    void render_best(const std::string &key)
    {
        ImGui::TextUnformatted(best_text(key).c_str());
        if (Settings::RaidBestTimes.contains(key) && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Right-click to remove this best");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
            {
                Settings::RaidBestTimes.erase(key);
                Settings::Save(Globals::SettingsPath);
            }
        }
    }
}

bool FightTimer::IsRaidOrStrikeMap(const int map_id)
{
    return std::ranges::contains(MAPS, map_id);
}

void FightTimer::Load()
{
    mumble = static_cast<const Mumble::Data *>(Globals::APIDefs->DataLink_Get(DL_MUMBLE_LINK));
    for (const auto &[name, callback] : EVENTS)
        Globals::APIDefs->Events_Subscribe(name, callback);
}

void FightTimer::Unload()
{
    for (const auto &[name, callback] : EVENTS)
        Globals::APIDefs->Events_Unsubscribe(name, callback);
    mumble = nullptr;
}

void FightTimer::Update()
{
    const auto *rtapi = Globals::RTAPIData;
    if (rtapi == nullptr || rtapi->GameBuild == 0)
        return;

    const auto map_id = static_cast<int>(rtapi->MapID);
    const auto is_watched = IsRaidOrStrikeMap(map_id);
    if (is_watched)
        log_combat_flags(map_id);

    const auto lock = std::scoped_lock{mutex};
    const auto now = now_ms();
    const auto fight = tracker.Update(now, is_watched && Globals::IsInCombat());
    if (tracker.current.has_value() && visit.map_id != map_id && is_watched)
        visit = Visit{map_id, tracker.current->start};
    else if (!is_watched && map_id != 0 && !fight.has_value() && !tracker.current.has_value())
        visit = {};
    if (!fight.has_value())
        return;

    Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME,
                          std::format("Raid Timer: {} {} after {}.", fight->boss.empty() ? "unknown fight" : fight->boss,
                                      fight->is_kill ? "killed" : "ended", time_text(fight->end - fight->start))
                              .c_str());
    recent.push_front(Recent{*fight, visit});
    recent.front().ended_at = std::time(nullptr) - (now - fight->end) / 1000;
    if (recent.size() > MAX_RECENT)
        recent.pop_back();
    if (!fight->is_kill)
        return;
    count_kill(recent.front());
    if (const auto &difference = recent.front().difference; difference.has_value())
        comparison = Comparison{fight->boss, fight->end - fight->start, *difference};
}

void FightTimer::RenderPopup(float &offset_y)
{
    const auto lock = std::scoped_lock{mutex};
    if (!Settings::ShowBestDifference)
        comparison.reset();
    if (!comparison.has_value())
        return;
    const auto popup = Popup{
        .id = "##RaidTimerPopup",
        .title = comparison->boss,
        .color = difference_color(comparison->difference),
        .icon_letter = 'T',
        .age = comparison->shown_seconds,
        .duration = static_cast<float>(Settings::PopupSeconds),
    };
    const auto is_shown = popup.Render(offset_y, []
                                       {
                                           ImGui::Text("Kill in %s", time_text(comparison->ms).c_str());
                                           ImGui::TextColored(difference_color(comparison->difference), "%s %s", difference_text(comparison->difference).c_str(),
                                                              comparison->difference < 0 ? "new best" : "to your best"); });
    comparison->shown_seconds += (std::min)(ImGui::GetIO().DeltaTime, 0.1f);
    if (!is_shown)
        comparison.reset();
}

void FightTimer::Render()
{
    if (Globals::RTAPIData == nullptr || Globals::RTAPIData->GameBuild == 0)
    {
        ImGui::TextDisabled("The timer needs the RealTime API addon.");
        return;
    }

    const auto lock = std::scoped_lock{mutex};
    if (tracker.current.has_value())
        ImGui::TextColored(Theme::AccentColor(), "%s  %s", tracker.current->boss.empty() ? "Fight" : tracker.current->boss.c_str(),
                           time_text(now_ms() - tracker.current->start).c_str());
    else
        ImGui::TextDisabled("The timer starts with the next fight in a raid or strike.");

    if (!recent.empty() && ImGui::CollapsingHeader("Fights of this session", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (Theme::Button("Copy Session Image") && !is_copying)
        {
            is_copying = true;
            copy_status = "Loading the logs of Wingman...";
            if (const auto account = own_account(); !account.empty())
                Wingman::UpdateStats(account);
        }
        if (is_copying)
            is_copying = !copy_session(own_account());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", copy_status.c_str());

        for (size_t index = 0; index < recent.size(); ++index)
        {
            auto &entry = recent[index];
            auto &fight = entry.fight;
            ImGui::PushID(static_cast<int>(index));
            ImGui::TextUnformatted(time_text(fight.end - fight.start).c_str());
            ImGui::SameLine(Theme::Scaled(80.0f));
            /* for a fight without a known boss */
            ImGui::SetNextItemWidth(Theme::Scaled(220.0f));
            if (ImGui::BeginCombo("##Boss", fight.boss.empty() ? "Unknown boss" : fight.boss.c_str()))
            {
                for (const auto &wing : WINGS)
                {
                    for (const auto &boss : wing)
                    {
                        if (ImGui::Selectable(boss.c_str(), boss == fight.boss))
                        {
                            fight.boss = boss;
                            if (fight.is_kill)
                                count_kill(entry);
                        }
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (fight.is_kill)
            {
                ImGui::TextDisabled("Kill");
                if (Settings::ShowBestDifference && entry.difference.has_value())
                {
                    ImGui::SameLine();
                    ImGui::TextColored(difference_color(*entry.difference), "%s", difference_text(*entry.difference).c_str());
                }
            }
            else if (!fight.boss.empty() && Theme::Button("Mark as Kill"))
            {
                fight.is_kill = true;
                count_kill(entry);
            }
            ImGui::PopID();
        }
    }

    if (ImGui::CollapsingHeader("Personal bests", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Columns(2, "##Bests", false);
        for (size_t wing = 0; wing < WINGS.size(); ++wing)
        {
            const auto key = std::format("Wing {}", wing + 1);
            ImGui::TextColored(Theme::AccentColor(), "%s", key.c_str());
            ImGui::NextColumn();
            render_best(key);
            ImGui::NextColumn();
            for (const auto &boss : WINGS[wing])
            {
                ImGui::TextUnformatted(boss.c_str());
                ImGui::NextColumn();
                render_best(boss);
                ImGui::NextColumn();
            }
        }
        /* strikes, and whatever else has a best */
        for (const auto &[key, ms] : Settings::RaidBestTimes)
        {
            if (key.starts_with("Wing ") || std::ranges::any_of(WINGS, [&key](const auto &bosses)
                                                                { return std::ranges::contains(bosses, key); }))
                continue;
            ImGui::TextUnformatted(key.c_str());
            ImGui::NextColumn();
            ImGui::TextUnformatted(time_text(ms).c_str());
            ImGui::NextColumn();
        }
        ImGui::Columns(1);
    }
}
