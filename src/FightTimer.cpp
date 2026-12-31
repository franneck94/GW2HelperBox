#include <algorithm>
#include <array>
#include <cfloat>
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
#include <string_view>
#include <vector>

#include "imgui.h"

#include "Icons.h"
#include "Popup.h"

#include "FightTimer.h"
#include "FightTracker.h"
#include "RaidWings.h"
#include "SessionCard.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanContent.h"
#include "WingmanTab.h"

namespace
{
    /* Raids and strikes, from /v2/maps of the GW2 API */
    constexpr auto MAPS = std::array{
        1062, 1149, 1156, 1188, 1264, 1303, 1323, 1564, 1609, 1638,                         // raids
        1332, 1339, 1341, 1346, 1359, 1368, 1374, 1432, 1437, 1450, 1451, 1485, 1515, 1520, // strikes
    };

    /* from /v2/maps, without the lobby */
    constexpr auto FRACTAL_MAPS = std::array{
        872,
        947,
        948,
        949,
        950,
        951,
        952,
        953,
        954,
        955,
        956,
        957,
        958,
        959,
        960,
        1164,
        1177,
        1205,
        1267,
        1290,
        1309,
        1384,
        1500,
        1538,
        1584,
        1636,
    };

    struct StrikeGroup
    {
        const char *name;
        ImVec4 color;
        std::vector<std::string> bosses;
    };
    /* by expansion, colored as in the Wingman tab */
    const auto STRIKE_GROUPS = std::array{
        StrikeGroup{"IBS  The Icebrood Saga", ImVec4(0.50f, 0.76f, 0.95f, 1.0f), {"Shiverpeaks Pass", "Voice and Claw of the Fallen", "Fraenir of Jormag", "Boneskinner", "Whisper of Jormag"}},
        StrikeGroup{"EoD  End of Dragons", ImVec4(0.36f, 0.78f, 0.66f, 1.0f), {"Aetherblade Hideout", "Xunlai Jade Junkyard", "Kaineng Overlook", "Harvest Temple"}},
        StrikeGroup{"SotO  Secrets of the Obscure", ImVec4(0.88f, 0.76f, 0.42f, 1.0f), {"Cosmic Observatory", "Temple of Febe"}},
        StrikeGroup{"VoE  Visions of Eternity", ImVec4(0.90f, 0.54f, 0.44f, 1.0f), {"Kela", "Vloxx"}},
        StrikeGroup{"Core Game", ImVec4(0.76f, 0.79f, 0.84f, 1.0f), {"Old Lion's Court", "Freezie"}},
    };

    const auto FRACTAL_BOSSES = std::vector<std::string>{
        "MAMA",
        "Siax",
        "Ensolyss",
        "Skorvald",
        "Artsariiv",
        "Arkk",
        "Elemental Ai",
        "Dark Ai",
        "Kanaxai",
        "Eparch",
        "Whispering Shadow",
    };

    /* bosses and events in the order of the wing */
    const auto WINGS = std::array<std::vector<std::string>, 8>{{
        {"Vale Guardian", "Spirit Woods", "Gorseval", "Sabetha"},
        {"Slothasor", "Bandit Trio", "Matthias"},
        {"Escort", "Keep Construct", "Twisted Castle", "Xera"},
        {"Cairn", "Mursaat Overseer", "Samarog", "Deimos"},
        {"Soulless Horror", "River of Souls", "Statues of Grenth", "Dhuum"},
        {"Conjured Amalgamate", "Twin Largos", "Qadim"},
        {"Cardinal Sabir", "Cardinal Adina", "Qadim the Peerless"},
        {"Greer", "Decima", "Ura"},
    }};

    /* not needed for the time of a wing */
    constexpr auto WING_EVENTS = std::array<std::string_view, 6>{"Spirit Woods", "Bandit Trio", "Escort", "Twisted Castle", "River of Souls", "Statues of Grenth"};

    const auto KILL_COLOR = ImVec4(0.45f, 0.87f, 0.55f, 1.0f);
    constexpr auto MAX_HISTORY = size_t{30};
    constexpr auto MAX_RECENT = size_t{200}; // a whole night with its wipes

