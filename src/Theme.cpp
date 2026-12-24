#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <utility>

#include "Theme.h"

namespace
{
    const std::pair<ImGuiCol, ImVec4> COLORS[] = {
        {ImGuiCol_Text, ImVec4(0.90f, 0.91f, 0.93f, 1.0f)},
        {ImGuiCol_TextDisabled, Theme::MUTED_TEXT_COLOR},
        {ImGuiCol_WindowBg, ImVec4(0.075f, 0.085f, 0.11f, 0.96f)},
        {ImGuiCol_PopupBg, ImVec4(0.10f, 0.115f, 0.145f, 0.98f)},
        {ImGuiCol_Border, ImVec4(0.24f, 0.27f, 0.33f, 0.70f)},
        {ImGuiCol_FrameBg, ImVec4(0.15f, 0.17f, 0.22f, 1.0f)},
        {ImGuiCol_FrameBgHovered, ImVec4(0.20f, 0.23f, 0.29f, 1.0f)},
        {ImGuiCol_FrameBgActive, ImVec4(0.24f, 0.27f, 0.34f, 1.0f)},
        {ImGuiCol_TitleBg, ImVec4(0.06f, 0.07f, 0.09f, 1.0f)},
        {ImGuiCol_TitleBgActive, ImVec4(0.10f, 0.115f, 0.15f, 1.0f)},
        {ImGuiCol_TitleBgCollapsed, ImVec4(0.06f, 0.07f, 0.09f, 0.80f)},
        {ImGuiCol_ScrollbarBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f)},
        {ImGuiCol_ScrollbarGrab, ImVec4(0.27f, 0.30f, 0.37f, 1.0f)},
        {ImGuiCol_ScrollbarGrabHovered, ImVec4(0.35f, 0.39f, 0.47f, 1.0f)},
        {ImGuiCol_ScrollbarGrabActive, ImVec4(0.42f, 0.46f, 0.55f, 1.0f)},
        {ImGuiCol_CheckMark, Theme::GOLD_COLOR},
        {ImGuiCol_SliderGrab, ImVec4(0.72f, 0.56f, 0.24f, 1.0f)},
        {ImGuiCol_SliderGrabActive, Theme::GOLD_COLOR},
        {ImGuiCol_Button, ImVec4(0.21f, 0.25f, 0.33f, 1.0f)},
        {ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.33f, 0.43f, 1.0f)},
        {ImGuiCol_ButtonActive, ImVec4(0.46f, 0.35f, 0.15f, 1.0f)},
        {ImGuiCol_Header, ImVec4(0.17f, 0.20f, 0.26f, 1.0f)},
        {ImGuiCol_HeaderHovered, ImVec4(0.23f, 0.27f, 0.35f, 1.0f)},
        {ImGuiCol_HeaderActive, ImVec4(0.27f, 0.31f, 0.40f, 1.0f)},
        {ImGuiCol_Separator, ImVec4(0.24f, 0.27f, 0.33f, 0.70f)},
        {ImGuiCol_ResizeGrip, ImVec4(0.27f, 0.30f, 0.37f, 0.60f)},
        {ImGuiCol_ResizeGripHovered, ImVec4(0.55f, 0.42f, 0.18f, 1.0f)},
        {ImGuiCol_ResizeGripActive, Theme::GOLD_COLOR},
        {ImGuiCol_Tab, ImVec4(0.12f, 0.14f, 0.18f, 1.0f)},
        {ImGuiCol_TabHovered, ImVec4(0.55f, 0.42f, 0.18f, 1.0f)},
        {ImGuiCol_TabActive, ImVec4(0.46f, 0.35f, 0.15f, 1.0f)},
        {ImGuiCol_TabUnfocused, ImVec4(0.10f, 0.12f, 0.15f, 1.0f)},
        {ImGuiCol_TabUnfocusedActive, ImVec4(0.36f, 0.28f, 0.13f, 1.0f)},
        {ImGuiCol_TableHeaderBg, ImVec4(0.14f, 0.16f, 0.21f, 1.0f)},
        {ImGuiCol_TableBorderStrong, ImVec4(0.22f, 0.25f, 0.31f, 1.0f)},
        {ImGuiCol_TableBorderLight, ImVec4(0.16f, 0.18f, 0.23f, 1.0f)},
        {ImGuiCol_TableRowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f)},
        {ImGuiCol_TableRowBgAlt, ImVec4(1.0f, 1.0f, 1.0f, 0.03f)},
    };

    const auto CARD_COLOR = ImVec4(0.105f, 0.12f, 0.155f, 1.0f);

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

Theme::Scope::Scope()
{
    for (const auto &[index, color] : COLORS)
    {
        ImGui::PushStyleColor(index, color);
        ++color_count;
    }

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
    const auto columns = width > 750.0f ? 3 : (width > 450.0f ? 2 : 1);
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
    ImGui::PushStyleColor(ImGuiCol_ChildBg, CARD_COLOR);
    ImGui::BeginChild(title, size, true);
    ImGui::PopStyleColor();

    ImGui::TextColored(GOLD_COLOR, "%s", title);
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

void Theme::CoinText(const long long copper)
{
    coin_text(copper, GOLD_COLOR, SILVER_COLOR, COPPER_COLOR);
}

void Theme::CoinText(const long long copper, const ImVec4 &color)
{
    coin_text(copper, color, color, color);
}
