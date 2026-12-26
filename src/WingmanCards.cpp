#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <functional>
#include <ranges>
#include <string>
#include <utility>

#include "imgui.h"

#include "BossPictures.h"
#include "Icons.h"
#include "Professions.h"
#include "RaiderCard.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "WingmanCards.h"
#include "WingmanContent.h"

namespace
{
    struct Card
    {
        WingmanContent::Content type;
        RaiderCard::Design design;
        const char *title;
        bool is_drawn = false;
        RaiderCard::Content content = {};
        std::string texture = {};
        std::string error = {};
    };
    auto cards = std::array{Card{WingmanContent::RAIDS, RaiderCard::Design::Raid, "RAIDS"},
                            Card{WingmanContent::STRIKES, RaiderCard::Design::Strike, "STRIKES"},
                            Card{WingmanContent::FRACTALS, RaiderCard::Design::Fractal, "FRACTALS"}};
    constexpr auto CARD_COUNT = static_cast<int>(std::tuple_size_v<decltype(cards)>);

    std::string shown_account;
    std::string message; // after copying a card

    /* Both can be below 0 or above the last card, as the first card follows the last one. */
    int target = 0;
    int first_card = 0; // of a new player
    auto position = 0.0f;

    int index_of(const int page)
    {
        return (page % CARD_COUNT + CARD_COUNT) % CARD_COUNT;
    }

    void go_to(const int page)
    {
        target = page;
        message.clear();
    }

    /* The short way, also from the last card to the first one */
    void slide_to(const int index)
    {
        const auto distance = index_of(index - target);
        go_to(target + (distance > CARD_COUNT / 2 ? distance - CARD_COUNT : distance));
    }

    std::string place_of(const std::string_view type)
    {
        const auto &by_type = Wingman::CurrentPatch().by_type;
        const auto players = by_type.find(std::string{type});
        if (players == by_type.end())
            return {};
        const auto player = std::ranges::find(players->second, Settings::WingmanPlayer, &Wingman::RankedPlayer::account);
        return player != players->second.end() ? std::format("#{} IN THE TOP 100", player - players->second.begin() + 1) : std::string{};
    }

    using Record = std::pair<const Wingman::BossKey, Wingman::BossRecord>;

    /* Returns nullptr if there is no record with this value. */
    const Record *best_record(const Wingman::PlayerRecords &records, const Wingman::Bosses &bosses, const WingmanContent::Content &type,
                              int Wingman::BossRecord::*value, const bool lowest)
    {
        const Record *best = nullptr;
        for (const auto &entry : records.by_boss)
        {
            const auto number = entry.second.*value;
            if (number <= 0 || !WingmanContent::Contains(type, bosses, entry.first.id))
                continue;
            if (best == nullptr || (lowest ? number < best->second.*value : number > best->second.*value))
                best = &entry;
        }
        return best;
    }

    bool load_boss_icon(const Wingman::Bosses &bosses, const int boss_id, std::filesystem::path &icon)
    {
        const auto boss = bosses.by_id.find(boss_id);
        return boss == bosses.by_id.end() || Icons::Load(std::format("wingman_{}", boss_id), boss->second.icon_url, icon);
    }

