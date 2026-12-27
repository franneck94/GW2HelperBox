#pragma once

#include <filesystem>
#include <functional>
#include <span>
#include <string>

#include <Windows.h>
#include <objidl.h>

#include <gdiplus.h>

#include "imgui.h"

/* Draws pictures that can be shared, for example on Discord. */
namespace Picture
{
    constexpr auto COPY_SCALE = 2; // Discord makes the picture smaller, so it has to be large to stay sharp

    inline const auto WHITE = Gdiplus::Color(255, 244, 244, 248);
    inline const auto MUTED = Gdiplus::Color(255, 160, 164, 178);

    enum class Align
    {
        Left,
        Center,
        Right
    };

    /* The color with another brightness, black is 0 */
    Gdiplus::Color Shade(const ImVec4 &color, float brightness, int alpha = 255);
    void AddRoundedRect(Gdiplus::GraphicsPath &path, const Gdiplus::RectF &rect, float radius);
    void FillGradient(Gdiplus::Graphics &graphics, const Gdiplus::RectF &rect, const Gdiplus::Color &from, const Gdiplus::Color &to, Gdiplus::LinearGradientMode mode);
    /* Everything that is painted stays inside the rounded card. */
    void PaintClipped(Gdiplus::Graphics &graphics, const Gdiplus::RectF &card, float radius, const std::function<void()> &paint);

    class Painter
    {
    public:
        explicit Painter(Gdiplus::Graphics &graphics);

        /* A text that is too wide gets smaller. Returns the width. */
        float Text(const std::string &text, float x, float y, float size, const Gdiplus::Color &color, Align align = Align::Left,
                   float max_width = 0.0f, bool is_bold = true);
        /* Narrow capital letters with an outline and a gradient. Long texts get up to three lines, and smaller if that is not enough. */
        void Title(const std::string &text, float x, float y, float size, float max_width, const Gdiplus::Color &top, const Gdiplus::Color &bottom);
        void Panel(const Gdiplus::RectF &rect, float radius, const Gdiplus::Color &fill, const Gdiplus::Color &border);
        /* Keeps the proportions, returns false if the file is missing. */
        bool Icon(const std::filesystem::path &file, const Gdiplus::RectF &rect, float radius = 0.0f);
        /* Fills the whole area, of tall pictures only the top is visible. Returns false if the file is missing. */
        bool Photo(const std::filesystem::path &file, const Gdiplus::RectF &rect);
        /* The same with the bytes of the picture */
        bool Photo(std::span<const unsigned char> picture, const Gdiplus::RectF &rect);
        /* Only the part of the picture that is white in the mask, a PNG file. The picture has to have the given size, otherwise
           it does not fit to the mask. Returns false if it does not or a file is missing. */
        bool MaskedPhoto(const std::filesystem::path &file, const Gdiplus::Size &size, const Gdiplus::Rect &part, std::span<const unsigned char> mask, const Gdiplus::RectF &rect);
        /* The same with the bytes of the picture */
        bool MaskedPhoto(std::span<const unsigned char> picture, const Gdiplus::Size &size, const Gdiplus::Rect &part, std::span<const unsigned char> mask, const Gdiplus::RectF &rect);
        float Width(const std::string &text, float size, bool is_bold = true) const;

    private:
        bool MaskedPhoto(Gdiplus::Bitmap &image, const Gdiplus::Size &size, const Gdiplus::Rect &part, std::span<const unsigned char> mask, const Gdiplus::RectF &rect);

        Gdiplus::Graphics &graphics;
    };

    /* The bytes of a PNG file, empty if it did not work. With a scale of 2 the picture has twice the width and height. */
    std::string Draw(int width, int height, int scale, const std::function<void(Gdiplus::Graphics &, Painter &)> &paint);
    bool CopyToClipboard(const std::string &png);
}
