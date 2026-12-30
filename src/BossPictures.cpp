#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "httpclient/httpclient.h"

#include "BossPictures.h"
#include "Icons.h"
#include "Picture.h"

namespace
{
    using Picture::Align;
    using Picture::FillGradient;
    using Picture::MUTED;
    using Picture::PaintClipped;
    using Picture::Painter;
    using Picture::Shade;
    using Picture::WHITE;

    constexpr auto MARGIN = 28.0f;
    constexpr auto CARD_RADIUS = 20.0f;
    const auto BACKGROUND = Gdiplus::Color(255, 21, 23, 31);
    const auto NORMAL_MODE_COLOR = ImVec4(0.72f, 0.76f, 0.82f, 1.0f);
    const auto CHALLENGE_MODE_COLOR = ImVec4(1.0f, 0.55f, 0.40f, 1.0f);

    /* The files on the wiki */
    const std::map<std::string_view, std::string_view> ART_FILES = {
        /* fractals and raid wings */
        {"Aetherblade", "Aetherblade_Fractal.jpg"},
        {"Aquatic Ruins", "Aquatic_Ruins_Fractal.jpg"},
        {"Captain Mai Trin Boss", "Captain_Mai_Trin_Boss_Instance.jpg"},
        {"Chaos", "Chaos_Isles_Fractal_screenshot_1.jpg"},
        {"Cliffside", "Cliffside_Fractal.jpg"},
        {"Deepstone", "Deepstone_Fractal.jpg"},
        {"Kinfall", "Absolution_screenshot_03.jpg"},
        {"Lonely Tower", "Lonely_Tower_Fractal_map.jpg"},
        {"Molten Boss", "Molten_Boss_Fractal.jpg"},
        {"Molten Furnace", "Molten_Furnace_Fractal.jpg"},
        {"Nightmare", "Nightmare_Fractal.jpg"},
        {"Shattered Observatory", "Shattered_Observatory_Fractal.jpg"},
        {"Silent Surf", "Silent_Surf.jpg"},
        {"Siren's Reef", "All_or_Nothing_screenshot_6.jpg"},
        {"Snowblind", "Snowblind_Fractal.jpg"},
        {"Solid Ocean", "Solid_Ocean_Fractal.jpg"},
        {"Solitary Throne", "Solitary_Throne_Fractal.jpg"},
        {"Sunqua Peak", "Sunqua_Peak_screenshot_1.jpg"},
        {"Swampland", "Swampland_Fractal.jpg"},
        {"Thaumanova Reactor", "Thaumanova_Reactor_Fractal.jpg"},
        {"Twilight Oasis", "Twilight_Oasis_Fractal.jpg"},
        {"Uncategorized", "Uncategorized_Fractal.jpg"},
        {"Underground Facility", "Underground_Facility_Fractal.jpg"},
        {"Urban Battleground", "Urban_Battleground_Fractal.jpg"},
        {"Volcanic", "Volcanic_Fractal.jpg"},
        {"Spirit Vale", "Spirit_Vale_loading_screen.jpg"},
        {"Salvation Pass", "Salvation_Pass.jpg"},
        {"Stronghold of the Faithful", "Stronghold_of_the_Faithful_loading_screen.jpg"},
        {"Bastion of the Penitent", "Bastion_of_the_Penitent_loading_screen.jpg"},
        {"Hall of Chains", "Hall_of_Chains_loading_screen.jpg"},
        {"Mythwright Gambit", "Mythwright_Gambit_loading_screen.jpg"},
        {"The Key of Ahdashim", "The_Key_of_Ahdashim_loading_screen.jpg"},
        {"Mount Balrior", "Mount_Balrior.jpg"},
        /* bosses */
        {"Shiverpeaks Pass", "Icebrood_Construct_(partially_buried).jpg"},
        {"Voice and Claw of the Fallen", "Voice_of_the_Fallen.jpg"},
        {"Fraenir of Jormag", "Fraenir_of_Jormag_(NPC).jpg"},
        {"Gorseval", "Gorseval_the_Multifarious.jpg"},
        {"Cairn", "Cairn_the_Indomitable.jpg"},
        {"Mursaat Overseer", "Mursaat_Overseer.jpg"},
        {"Aetherblade Hideout", "Captain_Mai_Trin.jpg"},
        {"Cardinal Sabir", "Cardinal_Sabir.jpg"},
        {"Whisper of Jormag", "Whisper_of_Jormag.jpg"},
        {"Vale Guardian", "Vale_Guardian.jpg"},
        {"Cosmic Observatory", "Dagda.jpg"},
        {"Cold War", "Varinia_Stormsounder.jpg"},
        {"Boneskinner", "Boneskinner.jpg"},
        {"Sabetha", "Sabetha_the_Saboteur.jpg"},
        {"Xunlai Jade Junkyard", "Ankka.jpg"},
        {"Temple of Febe", "Cerus.jpg"},
        {"Keep Construct", "Keep_Construct.jpg"},
        {"Kela", "Kela,_Seneschal_of_Waves.jpg"},
        {"Slothasor", "Giant_Sloth.jpg"},
        {"Matthias", "Matthias_Gabrel.jpg"},
        {"Xera", "Xera.jpg"},
        {"Samarog", "Samarog_concept_art_3.jpg"},
        {"Conjured Amalgamate", "Conjured_Amalgamate.jpg"},
        {"Twin Largos", "Nikare.jpg"},
        {"Decima", "Decima,_the_Stormsinger.jpg"},
        {"Cardinal Adina", "Earth_Djinn.jpg"},
        {"Old Lion's Court", "Battle_for_Lion's_Arch_screenshot_2.jpg"},
        {"Ura", "Ura.jpg"},
        {"Kaineng Overlook", "Minister_Li.jpg"},
        {"Deimos", "Deimos.jpg"},
        {"Qadim", "Qadim.jpg"},
        {"Qadim the Peerless", "Qadim_the_Peerless.jpg"},
        {"Soulless Horror", "Soulless_Horror.jpg"},
        {"Harvest Temple", "The_Dragonvoid.jpg"},
        {"Dhuum", "Dhuum.jpg"},
        {"Greer", "Greer,_the_Blightbringer.jpg"},
        /* not part of the daily bounties */
        {"Spirit Woods", "Spirit_Woods.jpg"},
        {"Bandit Trio", "Narella.jpg"},
        {"Escort", "Stronghold_of_the_Faithful_loading_screen.jpg"},
        {"Twisted Castle", "Twisted_Castle.jpg"},
        {"River of Souls", "River_of_Souls.jpg"},
        {"Statues of Grenth", "Broken_King.jpg"},
        {"Gate", "The_Key_of_Ahdashim_screenshot_5.jpg"},
        {"Camp", "Mount_Balrior.jpg"},
        {"Freezie", "Freezie.jpg"},
        {"Vloxx", "Director_Vloxx.jpg"},
        /* fractals */
        {"MAMA", "MAMA.jpg"},
        {"Siax", "Siax_the_Corrupted.jpg"},
        {"Ensolyss", "Ensolyss_of_the_Endless_Torment.jpg"},
        {"Skorvald", "Skorvald_the_Shattered.jpg"},
        {"Artsariiv", "Artsariiv.jpg"},
        {"Arkk", "Arkk.jpg"},
        {"Elemental Ai", "Sorrowful_Spellcaster.jpg"},
        {"Dark Ai", "Ai,_Keeper_of_the_Peak.jpg"},
        {"Kanaxai", "Kanaxai,_Scythe_of_House_Aurkus.jpg"},
        {"Eparch", "Eparch.jpg"},
        {"Whispering Shadow", "Legendary_Whispering_Shadow.jpg"},
    };