    /* Returns false as long as something is loading. Without a spec, the player has no kills there. */
    bool collect(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Card &card, RaiderCard::Content &content)
    {
        const auto &ranks = Wingman::RanksOf(Settings::WingmanPlayer);
        const auto &records = Wingman::RecordsOf(Settings::WingmanPlayer, true);
        if (bosses.is_loading || ranks.is_loading || records.is_loading || Wingman::CurrentPatch().is_loading)
            return false;

        const auto kills = WingmanContent::KillsByBoss(player, bosses, card.type);
        if (kills.empty())
            return true;

        content.design = card.design;
        content.title = card.title;
        content.color = card.type.color;
        content.account = Settings::WingmanPlayer;
        content.place = place_of(card.type.type);
        const auto type_ranks = WingmanContent::RanksIn(ranks, bosses, card.type);
        content.rank = RaiderCard::Rank{"RANK", type_ranks.overall, WingmanContent::RankColor(type_ranks.overall)};
        for (const auto &[category, rank] : type_ranks.by_category)
            content.category_ranks.push_back(RaiderCard::Rank{category, rank, WingmanContent::RankColor(rank)});
        for (const auto &progress : WingmanContent::ProgressOf(player, bosses, card.type))
            content.groups.push_back(RaiderCard::Group{progress.group.tag.empty() ? "Other" : progress.group.tag, WingmanContent::WithSeparators(progress.kills),
                                                       progress.group.color, progress.killed_bosses, progress.bosses});

        const auto specs = WingmanContent::SpecsOf(player, bosses, card.type);
        const auto &main_spec = *specs.front().spec;
        const auto total = WingmanContent::TotalOf(specs);
        content.spec = main_spec.name;
        content.spec_details = std::format("{:.0f}% of {} kills", 100.0f * static_cast<float>(specs.front().kills) / static_cast<float>(total), WingmanContent::WithSeparators(total));
        auto is_complete = Professions::LoadPicture(main_spec, content.spec_icon);

        const auto &[boss_id, count] = *std::ranges::max_element(kills, {}, [](const auto &entry)
                                                                 { return entry.second; });
        const auto boss_specs = Wingman::SpecsAt(player, {boss_id});
        auto signature = RaiderCard::Row{"SIGNATURE BOSS", WingmanContent::NameOf(bosses, boss_id), std::format("kills, mostly as {}", boss_specs.front().spec->name), WingmanContent::WithSeparators(count), {}};
        is_complete = load_boss_icon(bosses, boss_id, signature.icon) && is_complete;
        content.rows.push_back(std::move(signature));
        auto boss = BossPictures::Boss{WingmanContent::ArtOf(boss_id)};
        is_complete = BossPictures::LoadArt(boss) && is_complete;
        content.art = boss.art;

        if (const auto *best = best_record(records, bosses, card.type, &Wingman::BossRecord::dps, false); best != nullptr && best->second.spec != nullptr)
        {
            const auto &[key, record] = *best;
            auto row = RaiderCard::Row{"BEST DPS", WingmanContent::NameOf(bosses, key.id) + WingmanContent::ModeSuffix(key.mode), std::format("as {}", record.spec->name), WingmanContent::WithSeparators(record.dps), {}};
            is_complete = Professions::LoadPicture(*record.spec, row.icon) && is_complete;
            content.rows.push_back(std::move(row));
        }
        /* there is space for it without the ranks */
        if (const auto *fastest = best_record(records, bosses, card.type, &Wingman::BossRecord::duration_ms, true); fastest != nullptr && content.category_ranks.empty())
        {
            const auto &[key, record] = *fastest;
            const auto seconds = record.duration_ms / 1000;
            auto row = RaiderCard::Row{"FASTEST KILL", WingmanContent::NameOf(bosses, key.id) + WingmanContent::ModeSuffix(key.mode), "in minutes", std::format("{}:{:02}", seconds / 60, seconds % 60), {}};
            is_complete = load_boss_icon(bosses, key.id, row.icon) && is_complete;
            content.rows.push_back(std::move(row));
        }
        return is_complete;
    }

    /* Returns false as long as something is loading. */
    bool draw(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, Card &card)
    {
        RaiderCard::Content content;
        if (!collect(player, bosses, card, content))
            return false;
        card.is_drawn = true;
        if (content.spec.empty())
            card.error = std::format("No {} kills on Wingman", card.type.type);
        else if (auto png = RaiderCard::Draw(content); png.empty())
            card.error = "The card could not be drawn.";
        else
        {
            card.texture = std::format("GW2HB_CARD_{:x}", std::hash<std::string>{}(png));
            Globals::APIDefs->Textures_LoadFromMemory(card.texture.c_str(), png.data(), png.size(), nullptr);
        }
        card.content = std::move(content);
        return true;
    }

