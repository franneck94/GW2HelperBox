#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Icons.h"
#include "OutfitCard.h"
#include "Picture.h"
#include "Professions.h"
#include "Shared.h"

namespace
{
    using Picture::Align;
    using Picture::MUTED;
    using Picture::Painter;
    using Picture::Shade;
    using Picture::WHITE;

    constexpr auto MARGIN = 28.0f;
    constexpr auto SPACING = 14.0f;
    constexpr auto CARD_RADIUS = 20.0f;
    constexpr auto TILE_RADIUS = 12.0f;
    constexpr auto TILE_WIDTH = 200;
    constexpr auto PICTURE_HEIGHT = 220;
    constexpr auto TILE_HEIGHT = PICTURE_HEIGHT + 66.0f;
    constexpr auto MIN_WIDTH = 640.0f;
    constexpr auto TOP = 124.0f;
    constexpr auto DYES_HEIGHT = 40.0f;
    constexpr auto FOOTER_HEIGHT = 44.0f;
    const auto BACKGROUND = Gdiplus::Color(255, 21, 23, 31);
    const auto TILE_COLOR = Gdiplus::Color(255, 31, 34, 44);

    std::string icon_name(const OutfitCard::Piece &piece)
    {
        return std::format("skin_{}", piece.skin_id);
    }

    /* The picture of the skin in the size of a tile */
    std::string tile_name(const SkinPictures::Picture &picture)
    {
        auto key = picture.file;
        for (const auto &area : picture.areas)
            key += std::format("|{:.4f},{:.4f},{:.4f},{:.4f}", area.start.x, area.start.y, area.end.x, area.end.y);
        return std::format("tile_{:x}", std::hash<std::string>{}(key));
    }

    /* As large as possible, with the whole area in the target. The rest of the target shows the surroundings, or a dark and blurred copy at the border of the picture. */
    void draw_area(Gdiplus::Graphics &graphics, Gdiplus::Bitmap &image, const Gdiplus::RectF &area, const Gdiplus::RectF &target)
    {
        const auto image_size = Gdiplus::SizeF(static_cast<float>(image.GetWidth()), static_cast<float>(image.GetHeight()));
        const auto scale = (std::min)(target.Width / area.Width, target.Height / area.Height);
        Gdiplus::ImageAttributes attributes;
        attributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // otherwise the borders are half transparent

        /* the position and length on one axis of the picture */
        const auto grow = [](const float start, const float length, const float wanted, const float limit)
        {
            const auto new_length = (std::min)((std::max)(length, wanted), limit);
            return std::pair{std::clamp(start - (new_length - length) * 0.5f, 0.0f, limit - new_length), new_length};
        };
        const auto [x, width] = grow(area.X, area.Width, target.Width / scale, image_size.Width);
        const auto [y, height] = grow(area.Y, area.Height, target.Height / scale, image_size.Height);
        const auto visible = Gdiplus::RectF(target.X + (target.Width - width * scale) * 0.5f, target.Y + (target.Height - height * scale) * 0.5f, width * scale, height * scale);

        const auto state = graphics.Save();
        graphics.SetClip(target, Gdiplus::CombineModeIntersect);
        if (visible.Width < target.Width - 1.0f || visible.Height < target.Height - 1.0f)
        {
            constexpr auto BLURRED_SIZE = 12;
            Gdiplus::Bitmap blurred(BLURRED_SIZE, BLURRED_SIZE, PixelFormat32bppARGB);
            {
                Gdiplus::Graphics small_graphics(&blurred);
                small_graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
                small_graphics.DrawImage(&image, Gdiplus::RectF(0.0f, 0.0f, BLURRED_SIZE, BLURRED_SIZE), x, y, width, height, Gdiplus::UnitPixel, &attributes);
            }
            graphics.DrawImage(&blurred, target, 0.0f, 0.0f, static_cast<float>(BLURRED_SIZE), static_cast<float>(BLURRED_SIZE), Gdiplus::UnitPixel, &attributes);
            const auto shade = Gdiplus::SolidBrush(Gdiplus::Color(110, 14, 15, 21));
            graphics.FillRectangle(&shade, target);
        }
        graphics.DrawImage(&image, visible, x, y, width, height, Gdiplus::UnitPixel, &attributes);
        graphics.Restore(state);
    }