    struct Visit
    {
        int map_id = 0;
        std::int64_t start = 0; // of the first fight
        std::set<std::string> killed;
        std::string group; // of the bests that its kills count for
    };

    struct Recent
    {
        FightTracker::Fight fight;
        Visit visit;                            // as it was at the end of the fight
        std::optional<std::int64_t> difference; // to the best before it, only for kills
        std::string compared_boss;
        std::string history_boss; // the history that has this kill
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

    /* Null for a group that was deleted */
    std::map<std::string, int> *bests_of(const std::string &group)
    {
        if (group.empty())
            return &Settings::RaidBestTimes;
        const auto found = Settings::RaidGroupBestTimes.find(group);
        return found == Settings::RaidGroupBestTimes.end() ? nullptr : &found->second;
    }

    const std::vector<std::string> &all_bosses()
    {
        static const auto bosses = []
        {
            std::vector<std::string> all;
            for (const auto &wing : WINGS)
                all.insert(all.end(), wing.begin(), wing.end());
            for (const auto &group : STRIKE_GROUPS)
                all.insert(all.end(), group.bosses.begin(), group.bosses.end());
            all.insert(all.end(), FRACTAL_BOSSES.begin(), FRACTAL_BOSSES.end());
            return all;
        }();
        return bosses;
    }

    bool keep_best(std::map<std::string, int> &bests, const std::string &key, const std::int64_t ms)
    {
        const auto best = bests.find(key);
        if (best != bests.end() && best->second <= ms)
            return false;
        bests[key] = static_cast<int>(ms);
        return true;
    }

    std::string difference_text(const std::int64_t difference)
    {
        return (difference < 0 ? "-" : "+") + time_text(difference < 0 ? -difference : difference);
    }

    ImVec4 difference_color(const std::int64_t difference)
    {
        return difference < 0 ? KILL_COLOR : Theme::WARNING_TEXT_COLOR;
    }

    /* A kill that gets another boss moves to its history. Returns whether something changed. */
    bool add_to_history(Recent &entry)
    {
        const auto &fight = entry.fight;
        if (entry.history_boss == fight.boss)
            return false;
        const auto ms = static_cast<int>(fight.end - fight.start);
        auto &history = Settings::RaidKillHistory[entry.visit.group];
        if (!entry.history_boss.empty())
        {
            auto &wrong = history[entry.history_boss];
            if (const auto kill = std::ranges::find(wrong, ms); kill != wrong.end())
                wrong.erase(kill);
        }
        auto &kills = history[fight.boss];
        kills.push_back(ms);
        if (kills.size() > MAX_HISTORY)
            kills.erase(kills.begin());
        entry.history_boss = fight.boss;
        return true;
    }

    /* Saves the bests of a killed boss and of its wing, and the time in the history. */
    void count_kill(Recent &entry)
    {
        const auto &fight = entry.fight;
        auto *bests = bests_of(entry.visit.group);
        if (fight.boss.empty() || bests == nullptr)
            return;
        /* not again for the same boss, the best may already be this fight */
        if (entry.compared_boss != fight.boss)
        {
            const auto best = bests->find(fight.boss);
            entry.compared_boss = fight.boss;
            entry.difference.reset();
            if (best != bests->end())
                entry.difference = fight.end - fight.start - best->second;
        }
        const auto is_added = add_to_history(entry);
        auto is_new = keep_best(*bests, fight.boss, fight.end - fight.start);
        entry.visit.killed.insert(fight.boss);
        if (visit.map_id == entry.visit.map_id && visit.start == entry.visit.start && visit.group == entry.visit.group)
            visit.killed.insert(fight.boss);
        for (size_t wing = 0; wing < WINGS.size(); ++wing)
        {
            const auto &bosses = WINGS[wing];
            if (std::ranges::contains(bosses, fight.boss) && std::ranges::all_of(bosses, [&entry](const std::string &boss)
                                                                                 { return std::ranges::contains(WING_EVENTS, boss) || entry.visit.killed.contains(boss); }))
                is_new = keep_best(*bests, std::format("Wing {}", wing + 1), fight.end - entry.visit.start) || is_new;
        }
        if (is_new || is_added)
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
    void render_best(std::map<std::string, int> &bests, const std::string &key)
    {
        const auto best = bests.find(key);
        if (best == bests.end())
        {
            ImGui::TextDisabled("-");
            return;
        }
        ImGui::TextUnformatted(time_text(best->second).c_str());
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Right-click to remove this best");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
            {
                bests.erase(best);
                Settings::Save(Globals::SettingsPath);
            }
        }
    }

