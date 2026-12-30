#include <algorithm>
#include <cstdint>
#include <ctime>
#include <iterator>
#include <cfloat>
#include <format>
#include <functional>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "imgui.h"

#include "BossPictures.h"
#include "BossWheel.h"
#include "Professions.h"
#include "Settings.h"
#include "Shared.h"
#include "SkinPictures.h"
#include "SquadRoles.h"
#include "Theme.h"
#include "Wheel.h"

namespace
{
    constexpr auto MAX_RADIUS = 260.0f;
    constexpr auto BOSS_SPIN_SECONDS = 4.0;
    constexpr auto SPEC_SPIN_SECONDS = 5.5;
    constexpr auto REROLL_SECONDS = 0.8;
    constexpr auto MAX_REVEAL_INTERVAL = 0.3; // between two players
    constexpr auto MAX_REVEAL_SECONDS = 5.0;  // for all players
    const auto RAID_COLOR = ImVec4(0.30f, 0.42f, 0.66f, 1.0f);
    const auto STRIKE_COLOR = ImVec4(0.52f, 0.33f, 0.62f, 1.0f);

    using Specs = std::vector<const Specialization *>;

    std::mt19937 random_engine{std::random_device{}()};

    struct Result
    {
        const Specialization *spec = nullptr;
        double reveal_time = 0.0;
        std::optional<SquadRoles::Assignment> role = {}; // empty if the roll ignores them

        bool IsRevealed() const { return ImGui::GetTime() >= reveal_time; }
    };

    Wheel boss_wheel;
    Wheel spec_wheel;

    BossWheel::Boss rolled_boss; // without a name before the first spin
    std::string rolled_mode;     // NM, CM, or empty if it does not matter
    std::string wheel_player;    // whose specs are on the wheel, empty for the own ones
    std::optional<Result> solo_result;
    std::map<std::string, Result> squad_results; // by player
    std::vector<std::string> role_problems;
    std::vector<std::string> added_players; // by hand
    bool is_image_requested = false;
    bool is_card_outdated = false;
    std::string card_texture; // the same picture as for the clipboard, empty before the first result
    const char *copy_status = "";
    enum class Unsaved
    {
        Nothing,
        NewRoll,
        ChangedRoll // a respin or reroll of the last one
    };
    auto unsaved_roll = Unsaved::Nothing; // for the history, once everything is revealed
    constexpr auto MAX_HISTORY = size_t{30};

    /* The own specs are the ones at the top, their name is empty. */
    std::string selection_name(const BossWheel::Player &player)
    {
        return player.is_self ? "" : player.name;
    }

    bool is_base_class(const Specialization &spec)
    {
        return std::string_view{spec.name} == spec.profession;
    }

    /* Another player without an own choice plays no base class. */
    const std::set<std::string> &excluded_specs(const std::string &player)
    {
        if (player.empty())
            return Settings::WheelExcludedSpecs;
        static const auto base_classes = Professions::Specializations() | std::views::filter(is_base_class) | std::views::transform(&Specialization::name) | std::ranges::to<std::set<std::string>>();
        const auto excluded = Settings::WheelPlayerExcludedSpecs.find(player);
        return excluded == Settings::WheelPlayerExcludedSpecs.end() ? base_classes : excluded->second;
    }

    bool is_included(const Specialization &spec, const std::string &player)
    {
        return !excluded_specs(player).contains(spec.name);
    }

    void set_included(const Specialization &spec, const std::string &player, const bool included)
    {
        auto &excluded = player.empty() ? Settings::WheelExcludedSpecs : Settings::WheelPlayerExcludedSpecs.try_emplace(player, excluded_specs(player)).first->second;
        if (included)
            excluded.erase(spec.name);
        else
            excluded.insert(spec.name);
    }

    bool has_specs(const std::string &player)
    {
        return std::ranges::any_of(Professions::Specializations(), [&player](const Specialization &spec)
                                   { return is_included(spec, player); });
    }

    const SquadRoles::Wish &wish_of(const std::string &player)
    {
        const auto name = Settings::WheelPlayerRoles.find(player);
        const auto wish = name == Settings::WheelPlayerRoles.end() ? SquadRoles::WISHES.end() : std::ranges::find(SquadRoles::WISHES, std::string_view{name->second}, &SquadRoles::Wish::name);
        return wish != SquadRoles::WISHES.end() ? *wish : SquadRoles::WISHES.front();
    }

    bool is_category_included(const BossWheel::Category category)
    {
        switch (category)
        {
        case BossWheel::Category::IbsStrike:
            return Settings::WheelIbsStrikes;
        case BossWheel::Category::EodStrike:
            return Settings::WheelEodStrikes;
        case BossWheel::Category::SotoStrike:
            return Settings::WheelSotoStrikes;
        case BossWheel::Category::OtherStrike:
            return Settings::WheelOtherStrikes;
        default:
            return Settings::WheelRaids;
        }
    }

    Specs specs_of(const std::string &player)
    {
        Specs specs;
        for (const auto &spec : Professions::Specializations())
        {
            if (is_included(spec, player))
                specs.push_back(&spec);
        }
        return specs;
    }

    /* Whoever has the spec already gets another one of their specs, if there is one. */
    bool assign_spec(const size_t player, const std::vector<Specs> &choices, std::map<const Specialization *, size_t> &players_by_spec, std::set<const Specialization *> &tried)
    {
        for (const auto *spec : choices[player])
        {
            if (!tried.insert(spec).second)
                continue;
            const auto owner = players_by_spec.find(spec);
            if (owner == players_by_spec.end() || assign_spec(owner->second, choices, players_by_spec, tried))
            {
                players_by_spec[spec] = player;
                return true;
            }
        }
        return false;
    }

    /* Everybody gets a different one, as long as there are enough. */
    Specs draw_specs(std::vector<Specs> choices)
    {
        for (auto &specs : choices)
            std::ranges::shuffle(specs, random_engine);
        std::vector<size_t> players(choices.size());
        std::iota(players.begin(), players.end(), size_t{0});
        std::ranges::shuffle(players, random_engine);

        Specs drawn(choices.size());
        while (!players.empty())
        {
            std::map<const Specialization *, size_t> players_by_spec;
            for (const auto player : players)
            {
                std::set<const Specialization *> tried;
                assign_spec(player, choices, players_by_spec, tried);
            }
            for (const auto &[spec, player] : players_by_spec)
                drawn[player] = spec;
            std::erase_if(players, [&drawn](const size_t player)
                          { return drawn[player] != nullptr; });
        }
        return drawn;
    }