    const ImVec4 &type_color(const BossPictures::Boss &boss)
    {
        return boss.is_strike ? BossPictures::STRIKE_COLOR : BossPictures::RAID_COLOR;
    }

    /* The first letter of the name if there is no artwork */
    void draw_art(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Boss &boss, const Gdiplus::RectF &rect)
    {
        if (painter.Photo(boss.art, rect))
            return;
        const auto &color = type_color(boss);
        FillGradient(graphics, rect, Shade(color, 0.45f), Shade(color, 0.15f), Gdiplus::LinearGradientModeVertical);
        const auto size = (std::min)(110.0f, rect.Height * 0.4f);
        painter.Text(boss.name.substr(0, 1), rect.X + rect.Width * 0.5f, rect.Y + rect.Height * 0.5f - size * 0.73f, size, Shade(color, 1.0f), Align::Center);
    }

    /* Returns the right side of it. */
    float draw_label(Painter &painter, const std::string &text, const float x, const float y, const ImVec4 &color)
    {
        constexpr auto SIZE = 15.0f;
        constexpr auto PADDING = 10.0f;
        const auto rect = Gdiplus::RectF(x, y, painter.Width(text, SIZE) + PADDING * 2.0f, 25.0f);
        painter.Panel(rect, 8.0f, Shade(color, 0.22f, 235), Shade(color, 0.7f));
        painter.Text(text, x + PADDING, y + 2.0f, SIZE, Shade(color, 1.0f));
        return rect.GetRight();
    }