    /* Returns an empty string if the file is no picture. */
    std::string draw_tile(const std::filesystem::path &file, const std::vector<SkinPictures::Area> &areas)
    {
        auto is_complete = false;
        auto png = Picture::Draw(TILE_WIDTH, PICTURE_HEIGHT, Picture::COPY_SCALE, [&](Gdiplus::Graphics &graphics, Painter &)
                                 {
                                     Gdiplus::Bitmap image(file.c_str());
                                     if (image.GetLastStatus() != Gdiplus::Ok || image.GetWidth() == 0 || image.GetHeight() == 0)
                                         return;
                                     is_complete = true;

                                     const auto width = static_cast<float>(image.GetWidth());
                                     const auto height = static_cast<float>(image.GetHeight());
                                     constexpr auto GAP = 4.0f; // between the left and the right glove
                                     const auto count = (std::max)(areas.size(), std::size_t{1});
                                     const auto part_width = (static_cast<float>(TILE_WIDTH) + GAP) / static_cast<float>(count) - GAP;
                                     for (auto index = std::size_t{0}; index < count; ++index)
                                     {
                                         auto area = Gdiplus::RectF(0.0f, 0.0f, width, height);
                                         if (!areas.empty())
                                         {
                                             const auto &[start, end] = areas[index];
                                             area.Intersect(Gdiplus::RectF(start.x * height, start.y * height, (end.x - start.x) * height, (end.y - start.y) * height));
                                         }
                                         if (!area.IsEmptyArea())
                                             draw_area(graphics, image, area, Gdiplus::RectF(static_cast<float>(index) * (part_width + GAP), 0.0f, part_width, static_cast<float>(PICTURE_HEIGHT)));
                                     } });
        return is_complete ? png : std::string{};
    }

    const Specialization *base_class(const std::string &profession)
    {
        const auto specs = Professions::Specializations();
        const auto spec = std::ranges::find(specs, profession, &Specialization::name);
        return spec != specs.end() ? &*spec : nullptr;
    }

    /* Returns false as long as something is loading. Draws at most one tile per frame, as it takes some milliseconds. */
    bool load(const OutfitCard::Content &content)
    {
        static std::set<std::string> finished; // also if it did not work
        static auto last_frame = -1;

        std::filesystem::path file;
        const auto *spec = base_class(content.profession);
        auto is_complete = spec == nullptr || SkinPictures::LoadSpecialization(*spec, file);
        for (const auto &piece : content.pieces)
        {
            is_complete = Icons::Load(icon_name(piece), piece.icon_url, file) && is_complete;
            if (piece.picture.file.empty())
                continue;
            const auto name = tile_name(piece.picture);
            if (finished.contains(name))
                continue;
            if (!std::filesystem::exists(Icons::Path(name)))
            {
                if (!Icons::Load(SkinPictures::CacheName(piece.picture.file), SkinPictures::Url(piece.picture.file), file) || last_frame == ImGui::GetFrameCount())
                {
                    is_complete = false;
                    continue;
                }
                if (std::filesystem::exists(file))
                {
                    last_frame = ImGui::GetFrameCount();
                    if (const auto png = draw_tile(file, piece.picture.areas); !png.empty())
                        Icons::Save(name, png);
                }
            }
            finished.insert(name);
        }
        return is_complete;
    }

    /* In one or two lines, the text gets smaller if it is still too long */
    void draw_name(Painter &painter, const std::string &name, const float x, const float y, const float max_width)
    {
        constexpr auto SIZE = 14.0f;
        auto split = name.size();
        while (split != std::string::npos && split > 0 && painter.Width(name.substr(0, split), SIZE) > max_width)
            split = name.rfind(' ', split - 1);
        if (split == name.size() || split == std::string::npos || split == 0)
        {
            painter.Text(name, x, y + 9.0f, SIZE, WHITE, Align::Left, max_width);
            return;
        }
        painter.Text(name.substr(0, split), x, y, SIZE, WHITE);
        painter.Text(name.substr(split + 1), x, y + 17.0f, SIZE, WHITE, Align::Left, max_width);
    }