    bool is_rolling()
    {
        const auto is_hidden = [](const auto &entry)
        { return !entry.second.IsRevealed(); };
        return boss_wheel.IsSpinning() || spec_wheel.IsSpinning() || std::ranges::any_of(squad_results, is_hidden);
    }

    void reset_copy()
    {
        is_image_requested = false;
        copy_status = "";
    }

    /* With both modes ticked it is random for the bosses that have a challenge mode. */
    std::string roll_mode(const BossWheel::Boss &boss)
    {
        if (!Settings::WheelNormalMode && !Settings::WheelChallengeMode)
            return "";
        const auto can_be_challenge = Settings::WheelChallengeMode && boss.has_challenge_mode;
        const auto is_challenge = can_be_challenge && (!Settings::WheelNormalMode || std::bernoulli_distribution{}(random_engine));
        return is_challenge ? "CM" : "NM";
    }

    void update_spec_wheel()
    {
        std::vector<Wheel::Entry> entries;
        for (const auto *spec : specs_of(wheel_player))
            entries.push_back(Wheel::Entry{spec->name, Professions::Find(spec->profession)->color});
        spec_wheel.SetEntries(std::move(entries));
    }

    /* Without repeats, what was rolled in the last 2 hours is left out, unless nothing else is left. */
    constexpr auto NO_REPEAT_SECONDS = std::int64_t{2 * 60 * 60};

    bool is_recent(const std::int64_t time)
    {
        return std::time(nullptr) - time < NO_REPEAT_SECONDS;
    }

    template <typename T, typename NameOf>
    std::vector<T> without_recent(const std::vector<T> &candidates, const std::map<std::string, std::int64_t> &rolled, const NameOf name_of)
    {
        if (!Settings::WheelNoRepeats)
            return candidates;
        std::vector<T> left;
        std::ranges::copy_if(candidates, std::back_inserter(left), [&](const T &candidate)
                             {
            const auto time = rolled.find(name_of(candidate));
            return time == rolled.end() || !is_recent(time->second); });
        return left.empty() ? candidates : left;
    }

    void mark_rolled(std::map<std::string, std::int64_t> &rolled, const std::string &name)
    {
        std::erase_if(rolled, [](const auto &entry)
                      { return !is_recent(entry.second); });
        rolled[name] = std::time(nullptr);
    }

    Specs fresh_specs(const Specs &specs, const std::string &player)
    {
        return without_recent(specs, Settings::WheelRecentSpecs[player], [](const Specialization *spec)
                              { return std::string{spec->name}; });
    }

    void reset_card()
    {
        card_texture.clear();
        is_card_outdated = true;
        reset_copy();
    }

    void spin_boss(const std::vector<BossWheel::Boss> &bosses)
    {
        std::vector<size_t> indices(boss_wheel.Size());
        std::iota(indices.begin(), indices.end(), size_t{0});
        indices = without_recent(indices, Settings::WheelRecentBosses, [](const size_t index)
                                 { return boss_wheel.NameOf(index); });
        const auto index = indices[std::uniform_int_distribution<size_t>{0, indices.size() - 1}(random_engine)];
        mark_rolled(Settings::WheelRecentBosses, boss_wheel.NameOf(index));
        boss_wheel.SpinTo(index, BOSS_SPIN_SECONDS);
        unsaved_roll = Unsaved::ChangedRoll;
        rolled_boss = *std::ranges::find(bosses, boss_wheel.NameOf(index), &BossWheel::Boss::name);
        rolled_mode = roll_mode(rolled_boss);
        auto picture = BossPictures::Boss{rolled_boss.name};
        BossPictures::LoadArt(picture); // it takes a while the first time, so it starts during the spin
        reset_card();
    }

    void spin_spec(const Specialization &spec)
    {
        update_spec_wheel();
        const auto specs = specs_of(wheel_player);
        spec_wheel.SpinTo(static_cast<size_t>(std::ranges::find(specs, &spec) - specs.begin()), SPEC_SPIN_SECONDS);
    }

    void spin_wheels(const std::vector<BossWheel::Boss> &bosses, const Specialization &spec)
    {
        spin_boss(bosses);
        spin_spec(spec);
        solo_result.reset();
        squad_results.clear();
        role_problems.clear();
    }

    void spin_for_one(const std::vector<BossWheel::Boss> &bosses)
    {
        wheel_player.clear();
        const auto *spec = draw_specs({fresh_specs(specs_of(wheel_player), wheel_player)}).front();
        mark_rolled(Settings::WheelRecentSpecs[wheel_player], spec->name);
        spin_wheels(bosses, *spec);
        unsaved_roll = Unsaved::NewRoll;
        solo_result = Result{spec, ImGui::GetTime() + SPEC_SPIN_SECONDS};
        if (Settings::WheelRoles)
            solo_result->role = SquadRoles::Assignment{SquadRoles::DrawSlot(*spec, random_engine)};
    }

    void remove_other_roles(Specs &specs, const SquadRoles::Slot &slot)
    {
        std::erase_if(specs, [&slot](const Specialization *spec)
                      { return !SquadRoles::CanPlay(*spec, slot); });
    }

    /* The wheel shows the own specialization, the others are revealed one after another. */
    void spin_for_squad(const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &players)
    {
        std::vector<SquadRoles::Member> members;
        std::vector<Specs> choices;
        for (const auto &player : players)
        {
            const auto selection = selection_name(player);
            choices.push_back(specs_of(selection));
            members.push_back(SquadRoles::Member{player.name, player.subgroup, wish_of(player.name).slot, choices.back()});
        }
        const auto plan = Settings::WheelRoles ? SquadRoles::Draw(members, random_engine) : SquadRoles::Plan{};
        for (size_t index = 0; index < plan.assignments.size(); ++index)
            remove_other_roles(choices[index], plan.assignments[index].slot);
        for (size_t index = 0; index < players.size(); ++index)
            choices[index] = fresh_specs(choices[index], selection_name(players[index]));
        const auto specs = draw_specs(std::move(choices));
        const auto self = std::ranges::find(players, true, &BossWheel::Player::is_self);
        const auto wheel_index = self != players.end() ? static_cast<size_t>(self - players.begin()) : 0;
        wheel_player = selection_name(players[wheel_index]);
        for (size_t index = 0; index < players.size(); ++index)
            mark_rolled(Settings::WheelRecentSpecs[selection_name(players[index])], specs[index]->name);
        spin_wheels(bosses, *specs[wheel_index]);
        unsaved_roll = Unsaved::NewRoll;
        role_problems = plan.problems;

        const auto now = ImGui::GetTime();
        const auto interval = (std::min)(MAX_REVEAL_INTERVAL, MAX_REVEAL_SECONDS / static_cast<double>(players.size()));
        for (size_t index = 0; index < players.size(); ++index)
        {
            auto &result = squad_results[players[index].name];
            result = Result{specs[index], now + (index == wheel_index ? SPEC_SPIN_SECONDS : BOSS_SPIN_SECONDS + interval * static_cast<double>(index + 1))};
            if (!plan.assignments.empty())
                result.role = plan.assignments[index];
        }
    }