    /* Two lines if it is too wide for one */
    std::vector<std::string> split_name(const Painter &painter, const std::string &name, const float size, const float max_width)
    {
        auto split = std::string::npos; // the space next to the middle
        if (painter.Width(name, size) > max_width)
        {
            const auto distance = [&name](const std::size_t position)
            { return std::abs(static_cast<int>(name.size()) - 2 * static_cast<int>(position)); };
            for (auto space = name.find(' '); space != std::string::npos; space = name.find(' ', space + 1))
            {
                if (split == std::string::npos || distance(space) < distance(split))
                    split = space;
            }
        }
        if (split == std::string::npos)
            return {name};
        return {name.substr(0, split), name.substr(split + 1)};
    }

    void draw_centered_name(Painter &painter, const std::string &name, const float center, const float bottom, const float max_width)
    {
        constexpr auto SIZE = 21.0f;
        constexpr auto LINE_HEIGHT = 26.0f;
        const auto lines = split_name(painter, name, SIZE, max_width);
        auto y = bottom - LINE_HEIGHT * static_cast<float>(lines.size());
        for (const auto &line : lines)
        {
            painter.Text(line, center, y, SIZE, WHITE, Align::Center, max_width);
            y += LINE_HEIGHT;
        }
    }

    void draw_bounty(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Boss &boss, const Gdiplus::RectF &card)
    {
        constexpr auto RADIUS = 14.0f;
        PaintClipped(graphics, card, RADIUS, [&]
                     {
                          draw_art(graphics, painter, boss, card);
                          const auto fade = Gdiplus::RectF(card.X, card.GetBottom() - 130.0f, card.Width, 130.0f);
                          FillGradient(graphics, fade, Gdiplus::Color(0, 10, 11, 16), Gdiplus::Color(250, 10, 11, 16), Gdiplus::LinearGradientModeVertical); });
        painter.Panel(card, RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(type_color(boss), 0.6f));
        draw_label(painter, boss.is_strike ? "Strike" : "Raid", card.X + 9.0f, card.Y + 9.0f, type_color(boss));
        draw_centered_name(painter, boss.name, card.X + card.Width * 0.5f, card.GetBottom() - 12.0f, card.Width - 20.0f);
    }

    constexpr auto BOUNTIES_WIDTH = 800;
    constexpr auto BOUNTIES_HEIGHT = 400;

    void draw_bounties(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Bounties &content)
    {
        constexpr auto RIGHT = static_cast<float>(BOUNTIES_WIDTH) - MARGIN;
        painter.Panel(Gdiplus::RectF(2.0f, 2.0f, static_cast<float>(BOUNTIES_WIDTH) - 4.0f, static_cast<float>(BOUNTIES_HEIGHT) - 4.0f), CARD_RADIUS,
                      BACKGROUND, Shade(content.accent_color, 0.8f));
        painter.Text("Daily Raid Bounties", MARGIN, 16.0f, 34.0f, Shade(content.accent_color, 1.0f));
        painter.Text(content.date, RIGHT, 28.0f, 21.0f, WHITE, Align::Right, 0.0f, false);

        constexpr auto SPACING = 14.0f;
        constexpr auto CARD_WIDTH = (RIGHT - MARGIN - SPACING * 3.0f) * 0.25f;
        for (auto index = std::size_t{0}; index < content.bosses.size(); ++index)
            draw_bounty(graphics, painter, content.bosses[index], Gdiplus::RectF(MARGIN + static_cast<float>(index) * (CARD_WIDTH + SPACING), 74.0f, CARD_WIDTH, 276.0f));

        painter.Text("GW2 HelperBox++", MARGIN, 361.0f, 16.0f, MUTED);
        painter.Text("Until 00:00 UTC", RIGHT, 361.0f, 16.0f, MUTED, Align::Right, 0.0f, false);
    }

