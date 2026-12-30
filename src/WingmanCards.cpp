#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>
#include <functional>
#include <map>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"

#include "BossCutouts.h"
#include "BossPictures.h"
#include "CardPictures.h"
#include "Picture.h"
#include "Professions.h"
#include "RaiderCard.h"
#include "Settings.h"
#include "Shared.h"
#include "SkinPictures.h"
#include "Theme.h"
#include "WingmanCards.h"
#include "WingmanContent.h"
#include "WingmanDeck.h"

namespace
{
    struct Card
    {
        WingmanContent::Content type;
        bool is_drawn = false;
        RaiderCard::Content content = {};
        std::string texture = {};
        std::string large_texture = {}; // only drawn when the card is opened
        std::string error = {};
    };
    auto cards = std::array{Card{WingmanContent::RAIDS}, Card{WingmanContent::STRIKES}, Card{WingmanContent::FRACTALS}};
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

    /* Returns false as long as something is loading. */
    bool draw(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, Card &card)
    {
        RaiderCard::Content content;
        if (!WingmanCards::Collect(Settings::WingmanPlayer, player, bosses, card.type, content))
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

    /* Empty if the player did not choose one, or if it has no prepared picture anymore */
    std::string chosen_boss(const std::string &account, const WingmanContent::Content &type)
    {
        const auto chosen = Settings::WingmanCardBosses.find(account);
        if (chosen == Settings::WingmanCardBosses.end())
            return {};
        const auto boss = chosen->second.find(std::string{type.type});
        return boss != chosen->second.end() && !CardPictures::Find(boss->second).empty() ? boss->second : std::string{};
    }

    /* The account name without the number, in small letters */
    std::string name_of(const std::string &account)
    {
        auto name = account.substr(0, account.rfind('.'));
        std::ranges::transform(name, name.begin(), [](const unsigned char letter)
                               { return static_cast<char>(std::tolower(letter)); });
        return name;
    }

    /* Empty for the most kills. Some players have a boss of their own as default on their raid card. */
    std::string default_boss(const std::string &account, const WingmanContent::Content &type)
    {
        if (type.type != WingmanContent::RAIDS.type)
            return {};
        const auto name = name_of(account);
        return name == "akarossa" || name == "franneck" ? "Greer" : "";
    }

    /* The boss that the player chose, or the default of the player. Empty for the most kills. */
    std::string fixed_boss(const std::string &account, const WingmanContent::Content &type)
    {
        auto chosen = chosen_boss(account, type);
        return chosen.empty() ? default_boss(account, type) : chosen;
    }

    /* Of wing 4, which are not picked for their kills in the Top 100 export */
    constexpr auto WING_4_BOSSES = std::array{17194, 17172, 17188, 17154};

    /* The boss with the most kills that is not taken yet, or with the most kills if all are taken */
    std::string most_killed_boss(const std::map<int, int> &kills, const std::set<std::string> &taken)
    {
        std::vector<std::pair<int, int>> bosses(kills.begin(), kills.end());
        std::ranges::stable_sort(bosses, std::greater{}, &std::pair<int, int>::second);
        for (const auto &[boss_id, count] : bosses)
        {
            const auto name = WingmanContent::ArtOf(boss_id);
            if (!name.empty() && !taken.contains(name))
                return name;
        }
        return bosses.empty() ? std::string{} : WingmanContent::ArtOf(bosses.front().first);
    }

    /* Returns false as long as the picture of the boss is loading. */
    bool set_boss(const std::string &name, RaiderCard::Content &content)
    {
        auto boss = BossPictures::Boss{name};
        content.cutout = BossCutouts::Find(boss.name);
        content.picture = CardPictures::Find(boss.name);
        auto is_loaded = true;
        if (content.picture.empty() && (content.cutout == nullptr || content.cutout->art.empty()))
            is_loaded = BossPictures::LoadArt(boss);
        content.art = boss.art;
        content.boss = name;
        return is_loaded;
    }

    /* Fills the cards of a squad, with a different boss for each player as far as possible. Returns how many players are
       loaded, the cards are only complete if these are all of them. A player without kills or ranks gets an empty card. */
    size_t collect_squad(const std::vector<std::string> &accounts, const Wingman::Bosses &bosses, const WingmanContent::Content &type, std::vector<RaiderCard::Content> &members)
    {
        auto loaded = size_t{0};
        for (const auto &account : accounts) // all of them, so that they load at the same time
        {
            const auto &player = Wingman::KillsOf(account);
            const auto &ranks = Wingman::RanksOf(account);
            if (!bosses.is_loading && !player.is_loading && !ranks.is_loading && !Wingman::CurrentPatch().is_loading)
                ++loaded;
        }
        if (loaded != accounts.size())
            return loaded;

        /* the chosen ones are taken first, whatever place their players have */
        std::set<std::string> taken;
        for (const auto &account : accounts)
            taken.insert(fixed_boss(account, type));

        auto are_pictures_loaded = true;
        for (const auto &account : accounts)
        {
            RaiderCard::Content content;
            content.color = type.color;
            content.account = account;
            content.place = Wingman::PlaceOf(Wingman::CurrentPatch(), type.type, account);
            const auto rank = WingmanContent::RanksIn(Wingman::RanksOf(account), bosses, type).overall;
            content.rank = RaiderCard::Rank{"RANK", rank, WingmanContent::RankColor(rank)};

            auto boss = fixed_boss(account, type);
            if (boss.empty())
            {
                boss = most_killed_boss(WingmanContent::KillsByBoss(Wingman::KillsOf(account), bosses, type), taken);
                taken.insert(boss);
            }
            if (!boss.empty())
                are_pictures_loaded = set_boss(boss, content) && are_pictures_loaded;
            members.push_back(std::move(content));
        }
        return are_pictures_loaded ? loaded : loaded - 1;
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

    constexpr auto LARGE_CARD = "##LargeCard";

    /* In the full size of the picture that gets copied, three quarters as high as the screen allows. A click or Escape closes it. */
    void render_large_card(const Card &card)
    {
        const auto &display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        constexpr auto FLAGS = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::BeginPopupModal(LARGE_CARD, nullptr, FLAGS))
        {
            const auto full_height = static_cast<float>(RaiderCard::HEIGHT * Picture::COPY_SCALE);
            const auto height = std::floor((std::min)(display.y * 0.92f, full_height) * 0.75f);
            const auto size = ImVec2(std::floor(height * static_cast<float>(RaiderCard::WIDTH) / static_cast<float>(RaiderCard::HEIGHT)), height);
            const auto *texture = card.large_texture.empty() ? nullptr : Globals::APIDefs->Textures_Get(card.large_texture.c_str());
            if (texture != nullptr && texture->Resource != nullptr)
                ImGui::Image(texture->Resource, size);
            else
                ImGui::Dummy(size);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape)) || card.large_texture.empty())
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }

    void open_large_card(Card &card)
    {
        if (card.texture.empty())
            return;
        if (card.large_texture.empty())
        {
            auto png = RaiderCard::Draw(card.content, Picture::COPY_SCALE);
            if (png.empty())
                return;
            card.large_texture = std::format("GW2HB_CARD_LARGE_{:x}", std::hash<std::string>{}(png));
            Globals::APIDefs->Textures_LoadFromMemory(card.large_texture.c_str(), png.data(), png.size(), nullptr);
        }
        ImGui::OpenPopup(LARGE_CARD);
    }

    /* The mouse can drag the cards. A click opens the card in the middle, or shows the one next to it. */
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
        {
            const auto from_center = ImGui::GetIO().MousePos.x - (start.x + available_width * 0.5f);
            if (std::abs(from_center) <= width * 0.5f)
                open_large_card(cards[index_of(target)]);
            else
                go_to(target + (from_center > 0.0f ? 1 : -1));
        }
        render_large_card(cards[index_of(target)]);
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

    void choose_boss(Card &card, const std::string &boss)
    {
        auto &chosen = Settings::WingmanCardBosses[Settings::WingmanPlayer];
        if (boss.empty())
            chosen.erase(std::string{card.type.type});
        else
            chosen[std::string{card.type.type}] = boss;
        if (chosen.empty())
            Settings::WingmanCardBosses.erase(Settings::WingmanPlayer);
        Settings::Save(Globals::SettingsPath);
        card = Card{card.type}; // the next frame draws it again
        message.clear();
    }

    /* For the visible card, with the bosses that have a prepared picture. Those of its own content are the first ones. */
    void render_boss_choice(const Wingman::Bosses &bosses, Card &card)
    {
        const auto fallback = default_boss(Settings::WingmanPlayer, card.type);
        const auto fallback_label = fallback.empty() ? std::string{"Most Kills"} : std::format("Default ({})", fallback);
        const auto chosen = chosen_boss(Settings::WingmanPlayer, card.type);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Boss");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(220.0f));
        if (!Theme::BeginCombo("##CardBoss", chosen.empty() ? fallback_label.c_str() : chosen.c_str(), ImGuiComboFlags_HeightLarge))
            return;

        auto selected = chosen;
        if (ImGui::Selectable(fallback_label.c_str(), chosen.empty()))
            selected.clear();
        const auto first = static_cast<int>(&card - cards.data());
        for (auto offset = 0; offset < CARD_COUNT; ++offset)
        {
            const auto &type = cards[index_of(first + offset)].type;
            ImGui::Separator();
            ImGui::TextColored(type.color, "%s", type.label);
            for (const auto &boss : WingmanContent::ArtNamesOf(bosses, type))
            {
                if (CardPictures::Find(boss).empty())
                    continue;
                if (ImGui::Selectable(boss.c_str(), boss == chosen))
                    selected = boss;
                if (boss == chosen && ImGui::IsWindowAppearing())
                    ImGui::SetScrollHereY();
            }
        }
        ImGui::EndCombo();
        if (selected != chosen)
            choose_boss(card, selected);
    }
}