    void reroll_player(const BossWheel::Player &player)
    {
        /* nobody gets the same one as before or as somebody else, as long as there are enough */
        const auto is_taken = [](const Specialization *spec)
        { return std::ranges::any_of(squad_results, [spec](const auto &entry)
                                     { return entry.second.spec == spec; }); };
        auto &result = squad_results[player.name];
        auto specs = specs_of(selection_name(player));
        if (result.role.has_value())
            remove_other_roles(specs, result.role->slot);
        if (specs.empty())
            return;
        specs = fresh_specs(specs, selection_name(player));
        std::ranges::shuffle(specs, random_engine);
        std::ranges::stable_partition(specs, [previous = result.spec](const Specialization *spec)
                                      { return spec != previous; });
        std::ranges::stable_partition(specs, [&is_taken](const Specialization *spec)
                                      { return !is_taken(spec); });
        result = Result{specs.front(), ImGui::GetTime() + REROLL_SECONDS, result.role};
        mark_rolled(Settings::WheelRecentSpecs[selection_name(player)], specs.front()->name);
        unsaved_roll = Unsaved::ChangedRoll;
        is_card_outdated = true;
        reset_copy();
    }

    std::string boss_text()
    {
        return rolled_mode.empty() ? rolled_boss.name : rolled_boss.name + " " + rolled_mode;
    }

    /* The one whose specs are on the wheel gets another one, the boss stays. */
    void respin_spec(const std::vector<BossWheel::Player> &players)
    {
        if (solo_result.has_value())
        {
            auto specs = specs_of("");
            if (specs.size() > 1)
                std::erase(specs, solo_result->spec);
            if (specs.empty())
                return;
            const auto *spec = draw_specs({fresh_specs(specs, "")}).front();
            mark_rolled(Settings::WheelRecentSpecs[""], spec->name);
            unsaved_roll = Unsaved::ChangedRoll;
            spin_spec(*spec);
            solo_result = Result{spec, ImGui::GetTime() + SPEC_SPIN_SECONDS};
            if (Settings::WheelRoles)
                solo_result->role = SquadRoles::Assignment{SquadRoles::DrawSlot(*spec, random_engine)};
            reset_card();
            return;
        }

        const auto player = std::ranges::find(players, wheel_player, selection_name);
        if (player == players.end() || !squad_results.contains(player->name) || !has_specs(wheel_player))
            return;
        reroll_player(*player);
        auto &result = squad_results[player->name];
        const auto specs = specs_of(wheel_player);
        if (std::ranges::find(specs, result.spec) == specs.end())
            return;
        spin_spec(*result.spec);
        result.reveal_time = ImGui::GetTime() + SPEC_SPIN_SECONDS;
    }

    struct Row
    {
        const BossWheel::Player *player;
        const Result *result;
        int subgroup = 0;
    };

    /* Healers first, then boon DPS. Without roles, the players keep their order. */
    std::vector<Row> squad_rows(const std::vector<BossWheel::Player> &players)
    {
        std::vector<Row> rows;
        for (const auto &player : players)
        {
            if (const auto entry = squad_results.find(player.name); entry != squad_results.end())
                rows.push_back(Row{&player, &entry->second, entry->second.role.has_value() ? entry->second.role->subgroup : player.subgroup});
        }
        std::ranges::stable_sort(rows, {}, [](const Row &row)
                                 { return row.result->role.has_value() ? row.result->role->slot.role : SquadRoles::Role::Dps; });
        return rows;
    }

    /* Behind the spec, empty if the roll ignores the roles */
    std::string role_text(const Result &result)
    {
        return result.role.has_value() ? std::format(" ({})", SquadRoles::NameOf(result.role->slot)) : std::string{};
    }

    /* With the formatting of Discord */
    std::string result_text(const std::vector<BossWheel::Player> &players)
    {
        if (solo_result.has_value())
            return "**" + boss_text() + "** as **" + solo_result->spec->name + "**" + role_text(*solo_result);

        auto text = "**" + boss_text() + "**\n";
        std::map<int, std::string> subgroups;
        for (const auto &[player, result, subgroup] : squad_rows(players))
        {
            subgroups[subgroup] += "- " + player->name + ": " + result->spec->name + role_text(*result) + "\n";
        }
        for (const auto &[subgroup, lines] : subgroups)
        {
            if (subgroups.size() > 1)
                text += subgroup > 0 ? "__Subgroup " + std::to_string(subgroup) + "__\n" : "__Others__\n";
            text += lines;
        }
        return text;
    }

    void save_to_history(const std::vector<BossWheel::Player> &players)
    {
        if (unsaved_roll == Unsaved::Nothing || is_rolling())
            return;

        const auto now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        char date[32] = {};
        std::strftime(date, sizeof(date), "%d.%m. %H:%M", &local);

        auto line = std::string{date} + "  " + boss_text();
        auto separator = ": ";
        const auto add = [&line, &separator](const std::string &name, const Result &result)
        {
            line += separator + (name.empty() ? "" : name + " ") + result.spec->name;
            if (result.role.has_value())
                line += std::string{" ("} + SquadRoles::NameOf(result.role->slot) + ")";
            separator = ", ";
        };
        if (solo_result.has_value())
            add("", *solo_result);
        for (const auto &[player, result, subgroup] : squad_rows(players))
            add(player->name, *result);

        auto &history = Settings::WheelHistory;
        if (unsaved_roll == Unsaved::ChangedRoll && !history.empty())
            history.front() = line;
        else
            history.insert(history.begin(), line);
        if (history.size() > MAX_HISTORY)
            history.resize(MAX_HISTORY);
        unsaved_roll = Unsaved::Nothing;
        Settings::Save(Globals::SettingsPath);
    }