    /* The icons of Wingman, by the name of the boss in the timer */
    using BossIds = std::map<std::string, int>;

    BossIds boss_ids()
    {
        BossIds ids;
        for (const auto &[id, boss] : Wingman::AllBosses().by_id)
        {
            if (const auto name = WingmanContent::ArtOf(id); !name.empty() && !boss.icon_url.empty())
                ids.try_emplace(name, id);
        }
        return ids;
    }

    void render_boss_icon(const BossIds &ids, const std::string &name)
    {
        const auto size = ImVec2(ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight());
        const Texture_t *icon = nullptr;
        if (const auto id = ids.find(name); id != ids.end())
            icon = Icons::FromUrl(std::format("wingman_{}", id->second), Wingman::AllBosses().by_id.at(id->second).icon_url);
        if (icon != nullptr && icon->Resource != nullptr)
            ImGui::Image(icon->Resource, size);
        else
            ImGui::Dummy(size);
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
    }

    bool begin_table(const char *id, const int columns)
    {
        return ImGui::BeginTable(id, columns, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_PadOuterX);
    }

    struct Record
    {
        int ms = 0;
        Wingman::Mode mode = Wingman::Mode::Normal;
    };

    /* The fastest kill on Wingman in the current patch, of the easiest mode that has one */
    std::optional<Record> record_of(const BossIds &ids, const std::string &name, const Wingman::Mode from = Wingman::Mode::Normal)
    {
        const auto id = ids.find(name);
        if (id == ids.end())
            return std::nullopt;
        const auto &tops = Wingman::CurrentPatch().tops;
        for (const auto mode : {Wingman::Mode::Normal, Wingman::Mode::Challenge, Wingman::Mode::Legendary})
        {
            if (mode < from)
                continue;
            if (const auto boss = tops.find(Wingman::BossKey{id->second, mode}); boss != tops.end() && boss->second.duration_ms > 0)
                return Record{boss->second.duration_ms, mode};
        }
        return std::nullopt;
    }

    void render_record(const BossIds &ids, const std::string &name, const std::map<std::string, int> &overall)
    {
        const auto record = record_of(ids, name);
        if (!record.has_value())
        {
            ImGui::TextDisabled("-");
            return;
        }
        ImGui::BeginGroup();
        ImGui::Text("%s%s", time_text(record->ms).c_str(), WingmanContent::ModeSuffix(record->mode));
        if (const auto best = overall.find(name); best != overall.end())
        {
            const auto gap = static_cast<std::int64_t>(best->second - record->ms);
            ImGui::SameLine();
            ImGui::TextColored(difference_color(gap), "%s", difference_text(gap).c_str());
        }
        ImGui::EndGroup();
        if (!ImGui::IsItemHovered())
            return;
        const auto challenge = record_of(ids, name, Wingman::Mode::Challenge);
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Wingman record of this patch, and how far your overall best is from it");
        if (challenge.has_value() && challenge->mode != record->mode)
            ImGui::Text("%s record: %s", WingmanContent::ModeSuffix(challenge->mode) + 1, time_text(challenge->ms).c_str());
        ImGui::EndTooltip();
    }

    /* The clock of the running fight against the times to beat */
    void render_pace(const BossIds &ids)
    {
        const auto &current = *tracker.current;
        const auto elapsed = now_ms() - current.start;
        ImGui::TextColored(Theme::AccentColor(), "%s  %s", current.boss.empty() ? "Fight" : current.boss.c_str(), time_text(elapsed).c_str());

        const auto render_target = [elapsed](const char *label, const std::int64_t ms)
        {
            const auto left = ms - elapsed;
            ImGui::Text("%s %s", label, time_text(ms).c_str());
            ImGui::SameLine();
            ImGui::TextColored(difference_color(-left), "%s %s", time_text(left < 0 ? -left : left).c_str(), left < 0 ? "behind" : "left");
        };
        if (const auto *bests = bests_of(visit.group); bests != nullptr)
        {
            if (const auto best = bests->find(current.boss); best != bests->end())
                render_target("Best", best->second);
        }
        if (const auto record = record_of(ids, current.boss); record.has_value())
            render_target("Record", record->ms);
    }