    void draw_piece(Gdiplus::Graphics &graphics, Painter &painter, const OutfitCard::Piece &piece, const float x, const float y)
    {
        constexpr auto ICON_SIZE = 44.0f;
        constexpr auto PADDING = 10.0f;
        const auto rect = Gdiplus::RectF(x, y, static_cast<float>(TILE_WIDTH), TILE_HEIGHT);
        const auto picture = Gdiplus::RectF(x, y, rect.Width, static_cast<float>(PICTURE_HEIGHT));
        const auto icon = Icons::Path(icon_name(piece));
        Picture::PaintClipped(graphics, rect, TILE_RADIUS, [&]
                              {
                                  const auto brush = Gdiplus::SolidBrush(TILE_COLOR);
                                  graphics.FillRectangle(&brush, rect);
                                  const auto has_picture = !piece.picture.file.empty() && painter.Photo(Icons::Path(tile_name(piece.picture)), picture);
                                  if (has_picture)
                                      painter.Icon(icon, Gdiplus::RectF(x + rect.Width - ICON_SIZE - 8.0f, picture.GetBottom() - ICON_SIZE - 8.0f, ICON_SIZE, ICON_SIZE), 6.0f);
                                  else
                                  {
                                      Picture::FillGradient(graphics, picture, Shade(piece.rarity_color, 0.35f), Shade(piece.rarity_color, 0.10f), Gdiplus::LinearGradientModeVertical);
                                      painter.Icon(icon, Gdiplus::RectF(x + (rect.Width - 96.0f) * 0.5f, y + (picture.Height - 96.0f) * 0.5f, 96.0f, 96.0f), 10.0f);
                                  } });
        const auto label = Gdiplus::RectF(x + 8.0f, y + 8.0f, painter.Width(piece.slot, 13.0f) + 16.0f, 22.0f);
        painter.Panel(label, 7.0f, Gdiplus::Color(215, 14, 15, 21), Gdiplus::Color(60, 255, 255, 255));
        painter.Text(piece.slot, label.X + 8.0f, label.Y + 2.0f, 13.0f, WHITE);

        const auto max_width = rect.Width - PADDING * 2.0f;
        draw_name(painter, piece.name, x + PADDING, picture.GetBottom() + 4.0f, max_width);
        painter.Text(piece.price, x + PADDING, picture.GetBottom() + 42.0f, 13.0f, MUTED, Align::Left, max_width, false);
        painter.Panel(rect, TILE_RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(piece.rarity_color, 1.0f));
    }

