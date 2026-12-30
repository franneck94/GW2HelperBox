#pragma once

#include <span>
#include <string_view>

/* Prepared cards of the bosses from resources/boss_cards, see cmake/CardPictures.cmake */
namespace CardPictures
{
    /* The same names as in BossPictures. The bytes of a JPEG file, empty if there is none. */
    std::span<const unsigned char> Find(std::string_view boss);
}