    constexpr auto PREVIEW_WIDTH = 960;
    constexpr auto PREVIEW_TOP = 72.0f;
    constexpr auto DAY_HEIGHT = 66.0f;
    constexpr auto DAY_SPACING = 8.0f;

    void draw_small_bounty(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Boss &boss, const Gdiplus::RectF &tile)
    {
        constexpr auto RADIUS = 10.0f;
        constexpr auto ART_WIDTH = 88.0f;
        constexpr auto NAME_SIZE = 16.0f;
        constexpr auto LINE_HEIGHT = 19.0f;
        const auto fill = Gdiplus::Color(255, 31, 34, 44);
        painter.Panel(tile, RADIUS, fill, fill);
        PaintClipped(graphics, tile, RADIUS, [&]
                     {
                          const auto art = Gdiplus::RectF(tile.X, tile.Y, ART_WIDTH, tile.Height);
                          draw_art(graphics, painter, boss, art);
                          FillGradient(graphics, Gdiplus::RectF(art.X + art.Width * 0.5f, art.Y, art.Width * 0.5f + 1.0f, art.Height),
                                        Gdiplus::Color(0, fill.GetR(), fill.GetG(), fill.GetB()), fill, Gdiplus::LinearGradientModeHorizontal); });
        painter.Panel(tile, RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(type_color(boss), 0.6f));

        const auto text_x = tile.X + ART_WIDTH - 6.0f;
        const auto max_width = tile.GetRight() - 8.0f - text_x;
        const auto lines = split_name(painter, boss.name, NAME_SIZE, max_width);
        auto y = tile.Y + (tile.Height - LINE_HEIGHT * static_cast<float>(lines.size()) - 16.0f) * 0.5f - 1.0f;
        for (const auto &line : lines)
        {
            painter.Text(line, text_x, y, NAME_SIZE, WHITE, Align::Left, max_width);
            y += LINE_HEIGHT;
        }
        painter.Text(boss.is_strike ? "Strike" : "Raid", text_x, y, 13.0f, Shade(type_color(boss), 1.0f));
    }

    /* One row per day */
    void draw_preview(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Preview &content, const float height)
    {
        constexpr auto RIGHT = static_cast<float>(PREVIEW_WIDTH) - MARGIN;
        painter.Panel(Gdiplus::RectF(2.0f, 2.0f, static_cast<float>(PREVIEW_WIDTH) - 4.0f, height - 4.0f), CARD_RADIUS, BACKGROUND, Shade(content.accent_color, 0.8f));
        painter.Text("Daily Raid Bounties", MARGIN, 15.0f, 34.0f, Shade(content.accent_color, 1.0f));
        painter.Text(content.dates, RIGHT, 24.0f, 24.0f, WHITE, Align::Right, 0.0f, false);

        constexpr auto SPACING = 10.0f;
        constexpr auto LEFT = MARGIN + 74.0f;
        constexpr auto TILE_WIDTH = (RIGHT - LEFT - SPACING * 3.0f) * 0.25f;
        auto y = PREVIEW_TOP;
        for (const auto &day : content.days)
        {
            painter.Text(day.weekday, MARGIN, y + 7.0f, 24.0f, WHITE);
            painter.Text(day.date, MARGIN, y + 37.0f, 16.0f, MUTED);
            for (auto index = std::size_t{0}; index < day.bosses.size(); ++index)
                draw_small_bounty(graphics, painter, day.bosses[index], Gdiplus::RectF(LEFT + static_cast<float>(index) * (TILE_WIDTH + SPACING), y, TILE_WIDTH, DAY_HEIGHT));
            y += DAY_HEIGHT + DAY_SPACING;
        }

        painter.Text("GW2 HelperBox++", MARGIN, height - 35.0f, 16.0f, MUTED);
        painter.Text("Reset at 00:00 UTC", RIGHT, height - 35.0f, 16.0f, MUTED, Align::Right, 0.0f, false);
    }

