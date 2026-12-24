#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <utility>

#include "Theme.h"

namespace
{
    struct Palette
    {
        const char *name;
        ImVec4 accent;
        ImVec4 surface_tint; // multiplied with SURFACE_COLORS
    };

    const Palette PALETTES[] = {
        {Theme::DEFAULT_NAME, Theme::GOLD_COLOR, ImVec4(1.0f, 1.0f, 1.0f, 1.0f)},
        {"Blue", ImVec4(0.45f, 0.74f, 1.0f, 1.0f), ImVec4(0.85f, 1.0f, 1.25f, 1.0f)},
        {"Green", ImVec4(0.50f, 0.88f, 0.56f, 1.0f), ImVec4(0.85f, 1.05f, 0.90f, 1.0f)},
        {"Red", ImVec4(1.0f, 0.50f, 0.45f, 1.0f), ImVec4(1.30f, 0.95f, 0.88f, 1.0f)},
        {"Purple", ImVec4(0.79f, 0.62f, 1.0f, 1.0f), ImVec4(1.15f, 0.92f, 1.20f, 1.0f)},
        {"Black", ImVec4(0.85f, 0.87f, 0.90f, 1.0f), ImVec4(0.60f, 0.53f, 0.42f, 1.0f)},
    };
    constexpr auto NEXUS_STYLE_NAME = "Nexus Style";

    const std::pair<ImGuiCol, float> ACCENT_COLORS[] = {
        {ImGuiCol_CheckMark, 1.0f},
        {ImGuiCol_SliderGrab, 0.70f},
        {ImGuiCol_SliderGrabActive, 1.0f},
        {ImGuiCol_ButtonActive, 0.45f},
        {ImGuiCol_ResizeGripHovered, 0.54f},
        {ImGuiCol_ResizeGripActive, 1.0f},
        {ImGuiCol_TabHovered, 0.54f},
        {ImGuiCol_TabActive, 0.45f},
        {ImGuiCol_TabUnfocusedActive, 0.35f},
    };

    const std::pair<ImGuiCol, ImVec4> SURFACE_COLORS[] = {
        {ImGuiCol_WindowBg, ImVec4(0.075f, 0.085f, 0.11f, 0.96f)},
        {ImGuiCol_PopupBg, ImVec4(0.10f, 0.115f, 0.145f, 0.98f)},
        {ImGuiCol_Border, ImVec4(0.24f, 0.27f, 0.33f, 0.70f)},
        {ImGuiCol_FrameBg, ImVec4(0.15f, 0.17f, 0.22f, 1.0f)},
        {ImGuiCol_FrameBgHovered, ImVec4(0.20f, 0.23f, 0.29f, 1.0f)},
        {ImGuiCol_FrameBgActive, ImVec4(0.24f, 0.27f, 0.34f, 1.0f)},
        {ImGuiCol_TitleBg, ImVec4(0.06f, 0.07f, 0.09f, 1.0f)},
        {ImGuiCol_TitleBgActive, ImVec4(0.10f, 0.115f, 0.15f, 1.0f)},
        {ImGuiCol_TitleBgCollapsed, ImVec4(0.06f, 0.07f, 0.09f, 0.80f)},
        {ImGuiCol_ScrollbarGrab, ImVec4(0.27f, 0.30f, 0.37f, 1.0f)},
        {ImGuiCol_ScrollbarGrabHovered, ImVec4(0.35f, 0.39f, 0.47f, 1.0f)},
        {ImGuiCol_ScrollbarGrabActive, ImVec4(0.42f, 0.46f, 0.55f, 1.0f)},
        {ImGuiCol_Button, ImVec4(0.21f, 0.25f, 0.33f, 1.0f)},
        {ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.33f, 0.43f, 1.0f)},
        {ImGuiCol_Header, ImVec4(0.17f, 0.20f, 0.26f, 1.0f)},
        {ImGuiCol_HeaderHovered, ImVec4(0.23f, 0.27f, 0.35f, 1.0f)},
        {ImGuiCol_HeaderActive, ImVec4(0.27f, 0.31f, 0.40f, 1.0f)},
        {ImGuiCol_Separator, ImVec4(0.24f, 0.27f, 0.33f, 0.70f)},
        {ImGuiCol_ResizeGrip, ImVec4(0.27f, 0.30f, 0.37f, 0.60f)},
        {ImGuiCol_Tab, ImVec4(0.12f, 0.14f, 0.18f, 1.0f)},
        {ImGuiCol_TabUnfocused, ImVec4(0.10f, 0.12f, 0.15f, 1.0f)},
        {ImGuiCol_TableHeaderBg, ImVec4(0.14f, 0.16f, 0.21f, 1.0f)},
        {ImGuiCol_TableBorderStrong, ImVec4(0.22f, 0.25f, 0.31f, 1.0f)},
        {ImGuiCol_TableBorderLight, ImVec4(0.16f, 0.18f, 0.23f, 1.0f)},
    };

    const std::pair<ImGuiCol, ImVec4> OTHER_COLORS[] = {
        {ImGuiCol_Text, ImVec4(0.90f, 0.91f, 0.93f, 1.0f)},
        {ImGuiCol_TextDisabled, Theme::MUTED_TEXT_COLOR},
        {ImGuiCol_ScrollbarBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f)},
        {ImGuiCol_TableRowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f)},
        {ImGuiCol_TableRowBgAlt, ImVec4(1.0f, 1.0f, 1.0f, 0.03f)},
    };

    const auto CARD_COLOR = ImVec4(0.105f, 0.12f, 0.155f, 1.0f);

    auto accent_color = Theme::GOLD_COLOR;
    auto card_color = CARD_COLOR;
    auto font_scale = 1.0f;

    ImVec4 multiply(const ImVec4 &color, const ImVec4 &factor)
    {
        return ImVec4(color.x * factor.x, color.y * factor.y, color.z * factor.z, color.w * factor.w);
    }

    void coin_text(const long long copper, const ImVec4 &gold_color, const ImVec4 &silver_color, const ImVec4 &copper_color)
    {
        const auto amount = std::llabs(copper);
        const auto spacing = ImGui::CalcTextSize(" ").x;
        ImGui::BeginGroup();
        ImGui::TextColored(gold_color, "%s%lldg", copper < 0 ? "-" : "", amount / 10000);
        ImGui::SameLine(0.0f, spacing);
        ImGui::TextColored(silver_color, "%llds", amount % 10000 / 100);
        ImGui::SameLine(0.0f, spacing);
        ImGui::TextColored(copper_color, "%lldc", amount % 100);
        ImGui::EndGroup();
    }
}

