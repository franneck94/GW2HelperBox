#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "Picture.h"
#include "RaiderCard.h"
#include "Theme.h"

namespace
{
    constexpr auto WIDTH = static_cast<float>(RaiderCard::WIDTH);
    constexpr auto HEIGHT = static_cast<float>(RaiderCard::HEIGHT);
    constexpr auto MARGIN = 38.0f;
    constexpr auto CONTENT_WIDTH = WIDTH - MARGIN * 2.0f;
    constexpr auto CORNER_RADIUS = 30.0f;
    constexpr auto BORDER = 12.0f;
    constexpr auto SPEC_HEIGHT = 108.0f;
    constexpr auto GROUP_HEIGHT = 66.0f;
    constexpr auto RANKS_HEIGHT = 68.0f;
    constexpr auto MAX_GROUP_COLUMNS = 4;
    constexpr auto FOOTER = HEIGHT - 39.0f;
    const auto LIGHT = Gdiplus::Color(255, 205, 209, 222);

    using Picture::AddRoundedRect;
    using Picture::Align;
    using Picture::FillGradient;
    using Picture::MUTED;
    using Picture::Painter;
    using Picture::PaintClipped;
    using Picture::Shade;
    using Picture::WHITE;

    /* Where the parts start. They are stacked from the bottom, so that the boss gets all the space that is left. */
    struct Layout
    {
        float spec = 0.0f;
        float groups = 0.0f;
        float ranks = 0.0f;
        int group_columns = 1;
    };

    Layout layout_of(const RaiderCard::Content &content)
    {
        const auto count = static_cast<int>(content.groups.size());
        auto layout = Layout{};
        /* as equal as possible, like 3 and 3 instead of 4 and 2 */
        const auto rows = (count + MAX_GROUP_COLUMNS - 1) / MAX_GROUP_COLUMNS;
        layout.group_columns = rows > 0 ? (count + rows - 1) / rows : 1;

        auto y = FOOTER - 11.0f;
        if (!content.category_ranks.empty())
            y -= RANKS_HEIGHT;
        layout.ranks = y;
        y -= 8.0f + GROUP_HEIGHT * static_cast<float>(rows);
        layout.groups = y;
        layout.spec = y - 20.0f - SPEC_HEIGHT;
        return layout;
    }

    /* The border and the labels have the color of the content, the background has the one of the boss. */
    const ImVec4 &background_color(const RaiderCard::Content &content)
    {
        return content.cutout != nullptr ? content.cutout->color : content.color;
    }

    /* A large and quiet pattern behind the texts */
    void draw_pattern(Gdiplus::Graphics &graphics, const RaiderCard::Content &content)
    {
        const auto brush = Gdiplus::SolidBrush(Shade(background_color(content), 1.0f, 22));
        switch (content.design)
        {
        case RaiderCard::Design::Raid:
        {
            constexpr auto RAYS = 18;
            constexpr auto STEP = 360.0f / static_cast<float>(RAYS);
            constexpr auto RADIUS = 800.0f;
            for (auto index = 0; index < RAYS; ++index)
                graphics.FillPie(&brush, Gdiplus::RectF(WIDTH * 0.5f - RADIUS, 250.0f - RADIUS, RADIUS * 2.0f, RADIUS * 2.0f), STEP * static_cast<float>(index), STEP * 0.5f);
            break;
        }
        case RaiderCard::Design::Strike:
        {
            constexpr auto STRIPE = 34.0f;
            constexpr auto SLOPE = 94.0f;
            for (auto y = 300.0f; y < HEIGHT + SLOPE; y += STRIPE * 2.0f)
            {
                const Gdiplus::PointF stripe[] = {{0.0f, y + SLOPE}, {WIDTH, y}, {WIDTH, y + STRIPE}, {0.0f, y + SLOPE + STRIPE}};
                graphics.FillPolygon(&brush, stripe, 4);
            }
            break;
        }
        case RaiderCard::Design::Fractal:
        {
            constexpr auto SIDE = 86.0f;
            constexpr auto ROW = 74.0f;
            auto row = 0;
            for (auto y = 250.0f; y < HEIGHT; y += ROW, ++row)
            {
                for (auto x = row % 2 == 0 ? -SIDE : -SIDE * 0.5f; x < WIDTH; x += SIDE)
                {
                    const Gdiplus::PointF triangle[] = {{x, y + ROW}, {x + SIDE, y + ROW}, {x + SIDE * 0.5f, y}};
                    graphics.FillPolygon(&brush, triangle, 3);
                }
            }
            break;
        }
        }
    }