    /* Players of the roll below each other */
    struct Block
    {
        std::string title;
        std::vector<const BossPictures::Player *> players;
        int column = 0;
        float y = 0.0f;
    };

    constexpr auto PLAYERS_TOP = 150.0f;
    constexpr auto PLAYER_HEIGHT = 52.0f;
    constexpr auto PLAYER_SPACING = 8.0f;
    constexpr auto TITLE_HEIGHT = 27.0f;
    constexpr auto FOOTER_HEIGHT = 46.0f;
    constexpr auto MAX_ONE_COLUMN = std::size_t{5};

    /* One block per subgroup in two columns, or in one if there are only a few players */
    std::vector<Block> arrange(const std::vector<BossPictures::Player> &players, float &bottom)
    {
        std::map<int, Block> subgroups;
        for (const auto &player : players)
            subgroups[player.subgroup].players.push_back(&player);

        std::vector<Block> blocks;
        for (auto &[subgroup, block] : subgroups)
        {
            if (subgroups.size() > 1)
                block.title = subgroup > 0 ? std::format("Subgroup {}", subgroup) : "Others";
            blocks.push_back(std::move(block));
        }
        if (blocks.size() == 1 && players.size() > MAX_ONE_COLUMN)
        {
            auto &first = blocks.front().players;
            const auto middle = first.begin() + static_cast<std::ptrdiff_t>((first.size() + 1) / 2);
            auto second = Block{{}, {middle, first.end()}};
            first.erase(middle, first.end());
            blocks.push_back(std::move(second));
        }

        float ends[] = {PLAYERS_TOP, PLAYERS_TOP};
        for (auto &block : blocks)
        {
            block.column = blocks.size() > 1 && ends[1] < ends[0] ? 1 : 0;
            auto &end = ends[block.column];
            block.y = end;
            end += (block.title.empty() ? 0.0f : TITLE_HEIGHT) + static_cast<float>(block.players.size()) * (PLAYER_HEIGHT + PLAYER_SPACING) + 6.0f;
        }
        bottom = (std::max)(ends[0], ends[1]);
        return blocks;
    }

    void draw_player(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Player &player, const Gdiplus::RectF &rect)
    {
        constexpr auto RADIUS = 10.0f;
        constexpr auto ICON_SIZE = 40.0f;
        PaintClipped(graphics, rect, RADIUS, [&]
                     { FillGradient(graphics, rect, Shade(player.color, 0.32f), Gdiplus::Color(255, 31, 34, 44), Gdiplus::LinearGradientModeHorizontal); });
        painter.Panel(rect, RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(player.color, 0.55f));
        painter.Icon(player.icon, Gdiplus::RectF(rect.X + 8.0f, rect.Y + (rect.Height - ICON_SIZE) * 0.5f, ICON_SIZE, ICON_SIZE));
        const auto text_x = rect.X + ICON_SIZE + 18.0f;
        const auto max_width = rect.GetRight() - 10.0f - text_x;
        painter.Text(player.name, text_x, rect.Y + 3.0f, 18.0f, WHITE, Align::Left, max_width);
        const auto role_width = player.role.empty() ? 0.0f : painter.Text(player.role, rect.GetRight() - 10.0f, rect.Y + 26.0f, 15.0f, Shade(player.role_color, 1.0f), Align::Right) + 8.0f;
        painter.Text(player.spec, text_x, rect.Y + 26.0f, 15.0f, Shade(player.color, 1.0f), Align::Left, max_width - role_width);
    }

