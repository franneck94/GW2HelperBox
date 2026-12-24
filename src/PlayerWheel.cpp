#include <algorithm>
#include <cfloat>
#include <format>
#include <ranges>
#include <string>
#include <vector>

#include "imgui.h"

#include "PlayerWheel.h"
#include "Professions.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "Wheel.h"
#include "Wingman.h"

namespace
{
    constexpr auto MAX_RADIUS = 200.0f;
    constexpr auto SPIN_SECONDS = 4.5;
    constexpr auto SHOWN_SPECS = 10;
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);

    Wheel wheel;
    std::string chosen_boss;
    std::string last_rolled_boss;
    std::string spun_for; // player and boss of the last spin
    bool copied = false;

    void show_player(const std::string &account)
    {
        if (!Wingman::KillsOf(account).error.empty())
            Wingman::Forget(account);
        Settings::WingmanPlayer = account;
        Settings::Save(Globals::SettingsPath);
    }

    void render_player_input(const std::vector<BossWheel::Player> &squad)
    {
        static char account[64] = {};
        static std::string shown_account;
        if (shown_account != Settings::WingmanPlayer)
        {
            shown_account = Settings::WingmanPlayer;
            shown_account.copy(account, sizeof(account) - 1);
            account[(std::min)(shown_account.size(), sizeof(account) - 1)] = '\0';
        }

        ImGui::SetNextItemWidth(Theme::Scaled(180.0f));
        const auto submitted = ImGui::InputTextWithHint("##WingmanPlayer", "Player, like Name.1234", account, sizeof(account), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ImGui::Button("Show") || submitted) && account[0] != '\0')
            show_player(account);

        if (!squad.empty())
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(Theme::Scaled(90.0f));
            if (ImGui::BeginCombo("##WingmanSquad", "Squad"))
            {
                for (const auto &player : squad)
                {
                    if (ImGui::Selectable(player.name.c_str(), player.name == Settings::WingmanPlayer))
                        show_player(player.name);
                }
                ImGui::EndCombo();
            }
        }
    }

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

    void render_specs(const std::vector<Wingman::SpecKills> &specs, const int total, const float width)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("WingmanSpecs", 3, flags, ImVec2(width, 0.0f)))
            return;

        ImGui::TableSetupColumn("Spec", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Kills", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(55.0f));
        ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        const auto render_row = [total](const Specialization *spec, const std::string &name, const int kills)
        {
            const auto share = static_cast<float>(kills) / static_cast<float>(total);
            const auto color = spec != nullptr ? Professions::Find(spec->profession)->color : Theme::MUTED_TEXT_COLOR;
            const auto size = ImGui::GetTextLineHeight();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (spec != nullptr)
            {
                Professions::RenderIcon(*spec, size);
                ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
            }
            ImGui::TextColored(color, "%s", name.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d", kills);
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(color.x * 0.65f, color.y * 0.65f, color.z * 0.65f, 1.0f));
            ImGui::ProgressBar(share, ImVec2(-FLT_MIN, size), std::format("{:.0f}%", share * 100.0f).c_str());
            ImGui::PopStyleColor();
        };
        for (const auto &[spec, kills] : specs | std::views::take(SHOWN_SPECS))
            render_row(spec, spec->name, kills);
        if (specs.size() > SHOWN_SPECS)
        {
            auto other_kills = 0;
            for (const auto &entry : specs | std::views::drop(SHOWN_SPECS))
                other_kills += entry.kills;
            render_row(nullptr, std::format("{} others", specs.size() - SHOWN_SPECS), other_kills);
        }
        ImGui::EndTable();
    }

    void render_kills(const Wingman::PlayerKills &player, const BossWheel::Boss &boss, const std::vector<BossWheel::Boss> &bosses)
    {
        auto specs = Wingman::SpecsAt(player, {boss.wingman_id});
        const auto has_boss_kills = !specs.empty();
        if (!has_boss_kills)
        {
            std::vector<int> boss_ids;
            for (const auto &other : bosses)
                boss_ids.push_back(other.wingman_id);
            specs = Wingman::SpecsAt(player, boss_ids);
        }
        if (specs.empty())
        {
            ImGui::TextDisabled("This player has no raid or strike kills on Wingman.");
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
        const auto key = Settings::WingmanPlayer + boss.name;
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
            ImGui::SetClipboardText(std::format("**{}**: {} {} **{}** ({:.0f}% of {} kills{})", boss.name, Settings::WingmanPlayer, result != nullptr ? "plays" : "would most likely play",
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
            ImGui::TextColored(ERROR_COLOR, "There are no kills of %s on Wingman, so these are the kills of all bosses.", boss.name.c_str());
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
        render_specs(specs, total, side_by_side ? (std::min)(width - wheel_space - ImGui::GetStyle().ItemSpacing.x, Theme::Scaled(560.0f)) : width);
        ImGui::SetCursorPosY((std::max)(wheel_end, ImGui::GetCursorPosY()));
        ImGui::TextDisabled("Kills: gw2wingman.nevermindcreations.de");
    }
}

void PlayerWheel::Render(const float width, const std::vector<BossWheel::Boss> &bosses, const std::vector<BossWheel::Player> &squad)
{
    /* the card is as high as its content was in the previous frame */
    static auto content_height = 0.0f;
    Theme::BeginCard("What Would They Play?", ImVec2(width, Theme::CardHeight(0, 0, content_height)));
    const auto content_start = ImGui::GetCursorPosY();

    render_player_input(squad);
    ImGui::SameLine();
    const auto &boss = render_boss_combo(bosses);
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
