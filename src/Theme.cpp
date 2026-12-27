#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <format>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "imgui.h"
#include "imgui_internal.h"

#include "Professions.h"
#include "Theme.h"

namespace
{
    /* The themes only differ in the accent color, the surfaces and backgrounds are neutral. */
    struct Palette
    {
        const char *name;
        ImVec4 accent;
        ImVec4 tint = ImVec4(1.0f, 1.0f, 1.0f, 1.0f); // multiplied with SURFACE_COLORS and BACKGROUND_COLORS
    };

    const Palette PALETTES[] = {
        {Theme::DEFAULT_NAME, Theme::GOLD_COLOR},
        {"Blue", ImVec4(0.45f, 0.74f, 1.0f, 1.0f)},
        {"Green", ImVec4(0.50f, 0.88f, 0.56f, 1.0f)},
        {"Red", ImVec4(1.0f, 0.50f, 0.45f, 1.0f)},
        {"Purple", ImVec4(0.79f, 0.62f, 1.0f, 1.0f)},
        {"Black", ImVec4(0.85f, 0.87f, 0.90f, 1.0f), ImVec4(0.60f, 0.53f, 0.42f, 1.0f)},
        {"Pastel Rosa", ImVec4(1.00f, 0.74f, 0.83f, 1.0f)},
        {"Pastel Peach", ImVec4(1.00f, 0.80f, 0.68f, 1.0f)},
        {"Pastel Lemon", ImVec4(0.98f, 0.93f, 0.67f, 1.0f)},
        {"Pastel Mint", ImVec4(0.70f, 0.94f, 0.81f, 1.0f)},
        {"Pastel Sky", ImVec4(0.69f, 0.87f, 1.00f, 1.0f)},
        {"Pastel Lavender", ImVec4(0.84f, 0.77f, 1.00f, 1.0f)},
        {"Julia Rosa", ImVec4(0.980f, 0.420f, 0.784f, 1.0f)},   // #fa6bc8
        {"Julia Purple", ImVec4(0.769f, 0.412f, 0.961f, 1.0f)}, // #c469f5
    };
    constexpr auto CLASS_THEME_NAME = "My Class";
    constexpr auto NEXUS_STYLE_NAME = "Nexus Style";
    constexpr auto CHANGE_SECONDS = 2.5;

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

    const std::pair<ImGuiCol, ImVec4> BACKGROUND_COLORS[] = {
        {ImGuiCol_WindowBg, ImVec4(0.075f, 0.085f, 0.11f, 0.96f)},
        {ImGuiCol_PopupBg, ImVec4(0.10f, 0.115f, 0.145f, 0.98f)},
        {ImGuiCol_TitleBg, ImVec4(0.06f, 0.07f, 0.09f, 1.0f)},
        {ImGuiCol_TitleBgActive, ImVec4(0.10f, 0.115f, 0.15f, 1.0f)},
        {ImGuiCol_TitleBgCollapsed, ImVec4(0.06f, 0.07f, 0.09f, 0.80f)},
        {ImGuiCol_Tab, ImVec4(0.12f, 0.14f, 0.18f, 1.0f)},
        {ImGuiCol_TabUnfocused, ImVec4(0.10f, 0.12f, 0.15f, 1.0f)},
        {ImGuiCol_TableHeaderBg, ImVec4(0.14f, 0.16f, 0.21f, 1.0f)},
    };