    /* Instead of the list if the roll is for one player */
    void draw_spec(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Player &player, const Gdiplus::RectF &rect)
    {
        constexpr auto RADIUS = 16.0f;
        const auto icon_size = rect.Height - 44.0f;
        const auto icon = Gdiplus::RectF(rect.X + 24.0f, rect.Y + 22.0f, icon_size, icon_size);
        PaintClipped(graphics, rect, RADIUS, [&]
                     {
                          FillGradient(graphics, rect, Shade(player.color, 0.30f), Shade(player.color, 0.10f), Gdiplus::LinearGradientModeHorizontal);
                          auto glow_rect = icon;
                          glow_rect.Inflate(icon_size * 0.45f, icon_size * 0.45f);
                          Gdiplus::GraphicsPath circle;
                          circle.AddEllipse(glow_rect);
                          auto glow = Gdiplus::PathGradientBrush(&circle);
                          glow.SetCenterColor(Shade(player.color, 1.0f, 130));
                          const auto edge = Shade(player.color, 1.0f, 0);
                          auto count = 1;
                          glow.SetSurroundColors(&edge, &count);
                          graphics.FillPath(&glow, &circle); });
        painter.Panel(rect, RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(player.color, 0.8f));
        painter.Icon(player.icon, icon);

        const auto text_x = icon.GetRight() + 24.0f;
        const auto max_width = rect.GetRight() - 16.0f - text_x;
        const auto is_base_class = player.spec == player.profession;
        const auto y = rect.Y + rect.Height * 0.5f - (is_base_class ? 44.0f : 57.0f);
        const auto title_width = painter.Text("PLAY AS", text_x, y, 16.0f, MUTED);
        if (!player.role.empty())
            draw_label(painter, player.role, text_x + title_width + 10.0f, y - 2.0f, player.role_color);
        painter.Text(player.spec, text_x, y + 21.0f, 40.0f, Shade(player.color, 1.0f), Align::Left, max_width);
        if (!is_base_class)
            painter.Text(player.profession, text_x, y + 76.0f, 20.0f, WHITE, Align::Left, max_width, false);
    }

    void draw_roll(Gdiplus::Graphics &graphics, Painter &painter, const BossPictures::Roll &content, const std::vector<Block> &blocks, const float width, const float height)
    {
        constexpr auto ART_WIDTH = 350.0f;
        constexpr auto MAX_ART_HEIGHT = 640.0f;
        constexpr auto LEFT = ART_WIDTH + 14.0f;
        const auto right = width - MARGIN;
        const auto card = Gdiplus::RectF(2.0f, 2.0f, width - 4.0f, height - 4.0f);
        const auto transparent = Gdiplus::Color(0, BACKGROUND.GetR(), BACKGROUND.GetG(), BACKGROUND.GetB());

        painter.Panel(card, CARD_RADIUS, BACKGROUND, BACKGROUND);
        PaintClipped(graphics, card, CARD_RADIUS, [&]
                     {
                          const auto art = Gdiplus::RectF(card.X, card.Y, ART_WIDTH, (std::min)(card.Height, MAX_ART_HEIGHT));
                          draw_art(graphics, painter, content.boss, art);
                          const auto side = Gdiplus::RectF(art.X + art.Width * 0.55f, art.Y, art.Width * 0.45f + 1.0f, art.Height);
                          FillGradient(graphics, side, transparent, BACKGROUND, Gdiplus::LinearGradientModeHorizontal);
                          if (art.Height < card.Height)
                              FillGradient(graphics, Gdiplus::RectF(art.X, art.GetBottom() - 160.0f, art.Width, 161.0f), transparent, BACKGROUND, Gdiplus::LinearGradientModeVertical); });
        painter.Panel(card, CARD_RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(content.accent_color, 0.8f));

        painter.Text("BOSS ROULETTE", LEFT, 22.0f, 16.0f, Shade(content.accent_color, 1.0f));
        painter.Text(content.boss.name, LEFT, 40.0f, 42.0f, WHITE, Align::Left, right - LEFT);
        const auto label_end = draw_label(painter, content.boss.is_strike ? "Strike" : "Raid", LEFT, 104.0f, type_color(content.boss));
        if (!content.mode.empty())
            draw_label(painter, content.mode, label_end + 8.0f, 104.0f, content.mode == "CM" ? CHALLENGE_MODE_COLOR : NORMAL_MODE_COLOR);

        if (blocks.empty())
            draw_spec(graphics, painter, content.players.front(), Gdiplus::RectF(LEFT, PLAYERS_TOP, right - LEFT, height - PLAYERS_TOP - FOOTER_HEIGHT - 4.0f));

        constexpr auto COLUMN_SPACING = 14.0f;
        const auto column_width = blocks.size() > 1 ? (right - LEFT - COLUMN_SPACING) * 0.5f : right - LEFT;
        for (const auto &block : blocks)
        {
            const auto x = LEFT + static_cast<float>(block.column) * (column_width + COLUMN_SPACING);
            auto y = block.y;
            if (!block.title.empty())
            {
                painter.Text(block.title, x + 2.0f, y, 16.0f, MUTED);
                y += TITLE_HEIGHT;
            }
            for (const auto *player : block.players)
            {
                draw_player(graphics, painter, *player, Gdiplus::RectF(x, y, column_width, PLAYER_HEIGHT));
                y += PLAYER_HEIGHT + PLAYER_SPACING;
            }
        }
        painter.Text("GW2 HelperBox++", right, height - 37.0f, 16.0f, MUTED, Align::Right);
    }
}