bool WingmanCards::Collect(const std::string &account, const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const WingmanContent::Content &type, RaiderCard::Content &content, const bool is_deck)
{
    const auto &ranks = Wingman::RanksOf(account);
    const auto &patch = Wingman::CurrentPatch();
    if (bosses.is_loading || ranks.is_loading || patch.is_loading)
        return false;

    const auto kills = WingmanContent::KillsByBoss(player, bosses, type);
    if (kills.empty())
        return true;

    content.color = type.color;
    content.account = account;
    content.place = Wingman::PlaceOf(patch, type.type, account);
    if (name_of(account) == "akarossa" && type.type == WingmanContent::RAIDS.type)
        content.frame = ImVec4(179.0f / 255.0f, 111.0f / 255.0f, 166.0f / 255.0f, 1.0f); // pink
    const auto type_ranks = WingmanContent::RanksIn(ranks, bosses, type);
    content.rank = RaiderCard::Rank{"RANK", type_ranks.overall, WingmanContent::RankColor(type_ranks.overall)};
    for (const auto &[category, rank] : type_ranks.by_category)
        content.category_ranks.push_back(RaiderCard::Rank{category, rank, WingmanContent::RankColor(rank)});
    for (const auto &progress : WingmanContent::ProgressOf(player, bosses, type))
        content.groups.push_back(RaiderCard::Group{progress.group.tag.empty() ? "Other" : progress.group.tag, WingmanContent::WithSeparators(progress.kills),
                                                   progress.group.color, progress.killed_bosses, progress.bosses});

    const auto specs = WingmanContent::SpecsOf(player, bosses, type);
    const auto &main_spec = *specs.front().spec;
    const auto total = WingmanContent::TotalOf(specs);
    content.spec = main_spec.name;
    content.spec_details = std::format("{:.0f}% of {} kills", 100.0f * static_cast<float>(specs.front().kills) / static_cast<float>(total), WingmanContent::WithSeparators(total));
    auto is_complete = SkinPictures::LoadSpecialization(main_spec, content.spec_icon);

    auto boss = fixed_boss(account, type);
    if (boss.empty())
    {
        auto picked = kills;
        if (is_deck) // players without any other kills keep wing 4
        {
            const auto is_wing_4 = [](const auto &entry)
            { return std::ranges::contains(WING_4_BOSSES, entry.first); };
            if (!std::ranges::all_of(picked, is_wing_4))
                std::erase_if(picked, is_wing_4);
        }
        boss = most_killed_boss(picked, {});
    }
    return set_boss(boss, content) && is_complete;
}