    const std::pair<ImGuiCol, ImVec4> SURFACE_COLORS[] = {
        {ImGuiCol_Border, ImVec4(0.24f, 0.27f, 0.33f, 0.70f)},
        {ImGuiCol_FrameBg, ImVec4(0.15f, 0.17f, 0.22f, 1.0f)},
        {ImGuiCol_FrameBgHovered, ImVec4(0.20f, 0.23f, 0.29f, 1.0f)},
        {ImGuiCol_FrameBgActive, ImVec4(0.24f, 0.27f, 0.34f, 1.0f)},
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

    struct Change
    {
        long long value;
        bool increased = false;
        double time = -CHANGE_SECONDS;
    };
    std::unordered_map<ImGuiID, Change> changes;

    struct Animation
    {
        float value;
        int frame; // the last one in which it was used
    };
    std::unordered_map<ImGuiID, Animation> animations;

    /* From 0 to 1 while the mouse is over the item, and back to 0 afterwards */
    float hover_amount(const ImGuiID item)
    {
        return Theme::Animate(item, ImGui::GetCurrentContext()->HoveredIdPreviousFrame == item ? 1.0f : 0.0f);
    }

    /* Each color changes into the next one, render has to use both. */
    template <size_t Count>
    bool render_fading(const char *label, const std::array<std::pair<ImGuiCol, ImGuiCol>, Count> &colors, const auto &render)
    {
        const auto amount = hover_amount(ImGui::GetID(label));
        for (const auto &[normal, hovered] : colors)
        {
            const auto color = Theme::Mix(ImGui::GetStyleColorVec4(normal), ImGui::GetStyleColorVec4(hovered), amount);
            ImGui::PushStyleColor(normal, color);
            ImGui::PushStyleColor(hovered, color);
        }
        const auto result = render();
        ImGui::PopStyleColor(static_cast<int>(Count) * 2);
        return result;
    }

    using ColorPair = std::pair<ImGuiCol, ImGuiCol>;
    constexpr std::array BUTTON_COLORS = {ColorPair{ImGuiCol_Button, ImGuiCol_ButtonHovered}};
    constexpr std::array FRAME_COLORS = {ColorPair{ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered}};
    constexpr std::array COMBO_COLORS = {ColorPair{ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered}, ColorPair{ImGuiCol_Button, ImGuiCol_ButtonHovered}};
    constexpr std::array HEADER_COLORS = {ColorPair{ImGuiCol_Header, ImGuiCol_HeaderHovered}};
    const auto DONE_COLOR = ImVec4(0.40f, 0.85f, 0.45f, 1.0f);

    void draw_ring(const Theme::Progress &progress, const ImVec2 &center, const float radius)
    {
        constexpr auto TOP = -std::numbers::pi_v<float> * 0.5f;
        constexpr auto SEGMENTS = 48;
        const auto thickness = Theme::Scaled(6.0f);
        const auto share = static_cast<float>(progress.done) / static_cast<float>(progress.count);
        const auto amount = Theme::Animate(ImGui::GetID(progress.name.c_str()), share);
        const auto color = ImGui::GetColorU32(progress.done >= progress.count ? DONE_COLOR : progress.color);

        auto *draw_list = ImGui::GetWindowDrawList();
        draw_list->AddCircle(center, radius, ImGui::GetColorU32(ImGuiCol_FrameBgActive, 0.7f), SEGMENTS, thickness);
        if (amount > 0.0f)
        {
            const auto end = TOP + std::numbers::pi_v<float> * 2.0f * amount;
            draw_list->PathArcTo(center, radius, TOP, end, SEGMENTS);
            draw_list->PathStroke(color, false, thickness);
            for (const auto angle : {TOP, end})
                draw_list->AddCircleFilled(ImVec2(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius), thickness * 0.5f, color, 12);
        }

        const auto text = std::format("{}/{}", progress.done, progress.count);
        const auto text_size = ImGui::CalcTextSize(text.c_str());
        draw_list->AddText(ImVec2(center.x - text_size.x * 0.5f, center.y - text_size.y * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
    }
}

std::vector<const char *> Theme::Names()
{
    std::vector<const char *> names;
    for (const auto &palette : PALETTES)
        names.push_back(palette.name);
    names.push_back(CLASS_THEME_NAME);
    names.push_back(NEXUS_STYLE_NAME);
    return names;
}

const ImVec4 &Theme::AccentColor()
{
    return accent_color;
}

ImVec4 Theme::RarityColor(const std::string_view rarity)
{
    static const std::unordered_map<std::string_view, ImVec4> COLORS = {
        {"Fine", ImVec4(0.38f, 0.64f, 0.85f, 1.0f)},
        {"Masterwork", ImVec4(0.10f, 0.72f, 0.20f, 1.0f)},
        {"Rare", ImVec4(0.99f, 0.82f, 0.04f, 1.0f)},
        {"Exotic", ImVec4(1.00f, 0.55f, 0.02f, 1.0f)},
        {"Ascended", ImVec4(0.98f, 0.24f, 0.55f, 1.0f)},
        {"Legendary", ImVec4(0.55f, 0.25f, 0.95f, 1.0f)},
    };
    const auto color = COLORS.find(rarity);
    return color != COLORS.end() ? color->second : ImVec4(0.50f, 0.54f, 0.60f, 1.0f);
}

ImVec4 Theme::Mix(const ImVec4 &from, const ImVec4 &to, const float amount)
{
    return ImLerp(from, to, amount);
}

float Theme::Animate(const ImGuiID key, const float target, const float start)
{
    constexpr auto SPEED = 14.0f; // nearly there after 0.2 seconds
    constexpr auto TOLERANCE = 0.002f;
    const auto frame = ImGui::GetFrameCount();
    auto &animation = animations.try_emplace(key, Animation{start, frame}).first->second;
    if (animation.frame < frame - 1)
        animation.value = start;
    if (animation.frame != frame)
        animation.value += (target - animation.value) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime * SPEED));
    if (std::abs(target - animation.value) < TOLERANCE)
        animation.value = target;
    animation.frame = frame;
    return animation.value;
}

bool Theme::Button(const char *label, const ImVec2 &size)
{
    return render_fading(label, BUTTON_COLORS, [&]
                         { return ImGui::Button(label, size); });
}

bool Theme::SmallButton(const char *label)
{
    return render_fading(label, BUTTON_COLORS, [&]
                         { return ImGui::SmallButton(label); });
}

bool Theme::Checkbox(const char *label, bool *value)
{
    return render_fading(label, FRAME_COLORS, [&]
                         { return ImGui::Checkbox(label, value); });
}

bool Theme::RadioButton(const char *label, const bool is_active)
{
    return render_fading(label, FRAME_COLORS, [&]
                         { return ImGui::RadioButton(label, is_active); });
}

bool Theme::Combo(const char *label, int *index, const char *items)
{
    return render_fading(label, COMBO_COLORS, [&]
                         { return ImGui::Combo(label, index, items); });
}

bool Theme::Combo(const char *label, int *index, const char *const items[], const int count)
{
    return render_fading(label, COMBO_COLORS, [&]
                         { return ImGui::Combo(label, index, items, count); });
}

bool Theme::BeginCombo(const char *label, const char *preview, const ImGuiComboFlags flags)
{
    return render_fading(label, COMBO_COLORS, [&]
                         { return ImGui::BeginCombo(label, preview, flags); });
}

bool Theme::CollapsingHeader(const char *label, const ImGuiTreeNodeFlags flags)
{
    return render_fading(label, HEADER_COLORS, [&]
                         { return ImGui::CollapsingHeader(label, flags); });
}

bool Theme::BeginTabItem(const char *label, const ImGuiTabItemFlags flags)
{
    const auto *tab_bar = ImGui::GetCurrentContext()->CurrentTabBar;
    const auto was_active = tab_bar->VisibleTabId == ImGui::GetID(label);
    const auto is_focused = (tab_bar->Flags & ImGuiTabBarFlags_IsFocused) != 0;
    const auto normal = was_active ? (is_focused ? ImGuiCol_TabActive : ImGuiCol_TabUnfocusedActive) : (is_focused ? ImGuiCol_Tab : ImGuiCol_TabUnfocused);
    const auto is_active = render_fading(label, std::array{ColorPair{normal, ImGuiCol_TabHovered}}, [&]
                                         { return ImGui::BeginTabItem(label, nullptr, flags); });
    if (!is_active)
        return false;

    const auto window_x = ImGui::GetWindowPos().x;
    const auto start = ImGui::GetItemRectMin().x - window_x;
    const auto end = ImGui::GetItemRectMax().x - window_x;
    const auto left = window_x + Animate(tab_bar->ID, start, start);
    const auto right = window_x + Animate(tab_bar->ID + 1, end, end);
    const auto bottom = ImGui::GetItemRectMax().y;
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(left, bottom - Scaled(2.5f)), ImVec2(right, bottom), ImGui::GetColorU32(accent_color), 1.0f);
    return true;
}

