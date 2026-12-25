#pragma once

#include <algorithm>
#include <array>
#include <string_view>

#include "imgui.h"

#include "Theme.h"

namespace RaidWings
{
    struct Wing
    {
        const char *name;
        ImVec4 color; // similar to the boss icons of Wingman
    };

    /* The first one is wing 1. */
    inline const auto WINGS = std::array{
        Wing{"Spirit Vale", ImVec4(0.86f, 0.38f, 0.38f, 1.0f)},
        Wing{"Salvation Pass", ImVec4(0.88f, 0.58f, 0.30f, 1.0f)},
        Wing{"Stronghold of the Faithful", ImVec4(0.85f, 0.78f, 0.44f, 1.0f)},
        Wing{"Bastion of the Penitent", ImVec4(0.45f, 0.78f, 0.40f, 1.0f)},
        Wing{"Hall of Chains", ImVec4(0.40f, 0.78f, 0.73f, 1.0f)},
        Wing{"Mythwright Gambit", ImVec4(0.45f, 0.60f, 0.95f, 1.0f)},
        Wing{"The Key of Ahdashim", ImVec4(0.85f, 0.48f, 0.80f, 1.0f)},
        Wing{"Mount Balrior", ImVec4(0.63f, 0.52f, 0.98f, 1.0f)},
    };

    /* Silver for wings that are not known yet. */
    inline ImVec4 ColorOf(const std::string_view name)
    {
        const auto wing = std::ranges::find_if(WINGS, [name](const Wing &entry)
                                               { return name == entry.name; });
        return wing == WINGS.end() ? Theme::SILVER_COLOR : wing->color;
    }
}
