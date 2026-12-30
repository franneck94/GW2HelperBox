#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "RaiderCard.h"
#include "Wingman.h"
#include "WingmanContent.h"

/* One card of the player for raids, strikes, and fractals each, to swipe through */
namespace WingmanCards
{
    /* The own player can choose the bosses on the cards. */
    void Render(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, bool is_own);
    /* Everything on the card of a player. Returns false as long as something is loading. Without a spec, the player has no kills there.
       Cards of the Top 100 export do not pick bosses of wing 4. */
    bool Collect(const std::string &account, const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const WingmanContent::Content &type, RaiderCard::Content &content, bool is_deck = false);
    /* Slides to the card of "strike" or "fractal", or of raids for all other types. A new player starts with this card, too. */
    void Show(std::string_view type);
    /* A button that copies the cards of these players as one picture, as soon as all of them are loaded */
    void RenderSquadCopy(const std::vector<std::string> &accounts, const Wingman::Bosses &bosses, const WingmanContent::Content &type);
    /* The next frame draws all cards again. */
    void Forget();
}
