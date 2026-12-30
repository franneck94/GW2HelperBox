#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include <Windows.h>
#include <bcrypt.h>

#include "httpclient/httpclient.h"

#include "Icons.h"
#include "SkinPictureData.h"
#include "SkinPictures.h"

namespace
{
    constexpr std::array<const char *, 5> RACES = {"asura", "charr", "human", "norn", "sylvari"};
    constexpr auto ASURA = 0;
    constexpr auto CHARR = 1;
    constexpr auto HUMAN = 2;
    constexpr auto NORN = 3;

    /* Where an armor piece is, in percent of the height of the body */
    struct Region
    {
        int inner; // from the center of the body to both sides, more than 0 if there is one piece on each side
        int outer;
        int top; // from the top of the head
        int bottom;
    };

    /* In the order of SkinPictureData::ArmorSkin::slot, and a long coat at the end */
    constexpr auto COAT = 2;
    constexpr auto LONG_COAT = 6;
    using Regions = std::array<Region, 7>;

    constexpr Regions HUMAN_REGIONS = {{{0, 12, -12, 17}, {0, 19, 6, 31}, {0, 17, 10, 55}, {5, 20, 30, 59}, {0, 19, 34, 86}, {0, 20, 66, 102}, {0, 19, 10, 86}}}; // also for norn women and sylvari
    constexpr Regions NORN_MALE_REGIONS = {{{0, 14, -12, 17}, {0, 27, 5, 32}, {0, 22, 9, 58}, {13, 28, 33, 65}, {0, 22, 40, 88}, {0, 22, 68, 102}, {0, 24, 9, 88}}};
    constexpr Regions ASURA_REGIONS = {{{0, 21, -13, 30}, {0, 23, 26, 47}, {0, 18, 28, 74}, {9, 24, 44, 79}, {0, 19, 52, 92}, {0, 23, 74, 103}, {0, 21, 28, 94}}};
    constexpr Regions CHARR_FRONT_REGIONS = {{{0, 17, -16, 34}, {0, 35, 8, 38}, {0, 24, 18, 64}, {19, 36, 43, 77}, {0, 25, 47, 88}, {0, 28, 74, 102}, {0, 26, 18, 90}}};
    constexpr Regions CHARR_BACK_REGIONS = {{{0, 17, -15, 15}, {0, 36, -2, 31}, {0, 24, 4, 53}, {22, 42, 36, 76}, {0, 26, 40, 88}, {0, 28, 74, 103}, {0, 27, 4, 90}}}; // the head is lower than the shoulders

    /* The pictures of a set have an index for the race, the gender and the side. */
    int race_of(const int index)
    {
        return index / 4;
    }

    bool is_male(const int index)
    {
        return index / 2 % 2 == 1;
    }

    bool is_from_behind(const int index)
    {
        return index % 2 == 1;
    }

    const Regions &regions_of(const int index)
    {
        if (race_of(index) == ASURA)
            return ASURA_REGIONS;
        if (race_of(index) == CHARR)
            return is_from_behind(index) ? CHARR_BACK_REGIONS : CHARR_FRONT_REGIONS;
        return race_of(index) == NORN && is_male(index) ? NORN_MALE_REGIONS : HUMAN_REGIONS;
    }

    /* The index of the front picture, nothing if there is no character with a picture of both sides */
    std::optional<int> closest_character(const SkinPictures::Look &look, const auto &exists)
    {
        std::optional<int> best;
        auto best_score = -1;
        for (auto front = 0; front < static_cast<int>(RACES.size()) * 4; front += 2)
        {
            const auto score = (race_of(front) == look.race) * 4 + (is_male(front) == look.is_male) * 2 + (race_of(front) == HUMAN);
            if (score > best_score && exists(front) && exists(front + 1))
            {
                best = front;
                best_score = score;
            }
        }
        return best;
    }

    std::string file_name(const SkinPictureData::ArmorSet &set, const int index)
    {
        return std::format("{} {} {} {}.jpg", set.name, RACES[race_of(index)], is_male(index) ? "male" : "female", is_from_behind(index) ? "back" : "front");
    }

