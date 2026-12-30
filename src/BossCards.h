#pragma once

#include <string>
#include <vector>

#include "imgui.h"

/* Cards with the artwork of raid and strike bosses, a click opens the wiki page of the boss */
namespace BossCards
{
    struct Card
    {
        std::string name;
        std::string label; // in the corner, can be empty
        ImVec4 color;      // of the label and the border
        bool is_done = false;
    };

    struct Group
    {
        std::string name;
        ImVec4 color; // of the title and the frame
        std::vector<Card> cards;
    };

    /* As many next to each other as there is space for. */
    void Render(const std::vector<Card> &cards);
    /* Each group in its own frame */
    void Render(const std::vector<Group> &groups);
}
