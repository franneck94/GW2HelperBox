#pragma once

#include "WingmanContent.h"

/* Saves the cards of the 100 best players as pictures, for a card game with 25 quartets */
namespace WingmanDeck
{
    /* The button for the leaderboard of this content, or the progress */
    void Render(const WingmanContent::Content &type);
    /* Has to be called in each frame, also while the window is closed. */
    void Update();
    void Shutdown();
}
