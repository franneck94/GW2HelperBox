#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <Windows.h>
#include <objidl.h>

#include <gdiplus.h>

#include "RaiderCard.h"

namespace
{
    constexpr auto MARGIN = 38.0f;
    constexpr auto CORNER_RADIUS = 30.0f;
    const auto WHITE = Gdiplus::Color(255, 244, 244, 248);
    const auto MUTED = Gdiplus::Color(255, 160, 164, 178);

    /* Only active while a card is drawn, so nothing is left when the addon is unloaded. */
    class Session
    {
    public:
        Session()
        {
            const auto input = Gdiplus::GdiplusStartupInput{};
            is_running = Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
        }
        ~Session()
        {
            if (is_running)
                Gdiplus::GdiplusShutdown(token);
        }
        Session(const Session &) = delete;
        Session &operator=(const Session &) = delete;

        bool is_running = false;

    private:
        ULONG_PTR token = 0;
    };

    enum class Align
    {
        Left,
        Center,
        Right
    };

    std::wstring widen(const std::string &text)
    {
        std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size()));
        return wide;
    }

    /* The color with another brightness, black is 0 */
    Gdiplus::Color shade(const ImVec4 &color, const float brightness, const int alpha = 255)
    {
        const auto channel = [brightness](const float value)
        { return static_cast<BYTE>(std::clamp(value * brightness, 0.0f, 1.0f) * 255.0f); };
        return Gdiplus::Color(static_cast<BYTE>(alpha), channel(color.x), channel(color.y), channel(color.z));
    }

    void add_rounded_rect(Gdiplus::GraphicsPath &path, const Gdiplus::RectF &rect, const float radius)
    {
        const auto size = radius * 2.0f;
        path.AddArc(rect.X, rect.Y, size, size, 180.0f, 90.0f);
        path.AddArc(rect.GetRight() - size, rect.Y, size, size, 270.0f, 90.0f);
        path.AddArc(rect.GetRight() - size, rect.GetBottom() - size, size, size, 0.0f, 90.0f);
        path.AddArc(rect.X, rect.GetBottom() - size, size, size, 90.0f, 90.0f);
        path.CloseFigure();
    }

    class Painter
    {
    public:
        explicit Painter(Gdiplus::Graphics &graphics) : graphics(graphics)
        {
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        }

        /* A text that is too wide gets smaller. Returns the width. */
        float Text(const std::string &text, const float x, const float y, float size, const Gdiplus::Color &color, const Align align = Align::Left,
                   const float max_width = 0.0f, const bool is_bold = true)
        {
            const auto wide = widen(text);
            auto width = measure(wide, size, is_bold);
            const auto full_size = size;
            if (max_width > 0.0f && width > max_width)
            {
                size *= max_width / width;
                width = max_width;
            }
            const auto left = align == Align::Left ? x : (align == Align::Center ? x - width * 0.5f : x - width);
            const auto position = Gdiplus::PointF(left, y + (full_size - size) * 0.7f);
            const auto font = make_font(size, is_bold);
            const auto shadow = Gdiplus::SolidBrush(Gdiplus::Color(130, 0, 0, 0));
            const auto brush = Gdiplus::SolidBrush(color);
            graphics.DrawString(wide.c_str(), static_cast<int>(wide.size()), font.get(), Gdiplus::PointF(position.X + 1.5f, position.Y + 1.5f), format(), &shadow);
            graphics.DrawString(wide.c_str(), static_cast<int>(wide.size()), font.get(), position, format(), &brush);
            return width;
        }

        void Panel(const Gdiplus::RectF &rect, const float radius, const Gdiplus::Color &fill, const Gdiplus::Color &border)
        {
            Gdiplus::GraphicsPath path;
            add_rounded_rect(path, rect, radius);
            const auto brush = Gdiplus::SolidBrush(fill);
            const auto pen = Gdiplus::Pen(border, 1.5f);
            graphics.FillPath(&brush, &path);
            graphics.DrawPath(&pen, &path);
        }

        /* Keeps the proportions, nothing is drawn if the file is missing. */
        void Icon(const std::filesystem::path &file, const Gdiplus::RectF &rect, const float radius = 0.0f)
        {
            Gdiplus::Bitmap image(file.c_str());
            if (file.empty() || image.GetLastStatus() != Gdiplus::Ok || image.GetWidth() == 0 || image.GetHeight() == 0)
                return;
            const auto scale = (std::min)(rect.Width / static_cast<float>(image.GetWidth()), rect.Height / static_cast<float>(image.GetHeight()));
            const auto width = static_cast<float>(image.GetWidth()) * scale;
            const auto height = static_cast<float>(image.GetHeight()) * scale;
            const auto target = Gdiplus::RectF(rect.X + (rect.Width - width) * 0.5f, rect.Y + (rect.Height - height) * 0.5f, width, height);

            const auto state = graphics.Save();
            if (radius > 0.0f)
            {
                Gdiplus::GraphicsPath path;
                add_rounded_rect(path, target, radius);
                graphics.SetClip(&path, Gdiplus::CombineModeIntersect);
            }
            graphics.DrawImage(&image, target);
            graphics.Restore(state);
        }

    private:
        static const Gdiplus::StringFormat *format() { return Gdiplus::StringFormat::GenericTypographic(); }

        static std::unique_ptr<Gdiplus::Font> make_font(const float size, const bool is_bold)
        {
            const auto style = is_bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
            const auto family = Gdiplus::FontFamily(L"Segoe UI");
            const auto linux_family = Gdiplus::FontFamily(L"Arial");
            return std::make_unique<Gdiplus::Font>(family.IsAvailable() ? &family : &linux_family, size, style, Gdiplus::UnitPixel);
        }

        float measure(const std::wstring &text, const float size, const bool is_bold) const
        {
            Gdiplus::RectF bounds;
            graphics.MeasureString(text.c_str(), static_cast<int>(text.size()), make_font(size, is_bold).get(), Gdiplus::PointF(0.0f, 0.0f), format(), &bounds);
            return bounds.Width;
        }

        Gdiplus::Graphics &graphics;
    };

    void draw_background(Gdiplus::Graphics &graphics, const RaiderCard::Content &content)
    {
        constexpr auto WIDTH = static_cast<float>(RaiderCard::WIDTH);
        constexpr auto HEIGHT = static_cast<float>(RaiderCard::HEIGHT);
        Gdiplus::GraphicsPath card;
        add_rounded_rect(card, Gdiplus::RectF(0.0f, 0.0f, WIDTH, HEIGHT), CORNER_RADIUS);

        const auto &border_color = content.rank.value.empty() ? content.spec_color : content.rank.color;
        Gdiplus::LinearGradientBrush border(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(WIDTH, HEIGHT), shade(border_color, 1.25f), shade(border_color, 0.4f));
        const Gdiplus::Color border_colors[] = {shade(border_color, 1.25f), shade(border_color, 0.5f), shade(border_color, 1.1f), shade(border_color, 0.35f)};
        const Gdiplus::REAL border_positions[] = {0.0f, 0.35f, 0.6f, 1.0f};
        border.SetInterpolationColors(border_colors, border_positions, 4);
        graphics.FillPath(&border, &card);

        constexpr auto BORDER = 12.0f;
        const auto inner_rect = Gdiplus::RectF(BORDER, BORDER, WIDTH - BORDER * 2.0f, HEIGHT - BORDER * 2.0f);
        Gdiplus::GraphicsPath inner;
        add_rounded_rect(inner, inner_rect, CORNER_RADIUS - BORDER * 0.6f);
        const auto background = Gdiplus::LinearGradientBrush(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(0.0f, HEIGHT), shade(content.spec_color, 0.42f), Gdiplus::Color(255, 14, 15, 21));
        graphics.FillPath(&background, &inner);

        /* rays and a glow behind the icon */
        const auto state = graphics.Save();
        graphics.SetClip(&inner, Gdiplus::CombineModeIntersect);
        const auto center = Gdiplus::PointF(WIDTH * 0.5f, 262.0f);
        constexpr auto RAYS = 18;
        const auto ray = Gdiplus::SolidBrush(shade(content.spec_color, 1.0f, 26));
        for (auto index = 0; index < RAYS; ++index)
        {
            constexpr auto STEP = 360.0f / static_cast<float>(RAYS);
            graphics.FillPie(&ray, Gdiplus::RectF(center.X - 700.0f, center.Y - 700.0f, 1400.0f, 1400.0f), STEP * static_cast<float>(index), STEP * 0.5f);
        }
        Gdiplus::GraphicsPath glow_path;
        glow_path.AddEllipse(Gdiplus::RectF(center.X - 230.0f, center.Y - 230.0f, 460.0f, 460.0f));
        Gdiplus::PathGradientBrush glow(&glow_path);
        glow.SetCenterColor(shade(content.spec_color, 1.0f, 150));
        const Gdiplus::Color glow_edge[] = {shade(content.spec_color, 1.0f, 0)};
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
        painter.Panel(badge, 18.0f, Gdiplus::Color(215, 14, 15, 21), shade(content.rank.color, 1.0f));
        painter.Text(content.rank.value, center, badge.Y + 5.0f, 44.0f, shade(content.rank.color, 1.1f), Align::Center, BADGE_SIZE - 14.0f);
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
            painter.Panel(Gdiplus::RectF(MARGIN, y, right - MARGIN, ROW_HEIGHT), 14.0f, Gdiplus::Color(150, 40, 43, 56), shade(content.spec_color, 0.6f, 160));
            painter.Icon(row.icon, Gdiplus::RectF(MARGIN + 14.0f, y + (ROW_HEIGHT - ICON_SIZE) * 0.5f, ICON_SIZE, ICON_SIZE), 8.0f);
            const auto value_width = painter.Text(row.value, right - 18.0f, y + 20.0f, 38.0f, WHITE, Align::Right);
            const auto text_x = MARGIN + ICON_SIZE + 30.0f;
            const auto text_width = right - 18.0f - value_width - 14.0f - text_x;
            painter.Text(row.label, text_x, y + 9.0f, 14.0f, shade(content.spec_color, 1.1f), Align::Left, text_width);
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
            painter.Panel(Gdiplus::RectF(x, 684.0f, width, TILE_HEIGHT), 12.0f, shade(color, 0.9f, 32), shade(color, 0.8f, 110));
            painter.Text(value, x + width * 0.5f, 688.0f, 32.0f, shade(color, 1.05f), Align::Center, width - 12.0f);
            painter.Text(label, x + width * 0.5f, 729.0f, 15.0f, MUTED, Align::Center, width - 10.0f, false);
            x += width + SPACING;
        }
    }

    std::string encode_png(Gdiplus::Bitmap &bitmap)
    {
        constexpr auto PNG_ENCODER = CLSID{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
        IStream *stream = nullptr;
        if (CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK)
            return {};

        std::string png;
        if (bitmap.Save(stream, &PNG_ENCODER) == Gdiplus::Ok)
        {
            STATSTG stats = {};
            stream->Stat(&stats, STATFLAG_NONAME);
            stream->Seek({}, STREAM_SEEK_SET, nullptr);
            png.resize(static_cast<size_t>(stats.cbSize.QuadPart));
            ULONG read = 0;
            stream->Read(png.data(), static_cast<ULONG>(png.size()), &read);
            png.resize(read);
        }
        stream->Release();
        return png;
    }

    HGLOBAL to_global(const void *data, const size_t size)
    {
        const auto memory = GlobalAlloc(GMEM_MOVEABLE, size);
        if (memory == nullptr)
            return nullptr;
        std::memcpy(GlobalLock(memory), data, size);
        GlobalUnlock(memory);
        return memory;
    }

    /* For programs that do not know PNG pictures, they cannot show transparent corners either. */
    std::string to_dib(const std::string &png)
    {
        const auto session = Session{};
        const auto memory = to_global(png.data(), png.size());
        IStream *stream = nullptr;
        if (!session.is_running || memory == nullptr || CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK)
            return {};

        std::string dib;
        {
            Gdiplus::Bitmap card(stream);
            const auto width = static_cast<int>(card.GetWidth());
            const auto height = static_cast<int>(card.GetHeight());
            Gdiplus::Bitmap flat(width, height, PixelFormat32bppRGB);
            {
                Gdiplus::Graphics graphics(&flat);
                graphics.Clear(Gdiplus::Color(255, 14, 15, 21));
                graphics.DrawImage(&card, 0, 0, width, height);
            }
            Gdiplus::BitmapData pixels;
            const auto area = Gdiplus::Rect(0, 0, width, height);
            if (flat.LockBits(&area, Gdiplus::ImageLockModeRead, PixelFormat32bppRGB, &pixels) == Gdiplus::Ok)
            {
                auto header = BITMAPINFOHEADER{sizeof(BITMAPINFOHEADER), width, height, 1, 32, BI_RGB};
                const auto row_size = static_cast<size_t>(width) * 4;
                header.biSizeImage = static_cast<DWORD>(row_size * height);
                dib.assign(reinterpret_cast<const char *>(&header), sizeof(header));
                for (auto y = height - 1; y >= 0; --y)
                    dib.append(static_cast<const char *>(pixels.Scan0) + static_cast<ptrdiff_t>(y) * pixels.Stride, row_size);
                flat.UnlockBits(&pixels);
            }
        }
        stream->Release();
        return dib;
    }
}