bool BossPictures::LoadArt(Boss &boss)
{
    const auto file = ART_FILES.find(boss.name);
    return file == ART_FILES.end() ||
           Icons::Load(std::format("boss_{}", file->second), std::format("https://wiki.guildwars2.com/wiki/Special:Redirect/file/{}?width=900", HTTPClient::EncodeUrl(file->second)), boss.art);
}

Texture_t *BossPictures::CardTexture(const std::string &name)
{
    static std::set<std::string> finished; // also if there is no artwork
    static auto last_frame = -1;

    const auto file = ART_FILES.find(name);
    if (file == ART_FILES.end())
        return nullptr;
    const auto card = std::format("card_{}", file->second);
    if (!finished.contains(name))
    {
        if (!std::filesystem::exists(Icons::Path(card)))
        {
            /* only one per frame, as it takes some milliseconds */
            auto boss = Boss{name};
            if (!LoadArt(boss) || last_frame == ImGui::GetFrameCount())
                return nullptr;
            last_frame = ImGui::GetFrameCount();

            auto has_art = false;
            const auto png = Picture::Draw(CARD_WIDTH, CARD_HEIGHT, 1, [&](Gdiplus::Graphics &graphics, Painter &painter)
                                           {
                                               const auto area = Gdiplus::RectF(0.0f, 0.0f, static_cast<float>(CARD_WIDTH), static_cast<float>(CARD_HEIGHT));
                                               has_art = painter.Photo(boss.art, area);
                                               const auto fade = Gdiplus::RectF(0.0f, area.Height * 0.5f, area.Width, area.Height * 0.5f);
                                               FillGradient(graphics, fade, Gdiplus::Color(0, 10, 11, 16), Gdiplus::Color(245, 10, 11, 16), Gdiplus::LinearGradientModeVertical); });
            if (has_art)
                Icons::Save(card, png);
        }
        finished.insert(name);
    }
    return Icons::FromUrl(card, "");
}

bool BossPictures::Copy(const Bounties &content)
{
    return Picture::CopyToClipboard(Picture::Draw(BOUNTIES_WIDTH, BOUNTIES_HEIGHT, Picture::COPY_SCALE, [&content](Gdiplus::Graphics &graphics, Painter &painter)
                                                  { draw_bounties(graphics, painter, content); }));
}

bool BossPictures::Copy(const Preview &content)
{
    const auto height = PREVIEW_TOP + static_cast<float>(content.days.size()) * (DAY_HEIGHT + DAY_SPACING) + 34.0f;
    return Picture::CopyToClipboard(Picture::Draw(PREVIEW_WIDTH, static_cast<int>(height), Picture::COPY_SCALE, [&](Gdiplus::Graphics &graphics, Painter &painter)
                                                  { draw_preview(graphics, painter, content, height); }));
}

bool BossPictures::Copy(const Roll &content)
{
    return Picture::CopyToClipboard(Draw(content, Picture::COPY_SCALE));
}

std::string BossPictures::Draw(const Roll &content, const int scale)
{
    if (content.players.empty())
        return {};

    const auto is_solo = content.players.size() == 1 && content.players.front().name.empty();
    auto bottom = 0.0f;
    const auto blocks = is_solo ? std::vector<Block>{} : arrange(content.players, bottom);
    const auto width = blocks.size() > 1 ? 960 : 800;
    const auto height = (std::max)(400, static_cast<int>(bottom + FOOTER_HEIGHT));
    return Picture::Draw(width, height, scale, [&](Gdiplus::Graphics &graphics, Painter &painter)
                         { draw_roll(graphics, painter, content, blocks, static_cast<float>(width), static_cast<float>(height)); });
}
