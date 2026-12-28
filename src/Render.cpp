#include <windows.h>

#include <shellapi.h>
#include <shlwapi.h>
#include <urlmon.h>
#include <wininet.h>

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "shlwapi.lib")

#include <DirectXMath.h>
#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <list>
#include <map>
#include <mutex>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "nlohmann/json.hpp"

#include "API.h"
#include "BossCards.h"
#include "BossPictures.h"
#include "BossWheel.h"
#include "CollectionSkinIDs.h"
#include "Constants.h"
#include "Conversions.h"
#include "Data.h"
#include "Fashion.h"
#include "FileDialog.h"
#include "GearDoctor.h"
#include "Icons.h"
#include "ItemIDs.h"
#include "Popup.h"
#include "Professions.h"
#include "RaidWings.h"
#include "Render.h"
#include "RenderUI.h"
#include "Settings.h"
#include "Shared.h"
#include "SquadNotes.h"
#include "SquadNotesSync.h"
#include "Types.h"
#include "Theme.h"
#include "TradeHistory.h"
#include "Trading.h"
#include "WingmanDeck.h"
#include "WingmanTab.h"

#ifdef GW2HB_WITH_GW2_RE
#include "gw2re/ui/BlockListExport.h"
#endif
#ifdef GW2HB_WITH_MEMORY_READER
#include "gw2re/ui/MemoryReaderPanel.h"
#endif

using json = nlohmann::json;

namespace
{
    constexpr std::array NON_BOSS_RAID_EVENTS = {
        "bandit_trio",
        "spirit_run",
        "escort",
        "river_of_souls",
        "statues_of_grenth",
        "gate",
        "camp",
    };

    struct StrikeEncounterDefinition
    {
        const char *id;
        const char *name;
    };

    constexpr std::array IBS_STRIKE_ENCOUNTERS = {
        StrikeEncounterDefinition{"icebrood_construct", "Shiverpeaks Pass"},
        StrikeEncounterDefinition{"fraenir_of_jormag", "Fraenir of Jormag"},
        StrikeEncounterDefinition{"voice_and_claw", "Voice of the Fallen and Claw of the Fallen"},
        StrikeEncounterDefinition{"whisper_of_jormag", "Whisper of Jormag"},
        StrikeEncounterDefinition{"boneskinner", "Boneskinner"},
        StrikeEncounterDefinition{"cold_war", "Cold War"},
    };

    constexpr std::array EOD_STRIKE_ENCOUNTERS = {
        StrikeEncounterDefinition{"mai_trin", "Aetherblade Hideout"},
        StrikeEncounterDefinition{"ankka", "Xunlai Jade Junkyard"},
        StrikeEncounterDefinition{"minister_li", "Kaineng Overlook"},
        StrikeEncounterDefinition{"the_dragonvoid", "Harvest Temple"},
    };

    constexpr std::array SOTO_STRIKE_ENCOUNTERS = {
        StrikeEncounterDefinition{"dagda", "Cosmic Observatory"},
        StrikeEncounterDefinition{"cerus", "Temple of Febe"},
    };

    constexpr std::array OTHER_STRIKE_ENCOUNTERS = {
        StrikeEncounterDefinition{"old_lions_court", "Old Lion's Court"},
        StrikeEncounterDefinition{"guardians_glade", "Guardian's Glade"},
    };

    constexpr std::array WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS = {
        IBS_STRIKE_ENCOUNTERS[0],
        IBS_STRIKE_ENCOUNTERS[1],
        IBS_STRIKE_ENCOUNTERS[2],
        IBS_STRIKE_ENCOUNTERS[3],
        IBS_STRIKE_ENCOUNTERS[4],
        IBS_STRIKE_ENCOUNTERS[5],
        EOD_STRIKE_ENCOUNTERS[0],
        EOD_STRIKE_ENCOUNTERS[1],
        EOD_STRIKE_ENCOUNTERS[2],
        EOD_STRIKE_ENCOUNTERS[3],
        SOTO_STRIKE_ENCOUNTERS[0],
        SOTO_STRIKE_ENCOUNTERS[1],
        OTHER_STRIKE_ENCOUNTERS[0],
        OTHER_STRIKE_ENCOUNTERS[1],
    };

    bool strike_encounter_id_matches(const std::string &event_id, const StrikeEncounterDefinition &encounter)
    {
        if (event_id == encounter.id)
            return true;
        return std::string(encounter.id) == "the_dragonvoid" && event_id == "dragonvoid";
    }

    template <std::size_t Size>
    bool contains_strike_encounter(const std::array<StrikeEncounterDefinition, Size> &encounters,
                                   const std::string &event_id)
    {
        return std::any_of(encounters.begin(), encounters.end(), [&](const StrikeEncounterDefinition &encounter)
                           { return strike_encounter_id_matches(event_id, encounter); });
    }

    bool is_weekly_strike_encounter(const std::string &event_id)
    {
        return contains_strike_encounter(IBS_STRIKE_ENCOUNTERS, event_id) ||
               contains_strike_encounter(EOD_STRIKE_ENCOUNTERS, event_id) ||
               contains_strike_encounter(SOTO_STRIKE_ENCOUNTERS, event_id) ||
               contains_strike_encounter(OTHER_STRIKE_ENCOUNTERS, event_id) ||
               event_id == "kela" || event_id == "vloxx";
    }

    bool parse_weekly_strike_achievement(const json &response, std::set<std::string> &cleared_events)
    {
        constexpr auto achievement_id = 9125;
        const json *progress = nullptr;

        /* the achievement is missing as long as no strike was done */
        if (response.is_object() && response.value("text", std::string{}) == "no such id")
        {
            cleared_events.clear();
            return true;
        }

        if (response.is_object() && response.value("id", 0) == achievement_id)
            progress = &response;
        else if (response.is_array())
        {
            const auto entry = std::find_if(response.begin(), response.end(), [](const json &candidate)
                                            { return candidate.value("id", 0) == achievement_id; });
            if (entry != response.end())
                progress = &*entry;
        }

        if (progress == nullptr)
            return false;

        cleared_events.clear();
        /* the bits are left out when all strikes are done */
        if (progress->value("done", false))
        {
            for (const auto &encounter : WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS)
                cleared_events.insert(encounter.id);
            return true;
        }

        for (const auto &bit : progress->value("bits", json::array()))
        {
            if (!bit.is_number_unsigned() && !bit.is_number_integer())
                continue;

            const auto index = bit.get<int>();
            if (index >= 0 && index < static_cast<int>(WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS.size()))
                cleared_events.insert(WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS[index].id);
        }
        return true;
    }

    constexpr std::array<const char *, static_cast<std::size_t>(DailyRaidBounty::Count)> DAILY_RAID_BOUNTY_NAMES = {
        "Shiverpeaks Pass",
        "Voice and Claw of the Fallen",
        "Fraenir of Jormag",
        "Gorseval",
        "Cairn",
        "Mursaat Overseer",
        "Aetherblade Hideout",
        "Cardinal Sabir",
        "Whisper of Jormag",
        "Vale Guardian",
        "Cosmic Observatory",
        "Cold War",
        "Boneskinner",
        "Sabetha",
        "Xunlai Jade Junkyard",
        "Temple of Febe",
        "Keep Construct",
        "Kela",
        "Slothasor",
        "Matthias",
        "Xera",
        "Samarog",
        "Conjured Amalgamate",
        "Twin Largos",
        "Decima",
        "Cardinal Adina",
        "Old Lion's Court",
        "Ura",
        "Kaineng Overlook",
        "Deimos",
        "Qadim",
        "Qadim the Peerless",
        "Soulless Horror",
        "Harvest Temple",
        "Dhuum",
        "Greer",
    };

    constexpr std::array BOSS_1_DAILY_ROTATION = {
        DailyRaidBounty::ShiverpeaksPass,
        DailyRaidBounty::VoiceAndClawOfTheFallen,
        DailyRaidBounty::FraenirOfJormag,
        DailyRaidBounty::Gorseval,
        DailyRaidBounty::Cairn,
        DailyRaidBounty::MursaatOverseer,
    };

    constexpr std::array BOSS_2_DAILY_ROTATION = {
        DailyRaidBounty::AetherbladeHideout,
        DailyRaidBounty::CardinalSabir,
        DailyRaidBounty::WhisperOfJormag,
        DailyRaidBounty::ValeGuardian,
        DailyRaidBounty::CosmicObservatory,
        DailyRaidBounty::ColdWar,
        DailyRaidBounty::Boneskinner,
        DailyRaidBounty::Sabetha,
        DailyRaidBounty::XunlaiJadeJunkyard,
        DailyRaidBounty::TempleOfFebe,
        DailyRaidBounty::KeepConstruct,
        DailyRaidBounty::Kela,
    };

    constexpr std::array BOSS_3_DAILY_ROTATION = {
        DailyRaidBounty::Slothasor,
        DailyRaidBounty::Matthias,
        DailyRaidBounty::Xera,
        DailyRaidBounty::Samarog,
        DailyRaidBounty::ConjuredAmalgamate,
        DailyRaidBounty::TwinLargos,
        DailyRaidBounty::Decima,
        DailyRaidBounty::CardinalAdina,
        DailyRaidBounty::OldLionsCourt,
        DailyRaidBounty::Ura,
        DailyRaidBounty::KainengOverlook,
        DailyRaidBounty::Deimos,
    };

    constexpr std::array BOSS_4_DAILY_ROTATION = {
        DailyRaidBounty::Qadim,
        DailyRaidBounty::QadimThePeerless,
        DailyRaidBounty::SoullessHorror,
        DailyRaidBounty::HarvestTemple,
        DailyRaidBounty::Dhuum,
        DailyRaidBounty::Greer,
    };

    constexpr const char *daily_raid_bounty_name(DailyRaidBounty bounty)
    {
        return DAILY_RAID_BOUNTY_NAMES[static_cast<std::size_t>(bounty)];
    }

