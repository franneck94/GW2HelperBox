#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <random>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "imgui.h"

#include "BossWheel.h"
#include "Professions.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"

namespace
{
    constexpr auto PI = std::numbers::pi_v<float>;
    constexpr auto POINTER_ANGLE = -PI * 0.5f;
    constexpr auto MAX_RADIUS = 260.0f;
    constexpr auto HUB_SHARE = 0.16f;
    constexpr auto FULL_TURNS = 6.0f;
    constexpr auto BOSS_SPIN_SECONDS = 4.0;
    constexpr auto SPEC_SPIN_SECONDS = 5.5;
    constexpr auto REROLL_SECONDS = 0.8;
    constexpr auto MAX_REVEAL_INTERVAL = 0.3; // between two players
    constexpr auto MAX_REVEAL_SECONDS = 5.0;  // for all players
    const auto RAID_COLOR = ImVec4(0.30f, 0.42f, 0.66f, 1.0f);
    const auto STRIKE_COLOR = ImVec4(0.52f, 0.33f, 0.62f, 1.0f);

    struct Entry
    {
        std::string name;
        ImVec4 color;

        bool operator==(const Entry &other) const { return name == other.name; }
    };

    std::mt19937 random_engine{std::random_device{}()};

    class Wheel
    {
    public:
        /* Forgets the result if there are other entries than before. */
        void SetEntries(std::vector<Entry> new_entries)
        {
            if (entries == new_entries)
                return;
            entries = std::move(new_entries);
            winner.reset();
            start_angle = end_angle = 0.0f;
        }

        bool IsEmpty() const { return entries.empty(); }
        bool IsSpinning() const { return winner.has_value() && ImGui::GetTime() < start_time + duration; }
        /* nullptr until it has stopped */
        const Entry *Result() const { return winner.has_value() && !IsSpinning() ? &entries[*winner] : nullptr; }

        size_t RandomIndex() const { return std::uniform_int_distribution<size_t>{0, entries.size() - 1}(random_engine); }
        const std::string &NameOf(const size_t index) const { return entries[index].name; }

        void SpinTo(const size_t index, const double seconds)
        {
            winner = index;
            const auto position_in_segment = std::uniform_real_distribution<float>{0.15f, 0.85f}(random_engine);
            const auto target = POINTER_ANGLE - (static_cast<float>(*winner) + position_in_segment) * segment_angle();
            start_angle = std::fmod(end_angle, 2.0f * PI);
            auto distance = std::fmod(target - start_angle, 2.0f * PI);
            if (distance < 0.0f)
                distance += 2.0f * PI;
            end_angle = start_angle + distance + FULL_TURNS * 2.0f * PI;
            start_time = ImGui::GetTime();
            duration = seconds;
        }

        void Draw(const float radius) const
        {
            const auto position = ImGui::GetCursorScreenPos();
            const auto pointer_size = radius * 0.09f;
            const auto center = ImVec2(position.x + radius, position.y + radius + pointer_size * 0.6f);
            ImGui::Dummy(ImVec2(radius * 2.0f, radius * 2.0f + pointer_size * 0.6f));

            auto *draw_list = ImGui::GetWindowDrawList();
            const auto rotation = angle();
            for (size_t index = 0; index < entries.size(); ++index)
                draw_segment(draw_list, center, radius, index, rotation);

            const auto rim_color = ImGui::GetColorU32(Theme::AccentColor());
            draw_list->AddCircle(center, radius, rim_color, 96, 2.5f);
            draw_list->AddCircleFilled(center, radius * HUB_SHARE, ImGui::GetColorU32(ImGuiCol_PopupBg), 32);
            draw_list->AddCircle(center, radius * HUB_SHARE, rim_color, 32, 2.0f);
            draw_list->AddTriangleFilled(ImVec2(center.x - pointer_size * 0.7f, position.y), ImVec2(center.x + pointer_size * 0.7f, position.y),
                                         ImVec2(center.x, position.y + pointer_size * 1.8f), rim_color);
        }

    private:
        float segment_angle() const { return 2.0f * PI / static_cast<float>(entries.size()); }

