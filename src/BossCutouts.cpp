#include <map>

#include "BossCutouts.h"
#include "BossCutouts_data.h"

const BossCutouts::Cutout *BossCutouts::Find(const std::string_view name)
{
    static const auto cutouts = []
    {
        std::map<std::string_view, Cutout> result;
        for (const auto &entry : BOSS_CUTOUTS)
            result.emplace(entry.name, Cutout{entry.art_width, entry.art_height, entry.x, entry.y, entry.width, entry.height,
                                              std::span{BOSS_CUTOUT_DATA + entry.offset, static_cast<std::size_t>(entry.mask_size)},
                                              std::span{BOSS_CUTOUT_DATA + entry.offset + entry.mask_size, static_cast<std::size_t>(entry.art_size)},
                                              ImColor(entry.red, entry.green, entry.blue), entry.card_width});
        return result;
    }();
    const auto cutout = cutouts.find(name);
    return cutout != cutouts.end() ? &cutout->second : nullptr;
}
