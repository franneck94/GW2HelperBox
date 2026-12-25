#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "Picture.h"
#include "RaiderCard.h"

namespace
{
    constexpr auto MARGIN = 38.0f;
    constexpr auto CORNER_RADIUS = 30.0f;

    using Picture::AddRoundedRect;
    using Picture::Align;
    using Picture::MUTED;
    using Picture::Painter;
    using Picture::Shade;
    using Picture::WHITE;

    void draw_background(Gdiplus::Graphics &graphics, const RaiderCard::Content &content)
    {
        constexpr auto WIDTH = static_cast<float>(RaiderCard::WIDTH);
        constexpr auto HEIGHT = static_cast<float>(RaiderCard::HEIGHT);
        Gdiplus::GraphicsPath card;
        AddRoundedRect(card, Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT), CORNER_RADIUS);

        const auto &border_color = content.rank.value.empty() ? content.spec_color : content.rank.color;
        Gdiplus::LinearGradientBrush border(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(WIDTH, HEIGHT), Shade(border_color, 1.25f), Shade(border_color, 0.4f));
        const Gdiplus::Color border_colors[] = {Shade(border_color, 1.25f), Shade(border_color, 0.5f), Shade(border_color, 1.1f), Shade(border_color, 0.35f)};
        const Gdiplus::REAL border_positions[] = {0.0f, 0.35f, 0.6f, 1.0f};
        border.SetInterpolationColors(border_colors, border_positions, 4);
        graphics.FillPath(&border, &card);

        constexpr auto BORDER = 12.0f;
        const auto inner_rect = Gdiplus::RectF(BORDER, BORDER, WIDTH - BORDER * 2.0f, HEIGHT - BORDER * 2.0f);
        Gdiplus::GraphicsPath inner;
        AddRoundedRect(inner, inner_rect, CORNER_RADIUS - BORDER * 0.6f);
        const auto background = Gdiplus::LinearGradientBrush(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(0.0f, HEIGHT), Shade(content.spec_color, 0.42f), Gdiplus::Color(255, 14, 15, 21));
        graphics.FillPath(&background, &inner);

        /* rays and a glow behind the icon */
        const auto state = graphics.Save();
        graphics.SetClip(&inner, Gdiplus::CombineModeIntersect);
        const auto center = Gdiplus::PointF(WIDTH * 0.5f, 262.0f);
        constexpr auto RAYS = 18;
        const auto ray = Gdiplus::SolidBrush(Shade(content.spec_color, 1.0f, 26));
        for (auto index = 0; index < RAYS; ++index)
        {
            constexpr auto STEP = 360.0f / static_cast<float>(RAYS);
            graphics.FillPie(&ray, Gdiplus::RectF(center.X - 700.0f, center.Y - 700.0f, 1400.0f, 1400.0f), STEP * static_cast<float>(index), STEP * 0.5f);
        }
        Gdiplus::GraphicsPath glow_path;
        glow_path.AddEllipse(Gdiplus::RectF(center.X - 230.0f, center.Y - 230.0f, 460.0f, 460.0f));
        Gdiplus::PathGradientBrush glow(&glow_path);
        glow.SetCenterColor(Shade(content.spec_color, 1.0f, 150));
        const Gdiplus::Color glow_edge[] = {Shade(content.spec_color, 1.0f, 0)};
        auto edge_count = 1;
        glow.SetSurroundColors(glow_edge, &edge_count);
        graphics.FillPath(&glow, &glow_path);

        /* the lower part has to be calm for the texts */
        const auto fade_rect = Gdiplus::RectF(0.0f, 330.0f, WIDTH, HEIGHT - 330.0f);
        const auto fade = Gdiplus::LinearGradientBrush(Gdiplus::PointF(0.0f, 329.0f), Gdiplus::PointF(0.0f, 520.0f), Gdiplus::Color(0, 14, 15, 21), Gdiplus::Color(225, 14, 15, 21));
        graphics.FillRectangle(&fade, Gdiplus::RectF(fade_rect.X, fade_rect.Y, fade_rect.Width, 190.0f));
        const auto calm = Gdiplus::SolidBrush(Gdiplus::Color(225, 14, 15, 21));
        graphics.FillRectangle(&calm, Gdiplus::RectF(0.0f, 520.0f, WIDTH, HEIGHT - 520.0f));
        graphics.Restore(state);