        float angle() const
        {
            if (!winner.has_value())
                return start_angle;
            const auto rest = 1.0f - std::clamp(static_cast<float>((ImGui::GetTime() - start_time) / duration), 0.0f, 1.0f);
            return end_angle - (end_angle - start_angle) * rest * rest * rest * rest;
        }

        void draw_segment(ImDrawList *draw_list, const ImVec2 &center, const float radius, const size_t index, const float rotation) const
        {
            const auto &entry = entries[index];
            const auto start = rotation + static_cast<float>(index) * segment_angle();
            const auto middle = start + segment_angle() * 0.5f;
            const auto is_loser = Result() != nullptr && *winner != index;
            const auto brightness = (index % 2 == 0 ? 0.85f : 0.70f) * (is_loser ? 0.45f : 1.0f);
            const auto color = ImGui::GetColorU32(ImVec4(entry.color.x * brightness, entry.color.y * brightness, entry.color.z * brightness, 1.0f));

            if (entries.size() == 1)
                draw_list->AddCircleFilled(center, radius, color, 96);
            else
            {
                draw_list->PathLineTo(center);
                draw_list->PathArcTo(center, radius, start, start + segment_angle(), (std::max)(4, static_cast<int>(96 / entries.size())));
                draw_list->PathFillConvex(color);
            }

            /* the text is drawn horizontally at a place that is never clipped and then rotated to its place */
            const auto text_end = radius * 0.88f; // the pointer covers the rest
            const auto max_width = text_end - radius * (HUB_SHARE + 0.05f);
            const auto full_width = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, entry.name.c_str()).x;
            /* the segment gets narrower towards the center, so long names have to be smaller to fit at their inner end */
            const auto fitting_scale = segment_angle() * text_end / (ImGui::GetFontSize() * 0.95f + segment_angle() * full_width);
            const auto font_size = ImGui::GetFontSize() * (std::min)({1.0f, max_width / full_width, fitting_scale});
            const auto text_size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, entry.name.c_str());
            const auto origin = draw_list->GetClipRectMin();
            const auto first_vertex = draw_list->VtxBuffer.Size;
            draw_list->AddText(ImGui::GetFont(), font_size, origin, IM_COL32(255, 255, 255, is_loser ? 110 : 255), entry.name.c_str());
            const auto cos_angle = std::cos(middle);
            const auto sin_angle = std::sin(middle);
            for (auto vertex = first_vertex; vertex < draw_list->VtxBuffer.Size; ++vertex)
            {
                auto &vertex_position = draw_list->VtxBuffer[vertex].pos;
                const auto x = vertex_position.x - origin.x + text_end - text_size.x;
                const auto y = vertex_position.y - origin.y - text_size.y * 0.5f;
                vertex_position = ImVec2(center.x + x * cos_angle - y * sin_angle, center.y + x * sin_angle + y * cos_angle);
            }
        }

        std::vector<Entry> entries;
        std::optional<size_t> winner;
        float start_angle = 0.0f;
        float end_angle = 0.0f;
        double start_time = 0.0;
        double duration = 0.0;
    };

    struct Result
    {
        const Specialization *spec = nullptr;
        double reveal_time = 0.0;

        bool IsRevealed() const { return ImGui::GetTime() >= reveal_time; }
    };

    Wheel boss_wheel;
    Wheel spec_wheel;

    std::string rolled_boss; // empty before the first spin
    double boss_reveal_time = 0.0;
    std::optional<Result> solo_result;
    std::map<std::string, Result> squad_results; // by player
    std::vector<std::string> added_players;      // by hand
    bool copied = false;

    bool is_excluded(const Specialization &spec)
    {
        return Settings::WheelExcludedSpecs.contains(spec.name);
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

    void spin_wheels(const Specialization &spec)
    {
        const auto now = ImGui::GetTime();
        const auto boss = boss_wheel.RandomIndex();
        boss_wheel.SpinTo(boss, BOSS_SPIN_SECONDS);
        rolled_boss = boss_wheel.NameOf(boss);
        boss_reveal_time = now + BOSS_SPIN_SECONDS;

        const auto specs = allowed_specs();
        spec_wheel.SpinTo(static_cast<size_t>(std::ranges::find(specs, &spec) - specs.begin()), SPEC_SPIN_SECONDS);
        solo_result.reset();
        squad_results.clear();
        copied = false;
    }

    void spin_for_one()
    {
        const auto *spec = draw_specs(1).front();
        spin_wheels(*spec);
        solo_result = Result{spec, ImGui::GetTime() + SPEC_SPIN_SECONDS};
    }

    /* The wheel shows the own specialization, the others are revealed one after another. */
    void spin_for_squad(const std::vector<BossWheel::Player> &players)
    {
        const auto specs = draw_specs(players.size());
        const auto self = std::ranges::find(players, true, &BossWheel::Player::is_self);
        const auto wheel_index = self != players.end() ? static_cast<size_t>(self - players.begin()) : 0;
        spin_wheels(*specs[wheel_index]);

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
        copied = false;
    }

    /* With the formatting of Discord */
    std::string result_text(const std::vector<BossWheel::Player> &players)
    {
        if (solo_result.has_value())
            return "**" + rolled_boss + "** as **" + solo_result->spec->name + "**";

        auto text = "**" + rolled_boss + "**\n";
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

    void render_boss_filters(const std::string &done_hint)
    {
        const auto checkbox = [](const char *label, bool &value)
        {
            if (ImGui::Checkbox(label, &value))
                Settings::Save(Globals::SettingsPath);
        };
        checkbox("Raids", Settings::WheelRaids);
        ImGui::SameLine();
        checkbox("Strikes", Settings::WheelStrikes);
        ImGui::SameLine();
        checkbox("Only bosses still open this week", Settings::WheelOpenBossesOnly);
        if (Settings::WheelOpenBossesOnly && !done_hint.empty())
        {
            ImGui::SameLine();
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

    void render_controls(const std::vector<BossWheel::Player> &players)
    {
        const auto can_spin = !boss_wheel.IsEmpty() && !spec_wheel.IsEmpty() && !is_rolling();
        if (ImGui::Button("Spin") && can_spin)
            spin_for_one();
        ImGui::SameLine();
        if (ImGui::Button(("Spin for Squad (" + std::to_string(players.size()) + ")###SpinSquad").c_str()) && can_spin && !players.empty())
            spin_for_squad(players);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();

        if (is_rolling())
            ImGui::TextDisabled("Spinning...");
        else if (boss_wheel.IsEmpty() || spec_wheel.IsEmpty())
            ImGui::TextDisabled("%s", boss_wheel.IsEmpty() ? "No boss is left with these filters." : "Choose at least one spec.");
        else if (rolled_boss.empty())
            ImGui::TextDisabled("What should I do?");
        else
        {
            if (ImGui::Button("Copy for Discord"))
            {
                ImGui::SetClipboardText(result_text(players).c_str());
                copied = true;
            }
            ImGui::SameLine();
            ImGui::TextColored(Theme::AccentColor(), "%s", rolled_boss.c_str());
            if (solo_result.has_value())
            {
                ImGui::SameLine();
                ImGui::TextUnformatted("as");
                ImGui::SameLine();
                render_spec(*solo_result->spec);
            }
            if (copied)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("Copied!");
            }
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
        const auto can_reroll = !rolled_boss.empty() && !solo_result.has_value() && !spec_wheel.IsEmpty() && !is_rolling();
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

    std::vector<Entry> boss_entries;
    for (const auto &boss : bosses)
    {
        if ((boss.is_strike ? Settings::WheelStrikes : Settings::WheelRaids) && !(Settings::WheelOpenBossesOnly && boss.is_done))
            boss_entries.push_back(Entry{boss.name, boss.is_strike ? STRIKE_COLOR : RAID_COLOR});
    }
    boss_wheel.SetEntries(std::move(boss_entries));

    std::vector<Entry> spec_entries;
    for (const auto *spec : allowed_specs())
        spec_entries.push_back(Entry{spec->name, Professions::Find(spec->profession)->color});
    spec_wheel.SetEntries(std::move(spec_entries));

    auto players = squad;
    /* somebody who was added by hand can join later */
    for (const auto &name : added_players)
    {
        if (std::ranges::find(players, name, &Player::name) == players.end())
            players.push_back(Player{name});
    }

    ImGui::Spacing();
    render_controls(players);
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