    /* The boss in front of the pattern, or the whole artwork if the boss cannot be cut out */
    void draw_boss(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        constexpr auto TOP = 168.0f; // below the header
        const auto area_height = layout.spec + 10.0f - TOP;

        const auto center = Gdiplus::PointF(WIDTH * 0.5f, TOP + area_height * 0.45f);
        constexpr auto GLOW_RADIUS = 380.0f;
        Gdiplus::GraphicsPath circle;
        circle.AddEllipse(center.X - GLOW_RADIUS, center.Y - GLOW_RADIUS, GLOW_RADIUS * 2.0f, GLOW_RADIUS * 2.0f);
        Gdiplus::PathGradientBrush glow(&circle);
        glow.SetCenterColor(Shade(background_color(content), 0.90f, 190));
        const auto edge = Shade(background_color(content), 0.90f, 0);
        auto edge_count = 1;
        glow.SetSurroundColors(&edge, &edge_count);
        graphics.FillPath(&glow, &circle);

        if (const auto *cutout = content.cutout; cutout != nullptr)
        {
            const auto width = static_cast<float>(cutout->card_width);
            const auto height = width * static_cast<float>(cutout->height) / static_cast<float>(cutout->width); // the legs of tall bosses are behind the texts
            /* the border of the card hides that the artwork ends in the middle of the boss */
            const auto is_cut_off = cutout->y == 0 && cutout->art.empty();
            const auto y = is_cut_off ? 0.0f : TOP + (std::max)(area_height - height, 0.0f) * 0.5f;
            const auto size = Gdiplus::Size(cutout->art_width, cutout->art_height);
            const auto part = Gdiplus::Rect(cutout->x, cutout->y, cutout->width, cutout->height);
            const auto rect = Gdiplus::RectF((WIDTH - width) * 0.5f, y, width, height);
            const auto is_drawn = cutout->art.empty() ? painter.MaskedPhoto(content.art, size, part, cutout->mask, rect) : painter.MaskedPhoto(cutout->art, size, part, cutout->mask, rect);
            if (is_drawn)
                return;
        }
        painter.Photo(content.art, Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT));
    }

    void draw_background(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        Gdiplus::GraphicsPath card;
        AddRoundedRect(card, Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT), CORNER_RADIUS);
        Gdiplus::LinearGradientBrush border(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(WIDTH, HEIGHT), Shade(content.color, 1.25f), Shade(content.color, 0.4f));
        const Gdiplus::Color border_colors[] = {Shade(content.color, 1.25f), Shade(content.color, 0.5f), Shade(content.color, 1.1f), Shade(content.color, 0.35f)};
        const Gdiplus::REAL border_positions[] = {0.0f, 0.35f, 0.6f, 1.0f};
        border.SetInterpolationColors(border_colors, border_positions, 4);
        graphics.FillPath(&border, &card);

        const auto inner_rect = Gdiplus::RectF(BORDER, BORDER, WIDTH - BORDER * 2.0f, HEIGHT - BORDER * 2.0f);
        constexpr auto INNER_RADIUS = CORNER_RADIUS - BORDER * 0.6f;
        PaintClipped(graphics, inner_rect, INNER_RADIUS, [&]
                     {
                         FillGradient(graphics, inner_rect, Shade(background_color(content), 0.50f), Shade(background_color(content), 0.16f), Gdiplus::LinearGradientModeVertical);
                         draw_pattern(graphics, content);
                         draw_boss(graphics, painter, content, layout);

                         /* dark behind the texts */
                         const auto shadow = [](const BYTE alpha)
                         { return Gdiplus::Color(alpha, 9, 11, 18); };
                         constexpr auto FADE = 130.0f;
                         const auto top = layout.spec - FADE + 40.0f;
                         FillGradient(graphics, Gdiplus::RectF(0.0f, 0.0f, WIDTH, 210.0f), shadow(170), shadow(0), Gdiplus::LinearGradientModeVertical);
                         FillGradient(graphics, Gdiplus::RectF(0.0f, top, WIDTH, FADE), shadow(0), shadow(205), Gdiplus::LinearGradientModeVertical);
                         FillGradient(graphics, Gdiplus::RectF(0.0f, top + FADE, WIDTH, HEIGHT - top - FADE), shadow(205), shadow(235), Gdiplus::LinearGradientModeVertical); });

        Gdiplus::GraphicsPath inner;
        AddRoundedRect(inner, inner_rect, INNER_RADIUS);
        const auto line = Gdiplus::Pen(Gdiplus::Color(120, 0, 0, 0), 2.0f);
        graphics.DrawPath(&line, &inner);
    }

    void draw_header(Painter &painter, const RaiderCard::Content &content)
    {
        constexpr auto BADGE_SIZE = 92.0f;
        const auto has_rank = !content.rank.value.empty();
        constexpr auto RIGHT = WIDTH - MARGIN;
        const auto name_width = CONTENT_WIDTH - (has_rank ? BADGE_SIZE + 16.0f : 0.0f);

        const auto digits = content.account.rfind('.');
        painter.Text(content.account.substr(0, digits), MARGIN, 30.0f, 46.0f, WHITE, Align::Left, name_width);
        if (digits != std::string::npos)
            painter.Text(content.account.substr(digits), MARGIN + 2.0f, 86.0f, 22.0f, MUTED, Align::Left, 0.0f, false);

        constexpr auto TITLE_SIZE = 21.0f;
        const auto title = Gdiplus::RectF(MARGIN, 124.0f, painter.Width(content.title, TITLE_SIZE) + 28.0f, 35.0f);
        painter.Panel(title, 10.0f, Shade(content.color, 0.95f, 235), Shade(content.color, 1.2f));
        painter.Text(content.title, title.X + 14.0f, title.Y + 2.5f, TITLE_SIZE, WHITE);
        if (!content.place.empty())
        {
            constexpr auto PLACE_SIZE = 17.0f;
            const auto place = Gdiplus::RectF(title.GetRight() + 10.0f, title.Y, painter.Width(content.place, PLACE_SIZE) + 24.0f, title.Height);
            painter.Panel(place, 10.0f, Gdiplus::Color(215, 14, 15, 21), Shade(Theme::GOLD_COLOR, 0.8f));
            painter.Text(content.place, place.X + 12.0f, place.Y + 5.5f, PLACE_SIZE, Shade(Theme::GOLD_COLOR, 1.05f));
        }
        if (!has_rank)
            return;

        const auto badge = Gdiplus::RectF(RIGHT - BADGE_SIZE, 34.0f, BADGE_SIZE, BADGE_SIZE);
        const auto center = badge.X + BADGE_SIZE * 0.5f;
        painter.Panel(badge, 18.0f, Gdiplus::Color(215, 14, 15, 21), Shade(content.rank.color, 1.0f));
        painter.Text(content.rank.value, center, badge.Y + 5.0f, 44.0f, Shade(content.rank.color, 1.1f), Align::Center, BADGE_SIZE - 14.0f);
        painter.Text(content.rank.label, center, badge.Y + 63.0f, 15.0f, MUTED, Align::Center, BADGE_SIZE - 10.0f);
    }

    void draw_spec(Painter &painter, const RaiderCard::Content &content, const float y)
    {
        painter.Icon(content.spec_icon, Gdiplus::RectF(MARGIN - 4.0f, y, SPEC_HEIGHT, SPEC_HEIGHT));
        const auto x = MARGIN + SPEC_HEIGHT + 14.0f;
        const auto width = WIDTH - MARGIN - x;
        painter.Text(content.spec, x, y + 4.0f, 52.0f, WHITE, Align::Left, width);
        painter.Text(content.spec_details, x + 2.0f, y + 68.0f, 25.0f, LIGHT, Align::Left, width, false);
    }

    /* One segment for each boss */
    void draw_groups(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        constexpr auto GROUP_SPACING = 18.0f;
        constexpr auto SEGMENT_SPACING = 4.0f;
        constexpr auto SEGMENT_HEIGHT = 7.0f;
        constexpr auto VALUE_SIZE = 31.0f;
        constexpr auto LABEL_SIZE = 21.0f;
        const auto columns = static_cast<float>(layout.group_columns);
        const auto width = (CONTENT_WIDTH - GROUP_SPACING * (columns - 1.0f)) / columns;
        const auto open = Gdiplus::SolidBrush(Gdiplus::Color(255, 66, 70, 86));
        for (auto index = 0; index < static_cast<int>(content.groups.size()); ++index)
        {
            const auto &group = content.groups[index];
            const auto x = MARGIN + static_cast<float>(index % layout.group_columns) * (width + GROUP_SPACING);
            const auto y = layout.groups + static_cast<float>(index / layout.group_columns) * GROUP_HEIGHT;
            const auto is_started = group.done > 0;
            const auto value_width = painter.Text(is_started ? group.value : "-", x + width, y, VALUE_SIZE, is_started ? WHITE : MUTED, Align::Right, width * 0.6f);
            painter.Text(group.label, x, y + 8.0f, LABEL_SIZE, Shade(group.color, 1.15f), Align::Left, width - value_width - 8.0f);

            const auto bosses = static_cast<float>((std::max)(group.count, 1));
            const auto segment = (width - SEGMENT_SPACING * (bosses - 1.0f)) / bosses;
            const auto done = Gdiplus::SolidBrush(Shade(group.color, 1.1f));
            for (auto boss = 0; boss < group.count; ++boss)
                graphics.FillRectangle(boss < group.done ? &done : &open, Gdiplus::RectF(x + (segment + SEGMENT_SPACING) * static_cast<float>(boss), y + 43.0f, segment, SEGMENT_HEIGHT));
        }
    }

    void draw_category_ranks(Painter &painter, const RaiderCard::Content &content, const float y)
    {
        constexpr auto TILE_SPACING = 10.0f;
        if (content.category_ranks.empty())
            return;
        const auto count = static_cast<float>(content.category_ranks.size());
        const auto width = (CONTENT_WIDTH - TILE_SPACING * (count - 1.0f)) / count;
        auto x = MARGIN;
        for (const auto &[label, value, color] : content.category_ranks)
        {
            painter.Panel(Gdiplus::RectF(x, y, width, RANKS_HEIGHT), 12.0f, Gdiplus::Color(190, 28, 31, 43), Shade(color, 0.6f));
            painter.Text(value, x + width * 0.5f, y + 1.0f, 34.0f, Shade(color, 1.05f), Align::Center, width - 12.0f);
            painter.Text(label, x + width * 0.5f, y + 42.0f, 17.0f, LIGHT, Align::Center, width - 10.0f, false);
            x += width + TILE_SPACING;
        }
    }
}

std::string RaiderCard::Draw(const Content &content, const int scale)
{
    return Picture::Draw(WIDTH, HEIGHT, scale, [&content](Gdiplus::Graphics &graphics, Painter &painter)
                         {
                             const auto layout = layout_of(content);
                             draw_background(graphics, painter, content, layout);
                             draw_header(painter, content);
                             draw_spec(painter, content, layout.spec);
                             draw_groups(graphics, painter, content, layout);
                             draw_category_ranks(painter, content, layout.ranks);
                             painter.Text("GW2 HelperBox++", MARGIN, FOOTER, 15.0f, MUTED);
                             painter.Text("Data: gw2wingman.nevermindcreations.de", ::WIDTH - MARGIN, FOOTER, 15.0f, MUTED, Align::Right, 0.0f, false); });
}

bool RaiderCard::Copy(const Content &content)
{
    return Picture::CopyToClipboard(Draw(content, Picture::COPY_SCALE));
}
