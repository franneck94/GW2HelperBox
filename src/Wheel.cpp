#include <algorithm>
#include <cfloat>
#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"

#include "Theme.h"
#include "Wheel.h"

namespace
{
    constexpr auto PI = std::numbers::pi_v<float>;
    constexpr auto POINTER_ANGLE = -PI * 0.5f;
    constexpr auto HUB_SHARE = 0.16f;
    constexpr auto FULL_TURNS = 6.0f;
    constexpr auto MIN_FONT_SHARE = 0.4f; // smaller names cannot be read

    std::mt19937 random_engine{std::random_device{}()};
}

void Wheel::SetEntries(std::vector<Entry> new_entries)
{
    if (entries == new_entries)
        return;
    entries = std::move(new_entries);
    winner.reset();
    start_angle = end_angle = 0.0f;
}

size_t Wheel::RandomIndex() const
{
    return std::uniform_int_distribution<size_t>{0, entries.size() - 1}(random_engine);
}

void Wheel::SpinTo(const size_t index, const double seconds)
{
    winner = index;
    const auto position_in_segment = std::uniform_real_distribution<float>{0.15f, 0.85f}(random_engine);
    const auto target = POINTER_ANGLE - (static_cast<float>(index) + position_in_segment) * segment_angle();
    start_angle = std::fmod(end_angle, 2.0f * PI);
    auto distance = std::fmod(target - start_angle, 2.0f * PI);
    if (distance < 0.0f)
        distance += 2.0f * PI;
    end_angle = start_angle + distance + FULL_TURNS * 2.0f * PI;
    start_time = ImGui::GetTime();
    duration = seconds;
}

bool Wheel::Draw(const float radius, const bool can_respin) const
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
    const auto hub_radius = radius * HUB_SHARE;
    auto is_clicked = false;
    auto is_hovered = false;
    if (can_respin)
    {
        const auto cursor = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(center.x - hub_radius, center.y - hub_radius));
        ImGui::PushID(this);
        is_clicked = ImGui::InvisibleButton("##Respin", ImVec2(hub_radius * 2.0f, hub_radius * 2.0f));
        is_hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        ImGui::SetCursorScreenPos(cursor);
    }
    draw_list->AddCircleFilled(center, hub_radius, ImGui::GetColorU32(is_hovered ? ImGuiCol_ButtonHovered : ImGuiCol_PopupBg), 32);
    draw_list->AddCircle(center, hub_radius, rim_color, 32, 2.0f);
    if (can_respin)
    {
        if (is_hovered)
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        constexpr auto label = "Respin";
        const auto full_size = ImGui::CalcTextSize(label);
        const auto scale = (std::min)(1.0f, hub_radius * 1.7f / full_size.x);
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize() * scale, ImVec2(center.x - full_size.x * scale * 0.5f, center.y - full_size.y * scale * 0.5f),
                           ImGui::GetColorU32(ImGuiCol_Text), label);
    }
    draw_list->AddTriangleFilled(ImVec2(center.x - pointer_size * 0.7f, position.y), ImVec2(center.x + pointer_size * 0.7f, position.y),
                                 ImVec2(center.x, position.y + pointer_size * 1.8f), rim_color);
    return is_clicked;
}

float Wheel::segment_angle() const
{
    return 2.0f * PI / static_cast<float>(entries.size());
}

float Wheel::angle() const
{
    if (!winner.has_value())
        return start_angle;
    const auto rest = 1.0f - std::clamp(static_cast<float>((ImGui::GetTime() - start_time) / duration), 0.0f, 1.0f);
    return end_angle - (end_angle - start_angle) * rest * rest * rest * rest;
}

void Wheel::draw_segment(ImDrawList *draw_list, const ImVec2 &center, const float radius, const size_t index, const float rotation) const
{
    const auto &entry = entries[index];
    const auto size = segment_angle();
    const auto start = rotation + size * static_cast<float>(index);
    const auto is_loser = Result() != nullptr && *winner != index;
    const auto brightness = (index % 2 == 0 ? 0.85f : 0.70f) * (is_loser ? 0.45f : 1.0f);
    const auto color = ImGui::GetColorU32(ImVec4(entry.color.x * brightness, entry.color.y * brightness, entry.color.z * brightness, 1.0f));

    if (entries.size() == 1)
        draw_list->AddCircleFilled(center, radius, color, 96);
    else
    {
        /* only convex shapes can be filled, so large segments consist of several parts that overlap a bit */
        const auto parts = static_cast<int>(std::ceil(size / (PI * 0.5f)));
        const auto part_size = size / static_cast<float>(parts);
        for (auto part = 0; part < parts; ++part)
        {
            const auto part_start = start + part_size * static_cast<float>(part);
            const auto part_end = part_start + part_size + (part + 1 < parts ? 0.01f : 0.0f);
            draw_list->PathLineTo(center);
            draw_list->PathArcTo(center, radius, part_start, part_end, (std::max)(4, static_cast<int>(part_size * 15.0f)));
            draw_list->PathFillConvex(color);
        }
    }
    draw_name(draw_list, center, radius, index, start + size * 0.5f, is_loser);
}

/* The text is drawn horizontally at a place that is never clipped and then rotated to its place. */
void Wheel::draw_name(ImDrawList *draw_list, const ImVec2 &center, const float radius, const size_t index, const float middle, const bool is_loser) const
{
    const auto &name = entries[index].name;
    const auto text_end = radius * 0.88f; // the pointer covers the rest
    const auto max_width = text_end - radius * (HUB_SHARE + 0.05f);
    const auto full_width = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, name.c_str()).x;
    /* the segment gets narrower towards the center, so long names have to be smaller to fit at their inner end */
    const auto fitting_scale = segment_angle() * text_end / (ImGui::GetFontSize() * 0.95f + segment_angle() * full_width);
    const auto scale = (std::min)({1.0f, max_width / full_width, fitting_scale});
    if (scale < MIN_FONT_SHARE)
        return;

    const auto font_size = ImGui::GetFontSize() * scale;
    const auto text_size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, name.c_str());
    const auto origin = draw_list->GetClipRectMin();
    const auto first_vertex = draw_list->VtxBuffer.Size;
    draw_list->AddText(ImGui::GetFont(), font_size, origin, IM_COL32(255, 255, 255, is_loser ? 110 : 255), name.c_str());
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