void WingmanCards::Render(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const bool is_own)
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

    auto &card = cards[index_of(target)];
    if (is_own && card.is_drawn && card.error.empty())
        render_boss_choice(bosses, card);
    if (card.texture.empty())
        ImGui::TextDisabled("Drag the card or use the arrows.");
    else
    {
        if (Theme::Button("Copy Picture"))
            message = RaiderCard::Copy(card.content) ? "Copied! Paste it with Ctrl+V." : "The clipboard is not available.";
        ImGui::SameLine();
        ImGui::TextDisabled("%s", message.empty() ? "For Discord" : message.c_str());
    }
    WingmanDeck::Render(card.type);
}

void WingmanCards::RenderSquadCopy(const std::vector<std::string> &accounts, const Wingman::Bosses &bosses, const WingmanContent::Content &type)
{
    struct Request
    {
        std::vector<std::string> accounts; // empty if nothing is requested
        WingmanContent::Content type;
    };
    static auto request = Request{{}, WingmanContent::RAIDS};
    static std::string result;

    const auto is_loading = !request.accounts.empty();
    if (Theme::Button("Copy Squad Picture") && !is_loading)
    {
        for (const auto &account : accounts) // try the failed ones again
        {
            if (!Wingman::KillsOf(account).error.empty())
                Wingman::Forget(account);
        }
        request = Request{accounts, type};
        result.clear();
    }

    if (!request.accounts.empty())
    {
        std::vector<RaiderCard::Content> members;
        const auto loaded = collect_squad(request.accounts, bosses, request.type, members);
        if (loaded == request.accounts.size())
        {
            result = RaiderCard::CopySquad(members) ? "Copied! Paste it with Ctrl+V." : "The picture could not be copied.";
            request.accounts.clear();
        }
        else
            result = std::format("Loading {} of {}...", loaded, request.accounts.size());
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", result.empty() ? type.label : result.c_str());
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
        card = Card{card.type};
    message.clear();
}
