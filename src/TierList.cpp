#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "imgui.h"

#include "BossPictures.h"
#include "Picture.h"
#include "Professions.h"
#include "RaidWings.h"
#include "Settings.h"
#include "Shared.h"
#include "SkinPictures.h"
#include "Theme.h"
#include "TierList.h"
#include "TierText.h"
#include "Wingman.h"
#include "WingmanContent.h"

namespace
{
    constexpr auto PAYLOAD = "GW2HB_TIER";

    struct Tier
    {
        const char *name; // empty for the ones that are not ranked yet
        ImVec4 color;
    };

    const auto TIERS = std::array{
        Tier{"S", ImVec4(0.85f, 0.33f, 0.33f, 1.0f)},
        Tier{"A", ImVec4(0.87f, 0.56f, 0.28f, 1.0f)},
        Tier{"B", ImVec4(0.82f, 0.72f, 0.28f, 1.0f)},
        Tier{"C", ImVec4(0.40f, 0.68f, 0.36f, 1.0f)},
        Tier{"D", ImVec4(0.33f, 0.53f, 0.78f, 1.0f)},
        Tier{"", ImVec4(0.30f, 0.32f, 0.38f, 1.0f)},
    };

    using Ranking = std::map<std::string, std::vector<std::string>>; // names by tier

    struct Move
    {
        std::string name;
        std::string tier;   // empty to remove it from its tier
        std::string before; // empty for the end
    };

    enum class Kind
    {
        Specs,
        Bosses,
        Fractals,
        Wings,
        Players // the Top 100 of Wingman
    };
    auto kind = Kind::Specs;

    /* Those with a challenge mode are there a second time. */
    constexpr auto FRACTAL_NAMES = std::array{
        "Aetherblade", "Aquatic Ruins", "Captain Mai Trin Boss", "Chaos", "Cliffside", "Deepstone", "Kinfall", "Kinfall CM",
        "Lonely Tower", "Lonely Tower CM", "Molten Boss", "Molten Furnace", "Nightmare", "Nightmare CM", "Shattered Observatory",
        "Shattered Observatory CM", "Silent Surf", "Silent Surf CM", "Siren's Reef", "Snowblind", "Solid Ocean", "Solitary Throne", "Sunqua Peak",
        "Sunqua Peak CM", "Swampland", "Thaumanova Reactor", "Twilight Oasis", "Uncategorized", "Underground Facility",
        "Urban Battleground", "Volcanic"};

    /* Fractals and wings, their pictures need the name on them. */
    bool is_place()
    {
        return kind == Kind::Fractals || kind == Kind::Wings;
    }

    /* A challenge mode has the picture of its fractal. */
    std::string art_name(const std::string &name)
    {
        return name.ends_with(" CM") ? name.substr(0, name.size() - 3) : name;
    }
    int player_content = 0;
    char search[64]; // only for the ones that are not ranked yet
    bool is_image_requested = false;
    const char *copy_status = "";
    std::string last_tier;                  // for shift-click
    std::map<std::string, Ranking> friends; // pasted lists to compare with, by kind of the list

    /* Fills all rows of a tier about evenly, without needing more rows */
    int columns(const size_t count, const int max)
    {
        const auto total = (std::max)(1, static_cast<int>(count));
        const auto rows = (total + max - 1) / max;
        return (total + rows - 1) / rows;
    }

    void apply(Ranking &ranking, const Move &move)
    {
        if (move.name == move.before)
            return;
        for (auto &[tier, names] : ranking)
            std::erase(names, move.name);
        if (!move.tier.empty())
        {
            auto &names = ranking[move.tier];
            names.insert(std::ranges::find(names, move.before), move.name);
            last_tier = move.tier;
        }
        Settings::Save(Globals::SettingsPath);
    }

    void accept_drop(std::optional<Move> &move, const char *tier, const std::string &before)
    {
        if (!ImGui::BeginDragDropTarget())
            return;
        if (const auto *payload = ImGui::AcceptDragDropPayload(PAYLOAD))
            move = Move{static_cast<const char *>(payload->Data), tier, before};
        ImGui::EndDragDropTarget();
    }

    /* Accounts are shown without their number. */
    std::string label_of(const std::string &name)
    {
        return kind == Kind::Players ? name.substr(0, name.rfind('.')) : name;
    }

