#pragma once

#include <string_view>

#include "Wingman.h"

/* One card of the player for raids, strikes, and fractals each, to swipe through */
namespace WingmanCards
{
    void Render(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses);
    /* Slides to the card of "strike" or "fractal", or of raids for all other types. A new player starts with this card, too. */
    void Show(std::string_view type);
    /* The next frame draws all cards again. */
    void Forget();
}