    /* Only the parts of the picture where the skin is */
    SkinPictures::Picture cut_out(const SkinPictureData::ArmorSkin &skin, const int index)
    {
        const auto &set = SkinPictureData::ARMOR_SETS[skin.set];
        const auto &region = regions_of(index)[skin.slot == COAT && set.has_long_coat ? LONG_COAT : skin.slot];
        const auto &body = set.bodies[index];
        const auto area = [&body, &region](const int left, const int right)
        {
            const auto position = [&body](const int x, const int y)
            { return ImVec2((body.center + body.height * x * 0.01f) * 0.001f, (body.head + body.height * y * 0.01f) * 0.001f); };
            return SkinPictures::Area{position(left, region.top), position(right, region.bottom)};
        };

        auto picture = SkinPictures::Picture{file_name(set, index), {}, 1000.0f / body.height};
        if (region.inner > 0)
            picture.areas = {area(-region.outer, -region.inner), area(region.inner, region.outer)};
        else
            picture.areas = {area(-region.outer, region.outer)};
        return picture;
    }

    const auto *find_skin(const auto &entries, const int skin_id)
    {
        const auto *entry = std::ranges::lower_bound(entries, skin_id, {}, [](const auto &candidate)
                                                     { return candidate.skin_id; });
        return entry != std::end(entries) && entry->skin_id == skin_id ? entry : nullptr;
    }
}

SkinPictures::Picture SkinPictures::OfPiece(const int skin_id, const std::string &skin_name, const bool is_armor)
{
    if (const auto *picture = find_skin(SkinPictureData::PICTURES, skin_id); picture != nullptr)
        return Picture{picture->file};
    return Picture{is_armor ? std::string{} : skin_name + ".jpg"};
}

std::vector<SkinPictures::Picture> SkinPictures::OfArmorSet(const int skin_id, const Look &look)
{
    const auto *skin = find_skin(SkinPictureData::ARMOR_SKINS, skin_id);
    if (skin == nullptr)
        return {};

    const auto &set = SkinPictureData::ARMOR_SETS[skin->set];
    const auto front = closest_character(look, [&set](const int index)
                                         { return (set.pictures >> index & 1) != 0; });
    return front.has_value() ? std::vector{Picture{file_name(set, *front)}, Picture{file_name(set, *front + 1)}} : std::vector<Picture>{};
}

std::vector<SkinPictures::Picture> SkinPictures::OfArmorSkin(const int skin_id, const Look &look)
{
    const auto *skin = find_skin(SkinPictureData::ARMOR_SKINS, skin_id);
    if (skin == nullptr)
        return {};

    const auto &set = SkinPictureData::ARMOR_SETS[skin->set];
    const auto front = closest_character(look, [&set](const int index)
                                         { return set.bodies[index].height > 0; });
    return front.has_value() ? std::vector{cut_out(*skin, *front), cut_out(*skin, *front + 1)} : OfArmorSet(skin_id, look);
}

/* https://www.mediawiki.org/wiki/Manual:$wgHashedUploadDirectory */
std::string SkinPictures::Url(std::string file)
{
    if (file.empty())
        return {};

    std::ranges::replace(file, ' ', '_');
    file[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(file[0])));
    std::array<unsigned char, 16> hash = {};
    BCryptHash(BCRYPT_MD5_ALG_HANDLE, nullptr, 0, reinterpret_cast<unsigned char *>(file.data()), static_cast<unsigned long>(file.size()), hash.data(), static_cast<unsigned long>(hash.size()));

    return std::format("https://wiki.guildwars2.com/images/{:x}/{:02x}/{}", hash[0] >> 4, hash[0], HTTPClient::EncodeUrl(file));
}

std::string SkinPictures::CacheName(const std::string &file)
{
    return "picture_" + std::to_string(std::hash<std::string>{}(file));
}

bool SkinPictures::LoadSpecialization(const Specialization &specialization, std::filesystem::path &path)
{
    return Icons::Load(std::format("spec_{}", specialization.name), Url(std::format("{} tango icon 200px.png", specialization.name)), path);
}
