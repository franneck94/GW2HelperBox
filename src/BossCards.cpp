#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <format>
#include <ranges>
#include <string>
#include <vector>

#include "imgui.h"

#include "BossCards.h"
#include "BossPictures.h"
#include "httpclient/httpclient.h"
#include "Theme.h"

namespace
{
    const auto DONE_COLOR = ImVec4(0.40f, 0.85f, 0.45f, 1.0f);
    const auto CHECK_MARK_COLOR = ImVec4(0.24f, 0.56f, 0.29f, 1.0f);

    ImVec2 card_size()
    {
        const auto width = Theme::Scaled(104.0f);
        return ImVec2(width, width * static_cast<float>(BossPictures::CARD_HEIGHT) / static_cast<float>(BossPictures::CARD_WIDTH));
    }

    float card_spacing()
    {
        return Theme::Scaled(8.0f);
    }

    void draw_text(ImDrawList *draw_list, const float size, const ImVec2 &position, const ImVec4 &color, const std::string &text)
    {
        draw_list->AddText(ImGui::GetFont(), size, ImVec2(position.x + 1.0f, position.y + 1.0f), IM_COL32(0, 0, 0, 200), text.c_str());
        draw_list->AddText(ImGui::GetFont(), size, position, ImGui::GetColorU32(color), text.c_str());
    }

    /* The last line ends at the bottom. */
    void draw_name(ImDrawList *draw_list, const std::string &name, const float center, const float bottom, const float max_width)
    {
        const auto *font = ImGui::GetFont();
        const auto size = ImGui::GetFontSize() * 0.95f;
        std::vector<std::string> lines;
        const auto *text = name.c_str();
        const auto *end = text + name.size();
        while (text < end)
        {
            const auto *line_end = (std::max)(font->CalcWordWrapPositionA(size / font->FontSize, text, end, max_width), text + 1);
            lines.emplace_back(text, line_end);
            text = line_end;
            while (text < end && *text == ' ')
                ++text;
        }

        auto y = bottom - size * static_cast<float>(lines.size());
        for (const auto &line : lines)
        {
            const auto width = font->CalcTextSizeA(size, max_width * 2.0f, 0.0f, line.c_str()).x;
            draw_text(draw_list, size, ImVec2(center - width * 0.5f, y), ImGui::GetStyleColorVec4(ImGuiCol_Text), line);
            y += size;
        }
    }

