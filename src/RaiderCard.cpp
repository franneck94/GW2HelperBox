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
    constexpr auto ART_HEIGHT = 360.0f;
    constexpr auto SPACING = 12.0f;

    using Picture::AddRoundedRect;
    using Picture::Align;
    using Picture::FillGradient;
    using Picture::MUTED;
    using Picture::Painter;
    using Picture::PaintClipped;
    using Picture::Shade;
    using Picture::WHITE;

    /* The lower border of the artwork: a shield for raids, a slash for strikes, and shards for fractals */
    std::vector<Gdiplus::PointF> art_edge(const RaiderCard::Design design)
    {
        switch (design)
        {
        case RaiderCard::Design::Raid:
            return {{0.0f, 292.0f}, {WIDTH * 0.5f, 336.0f}, {WIDTH, 292.0f}};
        case RaiderCard::Design::Strike:
            return {{0.0f, 344.0f}, {WIDTH, 250.0f}};
        default:
            return {{0.0f, 322.0f}, {62.0f, 286.0f}, {128.0f, 334.0f}, {214.0f, 284.0f}, {286.0f, 330.0f}, {352.0f, 272.0f}, {438.0f, 326.0f}, {506.0f, 262.0f}, {WIDTH, 316.0f}};
        }
    }

    /* A large and quiet pattern behind the texts */
    void draw_pattern(Gdiplus::Graphics &graphics, const RaiderCard::Content &content)
    {
        const auto brush = Gdiplus::SolidBrush(Shade(content.color, 1.0f, 18));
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
            /* parallel to the edge of the artwork */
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

    void draw_art(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content)
    {
        const auto edge = art_edge(content.design);
        auto outline = edge;
        outline.emplace_back(WIDTH, 0.0f);
        outline.emplace_back(0.0f, 0.0f);
        Gdiplus::GraphicsPath path;
        path.AddPolygon(outline.data(), static_cast<INT>(outline.size()));

        const auto state = graphics.Save();
        graphics.SetClip(&path, Gdiplus::CombineModeIntersect);
        const auto area = Gdiplus::RectF(0.0f, 0.0f, WIDTH, ART_HEIGHT);
        if (!painter.Photo(content.art, area))
            FillGradient(graphics, area, Shade(content.color, 0.6f), Shade(content.color, 0.2f), Gdiplus::LinearGradientModeVertical);
        const auto tint = Gdiplus::SolidBrush(Shade(content.color, 0.5f, 50));
        graphics.FillRectangle(&tint, area);
        /* dark at the top for the name */
        FillGradient(graphics, Gdiplus::RectF(0.0f, 0.0f, WIDTH, 200.0f), Gdiplus::Color(215, 10, 11, 16), Gdiplus::Color(0, 10, 11, 16), Gdiplus::LinearGradientModeVertical);
        FillGradient(graphics, Gdiplus::RectF(0.0f, 200.0f, WIDTH, ART_HEIGHT - 200.0f), Gdiplus::Color(0, 10, 11, 16), Gdiplus::Color(190, 10, 11, 16), Gdiplus::LinearGradientModeVertical);
        graphics.Restore(state);

        for (const auto &[width, alpha] : {std::pair{16.0f, 45}, std::pair{9.0f, 80}, std::pair{4.0f, 255}})
        {
            auto pen = Gdiplus::Pen(Shade(content.color, 1.0f, alpha), width);
            pen.SetLineJoin(Gdiplus::LineJoinMiter);
            graphics.DrawLines(&pen, edge.data(), static_cast<INT>(edge.size()));
        }
    }

    void draw_background(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content)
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
                         FillGradient(graphics, inner_rect, Shade(content.color, 0.30f), Gdiplus::Color(255, 14, 15, 21), Gdiplus::LinearGradientModeVertical);
                         draw_pattern(graphics, content);
                         draw_art(graphics, painter, content); });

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

    void draw_spec(Painter &painter, const RaiderCard::Content &content)
    {
        constexpr auto EMBLEM_SIZE = 104.0f;
        const auto emblem = Gdiplus::RectF(MARGIN, 304.0f, EMBLEM_SIZE, EMBLEM_SIZE);
        painter.Panel(emblem, 24.0f, Gdiplus::Color(240, 14, 15, 21), Shade(content.color, 1.1f));
        painter.Icon(content.spec_icon, Gdiplus::RectF(emblem.X + 12.0f, emblem.Y + 12.0f, EMBLEM_SIZE - 24.0f, EMBLEM_SIZE - 24.0f));

        const auto x = emblem.GetRight() + 18.0f;
        const auto width = WIDTH - MARGIN - x;
        painter.Text(content.spec, x, 343.0f, 36.0f, WHITE, Align::Left, width);
        painter.Text(content.spec_details, x + 1.0f, 387.0f, 17.0f, MUTED, Align::Left, width, false);
    }

    /* All of these return where the next part starts. */
    float draw_rows(Painter &painter, const RaiderCard::Content &content, float y)
    {
        constexpr auto ROW_HEIGHT = 92.0f;
        constexpr auto ICON_SIZE = 64.0f;
        constexpr auto RIGHT = WIDTH - MARGIN;
        for (const auto &row : content.rows)
        {
            painter.Panel(Gdiplus::RectF(MARGIN, y, CONTENT_WIDTH, ROW_HEIGHT), 14.0f, Gdiplus::Color(170, 34, 37, 49), Shade(content.color, 0.6f, 160));
            painter.Icon(row.icon, Gdiplus::RectF(MARGIN + 14.0f, y + (ROW_HEIGHT - ICON_SIZE) * 0.5f, ICON_SIZE, ICON_SIZE), 8.0f);
            const auto value_width = painter.Text(row.value, RIGHT - 18.0f, y + 20.0f, 38.0f, WHITE, Align::Right);
            const auto text_x = MARGIN + ICON_SIZE + 30.0f;
            const auto text_width = RIGHT - 18.0f - value_width - 14.0f - text_x;
            painter.Text(row.label, text_x, y + 9.0f, 14.0f, Shade(content.color, 1.1f), Align::Left, text_width);
            painter.Text(row.title, text_x, y + 26.0f, 25.0f, WHITE, Align::Left, text_width);
            painter.Text(row.subtitle, text_x, y + 60.0f, 16.0f, MUTED, Align::Left, text_width, false);
            y += ROW_HEIGHT + SPACING;
        }
        return y;
    }

    /* One segment for each boss */
    float draw_groups(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const float y)
    {
        constexpr auto TILE_HEIGHT = 76.0f;
        constexpr auto TILE_SPACING = 8.0f;
        if (content.groups.empty())
            return y;
        const auto count = static_cast<float>(content.groups.size());
        const auto width = (CONTENT_WIDTH - TILE_SPACING * (count - 1.0f)) / count;
        auto x = MARGIN;
        for (const auto &group : content.groups)
        {
            const auto is_started = group.done > 0;
            const auto center = x + width * 0.5f;
            painter.Panel(Gdiplus::RectF(x, y, width, TILE_HEIGHT), 11.0f, Shade(group.color, is_started ? 0.30f : 0.12f, 235), Shade(group.color, is_started ? 0.85f : 0.35f));
            painter.Text(group.label, center, y + 6.0f, 16.0f, Shade(group.color, is_started ? 1.1f : 0.6f), Align::Center, width - 10.0f);
            painter.Text(is_started ? group.value : "-", center, y + 27.0f, 21.0f, is_started ? WHITE : MUTED, Align::Center, width - 10.0f);

            constexpr auto GAP = 3.0f;
            const auto bosses = static_cast<float>((std::max)(group.count, 1));
            const auto segment = (width - 16.0f - GAP * (bosses - 1.0f)) / bosses;
            const auto done = Gdiplus::SolidBrush(Shade(group.color, 1.1f));
            const auto open = Gdiplus::SolidBrush(Gdiplus::Color(255, 52, 55, 68));
            for (auto index = 0; index < group.count; ++index)
                graphics.FillRectangle(index < group.done ? &done : &open, Gdiplus::RectF(x + 8.0f + (segment + GAP) * static_cast<float>(index), y + TILE_HEIGHT - 14.0f, segment, 6.0f));
            x += width + TILE_SPACING;
        }
        return y + TILE_HEIGHT + SPACING;
    }

    void draw_category_ranks(Painter &painter, const RaiderCard::Content &content, const float y)
    {
        constexpr auto TILE_SPACING = 10.0f;
        constexpr auto TILE_HEIGHT = 72.0f;
        if (content.category_ranks.empty())
            return;
        const auto count = static_cast<float>(content.category_ranks.size());
        const auto width = (CONTENT_WIDTH - TILE_SPACING * (count - 1.0f)) / count;
        auto x = MARGIN;
        for (const auto &[label, value, color] : content.category_ranks)
        {
            painter.Panel(Gdiplus::RectF(x, y, width, TILE_HEIGHT), 12.0f, Shade(color, 0.22f, 235), Shade(color, 0.8f, 110));
            painter.Text(value, x + width * 0.5f, y + 4.0f, 32.0f, Shade(color, 1.05f), Align::Center, width - 12.0f);
            painter.Text(label, x + width * 0.5f, y + 45.0f, 15.0f, MUTED, Align::Center, width - 10.0f, false);
            x += width + TILE_SPACING;
        }
    }
}

std::string RaiderCard::Draw(const Content &content, const int scale)
{
    return Picture::Draw(WIDTH, HEIGHT, scale, [&content](Gdiplus::Graphics &graphics, Painter &painter)
                         {
                             draw_background(graphics, painter, content);
                             draw_header(painter, content);
                             draw_spec(painter, content);
                             auto y = draw_rows(painter, content, 426.0f);
                             y = draw_groups(graphics, painter, content, y);
                             draw_category_ranks(painter, content, y);
                             constexpr auto FOOTER = ::HEIGHT - 42.0f;
                             painter.Text("GW2 HelperBox++", MARGIN, FOOTER, 15.0f, MUTED);
                             painter.Text("Data: gw2wingman.nevermindcreations.de", ::WIDTH - MARGIN, FOOTER, 15.0f, MUTED, Align::Right, 0.0f, false); });
}

bool RaiderCard::Copy(const Content &content)
{
    return Picture::CopyToClipboard(Draw(content, Picture::COPY_SCALE));
}