        const auto line = Gdiplus::Pen(Gdiplus::Color(120, 0, 0, 0), 2.0f);
        graphics.DrawPath(&line, &inner);
    }

    void draw_header(Painter &painter, const RaiderCard::Content &content)
    {
        constexpr auto BADGE_SIZE = 92.0f;
        const auto has_rank = !content.rank.value.empty();
        const auto right = static_cast<float>(RaiderCard::WIDTH) - MARGIN;
        const auto name_width = right - MARGIN - (has_rank ? BADGE_SIZE + 16.0f : 0.0f);

        const auto digits = content.account.rfind('.');
        painter.Text(content.account.substr(0, digits), MARGIN, 32.0f, 46.0f, WHITE, Align::Left, name_width);
        if (digits != std::string::npos)
            painter.Text(content.account.substr(digits), MARGIN + 2.0f, 88.0f, 22.0f, MUTED, Align::Left, 0.0f, false);
        if (!has_rank)
            return;

        const auto badge = Gdiplus::RectF(right - BADGE_SIZE, 34.0f, BADGE_SIZE, BADGE_SIZE);
        const auto center = badge.X + BADGE_SIZE * 0.5f;
        painter.Panel(badge, 18.0f, Gdiplus::Color(215, 14, 15, 21), Shade(content.rank.color, 1.0f));
        painter.Text(content.rank.value, center, badge.Y + 5.0f, 44.0f, Shade(content.rank.color, 1.1f), Align::Center, BADGE_SIZE - 14.0f);
        painter.Text(content.rank.label, center, badge.Y + 63.0f, 15.0f, MUTED, Align::Center, BADGE_SIZE - 10.0f);
    }

    void draw_rows(Painter &painter, const RaiderCard::Content &content)
    {
        constexpr auto ROW_HEIGHT = 92.0f;
        constexpr auto ICON_SIZE = 64.0f;
        const auto right = static_cast<float>(RaiderCard::WIDTH) - MARGIN;
        auto y = 470.0f;
        for (const auto &row : content.rows)
        {
            painter.Panel(Gdiplus::RectF(MARGIN, y, right - MARGIN, ROW_HEIGHT), 14.0f, Gdiplus::Color(150, 40, 43, 56), Shade(content.spec_color, 0.6f, 160));
            painter.Icon(row.icon, Gdiplus::RectF(MARGIN + 14.0f, y + (ROW_HEIGHT - ICON_SIZE) * 0.5f, ICON_SIZE, ICON_SIZE), 8.0f);
            const auto value_width = painter.Text(row.value, right - 18.0f, y + 20.0f, 38.0f, WHITE, Align::Right);
            const auto text_x = MARGIN + ICON_SIZE + 30.0f;
            const auto text_width = right - 18.0f - value_width - 14.0f - text_x;
            painter.Text(row.label, text_x, y + 9.0f, 14.0f, Shade(content.spec_color, 1.1f), Align::Left, text_width);
            painter.Text(row.title, text_x, y + 26.0f, 25.0f, WHITE, Align::Left, text_width);
            painter.Text(row.subtitle, text_x, y + 60.0f, 16.0f, MUTED, Align::Left, text_width, false);
            y += ROW_HEIGHT + 12.0f;
        }
    }

    void draw_category_ranks(Painter &painter, const RaiderCard::Content &content)
    {
        if (content.category_ranks.empty())
            return;
        constexpr auto SPACING = 10.0f;
        constexpr auto TILE_HEIGHT = 72.0f;
        const auto count = static_cast<float>(content.category_ranks.size());
        const auto width = (static_cast<float>(RaiderCard::WIDTH) - MARGIN * 2.0f - SPACING * (count - 1.0f)) / count;
        auto x = MARGIN;
        for (const auto &[label, value, color] : content.category_ranks)
        {
            painter.Panel(Gdiplus::RectF(x, 684.0f, width, TILE_HEIGHT), 12.0f, Shade(color, 0.9f, 32), Shade(color, 0.8f, 110));
            painter.Text(value, x + width * 0.5f, 688.0f, 32.0f, Shade(color, 1.05f), Align::Center, width - 12.0f);
            painter.Text(label, x + width * 0.5f, 729.0f, 15.0f, MUTED, Align::Center, width - 10.0f, false);
            x += width + SPACING;
        }
    }

}

std::string RaiderCard::Draw(const Content &content, const int scale)
{
    return Picture::Draw(WIDTH, HEIGHT, scale, [&content](Gdiplus::Graphics &graphics, Painter &painter)
                         {
                             draw_background(graphics, content);
                             draw_header(painter, content);

                             constexpr auto CENTER = static_cast<float>(WIDTH) * 0.5f;
                             painter.Icon(content.spec_icon, Gdiplus::RectF(CENTER - 115.0f, 147.0f, 230.0f, 230.0f));
                             painter.Text(content.spec, CENTER, 384.0f, 42.0f, WHITE, Align::Center, static_cast<float>(WIDTH) - MARGIN * 2.0f);
                             painter.Text(content.spec_details, CENTER, 439.0f, 18.0f, MUTED, Align::Center, static_cast<float>(WIDTH) - MARGIN * 2.0f, false);

                             draw_rows(painter, content);
                             draw_category_ranks(painter, content);
                             painter.Text("GW2 HelperBox++", MARGIN, 780.0f, 15.0f, MUTED);
                             painter.Text("Data: gw2wingman.nevermindcreations.de", static_cast<float>(WIDTH) - MARGIN, 780.0f, 15.0f, MUTED, Align::Right, 0.0f, false); });
}

bool RaiderCard::Copy(const Content &content)
{
    return Picture::CopyToClipboard(Draw(content, Picture::COPY_SCALE));
}