    void draw_label(ImDrawList *draw_list, const std::string &label, const ImVec4 &color, const ImVec2 &position)
    {
        const auto size = ImGui::GetFontSize() * 0.8f;
        const auto padding = ImVec2(Theme::Scaled(5.0f), Theme::Scaled(1.5f));
        const auto width = ImGui::GetFont()->CalcTextSizeA(size, 1000.0f, 0.0f, label.c_str()).x;
        const auto end = ImVec2(position.x + width + padding.x * 2.0f, position.y + size + padding.y * 2.0f);
        draw_list->AddRectFilled(position, end, ImGui::GetColorU32(ImVec4(color.x * 0.2f, color.y * 0.2f, color.z * 0.2f, 0.92f)), Theme::Scaled(4.0f));
        draw_list->AddRect(position, end, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.6f)), Theme::Scaled(4.0f));
        draw_text(draw_list, size, ImVec2(position.x + padding.x, position.y + padding.y), color, label);
    }

    void draw_check_mark(ImDrawList *draw_list, const ImVec2 &center, const float radius)
    {
        draw_list->AddCircleFilled(center, radius, ImGui::GetColorU32(CHECK_MARK_COLOR), 24);
        const ImVec2 points[] = {ImVec2(center.x - radius * 0.45f, center.y + radius * 0.02f), ImVec2(center.x - radius * 0.1f, center.y + radius * 0.38f),
                                 ImVec2(center.x + radius * 0.48f, center.y - radius * 0.34f)};
        draw_list->AddPolyline(points, 3, IM_COL32_WHITE, false, radius * 0.25f);
    }

    /* "Go" opens the page with that name, or the search results if there is none. */
    void open_wiki(const std::string &name)
    {
        const auto url = "https://wiki.guildwars2.com/index.php?title=Special:Search&go=Go&search=" + HTTPClient::EncodeUrl(name);
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void draw_card(const BossCards::Card &card, const ImVec2 &start)
    {
        const auto size = card_size();
        const auto end = ImVec2(start.x + size.x, start.y + size.y);
        if (!ImGui::IsRectVisible(start, end))
            return;

        auto *draw_list = ImGui::GetWindowDrawList();
        const auto rounding = Theme::Scaled(8.0f);
        const auto center = start.x + size.x * 0.5f;
        ImGui::SetCursorScreenPos(start);
        if (ImGui::InvisibleButton(card.name.c_str(), size))
            open_wiki(card.name);
        const auto is_hovered = ImGui::IsItemHovered();
        if (is_hovered)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("Open the wiki page");
        }
        const auto hover = Theme::Animate(ImGui::GetID(card.name.c_str()), is_hovered ? 1.0f : 0.0f);
        const auto zoom = hover * 0.04f;
        if (const auto *texture = BossPictures::CardTexture(card.name); texture != nullptr && texture->Resource != nullptr)
            draw_list->AddImageRounded(texture->Resource, start, end, ImVec2(zoom, zoom), ImVec2(1.0f - zoom, 1.0f - zoom), IM_COL32_WHITE, rounding);
        else
        {
            const auto letter = card.name.substr(0, 1);
            const auto letter_size = size.x * 0.5f;
            const auto width = ImGui::GetFont()->CalcTextSizeA(letter_size, size.x, 0.0f, letter.c_str()).x;
            draw_list->AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_FrameBg), rounding);
            draw_text(draw_list, letter_size, ImVec2(center - width * 0.5f, start.y + size.y * 0.2f), Theme::MUTED_TEXT_COLOR, letter);
        }

        const auto border_color = Theme::Mix(card.is_done ? DONE_COLOR : card.color, Theme::AccentColor(), hover);
        draw_list->AddRect(start, end, ImGui::GetColorU32(border_color), rounding, ImDrawCornerFlags_All, Theme::Scaled(1.5f + hover));
        const auto margin = Theme::Scaled(6.0f);
        if (!card.label.empty())
            draw_label(draw_list, card.label, card.color, ImVec2(start.x + margin, start.y + margin));
        if (card.is_done)
        {
            const auto radius = Theme::Scaled(9.0f);
            draw_check_mark(draw_list, ImVec2(end.x - margin - radius, start.y + margin + radius), radius);
        }
        draw_name(draw_list, card.name, center, end.y - margin, size.x - margin * 1.5f);
    }

    struct Grid
    {
        size_t columns;
        ImVec2 size;
    };

    /* As many cards next to each other as fit into the width. */
    Grid make_grid(const size_t count, const float width)
    {
        const auto step = ImVec2(card_size().x + card_spacing(), card_size().y + card_spacing());
        const auto columns = std::clamp(static_cast<size_t>((std::max)(width + card_spacing(), 0.0f) / step.x), size_t{1}, (std::max)(count, size_t{1}));
        const auto rows = (count + columns - 1) / columns;
        return Grid{columns, ImVec2(static_cast<float>(columns) * step.x - card_spacing(), static_cast<float>(rows) * step.y - card_spacing())};
    }

    void draw_cards(const std::vector<BossCards::Card> &cards, const size_t columns, const ImVec2 &start)
    {
        for (auto index = size_t{0}; index < cards.size(); ++index)
        {
            const auto column = static_cast<float>(index % columns);
            const auto row = static_cast<float>(index / columns);
            draw_card(cards[index], ImVec2(start.x + column * (card_size().x + card_spacing()), start.y + row * (card_size().y + card_spacing())));
        }
    }

    /* Continues the line if there is enough space for the group. */
    void render_group(const BossCards::Group &group, const bool is_first, const float line_start, const float line_end)
    {
        const auto &[name, color, cards] = group;
        const auto padding = Theme::Scaled(10.0f);
        const auto title_height = ImGui::GetFontSize() + Theme::Scaled(10.0f);
        const auto done = std::ranges::count(cards, true, &BossCards::Card::is_done);
        const auto count_text = std::format("{}/{}", done, cards.size());
        const auto count_width = ImGui::CalcTextSize(count_text.c_str()).x;
        const auto title_width = ImGui::CalcTextSize(name.c_str()).x + padding + count_width;
        const auto grid = make_grid(cards.size(), line_end - line_start - padding * 2.0f);
        const auto size = ImVec2((std::max)(grid.size.x, title_width) + padding * 2.0f, title_height + grid.size.y + padding * 2.0f);

        if (!is_first && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + size.x <= line_end)
            ImGui::SameLine();
        const auto start = ImGui::GetCursorScreenPos();
        /* the cards are placed freely, but the layout only sees one item with the size of the frame */
        ImGui::BeginGroup();
        ImGui::Dummy(size);
        if (!ImGui::IsItemVisible())
        {
            ImGui::EndGroup();
            return;
        }

        auto *draw_list = ImGui::GetWindowDrawList();
        const auto with_alpha = [&color](const float alpha)
        { return ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, alpha)); };
        const auto end = ImVec2(start.x + size.x, start.y + size.y);
        const auto title_end = ImVec2(end.x, start.y + title_height);
        const auto rounding = Theme::Scaled(8.0f);
        draw_list->AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_FrameBg, 0.45f), rounding);
        draw_list->AddRectFilled(start, title_end, with_alpha(0.18f), rounding, ImDrawCornerFlags_Top);
        draw_list->AddLine(ImVec2(start.x, title_end.y), title_end, with_alpha(0.45f));
        draw_list->AddRect(start, end, with_alpha(0.45f), rounding);

        const auto text_y = start.y + (title_height - ImGui::GetFontSize()) * 0.5f;
        const auto is_complete = done == static_cast<std::ptrdiff_t>(cards.size());
        draw_text(draw_list, ImGui::GetFontSize(), ImVec2(start.x + padding, text_y), color, name);
        draw_text(draw_list, ImGui::GetFontSize(), ImVec2(end.x - padding - count_width, text_y), is_complete ? DONE_COLOR : ImGui::GetStyleColorVec4(ImGuiCol_Text), count_text);
        ImGui::PushID(name.c_str());
        draw_cards(cards, grid.columns, ImVec2(start.x + padding, title_end.y + padding));
        ImGui::PopID();
        ImGui::EndGroup();
    }
}

void BossCards::Render(const std::vector<Card> &cards)
{
    const auto start = ImGui::GetCursorScreenPos();
    const auto grid = make_grid(cards.size(), ImGui::GetContentRegionAvail().x);
    ImGui::BeginGroup();
    ImGui::Dummy(grid.size);
    draw_cards(cards, grid.columns, start);
    ImGui::EndGroup();
}

void BossCards::Render(const std::vector<Group> &groups)
{
    const auto line_start = ImGui::GetCursorScreenPos().x;
    const auto line_end = line_start + ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(Theme::Scaled(12.0f), Theme::Scaled(12.0f)));
    for (const auto &group : groups)
        render_group(group, &group == &groups.front(), line_start, line_end);
    ImGui::PopStyleVar();
}