    /* Only one per frame, as it takes some milliseconds. The visible card is the first one. */
    void draw_next(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
    {
        for (auto offset = 0; offset < CARD_COUNT; ++offset)
        {
            auto &card = cards[index_of(target + offset)];
            if (!card.is_drawn && draw(player, bosses, card))
                return;
        }
    }

    ImU32 with_alpha(const ImVec4 &color, const float alpha)
    {
        return ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, color.w * alpha));
    }

    void render_picture(const Card &card, const ImVec2 &start, const ImVec2 &end, const float alpha)
    {
        auto *draw_list = ImGui::GetWindowDrawList();
        const auto *texture = card.texture.empty() ? nullptr : Globals::APIDefs->Textures_Get(card.texture.c_str());
        if (texture != nullptr && texture->Resource != nullptr)
        {
            draw_list->AddImage(texture->Resource, start, end, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), with_alpha(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), alpha));
            return;
        }

        const auto rounding = (end.x - start.x) * 0.05f;
        draw_list->AddRectFilled(start, end, with_alpha(card.type.color, 0.10f * alpha), rounding);
        draw_list->AddRect(start, end, with_alpha(card.type.color, 0.7f * alpha), rounding, ImDrawCornerFlags_All, Theme::Scaled(2.0f));
        const auto center = ImVec2((start.x + end.x) * 0.5f, (start.y + end.y) * 0.5f);
        const auto line_height = ImGui::GetTextLineHeightWithSpacing();
        const auto &text = card.error.empty() ? std::string{"Drawing the card..."} : card.error;
        draw_list->AddText(ImVec2(center.x - ImGui::CalcTextSize(card.type.label).x * 0.5f, center.y - line_height), with_alpha(card.type.color, alpha), card.type.label);
        draw_list->AddText(ImVec2(center.x - ImGui::CalcTextSize(text.c_str()).x * 0.5f, center.y), with_alpha(Theme::MUTED_TEXT_COLOR, alpha), text.c_str());
    }

    /* The mouse can drag the cards, a click shows the next one. */
    void render_carousel(const float available_width)
    {
        constexpr auto SPEED = 11.0f;          // nearly there after 0.3 seconds
        constexpr auto SWIPE_DISTANCE = 0.12f; // of a card
        const auto width = (std::min)(available_width, Theme::Scaled(330.0f));
        const auto height = std::floor(width * static_cast<float>(RaiderCard::HEIGHT) / static_cast<float>(RaiderCard::WIDTH));
        const auto step = width + Theme::Scaled(14.0f);

        const auto start = ImGui::GetCursorScreenPos();
        const auto is_clicked = ImGui::InvisibleButton("##Cards", ImVec2(available_width, height));
        const auto dragged = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x / step;
        const auto is_dragging = ImGui::IsItemActive() && dragged != 0.0f;
        if (ImGui::IsItemDeactivated() && dragged != 0.0f)
        {
            position -= dragged;
            if (std::abs(dragged) > SWIPE_DISTANCE)
                go_to(target + (dragged < 0.0f ? 1 : -1));
        }
        else if (is_clicked)
            go_to(target + 1);
        if (ImGui::IsItemHovered() || is_dragging)
            ImGui::SetMouseCursor(is_dragging ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_Hand);

        const auto goal = static_cast<float>(target);
        if (!is_dragging)
        {
            position += (goal - position) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime * SPEED));
            if (std::abs(goal - position) < 0.001f)
                position = goal;
        }
        const auto shown_position = is_dragging ? position - dragged : position;

        ImGui::PushClipRect(start, ImVec2(start.x + available_width, start.y + height), true);
        const auto first_x = start.x + (available_width - width) * 0.5f;
        const auto first_page = static_cast<int>(std::floor(shown_position)) - 1;
        for (auto page = first_page; page <= first_page + 3; ++page)
        {
            const auto offset = static_cast<float>(page) - shown_position;
            const auto distance = (std::min)(std::abs(offset), 1.0f);
            const auto inset = ImVec2(width * 0.05f * distance, height * 0.05f * distance);
            const auto x = std::round(first_x + offset * step);
            if (x + width < start.x || x > start.x + available_width)
                continue;
            render_picture(cards[index_of(page)], ImVec2(x + inset.x, start.y + inset.y), ImVec2(x + width - inset.x, start.y + height - inset.y), 1.0f - 0.65f * distance);
        }
        ImGui::PopClipRect();
    }

    /* Arrows and a dot for each card, the one of the visible card is wide. */
    void render_navigation(const float available_width)
    {
        const auto size = ImGui::GetFrameHeight();
        const auto dot = Theme::Scaled(10.0f);
        const auto wide_dot = Theme::Scaled(28.0f);
        const auto spacing = Theme::Scaled(8.0f);
        const auto width = size * 2.0f + dot * static_cast<float>(CARD_COUNT - 1) + wide_dot + spacing * static_cast<float>(CARD_COUNT + 1);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (std::max)((available_width - width) * 0.5f, 0.0f));
        if (ImGui::ArrowButton("##Previous", ImGuiDir_Left))
            go_to(target - 1);
        for (auto index = 0; index < CARD_COUNT; ++index)
        {
            ImGui::SameLine(0.0f, spacing);
            ImGui::PushID(index);
            const auto &type = cards[index].type;
            const auto is_shown = index == index_of(target);
            const auto active = Theme::Animate(ImGui::GetID("Dot"), is_shown ? 1.0f : 0.0f, is_shown ? 1.0f : 0.0f);
            const auto dot_width = dot + (wide_dot - dot) * active;
            const auto start = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##Dot", ImVec2(dot_width, size)))
                slide_to(index);
            const auto is_hovered = ImGui::IsItemHovered();
            if (is_hovered)
                ImGui::SetTooltip("%s", type.label);
            const auto top = start.y + (size - dot) * 0.5f;
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(start.x, top), ImVec2(start.x + dot_width, top + dot), with_alpha(type.color, is_hovered ? 1.0f : 0.4f + 0.6f * active), dot * 0.5f);
            ImGui::PopID();
        }
        ImGui::SameLine(0.0f, spacing);
        if (ImGui::ArrowButton("##Next", ImGuiDir_Right))
            go_to(target + 1);
    }
}