    /* The bounties change at midnight UTC. */
    std::chrono::sys_days utc_today()
    {
        return std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now());
    }

    std::size_t daily_raid_rotation_index(const std::chrono::sys_days day)
    {
        constexpr auto anchor_date = std::chrono::sys_days{
            std::chrono::year{2026} / std::chrono::month{9} / std::chrono::day{17}};
        constexpr auto anchor_index = 8LL;
        constexpr auto cycle_length = static_cast<long long>(BOSS_2_DAILY_ROTATION.size());

        const auto elapsed_days = (day - anchor_date).count();
        const auto index = (elapsed_days + anchor_index) % cycle_length;
        return static_cast<std::size_t>(index < 0 ? index + cycle_length : index);
    }

    std::array<DailyRaidBounty, 4> daily_raid_bounties(const std::chrono::sys_days day)
    {
        const auto rotation_index = daily_raid_rotation_index(day);
        return {
            BOSS_1_DAILY_ROTATION[rotation_index % BOSS_1_DAILY_ROTATION.size()],
            BOSS_2_DAILY_ROTATION[rotation_index],
            BOSS_3_DAILY_ROTATION[rotation_index],
            BOSS_4_DAILY_ROTATION[rotation_index % BOSS_4_DAILY_ROTATION.size()],
        };
    }

    std::string normalized_raid_name(std::string value)
    {
        value.erase(std::remove_if(value.begin(), value.end(), [](const unsigned char c)
                                   { return !std::isalnum(c); }),
                    value.end());
        std::transform(value.begin(), value.end(), value.begin(), [](const unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return value;
    }

    bool raid_event_matches_bounty(const std::string &event_id, const DailyRaidBounty bounty)
    {
        if (normalized_raid_name(event_id) == normalized_raid_name(daily_raid_bounty_name(bounty)))
            return true;

        switch (bounty)
        {
        case DailyRaidBounty::ShiverpeaksPass:
            return event_id == "icebrood_construct";
        case DailyRaidBounty::VoiceAndClawOfTheFallen:
            return event_id == "voice_and_claw";
        case DailyRaidBounty::AetherbladeHideout:
            return event_id == "mai_trin";
        case DailyRaidBounty::CosmicObservatory:
            return event_id == "dagda";
        case DailyRaidBounty::XunlaiJadeJunkyard:
            return event_id == "ankka";
        case DailyRaidBounty::TempleOfFebe:
            return event_id == "cerus";
        case DailyRaidBounty::KainengOverlook:
            return event_id == "minister_li";
        case DailyRaidBounty::HarvestTemple:
            return event_id == "the_dragonvoid" || event_id == "dragonvoid";
        case DailyRaidBounty::Kela:
            return event_id == "guardians_glade";
        case DailyRaidBounty::Dhuum:
            return event_id == "voice_in_the_void";
        case DailyRaidBounty::CardinalAdina:
            return event_id == "adina";
        case DailyRaidBounty::CardinalSabir:
            return event_id == "sabir";
        default:
            return false;
        }
    }

    std::vector<std::string> squad_accounts()
    {
        std::vector<std::string> accounts;
        for (const auto &member : SquadNotes::CurrentSquad())
        {
            if (!member.account_name.empty())
                accounts.push_back(member.account_name);
        }
        return accounts;
    }

    bool is_strike(const DailyRaidBounty bounty)
    {
        return bounty == DailyRaidBounty::Kela ||
               std::ranges::any_of(WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS, [bounty](const StrikeEncounterDefinition &encounter)
                                   { return raid_event_matches_bounty(encounter.id, bounty); });
    }

    BossWheel::Category wheel_category(const DailyRaidBounty bounty)
    {
        const auto matches = [bounty](const StrikeEncounterDefinition &encounter)
        { return raid_event_matches_bounty(encounter.id, bounty); };
        if (std::ranges::any_of(IBS_STRIKE_ENCOUNTERS, matches))
            return BossWheel::Category::IbsStrike;
        if (std::ranges::any_of(EOD_STRIKE_ENCOUNTERS, matches))
            return BossWheel::Category::EodStrike;
        if (std::ranges::any_of(SOTO_STRIKE_ENCOUNTERS, matches))
            return BossWheel::Category::SotoStrike;
        return is_strike(bounty) ? BossWheel::Category::OtherStrike : BossWheel::Category::Raid;
    }

    bool has_challenge_mode(const DailyRaidBounty bounty)
    {
        switch (bounty)
        {
        case DailyRaidBounty::ShiverpeaksPass:
        case DailyRaidBounty::VoiceAndClawOfTheFallen:
        case DailyRaidBounty::FraenirOfJormag:
        case DailyRaidBounty::Gorseval:
        case DailyRaidBounty::WhisperOfJormag:
        case DailyRaidBounty::ValeGuardian:
        case DailyRaidBounty::ColdWar:
        case DailyRaidBounty::Boneskinner:
        case DailyRaidBounty::Sabetha:
        case DailyRaidBounty::Slothasor:
        case DailyRaidBounty::Matthias:
        case DailyRaidBounty::Xera:
            return false;
        default:
            return true;
        }
    }

    using Bounties = std::array<DailyRaidBounty, 4>;

    struct CopyState
    {
        bool is_image_requested = false;
        const char *status = "For Discord";
    };

    /* The image is copied as soon as its pictures are loaded, until then copy_image returns nothing. */
    template <typename GetText, typename CopyImage>
    void render_copy_buttons(CopyState &state, const GetText &get_text, const CopyImage &copy_image)
    {
        constexpr auto COPIED = "Copied! Paste it with Ctrl+V.";
        if (Theme::Button("Copy Text"))
        {
            ImGui::SetClipboardText(get_text().c_str());
            state = CopyState{false, COPIED};
        }
        ImGui::SameLine();
        if (Theme::Button("Copy Image"))
            state.is_image_requested = true;
        ImGui::SameLine();
        ImGui::TextDisabled("%s", state.is_image_requested ? "Loading the pictures..." : state.status);
        if (!state.is_image_requested)
            return;
        if (const std::optional<bool> is_copied = copy_image(); is_copied.has_value())
            state = CopyState{false, *is_copied ? COPIED : "The image could not be copied."};
    }

    /* Returns false as long as something is loading. */
    bool load_bosses(const Bounties &bounties, std::array<BossPictures::Boss, 4> &bosses)
    {
        auto is_complete = true;
        for (auto index = std::size_t{0}; index < bounties.size(); ++index)
        {
            bosses[index] = BossPictures::Boss{daily_raid_bounty_name(bounties[index]), is_strike(bounties[index])};
            is_complete = BossPictures::LoadArt(bosses[index]) && is_complete;
        }
        return is_complete;
    }

    void render_copy_today_buttons(const Bounties &bounties)
    {
        static CopyState state;
        const auto date = std::format("{:%A, %d %B %Y}", utc_today());
        const auto get_text = [&] // with the formatting of Discord
        {
            auto text = std::format("**Daily Raid Bounties** ({})\n", date);
            for (const auto bounty : bounties)
                text += std::format("- {} ({})\n", daily_raid_bounty_name(bounty), is_strike(bounty) ? "Strike" : "Raid");
            return text;
        };
        const auto copy_image = [&]() -> std::optional<bool>
        {
            auto content = BossPictures::Bounties{.date = date, .accent_color = Theme::AccentColor()};
            if (!load_bosses(bounties, content.bosses))
                return std::nullopt;
            return BossPictures::Copy(content);
        };
        render_copy_buttons(state, get_text, copy_image);
    }

    std::string short_date(const std::chrono::sys_days day)
    {
        return std::format("{} {:%b}", static_cast<unsigned>(std::chrono::year_month_day{day}.day()), day);
    }

    void render_copy_next_buttons(const std::vector<std::chrono::sys_days> &days)
    {
        static CopyState state;
        const auto dates = short_date(days.front()) + " - " + short_date(days.back());
        const auto get_text = [&] // with the formatting of Discord
        {
            auto text = std::format("**Daily Raid Bounties** ({})\n", dates);
            for (const auto day : days)
            {
                const auto bounties = daily_raid_bounties(day);
                text += std::format("- **{:%a}, {}:** {}, {}, {}, {}\n", day, short_date(day), daily_raid_bounty_name(bounties[0]), daily_raid_bounty_name(bounties[1]),
                                    daily_raid_bounty_name(bounties[2]), daily_raid_bounty_name(bounties[3]));
            }
            return text;
        };
        const auto copy_image = [&]() -> std::optional<bool>
        {
            auto content = BossPictures::Preview{.dates = dates, .accent_color = Theme::AccentColor()};
            auto is_complete = true;
            for (const auto day : days)
            {
                auto &shown = content.days.emplace_back(std::format("{:%a}", day), short_date(day));
                is_complete = load_bosses(daily_raid_bounties(day), shown.bosses) && is_complete;
            }
            if (!is_complete)
                return std::nullopt;
            return BossPictures::Copy(content);
        };
        render_copy_buttons(state, get_text, copy_image);
    }

    void render_next_bounties()
    {
        constexpr auto SHOWN_DAYS = 7;
        ImGui::SetNextItemOpen(false, ImGuiCond_Once);
        if (!Theme::CollapsingHeader("Raid Bounties of the Next 7 Days"))
            return;

        std::vector<std::chrono::sys_days> days;
        for (auto offset = 1; offset <= SHOWN_DAYS; ++offset)
            days.push_back(utc_today() + std::chrono::days{offset});

        ImGui::PushID("NextBounties");
        render_copy_next_buttons(days);
        if (ImGui::BeginTable("Days", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
        {
            ImGui::TableSetupColumn("Day", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Wed, 30 Sep").x);
            for (const auto *name : {"Boss 1", "Boss 2", "Boss 3", "Boss 4"})
                ImGui::TableSetupColumn(name, ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            for (const auto day : days)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(std::format("{:%a}, {}", day, short_date(day)).c_str());
                for (const auto bounty : daily_raid_bounties(day))
                {
                    ImGui::TableNextColumn();
                    ImGui::TextWrapped("%s", daily_raid_bounty_name(bounty));
                }
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
    }

    /* As in the daily bounties, the API has other names for some bosses. */
    std::string encounter_name(const std::string &event_id, const std::string &other_name)
    {
        for (auto index = 0; index < static_cast<int>(DailyRaidBounty::Count); ++index)
        {
            if (raid_event_matches_bounty(event_id, static_cast<DailyRaidBounty>(index)))
                return daily_raid_bounty_name(static_cast<DailyRaidBounty>(index));
        }
        return other_name;
    }

    BossCards::Card weekly_card(const std::string &event_id, const std::string &name, const bool is_done)
    {
        const auto is_today = std::ranges::any_of(daily_raid_bounties(utc_today()), [&event_id](const DailyRaidBounty bounty)
                                                  { return raid_event_matches_bounty(event_id, bounty); });
        return BossCards::Card{encounter_name(event_id, name), is_today ? "Today" : "", is_today ? Theme::GOLD_COLOR : ImVec4(0.5f, 0.55f, 0.65f, 0.6f), is_done};
    }

    Theme::Progress progress_of(const char *name, const std::vector<BossCards::Group> &groups, const ImVec4 &color)
    {
        auto progress = Theme::Progress{.name = name, .color = color};
        for (const auto &group : groups)
        {
            progress.done += static_cast<int>(std::ranges::count(group.cards, true, &BossCards::Card::is_done));
            progress.count += static_cast<int>(group.cards.size());
        }
        return progress;
    }

    /* Returns whether the section is open. */
    bool begin_weekly_section(const Theme::Progress &progress)
    {
        const auto &[name, done, count, color] = progress;
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentColor());
        const auto is_open = Theme::CollapsingHeader(std::format("{} (weekly reset) ({}/{})###{}", name, done, count, name).c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleColor();
        return is_open;
    }

    std::vector<BossCards::Card> bounty_cards(const std::set<std::string> &cleared_raid_events, const std::set<std::string> &cleared_strike_events)
    {
        std::vector<BossCards::Card> cards;
        for (const auto bounty : daily_raid_bounties(utc_today()))
        {
            const auto matches_bounty = [bounty](const std::string &event_id)
            { return raid_event_matches_bounty(event_id, bounty); };
            const auto is_cleared = std::ranges::any_of(cleared_raid_events, matches_bounty) || std::ranges::any_of(cleared_strike_events, matches_bounty);
            cards.push_back(BossCards::Card{daily_raid_bounty_name(bounty), is_strike(bounty) ? "Strike" : "Raid",
                                            is_strike(bounty) ? BossPictures::STRIKE_COLOR : BossPictures::RAID_COLOR, is_cleared});
        }
        return cards;
    }

    void render_daily_raid_rotations(const std::vector<BossCards::Card> &cards)
    {
        const auto current_bounties = daily_raid_bounties(utc_today());
        const auto &accent = Theme::AccentColor();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(accent, "Today's Raid Bounties (UTC reset)");
        ImGui::SameLine();
        render_copy_today_buttons(current_bounties);
        BossCards::Render(cards);
        ImGui::Spacing();

        render_next_bounties();

        ImGui::SetNextItemOpen(false, ImGuiCond_Once);
        if (!Theme::CollapsingHeader("Full Daily Raid Bounty Rotation"))
            return;

        if (!ImGui::BeginTable("DailyRaidBountyRotationTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
            return;

        ImGui::TableSetupColumn("Boss 1", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Boss 2", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Boss 3", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Boss 4", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        const auto render_cell = [&](const auto &rotation, std::size_t row, std::size_t column)
        {
            ImGui::TableNextColumn();
            if (row < rotation.size())
            {
                const auto selected = rotation[row] == current_bounties[column];
                const auto cleared = selected && cards[column].is_done;
                if (selected)
                    ImGui::PushStyleColor(ImGuiCol_Text, cleared ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f)
                                                               : ImVec4(1.0f, 0.85f, 0.4f, 1.0f));
                ImGui::TextWrapped("%zu. %sRaid Bounty: %s", row + 1,
                                   selected ? (cleared ? "[x] " : "[ ] ") : "",
                                   daily_raid_bounty_name(rotation[row]));
                if (selected)
                    ImGui::PopStyleColor();
            }
        };

        for (std::size_t row = 0; row < BOSS_2_DAILY_ROTATION.size(); ++row)
        {
            ImGui::TableNextRow();
            render_cell(BOSS_1_DAILY_ROTATION, row, 0);
            render_cell(BOSS_2_DAILY_ROTATION, row, 1);
            render_cell(BOSS_3_DAILY_ROTATION, row, 2);
            render_cell(BOSS_4_DAILY_ROTATION, row, 3);
        }

        ImGui::EndTable();
    }

    bool copied_name_popup_requested = false;
    auto copied_name_until = std::chrono::steady_clock::now();

    std::string get_url_for_request_id(const std::string &request_id)
    {
        static const std::map<std::string, std::string> url_map = {
            {"rare_gear_salvage", "https://wiki.guildwars2.com/wiki/Piece_of_Rare_Unidentified_Gear/Salvage_Rate"},
            {"gear_salvage", "https://wiki.guildwars2.com/wiki/Piece_of_Unidentified_Gear/Salvage_Rate"},
            {"common_gear_salvage", "https://wiki.guildwars2.com/wiki/Piece_of_Common_Unidentified_Gear/Salvage_Rate"},
            {"lodestone_forge", "https://fast.farming-community.eu/conversions/spirit-shard"},
            {"charm_brilliance_forge", "https://fast.farming-community.eu/conversions/spirit-shard/charm-of-brilliance"},
            {"krait_shield_craft", "https://wiki.guildwars2.com/wiki/Krait_Shell"},
            {"krait_trident_craft", "https://wiki.guildwars2.com/wiki/Krait_Trident"},
            {"krait_focus_craft", "https://wiki.guildwars2.com/wiki/Krait_Star"},
            {"thesis_on_masterful_malice", "https://wiki.guildwars2.com/wiki/Thesis_on_Masterful_Malice"},
            {"symbol_enh_forge", "https://fast.farming-community.eu/conversions/spirit-shard/symbol-of-enhancement"},
            {"scholar_rune", "https://wiki.guildwars2.com/wiki/Superior_Rune_of_the_Scholar"},
            {"guardian_rune", "https://wiki.guildwars2.com/wiki/Superior_Rune_of_the_Guardian"},
            {"dragonhunter_rune", "https://wiki.guildwars2.com/wiki/Superior_Rune_of_the_Dragonhunter"},
            {"relic_of_fireworks", "https://wiki.guildwars2.com/wiki/Relic_of_Fireworks"},
            {"relic_of_thief", "https://wiki.guildwars2.com/wiki/Relic_of_the_Thief"},
            {"relic_of_aristocracy", "https://wiki.guildwars2.com/wiki/Relic_of_the_Aristocracy"},
            {"hard_leather_strap", "https://fast.farming-community.eu/conversions/spirit-shard/charm-of-brilliance"},
            {"sigil_of_impact", "https://wiki.guildwars2.com/wiki/Superior_Sigil_of_Impact"},
            {"sigil_of_doom", "https://wiki.guildwars2.com/wiki/Superior_Sigil_of_Doom"},
            {"sigil_of_torment", "https://wiki.guildwars2.com/wiki/Superior_Sigil_of_Torment"},
            {"sigil_of_bursting", "https://wiki.guildwars2.com/wiki/Superior_Sigil_of_Bursting"},
            {"sigil_of_paralyzation", "https://wiki.guildwars2.com/wiki/Superior_Sigil_of_Paralyzation"}};

        auto it = url_map.find(request_id);
        return (it != url_map.end()) ? it->second : "";
    }

    void open_url_in_browser(const std::string &url)
    {
        if (!url.empty())
        {
            ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }

    std::string get_clean_category_name(const std::string &input, const bool skip_last_two)
    {
        auto view = input | std::views::transform(
                                [newWord = true](char c) mutable
                                {
                                    if (c == '_')
                                    {
                                        newWord = true;
                                        return ' ';
                                    }
                                    if (newWord)
                                    {
                                        newWord = false;
                                        return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                                    }
                                    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                                });

        if (skip_last_two)
            return {view.begin(), view.end() - 2};
        else
            return {view.begin(), view.end()};
    }

    void remove_substring(std::string &str, const std::string &sub)
    {
        size_t pos;
        while ((pos = str.find(sub)) != std::string::npos)
        {
            str.erase(pos, sub.size());
        }
    }

    std::string get_tooltip_for_request(const std::string &request_id, const Data &data)
    {
        const auto it = data.api_string_data.find(request_id);
        if (it == data.api_string_data.end())
            return {};

        const auto it2 = std::find_if(it->second.begin(), it->second.end(), [](const auto &entry)
                                      { return entry.first == "tooltip_str"; });
        return (it2 == it->second.end()) ? std::string{} : it2->second;
    }

    void sort_rows_for_request(std::vector<std::pair<std::string, Price>> &rows, const std::string &request_id)
    {
        const auto to_total_copper = [](const Price &price) -> long long
        {
            return static_cast<long long>(price.gold) * 10000LL + static_cast<long long>(price.silver) * 100LL + price.copper;
        };

        std::stable_sort(rows.begin(), rows.end(), [&](const auto &lhs, const auto &rhs)
                         {
                             const auto lhs_total = to_total_copper(lhs.second);
                             const auto rhs_total = to_total_copper(rhs.second);
                             if (lhs_total == rhs_total)
                                 return lhs.first < rhs.first;

                             return lhs_total < rhs_total; });
    }

    void add_row(const std::string &name, const Price &price, const std::string &tooltip = "")
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (const auto color = Theme::ChangeColor(ImGui::GetID(name.c_str()), price.gold * 10000LL + price.silver * 100LL + price.copper))
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, *color);
        ImGui::Text(name.c_str());
        if (ImGui::IsItemHovered() && !tooltip.empty())
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(tooltip.c_str());
            ImGui::EndTooltip();
        }
        ImGui::TableNextColumn();
        ImGui::TextColored(Theme::GOLD_COLOR, "%d", price.gold);
        ImGui::TableNextColumn();
        ImGui::TextColored(Theme::SILVER_COLOR, "%d", price.silver);
        ImGui::TableNextColumn();
        ImGui::TextColored(Theme::COPPER_COLOR, "%d", price.copper);
    }

    void render_appearance_settings()
    {
        const auto begin_combo = [](const char *label, const std::string &preview)
        {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(Theme::Scaled(90.0f));
            ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
            return Theme::BeginCombo((std::string("##") + label).c_str(), preview.c_str());
        };

        if (begin_combo("Theme", Settings::ThemeName))
        {
            for (const auto *name : Theme::Names())
            {
                if (ImGui::Selectable(name, Settings::ThemeName == name))
                {
                    Settings::ThemeName = name;
                    Settings::Save(Globals::SettingsPath);
                }
            }
            ImGui::EndCombo();
        }

        const auto percent_text = [](const int percent)
        { return std::to_string(percent) + "%"; };
        if (begin_combo("Font Size", percent_text(Settings::FontSizePercent)))
        {
            for (auto percent = Theme::MIN_FONT_SIZE_PERCENT; percent <= Theme::MAX_FONT_SIZE_PERCENT; percent += 10)
            {
                if (ImGui::Selectable(percent_text(percent).c_str(), Settings::FontSizePercent == percent))
                {
                    Settings::FontSizePercent = percent;
                    Settings::Save(Globals::SettingsPath);
                }
            }
            ImGui::EndCombo();
        }
    }

    void render_character_name(const CharacterInfo &info)
    {
        const auto *profession = Professions::Find(info.profession);
        ImGui::TextColored(profession != nullptr ? profession->color : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", info.name.c_str());
    }

    void render_api_keys()
    {
        static char main_key[256] = {};
        static char new_label[64] = {};
        static char new_key[256] = {};
        static auto initialized = false;
        if (!initialized)
        {
            strncpy_s(main_key, Settings::APIKey.c_str(), _TRUNCATE);
            initialized = true;
        }

        const auto key_flags = Settings::ShowAPIKeys ? ImGuiInputTextFlags_None : ImGuiInputTextFlags_Password;
#ifdef PUBLIC_COMPILE
        ImGui::TextDisabled("API keys: \"Main\" is used in all tabs, the others in Completions and Characters.");
#else
        ImGui::TextDisabled("API keys: \"Main\" is used in all tabs, the others in Orders, Completions and Characters.");
#endif

        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (ImGui::BeginTable("APIKeysTable", 3, flags))
        {
            ImGui::TableSetupColumn("Account", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(150.0f));
            ImGui::TableSetupColumn("API Key", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("##Action", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Remove").x + ImGui::GetStyle().FramePadding.x * 2.0f);
            ImGui::TableHeadersRow();

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Main");
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##MainKey", "No API key set", main_key, sizeof(main_key), key_flags);
            ImGui::TableNextColumn();
            if (Theme::Button("Save", ImVec2(-FLT_MIN, 0.0f)))
            {
                Settings::APIKey = main_key;
                Settings::Save(Globals::SettingsPath);
            }

            auto remove_index = -1;
            for (auto i = 0; i < static_cast<int>(Settings::SecondaryAPIKeys.size()); ++i)
            {
                auto &account = Settings::SecondaryAPIKeys[i];
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(account.name.c_str());
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::InputText("##Key", account.api_key.data(), account.api_key.size() + 1, key_flags | ImGuiInputTextFlags_ReadOnly);
                ImGui::TableNextColumn();
                if (Theme::Button("Remove", ImVec2(-FLT_MIN, 0.0f)))
                    remove_index = i;
                ImGui::PopID();
            }

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##NewLabel", "Account name", new_label, sizeof(new_label));
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##NewKey", "API key of another account", new_key, sizeof(new_key), key_flags);
            ImGui::TableNextColumn();
            if (Theme::Button("Add", ImVec2(-FLT_MIN, 0.0f)) && new_key[0] != '\0')
            {
                const auto label = new_label[0] != '\0'
                                       ? std::string(new_label)
                                       : "Account " + std::to_string(Settings::SecondaryAPIKeys.size() + 1);
                Settings::SecondaryAPIKeys.push_back(SecondaryAccount{label, new_key});
                Settings::Save(Globals::SettingsPath);
                new_label[0] = '\0';
                new_key[0] = '\0';
            }
            ImGui::EndTable();

            if (remove_index != -1)
            {
                Settings::SecondaryAPIKeys.erase(Settings::SecondaryAPIKeys.begin() + remove_index);
                Settings::Save(Globals::SettingsPath);
            }
        }

        if (Theme::Checkbox("Show API Keys", &Settings::ShowAPIKeys))
            Settings::Save(Globals::SettingsPath);
    }

    Price copper_to_price(int copper)
    {
        const auto negative = copper < 0;
        const auto abs_copper = std::abs(copper);

        auto price = Price{
            .copper = abs_copper % 100,
            .silver = (abs_copper % 10000) / 100,
            .gold = abs_copper / 10000,
        };

        if (negative)
        {
            price.gold = -price.gold;
            price.silver = -price.silver;
            price.copper = -price.copper;
        }

        return price;
    }

    void render_collection_price(const long long copper, const std::optional<ImVec4> &color = std::nullopt)
    {
        Theme::CoinText(copper, {.color = color, .show_silver = Settings::ShowCollectionPriceSilver, .show_copper = Settings::ShowCollectionPriceCopper});
    }

    void render_price_difference(const long long copper, const std::optional<ImVec4> &color = std::nullopt)
    {
        Theme::CoinText(copper, {.color = color, .with_sign = true, .show_silver = false, .show_copper = false});
    }

    /* Continues the current line. */
    void render_price_summary(const long long buy_order, const long long instant_buy)
    {
        const auto render_label = [](const char *label)
        {
            ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
            ImGui::TextDisabled("%s", label);
            ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
        };
        render_label("Order");
        render_collection_price(buy_order);
        render_label("Insta");
        render_collection_price(instant_buy);
        render_label("Diff");
        render_price_difference(instant_buy - buy_order);
    }

    void add_needed_row(LockedCollection &collection, NeededRow row)
    {
        collection.total_buy_order += row.buy_order;
        collection.total_instant_buy += row.instant_buy;
        collection.has_any_price = collection.total_instant_buy > 0 || collection.total_buy_order > 0;
        collection.rows.push_back(std::move(row));
    }

    /* the mini collections of the game, all other achievements with minis are quests or events */
    constexpr auto MINI_COLLECTIONS_URL = L"https://api.guildwars2.com/v2/achievements?lang=en&ids=1707,1708,1709,3914,4065,4161,4340,4656,"
                                          L"4811,6028,6571,8048,8437,8745,8836,9479";

    std::map<int, std::string> parse_mini_collections(const std::string &response)
    {
        std::map<int, std::string> collection_names;
        try
        {
            for (const auto &collection : json::parse(response))
            {
                auto name = collection.value("name", std::string{});
                /* the font has no em dash */
                if (const auto dash = name.find("\xE2\x80\x94"); dash != std::string::npos)
                    name.replace(dash, 3, ": ");

                for (const auto &bit : collection.value("bits", json::array()))
                {
                    if (bit.value("type", std::string{}) == "Minipet")
                        collection_names[bit.value("id", 0)] = name;
                }
            }
        }
        catch (const std::exception &)
        {
            /* the minis are listed without their collections then */
        }
        return collection_names;
    }

    const auto FRIEND_NOTE_COLOR = ImVec4(0.6f, 0.85f, 0.7f, 1.0f);
    std::vector<const decltype(CollectionSkins::COLLECTIONS) *> shown_collections()
    {
        if (Settings::ShowOtherCollections)
            return {&CollectionSkins::COLLECTIONS, &CollectionSkins::OTHER_COLLECTIONS, &CollectionSkins::ARMOR_COLLECTIONS};
        return {&CollectionSkins::COLLECTIONS};
    }

    bool is_open_collection(const std::string &name)
    {
        return Settings::FinishedCollections.count(name) == 0 && Settings::SkippedCollections.count(name) == 0;
    }

    /* IDs and names of the items on the trading post that unlock the skin */
    std::vector<std::pair<int, std::string>> items_with_skin(const int skin_id, const std::string &skin_name)
    {
        if (const auto item = CollectionSkins::SKIN_TO_ITEM.find(skin_id); item != CollectionSkins::SKIN_TO_ITEM.end())
            return {{item->second, skin_name}};

        std::vector<std::pair<int, std::string>> items;
        for (const auto &item : std::ranges::equal_range(CollectionSkins::OTHER_SKIN_ITEMS, skin_id, {}, &CollectionSkins::SkinItem::skin_id))
            items.emplace_back(item.item_id, item.name);
        return items;
    }

    const auto WEAPONS_SECTION_COLOR = ImVec4(0.55f, 0.36f, 0.10f, 1.0f);
    const auto OTHER_WEAPONS_SECTION_COLOR = ImVec4(0.34f, 0.24f, 0.54f, 1.0f);
    const auto ARMOR_SECTION_COLOR = ImVec4(0.17f, 0.34f, 0.62f, 1.0f);
    const auto MINIS_SECTION_COLOR = ImVec4(0.12f, 0.42f, 0.42f, 1.0f);
    const auto DYES_SECTION_COLOR = ImVec4(0.52f, 0.20f, 0.38f, 1.0f);

    void render_friend_notes(const std::vector<FriendNote> &friend_notes)
    {
        for (const auto &[friend_name, entry] : friend_notes)
        {
            auto heading = std::format("{} (seen {}x", friend_name, entry.times_seen);
            if (!entry.last_seen.empty())
                heading += ", last " + entry.last_seen;
            ImGui::Spacing();
            ImGui::TextColored(FRIEND_NOTE_COLOR, "%s)", heading.c_str());
            if (!entry.note.empty())
                ImGui::TextUnformatted(entry.note.c_str());
        }
    }

    bool render_section_header(const std::string &label, const ImVec4 &color, const ImGuiTreeNodeFlags flags = 0)
    {
        const auto hovered_color = ImVec4(color.x + 0.08f, color.y + 0.08f, color.z + 0.08f, color.w);
        ImGui::PushStyleColor(ImGuiCol_Header, color);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, hovered_color);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, hovered_color);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 6.0f));
        const auto open = Theme::CollapsingHeader(label.c_str(), flags);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        return open;
    }

    void render_friend_name(const FriendNote &friend_note)
    {
        ImGui::TextColored(FRIEND_NOTE_COLOR, "%s", friend_note.friend_name.c_str());
        if (ImGui::IsItemHovered() && !friend_note.entry.last_seen.empty())
            ImGui::SetTooltip("Last seen: %s\nLast character: %s", friend_note.entry.last_seen.c_str(), friend_note.entry.last_character.c_str());
    }

    /* The rows of all people who know the same account share one background. */
    void next_note_row(const int account_index)
    {
        ImGui::TableNextRow();
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(account_index % 2 == 0 ? ImGuiCol_TableRowBg : ImGuiCol_TableRowBgAlt));
    }

    std::string to_lower(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return value;
    }

    /* The name, the own note, or the one of a friend contains the lower case filter. */
    bool matches_note_filter(const std::string &account_name, const AccountNote &own, const std::vector<FriendNote> &friends, const std::string &filter)
    {
        const auto contains = [&filter](const std::string &text)
        { return to_lower(text).find(filter) != std::string::npos; };
        return filter.empty() || contains(account_name) || contains(own.note) ||
               std::ranges::any_of(friends, [&](const FriendNote &friend_note)
                                   { return contains(friend_note.entry.note); });
    }

    /* The flag comes from the block list of the game, the text also marks notes added before there was one. */
    bool is_blocked(const AccountNote &entry)
    {
        return entry.blocked || entry.note.starts_with("Blocked");
    }

    /* Nothing but the "Blocked" that is added automatically. A nickname from the block list counts as a comment. */
    bool is_without_comment(const std::string &note)
    {
        const auto first = note.find_first_not_of(" \t\r\n");
        return first == std::string::npos || note.substr(first, note.find_last_not_of(" \t\r\n") - first + 1) == "Blocked";
    }

    std::chrono::sys_seconds last_daily_reset(const std::chrono::sys_seconds time)
    {
        return std::chrono::floor<std::chrono::days>(time);
    }

    /* Raids, strikes and the Wizard's Vault reset on Monday at 07:30 UTC. */
    std::chrono::sys_seconds last_weekly_reset(const std::chrono::sys_seconds time)
    {
        constexpr auto reset_time = std::chrono::hours{7} + std::chrono::minutes{30};
        const auto day = std::chrono::floor<std::chrono::days>(time - reset_time);
        return day - (std::chrono::weekday{day} - std::chrono::Monday) + reset_time;
    }

    void remove_outdated_completions(CompletionCache &cache, const std::chrono::sys_seconds now)
    {
        const auto refreshed = std::chrono::sys_seconds{std::chrono::seconds{cache.refreshed}};
        if (refreshed < last_weekly_reset(now))
        {
            cache.cleared_raid_events.clear();
            cache.cleared_strike_events.clear();
            cache.wizard_vault_weekly.clear();
        }
        if (refreshed < last_daily_reset(now))
        {
            cache.cleared_dungeon_paths.clear();
            cache.killed_world_bosses.clear();
        }
    }

    /* Like "2d 5h" or "5h 12m" */
    std::string short_duration(const std::chrono::seconds duration)
    {
        const auto days = std::chrono::duration_cast<std::chrono::days>(duration);
        const auto hours = std::chrono::duration_cast<std::chrono::hours>(duration - days);
        const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(duration - days - hours);
        return days.count() > 0 ? std::format("{}d {}h", days.count(), hours.count()) : std::format("{}h {}m", hours.count(), minutes.count());
    }

    void render_reset_times(const std::chrono::sys_seconds now)
    {
        const auto render_time = [](const char *label, const std::chrono::seconds duration)
        {
            ImGui::TextDisabled("%s", label);
            ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
            ImGui::TextColored(duration < std::chrono::hours{3} ? ImVec4(1.0f, 0.6f, 0.2f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", short_duration(duration).c_str());
        };
        ImGui::AlignTextToFramePadding();
        render_time("Daily reset in", last_daily_reset(now) + std::chrono::days{1} - now);
        ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
        render_time("Weekly reset in", last_weekly_reset(now) + std::chrono::weeks{1} - now);
    }

    /* With the formatting of Discord, empty if everything is done */
    std::string open_bosses_text(const std::vector<BossCards::Group> &groups)
    {
        std::string text;
        for (const auto &group : groups)
        {
            std::string names;
            for (const auto &card : group.cards)
            {
                if (!card.is_done)
                    names += (names.empty() ? "" : ", ") + card.name;
            }
            if (!names.empty())
                text += std::format("- **{}:** {}\n", group.name, names);
        }
        return text;
    }

    void render_copy_open_bosses_button(const std::vector<BossCards::Group> &raids, const std::vector<BossCards::Group> &strikes)
    {
        static std::optional<std::chrono::steady_clock::time_point> copied_time;
        if (Theme::Button("Copy Open Bosses"))
        {
            const auto text = open_bosses_text(raids) + open_bosses_text(strikes);
            ImGui::SetClipboardText(text.empty() ? "All raids and strikes are done this week." : ("**Open Bosses This Week**\n" + text).c_str());
            copied_time = std::chrono::steady_clock::now();
        }
        ImGui::SameLine();
        const auto is_copied = copied_time.has_value() && std::chrono::steady_clock::now() - *copied_time < std::chrono::seconds{3};
        ImGui::TextDisabled(is_copied ? "Copied! Paste it with Ctrl+V." : "For Discord");
    }

    using AccountKeys = std::vector<std::pair<std::string, std::string>>; // name and API key

    /* main account first, then any secondary keys the user added in Settings */
    AccountKeys linked_accounts()
    {
        AccountKeys accounts;
        accounts.emplace_back("Main", Settings::APIKey);
        for (const auto &account : Settings::SecondaryAPIKeys)
            accounts.emplace_back(account.name, account.api_key);
        return accounts;
    }

    /* The main account, and the others if they have popups, too */
    AccountKeys order_popup_accounts()
    {
        auto accounts = linked_accounts();
        if (!Settings::OrderPopupsForAllAccounts)
            accounts.resize(1);
        std::set<std::string> keys; // only once per key
        std::erase_if(accounts, [&keys](const auto &account)
                      { return account.second.empty() || !keys.insert(account.second).second; });
        return accounts;
    }

    void render_account_picker(const char *id, const AccountKeys &accounts, int &selected_index)
    {
        ImGui::TextUnformatted("Account");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(200.0f));
        if (!Theme::BeginCombo(id, accounts[selected_index].first.c_str()))
            return;

        for (auto index = 0; index < static_cast<int>(accounts.size()); ++index)
        {
            ImGui::PushID(index);
            const auto is_selected = selected_index == index;
            if (ImGui::Selectable(accounts[index].first.c_str(), is_selected))
                selected_index = index;
            if (is_selected)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    /* The clears of this week of all accounts. Returns the index of an account that was clicked. */
    std::optional<int> render_accounts_overview(const AccountKeys &accounts, const int selected_index, const std::chrono::sys_seconds now, const auto &counts_as_raid)
    {
        if (accounts.size() < 2 || !Theme::CollapsingHeader("All Accounts", ImGuiTreeNodeFlags_DefaultOpen))
            return std::nullopt;

        const auto column_count = static_cast<int>(RaidWings::WINGS.size()) + 4;
        const auto is_narrow = ImGui::GetContentRegionAvail().x < Theme::Scaled(720.0f);
        if (!ImGui::BeginTable(is_narrow ? "AccountsOverviewTable" : "WideAccountsOverviewTable", column_count, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Hideable))
            return std::nullopt;

        ImGui::TableSetupColumn("Account", ImGuiTableColumnFlags_WidthStretch);
        for (auto wing = std::size_t{1}; wing <= RaidWings::WINGS.size(); ++wing)
            ImGui::TableSetupColumn(std::format("W{}", wing).c_str(), ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(32.0f));
        ImGui::TableSetupColumn("Strikes", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(50.0f));
        ImGui::TableSetupColumn("Vault", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(45.0f));
        ImGui::TableSetupColumn("Updated", ImGuiTableColumnFlags_WidthFixed | (is_narrow ? ImGuiTableColumnFlags_DefaultHide : 0), Theme::Scaled(90.0f));
        ImGui::TableHeadersRow();

        const auto render_count = [](const std::ptrdiff_t done, const std::ptrdiff_t count)
        {
            ImGui::TableNextColumn();
            if (count == 0)
            {
                ImGui::TextDisabled("-");
                return;
            }
            const auto color = done >= count ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : done > 0 ? ImVec4(1.0f, 0.85f, 0.4f, 1.0f)
                                                                                         : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
            ImGui::TextColored(color, "%d/%d", static_cast<int>(done), static_cast<int>(count));
        };

        std::optional<int> clicked_index;
        for (auto index = 0; index < static_cast<int>(accounts.size()); ++index)
        {
            const auto &[name, api_key] = accounts[index];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(index);
            if (ImGui::Selectable(name.empty() ? "?" : name.c_str(), index == selected_index))
                clicked_index = index;
            const auto is_name_hovered = ImGui::IsItemHovered();
            ImGui::PopID();

            const auto cached = Settings::CompletionCaches.find(api_key);
            if (api_key.empty() || cached == Settings::CompletionCaches.end())
            {
                for (auto column = 1; column < column_count - 1; ++column)
                    render_count(0, 0);
                ImGui::TableNextColumn();
                ImGui::TextDisabled(api_key.empty() ? "No API key" : "Never");
                continue;
            }

            const auto &cache = cached->second;
            const auto refreshed = std::chrono::sys_seconds{std::chrono::seconds{cache.refreshed}};
            const auto is_this_week = refreshed >= last_weekly_reset(now); // otherwise nothing is known to be done
            const auto updated = is_this_week ? short_duration(now - refreshed) + " ago" : "Before reset";
            if (is_name_hovered)
                ImGui::SetTooltip("Updated: %s", updated.c_str());
            for (auto wing = std::size_t{0}; wing < RaidWings::WINGS.size(); ++wing)
            {
                if (wing >= cache.raid_wings.size())
                {
                    render_count(0, 0);
                    continue;
                }
                auto counted_events = cache.raid_wings[wing].events | std::views::filter(counts_as_raid);
                const auto is_cleared = [&](const RaidEvent &event)
                { return is_this_week && cache.cleared_raid_events.contains(event.id); };
                render_count(std::ranges::count_if(counted_events, is_cleared), std::ranges::distance(counted_events));
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", RaidWings::WINGS[wing].name);
            }

            const auto is_strike_done = [&](const StrikeEncounterDefinition &encounter)
            {
                return is_this_week && std::ranges::any_of(cache.cleared_strike_events, [&encounter](const std::string &event_id)
                                                           { return strike_encounter_id_matches(event_id, encounter); });
            };
            render_count(std::ranges::count_if(WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS, is_strike_done), std::ssize(WEEKLY_STRIKE_ACHIEVEMENT_ENCOUNTERS));

            const auto is_objective_done = [](const WizardVaultObjective &objective)
            { return objective.progress_complete > 0 && objective.progress_current >= objective.progress_complete; };
            render_count(is_this_week ? std::ranges::count_if(cache.wizard_vault_weekly, is_objective_done) : 0,
                         is_this_week ? std::ssize(cache.wizard_vault_weekly) : 0);

            ImGui::TableNextColumn();
            ImGui::TextColored(is_this_week ? Theme::MUTED_TEXT_COLOR : ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "%s", updated.c_str());
        }
        ImGui::EndTable();
        return clicked_index;
    }

    /* The buttons to refresh the selected account or all of them. The accounts are requested one after another. */
    void queue_account_refresh(const AccountKeys &accounts, const int selected_index, const bool requested,
                               AccountKeys &queue, std::set<std::string> &failed_accounts)
    {
        const auto refresh = Theme::Button("Refresh");
        auto refresh_all = false;
        if (accounts.size() > 1)
        {
            ImGui::SameLine();
            refresh_all = Theme::Button("Refresh All Accounts");
        }
        if ((!refresh && !refresh_all) || requested || !queue.empty())
            return;

        failed_accounts.clear();
        queue = refresh_all ? accounts : AccountKeys{accounts[selected_index]};
        std::erase_if(queue, [](const auto &account)
                      { return account.second.empty(); });
    }

    void render_refresh_progress(const AccountKeys &queue)
    {
        if (queue.empty())
            ImGui::TextUnformatted("Loading...");
        else
            ImGui::Text("Loading... (%zu more accounts)", queue.size());
    }

    void render_failed_accounts(const std::set<std::string> &failed_accounts)
    {
        if (failed_accounts.empty())
            return;

        std::string names;
        for (const auto &name : failed_accounts)
            names += (names.empty() ? "" : ", ") + name;
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Could not be fully refreshed: %s", names.c_str());
    }

    /* The API does not mark infinite tools, but they are the only rare ones without a level requirement, except for the
       Black Lion tools with limited charges. */
    bool is_infinite_gathering_tool(const json &item)
    {
        constexpr std::array BLACK_LION_TOOLS = {20324, 20325, 20326};
        return item.value("type", std::string{}) == "Gathering" && item.value("rarity", std::string{}) == "Rare" &&
               item.value("level", 0) == 0 &&
               std::ranges::find(BLACK_LION_TOOLS, item.value("id", 0)) == BLACK_LION_TOOLS.end();
    }

    /* Ends the table and keeps its column names visible while the window around it scrolls past them. */
    void end_table_with_pinned_header()
    {
        const auto *table = ImGui::GetCurrentContext()->CurrentTable;
        ImGui::EndTable();

        const auto &visible = ImGui::GetCurrentWindow()->InnerClipRect;
        const auto padding = ImGui::GetStyle().CellPadding.y;
        const auto bottom = visible.Min.y + ImGui::GetTextLineHeight() + padding * 2.0f;
        if (table->OuterRect.Min.y >= visible.Min.y || table->OuterRect.Max.y <= bottom)
            return;

        const auto header_min = ImVec2(table->OuterRect.Min.x, visible.Min.y);
        const auto header_max = ImVec2(table->OuterRect.Max.x, bottom);
        auto background = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        background.w = 1.0f;
        auto *draw_list = table->InnerWindow->DrawList;
        draw_list->PushClipRect(header_min, header_max);
        draw_list->AddRectFilled(header_min, header_max, ImGui::GetColorU32(background));
        draw_list->AddRectFilled(header_min, header_max, ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
        for (auto column = 0; column < table->ColumnsCount; ++column)
            draw_list->AddText(ImVec2(table->Columns[column].WorkMinX, visible.Min.y + padding), ImGui::GetColorU32(ImGuiCol_Text),
                               ImGui::TableGetColumnName(table, column));
        draw_list->PopClipRect();
    }

    std::string own_account_name()
    {
        const auto *rtapi = Globals::RTAPIData;
        if (rtapi == nullptr || rtapi->GameBuild == 0)
            return {};

        return std::string(rtapi->AccountName, strnlen_s(rtapi->AccountName, sizeof(rtapi->AccountName)));
    }

    std::string own_squad_notes_name()
    {
        return Settings::SquadNotesName.empty() ? own_account_name() : Settings::SquadNotesName;
    }

    void ensure_squad_notes_id()
    {
        if (!Settings::SquadNotesId.empty())
            return;

        Settings::SquadNotesId = SquadNotes::CreateId();
        Settings::Save(Globals::SettingsPath);
    }

    bool is_ready(const std::future<std::string> &future)
    {
        return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    bool render_price_threshold_input(const char *label, const char *id, int &total_copper)
    {
        auto price = copper_to_price(total_copper);
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::PushID(id);

        auto changed = false;
        ImGui::SetNextItemWidth(Theme::Scaled(58.0f));
        changed |= ImGui::InputInt("##Gold", &price.gold, 0, 0, ImGuiInputTextFlags_CharsDecimal);
        Theme::Coin(Theme::GOLD_COLOR);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(42.0f));
        changed |= ImGui::InputInt("##Silver", &price.silver, 0, 0, ImGuiInputTextFlags_CharsDecimal);
        Theme::Coin(Theme::SILVER_COLOR);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(42.0f));
        changed |= ImGui::InputInt("##Copper", &price.copper, 0, 0, ImGuiInputTextFlags_CharsDecimal);
        Theme::Coin(Theme::COPPER_COLOR);

        if (changed)
        {
            price.gold = std::clamp(price.gold, 0, 200000);
            price.silver = std::clamp(price.silver, 0, 99);
            price.copper = std::clamp(price.copper, 0, 99);
            total_copper = price.gold * 10000 + price.silver * 100 + price.copper;
        }

        ImGui::PopID();
        return changed;
    }

    constexpr auto POPUP_START_Y = 10.0f;

    float seconds_since(const std::chrono::steady_clock::time_point time)
    {
        return std::chrono::duration<float>(std::chrono::steady_clock::now() - time).count();
    }

    void render_popup_price(const char *label, const long long copper)
    {
        ImGui::TextDisabled("%s", label);
        ImGui::SameLine(0.0f, Theme::Scaled(6.0f));
        Theme::CoinText(copper);
    }

    /* Moves the pending ones to the visible ones, unless they have to wait for the end of a fight. */
    template <typename Notification>
    void show_pending_notifications(std::vector<Notification> &pending, std::vector<Notification> &visible)
    {
        /* visible ones count as shown, so they don't come back after the fight */
        if (Settings::HideNotificationsInCombat && Globals::IsInCombat())
        {
            visible.clear();
            return;
        }

        for (auto &notification : pending)
        {
            notification.created_at = std::chrono::steady_clock::now();
            visible.push_back(std::move(notification));
        }
        pending.clear();
    }

    /* with the name of the account if it is not the main one */
    std::string order_popup_title(const char *title, const std::string &account)
    {
        return account.empty() ? title : std::format("{} ({})", title, account);
    }

    /* How much gold is on the trading post */
    void render_my_orders_summary(const MyOrders &orders)
    {
        const auto total_of = [](const std::vector<MyOrderEntry> &entries)
        {
            auto total = 0LL;
            for (const auto &order : entries)
                total += static_cast<long long>(order.my_price) * order.quantity;
            return total;
        };
        const auto buy_total = total_of(orders.buys) + total_of(orders.buys_current);
        const auto sell_total = total_of(orders.sells) + total_of(orders.sells_current);

        ImGui::TextDisabled("In Buy Orders");
        ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
        Theme::CoinText(buy_total);
        ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
        ImGui::TextDisabled("When Everything Is Sold");
        ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
        Theme::CoinText(sell_total * 90 / 100);
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("What you get for your sell listings after the exchange fee of 10%%.\nYou already paid the listing fee of 5%%.");
    }

    void render_my_orders_table(const char *table_id, const std::vector<MyOrderEntry> &orders, const bool show_difference)
    {
        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable(table_id, show_difference ? 5 : 4, flags))
            return;

        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(50.0f));
        ImGui::TableSetupColumn("My Price", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(110.0f));
        ImGui::TableSetupColumn("Curr Price", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(110.0f));
        if (show_difference)
            ImGui::TableSetupColumn("Diff", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(110.0f));
        ImGui::TableHeadersRow();

        if (orders.empty())
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled(show_difference ? "No outdated orders found." : "No orders found.");
        }

        for (const auto &order : orders)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(order.item_name.c_str());
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                ImGui::SetClipboardText(order.item_name.c_str());
                copied_name_until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                copied_name_popup_requested = true;
            }
            ImGui::TableNextColumn();
            ImGui::Text("%d", order.quantity);
            ImGui::TableNextColumn();
            if (show_difference)
                Theme::CoinText(order.my_price, {.color = Theme::WARNING_TEXT_COLOR});
            else
                Theme::CoinText(order.my_price);
            ImGui::TableNextColumn();
            if (const auto color = Theme::ChangeColor(static_cast<ImGuiID>(order.order_id), order.curr_price))
                ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, *color);
            Theme::CoinText(order.curr_price);
            if (show_difference)
            {
                ImGui::TableNextColumn();
                Theme::CoinText(std::abs(order.curr_price - order.my_price));
            }
        }

        ImGui::EndTable();
    }

    bool is_tracked_crafting_material(int item_id)
    {
        static const std::set<int> other_materials = {
            ItemIDs::ELDER_WOOD_LOG, ItemIDs::ELDER_WOOD_PLANK,
            ItemIDs::MITHRIL_ORE, ItemIDs::MITHRIL_INGOT};

        static const std::set<int> t5_materials = {
            ItemIDs::LARGE_CLAW, ItemIDs::POTENT_BLOOD, ItemIDs::LARGE_BONE, ItemIDs::INTRICATE_TOTEM,
            ItemIDs::LARGE_FANG, ItemIDs::POTENT_VENOM_SAC, ItemIDs::LARGE_SCALE};

        static const std::set<int> t6_materials = {
            ItemIDs::THICK_LEATHER, ItemIDs::GOSSAMER_SCRAP, ItemIDs::GOSSAMER_THREAD, ItemIDs::SILK_SCRAP,
            ItemIDs::HARDENED_LEATHER, ItemIDs::COARSE_LEATHER, ItemIDs::RUGGED_LEATHER, ItemIDs::ANCIENT_WOOD_LOG,
            ItemIDs::CURED_HARDENED_LEATHER_SQUARE, ItemIDs::ORICHALCUM_ORE, ItemIDs::ECTOPLASM,
            ItemIDs::ELABORATE_TOTEM, ItemIDs::CRYSTALLINE_DUST};

        return other_materials.count(item_id) > 0 || t5_materials.count(item_id) > 0 || t6_materials.count(item_id) > 0;
    }

    void render_my_orders_material_totals_table(const std::vector<MyOrderEntry> &buys, const std::vector<MyOrderEntry> &sells)
    {
        std::map<std::string, int> totals;

        const auto accumulate = [&](const std::vector<MyOrderEntry> &orders)
        {
            for (const auto &order : orders)
                if (is_tracked_crafting_material(order.item_id))
                    totals[order.item_name] += order.quantity;
        };

        accumulate(buys);
        accumulate(sells);

        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("MyOrdersMaterialTotalsTable", 3, flags))
            return;

        ImGui::TableSetupColumn("Material", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Total Ordered", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(110.0f));
        ImGui::TableSetupColumn("Stacks", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(70.0f));
        ImGui::TableHeadersRow();

        if (totals.empty())
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("No tracked materials in outdated orders.");
        }

        for (const auto &[name, qty] : totals)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d", qty);
            ImGui::TableNextColumn();
            ImGui::Text("%.2f", qty / 250.0);
        }

        ImGui::EndTable();
    }

    template <size_t N>
    void _get_ordered_row_data(const std::array<const char *, N> &keys,
                               const std::vector<std::pair<std::string, Price>> &rows,
                               const std::string &tooltip = "")
    {
        for (const auto &row : rows)
        {
            const auto name = get_clean_category_name(row.first, false);
            const auto price = row.second;

            add_row(name, price, tooltip);
        }
    }

    std::vector<std::pair<std::string, Price>> build_rows_for_rendering(const OrderedIntValues &kv)
    {
        auto rows = std::vector<std::pair<std::string, Price>>{};

        if (kv.size() < 3)
            return rows;

        for (size_t i = 0; i + 2 < kv.size();)
        {
            if (kv[i].first.find("_g") == std::string::npos && kv[i].first.find("_s") == std::string::npos && kv[i].first.find("_c") == std::string::npos)
            {
                ++i;
                continue;
            }

            if (i + 2 >= kv.size())
                break;

            const auto &name0 = kv[i].first;
            const auto &name1 = kv[i + 1].first;
            const auto &name2 = kv[i + 2].first;

            const auto val0 = kv[i].second;
            const auto val1 = kv[i + 1].second;
            const auto val2 = kv[i + 2].second;

            const auto gold = name0.ends_with("_g") ? val0 : name1.ends_with("_g") ? val1
                                                                                   : val2;
            const auto silver = name0.ends_with("_s") ? val0 : name1.ends_with("_s") ? val1
                                                                                     : val2;
            const auto copper = name0.ends_with("_c") ? val0 : name1.ends_with("_c") ? val1
                                                                                     : val2;

            const auto transformed_name = std::string{name0.substr(0, name0.size() - 2)};

            const auto price = Price{
                .copper = copper,
                .silver = silver,
                .gold = gold,
            };

            rows.emplace_back(transformed_name, price);
            i += 3;
        }

        return rows;
    }

    void render_rows_for_request(std::vector<std::pair<std::string, Price>> &rows,
                                 const std::string &request_id,
                                 const Data &data)
    {
        const auto tooltip = get_tooltip_for_request(request_id, data);

        if (request_id == "thesis_on_masterful_malice")
            _get_ordered_row_data(API::THESIS_MASTERFUL_MALICE, rows, tooltip);
        // runes
        else if (request_id == "scholar_rune")
            _get_ordered_row_data(API::SCHOLAR_RUNE_NAMES, rows, tooltip);
        else if (request_id == "dragonhunter_rune")
            _get_ordered_row_data(API::DRAGONHUNTER_RUNE_NAMES, rows, tooltip);
        else if (request_id == "guardian_rune")
            _get_ordered_row_data(API::GUARDIAN_RUNE_NAMES, rows, tooltip);
        // relics
        else if (request_id == "relic_of_fireworks")
            _get_ordered_row_data(API::FIREWORKS_NAMES, rows, tooltip);
        else if (request_id == "relic_of_thief")
            _get_ordered_row_data(API::THIEF_NAMES, rows, tooltip);
        else if (request_id == "relic_of_aristocracy")
            _get_ordered_row_data(API::ARISTOCRACY_NAMES, rows, tooltip);
        // sigil
        else if (request_id == "sigil_of_impact")
            _get_ordered_row_data(API::SIGIL_OF_IMPACT_NAMES, rows, tooltip);
        else if (request_id == "sigil_of_torment")
            _get_ordered_row_data(API::SIGIL_OF_TORMENT_NAMES, rows, tooltip);
        else if (request_id == "sigil_of_doom")
            _get_ordered_row_data(API::SIGIL_OF_DOOM_NAMES, rows, tooltip);
        else if (request_id == "sigil_of_bursting")
            _get_ordered_row_data(API::SIGIL_OF_BURSTING_NAMES, rows, tooltip);
        else if (request_id == "sigil_of_paralyzation")
            _get_ordered_row_data(API::SIGIL_OF_PARALYZATION_NAMES, rows, tooltip);
        // gear
        else if (request_id == "krait_shield_craft")
            _get_ordered_row_data(API::KRAIT_SHIELD_CRAFT_NAMES, rows, tooltip);
        else if (request_id == "krait_trident_craft")
            _get_ordered_row_data(API::KRAIT_TRIDENT_CRAFT_NAMES, rows, tooltip);
        else if (request_id == "krait_focus_craft")
            _get_ordered_row_data(API::KRAIT_FOCUS_CRAFT_NAMES, rows, tooltip);
        else if (request_id == "rare_gear_salvage")
            _get_ordered_row_data(API::RARE_GEAR_NAMES, rows, tooltip);
        // gear
        else if (request_id == "gear_salvage")
            _get_ordered_row_data(API::GEAR_SALVAGE_NAMES, rows, tooltip);
        else if (request_id == "common_gear_salvage")
            _get_ordered_row_data(API::COMMON_GEAR_NAMES, rows, tooltip);
        // t5
        else if (request_id == "t5_mats_buy")
        {
            sort_rows_for_request(rows, request_id);
            _get_ordered_row_data(API::T5_MATS_BUY_NAMES, rows, tooltip);
        }
        else if (request_id == "mats_crafting_compare")
        {
            sort_rows_for_request(rows, request_id);
            _get_ordered_row_data(API::MATS_CRAFTING_COMPARE_NAMES, rows, tooltip);
        }
        // forge
        else if (request_id == "symbol_enh_forge")
            _get_ordered_row_data(API::FORGE_ENH_NAMES, rows, tooltip);
        else if (request_id == "charm_brilliance_forge")
            _get_ordered_row_data(API::FORGE_CHARM_NAMES, rows, tooltip);
        else if (request_id == "lodestone_forge")
            _get_ordered_row_data(API::LODESTONE_NAMES, rows, tooltip);
        else if (request_id == "ecto" || request_id == "rare_gear")
        {
            for (const auto &[name, price] : rows)
                add_row(name, price);
        }
    }

    void get_row_data(const OrderedIntValues &kv, const std::string &request_id, const Data &data)
    {
        auto rows = build_rows_for_rendering(kv);
        render_rows_for_request(rows, request_id, data);
    }

}