    void render_summary()
    {
        auto fighting = std::int64_t{0};
        auto longest_break = std::int64_t{0};
        auto kills = 0;
        auto wipes = 0;
        auto new_bests = 0;
        auto previous_end = std::optional<std::time_t>{};
        /* oldest first */
        for (auto entry = recent.rbegin(); entry != recent.rend(); ++entry)
        {
            const auto ms = entry->fight.end - entry->fight.start;
            fighting += ms;
            if (previous_end.has_value())
                longest_break = (std::max)(longest_break, static_cast<std::int64_t>(entry->ended_at - *previous_end) * 1000 - ms);
            previous_end = entry->ended_at;
            if (entry->fight.is_kill)
                ++kills;
            else if (!entry->fight.boss.empty())
                ++wipes;
            if (entry->difference.has_value() && *entry->difference < 0)
                ++new_bests;
        }
        const auto &first = recent.back();
        const auto night = static_cast<std::int64_t>(recent.front().ended_at - first.ended_at) * 1000 + first.fight.end - first.fight.start;
        const auto clock = [](const std::int64_t ms)
        { return std::format("{}:{:02}", ms / 60000, ms / 1000 % 60); };

        WingmanTab::RenderTiles({
            {"Kills", std::to_string(kills), KILL_COLOR},
            {"Wipes", std::to_string(wipes), Theme::WARNING_TEXT_COLOR},
            {"New Bests", std::to_string(new_bests), Theme::GOLD_COLOR},
            {"Fighting", clock(fighting), Theme::SILVER_COLOR},
            {"Downtime", clock((std::max)(night - fighting, std::int64_t{0})), Theme::COPPER_COLOR},
            {"Longest Break", clock(longest_break), Theme::COPPER_COLOR},
        });
    }

    /* The fastest of each boss and wing in the default and all groups */
    std::map<std::string, int> overall_bests()
    {
        auto overall = Settings::RaidBestTimes;
        for (const auto &[group, bests] : Settings::RaidGroupBestTimes)
        {
            for (const auto &[key, ms] : bests)
            {
                const auto [best, is_new] = overall.try_emplace(key, ms);
                best->second = (std::min)(best->second, ms);
            }
        }
        return overall;
    }

    /* The last kills of the selected group as a line, a falling one means that it gets faster */
    void render_history(const std::string &name)
    {
        auto &history = Settings::RaidKillHistory[Settings::RaidGroup];
        const auto found = history.find(name);
        if (found == history.end() || found->second.empty())
        {
            ImGui::TextDisabled("-");
            return;
        }
        const auto &kills = found->second;
        const auto position = ImGui::GetCursorScreenPos();
        const auto size = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetTextLineHeight());
        ImGui::Dummy(size);

        const auto [fastest, slowest] = std::ranges::minmax(kills);
        const auto range = static_cast<float>((std::max)(slowest - fastest, 1));
        const auto step = size.x / static_cast<float>((std::max)(kills.size() - 1, size_t{1}));
        const auto point = [&](const size_t index)
        {
            const auto height = static_cast<float>(kills[index] - fastest) / range;
            return ImVec2(position.x + step * static_cast<float>(index), position.y + size.y * (1.0f - height));
        };
        auto *draw_list = ImGui::GetWindowDrawList();
        const auto color = ImGui::GetColorU32(Theme::AccentColor());
        for (size_t index = 1; index < kills.size(); ++index)
            draw_list->AddLine(point(index - 1), point(index), color, Theme::Scaled(1.5f));
        draw_list->AddCircleFilled(point(kills.size() - 1), Theme::Scaled(2.5f), color);

