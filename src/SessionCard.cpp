#include <algorithm>
#include <chrono>
#include <format>

#include "Picture.h"
#include "SessionCard.h"

namespace
{
    using Picture::Align;
    using Picture::MUTED;
    using Picture::WHITE;

    constexpr auto WIDTH = 760;
    constexpr auto MARGIN = 28.0f;
    constexpr auto TOP = 172.0f;
    constexpr auto ROW_HEIGHT = 30.0f;
    constexpr auto FOOTER_HEIGHT = 48.0f;
    const auto BACKGROUND = Gdiplus::Color(255, 21, 23, 31);
    const auto TILE_COLOR = Gdiplus::Color(255, 31, 34, 44);
    const auto KILL_COLOR = Gdiplus::Color(255, 115, 222, 140);
    const auto WIPE_COLOR = Gdiplus::Color(255, 240, 120, 110);

    std::string time_text(const std::int64_t ms)
    {
        return std::format("{}:{:02}.{}", ms / 60000, ms / 1000 % 60, ms / 100 % 10);
    }
}

bool SessionCard::Copy(const std::vector<Fight> &fights)
{
    const auto kills = std::ranges::count_if(fights, &Fight::is_kill);
    auto fight_ms = std::int64_t{0};
    for (const auto &fight : fights)
        fight_ms += fight.ms;
    const auto height = TOP + static_cast<float>(fights.size()) * ROW_HEIGHT + FOOTER_HEIGHT;
    const auto today = std::chrono::zoned_time{std::chrono::current_zone(), std::chrono::system_clock::now()};

    const auto png = Picture::Draw(WIDTH, static_cast<int>(height), Picture::COPY_SCALE, [&](Gdiplus::Graphics &, Picture::Painter &painter)
                                   {
                                       const auto right = WIDTH - MARGIN;
                                       painter.Panel(Gdiplus::RectF(2.0f, 2.0f, WIDTH - 4.0f, height - 4.0f), 20.0f, BACKGROUND, TILE_COLOR);
                                       painter.Text("Session Summary", MARGIN, 22.0f, 30.0f, WHITE);
                                       /* a raid night can go past midnight */
                                       painter.Text(std::format("{:%d.%m.%Y}", std::chrono::floor<std::chrono::days>(today.get_local_time() - std::chrono::hours{6})),
                                                    right, 34.0f, 16.0f, MUTED, Align::Right);

                                       const auto tile = [&](const int index, const char *label, const std::string &value, const Gdiplus::Color &color)
                                       {
                                           const auto width = (right - MARGIN - 24.0f) / 3.0f;
                                           const auto x = MARGIN + static_cast<float>(index) * (width + 12.0f);
                                           painter.Panel(Gdiplus::RectF(x, 74.0f, width, 76.0f), 12.0f, TILE_COLOR, TILE_COLOR);
                                           painter.Text(label, x + width * 0.5f, 82.0f, 13.0f, MUTED, Align::Center);
                                           painter.Text(value, x + width * 0.5f, 102.0f, 30.0f, color, Align::Center);
                                       };
                                       tile(0, "KILLS", std::to_string(kills), KILL_COLOR);
                                       tile(1, "WIPES", std::to_string(fights.size() - kills), WIPE_COLOR);
                                       tile(2, "TIME IN FIGHTS", time_text(fight_ms), WHITE);

                                       auto y = TOP;
                                       for (const auto &fight : fights)
                                       {
                                           painter.Text(fight.boss, MARGIN, y, 16.0f, WHITE, Align::Left, 220.0f);
                                           painter.Text(fight.is_kill ? "Kill" : "Wipe", 260.0f, y, 16.0f, fight.is_kill ? KILL_COLOR : WIPE_COLOR);
                                           painter.Text(time_text(fight.ms), 380.0f, y, 16.0f, WHITE, Align::Right);
                                           if (fight.difference.has_value())
                                               painter.Text((*fight.difference < 0 ? "-" : "+") + time_text(std::abs(*fight.difference)), 460.0f, y, 14.0f,
                                                            *fight.difference < 0 ? KILL_COLOR : MUTED, Align::Right);
                                           painter.Text(fight.log, right, y, 14.0f, MUTED, Align::Right, right - 480.0f, false);
                                           y += ROW_HEIGHT;
                                       }
                                       painter.Text("GW2 HelperBox++", right, height - 36.0f, 16.0f, MUTED, Align::Right); });
    return !png.empty() && Picture::CopyToClipboard(png);
}