void Render::render_table(const std::string &request_id, const float width)
{
    const auto &kv = data.api_data[request_id];
    if (API::COMMANDS.find(request_id) == API::COMMANDS.end() || data.api_data.find(request_id) == data.api_data.end() || data.api_data[request_id].empty())
    {
        ImGui::Text("No data yet for %s", request_id.c_str());

        return;
    }

    ImGuiTableFlags flags = ImGuiTableFlags_Borders;
    if (ImGui::BeginTable(("Prices##" + request_id).c_str(), 4, flags, ImVec2(width, 0.0f)))
    {
        const std::string url = get_url_for_request_id(request_id);
        RenderUI::render_table_header(request_id, url);

        if (API::COMMANDS.find(request_id) != API::COMMANDS.end())
            get_row_data(kv, request_id, data);

        ImGui::EndTable();
    }
}

void Render::render_custom_item_table(const std::string &request_id, const std::string &display_name, const float width)
{
    const auto it = data.api_data.find(request_id);
    if (it == data.api_data.end() || it->second.empty())
    {
        ImGui::Text("No data yet for item %s", display_name.c_str());

        return;
    }

    ImGuiTableFlags flags = ImGuiTableFlags_Borders;
    if (ImGui::BeginTable(("Prices##" + request_id).c_str(), 4, flags, ImVec2(width, 0.0f)))
    {
        RenderUI::render_table_header(display_name, "", true);

        const auto rows = build_rows_for_rendering(it->second);
        for (const auto &[name, price] : rows)
            add_row(name, price);

        ImGui::EndTable();
    }
}

