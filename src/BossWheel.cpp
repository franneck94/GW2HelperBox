#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <random>
#include <string>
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
    constexpr auto MAX_RADIUS = 200.0f;
    constexpr auto HUB_SHARE = 0.16f;
    constexpr auto FULL_TURNS = 6.0f;
    constexpr auto BOSS_SPIN_SECONDS = 4.0;
    constexpr auto CLASS_SPIN_SECONDS = 5.5;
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

        void Spin(const double seconds)
        {
            winner = std::uniform_int_distribution<size_t>{0, entries.size() - 1}(random_engine);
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
            auto font_size = (std::min)(ImGui::GetFontSize(), segment_angle() * radius * 0.75f);
            auto text_size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, entry.name.c_str());
            if (text_size.x > max_width)
            {
                font_size *= max_width / text_size.x;
                text_size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, entry.name.c_str());
            }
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

    Wheel boss_wheel;
    Wheel class_wheel;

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

    void render_class_filters()
    {
        const auto size = Theme::Scaled(26.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Classes");
        for (const auto &profession : Professions::All())
        {
            ImGui::SameLine();
            const auto excluded = Settings::WheelExcludedClasses.contains(profession.name);
            const auto position = ImGui::GetCursorScreenPos();
            ImGui::BeginGroup();
            Professions::RenderIcon(profession, size, excluded ? 0.25f : 1.0f);
            ImGui::EndGroup();
            const auto end = ImVec2(position.x + size, position.y + size);
            const auto &color = profession.color;
            ImGui::GetWindowDrawList()->AddRect(position, end, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, excluded ? 0.15f : 0.8f)), 4.0f);
            if (!ImGui::IsItemHovered())
                continue;

            ImGui::SetTooltip("%s\n%s", profession.name, excluded ? "Click to add to the wheel" : "Click to remove from the wheel");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (excluded)
                    Settings::WheelExcludedClasses.erase(profession.name);
                else
                    Settings::WheelExcludedClasses.insert(profession.name);
                Settings::Save(Globals::SettingsPath);
            }
        }
    }

    void render_result()
    {
        const auto *boss = boss_wheel.Result();
        const auto *entry = class_wheel.Result();
        if (boss_wheel.IsEmpty() || class_wheel.IsEmpty())
            ImGui::TextDisabled("%s", boss_wheel.IsEmpty() ? "No boss is left with these filters." : "Choose at least one class.");
        else if (boss_wheel.IsSpinning() || class_wheel.IsSpinning())
            ImGui::TextDisabled("Spinning...");
        else if (boss == nullptr || entry == nullptr)
            ImGui::TextDisabled("What should I do?");
        else
        {
            ImGui::TextColored(Theme::AccentColor(), "%s", boss->name.c_str());
            ImGui::SameLine();
            ImGui::TextUnformatted("as");
            ImGui::SameLine();
            if (const auto *profession = Professions::Find(entry->name); profession != nullptr)
            {
                Professions::RenderIcon(*profession, ImGui::GetFrameHeight());
                ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
            }
            ImGui::TextColored(entry->color, "%s", entry->name.c_str());
        }
    }
}

void BossWheel::Render(const float width, const std::vector<Boss> &bosses, const std::string &done_hint)
{
    /* the card is as high as its content was in the previous frame */
    static auto content_height = 0.0f;
    Theme::BeginCard("What Should I Do?", ImVec2(width, Theme::CardHeight(0, 0, content_height)));
    const auto content_start = ImGui::GetCursorPosY();

    render_boss_filters(done_hint);
    render_class_filters();

    std::vector<Entry> boss_entries;
    for (const auto &boss : bosses)
    {
        if ((boss.is_strike ? Settings::WheelStrikes : Settings::WheelRaids) && !(Settings::WheelOpenBossesOnly && boss.is_done))
            boss_entries.push_back(Entry{boss.name, boss.is_strike ? STRIKE_COLOR : RAID_COLOR});
    }
    boss_wheel.SetEntries(std::move(boss_entries));

    std::vector<Entry> class_entries;
    for (const auto &profession : Professions::All())
    {
        if (!Settings::WheelExcludedClasses.contains(profession.name))
            class_entries.push_back(Entry{profession.name, profession.color});
    }
    class_wheel.SetEntries(std::move(class_entries));

    ImGui::Spacing();
    if (ImGui::Button("Spin") && !boss_wheel.IsEmpty() && !class_wheel.IsEmpty() && !boss_wheel.IsSpinning() && !class_wheel.IsSpinning())
    {
        boss_wheel.Spin(BOSS_SPIN_SECONDS);
        class_wheel.Spin(CLASS_SPIN_SECONDS);
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    render_result();
    ImGui::Spacing();

    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto side_by_side = available_width >= Theme::Scaled(500.0f);
    const auto wheel_space = side_by_side ? available_width * 0.5f : available_width;
    const auto radius = (std::min)(wheel_space * 0.5f - Theme::Scaled(6.0f), Theme::Scaled(MAX_RADIUS));
    const auto start = ImGui::GetCursorPos();
    ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
    boss_wheel.Draw(radius);
    if (side_by_side)
        ImGui::SetCursorPos(ImVec2(start.x + wheel_space * 1.5f - radius, start.y));
    else
        ImGui::SetCursorPosX(start.x + wheel_space * 0.5f - radius);
    class_wheel.Draw(radius);

    content_height = ImGui::GetCursorPosY() - content_start;
    Theme::EndCard();
}
