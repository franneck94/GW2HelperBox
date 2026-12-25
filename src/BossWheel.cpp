#include <algorithm>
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

        bool IsRevealed() const { return ImGui::GetTime() >= reveal_time; }
    };

    Wheel boss_wheel;
    Wheel spec_wheel;

    BossWheel::Boss rolled_boss; // without a name before the first spin
    std::string rolled_mode;     // NM, CM, or empty if it does not matter
    std::string wheel_player;    // whose specs are on the wheel, empty for the own ones
    std::optional<Result> solo_result;
    std::map<std::string, Result> squad_results; // by player
    std::vector<std::string> added_players;      // by hand
    bool is_image_requested = false;
    bool is_card_outdated = false;
    std::string card_texture; // the same picture as for the clipboard, empty before the first result
    const char *copy_status = "";

    /* The own specs are the ones at the top, their name is empty. */
    std::string selection_name(const BossWheel::Player &player)
    {
        return player.is_self ? "" : player.name;
    }

    bool is_included(const Specialization &spec, const std::string &player)
    {
        if (player.empty())
            return !Settings::WheelExcludedSpecs.contains(spec.name);
        const auto excluded = Settings::WheelPlayerExcludedSpecs.find(player);
        return excluded == Settings::WheelPlayerExcludedSpecs.end() || !excluded->second.contains(spec.name);
    }

    void set_included(const Specialization &spec, const std::string &player, const bool included)
    {
        auto &excluded = player.empty() ? Settings::WheelExcludedSpecs : Settings::WheelPlayerExcludedSpecs[player];
        if (included)
            excluded.erase(spec.name);
        else
            excluded.insert(spec.name);
        if (!player.empty() && excluded.empty())
            Settings::WheelPlayerExcludedSpecs.erase(player);
    }

    bool has_specs(const std::string &player)
    {
        return std::ranges::any_of(Professions::Specializations(), [&player](const Specialization &spec)
                                   { return is_included(spec, player); });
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

    void spin_wheels(const std::vector<BossWheel::Boss> &bosses, const Specialization &spec)
    {
        const auto index = boss_wheel.RandomIndex();
        boss_wheel.SpinTo(index, BOSS_SPIN_SECONDS);
        rolled_boss = *std::ranges::find(bosses, boss_wheel.NameOf(index), &BossWheel::Boss::name);
        rolled_mode = roll_mode(rolled_boss);
        auto picture = BossPictures::Boss{rolled_boss.name};
        BossPictures::LoadArt(picture); // it takes a while the first time, so it starts during the spin

        update_spec_wheel();
        const auto specs = specs_of(wheel_player);
        spec_wheel.SpinTo(static_cast<size_t>(std::ranges::find(specs, &spec) - specs.begin()), SPEC_SPIN_SECONDS);
        solo_result.reset();
        squad_results.clear();
        card_texture.clear();
        is_card_outdated = true;
        reset_copy();
    }

    void spin_for_one(const std::vector<BossWheel::Boss> &bosses)
    {
        wheel_player.clear();
        const auto *spec = draw_specs({specs_of(wheel_player)}).front();
        spin_wheels(bosses, *spec);
        solo_result = Result{spec, ImGui::GetTime() + SPEC_SPIN_SECONDS};
    }

    /* The wheel shows the own specialization, the others are revealed one after another. */
    void spin_for_squad(const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &players)
    {
        std::vector<Specs> choices;
        for (const auto &player : players)
            choices.push_back(specs_of(selection_name(player)));
        const auto specs = draw_specs(std::move(choices));
        const auto self = std::ranges::find(players, true, &BossWheel::Player::is_self);
        const auto wheel_index = self != players.end() ? static_cast<size_t>(self - players.begin()) : 0;
        wheel_player = selection_name(players[wheel_index]);
        spin_wheels(bosses, *specs[wheel_index]);

        const auto now = ImGui::GetTime();
        const auto interval = (std::min)(MAX_REVEAL_INTERVAL, MAX_REVEAL_SECONDS / static_cast<double>(players.size()));
        for (size_t index = 0; index < players.size(); ++index)
            squad_results[players[index].name] = Result{specs[index], now + (index == wheel_index ? SPEC_SPIN_SECONDS : BOSS_SPIN_SECONDS + interval * static_cast<double>(index + 1))};
    }

    void reroll_player(const BossWheel::Player &player)
    {
        /* nobody gets the same one as before or as somebody else, as long as there are enough */
        const auto is_taken = [](const Specialization *spec)
        { return std::ranges::any_of(squad_results, [spec](const auto &entry)
                                     { return entry.second.spec == spec; }); };
        auto specs = specs_of(selection_name(player));
        if (specs.empty())
            return;
        std::ranges::shuffle(specs, random_engine);
        std::ranges::stable_partition(specs, [previous = squad_results[player.name].spec](const Specialization *spec)
                                      { return spec != previous; });
        std::ranges::stable_partition(specs, [&is_taken](const Specialization *spec)
                                      { return !is_taken(spec); });
        squad_results[player.name] = Result{specs.front(), ImGui::GetTime() + REROLL_SECONDS};
        is_card_outdated = true;
        reset_copy();
    }

    std::string boss_text()
    {
        return rolled_mode.empty() ? rolled_boss.name : rolled_boss.name + " " + rolled_mode;
    }

    /* With the formatting of Discord */
    std::string result_text(const std::vector<BossWheel::Player> &players)
    {
        if (solo_result.has_value())
            return "**" + boss_text() + "** as **" + solo_result->spec->name + "**";

        auto text = "**" + boss_text() + "**\n";
        std::map<int, std::string> subgroups;
        for (const auto &player : players)
        {
            if (const auto result = squad_results.find(player.name); result != squad_results.end())
                subgroups[player.subgroup] += "- " + player.name + ": " + result->second.spec->name + "\n";
        }
        for (const auto &[subgroup, lines] : subgroups)
        {
            if (subgroups.size() > 1)
                text += subgroup > 0 ? "__Subgroup " + std::to_string(subgroup) + "__\n" : "__Others__\n";
            text += lines;
        }
        return text;
    }

    /* Returns false as long as the artwork or an icon is loading. */
    bool collect_result(const std::vector<BossWheel::Player> &players, BossPictures::Roll &content)
    {
        content = BossPictures::Roll{{rolled_boss.name, rolled_boss.IsStrike()}, rolled_mode, {}, Theme::AccentColor()};
        auto is_complete = BossPictures::LoadArt(content.boss);
        const auto add_player = [&](const std::string &name, const int subgroup, const Specialization &spec)
        {
            auto &player = content.players.emplace_back(name, subgroup, spec.name, spec.profession, Professions::Find(spec.profession)->color);
            is_complete = Professions::LoadPicture(spec, player.icon) && is_complete;
        };
        if (solo_result.has_value())
            add_player("", 0, *solo_result->spec);
        for (const auto &player : players)
        {
            if (const auto result = squad_results.find(player.name); result != squad_results.end())
                add_player(player.name, player.subgroup, *result->second.spec);
        }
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

    /* After a reroll the previous card stays until the new one is there. */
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
        if (card_texture.empty())
            return;

        const auto *texture = Globals::APIDefs->Textures_Get(card_texture.c_str());
        if (texture == nullptr || texture->Resource == nullptr || texture->Width == 0)
            return;
        const auto card_width = (std::min)(width, Theme::Scaled(640.0f));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - card_width) * 0.5f);
        ImGui::Image(texture->Resource, ImVec2(card_width, card_width * static_cast<float>(texture->Height) / static_cast<float>(texture->Width)));
    }

    /* The label is in front of the box and can be clicked as well. */
    bool labeled_checkbox(const char *label, bool &value)
    {
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        const auto is_label_clicked = ImGui::IsItemClicked();
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        const auto is_box_clicked = ImGui::Checkbox((std::string{"##"} + label).c_str(), &value);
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

    void render_spec_filter(const Specialization &spec, const std::string &player, const float size)
    {
        const auto excluded = !is_included(spec, player);
        const auto position = ImGui::GetCursorScreenPos();
        Professions::RenderIcon(spec, size, excluded ? 0.2f : 1.0f);
        auto border_color = Professions::Find(spec.profession)->color;
        border_color.w = excluded ? 0.15f : 0.8f;
        ImGui::GetWindowDrawList()->AddRect(position, ImVec2(position.x + size, position.y + size), ImGui::GetColorU32(border_color), 4.0f);
        if (!ImGui::IsItemHovered())
            return;

        ImGui::SetTooltip("%s\nClick to %s, right-click for all of %s", spec.name, excluded ? "add" : "remove", spec.profession);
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
        const auto is_base_class = [](const Specialization &spec)
        { return std::string_view{spec.name} == spec.profession; };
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
            if (!ImGui::Button(label))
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

        for (const auto &profession : Professions::All())
        {
            const auto count = static_cast<float>(std::ranges::distance(specs_of_profession(profession.name)));
            const auto group_width = count * size + (count - 1.0f) * icon_spacing;
            if (&profession != &Professions::All().front() && ImGui::GetItemRectMax().x + group_spacing + group_width <= line_end)
                ImGui::SameLine(0.0f, group_spacing);
            render_profession_filters(profession, "", size, icon_spacing);
        }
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
        if (ImGui::BeginCombo("##Specs", is_all ? "All" : specs.empty() ? "None" : "", ImGuiComboFlags_HeightLargest))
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

    void render_spec(const Specialization &spec)
    {
        Professions::RenderIcon(spec, ImGui::GetFrameHeight());
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Professions::Find(spec.profession)->color, "%s", spec.name);
    }

    void render_controls(const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &players)
    {
        const auto can_spin = !boss_wheel.IsEmpty() && !is_rolling();
        const auto have_all_specs = std::ranges::all_of(players, [](const BossWheel::Player &player)
                                                        { return has_specs(selection_name(player)); });
        if (ImGui::Button("Spin") && can_spin && has_specs(""))
            spin_for_one(bosses);
        ImGui::SameLine();
        if (ImGui::Button(("Spin for Squad (" + std::to_string(players.size()) + ")###SpinSquad").c_str()) && can_spin && have_all_specs && !players.empty())
            spin_for_squad(bosses, players);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();

        if (is_rolling())
            ImGui::TextDisabled("Spinning...");
        else if (boss_wheel.IsEmpty())
            ImGui::TextDisabled("No boss is left with these filters.");
        else if (!has_specs("") || !have_all_specs)
            ImGui::TextDisabled(has_specs("") ? "Choose at least one spec for each player." : "Choose at least one spec.");
        else if (rolled_boss.name.empty())
            ImGui::TextDisabled("What should I do?");
        else
        {
            if (ImGui::Button("Copy Text"))
            {
                ImGui::SetClipboardText(result_text(players).c_str());
                reset_copy();
                copy_status = "Copied!";
            }
            ImGui::SameLine();
            if (ImGui::Button("Copy Image"))
                is_image_requested = true;
            if (is_image_requested)
                copy_image(players);
            ImGui::SameLine();
            ImGui::TextColored(Theme::AccentColor(), "%s", boss_text().c_str());
            if (solo_result.has_value())
            {
                ImGui::SameLine();
                ImGui::TextUnformatted("as");
                ImGui::SameLine();
                render_spec(*solo_result->spec);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", copy_status);
        }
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
            render_spec(*result->second.spec);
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
        ImGui::TextColored(Theme::AccentColor(), "Squad");
        if (!squad_hint.empty())
            ImGui::TextDisabled("%s", squad_hint.c_str());
        ImGui::PopTextWrapPos();

        const auto button_width = ImGui::CalcTextSize("Reroll").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        const auto can_reroll = !rolled_boss.name.empty() && !solo_result.has_value() && !is_rolling();
        std::string removed_player;
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!players.empty() && ImGui::BeginTable("WheelSquadTable", 5, flags, ImVec2(width, 0.0f)))
        {
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Sub", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(28.0f));
            ImGui::TableSetupColumn("Can play", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(80.0f));
            ImGui::TableSetupColumn("Spec", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(128.0f));
            ImGui::TableSetupColumn("##Action", ImGuiTableColumnFlags_WidthFixed, button_width);
            ImGui::TableHeadersRow();
            for (const auto &player : players)
            {
                ImGui::PushID(player.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(player.name.c_str());
                ImGui::TableNextColumn();
                if (player.subgroup > 0)
                    ImGui::Text("%d", player.subgroup);
                else if (!is_rolling() && std::ranges::find(added_players, player.name) != added_players.end())
                {
                    if (ImGui::Button("x", ImVec2(-FLT_MIN, 0.0f)))
                        removed_player = player.name;
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Remove this player");
                }
                ImGui::TableNextColumn();
                render_player_filter(player);
                ImGui::TableNextColumn();
                render_player_result(player.name);
                ImGui::TableNextColumn();
                if (can_reroll && ImGui::Button("Reroll", ImVec2(-FLT_MIN, 0.0f)))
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
        if ((ImGui::Button("Add", ImVec2(button_width, 0.0f)) || submitted) && new_player[0] != '\0')
        {
            if (std::ranges::find(players, new_player, &BossWheel::Player::name) == players.end())
                added_players.push_back(new_player);
            new_player[0] = '\0';
        }
        ImGui::EndGroup();
    }
}

void BossWheel::Render(const float width, const std::vector<Boss> &bosses, const std::string &done_hint, const std::vector<Player> &squad, const std::string &squad_hint, const std::string &own_account)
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

    auto players = squad;
    /* somebody who was added by hand can join later */
    for (const auto &name : added_players)
    {
        if (std::ranges::find(players, name, &Player::name) == players.end())
            players.push_back(Player{name, 0, name == own_account});
    }
    update_spec_wheel();

    ImGui::Spacing();
    render_controls(bosses, players);
    ImGui::Spacing();

    /* the squad is next to the wheels if there is enough space */
    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto squad_beside = available_width >= Theme::Scaled(1010.0f);
    const auto squad_width = squad_beside ? (std::max)(available_width * 0.3f, Theme::Scaled(478.0f)) : (std::min)(available_width, Theme::Scaled(500.0f));
    const auto wheels_width = squad_beside ? available_width - squad_width - ImGui::GetStyle().ItemSpacing.x : available_width;
    const auto side_by_side = wheels_width >= Theme::Scaled(500.0f);
    const auto wheel_space = side_by_side ? wheels_width * 0.5f : wheels_width;
    const auto radius = (std::min)(wheel_space * 0.5f - Theme::Scaled(6.0f), Theme::Scaled(MAX_RADIUS));
    const auto start = ImGui::GetCursorPos();
    ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
    boss_wheel.Draw(radius);
    if (side_by_side)
        ImGui::SetCursorPos(ImVec2(start.x + wheel_space * 1.5f - radius, start.y));
    else
        ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
    spec_wheel.Draw(radius);
    ImGui::Spacing();
    render_card(players, wheels_width);

    const auto wheels_end = ImGui::GetCursorPosY();
    if (squad_beside)
        ImGui::SetCursorPos(ImVec2(start.x + available_width - squad_width, start.y));
    render_squad(players, squad_hint, squad_width);

    content_height = (std::max)(wheels_end, ImGui::GetCursorPosY()) - content_start;
    Theme::EndCard();
}