void WingmanCards::Render(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
{
    if (shown_account != Settings::WingmanPlayer)
    {
        Forget();
        shown_account = Settings::WingmanPlayer;
        target = first_card;
        position = static_cast<float>(first_card);
    }
    draw_next(player, bosses);

    /* without the scrollbar, as it would come and go with the height of the picture */
    const auto available_width = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x * 2.0f;
    render_carousel(available_width);
    render_navigation(available_width);

    const auto &card = cards[index_of(target)];
    if (card.texture.empty())
    {
        ImGui::TextDisabled("Drag the card or use the arrows.");
        return;
    }
    if (Theme::Button("Copy Picture"))
        message = RaiderCard::Copy(card.content) ? "Copied! Paste it with Ctrl+V." : "The clipboard is not available.";
    ImGui::SameLine();
    ImGui::TextDisabled("%s", message.empty() ? "For Discord" : message.c_str());
}

void WingmanCards::Show(const std::string_view type)
{
    const auto card = std::ranges::find(cards, type, [](const Card &entry)
                                        { return entry.type.type; });
    first_card = card != cards.end() ? static_cast<int>(card - cards.begin()) : 0;
    slide_to(first_card);
}

void WingmanCards::Forget()
{
    for (auto &card : cards)
        card = Card{card.type, card.design, card.title};
    message.clear();
}
