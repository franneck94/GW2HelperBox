#include <algorithm>
#include <format>
#include <string>
#include <vector>

#include "imgui.h"

#include "PlayerWheel.h"
#include "Professions.h"
#include "Settings.h"
#include "Theme.h"
#include "Wheel.h"
#include "Wingman.h"
#include "WingmanTab.h"

namespace
{
    constexpr auto MAX_RADIUS = 200.0f;
    constexpr auto SPIN_SECONDS = 4.5;
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);

    Wheel wheel;
    std::string chosen_boss;
    auto mode_filter = Wingman::ModeFilter::All;
    std::string last_rolled_boss;
    std::string spun_for; // player, boss and mode of the last spin
    bool copied = false;

    /* Follows the boss wheel until another boss is chosen. */
    const BossWheel::Boss &render_boss_combo(const std::vector<BossWheel::Boss> &bosses)
    {
        if (const auto rolled_boss = BossWheel::RolledBoss(); !rolled_boss.empty() && rolled_boss != last_rolled_boss)
            chosen_boss = last_rolled_boss = rolled_boss;
        if (std::ranges::find(bosses, chosen_boss, &BossWheel::Boss::name) == bosses.end())
            chosen_boss = bosses.front().name;

        ImGui::SetNextItemWidth(Theme::Scaled(190.0f));
        if (ImGui::BeginCombo("##WingmanBoss", chosen_boss.c_str(), ImGuiComboFlags_HeightLarge))
        {
            std::vector<std::string> names;
            for (const auto &boss : bosses)
                names.push_back(boss.name);
            std::ranges::sort(names);
            for (const auto &name : names)
            {
                if (ImGui::Selectable(name.c_str(), name == chosen_boss))
                    chosen_boss = name;
            }
            ImGui::EndCombo();
        }
        return *std::ranges::find(bosses, chosen_boss, &BossWheel::Boss::name);
    }

    /* As it is said in the game, empty for all */
    const char *mode_name()
    {
        switch (mode_filter)
        {
        case Wingman::ModeFilter::Normal:
            return "NM";
        case Wingman::ModeFilter::Challenge:
            return "CM";
        default:
            return "";
        }
    }

    void render_mode_filter()
    {
        const auto render_option = [](const char *label, const Wingman::ModeFilter filter)
        {
            ImGui::SameLine();
            if (ImGui::RadioButton(label, mode_filter == filter))
                mode_filter = filter;
        };
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Kills:");
        render_option("All##WingmanMode", Wingman::ModeFilter::All);
        render_option("NM##WingmanMode", Wingman::ModeFilter::Normal);
        render_option("CM##WingmanMode", Wingman::ModeFilter::Challenge);
    }

    void render_kills(const Wingman::PlayerKills &player, const BossWheel::Boss &boss, const std::vector<BossWheel::Boss> &bosses)
    {
        auto specs = Wingman::SpecsAt(player, {boss.wingman_id}, mode_filter);
        const auto has_boss_kills = !specs.empty();
        if (!has_boss_kills)
        {
            std::vector<int> boss_ids;
            for (const auto &other : bosses)
                boss_ids.push_back(other.wingman_id);
            specs = Wingman::SpecsAt(player, boss_ids, mode_filter);
        }
        const std::string mode = mode_name();
        const auto kills_name = mode.empty() ? std::string{"kills"} : mode + " kills";
        if (specs.empty())
        {
            ImGui::TextDisabled("This player has no raid or strike %s on Wingman.", kills_name.c_str());
            return;
        }

        auto total = 0;
        std::vector<Wheel::Entry> entries;
        for (const auto &[spec, kills] : specs)
        {
            total += kills;
            entries.push_back(Wheel::Entry{spec->name, Professions::Find(spec->profession)->color, static_cast<float>(kills)});
        }
        wheel.SetEntries(std::move(entries));
        const auto boss_name = mode.empty() ? boss.name : boss.name + " " + mode;
        const auto key = Settings::WingmanPlayer + boss_name;
        if (spun_for != key)
            wheel.Reset();

        if (ImGui::Button("Spin##Wingman") && !wheel.IsSpinning())
        {
            wheel.SpinTo(wheel.RandomIndex(), SPIN_SECONDS);
            spun_for = key;
            copied = false;
        }
        const auto *result = wheel.Result();
        const auto &spec = result != nullptr ? specs[wheel.ResultIndex()] : specs.front();
        const auto share = 100.0f * static_cast<float>(spec.kills) / static_cast<float>(total);
        ImGui::SameLine();
        if (ImGui::Button("Copy for Discord##Wingman") && !wheel.IsSpinning())
        {
            ImGui::SetClipboardText(std::format("**{}**: {} {} **{}** ({:.0f}% of {} kills{})", boss_name, Settings::WingmanPlayer, result != nullptr ? "plays" : "would most likely play",
                                                spec.spec->name, share, total, has_boss_kills ? "" : " at all bosses")
                                        .c_str());
            copied = true;
        }
        if (copied)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("Copied!");
        }

        ImGui::TextUnformatted(Settings::WingmanPlayer.c_str());
        ImGui::SameLine();
        if (wheel.IsSpinning())
            ImGui::TextDisabled("would play...");
        else
        {
            ImGui::TextUnformatted(result != nullptr ? "plays" : "would most likely play");
            ImGui::SameLine();
            Professions::RenderIcon(*spec.spec, ImGui::GetTextLineHeight());
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
            ImGui::TextColored(Professions::Find(spec.spec->profession)->color, "%s", spec.spec->name);
            ImGui::SameLine();
            ImGui::TextDisabled("(%d of %d kills)", spec.kills, total);
        }
        if (!has_boss_kills)
            ImGui::TextColored(ERROR_COLOR, "There are no %s of %s on Wingman, so these are the %s of all bosses.", kills_name.c_str(), boss.name.c_str(), kills_name.c_str());
        ImGui::Spacing();

        const auto width = ImGui::GetContentRegionAvail().x;
        const auto side_by_side = width >= Theme::Scaled(500.0f);
        const auto wheel_space = side_by_side ? (std::min)(width * 0.5f, Theme::Scaled(MAX_RADIUS * 2.0f + 30.0f)) : width;
        const auto radius = (std::min)(wheel_space * 0.5f - Theme::Scaled(6.0f), Theme::Scaled(MAX_RADIUS));
        const auto start = ImGui::GetCursorPos();
        ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
        wheel.Draw(radius);
        const auto wheel_end = ImGui::GetCursorPosY();
        if (side_by_side)
            ImGui::SetCursorPos(ImVec2(start.x + wheel_space + ImGui::GetStyle().ItemSpacing.x, start.y));
        WingmanTab::RenderSpecs(specs, side_by_side ? (std::min)(width - wheel_space - ImGui::GetStyle().ItemSpacing.x, Theme::Scaled(560.0f)) : width);
        ImGui::SetCursorPosY((std::max)(wheel_end, ImGui::GetCursorPosY()));
        ImGui::TextDisabled("Kills: gw2wingman.nevermindcreations.de");
    }
}

void PlayerWheel::Render(const float width, const std::vector<BossWheel::Boss> &bosses, const std::vector<std::string> &squad)
{
    /* the card is as high as its content was in the previous frame */
    static auto content_height = 0.0f;
    Theme::BeginCard("What Would They Play?", ImVec2(width, Theme::CardHeight(0, 0, content_height)));
    const auto content_start = ImGui::GetCursorPosY();

    WingmanTab::RenderPlayerInput(squad);
    ImGui::SameLine();
    const auto &boss = render_boss_combo(bosses);
    render_mode_filter();
    if (Settings::WingmanPlayer.empty())
        ImGui::TextDisabled("Enter an account name to see what this player would play at a boss, going by the kills on Wingman.");
    else if (const auto &player = Wingman::KillsOf(Settings::WingmanPlayer); player.is_loading)
        ImGui::TextDisabled("Loading the kills...");
    else if (!player.error.empty())
        ImGui::TextColored(ERROR_COLOR, "%s", player.error.c_str());
    else
        render_kills(player, boss, bosses);

    content_height = ImGui::GetCursorPosY() - content_start;
    Theme::EndCard();
}