    void draw_tile(const std::string &name, const ImVec2 &position, const ImVec2 &size)
    {
        ImGui::SetCursorScreenPos(position);
        if (kind == Kind::Specs)
        {
            const auto specs = Professions::Specializations();
            const auto spec = std::ranges::find(specs, name, [](const Specialization &entry)
                                                { return std::string(entry.name); });
            if (spec != specs.end())
                Professions::RenderIcon(*spec, size.x);
            return;
        }
        const auto *texture = kind == Kind::Players ? nullptr : BossPictures::CardTexture(art_name(name));
        if (texture != nullptr && texture->Resource != nullptr)
        {
            if (is_place())
            {
                /* the lower part of the card, as the tile is wider than high */
                const auto top = 1.0f - (size.y / size.x) * BossPictures::CARD_WIDTH / BossPictures::CARD_HEIGHT;
                ImGui::Image(texture->Resource, size, ImVec2(0.0f, top));
                const auto wrap = size.x - 6.0f;
                const auto text_height = ImGui::CalcTextSize(name.c_str(), nullptr, false, wrap).y;
                const auto end = ImVec2(position.x + size.x, position.y + size.y);
                auto *draw_list = ImGui::GetWindowDrawList();
                draw_list->AddRectFilled(ImVec2(position.x, end.y - text_height - 4.0f), end, IM_COL32(0, 0, 0, 170));
                draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(position.x + 3.0f, end.y - text_height - 2.0f), IM_COL32_WHITE, name.c_str(), nullptr, wrap);
                if (kind == Kind::Wings)
                    draw_list->AddRect(position, end, ImGui::GetColorU32(RaidWings::ColorOf(name)), 0.0f, ImDrawCornerFlags_All, 2.0f);
                return;
            }
            ImGui::Image(texture->Resource, size);
            return;
        }
        /* without artwork, or while it is loading */
        auto *draw_list = ImGui::GetWindowDrawList();
        const auto end = ImVec2(position.x + size.x, position.y + size.y);
        draw_list->AddRect(position, end, kind == Kind::Wings ? ImGui::GetColorU32(RaidWings::ColorOf(name)) : ImGui::GetColorU32(ImGuiCol_Border));
        draw_list->PushClipRect(position, end, true);
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(position.x + 2.0f, position.y + 2.0f), ImGui::GetColorU32(ImGuiCol_Text), label_of(name).c_str(), nullptr, size.x - 4.0f);
        draw_list->PopClipRect();
    }

    /* The files of the pictures by name, empty ones have none. Returns false as long as one is loading. */
    bool load_pictures(const Ranking &ranking, std::map<std::string, std::filesystem::path> &files)
    {
        auto is_complete = true;
        if (kind == Kind::Players)
            return is_complete;
        for (const auto &[tier, names] : ranking)
        {
            for (const auto &name : names)
            {
                if (kind == Kind::Bosses || is_place())
                {
                    auto boss = BossPictures::Boss{art_name(name)};
                    is_complete = BossPictures::LoadArt(boss) && is_complete;
                    files[name] = boss.art;
                    continue;
                }
                for (const auto &spec : Professions::Specializations())
                {
                    if (name == spec.name)
                        is_complete = SkinPictures::LoadSpecialization(spec, files[name]) && is_complete;
                }
            }
        }
        return is_complete;
    }

    /* The tiers S to D, without the ones that are not ranked */
    bool copy_image(const std::string &heading, Ranking &ranking, const std::map<std::string, std::filesystem::path> &files)
    {
        constexpr auto PER_ROW = 10;
        constexpr auto MIN_PER_ROW = 5; // room for the header
        constexpr auto MARGIN = 16;
        constexpr auto SPACING = 8;
        constexpr auto LABEL_WIDTH = 80;
        constexpr auto TITLE_HEIGHT = 48;
        constexpr auto FOOTER_HEIGHT = 28;
        const auto is_bosses = kind == Kind::Bosses;
        const auto tile_width = is_bosses ? 104 : (is_place() ? 180 : (kind == Kind::Players ? 150 : 80));
        const auto tile_height = is_bosses ? 132 : (is_place() ? 120 : (kind == Kind::Players ? 36 : 80));
        const auto row_height = [&](const Tier &tier)
        {
            const auto rows = (std::max)(1, (static_cast<int>(ranking[tier.name].size()) + PER_ROW - 1) / PER_ROW);
            return rows * (tile_height + SPACING) + SPACING;
        };

        auto widest = MIN_PER_ROW;
        for (const auto &tier : TIERS)
        {
            if (tier.name[0] != '\0')
                widest = (std::max)(widest, columns(ranking[tier.name].size(), PER_ROW));
        }
        const auto width = MARGIN * 2 + LABEL_WIDTH + SPACING + widest * (tile_width + SPACING);
        auto height = MARGIN + TITLE_HEIGHT + FOOTER_HEIGHT;
        for (const auto &tier : TIERS)
        {
            if (tier.name[0] != '\0')
                height += row_height(tier) + SPACING;
        }

        const auto png = Picture::Draw(width, height, 1, [&](Gdiplus::Graphics &graphics, Picture::Painter &painter)
                                       {
            graphics.Clear(Gdiplus::Color(255, 20, 22, 30));
            painter.Text(heading, MARGIN, MARGIN, 28.0f, Picture::WHITE, Picture::Align::Left, static_cast<float>(width - MARGIN * 2));
            auto y = static_cast<float>(MARGIN + TITLE_HEIGHT);
            for (const auto &tier : TIERS)
            {
                if (tier.name[0] == '\0')
                    continue;
                const auto tier_height = static_cast<float>(row_height(tier));
                const auto row = Gdiplus::RectF(MARGIN, y, static_cast<float>(width - MARGIN * 2), tier_height);
                painter.Panel(row, 6.0f, Gdiplus::Color(255, 36, 40, 52), Gdiplus::Color(255, 56, 60, 74));
                const auto color = Picture::Shade(tier.color, 1.0f);
                painter.Panel(Gdiplus::RectF(MARGIN, y, LABEL_WIDTH, tier_height), 6.0f, color, color);
                painter.Text(tier.name, MARGIN + LABEL_WIDTH * 0.5f, y + tier_height * 0.5f - 20.0f, 32.0f, Picture::WHITE, Picture::Align::Center);

                const auto &names = ranking[tier.name];
                const auto per_row = columns(names.size(), PER_ROW);
                for (size_t index = 0; index < names.size(); ++index)
                {
                    const auto area = Gdiplus::RectF(static_cast<float>(MARGIN + LABEL_WIDTH + SPACING + static_cast<int>(index) % per_row * (tile_width + SPACING)),
                                                     y + static_cast<float>(SPACING + static_cast<int>(index) / per_row * (tile_height + SPACING)),
                                                     static_cast<float>(tile_width), static_cast<float>(tile_height));
                    const auto file = files.find(names[index]);
                    const auto is_drawn = file != files.end() && !file->second.empty() &&
                                          (is_bosses || is_place() ? painter.Photo(file->second, area) : painter.Icon(file->second, area));
                    if (is_drawn && is_place())
                    {
                        const auto strip = Gdiplus::RectF(area.X, area.Y + area.Height - 24.0f, area.Width, 24.0f);
                        painter.Panel(strip, 0.0f, Gdiplus::Color(190, 0, 0, 0), Gdiplus::Color(190, 0, 0, 0));
                        painter.Text(names[index], area.X + area.Width * 0.5f, strip.Y + 3.0f, 14.0f, Picture::WHITE, Picture::Align::Center, area.Width);
                    }
                    if (!is_drawn)
                        painter.Text(label_of(names[index]), area.X + area.Width * 0.5f, area.Y + area.Height * 0.5f - 8.0f, 14.0f, Picture::WHITE, Picture::Align::Center, area.Width);
                }
                y += tier_height + SPACING;
            }
            painter.Text("GW2 HelperBox++", static_cast<float>(width - MARGIN), y, 16.0f, Picture::MUTED, Picture::Align::Right); });
        return !png.empty() && Picture::CopyToClipboard(png);
    }

    std::string tier_of(const Ranking &ranking, const std::string &name)
    {
        for (const auto &[tier, names] : ranking)
        {
            if (std::ranges::contains(names, name))
                return tier;
        }
        return "not ranked";
    }

    /* A list with own ranking is the one of somebody else and cannot be changed. */
    void render_tier(const Tier &tier, const std::vector<std::string> &names, std::optional<Move> &move, const Ranking *own = nullptr)
    {
        const auto tile = kind == Kind::Bosses    ? ImVec2(Theme::Scaled(56.0f), Theme::Scaled(71.0f))
                          : is_place()            ? ImVec2(Theme::Scaled(104.0f), Theme::Scaled(80.0f))
                          : kind == Kind::Players ? ImVec2(Theme::Scaled(104.0f), Theme::Scaled(40.0f))
                                                  : ImVec2(Theme::Scaled(40.0f), Theme::Scaled(40.0f));
        const auto spacing = Theme::Scaled(4.0f);
        const auto label_width = Theme::Scaled(48.0f);
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto max_per_row = (std::max)(1, static_cast<int>((width - label_width - spacing) / (tile.x + spacing)));
        const auto per_row = columns(names.size(), max_per_row);
        const auto rows = (std::max)(1, (static_cast<int>(names.size()) + per_row - 1) / per_row);
        const auto height = static_cast<float>(rows) * (tile.y + spacing) + spacing;
        const auto start = ImGui::GetCursorScreenPos();

        auto *draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(start, ImVec2(start.x + width, start.y + height), ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f);
        draw_list->AddRectFilled(start, ImVec2(start.x + label_width, start.y + height), ImGui::GetColorU32(tier.color), 4.0f);
        const auto *label = tier.name[0] == '\0' ? "?" : tier.name;
        const auto label_size = ImGui::CalcTextSize(label);
        draw_list->AddText(ImVec2(start.x + (label_width - label_size.x) * 0.5f, start.y + (height - label_size.y) * 0.5f), IM_COL32_WHITE, label);

        /* the whole row takes drops, a tile in it has priority as it is smaller */
        ImGui::Dummy(ImVec2(width, height));
        if (own == nullptr)
            accept_drop(move, tier.name, "");

        for (size_t index = 0; index < names.size(); ++index)
        {
            const auto &name = names[index];
            const auto position = ImVec2(start.x + label_width + spacing + static_cast<float>(static_cast<int>(index) % per_row) * (tile.x + spacing),
                                         start.y + spacing + static_cast<float>(static_cast<int>(index) / per_row) * (tile.y + spacing));
            ImGui::PushID(name.c_str());
            draw_tile(name, position, tile);
            ImGui::SetCursorScreenPos(position);
            if (own != nullptr)
            {
                ImGui::InvisibleButton("##Tile", tile);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s\nYours: %s", name.c_str(), tier_of(*own, name).c_str());
                ImGui::PopID();
                continue;
            }
            if (ImGui::InvisibleButton("##Tile", tile) && ImGui::GetIO().KeyShift && !last_tier.empty() && last_tier != tier.name)
                move = Move{name, last_tier, ""};
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", name.c_str());
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && tier.name[0] != '\0')
                    move = Move{name, "", ""};
            }
            if (ImGui::BeginDragDropSource())
            {
                ImGui::SetDragDropPayload(PAYLOAD, name.c_str(), name.size() + 1);
                ImGui::TextUnformatted(name.c_str());
                ImGui::EndDragDropSource();
            }
            accept_drop(move, tier.name, tier.name[0] == '\0' ? "" : name);
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + height + spacing));
    }
}