    void render_history()
    {
        if (Settings::WheelHistory.empty() || !ImGui::CollapsingHeader("History of rolls"))
            return;
        for (const auto &line : Settings::WheelHistory)
            ImGui::TextWrapped("%s", line.c_str());
        if (Theme::Button("Clear History"))
        {
            Settings::WheelHistory.clear();
            Settings::Save(Globals::SettingsPath);
        }
    }

    /* Returns false as long as the artwork or an icon is loading. */
    bool collect_result(const std::vector<BossWheel::Player> &players, BossPictures::Roll &content)
    {
        content = BossPictures::Roll{{rolled_boss.name, rolled_boss.IsStrike()}, rolled_mode, {}, Theme::AccentColor()};
        auto is_complete = BossPictures::LoadArt(content.boss);
        const auto add_player = [&](const std::string &name, const int subgroup, const Result &result)
        {
            const auto &spec = *result.spec;
            auto &player = content.players.emplace_back(name, subgroup, spec.name, spec.profession, Professions::Find(spec.profession)->color);
            is_complete = SkinPictures::LoadSpecialization(spec, player.icon) && is_complete;
            if (!result.role.has_value())
                return;
            player.role = SquadRoles::NameOf(result.role->slot);
            player.role_color = SquadRoles::ColorOf(result.role->slot);
        };
        if (solo_result.has_value())
            add_player("", 0, *solo_result);
        for (const auto &[player, result, subgroup] : squad_rows(players))
            add_player(player->name, subgroup, *result);
        return is_complete;
    }

    void copy_image(const std::vector<BossWheel::Player> &players)
    {
        copy_status = "Loading the pictures...";
        BossPictures::Roll content;
        if (!collect_result(players, content))
            return;
        is_image_requested = false;
        copy_status = BossPictures::Copy(content) ? "Copied!" : "The image could not be copied.";
    }

    float button_width(const char *label)
    {
        return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    }