    std::string draw(const OutfitCard::Content &content, const int scale)
    {
        constexpr auto MAX_COLUMNS = std::size_t{5};
        constexpr auto MAX_ROWS = std::size_t{2}; // more than that only for more than 10 pieces
        const auto count = content.pieces.size();
        const auto rows = count <= MAX_COLUMNS ? std::size_t{1} : (std::max)(MAX_ROWS, (count + MAX_COLUMNS - 1) / MAX_COLUMNS);
        const auto columns = (count + rows - 1) / rows;
        const auto row_width = [](const std::size_t tiles)
        { return static_cast<float>(tiles) * (TILE_WIDTH + SPACING) - SPACING; };
        const auto width = (std::max)(row_width(columns) + MARGIN * 2.0f, MIN_WIDTH);
        const auto dyes_y = TOP + static_cast<float>(rows) * (TILE_HEIGHT + SPACING);
        const auto height = dyes_y + (content.dyes.empty() ? 0.0f : DYES_HEIGHT) + FOOTER_HEIGHT;

        return Picture::Draw(static_cast<int>(width), static_cast<int>(height), scale, [&](Gdiplus::Graphics &graphics, Painter &painter)
                             {
                                 const auto card = Gdiplus::RectF(2.0f, 2.0f, width - 4.0f, height - 4.0f);
                                 const auto right = width - MARGIN;
                                 painter.Panel(card, CARD_RADIUS, BACKGROUND, BACKGROUND);
                                 Picture::PaintClipped(graphics, card, CARD_RADIUS, [&]
                                                       { Picture::FillGradient(graphics, Gdiplus::RectF(card.X, card.Y, card.Width, TOP + 60.0f), Shade(content.accent_color, 0.30f), BACKGROUND, Gdiplus::LinearGradientModeVertical); });
                                 painter.Panel(card, CARD_RADIUS, Gdiplus::Color(0, 0, 0, 0), Shade(content.accent_color, 0.8f));

                                 auto text_x = MARGIN;
                                 if (const auto *spec = base_class(content.profession); spec != nullptr)
                                 {
                                     std::filesystem::path file;
                                     SkinPictures::LoadSpecialization(*spec, file);
                                     if (painter.Icon(file, Gdiplus::RectF(MARGIN, 30.0f, 68.0f, 68.0f)))
                                         text_x += 84.0f;
                                 }
                                 const auto price_width = (std::max)(painter.Width(content.price, 28.0f), painter.Width(content.price_note, 14.0f, false));
                                 painter.Text("OUTFIT", text_x, 22.0f, 15.0f, Shade(content.accent_color, 1.0f));
                                 painter.Text(content.title, text_x, 38.0f, 36.0f, WHITE, Align::Left, right - price_width - 24.0f - text_x);
                                 painter.Text(content.subtitle, text_x, 84.0f, 16.0f, MUTED, Align::Left, 0.0f, false);
                                 painter.Text("PRICE", right, 22.0f, 15.0f, Shade(content.accent_color, 1.0f), Align::Right);
                                 painter.Text(content.price, right, 42.0f, 28.0f, WHITE, Align::Right);
                                 painter.Text(content.price_note, right, 84.0f, 14.0f, MUTED, Align::Right, 0.0f, false);

                                 for (auto index = std::size_t{0}; index < count; ++index)
                                 {
                                     const auto row = index / columns;
                                     const auto tiles = (std::min)(columns, count - row * columns); // the last row can be shorter
                                     const auto x = (width - row_width(tiles)) * 0.5f + static_cast<float>(index % columns) * (TILE_WIDTH + SPACING);
                                     draw_piece(graphics, painter, content.pieces[index], x, TOP + static_cast<float>(row) * (TILE_HEIGHT + SPACING));
                                 }

                                 const auto dye_width = (right - MARGIN) / static_cast<float>((std::max)(content.dyes.size(), std::size_t{1}));
                                 for (auto index = std::size_t{0}; index < content.dyes.size(); ++index)
                                 {
                                     const auto &[name, color] = content.dyes[index];
                                     const auto x = MARGIN + static_cast<float>(index) * dye_width;
                                     const auto fill = Gdiplus::Color(255, static_cast<BYTE>(color[0]), static_cast<BYTE>(color[1]), static_cast<BYTE>(color[2]));
                                     painter.Panel(Gdiplus::RectF(x, dyes_y + 6.0f, 40.0f, 24.0f), 7.0f, fill, Gdiplus::Color(90, 255, 255, 255));
                                     painter.Text(name, x + 50.0f, dyes_y + 7.0f, 15.0f, WHITE, Align::Left, dye_width - 60.0f, false);
                                 }
                                 painter.Text("Pictures: Guild Wars 2 Wiki", MARGIN, height - 34.0f, 14.0f, MUTED, Align::Left, 0.0f, false);
                                 painter.Text("GW2 HelperBox++", right, height - 35.0f, 16.0f, MUTED, Align::Right); });
    }

    /* Everything that changes the look of the card */
    std::string key_of(const OutfitCard::Content &content)
    {
        const auto &color = content.accent_color;
        auto key = std::format("{}|{}|{}|{}|{}|{},{},{}", content.title, content.subtitle, content.price, content.price_note, content.profession, color.x, color.y, color.z);
        for (const auto &piece : content.pieces)
            key += std::format("|{}|{}|{}|{}", piece.slot, piece.skin_id, piece.price, tile_name(piece.picture));
        for (const auto &dye : content.dyes)
            key += "|" + dye.name;
        return key;
    }
}

Texture_t *OutfitCard::Texture(const Content &content, bool &is_loading)
{
    static std::string shown_key;
    static std::string identifier;
    static Texture_t *texture = nullptr; // the one of the previous card until Nexus has created the new one

    is_loading = false;
    if (const auto key = key_of(content); key != shown_key)
    {
        is_loading = !load(content);
        if (!is_loading)
        {
            shown_key = key;
            if (auto png = draw(content, 1); !png.empty())
            {
                identifier = std::format("GW2HB_OUTFIT_{:x}", std::hash<std::string>{}(png));
                Globals::APIDefs->Textures_LoadFromMemory(identifier.c_str(), png.data(), png.size(), nullptr);
            }
        }
    }
    if (auto *current = identifier.empty() ? nullptr : Globals::APIDefs->Textures_Get(identifier.c_str()); current != nullptr)
        texture = current;
    return texture;
}

std::optional<bool> OutfitCard::Copy(const Content &content)
{
    return load(content) ? std::optional{Picture::CopyToClipboard(draw(content, Picture::COPY_SCALE))} : std::nullopt;
}
