#include <algorithm>
#include <array>

#include "Icons.h"
#include "Professions.h"
#include "Shared.h"

namespace
{
    /* in the order of Mumble::EProfession, which starts with None */
    const std::array PROFESSIONS = {
        Profession{"Guardian", "Heavy", ImVec4(0.45f, 0.76f, 0.85f, 1.0f), "https://render.guildwars2.com/file/C32BE61FC55C962524624F643897ECF1A9C80462/156634.png"},
        Profession{"Warrior", "Heavy", ImVec4(1.00f, 0.82f, 0.40f, 1.0f), "https://render.guildwars2.com/file/0A97E13F29B3597A447EEC04A09BE5BD699A2250/156643.png"},
        Profession{"Engineer", "Medium", ImVec4(0.82f, 0.61f, 0.35f, 1.0f), "https://render.guildwars2.com/file/5CCB361F44CCC7256132405D31E3A24DACCF440A/156632.png"},
        Profession{"Ranger", "Medium", ImVec4(0.55f, 0.86f, 0.51f, 1.0f), "https://render.guildwars2.com/file/49B10316B424F4E20139EB5E51ADCF24A8724E9B/156640.png"},
        Profession{"Thief", "Medium", ImVec4(0.75f, 0.56f, 0.58f, 1.0f), "https://render.guildwars2.com/file/F9EC00E23F630D6DB20CDA985592EC010E2A5705/156641.png"},
        Profession{"Elementalist", "Light", ImVec4(0.96f, 0.54f, 0.53f, 1.0f), "https://render.guildwars2.com/file/77B793123251931AFF9FCA24C07E0F704BC4DA49/156630.png"},
        Profession{"Mesmer", "Light", ImVec4(0.71f, 0.47f, 0.84f, 1.0f), "https://render.guildwars2.com/file/E43730AD49A903C3A1B4F27E41DE04EA51A775EC/156636.png"},
        Profession{"Necromancer", "Light", ImVec4(0.32f, 0.65f, 0.44f, 1.0f), "https://render.guildwars2.com/file/AE56F8670807B87CF6EEE3FC7E6CB9710959E004/156638.png"},
        Profession{"Revenant", "Heavy", ImVec4(0.82f, 0.43f, 0.35f, 1.0f), "https://render.guildwars2.com/file/7C9309BE7A2A48C6A9FBCC70CC1EBEBFD7593C05/961390.png"},
    };

    /* in the order of Mumble::ERace */
    constexpr std::array<std::string_view, 5> RACES = {"Asura", "Charr", "Human", "Norn", "Sylvari"};
}

std::span<const Profession> Professions::All()
{
    return PROFESSIONS;
}

const Profession *Professions::Find(const std::string_view name)
{
    const auto profession = std::ranges::find(PROFESSIONS, name, &Profession::name);
    return profession != PROFESSIONS.end() ? &*profession : nullptr;
}

const Profession *Professions::Current()
{
    if (Globals::MumbleIdentity == nullptr)
        return nullptr;

    const auto index = static_cast<size_t>(Globals::MumbleIdentity->Profession);
    return index >= 1 && index <= PROFESSIONS.size() ? &PROFESSIONS[index - 1] : nullptr;
}

std::string_view Professions::CurrentRace()
{
    if (Current() == nullptr)
        return {};

    const auto index = static_cast<size_t>(Globals::MumbleIdentity->Race);
    return index < RACES.size() ? RACES[index] : std::string_view{};
}

void Professions::RenderIcon(const Profession &profession, const float size, const float alpha)
{
    const auto &color = profession.color;
    const auto *texture = Icons::FromUrl(std::string("profession_") + profession.name, profession.icon_url);
    if (texture != nullptr && texture->Resource != nullptr)
        ImGui::Image((ImTextureID)texture->Resource, ImVec2(size, size), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ImVec4(color.x, color.y, color.z, alpha));
    else
        ImGui::Dummy(ImVec2(size, size));
}