std::vector<const char *> Theme::Names()
{
    std::vector<const char *> names;
    for (const auto &palette : PALETTES)
        names.push_back(palette.name);
    names.push_back(NEXUS_STYLE_NAME);
    return names;
}

const ImVec4 &Theme::AccentColor()
{
    return accent_color;
}

float Theme::Scaled(const float pixels)
{
    return pixels * font_scale;
}

Theme::FontScale::FontScale(const int percent)
{
    font_scale = static_cast<float>(percent) / 100.0f;

    /* ImGui reads the scale of the font only in PushFont and PopFont, so nothing else sees the changed value. */
    auto *font = ImGui::GetFont();
    const auto original_scale = font->Scale;
    font->Scale *= font_scale;
    ImGui::PushFont(font);
    font->Scale = original_scale;
}

Theme::FontScale::~FontScale()
{
    ImGui::PopFont();
    font_scale = 1.0f;
}

Theme::Scope::Scope(const std::string &name)
{
    if (name == NEXUS_STYLE_NAME)
    {
        accent_color = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
        card_color = ImGui::GetStyleColorVec4(ImGuiCol_ChildBg);
        return;
    }

    const auto *palette = std::ranges::find(PALETTES, name, &Palette::name);
    if (palette == std::end(PALETTES))
        palette = std::begin(PALETTES);
    accent_color = palette->accent;
    card_color = multiply(CARD_COLOR, palette->surface_tint);

    const auto push_color = [this](const ImGuiCol index, const ImVec4 &color)
    {
        ImGui::PushStyleColor(index, color);
        ++color_count;
    };
    for (const auto &[index, color] : OTHER_COLORS)
        push_color(index, color);
    for (const auto &[index, color] : SURFACE_COLORS)
        push_color(index, multiply(color, palette->surface_tint));
    for (const auto &[index, brightness] : ACCENT_COLORS)
        push_color(index, multiply(palette->accent, ImVec4(brightness, brightness, brightness, 1.0f)));

    const auto push_var = [this](const ImGuiStyleVar index, const auto value)
    {
        ImGui::PushStyleVar(index, value);
        ++var_count;
    };
    push_var(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
    push_var(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
    push_var(ImGuiStyleVar_CellPadding, ImVec2(6.0f, 3.0f));
    push_var(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 6.0f));
    push_var(ImGuiStyleVar_WindowRounding, 8.0f);
    push_var(ImGuiStyleVar_ChildRounding, 6.0f);
    push_var(ImGuiStyleVar_PopupRounding, 6.0f);
    push_var(ImGuiStyleVar_FrameRounding, 4.0f);
    push_var(ImGuiStyleVar_GrabRounding, 4.0f);
    push_var(ImGuiStyleVar_TabRounding, 5.0f);
    push_var(ImGuiStyleVar_ScrollbarRounding, 6.0f);
    push_var(ImGuiStyleVar_ScrollbarSize, 12.0f);
    push_var(ImGuiStyleVar_FrameBorderSize, 0.0f);
}

Theme::Scope::~Scope()
{
    ImGui::PopStyleVar(var_count);
    ImGui::PopStyleColor(color_count);
}

Theme::ColumnLayout::ColumnLayout() : start(ImGui::GetCursorPos())
{
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto columns = width > Scaled(750.0f) ? 3 : (width > Scaled(450.0f) ? 2 : 1);
    item_width = (width - ImGui::GetStyle().ItemSpacing.x * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    column_ends.assign(columns, start.y);
}

void Theme::ColumnLayout::BeginItem()
{
    const auto offset = (item_width + ImGui::GetStyle().ItemSpacing.x) * static_cast<float>(next_column);
    ImGui::SetCursorPos(ImVec2(start.x + offset, column_ends[next_column]));
    const auto position = ImGui::GetCursorScreenPos();
    ImGui::PushClipRect(position, ImVec2(position.x + item_width, FLT_MAX), true);
    ImGui::BeginGroup();
}

void Theme::ColumnLayout::EndItem()
{
    ImGui::EndGroup();
    ImGui::PopClipRect();
    const auto &spacing = ImGui::GetStyle().ItemSpacing;
    column_ends[next_column] = ImGui::GetCursorPosY() - spacing.y + spacing.x;
    next_column = (next_column + 1) % column_ends.size();
}

void Theme::ColumnLayout::End()
{
    ImGui::SetCursorPos(ImVec2(start.x, *std::ranges::max_element(column_ends)));
}

void Theme::BeginCard(const char *title, const ImVec2 &size)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, card_color);
    ImGui::BeginChild(title, size, true);
    ImGui::PopStyleColor();

    ImGui::TextColored(accent_color, "%s", title);
    ImGui::Separator();
    ImGui::Spacing();
}

