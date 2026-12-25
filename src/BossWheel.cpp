#include <algorithm>
#include <cfloat>
#include <map>
#include <optional>
#include <random>
#include <ranges>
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
    std::optional<Result> solo_result;
    std::map<std::string, Result> squad_results; // by player
    std::vector<std::string> added_players;      // by hand
    bool is_image_requested = false;
    const char *copy_status = "";

    bool is_excluded(const Specialization &spec)
    {
        return Settings::WheelExcludedSpecs.contains(spec.name);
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

    std::vector<const Specialization *> allowed_specs()
    {
        std::vector<const Specialization *> specs;
        for (const auto &spec : Professions::Specializations())
        {
            if (!is_excluded(spec))
                specs.push_back(&spec);
        }
        return specs;
    }

    /* Everybody gets a different one, as long as there are enough. */
    std::vector<const Specialization *> draw_specs(const size_t count)
    {
        const auto specs = allowed_specs();
        std::vector<const Specialization *> drawn;
        while (drawn.size() < count)
        {
            auto shuffled = specs;
            std::ranges::shuffle(shuffled, random_engine);
            shuffled.resize((std::min)(shuffled.size(), count - drawn.size()));
            drawn.insert(drawn.end(), shuffled.begin(), shuffled.end());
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

    void spin_wheels(const std::vector<BossWheel::Boss> &bosses, const Specialization &spec)
    {
        const auto index = boss_wheel.RandomIndex();
        boss_wheel.SpinTo(index, BOSS_SPIN_SECONDS);
        rolled_boss = *std::ranges::find(bosses, boss_wheel.NameOf(index), &BossWheel::Boss::name);
        rolled_mode = roll_mode(rolled_boss);
        auto picture = BossPictures::Boss{rolled_boss.name};
        BossPictures::LoadArt(picture); // it takes a while the first time, so it starts during the spin

        const auto specs = allowed_specs();
        spec_wheel.SpinTo(static_cast<size_t>(std::ranges::find(specs, &spec) - specs.begin()), SPEC_SPIN_SECONDS);
        solo_result.reset();
        squad_results.clear();
        reset_copy();
    }

    void spin_for_one(const std::vector<BossWheel::Boss> &bosses)
    {
        const auto *spec = draw_specs(1).front();
        spin_wheels(bosses, *spec);
        solo_result = Result{spec, ImGui::GetTime() + SPEC_SPIN_SECONDS};
    }

    /* The wheel shows the own specialization, the others are revealed one after another. */
    void spin_for_squad(const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &players)
    {
        const auto specs = draw_specs(players.size());
        const auto self = std::ranges::find(players, true, &BossWheel::Player::is_self);
        const auto wheel_index = self != players.end() ? static_cast<size_t>(self - players.begin()) : 0;
        spin_wheels(bosses, *specs[wheel_index]);

        const auto now = ImGui::GetTime();
        const auto interval = (std::min)(MAX_REVEAL_INTERVAL, MAX_REVEAL_SECONDS / static_cast<double>(players.size()));
        for (size_t index = 0; index < players.size(); ++index)
            squad_results[players[index].name] = Result{specs[index], now + (index == wheel_index ? SPEC_SPIN_SECONDS : BOSS_SPIN_SECONDS + interval * static_cast<double>(index + 1))};
    }

    void reroll_player(const std::string &name)
    {
        /* nobody gets the same one as before or as somebody else, as long as there are enough */
        const auto is_taken = [](const Specialization *spec)
        { return std::ranges::any_of(squad_results, [spec](const auto &entry)
                                     { return entry.second.spec == spec; }); };
        auto specs = draw_specs(allowed_specs().size());
        std::ranges::stable_partition(specs, [&is_taken](const Specialization *spec)
                                      { return !is_taken(spec); });
        if (specs.empty())
            return;
        squad_results[name] = Result{specs.front(), ImGui::GetTime() + REROLL_SECONDS};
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

    /* Copies the result as soon as the artwork and the icons are loaded. */
    void copy_image(const std::vector<BossWheel::Player> &players)
    {
        auto content = BossPictures::Roll{{rolled_boss.name, rolled_boss.IsStrike()}, rolled_mode, {}, Theme::AccentColor()};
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

        copy_status = "Loading the pictures...";
        if (!is_complete)
            return;
        is_image_requested = false;
        copy_status = BossPictures::Copy(content) ? "Copied!" : "The image could not be copied.";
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

    void set_excluded(const Specialization &spec, const bool excluded)
    {
        if (excluded)
            Settings::WheelExcludedSpecs.insert(spec.name);
        else
            Settings::WheelExcludedSpecs.erase(spec.name);
    }

    void render_spec_filter(const Specialization &spec, const float size)
    {
        const auto excluded = is_excluded(spec);
        const auto position = ImGui::GetCursorScreenPos();
        Professions::RenderIcon(spec, size, excluded ? 0.2f : 1.0f);
        auto border_color = Professions::Find(spec.profession)->color;
        border_color.w = excluded ? 0.15f : 0.8f;
        ImGui::GetWindowDrawList()->AddRect(position, ImVec2(position.x + size, position.y + size), ImGui::GetColorU32(border_color), 4.0f);
        if (!ImGui::IsItemHovered())
            return;

        ImGui::SetTooltip("%s\nClick to %s, right-click for all of %s", spec.name, excluded ? "add" : "remove", spec.profession);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            set_excluded(spec, !excluded);
        else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        {
            for (const auto &other : Professions::Specializations())
            {
                if (std::string_view{other.profession} == spec.profession)
                    set_excluded(other, !excluded);
            }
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
        auto included = std::ranges::none_of(base_classes, is_excluded);
        if (labeled_checkbox("Base classes", included))
        {
            for (const auto &spec : base_classes)
                set_excluded(spec, !included);
            Settings::Save(Globals::SettingsPath);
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
        for (const auto &[label, excluded] : {std::pair{"All", false}, std::pair{"None", true}})
        {
            ImGui::SameLine();
            if (!ImGui::Button(label))
                continue;
            for (const auto &spec : Professions::Specializations())
                set_excluded(spec, excluded);
            Settings::Save(Globals::SettingsPath);
        }
        ImGui::SameLine();
        render_base_class_filter();

        for (const auto &profession : Professions::All())
        {
            const auto belongs_to_profession = [&profession](const Specialization &spec)
            { return std::string_view{spec.profession} == profession.name; };
            const auto count = static_cast<float>(std::ranges::count_if(Professions::Specializations(), belongs_to_profession));
            const auto group_width = count * size + (count - 1.0f) * icon_spacing;
            if (&profession != &Professions::All().front() && ImGui::GetItemRectMax().x + group_spacing + group_width <= line_end)
                ImGui::SameLine(0.0f, group_spacing);

            auto is_first = true;
            for (const auto &spec : Professions::Specializations() | std::views::filter(belongs_to_profession))
            {
                if (!std::exchange(is_first, false))
                    ImGui::SameLine(0.0f, icon_spacing);
                render_spec_filter(spec, size);
            }
        }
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
        const auto can_spin = !boss_wheel.IsEmpty() && !spec_wheel.IsEmpty() && !is_rolling();
        if (ImGui::Button("Spin") && can_spin)
            spin_for_one(bosses);
        ImGui::SameLine();
        if (ImGui::Button(("Spin for Squad (" + std::to_string(players.size()) + ")###SpinSquad").c_str()) && can_spin && !players.empty())
            spin_for_squad(bosses, players);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();

        if (is_rolling())
            ImGui::TextDisabled("Spinning...");
        else if (boss_wheel.IsEmpty() || spec_wheel.IsEmpty())
            ImGui::TextDisabled("%s", boss_wheel.IsEmpty() ? "No boss is left with these filters." : "Choose at least one spec.");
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
        const auto can_reroll = !rolled_boss.name.empty() && !solo_result.has_value() && !spec_wheel.IsEmpty() && !is_rolling();
        std::string removed_player;
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!players.empty() && ImGui::BeginTable("WheelSquadTable", 4, flags, ImVec2(width, 0.0f)))
        {
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, 1.3f);
            ImGui::TableSetupColumn("Sub", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(28.0f));
            ImGui::TableSetupColumn("Spec", ImGuiTableColumnFlags_WidthStretch, 0.9f);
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
                render_player_result(player.name);
                ImGui::TableNextColumn();
                if (can_reroll && ImGui::Button("Reroll", ImVec2(-FLT_MIN, 0.0f)))
                    reroll_player(player.name);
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

void BossWheel::Render(const float width, const std::vector<Boss> &bosses, const std::string &done_hint, const std::vector<Player> &squad, const std::string &squad_hint)
{
    /* the card is as high as its content was in the previous frame */
    static auto content_height = 0.0f;
    Theme::BeginCard("What Should I Do?", ImVec2(width, Theme::CardHeight(0, 0, content_height)));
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

    std::vector<Wheel::Entry> spec_entries;
    for (const auto *spec : allowed_specs())
        spec_entries.push_back(Wheel::Entry{spec->name, Professions::Find(spec->profession)->color});
    spec_wheel.SetEntries(std::move(spec_entries));

    auto players = squad;
    /* somebody who was added by hand can join later */
    for (const auto &name : added_players)
    {
        if (std::ranges::find(players, name, &Player::name) == players.end())
            players.push_back(Player{name});
    }

    ImGui::Spacing();
    render_controls(bosses, players);
    ImGui::Spacing();

    /* the squad is next to the wheels if there is enough space */
    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto squad_beside = available_width >= Theme::Scaled(900.0f);
    const auto squad_width = squad_beside ? available_width * 0.3f : (std::min)(available_width, Theme::Scaled(500.0f));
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

    const auto wheels_end = ImGui::GetCursorPosY();
    if (squad_beside)
        ImGui::SetCursorPos(ImVec2(start.x + available_width - squad_width, start.y));
    render_squad(players, squad_hint, squad_width);

    content_height = (std::max)(wheels_end, ImGui::GetCursorPosY()) - content_start;
    Theme::EndCard();
}