#ifndef PUBLIC_COMPILE
void Render::top_section_child()
{
    if (!show_window)
        return;

    static auto last_refresh_time = std::chrono::steady_clock::now();
    static bool server_started = false;

    if (!server_started)
    {
        const auto server_exe_path = (Globals::AddonPath / "GW2TP_Python.exe").string();
        if (std::filesystem::exists(server_exe_path))
        {
            RenderUI::start_executable(server_exe_path, "server.exe", false);
            Globals::GW2TPServerProcessActive = true;
            (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Auto-started localhost server on first render");
            server_started = true;
        }
    }

    const auto window_width = ImGui::GetWindowContentRegionWidth();
    const auto top_section_height = ImGui::GetFrameHeightWithSpacing() * 2.0f + ImGui::GetStyle().ItemSpacing.y * 4.0f;
    ImGui::BeginChild("TopSection", ImVec2(window_width, top_section_height), false, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    RenderUI::render_top_controls(data, last_refresh_time);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::EndChild();
}
#endif

void Render::render_tables_for_commands(const std::set<std::string> &commands, Theme::ColumnLayout &layout)
{
    for (const auto command : commands)
    {
        const auto category_it = API::COMMAND_CATEGORY.find(command);
        const auto category = category_it != API::COMMAND_CATEGORY.end() ? category_it->second : API::PriceCategory::Other;
        const auto matches_filter = price_filter == PriceFilter::All ||
                                    (price_filter == PriceFilter::Favourites && Settings::FavouritePrices.contains(command)) ||
                                    (price_filter == PriceFilter::Gear && category == API::PriceCategory::Gear) ||
                                    (price_filter == PriceFilter::Craft && category == API::PriceCategory::Craft) ||
                                    (price_filter == PriceFilter::Runes && category == API::PriceCategory::Rune) ||
                                    (price_filter == PriceFilter::Forges && category == API::PriceCategory::Forge) ||
                                    (price_filter == PriceFilter::Sigils && category == API::PriceCategory::Sigil) ||
                                    (price_filter == PriceFilter::Relics && category == API::PriceCategory::Relic);
        if (!matches_filter)
            continue;

        layout.BeginItem();
        render_table(command, layout.ItemWidth());
        layout.EndItem();
    }
}

void Render::table_child()
{
    const auto window_width = ImGui::GetWindowContentRegionWidth();

#ifndef PUBLIC_COMPILE
    const auto filter_width = Theme::Scaled(160.0f);
    if (!price_filter.has_value())
        price_filter = Settings::FavouritePrices.empty() ? PriceFilter::All : PriceFilter::Favourites;

    const char *filter_labels[] = {"Favourites", "All", "Gear", "Craft", "Runes", "Forges", "Sigils", "Relics"};
    auto filter_index = static_cast<int>(*price_filter);
    ImGui::SetCursorPosX(max(0.0f, (window_width - filter_width) * 0.5f));
    ImGui::SetNextItemWidth(filter_width);
    if (Theme::Combo("##PriceFilter", &filter_index, filter_labels, IM_ARRAYSIZE(filter_labels)))
        price_filter = static_cast<PriceFilter>(filter_index);

    ImGui::Spacing();
#endif

    ImGui::BeginChild("ScrollableContent", ImVec2(window_width, -1.0), false, ImGuiWindowFlags_AlwaysAutoResize);

#ifndef PUBLIC_COMPILE
    if (price_filter == PriceFilter::Favourites && Settings::FavouritePrices.empty())
        ImGui::TextDisabled("No favourites yet. Click the star of a table to add it here.");

    if (data.api_data.empty() && !data.loaded)
        ImGui::TextWrapped("%s", data.is_server_missing ? "Waiting for the price server, a small program on your computer. The first start takes longer, because it has to be downloaded. The prices appear here on their own."
                                                        : "Loading the prices...");
    else
    {
        auto layout = Theme::ColumnLayout{};
        render_tables_for_commands(API::CRAFT_COMMANDS, layout);
        render_tables_for_commands(API::GEAR_COMMANDS, layout);
        render_tables_for_commands(API::FORGE_COMMANDS, layout);
        render_tables_for_commands(API::RUNE_COMMANDS, layout);
        render_tables_for_commands(API::SIGIL_COMMANDS, layout);
        render_tables_for_commands(API::RELIC_COMMANDS, layout);
        layout.End();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
#endif
    ImGui::TextColored(Theme::AccentColor(), "Watchlist");
    watchlist_child();

    ImGui::EndChild();
}

void Render::orders_child()
{
    const auto accounts = linked_accounts();
    if (orders_account_index < 0 || orders_account_index >= static_cast<int>(accounts.size()))
    {
        const auto chosen = std::ranges::find(accounts, Settings::OrdersAccount, [](const auto &account)
                                              { return account.first; });
        orders_account_index = chosen != accounts.end() ? static_cast<int>(chosen - accounts.begin()) : 0;
    }
    if (accounts.size() > 1)
    {
        render_account_picker("##OrdersAccount", accounts, orders_account_index);
        ImGui::Spacing();
    }

    const auto &api_key = accounts[orders_account_index].second;
    delivery_child(api_key);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    my_orders_child(api_key);
}

void Render::my_orders_child(const std::string &api_key)
{
    auto &orders = data.my_orders[api_key];
    if (!orders.requested)
        orders.request(api_key);
    orders.store();

    if (Theme::Button("Refresh My Orders"))
    {
        orders.requested = false;
        orders.request(api_key);
    }

    ImGui::SameLine();
    if (!orders.loaded)
        ImGui::TextUnformatted("Loading...");
    else if (!orders.error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", orders.error.c_str());
    else
        render_my_orders_summary(orders);

    ImGui::Spacing();

    ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    if (render_section_header("Buy Orders (Not Highest Bid) (" + std::to_string(orders.buys.size()) + ")###MyOrdersBuysHeader", Theme::OUTDATED_SECTION_COLOR))
        render_my_orders_table("MyOrdersBuysTable", orders.buys, true);

    ImGui::Spacing();

    ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    if (render_section_header("Sell Orders (Not Lowest Sell) (" + std::to_string(orders.sells.size()) + ")###MyOrdersSellsHeader", Theme::OUTDATED_SECTION_COLOR))
        render_my_orders_table("MyOrdersSellsTable", orders.sells, true);

    ImGui::Spacing();

    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (render_section_header("Buy Orders (Highest Bid) (" + std::to_string(orders.buys_current.size()) + ")###MyOrdersBuysCurrentHeader", Theme::CURRENT_SECTION_COLOR))
        render_my_orders_table("MyOrdersBuysCurrentTable", orders.buys_current, false);

    ImGui::Spacing();

    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (render_section_header("Sell Orders (Lowest Sell) (" + std::to_string(orders.sells_current.size()) + ")###MyOrdersSellsCurrentHeader", Theme::CURRENT_SECTION_COLOR))
        render_my_orders_table("MyOrdersSellsCurrentTable", orders.sells_current, false);

    ImGui::Spacing();

    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (render_section_header("Tracked Material Totals (Elder Wood, Mithril, T5 & T6 Mats)###MyOrdersMaterialTotalsHeader", ImGui::GetStyleColorVec4(ImGuiCol_Header)))
        render_my_orders_material_totals_table(orders.buys, orders.sells);

    ImGui::Spacing();

    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (render_section_header("Trade History and Profit###TradeHistoryHeader", ImGui::GetStyleColorVec4(ImGuiCol_Header)))
        TradeHistory::Render(api_key);

    if (copied_name_popup_requested)
    {
        ImGui::OpenPopup("NameCopiedPopup");
        copied_name_popup_requested = false;
    }

    if (ImGui::BeginPopup("NameCopiedPopup", ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Name copied");
        if (std::chrono::steady_clock::now() >= copied_name_until)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Render::weekly_child()
{
    const auto accounts = linked_accounts();

    const auto raid_event_counts = [](const RaidEvent &event)
    { return (!Settings::RaidBossesOnly || event.is_boss) && !is_weekly_strike_encounter(event.id); };
    const auto raid_wing_has_counted_events = [&](const RaidWing &wing)
    { return std::any_of(wing.events.begin(), wing.events.end(), raid_event_counts); };
    const auto raid_wing_complete = [&](const RaidWing &wing)
    {
        const auto relevant_event = std::find_if(wing.events.begin(), wing.events.end(), raid_event_counts);
        return relevant_event != wing.events.end() &&
               std::all_of(wing.events.begin(), wing.events.end(), [&](const RaidEvent &event)
                           { return !raid_event_counts(event) || cleared_raid_events.count(event.id) > 0; });
    };

    if (completions_account_index >= static_cast<int>(accounts.size()))
        completions_account_index = 0;

    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());

    /* what is not specific to the selected account comes first, only the checkmarks of the bounties follow it */
    render_daily_raid_rotations(bounty_cards(cleared_raid_events, cleared_strike_events));
    if (const auto clicked_index = render_accounts_overview(accounts, completions_account_index, now, raid_event_counts); clicked_index.has_value())
        completions_account_index = *clicked_index;

    ImGui::Dummy(ImVec2(0.0f, Theme::Scaled(4.0f)));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(Theme::AccentColor().x, Theme::AccentColor().y, Theme::AccentColor().z, 0.5f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, Theme::Scaled(4.0f)));

    ImGui::TextUnformatted("Account");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(200.0f));
    const auto all_raid_wings_complete = weekly_loaded && weekly_error.empty() &&
                                         std::any_of(raid_wings.begin(), raid_wings.end(), raid_wing_has_counted_events) &&
                                         std::all_of(raid_wings.begin(), raid_wings.end(), [&](const RaidWing &wing)
                                                     { return !raid_wing_has_counted_events(wing) || raid_wing_complete(wing); });
    if (all_raid_wings_complete)
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f, 1.0f, 0.4f, 1.0f));
    const auto account_combo_open = Theme::BeginCombo("##CompletionsAccount", accounts[completions_account_index].first.c_str());
    if (all_raid_wings_complete)
        ImGui::PopStyleColor();
    if (account_combo_open)
    {
        for (auto account_index = 0; account_index < static_cast<int>(accounts.size()); ++account_index)
        {
            const auto selected = completions_account_index == account_index;
            if (ImGui::Selectable(accounts[account_index].first.c_str(), selected) && !selected)
            {
                completions_account_index = account_index;
            }
            if (selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    const auto &selected_key = accounts[completions_account_index].second;
    const auto last_reset = (std::max)(last_daily_reset(now), last_weekly_reset(now));

    if (loaded_completions_account_key != selected_key || shown_completions_reset != last_reset)
    {
        loaded_completions_account_key = selected_key;
        shown_completions_reset = last_reset;
        weekly_loaded = false;
        weekly_error.clear();
        weekly_strikes_error.clear();
        wizard_vault_weekly_error.clear();
        raid_wings.clear();
        dungeon_defs.clear();
        world_bosses.clear();
        cleared_raid_events.clear();
        cleared_strike_events.clear();
        cleared_dungeon_paths.clear();
        killed_world_bosses.clear();
        wizard_vault_weekly.clear();

        const auto cached = Settings::CompletionCaches.find(selected_key);
        if (cached != Settings::CompletionCaches.end())
        {
            remove_outdated_completions(cached->second, now);
            raid_wings = cached->second.raid_wings;
            dungeon_defs = cached->second.dungeon_defs;
            world_bosses = cached->second.world_bosses;
            cleared_raid_events = cached->second.cleared_raid_events;
            cleared_strike_events = cached->second.cleared_strike_events;
            cleared_dungeon_paths = cached->second.cleared_dungeon_paths;
            killed_world_bosses = cached->second.killed_world_bosses;
            wizard_vault_weekly = cached->second.wizard_vault_weekly;
            weekly_loaded = true;
        }
    }

    if (selected_key.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Set an API key for this account in the Settings tab to check its completions.");
    else
    {
        queue_account_refresh(accounts, completions_account_index, weekly_requested, completions_refresh_queue, failed_completions_accounts);

        constexpr auto refresh_interval = std::chrono::seconds{std::chrono::minutes{5}}.count();
        const auto cached = Settings::CompletionCaches.find(selected_key);
        const auto refreshed = cached != Settings::CompletionCaches.end() ? cached->second.refreshed : 0;
        const auto last_request = (std::max)(refreshed, completions_request_times[selected_key]);
        if (!weekly_requested && completions_refresh_queue.empty() && now.time_since_epoch().count() - last_request >= refresh_interval)
            completions_refresh_queue.push_back(accounts[completions_account_index]);
    }

    if (!weekly_requested && !completions_refresh_queue.empty())
    {
        std::tie(weekly_request_account_name, weekly_request_account_key) = completions_refresh_queue.front();
        completions_refresh_queue.erase(completions_refresh_queue.begin());

        const auto token = std::wstring(weekly_request_account_key.begin(), weekly_request_account_key.end());
        raids_def_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/raids?ids=all");
        dungeons_def_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/dungeons?ids=all");
        worldbosses_def_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/worldbosses");
        account_raids_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/raids?access_token=" + token);
        weekly_strikes_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/achievements?id=9125&access_token=" + token);
        account_dungeons_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/dungeons?access_token=" + token);
        account_worldbosses_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/worldbosses?access_token=" + token);
        wizard_vault_weekly_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/wizardsvault/weekly?access_token=" + token);
        weekly_requested = true;
        completions_request_times[weekly_request_account_key] = now.time_since_epoch().count();
        if (selected_key == weekly_request_account_key)
        {
            weekly_error.clear();
            weekly_strikes_error.clear();
            wizard_vault_weekly_error.clear();
        }
    }

    const auto report_failure = [&](std::string error)
    {
        if (selected_key == weekly_request_account_key)
            weekly_error = std::move(error);
        failed_completions_accounts.insert(weekly_request_account_name);
    };

    if (weekly_requested && raids_def_future.has_value() && dungeons_def_future.has_value() &&
        worldbosses_def_future.has_value() && account_raids_future.has_value() &&
        weekly_strikes_future.has_value() &&
        account_dungeons_future.has_value() && account_worldbosses_future.has_value() &&
        wizard_vault_weekly_future.has_value())
    {
        const auto ready = [](std::optional<std::future<std::string>> &f)
        { return f->wait_for(std::chrono::seconds(0)) == std::future_status::ready; };

        if (ready(raids_def_future) && ready(dungeons_def_future) && ready(worldbosses_def_future) &&
            ready(account_raids_future) && ready(weekly_strikes_future) &&
            ready(account_dungeons_future) && ready(account_worldbosses_future) &&
            ready(wizard_vault_weekly_future))
        {
            failed_completions_accounts.erase(weekly_request_account_name);
            try
            {
                CompletionCache refreshed;
                refreshed.refreshed = completions_request_times[weekly_request_account_key];
                /* what could not be loaded now stays as it was, unless there was a reset */
                CompletionCache previous;
                if (const auto cached = Settings::CompletionCaches.find(weekly_request_account_key); cached != Settings::CompletionCaches.end())
                    previous = cached->second;
                remove_outdated_completions(previous, now);
                std::string refresh_error;
                for (const auto &raid : json::parse(raids_def_future->get()))
                    for (const auto &wing : raid.value("wings", json::array()))
                    {
                        RaidWing raid_wing{wing.value("id", std::string{}), {}};
                        for (const auto &event : wing.value("events", json::array()))
                        {
                            const auto event_id = event.value("id", std::string{});
                            const auto is_boss = event.value("type", std::string{}) == "Boss" &&
                                                 std::ranges::find(NON_BOSS_RAID_EVENTS, event_id) == NON_BOSS_RAID_EVENTS.end();
                            if (!event_id.empty())
                                raid_wing.events.push_back(RaidEvent{event_id, is_boss});
                        }
                        if (!raid_wing.events.empty())
                            refreshed.raid_wings.push_back(std::move(raid_wing));
                    }

                for (const auto &dungeon : json::parse(dungeons_def_future->get()))
                {
                    std::vector<std::string> paths;
                    for (const auto &path : dungeon.value("paths", json::array()))
                        paths.push_back(path.value("id", std::string{}));
                    refreshed.dungeon_defs.emplace_back(dungeon.value("id", std::string{}), std::move(paths));
                }

                for (const auto &id : json::parse(worldbosses_def_future->get()))
                    refreshed.world_bosses.push_back(id.get<std::string>());

                const auto acc_raids = json::parse(account_raids_future->get());
                if (acc_raids.is_array())
                    for (const auto &id : acc_raids)
                        refreshed.cleared_raid_events.insert(id.get<std::string>());
                else if (acc_raids.contains("text"))
                    refresh_error = acc_raids["text"].get<std::string>();

                const auto weekly_strikes = json::parse(weekly_strikes_future->get());
                if (!parse_weekly_strike_achievement(weekly_strikes, refreshed.cleared_strike_events))
                {
                    failed_completions_accounts.insert(weekly_request_account_name);
                    if (selected_key == weekly_request_account_key)
                        weekly_strikes_error = weekly_strikes.is_object()
                                                   ? weekly_strikes.value("text", "Unexpected weekly strike achievement response.")
                                                   : "Unexpected weekly strike achievement response.";
                    refreshed.cleared_strike_events = previous.cleared_strike_events;
                }

                const auto acc_dungeons = json::parse(account_dungeons_future->get());
                if (acc_dungeons.is_array())
                    for (const auto &id : acc_dungeons)
                        refreshed.cleared_dungeon_paths.insert(id.get<std::string>());
                else if (acc_dungeons.contains("text") && refresh_error.empty())
                    refresh_error = acc_dungeons["text"].get<std::string>();

                const auto acc_worldbosses = json::parse(account_worldbosses_future->get());
                if (acc_worldbosses.is_array())
                    for (const auto &id : acc_worldbosses)
                        refreshed.killed_world_bosses.insert(id.get<std::string>());
                else if (acc_worldbosses.contains("text") && refresh_error.empty())
                    refresh_error = acc_worldbosses["text"].get<std::string>();

                const auto vault_weekly = json::parse(wizard_vault_weekly_future->get());
                if (vault_weekly.is_object() && vault_weekly.contains("objectives") && vault_weekly["objectives"].is_array())
                {
                    for (const auto &objective : vault_weekly["objectives"])
                    {
                        refreshed.wizard_vault_weekly.push_back(WizardVaultObjective{
                            .id = objective.value("id", 0),
                            .title = objective.value("title", std::string{}),
                            .track = objective.value("track", std::string{}),
                            .acclaim = objective.value("acclaim", 0),
                            .progress_current = objective.value("progress_current", 0),
                            .progress_complete = objective.value("progress_complete", 0),
                            .claimed = objective.value("claimed", false),
                        });
                    }
                }
                else
                {
                    failed_completions_accounts.insert(weekly_request_account_name);
                    if (selected_key == weekly_request_account_key)
                        wizard_vault_weekly_error = vault_weekly.value("text", "Unexpected Wizard's Vault response.");
                    refreshed.wizard_vault_weekly = previous.wizard_vault_weekly;
                }

                if (refresh_error.empty())
                {
                    Settings::CompletionCaches[weekly_request_account_key] = refreshed;
                    Settings::Save(Globals::SettingsPath);

                    if (selected_key == weekly_request_account_key)
                    {
                        raid_wings = std::move(refreshed.raid_wings);
                        dungeon_defs = std::move(refreshed.dungeon_defs);
                        world_bosses = std::move(refreshed.world_bosses);
                        cleared_raid_events = std::move(refreshed.cleared_raid_events);
                        cleared_strike_events = std::move(refreshed.cleared_strike_events);
                        cleared_dungeon_paths = std::move(refreshed.cleared_dungeon_paths);
                        killed_world_bosses = std::move(refreshed.killed_world_bosses);
                        wizard_vault_weekly = std::move(refreshed.wizard_vault_weekly);
                        weekly_loaded = true;
                    }
                }
                else
                    report_failure(std::move(refresh_error));
            }
            catch (const std::exception &e)
            {
                report_failure(std::string("Failed to parse response: ") + e.what());
            }

            raids_def_future.reset();
            dungeons_def_future.reset();
            worldbosses_def_future.reset();
            account_raids_future.reset();
            weekly_strikes_future.reset();
            account_dungeons_future.reset();
            account_worldbosses_future.reset();
            wizard_vault_weekly_future.reset();
            weekly_requested = false;
            weekly_request_account_key.clear();
        }
    }

    ImGui::SameLine();
    if (weekly_requested)
        render_refresh_progress(completions_refresh_queue);
    else if (!weekly_error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", weekly_error.c_str());
    else if (!weekly_loaded && !selected_key.empty())
        ImGui::TextUnformatted("No saved completion data. Click Refresh to load it.");
    render_failed_accounts(failed_completions_accounts);

    if (!weekly_loaded)
        return;

    const auto pretty = [](const std::string &id)
    {
        std::string out;
        auto new_word = true;
        for (const char c : id)
        {
            if (c == '_')
            {
                out += ' ';
                new_word = true;
            }
            else
            {
                out += new_word ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
                new_word = false;
            }
        }
        for (const auto *word : {" Of ", " The "})
        {
            if (const auto position = out.find(word); position != std::string::npos)
                out[position + 1] = static_cast<char>(std::tolower(static_cast<unsigned char>(word[1])));
        }
        return out;
    };

    const auto render_group = [&](const char *heading,
                                  const std::vector<std::pair<std::string, std::vector<std::string>>> &defs,
                                  const std::set<std::string> &cleared,
                                  const char *id_prefix)
    {
        ImGui::Spacing();
        ImGui::TextColored(Theme::AccentColor(), "%s", heading);
        ImGui::Separator();

        for (const auto &[group_id, entries] : defs)
        {
            auto done_count = 0;
            for (const auto &entry : entries)
                if (cleared.count(entry) > 0)
                    ++done_count;

            const auto header = pretty(group_id) + " (" + std::to_string(done_count) + "/" + std::to_string(entries.size()) +
                                ")###" + id_prefix + group_id;
            if (!Theme::CollapsingHeader(header.c_str()))
                continue;

            for (const auto &entry : entries)
            {
                const auto done = cleared.count(entry) > 0;
                ImGui::TextColored(done ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
                                   "%s %s", done ? "[x]" : "[ ]", pretty(entry).c_str());
            }
        }
    };

    std::vector<BossCards::Group> strikes;
    const auto add_strikes = [&](const char *name, const ImVec4 &color, const auto &encounters)
    {
        auto &group = strikes.emplace_back(name, color);
        for (const auto &encounter : encounters)
        {
            const auto is_done = std::ranges::any_of(cleared_strike_events, [&encounter](const std::string &event_id)
                                                     { return strike_encounter_id_matches(event_id, encounter); });
            group.cards.push_back(weekly_card(encounter.id, encounter.name, is_done));
        }
    };
    add_strikes("The Icebrood Saga", ImVec4(0.55f, 0.80f, 1.0f, 1.0f), IBS_STRIKE_ENCOUNTERS);
    add_strikes("End of Dragons", ImVec4(0.38f, 0.85f, 0.74f, 1.0f), EOD_STRIKE_ENCOUNTERS);
    add_strikes("Secrets of the Obscure", ImVec4(0.78f, 0.64f, 1.0f, 1.0f), SOTO_STRIKE_ENCOUNTERS);
    add_strikes("Other Strikes", Theme::SILVER_COLOR, OTHER_STRIKE_ENCOUNTERS);

    std::vector<BossCards::Group> raids;
    for (const auto &wing : raid_wings)
    {
        const auto name = pretty(wing.id);
        auto group = BossCards::Group{name, RaidWings::ColorOf(name)};
        for (const auto &event : wing.events | std::views::filter(raid_event_counts))
            group.cards.push_back(weekly_card(event.id, pretty(event.id), cleared_raid_events.contains(event.id)));
        if (!group.cards.empty())
            raids.push_back(std::move(group));
    }
    const auto bounties = bounty_cards(cleared_raid_events, cleared_strike_events);
    const auto strike_progress = progress_of("Strikes", strikes, BossPictures::STRIKE_COLOR);
    const auto raid_progress = progress_of("Raids", raids, BossPictures::RAID_COLOR);

    const auto vault_completed = std::count_if(wizard_vault_weekly.begin(), wizard_vault_weekly.end(), [](const WizardVaultObjective &objective)
                                               { return objective.progress_complete > 0 && objective.progress_current >= objective.progress_complete; });
    const auto vault_claimed = std::count_if(wizard_vault_weekly.begin(), wizard_vault_weekly.end(), [](const WizardVaultObjective &objective)
                                             { return objective.claimed; });

    std::vector<Theme::Progress> rings = {
        {"Wizard's Vault", static_cast<int>(vault_completed), static_cast<int>(wizard_vault_weekly.size()), Theme::GOLD_COLOR},
        strike_progress,
        raid_progress,
        progress_of("Today's Bounties", {{.cards = bounties}}, Theme::AccentColor()),
    };
    if (Settings::ShowDungeons)
    {
        auto &dungeons = rings.emplace_back(Theme::Progress{.name = "Dungeons", .color = ImVec4(0.38f, 0.85f, 0.74f, 1.0f)});
        for (const auto &paths : dungeon_defs | std::views::values)
        {
            dungeons.done += static_cast<int>(std::ranges::count_if(paths, [this](const std::string &path)
                                                                    { return cleared_dungeon_paths.contains(path); }));
            dungeons.count += static_cast<int>(paths.size());
        }
    }
    if (Settings::ShowWorldBosses)
    {
        const auto killed_count = std::ranges::count_if(world_bosses, [this](const std::string &boss)
                                                        { return killed_world_bosses.contains(boss); });
        rings.push_back({"World Bosses", static_cast<int>(killed_count), static_cast<int>(world_bosses.size()), ImVec4(1.0f, 0.60f, 0.40f, 1.0f)});
    }
    std::erase_if(rings, [](const Theme::Progress &ring)
                  { return ring.count == 0; }); // not loaded
    ImGui::Dummy(ImVec2(0.0f, Theme::Scaled(4.0f)));
    Theme::ProgressRings(rings);

    render_reset_times(now);
    ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
    render_copy_open_bosses_button(raids, strikes);

    const auto vault_header = "Wizard's Vault Weekly (" + std::to_string(vault_completed) + "/" +
                              std::to_string(wizard_vault_weekly.size()) + " complete, " +
                              std::to_string(vault_claimed) + " claimed)###WizardVaultWeeklyHeader";
    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.85f, 0.4f, 1.0f));
    const auto vault_expanded = Theme::CollapsingHeader(vault_header.c_str());
    ImGui::PopStyleColor();
    if (vault_expanded)
    {
        ImGui::Separator();
        if (!wizard_vault_weekly_error.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "%s", wizard_vault_weekly_error.c_str());
        else if (wizard_vault_weekly.empty())
            ImGui::TextDisabled("No weekly objective data. Click Refresh to load it.");

        constexpr ImGuiTableFlags vault_flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable;
        if (!wizard_vault_weekly.empty() && ImGui::BeginTable("WizardVaultWeeklyTable", 5, vault_flags))
        {
            ImGui::TableSetupColumn("Objective", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Track", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(55.0f));
            ImGui::TableSetupColumn("Progress", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(75.0f));
            ImGui::TableSetupColumn("AA", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(40.0f));
            ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(75.0f));
            ImGui::TableHeadersRow();

            for (const auto &objective : wizard_vault_weekly)
            {
                const auto complete = objective.progress_complete > 0 && objective.progress_current >= objective.progress_complete;
                const auto color = objective.claimed ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f)
                                                     : complete ? ImVec4(1.0f, 0.85f, 0.4f, 1.0f)
                                                                : ImVec4(0.8f, 0.8f, 0.8f, 1.0f);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(color, "%s", objective.title.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(objective.track.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%d/%d", objective.progress_current, objective.progress_complete);
                ImGui::TableNextColumn();
                ImGui::Text("%d", objective.acclaim);
                ImGui::TableNextColumn();
                ImGui::TextColored(color, "%s", objective.claimed ? "Claimed" : complete ? "Ready" : "In progress");
            }

            ImGui::EndTable();
        }
    }

    if (begin_weekly_section(strike_progress))
    {
        if (!weekly_strikes_error.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "%s", weekly_strikes_error.c_str());
        BossCards::Render(strikes);
    }

    if (begin_weekly_section(raid_progress))
        BossCards::Render(raids);

    if (Settings::ShowDungeons)
        render_group("Dungeons (daily reset)", dungeon_defs, cleared_dungeon_paths, "dungeon_");

    if (Settings::ShowWorldBosses)
    {
        ImGui::Spacing();
        auto killed_count = 0;
        for (const auto &boss : world_bosses)
            if (killed_world_bosses.count(boss) > 0)
                ++killed_count;

        const auto header = "World Bosses (daily reset) (" + std::to_string(killed_count) + "/" +
                            std::to_string(world_bosses.size()) + ")###worldbosses";
        ImGui::TextColored(Theme::AccentColor(), "World Bosses (daily reset)");
        ImGui::Separator();
        if (Theme::CollapsingHeader(header.c_str()))
            for (const auto &boss : world_bosses)
            {
                const auto done = killed_world_bosses.count(boss) > 0;
                ImGui::TextColored(done ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
                                   "%s %s", done ? "[x]" : "[ ]", pretty(boss).c_str());
            }
    }
}

void Render::characters_child()
{
    const auto accounts = linked_accounts();

    if (characters_account_index >= static_cast<int>(accounts.size()))
        characters_account_index = 0;

    render_account_picker("##CharactersAccount", accounts, characters_account_index);

    const auto &selected_key = accounts[characters_account_index].second;

    if (loaded_characters_account_key != selected_key)
    {
        loaded_characters_account_key = selected_key;
        characters.clear();
        characters_loaded = false;
        characters_error.clear();

        const auto cached = Settings::CharacterCaches.find(selected_key);
        if (cached != Settings::CharacterCaches.end())
        {
            characters = cached->second;
            characters_loaded = true;
        }
        else if (!selected_key.empty() && (!characters_requested || characters_request_account_key != selected_key))
            characters_refresh_queue.insert(characters_refresh_queue.begin(), accounts[characters_account_index]);
    }

    if (selected_key.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Set an API key for this account in the Settings tab to list its characters.");
    else
        queue_account_refresh(accounts, characters_account_index, characters_requested, characters_refresh_queue, failed_characters_accounts);

    if (!characters_requested && !characters_refresh_queue.empty())
    {
        std::tie(characters_request_account_name, characters_request_account_key) = characters_refresh_queue.front();
        characters_refresh_queue.erase(characters_refresh_queue.begin());

        const auto url = L"https://api.guildwars2.com/v2/characters?ids=all&access_token=" +
                         std::wstring(characters_request_account_key.begin(), characters_request_account_key.end());
        characters_future = HTTPClient::GetRequestAsync(url);
        characters_requested = true;
        if (selected_key == characters_request_account_key)
            characters_error.clear();
    }

    const auto report_failure = [&](std::string error)
    {
        if (selected_key == characters_request_account_key)
            characters_error = std::move(error);
        failed_characters_accounts.insert(characters_request_account_name);
    };

    ImGui::SameLine();
    if (characters_requested)
        render_refresh_progress(characters_refresh_queue);
    else if (!characters_error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", characters_error.c_str());
    render_failed_accounts(failed_characters_accounts);

    if (characters_future.has_value() &&
        characters_future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        failed_characters_accounts.erase(characters_request_account_name);
        try
        {
            const auto j = json::parse(characters_future->get());
            if (j.is_array())
            {
                std::vector<CharacterInfo> refreshed_characters;
                for (const auto &entry : j)
                {
                    CharacterInfo info;
                    info.name = entry.value("name", std::string{});
                    info.race = entry.value("race", std::string{});
                    info.profession = entry.value("profession", std::string{});
                    info.level = entry.value("level", 0);
                    info.age_seconds = entry.value("age", 0LL);
                    info.created = entry.value("created", std::string{});
                    info.deaths = entry.value("deaths", 0);

                    /* "bags" is only sent when the key carries the inventories scope */
                    if (entry.contains("bags") && entry["bags"].is_array())
                    {
                        info.has_inventory = true;
                        for (const auto &bag : entry["bags"])
                            if (!bag.is_null())
                                info.inventory_slots += bag.value("size", 0);
                    }

                    /* "equipment" needs the inventories or builds scope */
                    if (entry.contains("equipment") && entry["equipment"].is_array())
                    {
                        constexpr std::array<std::string_view, 3> TOOL_SLOTS = {"Sickle", "Axe", "Pick"};
                        info.has_equipment = true;
                        for (const auto &item : entry["equipment"])
                        {
                            const auto slot = std::ranges::find(TOOL_SLOTS, item.value("slot", std::string{}));
                            if (slot != TOOL_SLOTS.end())
                                info.gathering_tools[slot - TOOL_SLOTS.begin()] = item.value("id", 0);
                        }
                    }

                    for (const auto &craft : entry.value("crafting", json::array()))
                        info.crafting.push_back(CharacterCrafting{craft.value("discipline", std::string{}),
                                                                  craft.value("rating", 0),
                                                                  craft.value("active", false)});

                    refreshed_characters.push_back(std::move(info));
                }

                Settings::CharacterCaches[characters_request_account_key] = refreshed_characters;
                Settings::Save(Globals::SettingsPath);
                if (std::exchange(gathering_tools_failed, false))
                    requested_gathering_tools.clear();

                if (selected_key == characters_request_account_key)
                {
                    characters = std::move(refreshed_characters);
                    characters_loaded = true;
                }
            }
            else if (j.contains("text"))
                report_failure(j["text"].get<std::string>());
            else
                report_failure("Unexpected response from GW2 API.");
        }
        catch (const std::exception &e)
        {
            report_failure(std::string("Failed to parse response: ") + e.what());
        }
        characters_future.reset();
        characters_requested = false;
    }

    if (!characters_loaded)
        return;

    auto total_age = 0LL;
    auto total_deaths = 0LL;
    auto missing_inventory_scope = false;
    for (const auto &info : characters)
    {
        total_age += info.age_seconds;
        total_deaths += info.deaths;
        missing_inventory_scope = missing_inventory_scope || !info.has_inventory;
    }

    const auto deaths_per_hour = [](long long deaths, long long age_seconds)
    {
        return age_seconds > 0 ? static_cast<double>(deaths) * 3600.0 / static_cast<double>(age_seconds) : 0.0;
    };

    ImGui::Spacing();
    ImGui::TextColored(Theme::AccentColor(), "%zu characters | %lldh played | %lld deaths | %.2f deaths/h",
                       characters.size(), total_age / 3600, total_deaths, deaths_per_hour(total_deaths, total_age));

    if (missing_inventory_scope)
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f),
                           "Inventory slots need an API key with the \"inventories\" scope.");

    ImGui::Spacing();

    /* the name column takes a quarter of the width and the others share the rest, unless the columns have to be scrolled sideways */
    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto is_narrow = available_width < characters_table_width;
    auto column_widths = characters_column_widths;
    if (is_narrow)
        column_widths.fill(0.0f);
    else
    {
        const auto content_width = std::accumulate(column_widths.begin(), column_widths.end(), 0.0f);
        const auto other_columns_width = content_width - column_widths[0];
        const auto usable_width = available_width - (characters_table_width - content_width);
        column_widths[0] = max(column_widths[0], min(available_width * 0.25f, usable_width - other_columns_width));
        const auto extra_width = (usable_width - column_widths[0] - other_columns_width) / static_cast<float>(column_widths.size() - 1);
        for (auto &width : column_widths | std::views::drop(1))
            width += extra_width;
    }
    const auto column_flags = is_narrow ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch;
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_Sortable | ImGuiTableFlags_ScrollY |
                                  (is_narrow ? ImGuiTableFlags_ScrollX : ImGuiTableFlags_None);
    if (ImGui::BeginTable(is_narrow ? "CharactersTable" : "WideCharactersTable", 9, flags, ImVec2(0.0f, Theme::Scaled(400.0f))))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Name", column_flags | ImGuiTableColumnFlags_DefaultSort, column_widths[0], 0);
        ImGui::TableSetupColumn("Lvl", column_flags, column_widths[1], 1);
        ImGui::TableSetupColumn("Profession", column_flags, column_widths[2], 2);
        ImGui::TableSetupColumn("Race", column_flags, column_widths[3], 3);
        ImGui::TableSetupColumn("Played", column_flags, column_widths[4], 4);
        ImGui::TableSetupColumn("Created", column_flags, column_widths[5], 5);
        ImGui::TableSetupColumn("Deaths", column_flags, column_widths[6], 6);
        ImGui::TableSetupColumn("Deaths/h", column_flags, column_widths[7], 7);
        ImGui::TableSetupColumn("Slots", column_flags, column_widths[8], 8);
        ImGui::TableHeadersRow();

        if (auto *sort_specs = ImGui::TableGetSortSpecs();
            sort_specs != nullptr && sort_specs->SpecsCount > 0)
        {
            const auto &spec = sort_specs->Specs[0];
            const auto compare = [&](const CharacterInfo &lhs, const CharacterInfo &rhs)
            {
                switch (spec.ColumnUserID)
                {
                case 1:
                    return lhs.level < rhs.level;
                case 2:
                    return lhs.profession < rhs.profession;
                case 3:
                    return lhs.race < rhs.race;
                case 4:
                    return lhs.age_seconds < rhs.age_seconds;
                case 5:
                    return lhs.created < rhs.created;
                case 6:
                    return lhs.deaths < rhs.deaths;
                case 7:
                    return deaths_per_hour(lhs.deaths, lhs.age_seconds) < deaths_per_hour(rhs.deaths, rhs.age_seconds);
                case 8:
                    return lhs.inventory_slots < rhs.inventory_slots;
                default:
                    return lhs.name < rhs.name;
                }
            };

            const auto ascending = spec.SortDirection == ImGuiSortDirection_Ascending;
            std::ranges::stable_sort(characters, [&](const CharacterInfo &lhs, const CharacterInfo &rhs)
                                     { return ascending ? compare(lhs, rhs) : compare(rhs, lhs); });
        }

        for (const auto &info : characters)
        {
            const auto *profession = Professions::Find(info.profession);
            ImGui::TableNextRow();
            if (profession != nullptr)
            {
                const auto &color = profession->color;
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.13f)));
            }

            ImGui::TableNextColumn();
            render_character_name(info);

            ImGui::TableNextColumn();
            ImGui::Text("%d", info.level);

            ImGui::TableNextColumn();
            if (profession != nullptr)
            {
                Professions::RenderIcon(*profession, ImGui::GetTextLineHeight());
                ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
            }
            ImGui::TextUnformatted(info.profession.c_str());

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(info.race.c_str());

            ImGui::TableNextColumn();
            ImGui::Text("%lldh %lldm", info.age_seconds / 3600, (info.age_seconds % 3600) / 60);

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(info.created.substr(0, 10).c_str());

            ImGui::TableNextColumn();
            ImGui::Text("%d", info.deaths);

            ImGui::TableNextColumn();
            if (info.age_seconds > 0)
                ImGui::Text("%.2f", deaths_per_hour(info.deaths, info.age_seconds));
            else
                ImGui::TextDisabled("-");

            ImGui::TableNextColumn();
            if (info.has_inventory)
                ImGui::Text("%d", info.inventory_slots);
            else
                ImGui::TextDisabled("-");
        }

        auto *table = ImGui::GetCurrentContext()->CurrentTable;
        ImGui::EndTable();
        for (auto column = 0; column < table->ColumnsCount; ++column)
            characters_column_widths[column] = ImGui::TableGetColumnWidthAuto(table, &table->Columns[column]);
        characters_table_width = table->ColumnsAutoFitWidth + ImGui::GetStyle().ScrollbarSize;
    }

    GearDoctor::Render(selected_key);

    ImGui::Spacing();
    ImGui::TextColored(Theme::AccentColor(), "Crafting");
    ImGui::Separator();

    constexpr auto MIN_SHOWN_RATING = 400;
    auto has_crafting = false;
    for (const auto &info : characters)
    {
        auto shown_crafting = info.crafting | std::views::filter([](const CharacterCrafting &craft)
                                                                 { return craft.rating >= MIN_SHOWN_RATING; });
        if (shown_crafting.empty())
            continue;

        has_crafting = true;
        render_character_name(info);
        ImGui::SameLine(Theme::Scaled(180.0f));
        auto is_first = true;
        for (const auto &craft : shown_crafting)
        {
            if (!std::exchange(is_first, false))
                ImGui::SameLine();
            /* inactive disciplines are still learned but cost gold to swap back in */
            if (craft.active)
                ImGui::Text("%s %d", craft.discipline.c_str(), craft.rating);
            else
                ImGui::TextDisabled("%s %d", craft.discipline.c_str(), craft.rating);
        }
    }
    if (!has_crafting)
        ImGui::TextDisabled("No discipline is at level %d or higher.", MIN_SHOWN_RATING);

    render_infinite_gathering_tools();
}

void Render::update_infinite_gathering_tools()
{
    if (gathering_tools_future.has_value())
    {
        if (gathering_tools_future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;

        try
        {
            const auto items = json::parse(gathering_tools_future->get());
            gathering_tools_failed = !items.is_array();
            if (items.is_array())
            {
                for (const auto &item : items)
                {
                    if (is_infinite_gathering_tool(item))
                        infinite_gathering_tools[item.value("id", 0)] = item.value("name", std::string{});
                }
            }
        }
        catch (const std::exception &)
        {
            gathering_tools_failed = true;
        }
        gathering_tools_future.reset();
    }

    std::wstring ids;
    for (const auto &info : characters)
    {
        for (const auto tool : info.gathering_tools)
        {
            if (tool != 0 && requested_gathering_tools.insert(tool).second)
                ids += (ids.empty() ? L"" : L",") + std::to_wstring(tool);
        }
    }
    if (!ids.empty())
        gathering_tools_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/items?lang=en&ids=" + ids);
}

void Render::render_infinite_gathering_tools()
{
    update_infinite_gathering_tools();

    ImGui::Spacing();
    ImGui::TextColored(Theme::AccentColor(), "Infinite Gathering Tools");
    ImGui::Separator();

    if (std::ranges::none_of(characters, &CharacterInfo::has_equipment))
    {
        ImGui::TextDisabled("Click Refresh to look up the equipped tools. The API key needs the \"inventories\" scope.");
        return;
    }
    if (gathering_tools_future.has_value())
    {
        ImGui::TextUnformatted("Loading...");
        return;
    }
    if (gathering_tools_failed)
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Some tools could not be looked up. Click Refresh to try again.");

    const auto is_infinite = [&](const int tool)
    { return infinite_gathering_tools.contains(tool); };
    const auto has_infinite_tool = [&](const CharacterInfo &info)
    { return std::ranges::any_of(info.gathering_tools, is_infinite); };
    if (std::ranges::none_of(characters, has_infinite_tool))
    {
        ImGui::TextDisabled("No character has an infinite gathering tool equipped.");
        return;
    }

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (ImGui::BeginTable("InfiniteGatheringToolsTable", 4, flags))
    {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Harvesting", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Logging", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Mining", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (const auto &info : characters | std::views::filter(has_infinite_tool))
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            render_character_name(info);
            for (const auto tool : info.gathering_tools)
            {
                ImGui::TableNextColumn();
                if (is_infinite(tool))
                    ImGui::TextWrapped("%s", infinite_gathering_tools[tool].c_str());
                else
                    ImGui::TextDisabled("-");
            }
        }

        ImGui::EndTable();
    }
}

void Render::render_note_input(const std::string &account_name)
{
    auto &buffer = note_buffers[account_name];
    if (buffer.empty())
    {
        const auto note = SquadNotes::GetNote(account_name);
        buffer.assign(note.size() + NOTE_BUFFER_SIZE, '\0');
        std::ranges::copy(note, buffer.begin());
    }

    ImGui::PushID(input_generation);
    ImGui::PushID(account_name.c_str());
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##Note", "Add a note...", buffer.data(), buffer.size());
    if (ImGui::IsItemDeactivatedAfterEdit())
        SquadNotes::SetNote(account_name, buffer.data());
    ImGui::PopID();
    ImGui::PopID();
}

void Render::render_squad_notes_sync()
{
    const auto sync_enabled = !Settings::SquadNotesSyncFolder.empty();
    if (!Theme::CollapsingHeader(sync_enabled ? "Sync with Friends (on)###SquadNotesSync" : "Sync with Friends (off)###SquadNotesSync"))
        return;

    const auto status = SquadNotesSync::GetStatus();
    if (status.removal_pending)
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Your file could not be removed from the previous folder yet. Trying again...");

    if (FileDialog::IsOpen())
        ImGui::TextDisabled("Choosing...");
    else if (own_squad_notes_name().empty())
        ImGui::TextDisabled("Enter your name to choose a folder.");
    else
    {
        if (Theme::Button(sync_enabled ? "Change Folder" : "Choose Shared Folder"))
        {
            picking_sync_folder = true;
            FileDialog::OpenFolder(L"Select the folder you share with your friends");
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Pick a OneDrive, Google Drive or Dropbox folder that all of you have access to.\nYour notes and how often you saw each account are shared there.");
    }

    if (!sync_enabled)
        return;

    ImGui::SameLine();
    if (Theme::Button("Sync Now"))
        SquadNotesSync::SyncNow();
    ImGui::SameLine();
    if (Theme::Button("Stop Sharing"))
    {
        SquadNotes::KeepSyncedNotes();
        Settings::SquadNotesSyncFolder.clear();
        Settings::Save(Globals::SettingsPath);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Turns the sync off and removes your file from the shared folder.\nThe notes of your friends stay in \"Merged Notes\".");

    ImGui::TextWrapped("Folder: %s", Settings::SquadNotesSyncFolder.c_str());

    if (!status.error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", status.error.c_str());
    if (status.last_sync.empty())
        return;

    std::string friends;
    for (const auto &name : status.friends)
        friends += (friends.empty() ? "" : ", ") + name;
    ImGui::TextWrapped("Last sync %s | %s", status.last_sync.c_str(),
                       friends.empty() ? "no friends in this folder yet" : ("Friends: " + friends).c_str());
    if (status.unreadable_files > 0)
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "%d file(s) in this folder cannot be read right now.", status.unreadable_files);
}

void Render::update_squad_notes_sync()
{
    auto config = std::array{Settings::SquadNotesSyncFolder, own_squad_notes_name(), Settings::SquadNotesId};
    /* wait until the name is typed to the end */
    if (config == applied_sync_config || ImGui::IsAnyItemActive())
        return;

    SquadNotesSync::Configure(config[0], config[1], config[2]);
    applied_sync_config = std::move(config);
}

void Render::render_squad_notes_sharing()
{
    static char own_name[64] = {};
    static bool own_name_initialized = false;
    if (!own_name_initialized)
    {
        strncpy_s(own_name, Settings::SquadNotesName.c_str(), _TRUNCATE);
        own_name_initialized = true;
    }

    if (FileDialog::IsOpen())
        ImGui::TextDisabled("Choosing a file...");
    else if (Theme::Button("Merge"))
    {
        squad_notes_message.clear();
        picking_sync_folder = false;
        FileDialog::OpenJson(L"Select a squad notes file to merge");
    }
    else if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Add the notes from another player's file.\nThey are shown under that player's name and do not change your own notes.");

    ImGui::SameLine();
    if (Theme::Button("Show My File"))
        show_own_squad_notes_file();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Create a file with your notes and show it in its folder, so you can send it to a friend.");

#ifdef GW2HB_WITH_GW2_RE
    ImGui::SameLine();
    const auto exported = BlockListExport::DrawButton({
        .has_note = [](const std::string &account_name)
        { return !SquadNotes::GetNote(account_name).empty(); },
        .add_note = [this](const std::string &account_name, const std::string &note)
        {
            SquadNotes::SetNote(account_name, note);
            note_buffers.erase(account_name);
        },
        .set_blocked = SquadNotes::SetBlocked,
    });
    if (exported.has_value())
    {
        squad_notes_message = exported->message;
        squad_notes_message_is_error = exported->is_error;
        if (!exported->is_error)
            ++input_generation;
    }
#endif

    ImGui::SameLine();
    ImGui::TextUnformatted("Your name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
    const auto account_name = own_account_name();
    if (ImGui::InputTextWithHint("##OwnSquadNotesName", account_name.empty() ? "Account or nickname" : account_name.c_str(), own_name, sizeof(own_name)))
        Settings::SquadNotesName = own_name;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Your friends see your notes under this name.\nLeave it empty to use your account name.");
    if (ImGui::IsItemDeactivatedAfterEdit())
        Settings::Save(Globals::SettingsPath);

    if (!squad_notes_message.empty())
        ImGui::TextColored(squad_notes_message_is_error ? ImVec4(1.0f, 0.3f, 0.3f, 1.0f) : ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                           "%s", squad_notes_message.c_str());

    if (unnamed_notes.has_value())
    {
        ImGui::TextUnformatted("Whose notes are these?");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
        /* a new ID per file, because ImGui would keep the undo history of the previous name */
        ImGui::PushID(unnamed_notes_generation);
        ImGui::InputTextWithHint("##UnnamedNotesName", "Account or nickname", unnamed_notes_name, sizeof(unnamed_notes_name));
        ImGui::PopID();
        ImGui::SameLine();
        if (Theme::Button("Merge##UnnamedNotes") && unnamed_notes_name[0] != '\0')
        {
            unnamed_notes->name = unnamed_notes_name;
            merge_squad_notes(std::move(*unnamed_notes));
            unnamed_notes.reset();
        }
        ImGui::SameLine();
        if (Theme::Button("Cancel##UnnamedNotes"))
            unnamed_notes.reset();
    }

    const auto people = SquadNotes::MergedPeople();
    if (!people.empty() && Theme::CollapsingHeader(std::format("Merged Notes ({})###MergedSquadNotes", people.size()).c_str()))
    {
        for (std::size_t index = 0; index < people.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            if (Theme::SmallButton("Remove"))
                SquadNotes::RemoveMergedNotes(index);
            ImGui::PopID();
            ImGui::SameLine();
            ImGui::Text("%s | %zu note(s) | %s", people[index].name.c_str(), people[index].note_count, people[index].updated.c_str());
        }
    }

    render_squad_notes_sync();
}

void Render::show_own_squad_notes_file()
{
    ensure_squad_notes_id();
    const auto name = own_squad_notes_name();
    auto file_name = "gw2hb_notes_" + (name.empty() ? std::string("me") : name) + ".json";
    std::ranges::replace_if(file_name, [](const char character)
                            { return std::string_view("<>:\"/\\|?*").find(character) != std::string_view::npos; }, '_');

    auto path = Globals::SquadNotesPath.parent_path() / std::u8string(file_name.begin(), file_name.end());
    squad_notes_message_is_error = !SquadNotes::WriteSharedNotes(path, SquadNotes::OwnNotes(Settings::SquadNotesId, name));
    if (squad_notes_message_is_error)
    {
        squad_notes_message = "Your file could not be written.";
        return;
    }

    squad_notes_message.clear();
    /* explorer only accepts backslashes here */
    const auto arguments = L"/select,\"" + path.make_preferred().wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", arguments.c_str(), nullptr, SW_SHOWNORMAL);
}

void Render::initialize_memory_reader()
{
#ifdef GW2HB_WITH_MEMORY_READER
    MemoryReaderPanel::Initialize({
        .load_bookmarks = []
        { return Settings::Settings.value("MemoryBookmarks", json::array()); },
        .save_bookmarks = [](const json &bookmarks)
        {
            Settings::Settings["MemoryBookmarks"] = bookmarks;
            Settings::Save(Globals::SettingsPath);
        },
    });
#endif
}

void Render::shutdown_memory_reader()
{
#ifdef GW2HB_WITH_MEMORY_READER
    MemoryReaderPanel::Shutdown();
#endif
}

void Render::merge_squad_notes(SharedNotes shared)
{
    const auto name = shared.name;
    const auto note_count = SquadNotes::CountTexts(shared);
    squad_notes_message_is_error = !SquadNotes::AddMergedNotes(std::move(shared));
    squad_notes_message = squad_notes_message_is_error ? std::format("You already have newer notes from {}.", name)
                                                       : std::format("Merged {} player note(s) from {}", note_count, name);
}

void Render::apply_picked_squad_notes_path()
{
    const auto path = FileDialog::TakeResult();
    if (!path.has_value())
        return;

    if (picking_sync_folder)
    {
        const auto folder = path->u8string();
        Settings::SquadNotesSyncFolder.assign(folder.begin(), folder.end());
        ensure_squad_notes_id();
        Settings::Save(Globals::SettingsPath);
        return;
    }

    unnamed_notes.reset();
    squad_notes_message_is_error = true;
    std::error_code error;
    auto shared = SquadNotes::ReadSharedNotes(*path);
    if (!shared.has_value())
        squad_notes_message = "That file is not a valid squad notes file.";
    else if (std::filesystem::equivalent(*path, Globals::SquadNotesPath, error) ||
             (!shared->id.empty() && shared->id == Settings::SquadNotesId))
        squad_notes_message = "That is your own file.";
    else if (SquadNotes::CountTexts(*shared) == 0)
        squad_notes_message = "No squad notes found in that file.";
    else if (!shared->name.empty())
        merge_squad_notes(std::move(*shared));
    else
    {
        squad_notes_message.clear();
        unnamed_notes = std::move(shared);
        unnamed_notes_name[0] = '\0';
        ++unnamed_notes_generation;
    }
}

void Render::squad_notes_child()
{
    const auto *rtapi = Globals::RTAPIData;
    const auto rtapi_available = rtapi != nullptr && rtapi->GameBuild != 0;

    if (!rtapi_available)
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f),
                           "RTAPI is not loaded - squad members can only be tracked while it is running.");

    const auto squad = SquadNotes::CurrentSquad();
    const auto own_notes = SquadNotes::AllNotes();
    const auto friend_notes = SquadNotes::AllFriendNotes();
    const auto shared_notes = [&](const std::string &account_name)
    {
        const auto shared = friend_notes.find(account_name);
        return shared != friend_notes.end() ? shared->second : std::vector<FriendNote>{};
    };
    const char *group_label = "Group";
    if (rtapi_available)
    {
        switch (rtapi->GroupType)
        {
        case RTAPI::EGroupType::Party:
            group_label = "Party";
            break;
        case RTAPI::EGroupType::RaidSquad:
        case RTAPI::EGroupType::Squad:
            group_label = "Squad";
            break;
        default:
            group_label = "Solo";
            break;
        }
    }

    const auto reported_count = rtapi_available ? static_cast<int>(rtapi->GroupMemberCount) : 0;
    ImGui::TextColored(Theme::AccentColor(), "%s | %zu tracked / %d reported members",
                       group_label, squad.size(), reported_count);

    /* RTAPI only announces members that join after the addon subscribed, so members who were
       already grouped up before that never show up until they rejoin. */
    if (rtapi_available && reported_count > static_cast<int>(squad.size()))
        ImGui::TextDisabled("Members who joined before GW2HB loaded are not tracked until they rejoin.");

    ImGui::Spacing();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
    const auto min_table_height = Theme::Scaled(120.0f);
    const auto tables_height = ImGui::GetContentRegionAvail().y - squad_notes_controls_height;
    const auto squad_table_height = (std::min)(tables_height / 2.0f, Theme::Scaled(260.0f));
    if (squad.empty())
    {
        ImGui::TextDisabled("Nobody in the squad right now.");
    }
    else if (ImGui::BeginTable("SquadNotesTable", 6, flags, ImVec2(0.0f, (std::max)(squad_table_height, min_table_height))))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Sub", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Account", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Character", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Seen", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Note", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        auto account_index = 0;
        for (const auto &member : squad)
        {
            next_note_row(account_index);
            ImGui::TableNextColumn();
            if (member.subgroup > 0)
                ImGui::Text("%d", member.subgroup);
            else
                ImGui::TextUnformatted("-");

            ImGui::TableNextColumn();
            if (member.is_commander)
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", member.account_name.c_str());
            else if (member.is_self)
                ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "%s", member.account_name.c_str());
            else
                ImGui::TextUnformatted(member.account_name.c_str());
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                ImGui::SetClipboardText(member.account_name.c_str());

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(member.character_name.c_str());

            ImGui::TableNextColumn();
            ImGui::TextUnformatted("You");

            ImGui::TableNextColumn();
            const auto own_note = own_notes.find(member.account_name);
            ImGui::Text("%dx", own_note != own_notes.end() ? own_note->second.times_seen : 0);

            ImGui::TableNextColumn();
            render_note_input(member.account_name);

            for (const auto &friend_note : shared_notes(member.account_name))
            {
                next_note_row(account_index);
                ImGui::TableSetColumnIndex(3);
                render_friend_name(friend_note);
                ImGui::TableNextColumn();
                ImGui::Text("%dx", friend_note.entry.times_seen);
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", friend_note.entry.note.c_str());
            }
            ++account_index;
        }

        ImGui::EndTable();
    }

    const auto controls_start = ImGui::GetCursorPosY();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    render_squad_notes_sharing();

    static char note_filter[64] = {};

    ImGui::Spacing();
    ImGui::SetNextItemWidth(Theme::Scaled(260.0f));
    ImGui::InputTextWithHint("##AccountNoteFilter", "Search notes and names", note_filter, sizeof(note_filter));
    const auto filter = to_lower(note_filter);

    if (!ImGui::BeginTabBar("##SquadNotesLists"))
        return;
    /* the first tab is the one that is open at the start */
    if (Theme::BeginTabItem("All Accounts"))
    {
        render_all_accounts(own_notes, friend_notes, filter, controls_start);
        ImGui::EndTabItem();
    }
    if (Theme::BeginTabItem("Latest Matches"))
    {
        squad_notes_controls_height = ImGui::GetCursorPosY() - controls_start;
        render_latest_matches(own_notes, friend_notes, squad, filter, (std::max)(ImGui::GetContentRegionAvail().y, min_table_height));
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void Render::render_all_accounts(const std::map<std::string, AccountNote> &own_notes, const FriendNotes &friend_notes, const std::string &filter, const float controls_start)
{
    enum Column
    {
        ACCOUNT,
        FROM,
        LAST_SEEN,
        SEEN,
        NOTE,
        ACTIONS,
        COLUMN_COUNT
    };
    static const std::string you = "You";
    static char new_account[64] = {};
    static bool only_blocked = false;
    static std::string blocked_by; // empty for anyone
    static bool hide_without_comment = false;
    const auto flags = static_cast<ImGuiTableFlags>(ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable);
    const auto min_table_height = Theme::Scaled(120.0f);
    const auto shared_notes = [&](const std::string &account_name)
    {
        const auto shared = friend_notes.find(account_name);
        return shared != friend_notes.end() ? shared->second : std::vector<FriendNote>{};
    };

    ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
    ImGui::InputTextWithHint("##NewAccountNote", "Account.1234", new_account, sizeof(new_account));
    ImGui::SameLine();
    if (Theme::Button("Add##AccountNote") && new_account[0] != '\0')
    {
        SquadNotes::AddAccount(new_account);
        new_account[0] = '\0';
    }

    auto all_notes = own_notes;
    for (const auto &[account_name, shared] : friend_notes)
    {
        if (std::ranges::any_of(shared, [](const FriendNote &friend_note)
                                { return !friend_note.entry.note.empty() || friend_note.entry.blocked; }))
            all_notes.try_emplace(account_name);
    }
    std::string account_to_remove;

    /* An account with what everybody knows about it, our own entry first */
    struct Row
    {
        const std::string *account_name;
        const AccountNote *own;
        std::vector<FriendNote> friends;
        std::vector<std::pair<std::string, const AccountNote *>> entries;
    };
    std::vector<Row> rows;
    std::set<std::string> blockers; // friends
    std::size_t blocked_count = 0;
    std::size_t own_blocked_count = 0;
    for (const auto &[account_name, own] : all_notes)
    {
        auto &row = rows.emplace_back(Row{&account_name, &own, shared_notes(account_name), {}});
        row.entries.emplace_back(you, &own);
        for (const auto &friend_note : row.friends)
        {
            row.entries.emplace_back(friend_note.friend_name, &friend_note.entry);
            if (is_blocked(friend_note.entry))
                blockers.insert(friend_note.friend_name);
        }
        if (is_blocked(own))
            ++own_blocked_count;
        if (std::ranges::any_of(row.entries, [](const auto &entry)
                                { return is_blocked(*entry.second); }))
            ++blocked_count;
    }
    /* the selected friend may have been removed */
    if (!blocked_by.empty() && blocked_by != you && !blockers.contains(blocked_by))
        blocked_by.clear();

    const auto filter_name = [](const std::string &name)
    { return "Blocked by " + (name.empty() ? std::string("anyone") : name); };
    ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
    ImGui::SetNextItemWidth(Theme::Scaled(220.0f));
    if (Theme::BeginCombo("##BlockedBy", only_blocked ? filter_name(blocked_by).c_str() : "Everyone"))
    {
        if (ImGui::Selectable("Everyone", !only_blocked))
            only_blocked = false;
        std::vector<std::string> names = {"", you};
        names.insert(names.end(), blockers.begin(), blockers.end());
        for (const auto &name : names)
        {
            if (ImGui::Selectable(filter_name(name).c_str(), only_blocked && blocked_by == name))
            {
                only_blocked = true;
                blocked_by = name;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    Theme::Checkbox("Hide Blocks Without Comment", &hide_without_comment);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Hide players whose note is only \"Blocked\".");

    std::erase_if(rows, [&](const Row &row)
                  {
                      auto has_block = false;
                      auto has_comment = false;
                      for (const auto &[name, entry] : row.entries)
                      {
                          if (only_blocked && !blocked_by.empty() && name != blocked_by)
                              continue;
                          has_block = has_block || is_blocked(*entry);
                          has_comment = has_comment || !is_without_comment(entry->note);
                      }
                      return (only_blocked && !has_block) || (hide_without_comment && has_block && !has_comment) ||
                             !matches_note_filter(*row.account_name, *row.own, row.friends, filter); });

    ImGui::TextColored(Theme::AccentColor(), "%zu blocked players, %zu by you", blocked_count, own_blocked_count);
    if (rows.size() != all_notes.size())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("| %zu of %zu accounts shown", rows.size(), all_notes.size());
    }

    squad_notes_controls_height = ImGui::GetCursorPosY() - controls_start;
    if (ImGui::BeginTable("AllAccountNotesTable", COLUMN_COUNT, flags, ImVec2(0.0f, (std::max)(ImGui::GetContentRegionAvail().y, min_table_height))))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Account", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort);
        ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Last Seen", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending);
        ImGui::TableSetupColumn("Seen", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending);
        ImGui::TableSetupColumn("Note", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##Actions", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort);
        ImGui::TableHeadersRow();

        if (const auto *specs = ImGui::TableGetSortSpecs(); specs != nullptr && specs->SpecsCount > 0)
        {
            const auto sort_by = [&](const auto &key)
            {
                if (specs->Specs[0].SortDirection == ImGuiSortDirection_Descending)
                    std::ranges::stable_sort(rows, std::greater{}, key);
                else
                    std::ranges::stable_sort(rows, std::less{}, key);
            };
            /* the rows of an account stay together, so the first one with a note decides */
            const auto first_noted = [](const Row &row)
            {
                const auto noted = std::ranges::find_if(row.entries, [](const auto &entry)
                                                        { return !entry.second->note.empty(); });
                return noted != row.entries.end() ? *noted : row.entries.front();
            };
            switch (specs->Specs[0].ColumnIndex)
            {
            case FROM:
                sort_by([&](const Row &row)
                        { return to_lower(first_noted(row).first); });
                break;
            case LAST_SEEN:
                sort_by([](const Row &row)
                        { return (std::ranges::max)(row.entries | std::views::transform([](const auto &entry)
                                                                                      { return entry.second->last_seen; })); });
                break;
            case SEEN:
                sort_by([](const Row &row)
                        { return (std::ranges::max)(row.entries | std::views::transform([](const auto &entry)
                                                                                      { return entry.second->times_seen; })); });
                break;
            case NOTE:
                sort_by([&](const Row &row)
                        { return to_lower(first_noted(row).second->note); });
                break;
            default:
                sort_by([](const Row &row)
                        { return to_lower(*row.account_name); });
            }
        }

        auto account_index = 0;
        for (const auto &row : rows)
        {
            const auto &account_name = *row.account_name;
            const auto &note = *row.own;
            next_note_row(account_index);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(account_name.c_str());
            if (ImGui::IsItemHovered() && !note.last_character.empty())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Last character: %s\nSeen %d time(s)", note.last_character.c_str(), note.times_seen);
                ImGui::EndTooltip();
            }

            ImGui::TableNextColumn();
            ImGui::TextUnformatted("You");

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(note.last_seen.c_str());

            ImGui::TableNextColumn();
            ImGui::Text("%dx", note.times_seen);

            ImGui::TableNextColumn();
            render_note_input(account_name);

            ImGui::TableNextColumn();
            if (own_notes.contains(account_name) && Theme::SmallButton(("Remove##" + account_name).c_str()))
                account_to_remove = account_name;

            for (const auto &friend_note : row.friends)
            {
                next_note_row(account_index);
                ImGui::TableSetColumnIndex(1);
                render_friend_name(friend_note);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(friend_note.entry.last_seen.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%dx", friend_note.entry.times_seen);
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", friend_note.entry.note.c_str());
            }
            ++account_index;
        }

        ImGui::EndTable();
    }

    if (!account_to_remove.empty())
    {
        SquadNotes::RemoveAccount(account_to_remove);
        note_buffers.erase(account_to_remove);
        /* new IDs for the note fields, because ImGui would apply the undo history of the removed text to the empty one */
        ++input_generation;
    }
}

void Render::render_latest_matches(const std::map<std::string, AccountNote> &own_notes, const FriendNotes &friend_notes, const std::vector<SquadMember> &squad,
                                   const std::string &filter, const float table_height)
{
    struct Match
    {
        std::string account_name;
        const AccountNote *own;
        std::vector<FriendNote> friends;
        bool is_in_squad;
    };

    const auto has_text = [](const std::string &note)
    { return note.find_first_not_of(" \t\r\n") != std::string::npos; };

    /* in the format of AccountNote::last_seen, so they can be compared as texts */
    constexpr auto SHOWN_DAYS = 7;
    const auto oldest_time = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() - std::chrono::days{SHOWN_DAYS});
    auto oldest_local = std::tm{};
    localtime_s(&oldest_local, &oldest_time);
    char oldest_shown[20] = {};
    std::strftime(oldest_shown, sizeof(oldest_shown), "%Y-%m-%d %H:%M", &oldest_local);

    std::vector<Match> matches;
    for (const auto &[account_name, own] : own_notes)
    {
        const auto member = std::ranges::find(squad, account_name, &SquadMember::account_name);
        /* who is in the squad is always shown */
        const auto is_old = member == squad.end() && own.last_seen < oldest_shown;
        if (own.last_seen.empty() || is_old || (member != squad.end() && member->is_self))
            continue;
        const auto shared = friend_notes.find(account_name);
        auto friends = shared != friend_notes.end() ? shared->second : std::vector<FriendNote>{};
        std::erase_if(friends, [&has_text](const FriendNote &friend_note)
                      { return !has_text(friend_note.entry.note); });
        if ((has_text(own.note) || !friends.empty()) && matches_note_filter(account_name, own, friends, filter))
            matches.push_back(Match{account_name, &own, std::move(friends), member != squad.end()});
    }
    if (matches.empty())
    {
        ImGui::TextDisabled(filter.empty() ? "You have not been in a group with anyone who has a note in the last 7 days." : "Nothing found.");
        return;
    }
    std::ranges::stable_sort(matches, [](const Match &lhs, const Match &rhs)
                             { return lhs.is_in_squad != rhs.is_in_squad ? lhs.is_in_squad : lhs.own->last_seen > rhs.own->last_seen; });

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
    if (!ImGui::BeginTable("LatestMatchesTable", 6, flags, ImVec2(0.0f, table_height)))
        return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Last Seen", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Account", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Character", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("From", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Seen", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Note", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();

    auto account_index = 0;
    for (const auto &[account_name, own, friends, is_in_squad] : matches)
    {
        next_note_row(account_index);
        ImGui::TableNextColumn();
        if (is_in_squad)
            ImGui::TextColored(Theme::AccentColor(), "Now");
        else
            ImGui::TextUnformatted(own->last_seen.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(account_name.c_str());
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            ImGui::SetClipboardText(account_name.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(own->last_character.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("You");
        ImGui::TableNextColumn();
        ImGui::Text("%dx", own->times_seen);
        ImGui::TableNextColumn();
        render_note_input(account_name);

        for (const auto &friend_note : friends)
        {
            next_note_row(account_index);
            ImGui::TableSetColumnIndex(3);
            render_friend_name(friend_note);
            ImGui::TableNextColumn();
            ImGui::Text("%dx", friend_note.entry.times_seen);
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", friend_note.entry.note.c_str());
        }
        ++account_index;
    }
    ImGui::EndTable();
}

void Render::request_minis()
{
    const auto token = std::wstring(Settings::APIKey.begin(), Settings::APIKey.end());
    account_minis_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/minis?access_token=" + token);
    minis_def_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/minis?lang=en&ids=all");
    mini_collections_future = HTTPClient::GetRequestAsync(MINI_COLLECTIONS_URL);
    mini_price_futures.clear();
    locked_minis.clear();
    minis = {};
}

void Render::store_minis()
{
    if (minis.loaded)
        return;

    if (account_minis_future.has_value() && minis_def_future.has_value())
    {
        if (!is_ready(*account_minis_future) || !is_ready(*minis_def_future))
            return;

        try
        {
            const auto account_json = json::parse(account_minis_future->get());
            const auto minis_json = json::parse(minis_def_future->get());
            if (account_json.is_array() && minis_json.is_array())
            {
                const auto owned = account_json.get<std::set<int>>();
                for (const auto &mini : minis_json)
                {
                    /* the API lists unreleased minis with placeholder names like "((208738))" */
                    auto name = mini.value("name", std::string{});
                    if (name.empty() || name.starts_with("(("))
                        continue;

                    if (owned.contains(mini.value("id", 0)))
                        minis.unlocked.push_back(std::move(name));
                    else
                        locked_minis.push_back(MiniEntry{mini.value("id", 0), mini.value("item_id", 0), std::move(name)});
                }
                std::ranges::sort(minis.unlocked);

                for (size_t start = 0; start < locked_minis.size(); start += MINI_PRICE_BATCH_SIZE)
                {
                    std::wstring ids;
                    for (size_t i = start; i < locked_minis.size() && i < start + MINI_PRICE_BATCH_SIZE; ++i)
                    {
                        if (!ids.empty())
                            ids += L",";
                        ids += std::to_wstring(locked_minis[i].item_id);
                    }
                    mini_price_futures.push_back(HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/commerce/prices?ids=" + ids));
                }
            }
            else
            {
                const auto &response = account_json.is_array() ? minis_json : account_json;
                minis.error = response.value("text", std::string{"Unexpected response from GW2 API."});
            }
        }
        catch (const std::exception &e)
        {
            minis.error = std::string("Failed to parse response: ") + e.what();
        }

        account_minis_future.reset();
        minis_def_future.reset();
        minis.loaded = !minis.error.empty();
        return;
    }

    if (!mini_collections_future.has_value() || !is_ready(*mini_collections_future) || !std::ranges::all_of(mini_price_futures, is_ready))
        return;

    const auto collection_names = parse_mini_collections(mini_collections_future->get());
    mini_collections_future.reset();

    std::map<std::string, LockedCollection> collections;
    for (size_t batch = 0; batch < mini_price_futures.size(); ++batch)
    {
        std::map<int, std::pair<int, int>> prices;
        auto answered = false;
        try
        {
            const auto response = json::parse(mini_price_futures[batch].get());
            if (response.is_array())
            {
                for (const auto &entry : response)
                    prices[entry.value("id", 0)] = {entry.at("buys").value("unit_price", 0), entry.at("sells").value("unit_price", 0)};
                answered = true;
            }
            else
                answered = response.value("text", std::string{}) == "all ids provided are invalid";
        }
        catch (const std::exception &)
        {
            /* handled below like any other batch without an answer */
        }
        if (!answered)
            minis.prices_incomplete = true;

        /* the API has a price entry for every tradeable item, so a mini without one is account bound */
        const auto start = batch * MINI_PRICE_BATCH_SIZE;
        for (size_t i = start; i < locked_minis.size() && i < start + MINI_PRICE_BATCH_SIZE; ++i)
        {
            auto &mini = locked_minis[i];
            const auto price = prices.find(mini.item_id);
            if (price == prices.end() && answered)
            {
                minis.account_bound.push_back(std::move(mini.name));
                continue;
            }

            const auto collection_name = collection_names.find(mini.id);
            const auto name = collection_name != collection_names.end() ? collection_name->second
                              : collection_names.empty()                ? std::string{"All Minis"}
                                                                        : std::string{"Other Minis"};
            const auto [buy_order, instant_buy] = price != prices.end() ? price->second : std::pair{0, 0};
            auto &collection = collections.try_emplace(name, LockedCollection{name}).first->second;
            add_needed_row(collection, NeededRow{std::move(mini.name), buy_order, instant_buy, price != prices.end()});
        }
    }
    mini_price_futures.clear();
    locked_minis.clear();

    for (auto &collection : collections | std::views::values)
        minis.collections.push_back(std::move(collection));
    std::ranges::sort(minis.account_bound);
    minis.loaded = true;
}

void Render::request_dyes()
{
    const auto token = std::wstring(Settings::APIKey.begin(), Settings::APIKey.end());
    account_dyes_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/dyes?access_token=" + token);
    dyes_def_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/colors?lang=en&ids=all");
    dye_prices = {};
    locked_dyes.clear();
    dyes = {};
}

void Render::store_dyes()
{
    if (dyes.loaded)
        return;

    if (account_dyes_future.has_value() && dyes_def_future.has_value())
    {
        if (!is_ready(*account_dyes_future) || !is_ready(*dyes_def_future))
            return;

        try
        {
            const auto account_json = json::parse(account_dyes_future->get());
            const auto dyes_json = json::parse(dyes_def_future->get());
            if (account_json.is_array() && dyes_json.is_array())
            {
                const auto owned = account_json.get<std::set<int>>();
                std::vector<int> item_ids;
                for (const auto &dye : dyes_json)
                {
                    /* hue, material and rarity; the dye remover is the only one without them */
                    const auto categories = dye.value("categories", std::vector<std::string>{});
                    auto name = dye.value("name", std::string{});
                    if (name.empty() || categories.size() < 3)
                        continue;

                    if (owned.contains(dye.value("id", 0)))
                    {
                        dyes.unlocked.push_back(std::move(name));
                        continue;
                    }
                    const auto item_id = dye.value("item", 0);
                    if (item_id > 0)
                        item_ids.push_back(item_id);
                    locked_dyes.push_back(DyeEntry{item_id, std::move(name), categories[2], dye.at("cloth").at("rgb").get<std::array<int, 3>>()});
                }
                std::ranges::sort(dyes.unlocked);
                dye_prices.Request(item_ids);
            }
            else
            {
                const auto &response = account_json.is_array() ? dyes_json : account_json;
                dyes.error = response.value("text", std::string{"Unexpected response from GW2 API."});
            }
        }
        catch (const std::exception &e)
        {
            dyes.error = std::string("Failed to parse response: ") + e.what();
        }

        account_dyes_future.reset();
        dyes_def_future.reset();
        dyes.loaded = !dyes.error.empty();
        return;
    }

    if (dye_prices.IsLoading())
        return;

    std::map<std::string, LockedCollection> collections;
    for (auto &dye : locked_dyes)
    {
        const auto *price = dye_prices.Find(dye.item_id);
        const auto failed = dye_prices.HasFailed(dye.item_id);
        dyes.prices_incomplete |= failed;
        /* the API has a price entry for every tradeable item, so a dye without one can't be bought there */
        if (price == nullptr && !failed)
        {
            dyes.account_bound.push_back(std::move(dye.name));
            continue;
        }

        const auto name = dye.rarity + " Dyes";
        const auto known_price = price != nullptr ? *price : ItemPrice{};
        add_needed_row(collections.try_emplace(name, LockedCollection{name}).first->second,
                       NeededRow{std::move(dye.name), known_price.buy_order, known_price.instant_buy, price != nullptr, dye.color});
    }
    locked_dyes.clear();

    for (auto &collection : collections | std::views::values)
        dyes.collections.push_back(std::move(collection));
    std::ranges::sort(dyes.account_bound);
    dyes.loaded = true;
}

void Render::render_missing_unlocks(const std::string &title, const char *column_name, const ImVec4 &color, MissingUnlocks &unlocks)
{
    size_t tradeable_count = 0;
    long long total_buy_order = 0;
    long long total_instant_buy = 0;
    for (const auto &collection : unlocks.collections)
    {
        tradeable_count += collection.rows.size();
        total_buy_order += collection.total_buy_order;
        total_instant_buy += collection.total_instant_buy;
    }

    const auto status = !unlocks.loaded          ? std::string{"loading"}
                        : !unlocks.error.empty() ? std::string{"error"}
                                               : std::to_string(tradeable_count + unlocks.account_bound.size()) + " missing";
    if (!render_section_header(title + " (" + status + ")###" + title, color))
        return;

    if (!unlocks.loaded)
    {
        ImGui::TextUnformatted("Loading...");
        return;
    }

    if (!unlocks.error.empty())
    {
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", unlocks.error.c_str());
        return;
    }

    if (unlocks.prices_incomplete)
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Some prices could not be loaded. Account bound ones may be listed as tradeable.");

    ImGui::PushID(title.c_str());
    ImGui::Indent();
    ImGui::TextColored(Theme::AccentColor(), "All tradeable");
    render_price_summary(total_buy_order, total_instant_buy);
    ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "Tradeable (%zu)", tradeable_count);
    ImGui::Separator();

    sort_collections(unlocks.collections);
    for (const auto &collection : unlocks.collections)
        render_locked_collection(collection, false);

    const auto render_name_list = [&](const std::string &label, const std::vector<std::string> &names)
    {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (!Theme::CollapsingHeader((label + " (" + std::to_string(names.size()) + ")###" + label).c_str()))
            return;

        ImGui::PushID(label.c_str());
        if (ImGui::BeginTable("NameTable", 1, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
        {
            ImGui::TableSetupColumn(column_name, ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(names.size()));
            while (clipper.Step())
            {
                for (auto index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
                {
                    const auto &name = names[static_cast<size_t>(index)];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(name.c_str());
                    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    {
                        ImGui::SetClipboardText(name.c_str());
                        copied_name_until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                        copied_name_popup_requested = true;
                    }
                }
            }

            end_table_with_pinned_header();
        }
        ImGui::PopID();
    };
    render_name_list("Account Bound", unlocks.account_bound);
    render_name_list("Unlocked", unlocks.unlocked);
    ImGui::Unindent();
    ImGui::PopID();
}

void Render::sort_collections(std::vector<LockedCollection> &collections) const
{
    const auto sort_value = [this](const LockedCollection &entry) -> long long
    {
        switch (collection_sort)
        {
        case CollectionSort::BuyOrder:
            return entry.total_buy_order;
        case CollectionSort::ItemsNeeded:
            return static_cast<long long>(entry.rows.size());
        case CollectionSort::TotalDiff:
            return entry.total_instant_buy - entry.total_buy_order;
        case CollectionSort::InstantBuy:
        default:
            return entry.total_instant_buy;
        }
    };
    std::stable_sort(collections.begin(), collections.end(),
                     [&](const LockedCollection &lhs, const LockedCollection &rhs)
                     {
                         return collections_sort_ascending
                                    ? sort_value(lhs) < sort_value(rhs)
                                    : sort_value(lhs) > sort_value(rhs);
                     });
}

void Render::render_locked_collection(const LockedCollection &entry, const bool can_skip)
{
    const auto title = entry.name + "  (" + std::to_string(entry.rows.size()) + ")";
    const auto open = Theme::CollapsingHeader((title + "###" + entry.name).c_str());

    /* the coins can't be part of the label, so they are drawn behind it on top of the header */
    const auto title_end = ImGui::GetItemRectMin().x + ImGui::GetTreeNodeToLabelSpacing() + ImGui::GetStyle().FramePadding.x + ImGui::CalcTextSize(title.c_str()).x;
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorScreenPos(ImVec2(title_end, ImGui::GetCursorScreenPos().y));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    if (entry.has_any_price)
        render_price_summary(entry.total_buy_order, entry.total_instant_buy);
    if (!open)
        return;

    auto rows = entry.rows;
    const auto sort_value = [this](const NeededRow &row) -> long long
    {
        switch (collection_sort)
        {
        case CollectionSort::BuyOrder:
            return row.buy_order;
        case CollectionSort::ItemsNeeded:
            return row.has_price ? static_cast<long long>(row.name.size()) : 0;
        case CollectionSort::TotalDiff:
            return static_cast<long long>(row.instant_buy) - row.buy_order;
        case CollectionSort::InstantBuy:
        default:
            return row.instant_buy;
        }
    };
    const auto sort_row = [&](const NeededRow &lhs, const NeededRow &rhs)
    {
        const auto lhs_value = sort_value(lhs);
        const auto rhs_value = sort_value(rhs);
        if ((lhs_value == 0) != (rhs_value == 0))
            return rhs_value == 0;
        if (lhs_value == rhs_value)
            return lhs.name < rhs.name;
        return collections_sort_ascending ? lhs_value < rhs_value : lhs_value > rhs_value;
    };
    std::stable_sort(rows.begin(), rows.end(), sort_row);

    ImGui::Spacing();
    if (can_skip && Theme::SmallButton(("Skip##" + entry.name).c_str()))
    {
        Settings::SkippedCollections.insert(entry.name);
        Settings::Save(Globals::SettingsPath);
    }

    if (!entry.extra_items.empty())
        ImGui::TextDisabled("The achievement also needs: %s", entry.extra_items.c_str());

    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (ImGui::BeginTable(("NeededItems##" + entry.name).c_str(), 4, flags))
    {
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Buy Order", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(120.0f));
        ImGui::TableSetupColumn("Instant Buy", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(120.0f));
        ImGui::TableSetupColumn("Diff", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(120.0f));
        ImGui::TableHeadersRow();

        for (const auto &row : rows)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (row.color != std::array<int, 3>{})
            {
                const auto &[red, green, blue] = row.color;
                const auto size = ImGui::GetTextLineHeight();
                const auto position = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddRectFilled(position, ImVec2(position.x + size * 1.6f, position.y + size), IM_COL32(red, green, blue, 255), 3.0f);
                ImGui::Dummy(ImVec2(size * 1.6f, size));
                ImGui::SameLine();
            }
            ImGui::TextUnformatted(row.name.c_str());
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                ImGui::SetClipboardText(row.name.c_str());
                copied_name_until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                copied_name_popup_requested = true;
            }

            ImGui::TableNextColumn();
            if (row.buy_order > 0)
                render_collection_price(row.buy_order);
            else
                ImGui::TextUnformatted("-");

            ImGui::TableNextColumn();
            if (row.instant_buy > 0)
                render_collection_price(row.instant_buy);
            else
                ImGui::TextUnformatted("-");

            ImGui::TableNextColumn();
            if (row.buy_order > 0 && row.instant_buy > 0)
                render_price_difference(static_cast<long long>(row.instant_buy) - row.buy_order);
            else
                ImGui::TextUnformatted("-");
        }

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(Theme::AccentColor(), "Total");
        ImGui::TableNextColumn();
        render_collection_price(entry.total_buy_order, Theme::AccentColor());
        ImGui::TableNextColumn();
        render_collection_price(entry.total_instant_buy, Theme::AccentColor());
        ImGui::TableNextColumn();
        render_price_difference(entry.total_instant_buy - entry.total_buy_order, Theme::AccentColor());

        end_table_with_pinned_header();
    }
}

void Render::refresh_collections()
{
    account_skins_requested = false;
    collection_prices_requested = false;
    collection_prices_loaded = false;
}

NeededRow Render::find_needed_row(const int skin_id, const std::string &skin_name) const
{
    NeededRow cheapest{skin_name, 0, 0, false};
    /* items nobody sells right now come last, and those without a buy order after them */
    const auto rank = [](const NeededRow &row)
    { return std::tuple{!row.has_price, row.instant_buy == 0, row.instant_buy, row.buy_order == 0, row.buy_order}; };
    for (const auto &[item_id, item_name] : items_with_skin(skin_id, skin_name))
    {
        const auto price = collection_item_prices.find(item_id);
        if (price == collection_item_prices.end())
            continue;

        NeededRow row{item_name, price->second.first, price->second.second, true};
        if (rank(row) < rank(cheapest))
            cheapest = std::move(row);
    }
    return cheapest;
}

void Render::render_skin_collections(const std::string &title, const SkinCollections &collections, const ImVec4 &color, const ImGuiTreeNodeFlags flags)
{
    std::vector<std::string> done;
    std::vector<std::string> skipped;
    std::vector<LockedCollection> priced;
    std::vector<LockedCollection> no_price;
    long long total_buy_order = 0;
    long long total_instant_buy = 0;
    for (const auto &[name, skins] : collections)
    {
        if (!is_open_collection(name))
        {
            (Settings::SkippedCollections.contains(name) ? skipped : done).push_back(name);
            continue;
        }

        LockedCollection entry{name};
        if (const auto extra_items = CollectionSkins::OTHER_EXTRA_ITEMS.find(name); extra_items != CollectionSkins::OTHER_EXTRA_ITEMS.end())
            entry.extra_items = extra_items->second;
        for (const auto &[skin_id, skin_name] : skins)
        {
            if (unlocked_skins.count(skin_id) == 0)
                add_needed_row(entry, find_needed_row(skin_id, skin_name));
        }
        total_buy_order += entry.total_buy_order;
        total_instant_buy += entry.total_instant_buy;
        (entry.has_any_price ? priced : no_price).push_back(std::move(entry));
    }

    if (!render_section_header(title + " (" + std::to_string(priced.size() + no_price.size()) + " open)###" + title, color, flags))
        return;

    sort_collections(priced);
    sort_collections(no_price);

    ImGui::PushID(title.c_str());
    ImGui::Indent();

    ImGui::TextColored(Theme::AccentColor(), "All open collections");
    render_price_summary(total_buy_order, total_instant_buy);
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "Locked (%zu)", priced.size());
    ImGui::Separator();

    for (const auto &entry : priced)
        render_locked_collection(entry, true);

    if (!no_price.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Locked - No Price Data (%zu)", no_price.size());
        ImGui::Separator();

        for (const auto &entry : no_price)
            render_locked_collection(entry, true);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (Theme::CollapsingHeader(("Unlocked (" + std::to_string(done.size()) + ")").c_str()))
    {
        for (const auto &name : done)
            ImGui::BulletText("%s", name.c_str());
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::SetNextItemOpen(false, ImGuiCond_Once);
    if (Theme::CollapsingHeader(("Skipped (" + std::to_string(skipped.size()) + ")").c_str()))
    {
        for (const auto &name : skipped)
        {
            ImGui::BulletText("%s", name.c_str());
            ImGui::SameLine();
            if (Theme::SmallButton(("Restore##" + name).c_str()))
            {
                Settings::SkippedCollections.erase(name);
                Settings::Save(Globals::SettingsPath);
                /* skipped collections are left out of the skin check and the price requests */
                refresh_collections();
            }
        }
    }

    ImGui::Unindent();
    ImGui::PopID();
}

void Render::collections_child()
{
    if (!account_skins_requested)
    {
        if (Settings::APIKey.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Set an API key in the Settings tab to check collections.");
            return;
        }
        const auto url = L"https://api.guildwars2.com/v2/account/skins?access_token=" +
                         std::wstring(Settings::APIKey.begin(), Settings::APIKey.end());
        account_skins_future = HTTPClient::GetRequestAsync(url);
        account_skins_requested = true;
        account_skins_loaded = false;
        account_skins_error.clear();
        request_minis();
        request_dyes();
    }

    store_minis();
    store_dyes();

    if (account_skins_future.has_value() &&
        account_skins_future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            const auto j = json::parse(account_skins_future->get());
            if (j.is_array())
            {
                unlocked_skins.clear();
                for (const auto &id : j)
                    unlocked_skins.insert(id.get<int>());

                /* only evaluate collections not already known finished, then persist the result */
                auto newly_finished = false;
                for (const auto *collections : shown_collections())
                {
                    for (const auto &[name, skin_ids] : *collections)
                    {
                        if (!is_open_collection(name))
                            continue;
                        const auto complete = !skin_ids.empty() &&
                                              std::all_of(skin_ids.begin(), skin_ids.end(),
                                                          [this](const auto &skin)
                                                          { return unlocked_skins.count(skin.first) > 0; });
                        if (complete)
                        {
                            Settings::FinishedCollections.insert(name);
                            newly_finished = true;
                        }
                    }
                }
                if (newly_finished)
                    Settings::Save(Globals::SettingsPath);
            }
            else if (j.contains("text"))
                account_skins_error = j["text"].get<std::string>();
            else
                account_skins_error = "Unexpected response from GW2 API.";
        }
        catch (const std::exception &e)
        {
            account_skins_error = std::string("Failed to parse response: ") + e.what();
        }
        account_skins_future.reset();
        account_skins_loaded = true;
    }

    /* Fetch trading-post prices for the buyable items behind every still-locked skin. */
    if (account_skins_loaded && account_skins_error.empty() && !collection_prices_requested)
    {
        collection_item_prices.clear();
        collection_price_futures.clear();

        std::set<int> needed_items;
        for (const auto *collections : shown_collections())
        {
            for (const auto &[name, skin_ids] : *collections)
            {
                if (!is_open_collection(name))
                    continue;
                for (const auto &[skin_id, skin_name] : skin_ids)
                {
                    if (unlocked_skins.count(skin_id) == 0)
                        needed_items.insert_range(items_with_skin(skin_id, skin_name) | std::views::keys);
                }
            }
        }

        const std::vector<int> ids(needed_items.begin(), needed_items.end());
        constexpr size_t batch_size = 200;
        for (size_t start = 0; start < ids.size(); start += batch_size)
        {
            std::string id_param;
            for (size_t i = start; i < ids.size() && i < start + batch_size; ++i)
            {
                if (!id_param.empty())
                    id_param += ",";
                id_param += std::to_string(ids[i]);
            }
            const auto url = L"https://api.guildwars2.com/v2/commerce/prices?ids=" +
                             std::wstring(id_param.begin(), id_param.end());
            collection_price_futures.push_back(HTTPClient::GetRequestAsync(url));
        }

        collection_prices_requested = true;
        collection_prices_loaded = collection_price_futures.empty();
    }

    if (collection_prices_requested && !collection_prices_loaded)
    {
        const auto all_ready = std::all_of(collection_price_futures.begin(), collection_price_futures.end(),
                                           [](std::future<std::string> &f)
                                           { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
        if (all_ready)
        {
            for (auto &f : collection_price_futures)
            {
                try
                {
                    const auto j = json::parse(f.get());
                    if (!j.is_array())
                        continue;
                    for (const auto &entry : j)
                    {
                        const auto id = entry.value("id", 0);
                        const auto buy = entry.contains("buys") && !entry["buys"].is_null()
                                             ? entry["buys"].value("unit_price", 0)
                                             : 0;
                        const auto sell = entry.contains("sells") && !entry["sells"].is_null()
                                              ? entry["sells"].value("unit_price", 0)
                                              : 0;
                        collection_item_prices[id] = {buy, sell};
                    }
                }
                catch (const std::exception &)
                {
                    /* skip a malformed price batch; remaining items just show as unavailable */
                }
            }
            collection_price_futures.clear();
            collection_prices_loaded = true;
        }
    }

    if (Theme::Button("Check for newly finished"))
        refresh_collections();

    ImGui::SameLine();
    if (!account_skins_loaded)
        ImGui::TextUnformatted("Loading...");
    else if (!account_skins_error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", account_skins_error.c_str());

    if (CollectionSkins::COLLECTIONS.empty())
    {
        ImGui::TextUnformatted("No collection data. Run scripts/scrape_bl_collections.py to populate it.");
        ImGui::Spacing();
        render_missing_unlocks("Minis", "Mini", MINIS_SECTION_COLOR, minis);
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        render_missing_unlocks("Dyes", "Dye", DYES_SECTION_COLOR, dyes);
        return;
    }

    ImGui::TextUnformatted("Sort:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(130.0f));
    constexpr std::array sort_options = {
        std::pair{CollectionSort::InstantBuy, "Insta buy"},
        std::pair{CollectionSort::BuyOrder, "Order"},
        std::pair{CollectionSort::ItemsNeeded, "Items needed"},
        std::pair{CollectionSort::TotalDiff, "Total diff"},
    };
    const auto selected_sort = std::find_if(sort_options.begin(), sort_options.end(),
                                            [this](const auto &option)
                                            { return option.first == collection_sort; });
    const auto *sort_preview = selected_sort != sort_options.end() ? selected_sort->second : "Insta buy";
    if (Theme::BeginCombo("##CollectionsSort", sort_preview))
    {
        for (const auto &[sort, label] : sort_options)
        {
            const auto selected = collection_sort == sort;
            if (ImGui::Selectable(label, selected))
                collection_sort = sort;
            if (selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(100.0f));
    const char *direction_labels[] = {"Ascending", "Descending"};
    auto direction_index = collections_sort_ascending ? 0 : 1;
    if (Theme::Combo("##CollectionsSortDirection", &direction_index, direction_labels, IM_ARRAYSIZE(direction_labels)))
        collections_sort_ascending = direction_index == 0;

    ImGui::Separator();

    ImGui::BeginChild("CollectionsContent");

    render_skin_collections("Black Lion Weapon Collection", CollectionSkins::COLLECTIONS, WEAPONS_SECTION_COLOR, ImGuiTreeNodeFlags_DefaultOpen);
    if (Settings::ShowOtherCollections)
    {
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        render_skin_collections("Weapon Collection", CollectionSkins::OTHER_COLLECTIONS, OTHER_WEAPONS_SECTION_COLOR, ImGuiTreeNodeFlags_None);
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        render_skin_collections("Armor", CollectionSkins::ARMOR_COLLECTIONS, ARMOR_SECTION_COLOR, ImGuiTreeNodeFlags_None);
    }

    ImGui::Dummy(ImVec2(0.0f, 12.0f));
    render_missing_unlocks("Minis", "Mini", MINIS_SECTION_COLOR, minis);
    ImGui::Dummy(ImVec2(0.0f, 12.0f));
    render_missing_unlocks("Dyes", "Dye", DYES_SECTION_COLOR, dyes);

    if (copied_name_popup_requested)
    {
        ImGui::OpenPopup("NameCopiedPopup");
        copied_name_popup_requested = false;
    }

    if (ImGui::BeginPopup("NameCopiedPopup", ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Name copied");
        if (std::chrono::steady_clock::now() >= copied_name_until)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::EndChild();
}

void Render::delivery_child(const std::string &api_key)
{
    auto &delivery = delivery_boxes[api_key];
    if (!delivery.requested)
    {
        if (api_key.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Set an API key in the Settings tab to check the delivery box.");
            return;
        }
        const auto url = L"https://api.guildwars2.com/v2/commerce/delivery?access_token=" +
                         std::wstring(api_key.begin(), api_key.end());
        delivery.future = HTTPClient::GetRequestAsync(url);
        delivery.requested = true;
        delivery.loaded = false;
        delivery.error.clear();
        delivery.names_requested = false;
        delivery.names_loaded = false;
    }

    if (delivery.future.has_value() &&
        delivery.future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            const auto j = json::parse(delivery.future->get());
            if (j.is_object() && j.contains("items"))
            {
                delivery.coins = j.value("coins", 0LL);
                delivery.items.clear();
                for (const auto &item : j["items"])
                    delivery.items.emplace_back(item.value("id", 0), item.value("count", 0));
            }
            else if (j.contains("text"))
                delivery.error = j["text"].get<std::string>();
            else
                delivery.error = "Unexpected response from GW2 API.";
        }
        catch (const std::exception &e)
        {
            delivery.error = std::string("Failed to parse response: ") + e.what();
        }
        delivery.future.reset();
        delivery.loaded = true;
    }

    /* resolve item names for everything currently sitting in the delivery box */
    if (delivery.loaded && delivery.error.empty() && !delivery.names_requested)
    {
        delivery.name_futures.clear();

        std::vector<int> ids;
        for (const auto &[id, count] : delivery.items)
            if (delivery_item_names.find(id) == delivery_item_names.end())
                ids.push_back(id);

        constexpr size_t batch_size = 200;
        for (size_t start = 0; start < ids.size(); start += batch_size)
        {
            std::string id_param;
            for (size_t i = start; i < ids.size() && i < start + batch_size; ++i)
            {
                if (!id_param.empty())
                    id_param += ",";
                id_param += std::to_string(ids[i]);
            }
            const auto url = L"https://api.guildwars2.com/v2/items?ids=" +
                             std::wstring(id_param.begin(), id_param.end());
            delivery.name_futures.push_back(HTTPClient::GetRequestAsync(url));
        }

        delivery.names_requested = true;
        delivery.names_loaded = delivery.name_futures.empty();
    }

    if (delivery.names_requested && !delivery.names_loaded)
    {
        const auto all_ready = std::all_of(delivery.name_futures.begin(), delivery.name_futures.end(),
                                           [](std::future<std::string> &f)
                                           { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
        if (all_ready)
        {
            for (auto &f : delivery.name_futures)
            {
                try
                {
                    const auto j = json::parse(f.get());
                    if (!j.is_array())
                        continue;
                    for (const auto &entry : j)
                        delivery_item_names[entry.value("id", 0)] = entry.value("name", std::string{});
                }
                catch (const std::exception &)
                {
                    /* skip a malformed batch; those items just fall back to their id */
                }
            }
            delivery.name_futures.clear();
            delivery.names_loaded = true;
        }
    }

    if (Theme::Button("Refresh Delivery Box"))
    {
        delivery.requested = false;
        delivery.names_requested = false;
        delivery.names_loaded = false;
    }

    ImGui::SameLine();
    if (!delivery.loaded)
        ImGui::TextUnformatted("Loading...");
    else if (!delivery.error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s", delivery.error.c_str());

    ImGui::Spacing();

    if (!delivery.loaded || !delivery.error.empty())
        return;

    ImGui::TextUnformatted("Coins to collect:");
    ImGui::SameLine();
    Theme::CoinText(delivery.coins);

    ImGui::Spacing();

    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (!ImGui::BeginTable("DeliveryItemsTable", 2, flags))
        return;

    ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Count", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(80.0f));
    ImGui::TableHeadersRow();

    if (delivery.items.empty())
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("No items to pick up.");
    }

    for (const auto &[id, count] : delivery.items)
    {
        const auto name_it = delivery_item_names.find(id);
        const auto name = name_it != delivery_item_names.end() && !name_it->second.empty()
                              ? name_it->second
                              : std::string("Item #") + std::to_string(id);

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(name.c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%d", count);
    }

    ImGui::EndTable();
}

void Render::watchlist_child()
{
    static char item_id_input[16] = {};
    static char item_name_input[64] = {};

    ImGui::TextUnformatted("Add Item ID");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(120.0f));
    const auto id_submitted = ImGui::InputText("##WatchlistItemId", item_id_input, sizeof(item_id_input), ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::TextUnformatted("Name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
    const auto name_submitted = ImGui::InputText("##WatchlistItemName", item_name_input, sizeof(item_name_input), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (Theme::Button("Add##Watchlist") || id_submitted || name_submitted)
    {
        const auto item_id = std::atoi(item_id_input);
        auto &custom_items = Settings::CustomItems;
        const auto already_tracked = std::find_if(custom_items.begin(), custom_items.end(), [item_id](const auto &custom_item)
                                                  { return custom_item.item_id == item_id; });
        if (item_id > 0 && already_tracked == custom_items.end())
        {
            custom_items.push_back(CustomItem{item_id, item_name_input});
            Settings::WatchlistPriceAlerts.push_back(WatchlistPriceAlert{.item_id = item_id});
            Settings::Save(Globals::SettingsPath);
            data.requested = false;
        }
        item_id_input[0] = '\0';
        item_name_input[0] = '\0';
    }

    ImGui::Spacing();

    if (Settings::CustomItems.empty())
    {
        ImGui::TextUnformatted("No custom item IDs added yet. GW2 TP prices (buy/sell/flip) will show here.");
        return;
    }

    auto settings_changed = false;
    for (const auto &custom_item : Settings::CustomItems)
    {
        const auto alert = std::find_if(Settings::WatchlistPriceAlerts.begin(), Settings::WatchlistPriceAlerts.end(), [&](const auto &candidate)
                                        { return candidate.item_id == custom_item.item_id; });
        if (alert == Settings::WatchlistPriceAlerts.end())
        {
            Settings::WatchlistPriceAlerts.push_back(WatchlistPriceAlert{.item_id = custom_item.item_id});
            settings_changed = true;
        }
    }

    auto remove_id = -1;
    auto layout = Theme::ColumnLayout{};
    for (const auto &custom_item : Settings::CustomItems)
    {
        const auto item_id = custom_item.item_id;
        const auto display_name = custom_item.name.empty() ? std::to_string(item_id) : custom_item.name;
        layout.BeginItem();
        ImGui::PushID(item_id);

        if (Theme::SmallButton(("Remove##" + std::to_string(item_id)).c_str()))
            remove_id = item_id;

        auto &alert = *std::find_if(Settings::WatchlistPriceAlerts.begin(), Settings::WatchlistPriceAlerts.end(), [item_id](const auto &candidate)
                                    { return candidate.item_id == item_id; });
        ImGui::SameLine();
        ImGui::TextDisabled("Price alerts (0 disables)");
        if (render_price_threshold_input("Buy >=", "BuyAlert", alert.buy_threshold))
        {
            alert.buy_crossed = false;
            watchlist_poll_time.reset();
            settings_changed = true;
        }
        if (render_price_threshold_input("Sell <=", "SellAlert", alert.sell_threshold))
        {
            alert.sell_crossed = false;
            watchlist_poll_time.reset();
            settings_changed = true;
        }

        render_custom_item_table("custom_" + std::to_string(item_id), display_name, layout.ItemWidth());

        ImGui::PopID();
        layout.EndItem();
    }
    layout.End();

    if (remove_id != -1)
    {
        auto &custom_items = Settings::CustomItems;
        custom_items.erase(std::remove_if(custom_items.begin(), custom_items.end(), [remove_id](const auto &custom_item)
                                          { return custom_item.item_id == remove_id; }),
                           custom_items.end());
        Settings::WatchlistPriceAlerts.erase(
            std::remove_if(Settings::WatchlistPriceAlerts.begin(), Settings::WatchlistPriceAlerts.end(), [remove_id](const auto &alert)
                           { return alert.item_id == remove_id; }),
            Settings::WatchlistPriceAlerts.end());
        watchlist_price_alert_notifications.erase(
            std::remove_if(watchlist_price_alert_notifications.begin(), watchlist_price_alert_notifications.end(), [remove_id](const auto &notification)
                           { return notification.item_id == remove_id; }),
            watchlist_price_alert_notifications.end());
        pending_watchlist_price_alert_notifications.erase(
            std::remove_if(pending_watchlist_price_alert_notifications.begin(), pending_watchlist_price_alert_notifications.end(), [remove_id](const auto &notification)
                           { return notification.item_id == remove_id; }),
            pending_watchlist_price_alert_notifications.end());
        data.api_data.erase("custom_" + std::to_string(remove_id));
        settings_changed = true;
    }

    if (settings_changed)
        Settings::Save(Globals::SettingsPath);
}

void Render::update_watchlist_price_alerts()
{
    static constexpr auto POLL_INTERVAL = std::chrono::seconds(60);

    /* wait until a threshold is typed to the end */
    if (ImGui::IsAnyItemActive())
        return;

    const auto now = std::chrono::steady_clock::now();
    if (!watchlist_poll_time.has_value() || now - *watchlist_poll_time >= POLL_INTERVAL)
    {
        std::vector<int> item_ids;
        for (const auto &alert : Settings::WatchlistPriceAlerts)
        {
            if ((alert.buy_threshold > 0 && !alert.buy_crossed) || (alert.sell_threshold > 0 && !alert.sell_crossed))
                item_ids.push_back(alert.item_id);
        }
        watchlist_prices.Request(item_ids);
        watchlist_poll_time = now;
        watchlist_alerts_evaluated = item_ids.empty();
    }

    if (watchlist_alerts_evaluated || watchlist_prices.IsLoading())
        return;

    watchlist_alerts_evaluated = true;
    auto settings_changed = false;

    for (auto &alert : Settings::WatchlistPriceAlerts)
    {
        const auto custom_item = std::find_if(Settings::CustomItems.begin(), Settings::CustomItems.end(), [&](const auto &item)
                                              { return item.item_id == alert.item_id; });
        const auto *price = watchlist_prices.Find(alert.item_id);
        if (custom_item == Settings::CustomItems.end() || price == nullptr || watchlist_prices.HasFailed(alert.item_id))
            continue;

        const auto item_name = custom_item->name.empty() ? "Item #" + std::to_string(alert.item_id) : custom_item->name;
        const auto evaluate = [&](const int current_price, const int threshold, bool &was_crossed, const bool is_buy_alert)
        {
            if (current_price <= 0)
                return;

            const auto crossed = threshold > 0 && (is_buy_alert ? current_price >= threshold : current_price <= threshold);
            /* only once, until the threshold is changed */
            if (crossed && !was_crossed)
            {
                was_crossed = true;
                settings_changed = true;
                pending_watchlist_price_alert_notifications.push_back(PriceAlertNotification{
                    .item_id = alert.item_id,
                    .item_name = item_name,
                    .current_price = current_price,
                    .threshold = threshold,
                    .is_buy_alert = is_buy_alert,
                    .created_at = now,
                });
            }
        };

        evaluate(price->buy_order, alert.buy_threshold, alert.buy_crossed, true);
        evaluate(price->instant_buy, alert.sell_threshold, alert.sell_crossed, false);
    }

    if (settings_changed)
        Settings::Save(Globals::SettingsPath);
}

void Render::update_outdated_order_notifications()
{
    if (!Settings::ShowOutdatedOrders)
        return;

    static constexpr auto POLL_INTERVAL = std::chrono::seconds(60);
    static constexpr std::size_t MAX_REMEMBERED_ORDERS = 1000;

    const auto now = std::chrono::steady_clock::now();
    const auto accounts = order_popup_accounts();
    auto settings_changed = false;
    auto are_all_loaded = true;
    for (const auto &[account_name, api_key] : accounts)
    {
        auto &my_orders = data.my_orders[api_key];
        auto &poll = outdated_polls[api_key];

        if (!poll.is_started || (now - poll.time) >= POLL_INTERVAL)
        {
            /* force a fresh poll, but only every POLL_INTERVAL so we don't clobber the tab's request each frame */
            my_orders.requested = false;
            my_orders.request(api_key);
            poll.time = now;
            poll.is_started = true;
        }

        my_orders.store();

        /* a failed poll says nothing about the orders */
        if (!my_orders.loaded || !my_orders.error.empty())
        {
            are_all_loaded = false;
            continue;
        }

        const auto account = api_key == Settings::APIKey ? std::string{} : account_name;
        const auto add_new_notifications = [&](const std::vector<MyOrderEntry> &outdated, const std::vector<MyOrderEntry> &leading, const bool is_buy)
        {
            for (const auto &order : outdated)
            {
                if (Settings::NotifiedOutdatedOrderIds.contains(order.order_id))
                    continue;

                /* one popup per item, no matter how many orders it has or how often they get outdated */
                const auto announced = [&](const MyOrderEntry &other)
                { return other.item_id == order.item_id && Settings::NotifiedOutdatedOrderIds.contains(other.order_id); };
                const auto item_announced = std::ranges::any_of(outdated, announced) || std::ranges::any_of(leading, announced);

                /* persisted so a restart won't re-trigger a popup already shown for this order */
                Settings::NotifiedOutdatedOrderIds.insert(order.order_id);
                settings_changed = true;

                /* don't spam notifications for orders that were already outdated when the addon started */
                if (item_announced || !poll.has_baseline)
                    continue;

                pending_outdated_order_notifications.push_back(OutdatedOrderNotification{
                    .item_id = order.item_id,
                    .item_name = order.item_name,
                    .my_price = order.my_price,
                    .curr_price = order.curr_price,
                    .is_buy = is_buy,
                    .created_at = now,
                    .account = account,
                });
            }
        };

        add_new_notifications(my_orders.buys, my_orders.buys_current, true);
        add_new_notifications(my_orders.sells, my_orders.sells_current, false);
        poll.has_baseline = true;
    }

    if (!settings_changed)
        return;

    /* an order can be missing in a single response, so only forget the gone ones when the list gets long */
    if (are_all_loaded && Settings::NotifiedOutdatedOrderIds.size() > MAX_REMEMBERED_ORDERS)
    {
        std::set<long long> current_ids;
        for (const auto &[account_name, api_key] : accounts)
        {
            const auto &my_orders = data.my_orders[api_key];
            for (const auto *orders : {&my_orders.buys, &my_orders.sells, &my_orders.buys_current, &my_orders.sells_current})
                for (const auto &order : *orders)
                    current_ids.insert(order.order_id);
        }
        std::erase_if(Settings::NotifiedOutdatedOrderIds, [&](const long long order_id)
                      { return !current_ids.contains(order_id); });
    }
    Settings::Save(Globals::SettingsPath);
}

void Render::update_filled_order_notifications()
{
    static constexpr std::size_t MAX_POPUPS = 4; // at once

    if (!Settings::ShowFilledOrders)
        return;

    for (const auto &[account_name, api_key] : order_popup_accounts())
    {
        auto filled_orders = TradeHistory::PollFilledOrders(api_key);
        std::ranges::sort(filled_orders, std::greater{}, &TradeHistory::FilledOrder::total);
        for (const auto &order : filled_orders | std::views::take(MAX_POPUPS))
        {
            pending_filled_order_notifications.push_back(FilledOrderNotification{
                .item_id = order.item_id,
                .item_name = Trading::ItemName(order.item_id),
                .quantity = order.quantity,
                .total = order.is_buy ? order.total : Trading::AfterFees(order.total),
                .is_buy = order.is_buy,
                .account = api_key == Settings::APIKey ? std::string{} : account_name,
            });
        }
        if (filled_orders.size() > MAX_POPUPS)
            pending_filled_order_notifications.back().other_items = filled_orders.size() - MAX_POPUPS;
    }
}

void Render::render_filled_order_notifications(float &offset_y)
{
    if (!Settings::ShowFilledOrders)
        return;

    show_pending_notifications(pending_filled_order_notifications, filled_order_notifications);
    std::erase_if(filled_order_notifications, [&offset_y](const FilledOrderNotification &notification)
                  {
                      const auto popup = Popup{
                          .id = "FilledOrder" + notification.account + std::to_string(notification.item_id) + (notification.is_buy ? "Buy" : "Sell") + std::to_string(notification.created_at.time_since_epoch().count()),
                          .title = order_popup_title(notification.is_buy ? "Bought" : "Sold", notification.account),
                          .color = ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                          .icon = Icons::FromItem(notification.item_id),
                          .icon_letter = notification.item_name.empty() ? '?' : notification.item_name.front(),
                          .age = seconds_since(notification.created_at),
                          .duration = static_cast<float>(Settings::PopupSeconds),
                      };
                      return !popup.Render(offset_y, [&notification]
                                           {
                                               ImGui::Text("%dx %s", notification.quantity, notification.item_name.c_str());
                                               render_popup_price(notification.is_buy ? "Paid" : "After Fees", notification.total);
                                               if (notification.other_items > 0)
                                                   ImGui::TextDisabled("and %zu more in the delivery box", notification.other_items); }); });
}

void Render::render_squad_note_notifications(float &offset_y)
{
    std::ranges::move(SquadNotes::TakeNotedJoins(), std::back_inserter(squad_note_notifications));
    if (squad_note_notifications.empty())
        return;

    /* one at a time; combat only holds back the next one, so each is shown once and for its full time */
    auto &notification = squad_note_notifications.front();
    if (notification.shown_seconds == 0.0f && Settings::HideNotificationsInCombat && Globals::IsInCombat())
        return;

    const auto popup = Popup{
        .id = "SquadNoteJoin" + notification.account_name,
        .title = notification.account_name + " joined",
        .color = ImVec4(0.5f, 0.8f, 1.0f, 1.0f),
        .icon_letter = notification.account_name.empty() ? '?' : notification.account_name.front(),
        .width = 280.0f,
        .age = notification.shown_seconds,
        .duration = static_cast<float>(Settings::PopupSeconds),
    };
    const auto is_shown = popup.Render(offset_y, [&notification]
                                       {
                                           if (!notification.character_name.empty())
                                               ImGui::TextDisabled("%s", notification.character_name.c_str());
                                           ImGui::TextDisabled("You have seen them %dx", notification.times_seen);
                                           if (!notification.note.empty())
                                           {
                                               ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "Your note");
                                               ImGui::TextUnformatted(notification.note.c_str());
                                           }
                                           render_friend_notes(notification.friend_notes); });

    /* counts drawn time only, because nothing is drawn in loading screens or while the map is open */
    notification.shown_seconds += (std::min)(ImGui::GetIO().DeltaTime, 0.1f);
    if (!is_shown)
        squad_note_notifications.erase(squad_note_notifications.begin());
}

void Render::render_outdated_order_notifications(float &offset_y)
{
    if (!Settings::ShowOutdatedOrders)
        return;

    show_pending_notifications(pending_outdated_order_notifications, outdated_order_notifications);
    std::erase_if(outdated_order_notifications, [&offset_y](const OutdatedOrderNotification &notification)
                  {
                      const auto popup = Popup{
                          .id = "OutdatedOrder" + notification.account + std::to_string(notification.item_id) + (notification.is_buy ? "Buy" : "Sell"),
                          .title = order_popup_title(notification.is_buy ? "Outdated Buy Order" : "Outdated Sell Order", notification.account),
                          .color = ImVec4(1.0f, 0.8f, 0.2f, 1.0f),
                          .icon = Icons::FromItem(notification.item_id),
                          .icon_letter = notification.item_name.empty() ? '?' : notification.item_name.front(),
                          .age = seconds_since(notification.created_at),
                          .duration = static_cast<float>(Settings::PopupSeconds),
                      };
                      return !popup.Render(offset_y, [&notification]
                                           {
                                               ImGui::TextUnformatted(notification.item_name.c_str());
                                               render_popup_price("My Price", notification.my_price);
                                               render_popup_price("Curr Price", notification.curr_price); }); });
}

void Render::render_watchlist_price_alert_notifications()
{
    show_pending_notifications(pending_watchlist_price_alert_notifications, watchlist_price_alert_notifications);
    auto offset_y = POPUP_START_Y;
    std::erase_if(watchlist_price_alert_notifications, [&offset_y](const PriceAlertNotification &notification)
                  {
                      const auto popup = Popup{
                          .id = "PriceAlert" + std::to_string(notification.item_id) + (notification.is_buy_alert ? "Buy" : "Sell"),
                          .title = notification.is_buy_alert ? "Buy Price Alert" : "Sell Price Alert",
                          .color = ImVec4(0.4f, 1.0f, 0.4f, 1.0f),
                          .icon = Icons::FromItem(notification.item_id),
                          .icon_letter = notification.item_name.empty() ? '?' : notification.item_name.front(),
                          .on_right_side = true,
                          .width = 280.0f,
                          .age = seconds_since(notification.created_at),
                          .duration = static_cast<float>(Settings::PopupSeconds),
                      };
                      return !popup.Render(offset_y, [&notification]
                                           {
                                               ImGui::TextUnformatted(notification.item_name.c_str());
                                               render_popup_price("Current", notification.current_price);
                                               render_popup_price("Threshold", notification.threshold); }); });
}

/* The weekly raid and strike clears of the main account for the boss wheel. */
void Render::update_wheel_clears()
{
    static constexpr auto REFRESH_INTERVAL = std::chrono::minutes(5);

    const auto now = std::chrono::steady_clock::now();
    if (wheel_clears_key != Settings::APIKey || now - wheel_clears_time >= REFRESH_INTERVAL)
    {
        if (wheel_clears_key != Settings::APIKey)
        {
            wheel_raid_clears.clear();
            wheel_strike_clears.clear();
            wheel_clears_hint = "Loading...";
        }
        wheel_clears_key = Settings::APIKey;
        wheel_clears_time = now;
        wheel_raids_future.reset();
        wheel_strikes_future.reset();
        if (wheel_clears_key->empty())
        {
            wheel_clears_hint = "Needs an API key, see the Settings tab.";
            return;
        }
        const auto token = std::wstring(wheel_clears_key->begin(), wheel_clears_key->end());
        wheel_raids_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/raids?access_token=" + token);
        wheel_strikes_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/achievements?id=9125&access_token=" + token);
    }

    if (!wheel_raids_future.has_value() || !wheel_strikes_future.has_value() || !is_ready(*wheel_raids_future) || !is_ready(*wheel_strikes_future))
        return;

    try
    {
        const auto raids = json::parse(wheel_raids_future->get());
        const auto strikes = json::parse(wheel_strikes_future->get());
        if (raids.is_array())
            wheel_raid_clears = raids.get<std::set<std::string>>();
        const auto has_strikes = parse_weekly_strike_achievement(strikes, wheel_strike_clears);
        wheel_clears_hint = raids.is_array() && has_strikes ? "" : "Some clears could not be loaded.";
    }
    catch (const std::exception &)
    {
        wheel_clears_hint = "The clears could not be loaded.";
    }
    wheel_raids_future.reset();
    wheel_strikes_future.reset();
}

void Render::roulette_child()
{
    update_wheel_clears();

    std::vector<BossWheel::Boss> bosses;
    for (auto index = 0; index < static_cast<int>(DailyRaidBounty::Count); ++index)
    {
        const auto bounty = static_cast<DailyRaidBounty>(index);
        const auto matches = [bounty](const std::string &event_id)
        { return raid_event_matches_bounty(event_id, bounty); };
        bosses.push_back(BossWheel::Boss{daily_raid_bounty_name(bounty), wheel_category(bounty), has_challenge_mode(bounty),
                                         std::ranges::any_of(wheel_raid_clears, matches) || std::ranges::any_of(wheel_strike_clears, matches)});
    }

    std::vector<BossWheel::Player> players;
    for (const auto &member : SquadNotes::CurrentSquad())
        players.push_back(BossWheel::Player{member.account_name.empty() ? member.character_name : member.account_name, member.subgroup, member.is_self});

    const auto *rtapi = Globals::RTAPIData;
    std::string squad_hint;
    if (rtapi == nullptr || rtapi->GameBuild == 0)
        squad_hint = "Your squad can only be seen while RTAPI is running, but you can add players by hand.";
    else if (rtapi->GroupMemberCount > players.size())
        squad_hint = std::format("{} members joined before the addon was loaded. You can add them by hand.", rtapi->GroupMemberCount - players.size());

    /* The size of the wheels depends on the width, so there is always space for the scrollbar. They would flicker otherwise. */
    const auto width = ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize;
    /* without RTAPI it is not known whether there is a squad */
    const auto is_squad_shown = rtapi == nullptr || rtapi->GameBuild == 0 || (rtapi->GroupType != RTAPI::EGroupType::None && rtapi->GroupMemberCount > 1);
    BossWheel::Render(width, bosses, wheel_clears_hint, players, is_squad_shown, squad_hint, own_account_name());
}

void Render::calculators_child()
{
    const auto window_width = ImGui::GetWindowContentRegionWidth();

    ImGui::BeginChild("CalculatorsContent", ImVec2(window_width, -1.0), false, ImGuiWindowFlags_AlwaysAutoResize);

    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto item_spacing = ImGui::GetStyle().ItemSpacing.x;
    const auto side_by_side = available_width >= Theme::Scaled(688.0f);
    const auto child_width = side_by_side ? (available_width - item_spacing) * 0.5f : available_width;

    RenderUI::render_profit_calculator(child_width);
    if (side_by_side)
        ImGui::SameLine();
    RenderUI::render_gem_gold_calculator(child_width);

#ifndef PUBLIC_COMPILE
    RenderUI::render_krait_materials_calculator(data, child_width, side_by_side);
#endif
    Conversions::render_currency_converter(available_width);
    Conversions::render_salvage_calculator(available_width);

    ImGui::EndChild();
}

/* as they are passed to render_tab in Render::render */
#ifdef PUBLIC_COMPILE
static constexpr std::array TAB_NAMES = {"Collections", "Completions", "Characters", "Roulette", "Wingman", "Fashion", "Settings"};
#else
static constexpr std::array TAB_NAMES = {"Prices", "Orders", "Calculators", "Collections", "Completions", "Characters",
                                         "Squad Notes", "Roulette", "Wingman", "Fashion", "Settings"};
#endif

void Render::settings_child()
{
    const auto checkbox = [](const char *label, bool &value)
    {
        if (Theme::Checkbox(label, &value))
            Settings::Save(Globals::SettingsPath);
    };

    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto side_by_side = available_width >= Theme::Scaled(688.0f);
    const auto card_width = side_by_side ? (available_width - ImGui::GetStyle().ItemSpacing.x) * 0.5f : available_width;
    const auto card_size = ImVec2(card_width, Theme::CardHeight(0, 3));
#ifdef PUBLIC_COMPILE
    constexpr auto GENERAL_ROWS = 5;
#else
    constexpr auto GENERAL_ROWS = 7; // with the settings of the popups
    const auto tall_card_size = ImVec2(card_width, Theme::CardHeight(0, 4));
#endif
    /* a label and a list to choose from */
    const auto begin_choice = [](const char *label, const std::string &preview)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
        return Theme::BeginCombo((std::string("##") + label).c_str(), preview.c_str());
    };

    /* header, main account, the other accounts and the row to add one */
    const auto &style = ImGui::GetStyle();
    const auto api_keys_table_height = ImGui::GetTextLineHeight() + style.CellPadding.y * 2.0f +
                                       (ImGui::GetFrameHeight() + style.CellPadding.y * 2.0f) * static_cast<float>(Settings::SecondaryAPIKeys.size() + 2);
    Theme::BeginCard("General", ImVec2(available_width, Theme::CardHeight(1, GENERAL_ROWS, api_keys_table_height + style.ItemSpacing.y * 3.0f)));
    render_api_keys();
    ImGui::Spacing();
    render_appearance_settings();
#ifndef PUBLIC_COMPILE
    checkbox("Hide Notifications While In Combat", Settings::HideNotificationsInCombat);
    const auto seconds_text = [](const int seconds)
    { return std::to_string(seconds) + " seconds"; };
    if (begin_choice("Popup Duration", seconds_text(Settings::PopupSeconds)))
    {
        for (const auto seconds : {5, 10, 15, 20, 30, 60})
        {
            if (ImGui::Selectable(seconds_text(seconds).c_str(), Settings::PopupSeconds == seconds))
            {
                Settings::PopupSeconds = seconds;
                Settings::Save(Globals::SettingsPath);
            }
        }
        ImGui::EndCombo();
    }
#endif
    if (begin_choice("Start Tab", Settings::StartTab.empty() ? "Last Used" : Settings::StartTab))
    {
        const auto choice = [](const char *label, const std::string &tab)
        {
            if (ImGui::Selectable(label, Settings::StartTab == tab))
            {
                Settings::StartTab = tab;
                Settings::Save(Globals::SettingsPath);
            }
        };
        choice("Last Used", "");
        for (const auto *tab : TAB_NAMES)
            choice(tab, tab);
        ImGui::EndCombo();
    }
    if (Theme::Button("Open Settings Folder"))
    {
        const auto settings_folder = Globals::SettingsPath.parent_path().string();
        ShellExecuteA(nullptr, "open", settings_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    Theme::EndCard();

#ifdef PUBLIC_COMPILE
    Theme::BeginCard("Tabs", ImVec2(available_width, Theme::CardHeight(0, 2)));
    checkbox("Raiding: Completions, Roulette, Wingman", Settings::ShowRaidingTabs);
#else
    Theme::BeginCard("Tabs", ImVec2(available_width, Theme::CardHeight(0, 3)));
    checkbox("Trading: Prices, Orders, Calculators", Settings::ShowTradingTabs);
    checkbox("Raiding: Completions, Squad Notes, Roulette, Wingman", Settings::ShowRaidingTabs);
#endif
    checkbox("Account and Skins: Collections, Characters, Fashion", Settings::ShowAccountTabs);
    Theme::EndCard();

#ifndef PUBLIC_COMPILE
    Theme::BeginCard("Prices", tall_card_size);
    checkbox("Launch Scripts in Background", Settings::ScriptsInBackground);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Ecto Rate for Salvaging");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(120.0f));
    if (ImGui::InputFloat("##EctoRate", &Settings::EctoRate, 0.01f, 1.0f, "%.2f"))
    {
        Settings::EctoRate = std::clamp(Settings::EctoRate, 0.0f, 1.0f);
        Settings::Save(Globals::SettingsPath);
    }
    if (Theme::Button("Update Scripts"))
        ImGui::OpenPopup("Confirm Script Update");
    if (ImGui::BeginPopupModal("Confirm Script Update", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Download the latest scripts?");
        if (Theme::Button("OK"))
        {
            RenderUI::update_scripts(Globals::AddonPath);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (Theme::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    Theme::EndCard();

    if (side_by_side)
        ImGui::SameLine();
    Theme::BeginCard("Orders", tall_card_size);
    checkbox("Show Outdated Orders Popup", Settings::ShowOutdatedOrders);
    checkbox("Show Filled Orders Popup", Settings::ShowFilledOrders);
    checkbox("Popups for All Accounts", Settings::OrderPopupsForAllAccounts);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Also for the linked accounts. Their API keys need the \"tradingpost\" permission.");
    if (begin_choice("Account in Orders Tab", Settings::OrdersAccount.empty() ? "Main" : Settings::OrdersAccount))
    {
        const auto accounts = linked_accounts();
        for (auto index = 0; index < static_cast<int>(accounts.size()); ++index)
        {
            ImGui::PushID(index);
            const auto name = index == 0 ? std::string{} : accounts[index].first;
            if (ImGui::Selectable(accounts[index].first.c_str(), Settings::OrdersAccount == name))
            {
                Settings::OrdersAccount = name;
                orders_account_index = -1;
                Settings::Save(Globals::SettingsPath);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    Theme::EndCard();

#endif

    Theme::BeginCard("Collections", card_size);
    checkbox("Show Silver in Prices", Settings::ShowCollectionPriceSilver);
    checkbox("Show Copper in Prices", Settings::ShowCollectionPriceCopper);
    if (Theme::Checkbox("Show Weapon Collection and Armor", &Settings::ShowOtherCollections))
    {
        Settings::Save(Globals::SettingsPath);
        refresh_collections();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Weapon and armor collections outside of the Black Lion category that can be bought on the trading post.");
    Theme::EndCard();

    if (side_by_side)
        ImGui::SameLine();
    Theme::BeginCard("Completions", card_size);
    checkbox("Show Only Bosses of Raids", Settings::RaidBossesOnly);
    checkbox("Show Dungeons", Settings::ShowDungeons);
    checkbox("Show World Bosses", Settings::ShowWorldBosses);
    Theme::EndCard();
}

void Render::render()
{
    const auto font_scale = Theme::FontScale{Settings::FontSizePercent};

    const auto theme = Theme::Scope{Settings::ThemeName};

    Trading::UpdateItemNames();
    WingmanDeck::Update();
#ifndef PUBLIC_COMPILE
    update_outdated_order_notifications();
    update_filled_order_notifications();
    update_watchlist_price_alerts();
    auto popup_offset_y = POPUP_START_Y;
    render_squad_note_notifications(popup_offset_y);
    render_filled_order_notifications(popup_offset_y);
    render_outdated_order_notifications(popup_offset_y);
    render_watchlist_price_alert_notifications();
    apply_picked_squad_notes_path();
    update_squad_notes_sync();
#endif

    if (!show_window)
        return;

#ifdef PUBLIC_COMPILE
    /* ImGui would merge it with the window of the private version if both had the same name */
    constexpr auto WINDOW_NAME = "GW2 HelperBox++##Public";
#else
    constexpr auto WINDOW_NAME = "GW2 HelperBox++";
#endif
    if (ImGui::Begin(WINDOW_NAME, &show_window))
    {
        /* ImGui would keep the mouse wheel on the list it started in for 2 seconds, even when another one is under the mouse by now */
        auto &wheeling_window = ImGui::GetCurrentContext()->WheelingWindow;
        if (wheeling_window != nullptr && wheeling_window->RootWindow == ImGui::GetCurrentWindow())
            wheeling_window = nullptr;

        if (ImGui::BeginTabBar("GW2HBTabs"))
        {
            const auto start_tab = is_start_tab_opened ? std::string{} : (Settings::StartTab.empty() ? Settings::LastTab : Settings::StartTab);
            const auto render_tab = [this, &start_tab](const char *name, const bool is_shown, const auto &render_content)
            {
                if (!is_shown || !Theme::BeginTabItem(name, start_tab == name ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None))
                    return;
                /* in the first frame ImGui still shows the first tab and not the start tab */
                if (is_start_tab_opened && Settings::LastTab != name)
                {
                    Settings::LastTab = name;
                    Settings::Save(Globals::SettingsPath);
                }

                /* only the content scrolls, so the tabs stay visible */
                ImGui::BeginChild(name);
                render_content();
                ImGui::EndChild();
                ImGui::EndTabItem();
            };

#ifndef PUBLIC_COMPILE
            render_tab("Prices", Settings::ShowTradingTabs, [this]
                       {
                           top_section_child();
                           table_child(); });
            render_tab("Orders", Settings::ShowTradingTabs, [this]
                       { orders_child(); });
            render_tab("Calculators", Settings::ShowTradingTabs, [this]
                       { calculators_child(); });
#endif
            render_tab("Collections", Settings::ShowAccountTabs, [this]
                       { collections_child(); });
            render_tab("Completions", Settings::ShowRaidingTabs, [this]
                       { weekly_child(); });
            render_tab("Characters", Settings::ShowAccountTabs, [this]
                       { characters_child(); });
#ifndef PUBLIC_COMPILE
            render_tab("Squad Notes", Settings::ShowRaidingTabs, [this]
                       { squad_notes_child(); });
#endif
            render_tab("Roulette", Settings::ShowRaidingTabs, [this]
                       { roulette_child(); });
            render_tab("Wingman", Settings::ShowRaidingTabs, []
                       { WingmanTab::Render(own_account_name(), squad_accounts()); });
            render_tab("Fashion", Settings::ShowAccountTabs, []
                       { Fashion::Render(ImGui::GetContentRegionAvail().x); });
#ifdef GW2HB_WITH_MEMORY_READER
            render_tab("Memory Reader", true, MemoryReaderPanel::Draw);
#endif
            render_tab("Settings", true, [this]
                       { settings_child(); });
            is_start_tab_opened = true;

            ImGui::EndTabBar();
        }
    }

    ImGui::End();
}
