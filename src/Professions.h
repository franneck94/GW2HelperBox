#pragma once

#include <filesystem>
#include <span>
#include <string_view>

#include "imgui.h"

struct Profession
{
    const char *name;
    const char *armor_weight; // as in the skins of the API
    ImVec4 color;
    const char *icon_url; // white, to be tinted
};

/* An elite specialization, or a profession without one */
struct Specialization
{
    const char *name;
    const char *profession;
    const char *icon_url; // like in Profession
};

namespace Professions
{
    std::span<const Profession> All();
    /* nullptr if there is no such profession */
    const Profession *Find(std::string_view name);
    /* Of the character that is being played, nullptr if it is not known (yet). */
    const Profession *Current();
    /* Empty if it is not known (yet). */
    std::string_view CurrentRace();
    /* All professions, each followed by its elite specializations. */
    std::span<const Specialization> Specializations();

    /* Keeps the space free while the icon is loading. */
    void RenderIcon(const Profession &profession, float size);
    void RenderIcon(const Specialization &specialization, float size, float alpha = 1.0f);
    /* Large and colored, to be used in pictures. Returns false as long as it is loading. */
    bool LoadPicture(const Specialization &specialization, std::filesystem::path &path);
}