void Theme::ProgressRings(const std::vector<Progress> &rings)
{
    const auto radius = Scaled(30.0f);
    const auto ring_height = radius * 2.0f + Scaled(8.0f);
    auto cell_width = ring_height;
    for (const auto &ring : rings)
        cell_width = (std::max)(cell_width, ImGui::CalcTextSize(ring.name.c_str()).x);

    const auto spacing = Scaled(16.0f);
    const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    ImGui::PushID("ProgressRings");
    for (const auto &ring : rings)
    {
        if (&ring != &rings.front() && ImGui::GetItemRectMax().x + spacing + cell_width <= line_end)
            ImGui::SameLine(0.0f, spacing);
        const auto start = ImGui::GetCursorScreenPos();
        const auto text_offset = (cell_width - ImGui::CalcTextSize(ring.name.c_str()).x) * 0.5f;
        ImGui::Dummy(ImVec2(cell_width, ring_height + ImGui::GetTextLineHeight() + Scaled(4.0f)));
        draw_ring(ring, ImVec2(start.x + cell_width * 0.5f, start.y + ring_height * 0.5f), radius);
        ImGui::GetWindowDrawList()->AddText(ImVec2(start.x + text_offset, start.y + ring_height + Scaled(2.0f)), ImGui::GetColorU32(MUTED_TEXT_COLOR), ring.name.c_str());
    }
    ImGui::PopID();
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

    auto palette = PALETTES[0];
    if (const auto *profession = Professions::Current(); name == CLASS_THEME_NAME && profession != nullptr)
        palette = Palette{CLASS_THEME_NAME, profession->color};
    else if (const auto *entry = std::ranges::find(PALETTES, name, &Palette::name); entry != std::end(PALETTES))
        palette = *entry;
    accent_color = palette.accent;
    card_color = multiply(CARD_COLOR, palette.tint);

    const auto push_color = [this](const ImGuiCol index, const ImVec4 &color)
    {
        ImGui::PushStyleColor(index, color);
        ++color_count;
    };
    for (const auto &[index, color] : OTHER_COLORS)
        push_color(index, color);
    for (const auto &[index, color] : BACKGROUND_COLORS)
        push_color(index, multiply(color, palette.tint));
    for (const auto &[index, color] : SURFACE_COLORS)
        push_color(index, multiply(color, palette.tint));
    for (const auto &[index, brightness] : ACCENT_COLORS)
        push_color(index, multiply(palette.accent, ImVec4(brightness, brightness, brightness, 1.0f)));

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

void Theme::BeginCard(const char *title, const ImVec2 &size, const ImGuiWindowFlags flags)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, card_color);
    ImGui::BeginChild(title, size, true, flags);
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