    /* The row above the card, it keeps its height while there is nothing to copy. */
    void render_copy_buttons(const std::vector<BossWheel::Player> &players, const float width)
    {
        if (is_rolling() || rolled_boss.name.empty())
        {
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
            return;
        }
        const auto row_width = button_width("Copy Image") + ImGui::GetStyle().ItemSpacing.x + button_width("Copy Text");
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - row_width) * 0.5f);
        if (Theme::Button("Copy Image"))
            is_image_requested = true;
        ImGui::SameLine();
        if (Theme::Button("Copy Text"))
        {
            ImGui::SetClipboardText(result_text(players).c_str());
            reset_copy();
            copy_status = "Copied!";
        }
        if (is_image_requested)
            copy_image(players);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", copy_status);
    }

    /* After a reroll the previous card stays until the new one is there.
       With the height of a row, the card is in the middle of it. */
    void render_card(const std::vector<BossWheel::Player> &players, const float width)
    {
        BossPictures::Roll content;
        if (is_card_outdated && !is_rolling() && collect_result(players, content))
        {
            is_card_outdated = false;
            if (auto png = BossPictures::Draw(content, 1); !png.empty())
            {
                card_texture = std::format("GW2HB_ROLL_{:x}", std::hash<std::string>{}(png));
                Globals::APIDefs->Textures_LoadFromMemory(card_texture.c_str(), png.data(), png.size(), nullptr);
            }
        }

        const auto *texture = card_texture.empty() ? nullptr : Globals::APIDefs->Textures_Get(card_texture.c_str());
        const auto is_loaded = texture != nullptr && texture->Resource != nullptr && texture->Width != 0;
        const auto card_width = (std::min)(width, Theme::Scaled(640.0f));
        const auto card_height = is_loaded ? card_width * static_cast<float>(texture->Height) / static_cast<float>(texture->Width) : 0.0f;

        /* also without a card, the text can be copied before the pictures are loaded */
        render_copy_buttons(players, width);
        /* the space stays while a new card is loading, the tab would scroll up otherwise */
        static auto shown_height = 0.0f;
        if (!is_loaded)
        {
            ImGui::Dummy(ImVec2(card_width, shown_height));
            return;
        }
        shown_height = card_height;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - card_width) * 0.5f);
        ImGui::Image(texture->Resource, ImVec2(card_width, card_height));

        /* an old card is not copied, only the one of the current result */
        static auto was_double_clicked = false;
        if (!ImGui::IsItemHovered() || is_rolling() || is_card_outdated)
        {
            was_double_clicked = false;
            return;
        }
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            was_double_clicked = true;
            is_image_requested = true;
            copy_image(players);
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("%s", was_double_clicked ? copy_status : "Double-click to copy the image");
    }

    /* The label is in front of the box and can be clicked as well. */
    bool labeled_checkbox(const char *label, bool &value)
    {
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        const auto is_label_clicked = ImGui::IsItemClicked();
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        const auto is_box_clicked = Theme::Checkbox((std::string{"##"} + label).c_str(), &value);
        ImGui::EndGroup();
        if (is_label_clicked)
            value = !value;
        return is_label_clicked || is_box_clicked;
    }

    void render_boss_filters(const std::string &done_hint)
    {
        const auto spacing = Theme::Scaled(16.0f);
        const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        const auto checkbox = [](const char *label, bool &value)
        {
            if (labeled_checkbox(label, value))
                Settings::Save(Globals::SettingsPath);
        };
        checkbox("Raids", Settings::WheelRaids);
        ImGui::SameLine(0.0f, spacing);
        ImGui::TextUnformatted("Strikes:");
        ImGui::SameLine();
        const auto strike_checkbox = [&checkbox, spacing](const char *label, bool &value, const char *tooltip)
        {
            checkbox(label, value);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);
            ImGui::SameLine(0.0f, spacing);
        };
        strike_checkbox("IBS", Settings::WheelIbsStrikes, "The Icebrood Saga");
        strike_checkbox("EoD", Settings::WheelEodStrikes, "End of Dragons");
        strike_checkbox("SotO", Settings::WheelSotoStrikes, "Secrets of the Obscure");
        strike_checkbox("Other", Settings::WheelOtherStrikes, "Old Lion's Court and Kela");
        ImGui::TextUnformatted("Mode:");
        ImGui::SameLine();
        const auto mode_checkbox = [&checkbox](const char *label, bool &value)
        {
            checkbox(label, value);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("NM: normal mode\nCM: challenge mode, only bosses that have one\nBoth: the mode is random\nNone: the mode is ignored");
        };
        mode_checkbox("NM", Settings::WheelNormalMode);
        ImGui::SameLine(0.0f, spacing);
        mode_checkbox("CM", Settings::WheelChallengeMode);

        constexpr auto open_label = "Only bosses still open this week";
        const auto open_width = ImGui::CalcTextSize(open_label).x + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::GetFrameHeight();
        if (ImGui::GetItemRectMax().x + spacing + open_width <= line_end)
            ImGui::SameLine(0.0f, spacing);
        checkbox(open_label, Settings::WheelOpenBossesOnly);
        ImGui::SameLine(0.0f, spacing);
        checkbox("No repeats", Settings::WheelNoRepeats);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Bosses and specs of the last 2 hours do not come again, unless nothing else is left.\nThe specs count for each player.");
        if (Settings::WheelOpenBossesOnly && !done_hint.empty())
        {
            ImGui::SameLine(0.0f, spacing);
            ImGui::TextDisabled("%s", done_hint.c_str());
        }
    }

    auto specs_of_profession(const std::string_view profession)
    {
        return Professions::Specializations() | std::views::filter([profession](const Specialization &spec)
                                                                   { return spec.profession == profession; });
    }

    /* A dot for each boon in the lower right corner */
    void draw_boon_dots(const Specialization &spec, const ImVec2 &icon_end, const float alpha)
    {
        const auto radius = Theme::Scaled(3.0f);
        auto center = ImVec2(icon_end.x - radius - 1.0f, icon_end.y - radius - 1.0f);
        for (const auto boon : {SquadRoles::Boon::Alacrity, SquadRoles::Boon::Quickness})
        {
            if (!SquadRoles::CanGive(spec, boon))
                continue;
            auto color = SquadRoles::ColorOf(boon);
            color.w = alpha;
            auto *draw_list = ImGui::GetWindowDrawList();
            draw_list->AddCircleFilled(center, radius + 1.0f, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, alpha)), 12);
            draw_list->AddCircleFilled(center, radius, ImGui::GetColorU32(color), 12);
            center.x -= radius * 2.0f + 2.0f;
        }
    }

    void render_boon_legend()
    {
        const auto radius = Theme::Scaled(3.0f);
        for (const auto &[boon, name] : {std::pair{SquadRoles::Boon::Quickness, "Quickness"}, std::pair{SquadRoles::Boon::Alacrity, "Alacrity"}})
        {
            ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
            const auto position = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(position.x + radius, position.y + ImGui::GetFrameHeight() * 0.5f), radius, ImGui::GetColorU32(SquadRoles::ColorOf(boon)), 12);
            ImGui::Dummy(ImVec2(radius * 2.0f, ImGui::GetFrameHeight()));
            ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
            ImGui::TextDisabled("%s", name);
        }
    }

    void render_spec_filter(const Specialization &spec, const std::string &player, const float size)
    {
        const auto excluded = !is_included(spec, player);
        const auto position = ImGui::GetCursorScreenPos();
        Professions::RenderIcon(spec, size, excluded ? 0.2f : 1.0f);
        auto border_color = Professions::Find(spec.profession)->color;
        border_color.w = excluded ? 0.15f : 0.8f;
        ImGui::GetWindowDrawList()->AddRect(position, ImVec2(position.x + size, position.y + size), ImGui::GetColorU32(border_color), 4.0f);
        if (Settings::WheelRoles)
            draw_boon_dots(spec, ImVec2(position.x + size, position.y + size), excluded ? 0.25f : 1.0f);
        if (!ImGui::IsItemHovered())
            return;

        ImGui::SetTooltip("%s\n%s\nClick to %s, right-click for all of %s", spec.name, SquadRoles::DescribeBoons(spec).c_str(), excluded ? "add" : "remove", spec.profession);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            set_included(spec, player, excluded);
        else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        {
            for (const auto &other : specs_of_profession(spec.profession))
                set_included(other, player, excluded);
        }
        else
            return;
        Settings::Save(Globals::SettingsPath);
    }

    /* Ticked if all of them are on the wheel */
    void render_base_class_filter()
    {
        auto base_classes = Professions::Specializations() | std::views::filter(is_base_class);
        auto included = std::ranges::all_of(base_classes, [](const Specialization &spec)
                                            { return is_included(spec, ""); });
        if (labeled_checkbox("Base classes", included))
        {
            for (const auto &spec : base_classes)
                set_included(spec, "", included);
            Settings::Save(Globals::SettingsPath);
        }
    }

    void render_all_and_none_buttons(const std::string &player)
    {
        for (const auto &[label, included] : {std::pair{"All", true}, std::pair{"None", false}})
        {
            ImGui::SameLine();
            if (!Theme::Button(label))
                continue;
            for (const auto &spec : Professions::Specializations())
                set_included(spec, player, included);
            Settings::Save(Globals::SettingsPath);
        }
    }

    void render_profession_filters(const Profession &profession, const std::string &player, const float size, const float spacing)
    {
        auto is_first = true;
        for (const auto &spec : specs_of_profession(profession.name))
        {
            if (!std::exchange(is_first, false))
                ImGui::SameLine(0.0f, spacing);
            render_spec_filter(spec, player, size);
        }
    }

    void apply_preset(const std::set<std::string> &included)
    {
        for (const auto &spec : Professions::Specializations())
            set_included(spec, "", included.contains(spec.name));
        Settings::Save(Globals::SettingsPath);
    }

    /* The own specs under a name, a click on it brings them back */
    void render_spec_presets()
    {
        static char name[32] = {};
        static std::string confirmed_deletion;
        const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        const auto continue_line = [line_end](const float width)
        {
            if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= line_end)
                ImGui::SameLine();
        };
        const auto button_width = [](const char *label)
        { return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f; };

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Presets");
        const auto name_width = Theme::Scaled(150.0f);
        if (!Settings::WheelSpecPresets.empty())
        {
            continue_line(name_width);
            ImGui::SetNextItemWidth(name_width);
            if (Theme::BeginCombo("##WheelPresets", Settings::WheelSpecPresets.contains(name) ? name : "Choose"))
            {
                for (const auto &[preset, included] : Settings::WheelSpecPresets)
                {
                    if (!ImGui::Selectable(preset.c_str(), preset == name))
                        continue;
                    apply_preset(included);
                    name[preset.copy(name, sizeof(name) - 1)] = '\0';
                }
                ImGui::EndCombo();
            }
        }

        continue_line(name_width);
        ImGui::SetNextItemWidth(name_width);
        ImGui::InputTextWithHint("##WheelPresetName", "e.g. Power DPS", name, sizeof(name));
        if (name[0] == '\0')
            return;
        const auto is_saved = Settings::WheelSpecPresets.contains(name);
        continue_line(button_width("Replace"));
        if (Theme::Button(is_saved ? "Replace###SavePreset" : "Save###SavePreset"))
        {
            auto &included = Settings::WheelSpecPresets[name];
            included.clear();
            for (const auto *spec : specs_of(""))
                included.insert(spec->name);
            Settings::Save(Globals::SettingsPath);
        }
        if (!is_saved)
            return;
        const auto is_confirmed = confirmed_deletion == name;
        continue_line(button_width("Really Delete?"));
        if (Theme::Button(is_confirmed ? "Really Delete?###DeletePreset" : "Delete###DeletePreset") && is_confirmed)
        {
            Settings::WheelSpecPresets.erase(name);
            Settings::Save(Globals::SettingsPath);
            confirmed_deletion.clear();
            name[0] = '\0';
        }
        else if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            confirmed_deletion = ImGui::IsItemHovered() ? name : "";
    }

    /* One group of icons per profession, as many in a row as there is space for */
    void render_spec_filters()
    {
        const auto size = Theme::Scaled(26.0f);
        const auto icon_spacing = Theme::Scaled(3.0f);
        const auto group_spacing = Theme::Scaled(16.0f);
        const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Specs");
        render_all_and_none_buttons("");
        ImGui::SameLine();
        render_base_class_filter();
        ImGui::SameLine(0.0f, group_spacing);
        if (labeled_checkbox("Boons", Settings::WheelRoles))
            Settings::Save(Globals::SettingsPath);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Also rolls heal, boon DPS, or DPS, depending on what the spec can play.\nIn a squad, each subgroup of 5 gets one healer, one boon DPS, and three DPS.\nOne of the first two gives quickness and the other one alacrity.");
        if (Settings::WheelRoles)
            render_boon_legend();

        for (const auto &profession : Professions::All())
        {
            const auto count = static_cast<float>(std::ranges::distance(specs_of_profession(profession.name)));
            const auto group_width = count * size + (count - 1.0f) * icon_spacing;
            if (&profession != &Professions::All().front() && ImGui::GetItemRectMax().x + group_spacing + group_width <= line_end)
                ImGui::SameLine(0.0f, group_spacing);
            render_profession_filters(profession, "", size, icon_spacing);
        }
        render_spec_presets();
    }

    /* One line per profession, a click on its name switches all of its specs. */
    void render_player_choices(const std::string &name, const std::string &player)
    {
        const auto size = Theme::Scaled(26.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Theme::AccentColor(), "%s", name.c_str());
        render_all_and_none_buttons(player);
        ImGui::Separator();

        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
        for (const auto &profession : Professions::All())
        {
            auto specs = specs_of_profession(profession.name);
            const auto are_included = std::ranges::all_of(specs, [&player](const Specialization &spec)
                                                          { return is_included(spec, player); });
            ImGui::PushStyleColor(ImGuiCol_Text, profession.color);
            const auto is_clicked = ImGui::Selectable(profession.name, false, ImGuiSelectableFlags_DontClosePopups, ImVec2(Theme::Scaled(100.0f), size));
            ImGui::PopStyleColor();
            if (is_clicked)
            {
                for (const auto &spec : specs)
                    set_included(spec, player, !are_included);
                Settings::Save(Globals::SettingsPath);
            }
            ImGui::SameLine();
            render_profession_filters(profession, player, size, Theme::Scaled(3.0f));
        }
        ImGui::PopStyleVar();
        if (player.empty())
            ImGui::TextDisabled("The same as at the top");
    }

    /* Shows the specs as icons, unless it is all of them. */
    void render_player_filter(const BossWheel::Player &player)
    {
        const auto selection = selection_name(player);
        const auto specs = specs_of(selection);
        const auto is_all = specs.size() == Professions::Specializations().size();
        const auto position = ImGui::GetCursorScreenPos();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (Theme::BeginCombo("##Specs", is_all ? "All" : specs.empty() ? "None"
                                                                        : "",
                              ImGuiComboFlags_HeightLargest))
        {
            render_player_choices(player.name, selection);
            ImGui::EndCombo();
        }
        if (is_all || specs.empty())
            return;
        if (ImGui::IsItemHovered())
        {
            /* one line per profession */
            std::string names;
            for (size_t index = 0; index < specs.size(); ++index)
            {
                if (index > 0)
                    names += std::string_view{specs[index]->profession} == specs[index - 1]->profession ? ", " : "\n";
                names += specs[index]->name;
            }
            ImGui::SetTooltip("%s", names.c_str());
        }

        const auto &padding = ImGui::GetStyle().FramePadding;
        const auto shown = specs.size() > 2 ? size_t{1} : specs.size();
        ImGui::SetCursorScreenPos(ImVec2(position.x + padding.x * 0.5f, position.y + padding.y));
        for (const auto *spec : specs | std::views::take(shown))
        {
            Professions::RenderIcon(*spec, ImGui::GetFontSize());
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        }
        if (specs.size() > shown)
            ImGui::Text("+%d", static_cast<int>(specs.size() - shown));
    }

    void render_role_choice(const BossWheel::Player &player)
    {
        const auto selection = selection_name(player);
        const auto &chosen = wish_of(player.name);
        const auto is_any = chosen.slot.role == SquadRoles::Role::Any;
        const auto can_play = [specs = specs_of(selection)](const SquadRoles::Wish &wish)
        { return std::ranges::any_of(specs, [&wish](const Specialization *spec)
                                     { return SquadRoles::CanPlay(*spec, wish.slot); }); };
        const auto is_possible = can_play(chosen);
        const auto normal_color = ImGui::GetStyleColorVec4(ImGuiCol_Text);
        ImGui::SetNextItemWidth(-FLT_MIN);
        const auto role_color = is_any ? normal_color : SquadRoles::ColorOf(chosen.slot);
        ImGui::PushStyleColor(ImGuiCol_Text, is_possible ? role_color : Theme::WARNING_TEXT_COLOR);
        const auto is_open = Theme::BeginCombo("##Role", chosen.name, ImGuiComboFlags_HeightLargest);
        ImGui::PopStyleColor();
        if (!is_open)
        {
            if (!is_possible && ImGui::IsItemHovered())
                ImGui::SetTooltip("None of the chosen specs can be played as %s.", chosen.name);
            return;
        }
        for (const auto &wish : SquadRoles::WISHES)
        {
            if (!can_play(wish))
            {
                ImGui::Selectable(wish.name, false, ImGuiSelectableFlags_Disabled);
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("None of the chosen specs can be played as %s.", wish.name);
                continue;
            }
            ImGui::PushStyleColor(ImGuiCol_Text, wish.slot.role == SquadRoles::Role::Any ? normal_color : SquadRoles::ColorOf(wish.slot));
            const auto is_clicked = ImGui::Selectable(wish.name, &wish == &chosen);
            ImGui::PopStyleColor();
            if (!is_clicked)
                continue;
            if (wish.slot.role == SquadRoles::Role::Any)
                Settings::WheelPlayerRoles.erase(player.name);
            else
                Settings::WheelPlayerRoles[player.name] = wish.name;
            Settings::Save(Globals::SettingsPath);
        }
        ImGui::EndCombo();
    }

    void render_spec(const Specialization &spec)
    {
        Professions::RenderIcon(spec, ImGui::GetFrameHeight());
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Professions::Find(spec.profession)->color, "%s", spec.name);
    }

    std::string squad_spin_label(const size_t player_count)
    {
        return "Spin for Squad (" + std::to_string(player_count) + ")###SpinSquad";
    }

    /* Centered below each other, with the hint under them. The position is the one of the cursor. */
    void render_spin_buttons(const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &players, const bool is_squad_shown, const float center_x, const float top, const float hint_width)
    {
        const auto can_spin = !boss_wheel.IsEmpty() && !is_rolling();
        const auto have_all_specs = std::ranges::all_of(players, [](const BossWheel::Player &player)
                                                        { return has_specs(selection_name(player)); });
        const auto center_next_item = [center_x](const float item_width)
        { ImGui::SetCursorPosX(center_x - item_width * 0.5f); };

        ImGui::SetCursorPosY(top);
        center_next_item(button_width("Spin for Me"));
        if (Theme::Button("Spin for Me") && can_spin && has_specs(""))
            spin_for_one(bosses);
        if (is_squad_shown)
        {
            const auto squad_label = squad_spin_label(players.size());
            center_next_item(button_width(squad_label.c_str()));
            if (Theme::Button(squad_label.c_str()) && can_spin && have_all_specs && !players.empty())
                spin_for_squad(bosses, players);
        }

        const auto *hint = "";
        if (is_rolling())
            hint = "Spinning...";
        else if (boss_wheel.IsEmpty())
            hint = "No boss is left with these filters.";
        else if (!has_specs("") || (is_squad_shown && !have_all_specs))
            hint = has_specs("") ? "Choose at least one spec for each player." : "Choose at least one spec.";
        else if (rolled_boss.name.empty())
            hint = "What should I do?";
        center_next_item(ImGui::CalcTextSize(hint, nullptr, false, hint_width).x);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + hint_width);
        ImGui::TextDisabled("%s", hint);
        ImGui::PopTextWrapPos();
    }

    void render_player_result(const std::string &name)
    {
        const auto result = squad_results.find(name);
        if (result == squad_results.end())
        {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("-");
        }
        else if (result->second.IsRevealed())
        {
            const auto column_end = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
            render_spec(*result->second.spec);
            if (!result->second.role.has_value())
                return;
            const auto &[slot, subgroup] = *result->second.role;
            const auto *role = SquadRoles::NameOf(slot);
            ImGui::SameLine();
            ImGui::SetCursorPosX(column_end - ImGui::CalcTextSize(role).x);
            ImGui::TextColored(SquadRoles::ColorOf(slot), "%s", role);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Subgroup %d", subgroup);
        }
        else
        {
            const auto specs = Professions::Specializations();
            const auto step = static_cast<size_t>(ImGui::GetTime() * 15.0) * 7 + std::hash<std::string>{}(name) % specs.size();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", specs[step % specs.size()].name);
        }
    }

    void render_squad(const std::vector<BossWheel::Player> &players, const std::string &squad_hint, const float width)
    {
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Theme::AccentColor(), "Squad");
        if (Settings::WheelRoles)
        {
            ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
            ImGui::TextDisabled("10 players: 2 Heal, 2 Boon DPS, 6 DPS");
        }
        if (!squad_hint.empty())
            ImGui::TextDisabled("%s", squad_hint.c_str());
        if (!is_rolling())
        {
            for (const auto &problem : role_problems)
                ImGui::TextColored(Theme::WARNING_TEXT_COLOR, "%s", problem.c_str());
        }
        ImGui::PopTextWrapPos();

        const auto button_width = ImGui::CalcTextSize("Reroll").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        const auto can_reroll = !rolled_boss.name.empty() && !solo_result.has_value() && !is_rolling();
        std::string removed_player;
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        const auto with_roles = Settings::WheelRoles;
        if (!players.empty() && ImGui::BeginTable(with_roles ? "WheelSquadRoles" : "WheelSquadTable", with_roles ? 6 : 5, flags, ImVec2(width, 0.0f)))
        {
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Sub", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(28.0f));
            ImGui::TableSetupColumn("Can play", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(80.0f));
            if (with_roles)
                ImGui::TableSetupColumn("Role", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(124.0f));
            ImGui::TableSetupColumn("Spec", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(with_roles ? 208.0f : 128.0f));
            ImGui::TableSetupColumn("##Action", ImGuiTableColumnFlags_WidthFixed, button_width);
            ImGui::TableHeadersRow();
            for (const auto &player : players)
            {
                ImGui::PushID(player.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                const auto is_cut_off = ImGui::CalcTextSize(player.name.c_str()).x > ImGui::GetContentRegionAvail().x;
                ImGui::TextUnformatted(player.name.c_str());
                if (is_cut_off && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", player.name.c_str());
                ImGui::TableNextColumn();
                if (player.subgroup > 0)
                    ImGui::Text("%d", player.subgroup);
                else if (!is_rolling() && std::ranges::find(added_players, player.name) != added_players.end())
                {
                    if (Theme::Button("x", ImVec2(-FLT_MIN, 0.0f)))
                        removed_player = player.name;
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Remove this player");
                }
                ImGui::TableNextColumn();
                render_player_filter(player);
                if (with_roles)
                {
                    ImGui::TableNextColumn();
                    render_role_choice(player);
                }
                ImGui::TableNextColumn();
                render_player_result(player.name);
                ImGui::TableNextColumn();
                if (can_reroll && Theme::Button("Reroll", ImVec2(-FLT_MIN, 0.0f)))
                    reroll_player(player);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (!removed_player.empty())
            std::erase(added_players, removed_player);

        static char new_player[64] = {};
        ImGui::SetNextItemWidth(width - button_width - ImGui::GetStyle().ItemSpacing.x);
        const auto submitted = ImGui::InputTextWithHint("##NewWheelPlayer", "Add a player", new_player, sizeof(new_player), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((Theme::Button("Add", ImVec2(button_width, 0.0f)) || submitted) && new_player[0] != '\0' && players.size() < BossWheel::MAX_SQUAD_SIZE)
        {
            if (std::ranges::find(players, new_player, &BossWheel::Player::name) == players.end())
                added_players.push_back(new_player);
            new_player[0] = '\0';
        }
        ImGui::EndGroup();
    }
}

void BossWheel::Render(const float width, const std::vector<Boss> &bosses, const std::string &done_hint, const std::vector<Player> &squad, const bool is_squad_shown, const std::string &squad_hint, const std::string &own_account)
{
    /* The card is as high as its content was in the previous frame. A scrollbar would make the wheels smaller,
       so that it is not needed anymore, and the wheels would flicker between both sizes. */
    static auto content_height = 0.0f;
    Theme::BeginCard("What Should I Do?", ImVec2(width, Theme::CardHeight(0, 0, content_height)), ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const auto content_start = ImGui::GetCursorPosY();

    render_boss_filters(done_hint);
    render_spec_filters();

    std::vector<Wheel::Entry> boss_entries;
    for (const auto &boss : bosses)
    {
        const auto has_mode = boss.has_challenge_mode || Settings::WheelNormalMode || !Settings::WheelChallengeMode;
        if (is_category_included(boss.category) && has_mode && !(Settings::WheelOpenBossesOnly && boss.is_done))
            boss_entries.push_back(Wheel::Entry{boss.name, boss.IsStrike() ? STRIKE_COLOR : RAID_COLOR});
    }
    boss_wheel.SetEntries(std::move(boss_entries));

    /* older versions saved the own role with an empty name */
    if (!own_account.empty())
    {
        if (auto role = Settings::WheelPlayerRoles.extract(""); !role.empty())
        {
            role.key() = own_account;
            Settings::WheelPlayerRoles.insert(std::move(role));
            Settings::Save(Globals::SettingsPath);
        }
    }

    auto players = squad;
    /* somebody who was added by hand can join later */
    for (const auto &name : added_players)
    {
        if (players.size() < MAX_SQUAD_SIZE && std::ranges::find(players, name, &Player::name) == players.end())
            players.push_back(Player{name, 0, name == own_account});
    }
    update_spec_wheel();

    ImGui::Spacing();

    const auto available_width = ImGui::GetContentRegionAvail().x;
    /* the spin buttons are between the wheels */
    const auto buttons_width = (std::max)({button_width("Spin for Me"), is_squad_shown ? button_width(squad_spin_label(players.size()).c_str()) : 0.0f});
    const auto middle_width = buttons_width + ImGui::GetStyle().ItemSpacing.x * 2.0f;
    const auto min_wheels_width = Theme::Scaled(500.0f) + middle_width;
    /* the squad is next to the wheels if they still fit side by side then */
    const auto beside_width = (std::max)(available_width * 0.3f, Theme::Scaled(Settings::WheelRoles ? 682.0f : 478.0f));
    const auto squad_beside = is_squad_shown && available_width - beside_width - ImGui::GetStyle().ItemSpacing.x >= min_wheels_width;
    const auto squad_width = squad_beside ? beside_width : (std::min)(available_width, Theme::Scaled(Settings::WheelRoles ? 700.0f : 500.0f));
    const auto wheels_width = squad_beside ? available_width - squad_width - ImGui::GetStyle().ItemSpacing.x : available_width;
    const auto side_by_side = wheels_width >= min_wheels_width;
    const auto wheel_space = side_by_side ? (wheels_width - middle_width) * 0.5f : wheels_width;
    const auto radius = (std::min)(wheel_space * 0.5f - Theme::Scaled(6.0f), Theme::Scaled(MAX_RADIUS));
    const auto start = ImGui::GetCursorPos();
    const auto center_x = start.x + wheels_width * 0.5f;
    ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
    const auto has_rolled = !rolled_boss.name.empty() && !is_rolling();
    if (boss_wheel.Draw(radius, has_rolled && !boss_wheel.IsEmpty()))
        spin_boss(bosses);
    if (side_by_side)
    {
        const auto button_count = is_squad_shown ? 2.0f : 1.0f;
        const auto buttons_height = ImGui::GetFrameHeight() * button_count + ImGui::GetStyle().ItemSpacing.y * (button_count - 1.0f);
        /* the middle of a wheel is below the half of its pointer */
        render_spin_buttons(bosses, players, is_squad_shown, center_x, start.y + radius * 1.054f - buttons_height * 0.5f, wheels_width - wheel_space - radius * 2.0f);
        ImGui::SetCursorPos(ImVec2(start.x + wheels_width - wheel_space * 0.5f - radius, start.y));
    }
    else
    {
        render_spin_buttons(bosses, players, is_squad_shown, center_x, ImGui::GetCursorPosY(), wheels_width);
        ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
    }
    if (spec_wheel.Draw(radius, has_rolled))
        respin_spec(players);
    const auto row_end = ImGui::GetCursorPosY();
    if (squad_beside)
        ImGui::SetCursorPos(ImVec2(start.x + available_width - squad_width, start.y));
    else
    {
        ImGui::Spacing();
        ImGui::SetCursorPosX(start.x + (available_width - squad_width) * 0.5f);
    }
    if (is_squad_shown)
        render_squad(players, squad_hint, squad_width);

    /* the card is below everything else, the group keeps its lines below each other */
    ImGui::SetCursorPos(ImVec2(start.x, (std::max)(row_end, ImGui::GetCursorPosY())));
    ImGui::Spacing();
    ImGui::BeginGroup();
    render_card(players, available_width);
    ImGui::EndGroup();

    save_to_history(players);
    render_history();

    content_height = ImGui::GetCursorPosY() - content_start;
    Theme::EndCard();
}
