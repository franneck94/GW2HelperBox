#include <algorithm>

#include "Popup.h"
#include "Theme.h"

namespace
{
    constexpr auto MARGIN = 10.0f;
    constexpr auto SPACING = 8.0f;
    constexpr auto SLIDE_SECONDS = 0.3f;
    constexpr auto BAR_HEIGHT = 3.0f;
    constexpr auto MAX_HEIGHT = 320.0f;
    constexpr auto ICON_SIZE = 40.0f;

    /* 0 outside of the screen, 1 when it is fully visible */
    float slide_progress(const float age, const float duration)
    {
        const auto progress = std::clamp((std::min)(age, duration - age) / SLIDE_SECONDS, 0.0f, 1.0f);
        const auto rest = 1.0f - progress;
        return 1.0f - rest * rest * rest;
    }

    void render_icon(const Texture_t *icon, const char letter, const ImVec4 &color)
    {
        const auto size = Theme::Scaled(ICON_SIZE);
        const auto position = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(position.x + size, position.y + size);
        auto *draw_list = ImGui::GetWindowDrawList();
        if (icon != nullptr && icon->Resource != nullptr)
            draw_list->AddImageRounded((ImTextureID)icon->Resource, position, end, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32_WHITE, 5.0f);
        else
        {
            const auto font_size = ImGui::GetFontSize() * 1.5f;
            const char text[] = {letter, '\0'};
            const auto text_size = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, text);
            draw_list->AddRectFilled(position, end, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.2f)), 5.0f);
            draw_list->AddText(ImGui::GetFont(), font_size, ImVec2(position.x + (size - text_size.x) * 0.5f, position.y + (size - text_size.y) * 0.5f),
                               ImGui::GetColorU32(color), text);
        }
        draw_list->AddRect(position, end, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.6f)), 5.0f);
        ImGui::Dummy(ImVec2(size, size));
    }
}

bool Popup::Render(float &offset_y, const std::function<void()> &render_content) const
{
    if (age >= duration)
        return false;

    const auto window_width = Theme::Scaled(width);
    const auto progress = slide_progress(age, duration);
    const auto hidden_width = (window_width + MARGIN) * (1.0f - progress);
    const auto x = on_right_side ? (std::max)(MARGIN, ImGui::GetIO().DisplaySize.x - window_width - MARGIN) + hidden_width : MARGIN - hidden_width;
    ImGui::SetNextWindowPos(ImVec2(x, offset_y), ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(window_width, 0.0f), ImVec2(window_width, Theme::Scaled(MAX_HEIGHT)));
    ImGui::SetNextWindowBgAlpha(0.95f);

    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                       ImGuiWindowFlags_AlwaysAutoResize;
    auto dismissed = false;
    if (ImGui::Begin(("##Popup" + id).c_str(), nullptr, flags))
    {
        render_icon(icon, icon_letter, color);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(color, "%s", title.c_str());
        render_content();
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();

        const auto position = ImGui::GetWindowPos();
        const auto size = ImGui::GetWindowSize();
        const auto rounding = ImGui::GetStyle().WindowRounding;
        const auto bar_start = ImVec2(position.x + rounding, position.y + size.y - BAR_HEIGHT);
        const auto bar_width = (size.x - rounding * 2.0f) * (1.0f - age / duration);
        auto *draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(position, ImVec2(position.x + size.x, position.y + size.y));
        draw_list->AddRectFilled(bar_start, ImVec2(bar_start.x + bar_width, bar_start.y + BAR_HEIGHT), ImGui::GetColorU32(color), 1.5f);
        draw_list->PopClipRect();

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
        {
            ImGui::SetTooltip("Click to dismiss");
            dismissed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        }
    }
    offset_y += (ImGui::GetWindowSize().y + SPACING) * progress;
    ImGui::End();
    return !dismissed;
}