std::string RaiderCard::Draw(const Content &content, const int scale)
{
    const auto session = Session{};
    if (!session.is_running)
        return {};

    Gdiplus::Bitmap bitmap(WIDTH * scale, HEIGHT * scale, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics graphics(&bitmap);
        graphics.ScaleTransform(static_cast<float>(scale), static_cast<float>(scale));
        auto painter = Painter{graphics};
        draw_background(graphics, content);
        draw_header(painter, content);

        constexpr auto CENTER = static_cast<float>(WIDTH) * 0.5f;
        painter.Icon(content.spec_icon, Gdiplus::RectF(CENTER - 115.0f, 147.0f, 230.0f, 230.0f));
        painter.Text(content.spec, CENTER, 384.0f, 42.0f, WHITE, Align::Center, static_cast<float>(WIDTH) - MARGIN * 2.0f);
        painter.Text(content.spec_details, CENTER, 439.0f, 18.0f, MUTED, Align::Center, static_cast<float>(WIDTH) - MARGIN * 2.0f, false);

        draw_rows(painter, content);
        draw_category_ranks(painter, content);
        painter.Text("GW2 HelperBox++", MARGIN, 780.0f, 15.0f, MUTED);
        painter.Text("Data: gw2wingman.nevermindcreations.de", static_cast<float>(WIDTH) - MARGIN, 780.0f, 15.0f, MUTED, Align::Right, 0.0f, false);
    }
    return encode_png(bitmap);
}

bool RaiderCard::CopyToClipboard(const std::string &png)
{
    const auto dib = to_dib(png);
    if (dib.empty() || !OpenClipboard(nullptr))
        return false;

    EmptyClipboard();
    /* the clipboard owns the memory afterwards, unless it did not work */
    const auto store = [](const UINT format, const std::string &data)
    {
        const auto memory = to_global(data.data(), data.size());
        if (memory != nullptr && SetClipboardData(format, memory) != nullptr)
            return true;
        GlobalFree(memory);
        return false;
    };
    const auto has_png = store(RegisterClipboardFormatA("PNG"), png);
    const auto has_dib = store(CF_DIB, dib);
    CloseClipboard();
    return has_png || has_dib;
}