void TierList::Render(const std::vector<std::string> &bosses)
{
    for (const auto &[label, choice] : {std::pair{"Classes and Specs", Kind::Specs}, std::pair{"Bosses", Kind::Bosses}, std::pair{"Fractals", Kind::Fractals},
                                        std::pair{"Wings", Kind::Wings}, std::pair{"Wingman Top 100", Kind::Players}})
    {
        if (choice != Kind::Specs)
            ImGui::SameLine();
        if (Theme::RadioButton(label, kind == choice))
            kind = choice;
    }

    const auto contents = std::array{WingmanContent::RAIDS, WingmanContent::STRIKES, WingmanContent::FRACTALS};
    const auto &content = contents[player_content];

    std::vector<std::string> all;
    std::string title = "Specs";
    std::string default_header = "Spec Tier List";
    const Wingman::Patch *patch = nullptr;
    if (kind == Kind::Players)
    {
        /* directly behind "Wingman Top 100", which it belongs to */
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(110.0f));
        if (Theme::BeginCombo("##TopPlayers", content.label))
        {
            for (auto index = 0; index < static_cast<int>(contents.size()); ++index)
            {
                if (ImGui::Selectable(contents[index].label, player_content == index))
                    player_content = index;
            }
            ImGui::EndCombo();
        }
        patch = &Wingman::CurrentPatch();
        if (const auto players = patch->by_type.find(std::string{content.type}); players != patch->by_type.end())
        {
            for (const auto &player : players->second | std::views::take(100))
                all.push_back(player.account);
        }
        title = std::string{"Players "} + content.label;
        default_header = std::string{"Top 100 "} + content.label + " Tier List";
    }
    else if (kind == Kind::Bosses)
    {
        all = bosses;
        title = "Bosses";
        default_header = "Boss Tier List";
    }
    else if (kind == Kind::Fractals)
    {
        all.assign(FRACTAL_NAMES.begin(), FRACTAL_NAMES.end());
        title = "Fractals";
        default_header = "Fractal Tier List";
    }
    else if (kind == Kind::Wings)
    {
        for (const auto &wing : RaidWings::WINGS)
            all.emplace_back(wing.name);
        title = "Wings";
        default_header = "Raid Wing Tier List";
    }
    else
    {
        for (const auto &spec : Professions::Specializations())
            all.emplace_back(spec.name);
    }
    auto &ranking = Settings::TierLists[title];
    auto &custom_header = Settings::TierListHeaders[title];

    ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
    if (Theme::Button("Copy Text"))
    {
        auto text = "**" + (custom_header.empty() ? default_header : custom_header) + "**\n";
        for (const auto &tier : TIERS)
        {
            const auto &names = ranking[tier.name];
            if (tier.name[0] == '\0' || names.empty())
                continue;
            text += std::string("**") + tier.name + ":** ";
            for (const auto &name : names)
                text += (&name == &names.front() ? "" : ", ") + name;
            text += "\n";
        }
        ImGui::SetClipboardText(text.c_str());
        is_image_requested = false;
        copy_status = "Copied!";
    }
    ImGui::SameLine();
    if (Theme::Button("Copy Image"))
        is_image_requested = true;
    if (is_image_requested)
    {
        copy_status = "Loading the pictures...";
        std::map<std::string, std::filesystem::path> files;
        if (load_pictures(ranking, files))
        {
            is_image_requested = false;
            copy_status = copy_image(custom_header.empty() ? default_header : custom_header, ranking, files) ? "Copied!" : "The image could not be copied.";
        }
    }
    ImGui::SameLine();
    if (Theme::Button("Compare"))
    {
        const auto *clipboard = ImGui::GetClipboardText();
        auto pasted = TierText::Parse(clipboard != nullptr ? clipboard : "");
        for (auto &[tier, names] : pasted)
        {
            std::erase_if(names, [&all](const std::string &name)
                          { return kind == Kind::Players ? name.rfind('.') == std::string::npos : !std::ranges::contains(all, name); });
        }
        std::erase_if(pasted, [](const auto &entry)
                      { return entry.second.empty(); });
        copy_status = pasted.empty() ? "No fitting list in the clipboard." : "";
        is_image_requested = false;
        if (!pasted.empty())
            friends[title] = std::move(pasted);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Shows the list that a friend copied with Copy Text, below yours.");
    ImGui::SameLine();
    if (Theme::Button("Reset"))
    {
        ranking.clear();
        Settings::Save(Globals::SettingsPath);
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", copy_status);
    char header_input[64];
    snprintf(header_input, sizeof(header_input), "%s", custom_header.c_str());
    ImGui::SetNextItemWidth(Theme::Scaled(240.0f));
    if (ImGui::InputTextWithHint("##TierListHeader", default_header.c_str(), header_input, sizeof(header_input)))
        custom_header = header_input;
    if (ImGui::IsItemDeactivatedAfterEdit())
        Settings::Save(Globals::SettingsPath);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(180.0f));
    ImGui::InputTextWithHint("##TierListSearch", "Search a name", search, sizeof(search));
    ImGui::TextDisabled("Drag into a tier, shift-click for the last used one, right-click to remove.");
    if (patch != nullptr && all.empty())
        ImGui::TextDisabled("%s", patch->is_loading ? "Loading the players..." : (patch->error.empty() ? "Wingman has no ranking for this patch yet." : patch->error.c_str()));

    std::vector<std::string> unranked;
    for (const auto &name : all)
    {
        if (std::ranges::none_of(ranking, [&name](const auto &entry)
                                 { return std::ranges::find(entry.second, name) != entry.second.end(); }) &&
            (search[0] == '\0' || !std::ranges::search(name, std::string_view{search}, [](const unsigned char left, const unsigned char right)
                                                       { return std::tolower(left) == std::tolower(right); })
                                       .empty()))
            unranked.push_back(name);
    }

    std::optional<Move> move;
    for (const auto &tier : TIERS)
    {
        if (tier.name[0] == '\0')
        {
            ImGui::Spacing();
            render_tier(tier, unranked, move);
        }
        else
            render_tier(tier, ranking[tier.name], move);
    }
    if (const auto other = friends.find(title); other != friends.end())
    {
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(Theme::AccentColor(), "Friend's list");
        ImGui::SameLine();
        const auto is_closed = Theme::Button("Close");
        ImGui::PushID("Friend");
        for (const auto &tier : TIERS)
        {
            if (tier.name[0] == '\0')
                continue;
            ImGui::PushID(tier.name);
            render_tier(tier, other->second[tier.name], move, &ranking);
            ImGui::PopID();
        }
        ImGui::PopID();
        if (is_closed)
            friends.erase(other);
    }
    if (move.has_value())
        apply(ranking, *move);
}
