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
    /* The frame of the prepared cards, which stays visible: its width and the radius of its corners */
    constexpr auto PICTURE_FRAME = WIDTH * 34.0f / 1664.0f;
    constexpr auto PICTURE_RADIUS = 35.0f;
    constexpr auto PICTURE_INNER_RADIUS = 21.0f;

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

        auto y = FOOTER - 13.0f;
        if (!content.category_ranks.empty())
            y -= RANKS_HEIGHT;
        layout.ranks = y;
        y -= 8.0f + GROUP_HEIGHT * static_cast<float>(rows);
        layout.groups = y;
        layout.spec = y - 20.0f - SPEC_HEIGHT;
        return layout;
    }

    /* The border shows how good the player is. */
    const ImVec4 &border_color(const RaiderCard::Content &content)
    {
        return content.rank.value.empty() ? content.color : content.rank.color;
    }

    const ImVec4 &background_color(const RaiderCard::Content &content)
    {
        return content.cutout != nullptr ? content.cutout->color : content.color;
    }

    /* The background color of the card with another hue (0 to 1) and brightness */
    Gdiplus::Color tone(const RaiderCard::Content &content, const float hue_offset, const float brightness, const int alpha = 255)
    {
        const auto &color = background_color(content);
        auto hue = 0.0f;
        auto saturation = 0.0f;
        auto value = 0.0f;
        ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, hue, saturation, value);
        hue += hue_offset;
        auto result = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        ImGui::ColorConvertHSVtoRGB(hue - std::floor(hue), (std::min)(saturation * 1.35f, 0.88f), brightness, result.x, result.y, result.z);
        return Shade(result, 1.0f, alpha);
    }

    /* The color of the background, but bright enough to read a text in it. Blue looks darker than other colors. */
    ImVec4 title_color(const RaiderCard::Content &content)
    {
        constexpr auto MIN_LUMINANCE = 0.55f;
        const auto &color = background_color(content);
        const auto luminance = color.x * 0.30f + color.y * 0.59f + color.z * 0.11f;
        const auto white = luminance < MIN_LUMINANCE ? (MIN_LUMINANCE - luminance) / (1.0f - luminance) : 0.0f;
        return ImVec4(color.x + (1.0f - color.x) * white, color.y + (1.0f - color.y) * white, color.z + (1.0f - color.z) * white, 1.0f);
    }

    /* Two similar colors with large and quiet waves */
    void draw_waves(Gdiplus::Graphics &graphics, const RaiderCard::Content &content)
    {
        constexpr auto LEFT_HUE = -0.07f;
        constexpr auto RIGHT_HUE = 0.03f;
        const auto area = Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT);
        auto gradient = Gdiplus::LinearGradientBrush(Gdiplus::PointF(0.0f, HEIGHT * 0.25f), Gdiplus::PointF(WIDTH, HEIGHT * 0.45f), tone(content, LEFT_HUE, 0.38f), tone(content, RIGHT_HUE, 0.42f));
        gradient.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // it would start again in the corners
        graphics.FillRectangle(&gradient, area);

        struct Wave
        {
            Gdiplus::PointF start;
            Gdiplus::PointF first_control;
            Gdiplus::PointF second_control;
            Gdiplus::PointF end;
            Gdiplus::Color color;
        };
        const Wave waves[] = {
            {{0.0f, 385.0f}, {170.0f, 370.0f}, {170.0f, 230.0f}, {WIDTH, 60.0f}, tone(content, RIGHT_HUE, 0.55f, 55)},
            {{0.0f, 470.0f}, {250.0f, 420.0f}, {330.0f, 250.0f}, {WIDTH, 235.0f}, tone(content, LEFT_HUE, 0.20f, 95)},
            {{0.0f, 540.0f}, {180.0f, 330.0f}, {390.0f, 560.0f}, {WIDTH, 330.0f}, tone(content, RIGHT_HUE, 0.50f, 60)},
        };
        for (const auto &wave : waves)
        {
            Gdiplus::GraphicsPath path;
            path.AddBezier(wave.start, wave.first_control, wave.second_control, wave.end);
            path.AddLine(wave.end, Gdiplus::PointF(WIDTH, HEIGHT));
            path.AddLine(Gdiplus::PointF(WIDTH, HEIGHT), Gdiplus::PointF(0.0f, HEIGHT));
            path.CloseFigure();
            const auto brush = Gdiplus::SolidBrush(wave.color);
            graphics.FillPath(&brush, &path);
        }
    }

    /* The boss in front of the waves, or the whole artwork if the boss cannot be cut out */
    void draw_boss(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        constexpr auto TOP = 50.0f; // next to the name
        const auto area_height = layout.spec + 10.0f - TOP;

        const auto center = Gdiplus::PointF(WIDTH * 0.5f, TOP + area_height * 0.45f);
        constexpr auto GLOW_RADIUS = 330.0f;
        Gdiplus::GraphicsPath circle;
        circle.AddEllipse(center.X - GLOW_RADIUS, center.Y - GLOW_RADIUS, GLOW_RADIUS * 2.0f, GLOW_RADIUS * 2.0f);
        Gdiplus::PathGradientBrush glow(&circle);
        glow.SetCenterColor(Shade(background_color(content), 0.75f, 95));
        const auto edge = Shade(background_color(content), 0.75f, 0);
        auto edge_count = 1;
        glow.SetSurroundColors(&edge, &edge_count);
        graphics.FillPath(&glow, &circle);

        if (const auto *cutout = content.cutout; cutout != nullptr)
        {
            const auto width = static_cast<float>(cutout->card_width);
            const auto height = width * static_cast<float>(cutout->height) / static_cast<float>(cutout->width); // the legs of tall bosses are behind the texts
            /* the border of the card hides that the artwork ends in the middle of the boss */
            const auto is_cut_off = cutout->y == 0 && cutout->art.empty();
            const auto y = is_cut_off ? 0.0f : TOP + (std::max)(area_height - height, 0.0f) * 0.7f;
            const auto offset = std::clamp((WIDTH - width) * 0.5f, 0.0f, 22.0f); // more space for the names on the left
            const auto size = Gdiplus::Size(cutout->art_width, cutout->art_height);
            const auto part = Gdiplus::Rect(cutout->x, cutout->y, cutout->width, cutout->height);
            const auto rect = Gdiplus::RectF((WIDTH - width) * 0.5f + offset, y, width, height);
            const auto is_drawn = cutout->art.empty() ? painter.MaskedPhoto(content.art, size, part, cutout->mask, rect) : painter.MaskedPhoto(cutout->art, size, part, cutout->mask, rect);
            if (is_drawn)
                return;
        }
        painter.Photo(content.art, Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT));
    }

    /* Black behind the name at the top, and behind the stats in the lower part */
    void black_out(Gdiplus::Graphics &graphics, const Layout &layout)
    {
        const auto black = [](const BYTE alpha)
        { return Gdiplus::Color(alpha, 0, 0, 0); };
        constexpr auto FADE = 140.0f;
        const auto top = layout.spec - 90.0f;
        FillGradient(graphics, Gdiplus::RectF(0.0f, 0.0f, WIDTH, 230.0f), black(140), black(0), Gdiplus::LinearGradientModeVertical);
        FillGradient(graphics, Gdiplus::RectF(0.0f, top, WIDTH, FADE), black(0), black(215), Gdiplus::LinearGradientModeVertical);
        FillGradient(graphics, Gdiplus::RectF(0.0f, top + FADE, WIDTH, HEIGHT - top - FADE), black(215), black(248), Gdiplus::LinearGradientModeVertical);
    }

    /* The whole prepared card with its own frame, only darkened inside of it. Returns false without one. */
    bool draw_prepared(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        if (content.picture.empty())
            return false;
        auto is_drawn = false;
        const auto card = Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT);
        PaintClipped(graphics, card, PICTURE_RADIUS, [&] // the corners around the frame are not part of the card
                     { is_drawn = painter.Photo(content.picture, card); });
        if (is_drawn)
        {
            const auto inside = Gdiplus::RectF(PICTURE_FRAME, PICTURE_FRAME, WIDTH - PICTURE_FRAME * 2.0f, HEIGHT - PICTURE_FRAME * 2.0f);
            PaintClipped(graphics, inside, PICTURE_INNER_RADIUS, [&]
                         { black_out(graphics, layout); });
        }
        return is_drawn;
    }

    void draw_background(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        if (draw_prepared(graphics, painter, content, layout))
            return;

        Gdiplus::GraphicsPath card;
        AddRoundedRect(card, Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT), CORNER_RADIUS);
        Gdiplus::LinearGradientBrush border(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(WIDTH, HEIGHT), Shade(border_color(content), 1.25f), Shade(border_color(content), 0.4f));
        const Gdiplus::Color border_colors[] = {Shade(border_color(content), 1.25f), Shade(border_color(content), 0.5f), Shade(border_color(content), 1.1f), Shade(border_color(content), 0.35f)};
        const Gdiplus::REAL border_positions[] = {0.0f, 0.35f, 0.6f, 1.0f};
        border.SetInterpolationColors(border_colors, border_positions, 4);
        graphics.FillPath(&border, &card);

        const auto inner_rect = Gdiplus::RectF(BORDER, BORDER, WIDTH - BORDER * 2.0f, HEIGHT - BORDER * 2.0f);
        constexpr auto INNER_RADIUS = CORNER_RADIUS - BORDER * 0.6f;
        PaintClipped(graphics, inner_rect, INNER_RADIUS, [&]
                     {
                         draw_waves(graphics, content);
                         draw_boss(graphics, painter, content, layout);

                         /* dark behind the texts */
                         const auto shadow = [&content](const BYTE alpha)
                         { return tone(content, 0.0f, 0.055f, alpha); };
                         constexpr auto FADE = 150.0f;
                         const auto top = layout.spec - FADE + 40.0f;
                         FillGradient(graphics, Gdiplus::RectF(0.0f, 0.0f, WIDTH, 210.0f), shadow(120), shadow(0), Gdiplus::LinearGradientModeVertical);
                         FillGradient(graphics, Gdiplus::RectF(0.0f, top, WIDTH, FADE), shadow(0), shadow(200), Gdiplus::LinearGradientModeVertical);
                         FillGradient(graphics, Gdiplus::RectF(0.0f, top + FADE, WIDTH, HEIGHT - top - FADE), shadow(200), shadow(240), Gdiplus::LinearGradientModeVertical); });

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
        const auto name_width = CONTENT_WIDTH - (has_rank || !content.code.empty() ? BADGE_SIZE + 16.0f : 0.0f);

        const auto digits = content.account.rfind('.');
        painter.Text(content.account.substr(0, digits), MARGIN, 30.0f, 46.0f, WHITE, Align::Left, name_width);
        if (digits != std::string::npos)
            painter.Text(content.account.substr(digits), MARGIN + 1.0f, 84.0f, 24.0f, MUTED, Align::Left, 0.0f, false);

        const auto color = title_color(content);
        painter.Title(content.boss, MARGIN, 156.0f, 48.0f, 190.0f, Shade(color, 1.2f), Shade(color, 0.85f));

        auto y = 34.0f;
        const auto center = RIGHT - BADGE_SIZE * 0.5f;
        if (has_rank)
        {
            painter.Panel(Gdiplus::RectF(RIGHT - BADGE_SIZE, y, BADGE_SIZE, BADGE_SIZE), 18.0f, tone(content, 0.0f, 0.09f, 225), Shade(content.rank.color, 0.9f));
            painter.Text(content.rank.value, center, y + 3.0f, 44.0f, Shade(content.rank.color, 1.1f), Align::Center, BADGE_SIZE - 14.0f);
            painter.Text(content.rank.label, center, y + 58.0f, 19.0f, MUTED, Align::Center, BADGE_SIZE - 10.0f);
            y += BADGE_SIZE + 10.0f;
        }
        if (!content.code.empty())
        {
            painter.Panel(Gdiplus::RectF(RIGHT - BADGE_SIZE, y, BADGE_SIZE, 46.0f), 14.0f, tone(content, 0.0f, 0.09f, 225), Gdiplus::Color(150, 255, 255, 255));
            painter.Text(content.code, center, y + 3.0f, 29.0f, WHITE, Align::Center, BADGE_SIZE - 14.0f);
        }
    }

    void draw_spec(Painter &painter, const RaiderCard::Content &content, const float y)
    {
        painter.Icon(content.spec_icon, Gdiplus::RectF(MARGIN - 4.0f, y, SPEC_HEIGHT, SPEC_HEIGHT));
        const auto x = MARGIN + SPEC_HEIGHT + 14.0f;
        const auto width = WIDTH - MARGIN - x;
        painter.Text(content.spec, x, y + 4.0f, 52.0f, WHITE, Align::Left, width);
        painter.Text(content.spec_details, x + 2.0f, y + 67.0f, 26.0f, LIGHT, Align::Left, width, false);
    }

    /* One segment for each boss */
    void draw_groups(Gdiplus::Graphics &graphics, Painter &painter, const RaiderCard::Content &content, const Layout &layout)
    {
        constexpr auto GROUP_SPACING = 18.0f;
        constexpr auto SEGMENT_SPACING = 4.0f;
        constexpr auto SEGMENT_HEIGHT = 7.0f;
        constexpr auto VALUE_SIZE = 31.0f;
        constexpr auto LABEL_SIZE = 24.0f;
        const auto columns = static_cast<float>(layout.group_columns);
        const auto width = (CONTENT_WIDTH - GROUP_SPACING * (columns - 1.0f)) / columns;
        const auto open = Gdiplus::SolidBrush(Gdiplus::Color(45, 255, 255, 255));
        for (auto index = 0; index < static_cast<int>(content.groups.size()); ++index)
        {
            const auto &group = content.groups[index];
            const auto x = MARGIN + static_cast<float>(index % layout.group_columns) * (width + GROUP_SPACING);
            const auto y = layout.groups + static_cast<float>(index / layout.group_columns) * GROUP_HEIGHT;
            const auto is_started = group.done > 0;
            const auto value_width = painter.Text(is_started ? group.value : "-", x + width, y, VALUE_SIZE, is_started ? WHITE : MUTED, Align::Right, width * 0.6f);
            painter.Text(group.label, x, y + 6.0f, LABEL_SIZE, Shade(group.color, 1.15f), Align::Left, width - value_width - 8.0f);

            const auto bosses = static_cast<float>((std::max)(group.count, 1));
            const auto segment = (width - SEGMENT_SPACING * (bosses - 1.0f)) / bosses;
            const auto done = Gdiplus::SolidBrush(Shade(group.color, 1.1f));
            for (auto boss = 0; boss < group.count; ++boss)
            {
                Gdiplus::GraphicsPath bar;
                AddRoundedRect(bar, Gdiplus::RectF(x + (segment + SEGMENT_SPACING) * static_cast<float>(boss), y + 43.0f, segment, SEGMENT_HEIGHT), SEGMENT_HEIGHT * 0.45f);
                graphics.FillPath(boss < group.done ? &done : &open, &bar);
            }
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
            painter.Panel(Gdiplus::RectF(x, y, width, RANKS_HEIGHT), 14.0f, Shade(color, 0.12f, 205), Shade(color, 0.5f));
            painter.Text(value, x + width * 0.5f, y - 1.0f, 36.0f, Shade(color, 1.05f), Align::Center, width - 12.0f);
            painter.Text(label, x + width * 0.5f, y + 40.0f, 19.0f, LIGHT, Align::Center, width - 10.0f, false);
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
