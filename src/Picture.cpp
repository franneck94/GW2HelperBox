#include <algorithm>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Picture.h"

#include <shlwapi.h>

namespace
{
    /* Only active while a picture is drawn, so nothing is left when the addon is unloaded. */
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

    std::wstring widen(const std::string &text)
    {
        std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size()));
        return wide;
    }

    const Gdiplus::StringFormat *format()
    {
        return Gdiplus::StringFormat::GenericTypographic();
    }

    std::unique_ptr<Gdiplus::Font> make_font(const float size, const bool is_bold)
    {
        const auto style = is_bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
        const auto family = Gdiplus::FontFamily(L"Segoe UI");
        const auto linux_family = Gdiplus::FontFamily(L"Arial");
        return std::make_unique<Gdiplus::Font>(family.IsAvailable() ? &family : &linux_family, size, style, Gdiplus::UnitPixel);
    }

    std::unique_ptr<Gdiplus::FontFamily> title_family()
    {
        for (const auto *name : {L"Bahnschrift SemiBold Condensed", L"Bahnschrift Condensed", L"Impact", L"Segoe UI"})
        {
            if (auto family = std::make_unique<Gdiplus::FontFamily>(name); family->IsAvailable())
                return family;
        }
        return std::make_unique<Gdiplus::FontFamily>(L"Arial");
    }

    /* As many words per line as fit */
    std::vector<std::string> split_lines(const std::string &text, const float max_width, const std::function<float(const std::string &)> &width_of)
    {
        std::vector<std::string> lines;
        auto words = std::istringstream(text);
        for (std::string word; words >> word;)
        {
            if (!lines.empty() && width_of(lines.back() + " " + word) <= max_width)
                lines.back() += " " + word;
            else
                lines.push_back(word);
        }
        return lines;
    }

    bool is_loaded(Gdiplus::Bitmap &image)
    {
        return image.GetLastStatus() == Gdiplus::Ok && image.GetWidth() > 0 && image.GetHeight() > 0;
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
            Gdiplus::Bitmap picture(stream);
            const auto width = static_cast<int>(picture.GetWidth());
            const auto height = static_cast<int>(picture.GetHeight());
            Gdiplus::Bitmap flat(width, height, PixelFormat32bppRGB);
            {
                Gdiplus::Graphics graphics(&flat);
                graphics.Clear(Gdiplus::Color(255, 14, 15, 21));
                graphics.DrawImage(&picture, 0, 0, width, height);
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

Gdiplus::Color Picture::Shade(const ImVec4 &color, const float brightness, const int alpha)
{
    const auto channel = [brightness](const float value)
    { return static_cast<BYTE>(std::clamp(value * brightness, 0.0f, 1.0f) * 255.0f); };
    return Gdiplus::Color(static_cast<BYTE>(alpha), channel(color.x), channel(color.y), channel(color.z));
}

void Picture::AddRoundedRect(Gdiplus::GraphicsPath &path, const Gdiplus::RectF &rect, const float radius)
{
    const auto size = radius * 2.0f;
    path.AddArc(rect.X, rect.Y, size, size, 180.0f, 90.0f);
    path.AddArc(rect.GetRight() - size, rect.Y, size, size, 270.0f, 90.0f);
    path.AddArc(rect.GetRight() - size, rect.GetBottom() - size, size, size, 0.0f, 90.0f);
    path.AddArc(rect.X, rect.GetBottom() - size, size, size, 90.0f, 90.0f);
    path.CloseFigure();
}

void Picture::FillGradient(Gdiplus::Graphics &graphics, const Gdiplus::RectF &rect, const Gdiplus::Color &from, const Gdiplus::Color &to, const Gdiplus::LinearGradientMode mode)
{
    /* The brush covers a bit more, because it would start again at its borders. */
    auto brush_rect = rect;
    brush_rect.Inflate(1.0f, 1.0f);
    const auto brush = Gdiplus::LinearGradientBrush(brush_rect, from, to, mode);
    graphics.FillRectangle(&brush, rect);
}

void Picture::PaintClipped(Gdiplus::Graphics &graphics, const Gdiplus::RectF &card, const float radius, const std::function<void()> &paint)
{
    Gdiplus::GraphicsPath path;
    AddRoundedRect(path, card, radius);
    const auto state = graphics.Save();
    graphics.SetClip(&path, Gdiplus::CombineModeIntersect);
    paint();
    graphics.Restore(state);
}

Picture::Painter::Painter(Gdiplus::Graphics &graphics) : graphics(graphics)
{
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
}

float Picture::Painter::Text(const std::string &text, const float x, const float y, float size, const Gdiplus::Color &color, const Align align,
                              const float max_width, const bool is_bold)
{
    const auto wide = widen(text);
    auto width = Width(text, size, is_bold);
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

void Picture::Painter::Title(const std::string &text, const float x, const float y, float size, const float max_width, const Gdiplus::Color &top, const Gdiplus::Color &bottom)
{
    constexpr auto MAX_LINES = size_t{3};
    constexpr auto MIN_SIZE = 20.0f;
    const auto family = title_family();
    const auto add_line = [&](Gdiplus::GraphicsPath &path, const std::string &line, const float line_y)
    {
        const auto wide = widen(line);
        path.AddString(wide.c_str(), static_cast<int>(wide.size()), family.get(), Gdiplus::FontStyleRegular, size, Gdiplus::PointF(x, line_y), format());
    };
    const auto width_of = [&](const std::string &line)
    {
        Gdiplus::GraphicsPath path;
        add_line(path, line, 0.0f);
        Gdiplus::RectF bounds;
        path.GetBounds(&bounds);
        return bounds.Width;
    };

    auto capitals = text;
    std::ranges::transform(capitals, capitals.begin(), [](const char character)
                           { return character >= 'a' && character <= 'z' ? static_cast<char>(character - 'a' + 'A') : character; });
    auto lines = split_lines(capitals, max_width, width_of);
    while (size > MIN_SIZE && (lines.size() > MAX_LINES || std::ranges::any_of(lines, [&](const std::string &line)
                                                                              { return width_of(line) > max_width; })))
    {
        size -= 1.0f;
        lines = split_lines(capitals, max_width, width_of);
    }

    auto outline = Gdiplus::Pen(Gdiplus::Color(210, 12, 6, 8), size * 0.16f);
    outline.SetLineJoin(Gdiplus::LineJoinRound);
    auto line_y = y;
    for (const auto &line : lines)
    {
        Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding); // the parts of a letter can overlap
        add_line(path, line, line_y);
        const auto brush = Gdiplus::LinearGradientBrush(Gdiplus::PointF(0.0f, line_y), Gdiplus::PointF(0.0f, line_y + size * 1.2f), top, bottom);
        graphics.DrawPath(&outline, &path);
        graphics.FillPath(&brush, &path);
        line_y += size * 0.98f;
    }
}

void Picture::Painter::Panel(const Gdiplus::RectF &rect, const float radius, const Gdiplus::Color &fill, const Gdiplus::Color &border)
{
    Gdiplus::GraphicsPath path;
    AddRoundedRect(path, rect, radius);
    const auto brush = Gdiplus::SolidBrush(fill);
    const auto pen = Gdiplus::Pen(border, 1.5f);
    graphics.FillPath(&brush, &path);
    graphics.DrawPath(&pen, &path);
}

bool Picture::Painter::Icon(const std::filesystem::path &file, const Gdiplus::RectF &rect, const float radius)
{
    Gdiplus::Bitmap image(file.c_str());
    if (!is_loaded(image))
        return false;
    const auto scale = (std::min)(rect.Width / static_cast<float>(image.GetWidth()), rect.Height / static_cast<float>(image.GetHeight()));
    const auto width = static_cast<float>(image.GetWidth()) * scale;
    const auto height = static_cast<float>(image.GetHeight()) * scale;
    const auto target = Gdiplus::RectF(rect.X + (rect.Width - width) * 0.5f, rect.Y + (rect.Height - height) * 0.5f, width, height);

    const auto state = graphics.Save();
    if (radius > 0.0f)
    {
        Gdiplus::GraphicsPath path;
        AddRoundedRect(path, target, radius);
        graphics.SetClip(&path, Gdiplus::CombineModeIntersect);
    }
    graphics.DrawImage(&image, target);
    graphics.Restore(state);
    return true;
}

bool Picture::Painter::Photo(const std::filesystem::path &file, const Gdiplus::RectF &rect)
{
    Gdiplus::Bitmap image(file.c_str());
    if (!is_loaded(image))
        return false;
    const auto image_width = static_cast<float>(image.GetWidth());
    const auto scale = (std::max)(rect.Width / image_width, rect.Height / static_cast<float>(image.GetHeight()));
    const auto visible_width = rect.Width / scale;
    Gdiplus::ImageAttributes attributes;
    attributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // otherwise the borders are half transparent
    graphics.DrawImage(&image, rect, (image_width - visible_width) * 0.5f, 0.0f, visible_width, rect.Height / scale, Gdiplus::UnitPixel, &attributes);
    return true;
}

bool Picture::Painter::Photo(const std::span<const unsigned char> picture, const Gdiplus::RectF &rect)
{
    auto *stream = SHCreateMemStream(picture.data(), static_cast<UINT>(picture.size()));
    if (stream == nullptr)
        return false;
    auto is_drawn = false;
    {
        Gdiplus::Bitmap image(stream);
        if (is_loaded(image))
        {
            const auto image_width = static_cast<float>(image.GetWidth());
            const auto scale = (std::max)(rect.Width / image_width, rect.Height / static_cast<float>(image.GetHeight()));
            const auto visible_width = rect.Width / scale;
            Gdiplus::ImageAttributes attributes;
            attributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // otherwise the borders are half transparent
            graphics.DrawImage(&image, rect, (image_width - visible_width) * 0.5f, 0.0f, visible_width, rect.Height / scale, Gdiplus::UnitPixel, &attributes);
            is_drawn = true;
        }
    }
    stream->Release();
    return is_drawn;
}

bool Picture::Painter::MaskedPhoto(const std::filesystem::path &file, const Gdiplus::Size &size, const Gdiplus::Rect &part, const std::span<const unsigned char> mask,
                                   const Gdiplus::RectF &rect)
{
    Gdiplus::Bitmap image(file.c_str());
    return MaskedPhoto(image, size, part, mask, rect);
}

bool Picture::Painter::MaskedPhoto(const std::span<const unsigned char> picture, const Gdiplus::Size &size, const Gdiplus::Rect &part, const std::span<const unsigned char> mask,
                                   const Gdiplus::RectF &rect)
{
    auto *stream = SHCreateMemStream(picture.data(), static_cast<UINT>(picture.size()));
    if (stream == nullptr)
        return false;
    auto is_drawn = false;
    {
        Gdiplus::Bitmap image(stream);
        is_drawn = MaskedPhoto(image, size, part, mask, rect);
    }
    stream->Release();
    return is_drawn;
}

bool Picture::Painter::MaskedPhoto(Gdiplus::Bitmap &image, const Gdiplus::Size &size, const Gdiplus::Rect &part, const std::span<const unsigned char> mask,
                                   const Gdiplus::RectF &rect)
{
    if (!is_loaded(image) || static_cast<INT>(image.GetWidth()) != size.Width || static_cast<INT>(image.GetHeight()) != size.Height)
        return false;

    auto *stream = SHCreateMemStream(mask.data(), static_cast<UINT>(mask.size()));
    if (stream == nullptr)
        return false;
    const auto area = Gdiplus::Rect(0, 0, part.Width, part.Height);
    Gdiplus::Bitmap figure(part.Width, part.Height, PixelFormat32bppARGB);
    Gdiplus::Bitmap alpha(part.Width, part.Height, PixelFormat32bppARGB);
    auto is_mask_loaded = false;
    {
        Gdiplus::ImageAttributes attributes;
        attributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
        Gdiplus::Graphics(&figure).DrawImage(&image, area, part.X, part.Y, part.Width, part.Height, Gdiplus::UnitPixel);
        Gdiplus::Bitmap mask_image(stream);
        is_mask_loaded = is_loaded(mask_image);
        Gdiplus::Graphics alpha_graphics(&alpha);
        alpha_graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        alpha_graphics.DrawImage(&mask_image, area, 0, 0, static_cast<INT>(mask_image.GetWidth()), static_cast<INT>(mask_image.GetHeight()), Gdiplus::UnitPixel, &attributes);
    }
    stream->Release();
    if (!is_mask_loaded)
        return false;

    Gdiplus::BitmapData figure_data;
    Gdiplus::BitmapData alpha_data;
    if (figure.LockBits(&area, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &figure_data) != Gdiplus::Ok)
        return false;
    if (alpha.LockBits(&area, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &alpha_data) != Gdiplus::Ok)
    {
        figure.UnlockBits(&figure_data);
        return false;
    }
    for (auto y = 0; y < part.Height; ++y)
    {
        auto *pixels = static_cast<BYTE *>(figure_data.Scan0) + static_cast<std::ptrdiff_t>(y) * figure_data.Stride;
        const auto *levels = static_cast<const BYTE *>(alpha_data.Scan0) + static_cast<std::ptrdiff_t>(y) * alpha_data.Stride;
        for (auto x = 0; x < part.Width; ++x)
            pixels[x * 4 + 3] = levels[x * 4]; // blue, green, red, alpha
    }
    alpha.UnlockBits(&alpha_data);
    figure.UnlockBits(&figure_data);
    return graphics.DrawImage(&figure, rect) == Gdiplus::Ok;
}

float Picture::Painter::Width(const std::string &text, const float size, const bool is_bold) const
{
    const auto wide = widen(text);
    Gdiplus::RectF bounds;
    graphics.MeasureString(wide.c_str(), static_cast<int>(wide.size()), make_font(size, is_bold).get(), Gdiplus::PointF(0.0f, 0.0f), format(), &bounds);
    return bounds.Width;
}

std::string Picture::Draw(const int width, const int height, const int scale, const std::function<void(Gdiplus::Graphics &, Painter &)> &paint)
{
    const auto session = Session{};
    if (!session.is_running)
        return {};

    Gdiplus::Bitmap bitmap(width * scale, height * scale, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics graphics(&bitmap);
        graphics.ScaleTransform(static_cast<float>(scale), static_cast<float>(scale));
        auto painter = Painter{graphics};
        paint(graphics, painter);
    }
    return encode_png(bitmap);
}

bool Picture::CopyToClipboard(const std::string &png)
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