void Theme::MeasureCardContent(const float content_start, float &content_height)
{
    if (!ImGui::GetCurrentWindow()->SkipItems)
        content_height = ImGui::GetCursorPosY() - content_start;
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

void Theme::DrawCoin(const ImVec2 &center, const float radius, const ImVec4 &color)
{
    const auto shade = [&color](const float brightness)
    { return ImGui::GetColorU32(multiply(color, ImVec4(brightness, brightness, brightness, 1.0f))); };
    auto *draw_list = ImGui::GetWindowDrawList();
    draw_list->AddCircleFilled(center, radius, shade(0.55f), 16);
    draw_list->AddCircleFilled(center, radius * 0.78f, shade(0.95f), 16);
    draw_list->AddCircleFilled(ImVec2(center.x - radius * 0.22f, center.y - radius * 0.25f), radius * 0.28f, IM_COL32(255, 255, 255, 110), 8);
}

void Theme::Coin(const ImVec4 &color)
{
    const auto start = ImGui::GetItemRectMin();
    const auto end = ImGui::GetItemRectMax();
    const auto radius = ImGui::GetFontSize() * 0.33f;
    const auto gap = ImGui::GetFontSize() * 0.15f;
    DrawCoin(ImVec2(end.x + gap + radius, (start.y + end.y) * 0.5f + radius * 0.1f), radius, color);
    ImGui::SameLine(0.0f, gap);
    ImGui::Dummy(ImVec2(radius * 2.0f, 1.0f));
}

void Theme::CoinText(const long long copper, const CoinStyle &style)
{
    const auto amount = std::llabs(copper);
    const std::string sign = copper < 0 ? "-" : (style.with_sign ? "+" : "");
    auto is_first = true;
    const auto render_unit = [&](const long long number, const ImVec4 &coin_color)
    {
        if (!is_first)
            ImGui::SameLine(0.0f, ImGui::GetFontSize() * 0.3f);
        ImGui::TextColored(style.color.value_or(coin_color), "%s%lld", is_first ? sign.c_str() : "", number);
        Coin(coin_color);
        is_first = false;
    };

    ImGui::BeginGroup();
    if (amount >= 10000 || !style.show_silver)
        render_unit(amount / 10000, GOLD_COLOR);
    if (style.show_silver && (amount >= 100 || !style.show_copper))
        render_unit(amount % 10000 / 100, SILVER_COLOR);
    if (style.show_copper)
        render_unit(amount % 100, COPPER_COLOR);
    ImGui::EndGroup();
}

std::optional<ImU32> Theme::ChangeColor(const ImGuiID key, const long long value)
{
    const auto now = ImGui::GetTime();
    auto &change = changes.try_emplace(key, Change{value}).first->second;
    if (change.value != value)
        change = Change{value, value > change.value, now};

    const auto rest = 1.0f - static_cast<float>((now - change.time) / CHANGE_SECONDS);
    if (rest <= 0.0f)
        return std::nullopt;
    return ImGui::GetColorU32(change.increased ? ImVec4(0.25f, 0.85f, 0.35f, 0.45f * rest) : ImVec4(0.95f, 0.25f, 0.22f, 0.45f * rest));
}