void Theme::EndCard()
{
    ImGui::EndChild();
}

float Theme::CardHeight(const int text_lines, const int frame_rows, const float extra_height)
{
    const auto &style = ImGui::GetStyle();
    const auto title_height = ImGui::GetTextLineHeightWithSpacing() + style.ItemSpacing.y * 2.0f;
    return style.WindowPadding.y * 2.0f + title_height + ImGui::GetTextLineHeightWithSpacing() * static_cast<float>(text_lines) +
           ImGui::GetFrameHeightWithSpacing() * static_cast<float>(frame_rows) + extra_height;
}

bool Theme::StarButton(const char *id, const bool active)
{
    const auto size = ImGui::GetTextLineHeight();
    const auto position = ImGui::GetCursorScreenPos();
    const auto clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
    const auto color = ImGui::GetColorU32(active || ImGui::IsItemHovered() ? GOLD_COLOR : MUTED_TEXT_COLOR);

    const auto radius = size * 0.48f;
    const auto center = ImVec2(position.x + size * 0.5f, position.y + size * 0.53f);
    std::array<ImVec2, 10> points;
    std::array<ImVec2, 5> inner_points;
    for (size_t index = 0; index < points.size(); ++index)
    {
        const auto is_inner = index % 2 == 1;
        const auto distance = is_inner ? radius * 0.45f : radius;
        const auto angle = std::numbers::pi_v<float> * (static_cast<float>(index) / 5.0f - 0.5f);
        points[index] = ImVec2(center.x + std::cos(angle) * distance, center.y + std::sin(angle) * distance);
        if (is_inner)
            inner_points[index / 2] = points[index];
    }

    auto *draw_list = ImGui::GetWindowDrawList();
    if (active)
    {
        draw_list->AddConvexPolyFilled(inner_points.data(), static_cast<int>(inner_points.size()), color);
        for (size_t index = 0; index < points.size(); index += 2)
            draw_list->AddTriangleFilled(points[(index + 9) % 10], points[index], points[index + 1], color);
    }
    draw_list->AddPolyline(points.data(), static_cast<int>(points.size()), color, true, 1.0f);
    return clicked;
}

void Theme::CoinText(const long long copper)
{
    coin_text(copper, GOLD_COLOR, SILVER_COLOR, COPPER_COLOR);
}

void Theme::CoinText(const long long copper, const ImVec4 &color)
{
    coin_text(copper, color, color, color);
}