        if (!ImGui::IsItemHovered())
            return;
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Latest kills first. Right-click to remove this history.");
        for (size_t index = 0; index < (std::min)(kills.size(), size_t{10}); ++index)
            ImGui::TextUnformatted(time_text(kills[kills.size() - 1 - index]).c_str());
        ImGui::EndTooltip();
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        {
            history.erase(found);
            Settings::Save(Globals::SettingsPath);
        }
    }

    /* A table of bests for each kind of content, only the one of the raids is open at first */
    void render_bests(std::map<std::string, int> &bests, const BossIds &ids)
    {
        const auto overall = overall_bests();
        const auto render_overall = [&overall](const std::string &key)
        {
            if (const auto best = overall.find(key); best != overall.end())
                ImGui::TextUnformatted(time_text(best->second).c_str());
            else
                ImGui::TextDisabled("-");
        };
        const auto begin_bests = [](const char *id)
        {
            if (!begin_table(id, 5))
                return false;
            ImGui::TableSetupColumn("Boss", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Overall", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(80.0f));
            const auto *group = Settings::RaidGroup.empty() ? "Default" : Settings::RaidGroup.c_str();
            ImGui::TableSetupColumn(group, ImGuiTableColumnFlags_WidthFixed, (std::max)(Theme::Scaled(80.0f), ImGui::CalcTextSize(group).x));
            ImGui::TableSetupColumn("Record", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(150.0f));
            ImGui::TableSetupColumn("History", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(110.0f));
            ImGui::TableHeadersRow();
            return true;
        };
        const auto boss_row = [&](const std::string &name, const ImVec4 &color)
        {
            WingmanTab::BeginGroupRow(color, 0.06f);
            ImGui::PushID(name.c_str());
            render_boss_icon(ids, name);
            ImGui::TextUnformatted(name.c_str());
            ImGui::TableNextColumn();
            render_overall(name);
            ImGui::TableNextColumn();
            render_best(bests, name);
            ImGui::TableNextColumn();
            render_record(ids, name, overall);
            ImGui::TableNextColumn();
            render_history(name);
            ImGui::PopID();
        };

        if (Theme::CollapsingHeader("Raid bests", ImGuiTreeNodeFlags_DefaultOpen) && begin_bests("RaidBests"))
        {
            for (size_t wing = 0; wing < WINGS.size(); ++wing)
            {
                const auto key = std::format("Wing {}", wing + 1);
                const auto &[wing_name, color] = RaidWings::WINGS[wing];
                WingmanTab::BeginGroupRow(color, 0.26f);
                ImGui::Text("W%d  %s", static_cast<int>(wing + 1), std::string{wing_name}.c_str());
                ImGui::TableNextColumn();
                render_overall(key);
                ImGui::TableNextColumn();
                ImGui::PushID(key.c_str());
                render_best(bests, key);
                ImGui::PopID();
                for (const auto &boss : WINGS[wing])
                    boss_row(boss, color);
            }
            ImGui::EndTable();
        }

        if (Theme::CollapsingHeader("Strike bests") && begin_bests("StrikeBests"))
        {
            for (const auto &[name, color, bosses] : STRIKE_GROUPS)
            {
                WingmanTab::BeginGroupRow(color, 0.26f);
                ImGui::TextUnformatted(name);
                for (const auto &boss : bosses)
                    boss_row(boss, color);
            }
            /* whatever else has a best */
            for (const auto &[key, ms] : overall)
            {
                if (!key.starts_with("Wing ") && !std::ranges::contains(all_bosses(), key))
                    boss_row(key, BossPictures::STRIKE_COLOR);
            }
            ImGui::EndTable();
        }

        if (Theme::CollapsingHeader("Fractal bests") && begin_bests("FractalBests"))
        {
            for (const auto &boss : FRACTAL_BOSSES)
                boss_row(boss, WingmanContent::FRACTALS.color);
            ImGui::EndTable();
        }
    }

    void select_group(const std::string &group)
    {
        Settings::RaidGroup = group;
        Settings::Save(Globals::SettingsPath);
    }

    /* Own groups such as a static, each with its own bests */
    void render_groups()
    {
        static char name[32] = {};
        static std::string confirmed_deletion;
        if (bests_of(Settings::RaidGroup) == nullptr)
            Settings::RaidGroup.clear();

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Group");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(150.0f));
        if (Theme::BeginCombo("##Group", Settings::RaidGroup.empty() ? "Default" : Settings::RaidGroup.c_str()))
        {
            if (ImGui::Selectable("Default", Settings::RaidGroup.empty()))
                select_group("");
            for (const auto &[group, bests] : Settings::RaidGroupBestTimes)
            {
                if (ImGui::Selectable(group.c_str(), group == Settings::RaidGroup))
                    select_group(group);
            }
            ImGui::EndCombo();
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(150.0f));
        ImGui::InputTextWithHint("##GroupName", "e.g. Static", name, sizeof(name));
        ImGui::SameLine();
        if (Theme::Button("Add Group") && name[0] != '\0' && std::string_view{name} != "Default")
        {
            Settings::RaidGroupBestTimes.try_emplace(name);
            select_group(name);
            name[0] = '\0';
        }

        if (Settings::RaidGroup.empty())
            return;
        ImGui::SameLine();
        const auto is_confirmed = confirmed_deletion == Settings::RaidGroup;
        if (Theme::Button(is_confirmed ? "Really Delete?###DeleteGroup" : "Delete###DeleteGroup") && is_confirmed)
        {
            Settings::RaidGroupBestTimes.erase(Settings::RaidGroup);
            Settings::RaidKillHistory.erase(Settings::RaidGroup);
            confirmed_deletion.clear();
            select_group("");
        }
        else if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            confirmed_deletion = ImGui::IsItemHovered() ? Settings::RaidGroup : "";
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
    const auto is_watched = IsRaidOrStrikeMap(map_id) || std::ranges::contains(FRACTAL_MAPS, map_id);
    if (is_watched)
        log_combat_flags(map_id);

    const auto lock = std::scoped_lock{mutex};
    const auto now = now_ms();
    const auto fight = tracker.Update(now, is_watched && Globals::IsInCombat());
    if (tracker.current.has_value() && is_watched && (visit.map_id != map_id || visit.group != Settings::RaidGroup))
        visit = Visit{.map_id = map_id, .start = tracker.current->start, .group = Settings::RaidGroup};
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
    if (Settings::ShowLivePace && tracker.current.has_value())
    {
        constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
        if (ImGui::Begin("##RaidTimerPace", nullptr, flags))
            render_pace(boss_ids());
        ImGui::End();
    }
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
    const auto ids = boss_ids();
    if (tracker.current.has_value())
        render_pace(ids);
    else
        ImGui::TextDisabled("The timer starts with the next fight in a raid, strike, or fractal.");

    render_groups();

    if (!recent.empty() && Theme::CollapsingHeader("Night summary", ImGuiTreeNodeFlags_DefaultOpen))
        render_summary();

    if (!recent.empty() && Theme::CollapsingHeader("Fights of this session", ImGuiTreeNodeFlags_DefaultOpen))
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

        if (begin_table("RaidFights", 3))
        {
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(70.0f));
            ImGui::TableSetupColumn("Boss", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            for (size_t index = 0; index < recent.size(); ++index)
            {
                auto &entry = recent[index];
                auto &fight = entry.fight;
                ImGui::PushID(static_cast<int>(index));
                WingmanTab::BeginGroupRow(fight.is_kill ? KILL_COLOR : Theme::WARNING_TEXT_COLOR, 0.06f);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(time_text(fight.end - fight.start).c_str());
                ImGui::TableNextColumn();
                render_boss_icon(ids, fight.boss);
                /* for a fight without a known boss */
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (Theme::BeginCombo("##Boss", fight.boss.empty() ? "Unknown boss" : fight.boss.c_str()))
                {
                    for (const auto &boss : all_bosses())
                    {
                        if (ImGui::Selectable(boss.c_str(), boss == fight.boss))
                        {
                            fight.boss = boss;
                            if (fight.is_kill)
                                count_kill(entry);
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::TableNextColumn();
                if (fight.is_kill)
                {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(KILL_COLOR, "Kill");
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
            ImGui::EndTable();
        }
    }

    render_bests(*bests_of(Settings::RaidGroup), ids);
}
