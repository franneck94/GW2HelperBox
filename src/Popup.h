#pragma once

#include <functional>
#include <string>

#include "nexus/Nexus.h"

#include "imgui.h"

struct Popup
{
    std::string id;
    std::string title;
    ImVec4 color;
    const Texture_t *icon = nullptr;
    char icon_letter = '?'; // shown instead of a missing icon
    bool on_right_side = false;
    float width = 260.0f; // before scaling
    float age = 0.0f;     // seconds
    float duration = 10.0f;

    /* Slides in and out at the edge of the screen and moves the offset below itself. Returns false when it is over or was clicked away. */
    bool Render(float &offset_y, const std::function<void()> &render_content) const;
};
