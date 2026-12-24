#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <iterator>
#include <string>
#include <string_view>

#include <Windows.h>
#include <bcrypt.h>

#include "SkinPictureData.h"
#include "SkinPictures.h"

namespace
{
    constexpr std::array<const char *, 5> RACES = {"asura", "charr", "human", "norn", "sylvari"};
    constexpr auto HUMAN = 2;

    const auto *find_skin(const auto &entries, const int skin_id)
    {
        const auto *entry = std::ranges::lower_bound(entries, skin_id, {}, [](const auto &candidate)
                                                     { return candidate.skin_id; });
        return entry != std::end(entries) && entry->skin_id == skin_id ? entry : nullptr;
    }
}

std::string SkinPictures::OfPiece(const int skin_id, const std::string &skin_name, const bool is_armor)
{
    if (const auto *picture = find_skin(SkinPictureData::PICTURES, skin_id); picture != nullptr)
        return picture->file;
    return is_armor ? std::string{} : skin_name + ".jpg";
}

std::string SkinPictures::OfArmorSet(const int skin_id, const Look &look)
{
    const auto *skin = find_skin(SkinPictureData::ARMOR_SKINS, skin_id);
    if (skin == nullptr)
        return {};

    const auto &set = SkinPictureData::ARMOR_SETS[skin->set];
    std::string best_file;
    auto best_score = -1;
    for (auto index = 0; index < static_cast<int>(RACES.size()) * 4; ++index)
    {
        if ((set.pictures >> index & 1) == 0)
            continue;

        const auto race = index / 4;
        const auto is_male = index / 2 % 2 == 1;
        const auto from_behind = index % 2 == 1;
        const auto score = (from_behind == look.from_behind) * 8 + (race == look.race) * 4 + (is_male == look.is_male) * 2 + (race == HUMAN);
        if (score > best_score)
        {
            best_score = score;
            best_file = std::format("{} {} {} {}.jpg", set.name, RACES[race], is_male ? "male" : "female", from_behind ? "back" : "front");
        }
    }
    return best_file;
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

    auto url = std::format("https://wiki.guildwars2.com/images/{:x}/{:02x}/", hash[0] >> 4, hash[0]);
    for (const auto character : file)
    {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x80 && (std::isalnum(byte) || std::string_view{"-_.~"}.contains(character)))
            url += character;
        else
            url += std::format("%{:02X}", byte);
    }
    return url;
}
