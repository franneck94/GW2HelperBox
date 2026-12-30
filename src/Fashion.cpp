#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <future>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "nlohmann/json.hpp"

#include "Fashion.h"
#include "Icons.h"
#include "ItemPrices.h"
#include "OutfitCard.h"
#include "Professions.h"
#include "Settings.h"
#include "Shared.h"
#include "SkinItemData.h"
#include "SkinPictures.h"
#include "Theme.h"

using json = nlohmann::json;

namespace
{
    constexpr auto BATCH_SIZE = 200; // the most IDs the API accepts at once
    constexpr auto DYE_CHANNELS = 4;
    constexpr auto DYE_REMOVER_ID = 1;
    constexpr auto FIRST_STOP_SECONDS = 0.5;
    constexpr auto STOP_INTERVAL_SECONDS = 0.15;
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);

    enum Slot
    {
        Helm,
        Shoulders,
        Coat,
        Gloves,
        Leggings,
        Boots,
        Back,
        MainHand,
        OffHand,
        Aquabreather,
        AquaticWeapon,
        SlotCount,
    };
    constexpr std::array<const char *, SlotCount> SLOT_NAMES = {"Helm", "Shoulders", "Chest", "Gloves", "Leggings", "Boots", "Back", "Main Hand", "Off Hand", "Aquabreather", "Aquatic"};
    constexpr std::array<const char *, MainHand> ARMOR_TYPES = {"Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots", "Back"}; // as in the API

    struct Skin
    {
        int id = 0;
        std::string name;
        std::string icon_url;
        std::string kind;                            // see kind_of()
        std::string rarity;                          // see rarity_of()
        bool is_armor = false;
        std::vector<std::string> races;              // empty for all
        std::array<bool, DYE_CHANNELS> dyeable = {}; // which channels can have a dye
    };

    struct Dye
    {
        int id = DYE_REMOVER_ID;
        std::string name;
        std::array<int, 3> color = {};
        bool is_unlocked = false;
    };

    struct WeaponType
    {
        std::string name;
        bool main_hand = false;
        bool off_hand = false;
        bool two_handed = false;
        bool aquatic = false;
    };

    struct Piece
    {
        std::optional<Skin> skin;
        bool keep = false;
    };

    std::mt19937 random_engine{std::random_device{}()};

    enum class Filter
    {
        All,
        Unlocked,
        Locked,
    };

    /* The visible part of a picture */
    struct Crop
    {
        ImTextureID texture = nullptr;
        ImVec2 uv_start;
        ImVec2 uv_end;
        ImVec2 size;
    };
    using CropRow = std::vector<Crop>;

    std::optional<std::string> loaded_key; // empty before the first request
    std::string error;                     // why the unlocked skins are not known
    std::optional<std::future<std::string>> skin_ids_future;
    std::optional<std::future<std::string>> account_skins_future;
    std::optional<std::future<std::string>> account_dyes_future;
    std::optional<std::future<std::string>> colors_future;
    std::optional<std::future<std::string>> professions_future;
    std::vector<std::future<std::string>> skin_futures;
    size_t skin_batch_count = 0;
    bool is_incomplete = false;

    std::map<std::string, std::vector<Skin>> skins; // all by kind
    std::set<int> unlocked_skins;
    std::vector<Dye> dyes;
    std::map<std::string, std::vector<WeaponType>> weapon_types; // by profession

    const Profession *chosen_profession = nullptr;
    std::array<Piece, SlotCount> pieces;
    std::array<Dye, DYE_CHANNELS> palette;
    bool use_dyes = true;
    bool keep_dyes = false;
    bool unlocked_only = true; // for rolls
    ItemPrices item_prices;
    std::set<int> priced_skins; // skins whose items have a price or a request for it
    double roll_time = 0.0;
    std::string copied_text;

    int selected_slot = Coat;
    std::string browsed_weapon;
    Filter filter = Filter::All;
    char search[64] = {};
    std::optional<int> preview_race; // the one of the character until another one is chosen
    bool show_whole_set = false;

    char outfit_name[64] = {};       // to save it, or the one that was loaded
    std::string confirmed_deletion;  // the outfit that is deleted with the next click
    bool show_card = false;          // instead of the skins
    bool is_copy_requested = false;  // the card is copied as soon as its pictures are loaded
    const char *copy_status = "For Discord";

    bool is_ready(const std::future<std::string> &future)
    {
        return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    bool is_loading()
    {
        return skin_ids_future.has_value() || account_skins_future.has_value() || account_dyes_future.has_value() || colors_future.has_value() || professions_future.has_value() || !skin_futures.empty();
    }

    void request_data()
    {
        loaded_key = Settings::APIKey;
        error.clear();
        is_incomplete = false;
        skins.clear();
        unlocked_skins.clear();
        dyes.clear();
        weapon_types.clear();
        skin_futures.clear();
        skin_batch_count = 0;
        pieces = {};

        skin_ids_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/skins");
        colors_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/colors?lang=en&ids=all");
        /* without this version it leaves out newer weapons */
        professions_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/professions?ids=all&v=latest");
        account_skins_future.reset();
        account_dyes_future.reset();
        if (loaded_key->empty())
            return;

        const auto token = std::wstring(loaded_key->begin(), loaded_key->end());
        account_skins_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/skins?access_token=" + token);
        account_dyes_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/dyes?access_token=" + token);
    }

    void request_skins(const std::vector<int> &skin_ids)
    {
        for (const auto &chunk : skin_ids | std::views::chunk(BATCH_SIZE))
        {
            std::wstring ids;
            for (const auto id : chunk)
                ids += (ids.empty() ? L"" : L",") + std::to_wstring(id);
            skin_futures.push_back(HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/skins?lang=en&ids=" + ids));
        }
        skin_batch_count = skin_futures.size();
    }

    /* The key for the skins that fit into the same slot, like "Heavy Helm", "Back" or "Sword". Empty for everything that is not needed. */
    std::string kind_of(const json &skin)
    {
        const auto type = skin.value("type", std::string{});
        if (type == "Back")
            return type;

        const auto details = skin.value("details", json::object());
        const auto subtype = details.value("type", std::string{});
        if (type == "Weapon")
            return subtype;
        return type == "Armor" ? details.value("weight_class", std::string{}) + " " + subtype : std::string{};
    }

    /* Most skins are "Basic" in the API, their items tell more. */
    std::string rarity_of(const json &skin)
    {
        const auto rarity = skin.value("rarity", std::string{});
        const auto next = std::ranges::upper_bound(SkinItemData::RARITIES, skin.value("id", 0), {}, &SkinItemData::SkinRarity::first_skin_id);
        return rarity == "Basic" && next != std::begin(SkinItemData::RARITIES) ? std::prev(next)->rarity : rarity;
    }

    void store_skins(const json &response)
    {
        for (const auto &entry : response)
        {
            auto skin = Skin{entry.value("id", 0), entry.value("name", std::string{}), entry.value("icon", std::string{}), kind_of(entry),
                             rarity_of(entry), entry.value("type", std::string{}) == "Armor", entry.value("restrictions", std::vector<std::string>{})};
            const auto flags = entry.value("flags", std::vector<std::string>{});
            if (skin.name.empty() || skin.kind.empty() || std::ranges::find(flags, "ShowInWardrobe") == flags.end())
                continue;

            const auto channels = entry.value("details", json::object()).value("dye_slots", json::object()).value("default", json::array());
            for (size_t channel = 0; channel < (std::min)(channels.size(), skin.dyeable.size()); ++channel)
                skin.dyeable[channel] = !channels[channel].is_null();
            skins[skin.kind].push_back(std::move(skin));
        }
    }

    void store_dyes(const json &colors)
    {
        for (const auto &color : colors)
        {
            const auto id = color.value("id", 0);
            if (id != DYE_REMOVER_ID)
                dyes.push_back(Dye{id, color.value("name", std::string{}), color.at("cloth").at("rgb").get<std::array<int, 3>>()});
        }
    }

    void store_weapon_types(const json &professions)
    {
        for (const auto &profession : professions)
        {
            auto &types = weapon_types[profession.at("id").get<std::string>()];
            for (const auto &[name, weapon] : profession.at("weapons").items())
            {
                const auto flags = weapon.at("flags").get<std::vector<std::string>>();
                const auto has_flag = [&flags](const char *flag)
                { return std::ranges::find(flags, flag) != flags.end(); };
                /* spears are still marked as aquatic, but can be used on land */
                const auto on_land = !has_flag("Aquatic") || name == "Spear";
                types.push_back(WeaponType{name, on_land && has_flag("Mainhand"), on_land && has_flag("Offhand"), on_land && has_flag("TwoHand"), has_flag("Aquatic")});
            }
        }
    }

    void store_data()
    {
        try
        {
            if (skin_ids_future.has_value() && is_ready(*skin_ids_future))
                request_skins(json::parse(std::exchange(skin_ids_future, std::nullopt)->get()).get<std::vector<int>>());
            if (account_skins_future.has_value() && is_ready(*account_skins_future))
            {
                const auto response = json::parse(std::exchange(account_skins_future, std::nullopt)->get());
                if (response.is_array())
                    unlocked_skins = response.get<std::set<int>>();
                else
                    error = response.value("text", std::string{"Unexpected response from GW2 API."}) + " (the API key needs the \"unlocks\" permission)";
            }
            if (colors_future.has_value() && is_ready(*colors_future))
                store_dyes(json::parse(std::exchange(colors_future, std::nullopt)->get()));
            if (account_dyes_future.has_value() && is_ready(*account_dyes_future) && !colors_future.has_value())
            {
                const auto response = json::parse(std::exchange(account_dyes_future, std::nullopt)->get());
                const auto ids = response.is_array() ? response.get<std::set<int>>() : std::set<int>{};
                for (auto &dye : dyes)
                    dye.is_unlocked = ids.contains(dye.id);
            }
            if (professions_future.has_value() && is_ready(*professions_future))
                store_weapon_types(json::parse(std::exchange(professions_future, std::nullopt)->get()));

            /* one per frame, so that the game does not stutter */
            const auto batch = std::ranges::find_if(skin_futures, is_ready);
            if (batch != skin_futures.end())
            {
                const auto response = batch->get();
                skin_futures.erase(batch);
                store_skins(json::parse(response));
                if (skin_futures.empty())
                {
                    for (auto &[kind, entries] : skins)
                        std::ranges::sort(entries, {}, &Skin::name);
                }
            }
        }
        catch (const std::exception &)
        {
            is_incomplete = true;
        }
    }

    template <typename Entries>
    const auto &random_entry(const Entries &entries)
    {
        return entries[std::uniform_int_distribution<size_t>{0, entries.size() - 1}(random_engine)];
    }

    bool is_unlocked(const Skin &skin)
    {
        return unlocked_skins.contains(skin.id);
    }

    bool rolls_unlocked_only()
    {
        return unlocked_only && !unlocked_skins.empty();
    }

    /* Cultural armor only fits the race it belongs to. */
    std::vector<const Skin *> wearable_skins(const std::string &kind)
    {
        std::vector<const Skin *> wearable;
        const auto entry = skins.find(kind);
        if (entry == skins.end())
            return wearable;

        for (const auto &skin : entry->second)
        {
            if (rolls_unlocked_only() && !is_unlocked(skin))
                continue;
            if (skin.races.empty() || std::ranges::find(skin.races, Professions::CurrentRace()) != skin.races.end())
                wearable.push_back(&skin);
        }
        return wearable;
    }

    std::optional<Skin> random_skin(const std::string &kind)
    {
        const auto wearable = wearable_skins(kind);
        return wearable.empty() ? std::nullopt : std::optional<Skin>{*random_entry(wearable)};
    }

    std::optional<Skin> random_weapon(const auto &fits_slot)
    {
        std::vector<std::string> kinds;
        for (const auto &type : weapon_types[chosen_profession->name])
        {
            if (fits_slot(type) && !wearable_skins(type.name).empty())
                kinds.push_back(type.name);
        }
        return kinds.empty() ? std::nullopt : random_skin(random_entry(kinds));
    }

    bool is_two_handed(const std::optional<Skin> &weapon)
    {
        return weapon.has_value() && std::ranges::any_of(weapon_types[chosen_profession->name], [&weapon](const WeaponType &type)
                                                         { return type.name == weapon->kind && type.two_handed; });
    }

    std::string armor_kind(const int slot)
    {
        if (slot == Back)
            return ARMOR_TYPES[slot];
        return std::string(chosen_profession->armor_weight) + " " + (slot == Aquabreather ? "HelmAquatic" : ARMOR_TYPES[slot]);
    }

    /* Nothing that is only visible under water */
    void roll()
    {
        for (auto slot = 0; slot < static_cast<int>(ARMOR_TYPES.size()); ++slot)
        {
            if (!pieces[slot].keep)
                pieces[slot].skin = random_skin(armor_kind(slot));
        }
        outfit_name[0] = '\0';

        auto &main_hand = pieces[MainHand];
        auto &off_hand = pieces[OffHand];
        const auto keeps_off_hand = off_hand.keep && off_hand.skin.has_value();
        if (!main_hand.keep)
            main_hand.skin = random_weapon([keeps_off_hand](const WeaponType &type)
                                           { return type.main_hand || (type.two_handed && !keeps_off_hand); });
        if (is_two_handed(main_hand.skin))
            off_hand = {};
        else if (!keeps_off_hand)
            off_hand.skin = random_weapon([](const WeaponType &type)
                                          { return type.off_hand; });

        auto available_dyes = dyes;
        if (rolls_unlocked_only())
            std::erase_if(available_dyes, [](const Dye &dye)
                          { return !dye.is_unlocked; });
        if (!keep_dyes && !available_dyes.empty())
            std::ranges::generate(palette, [&available_dyes]
                                  { return random_entry(available_dyes); });
        roll_time = ImGui::GetTime();
        copied_text.clear();
    }

    /* A chosen skin stays in the next rolls. */
    void choose(const Skin &skin)
    {
        pieces[selected_slot] = Piece{skin, true};
        if (selected_slot == MainHand && is_two_handed(skin))
            pieces[OffHand] = {};
        else if (selected_slot == OffHand && is_two_handed(pieces[MainHand].skin))
            pieces[MainHand] = {};
        copied_text.clear();
    }

    bool is_spinning(const int slot)
    {
        return slot < Aquabreather && !pieces[slot].keep && ImGui::GetTime() - roll_time < FIRST_STOP_SECONDS + STOP_INTERVAL_SECONDS * slot;
    }

    auto items_with(const Skin &skin)
    {
        return std::ranges::equal_range(SkinItemData::ITEMS, skin.id, {}, &SkinItemData::SkinItem::skin_id);
    }

    void request_prices()
    {
        std::vector<int> item_ids;
        for (const auto &piece : pieces)
        {
            if (piece.skin.has_value() && priced_skins.insert(piece.skin->id).second)
                item_ids.append_range(items_with(*piece.skin) | std::views::transform(&SkinItemData::SkinItem::item_id));
        }
        item_prices.Request(item_ids);
    }

    /* The cheapest item with this skin on the trading post, nothing if nobody sells one right now */
    std::optional<int> price_of(const Skin &skin)
    {
        std::optional<int> lowest;
        for (const auto &entry : items_with(skin))
        {
            const auto *price = item_prices.Find(entry.item_id);
            if (price != nullptr && price->instant_buy > 0)
                lowest = (std::min)(lowest.value_or(price->instant_buy), price->instant_buy);
        }
        return lowest;
    }

    std::string encode_base64(const std::vector<uint8_t> &bytes)
    {
        constexpr std::string_view CHARACTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string text;
        for (size_t start = 0; start < bytes.size(); start += 3)
        {
            const auto count = (std::min)(bytes.size() - start, size_t{3});
            auto bits = 0u;
            for (size_t index = 0; index < 3; ++index)
                bits = bits << 8 | (index < count ? bytes[start + index] : 0u);
            for (size_t index = 0; index < 4; ++index)
                text += index <= count ? CHARACTERS[bits >> (18 - index * 6) & 63] : '=';
        }
        return text;
    }

    /* https://wiki.guildwars2.com/wiki/Chat_link_format#Skin_links */
    std::string skin_link(const int skin_id)
    {
        constexpr uint8_t SKIN = 0x0A;
        const auto id = static_cast<uint32_t>(skin_id);
        return "[&" + encode_base64({SKIN, static_cast<uint8_t>(id), static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id >> 16), static_cast<uint8_t>(id >> 24)}) + "]";
    }

    /* https://wiki.guildwars2.com/wiki/Chat_link_format#Wardrobe_template_link */
    std::string template_link()
    {
        constexpr uint8_t WARDROBE_TEMPLATE = 0x0F;
        constexpr auto ALL_VISIBLE = 0x7FFF;
        std::vector<uint8_t> bytes = {WARDROBE_TEMPLATE};
        const auto add = [&bytes](const int value)
        {
            bytes.push_back(static_cast<uint8_t>(value & 0xFF));
            bytes.push_back(static_cast<uint8_t>(value >> 8 & 0xFF));
        };
        const auto add_skin = [&add](const Piece &piece)
        { add(piece.skin.has_value() ? piece.skin->id : 0); };
        const auto add_dyed_skin = [&](const Piece &piece)
        {
            add_skin(piece);
            for (size_t channel = 0; channel < palette.size(); ++channel)
                add(use_dyes && piece.skin.has_value() && piece.skin->dyeable[channel] ? palette[channel].id : DYE_REMOVER_ID);
        };

        add_skin(pieces[Aquabreather]);
        for (const auto slot : {Back, Coat, Boots, Gloves, Helm, Leggings, Shoulders})
            add_dyed_skin(pieces[slot]);
        add_dyed_skin({}); // outfit
        add_skin(pieces[AquaticWeapon]);
        add(0); // second aquatic weapon
        add_skin(pieces[MainHand]);
        add_skin(pieces[OffHand]);
        add(0); // second weapon set
        add(0);
        add(ALL_VISIBLE);
        return "[&" + encode_base64(bytes) + "]";
    }

    void render_profession_combo()
    {
        ImGui::SetNextItemWidth(Theme::Scaled(150.0f));
        if (!Theme::BeginCombo("##FashionClass", chosen_profession->name))
            return;

        for (const auto &profession : Professions::All())
        {
            Professions::RenderIcon(profession, ImGui::GetTextLineHeight());
            ImGui::SameLine();
            if (ImGui::Selectable(profession.name, &profession == chosen_profession) && &profession != chosen_profession)
            {
                chosen_profession = &profession;
                pieces = {};
                outfit_name[0] = '\0';
            }
        }
        ImGui::EndCombo();
    }

    void render_icon(const Skin &skin, const float size, const float alpha = 1.0f)
    {
        const auto *icon = Icons::FromUrl("skin_" + std::to_string(skin.id), skin.icon_url);
        if (icon != nullptr && icon->Resource != nullptr)
            ImGui::Image((ImTextureID)icon->Resource, ImVec2(size, size), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ImVec4(1.0f, 1.0f, 1.0f, alpha));
        else
            ImGui::Dummy(ImVec2(size, size));
        const auto &color = Theme::RarityColor(skin.rarity);
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, alpha)), Theme::Scaled(3.0f), 0,
                                            (std::max)(size * 0.04f, 1.0f));
    }

    /* Shows random names until the slot stops. */
    void render_skin(const int slot)
    {
        const auto size = Theme::Scaled(24.0f);
        const auto &skin = pieces[slot].skin;
        if (!skin.has_value() || is_spinning(slot))
        {
            ImGui::Dummy(ImVec2(size, size));
            ImGui::SameLine();
            if (skin.has_value())
            {
                const auto &candidates = skins[skin->kind];
                const auto step = static_cast<size_t>(ImGui::GetTime() * 20.0) * 7919 + static_cast<size_t>(slot) * 31;
                ImGui::TextDisabled("%s", candidates[step % candidates.size()].name.c_str());
            }
            else
                ImGui::TextDisabled(slot == OffHand && is_two_handed(pieces[MainHand].skin) ? "Two-handed weapon" : "-");
            return;
        }

        render_icon(*skin, size);
        ImGui::SameLine();
        ImGui::TextUnformatted(skin->name.c_str());
    }

    void render_palette()
    {
        const auto size = Theme::Scaled(24.0f);
        for (const auto &dye : palette)
        {
            const auto &[red, green, blue] = dye.color;
            const auto position = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(size * 1.6f, size));
            ImGui::GetWindowDrawList()->AddRectFilled(position, ImVec2(position.x + size * 1.6f, position.y + size), IM_COL32(red, green, blue, 255), 4.0f);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", dye.name.c_str());
            ImGui::SameLine();
        }
        ImGui::NewLine();
    }

    void render_skin_price(const Skin &skin)
    {
        if (const auto price = price_of(skin); price.has_value())
            Theme::CoinText(*price);
        else
            ImGui::TextDisabled(items_with(skin).empty() ? "not on the trading post" : "nobody sells it right now");
    }

    /* What the skins cost that are not unlocked, or all of them if the unlocked ones are not known. */
    void render_outfit_price(const float width)
    {
        std::map<int, const Skin *> missing; // the same skin can be in both hands
        auto has_skins = false;
        auto spins = false;
        for (auto slot = 0; slot < SlotCount; ++slot)
        {
            const auto &skin = pieces[slot].skin;
            if (!skin.has_value())
                continue;
            has_skins = true;
            spins = spins || is_spinning(slot);
            if (!is_unlocked(*skin))
                missing[skin->id] = &*skin;
        }
        if (!has_skins)
            return;

        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        if (spins || item_prices.IsLoading())
            ImGui::TextDisabled(spins ? "Rolling..." : "Loading the prices...");
        else if (missing.empty())
            ImGui::TextColored(Theme::AccentColor(), "You have all of these skins.");
        else
        {
            auto total = 0LL;
            size_t sold_count = 0;
            for (const auto *skin : missing | std::views::values)
            {
                const auto price = price_of(*skin);
                total += price.value_or(0);
                sold_count += price.has_value() ? 1 : 0;
            }

            ImGui::BeginGroup();
            ImGui::TextUnformatted(unlocked_skins.empty() ? "Price of the skins" : "Price of the missing skins");
            ImGui::SameLine(0.0f, Theme::Scaled(6.0f));
            if (sold_count > 0)
                Theme::CoinText(total);
            else
                ImGui::TextDisabled("-");
            if (sold_count < missing.size())
                ImGui::TextDisabled("%zu of %zu can't be bought on the trading post", missing.size() - sold_count, missing.size());
            ImGui::EndGroup();
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                for (const auto *skin : missing | std::views::values)
                {
                    ImGui::TextUnformatted(skin->name.c_str());
                    ImGui::SameLine(Theme::Scaled(220.0f));
                    render_skin_price(*skin);
                }
                ImGui::EndTooltip();
            }
            if (item_prices.HasFailures())
                ImGui::TextColored(ERROR_COLOR, "Some prices could not be loaded.");
        }
        ImGui::PopTextWrapPos();
    }

    void render_outfit(const float width)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("FashionTable", 3, flags, ImVec2(width, 0.0f)))
            return;

        ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(90.0f));
        ImGui::TableSetupColumn("Skin", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Keep", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(45.0f));
        ImGui::TableHeadersRow();
        const auto render_row = [](const char *name, const int slot, const auto &render_content, bool *keep)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (slot == SlotCount)
            {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(name);
            }
            else if (ImGui::Selectable(name, slot == selected_slot, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowItemOverlap, ImVec2(0.0f, Theme::Scaled(24.0f))))
            {
                selected_slot = slot;
                show_card = false;
            }
            ImGui::TableNextColumn();
            render_content();
            ImGui::TableNextColumn();
            if (keep != nullptr)
                Theme::Checkbox((std::string("##Keep") + name).c_str(), keep);
        };
        for (auto slot = 0; slot < SlotCount; ++slot)
            render_row(SLOT_NAMES[slot], slot, [slot]
                       { render_skin(slot); }, pieces[slot].skin.has_value() ? &pieces[slot].keep : nullptr);
        if (use_dyes && palette.front().id != DYE_REMOVER_ID)
            render_row("Dyes", SlotCount, render_palette, &keep_dyes);
        ImGui::EndTable();
        render_outfit_price(width);
    }

    bool has_skins()
    {
        return std::ranges::any_of(pieces, [](const Piece &piece)
                                   { return piece.skin.has_value(); });
    }

    auto find_outfit(const std::string_view name)
    {
        return std::ranges::find(Settings::SavedOutfits, name, &SavedOutfit::name);
    }

    std::string unused_outfit_name()
    {
        for (auto number = 1;; ++number)
        {
            if (auto name = std::format("{} {}", chosen_profession->name, number); find_outfit(name) == Settings::SavedOutfits.end())
                return name;
        }
    }

    /* Replaces the one with the same name. */
    void save_outfit()
    {
        if (outfit_name[0] == '\0')
            std::snprintf(outfit_name, sizeof(outfit_name), "%s", unused_outfit_name().c_str());

        auto outfit = SavedOutfit{outfit_name, chosen_profession->name};
        for (const auto &piece : pieces)
            outfit.skin_ids.push_back(piece.skin.has_value() ? piece.skin->id : 0);
        if (use_dyes)
            outfit.dye_ids.assign_range(palette | std::views::transform(&Dye::id));
        if (const auto saved = find_outfit(outfit.name); saved != Settings::SavedOutfits.end())
            *saved = std::move(outfit);
        else
            Settings::SavedOutfits.push_back(std::move(outfit));
        Settings::Save(Globals::SettingsPath);
    }

    void load_outfit(const SavedOutfit &outfit)
    {
        if (const auto *profession = Professions::Find(outfit.profession); profession != nullptr)
            chosen_profession = profession;

        pieces = {};
        for (const auto &entry : skins | std::views::values | std::views::join)
        {
            for (size_t slot = 0; slot < (std::min)(outfit.skin_ids.size(), pieces.size()); ++slot)
            {
                if (outfit.skin_ids[slot] == entry.id)
                    pieces[slot].skin = entry;
            }
        }
        use_dyes = !outfit.dye_ids.empty();
        for (size_t channel = 0; channel < (std::min)(outfit.dye_ids.size(), palette.size()); ++channel)
        {
            const auto dye = std::ranges::find(dyes, outfit.dye_ids[channel], &Dye::id);
            palette[channel] = dye != dyes.end() ? *dye : Dye{};
        }
        std::snprintf(outfit_name, sizeof(outfit_name), "%s", outfit.name.c_str());
        roll_time = 0.0; // nothing spins
        copied_text.clear();
    }

    /* Continues the line if there is enough space for the next item. */
    void continue_line(const float item_width)
    {
        const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + item_width <= line_end)
            ImGui::SameLine();
    }

    void render_saved_outfits()
    {
        const auto button_width = [](const char *label)
        { return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f; };

        ImGui::SetNextItemWidth(Theme::Scaled(150.0f));
        if (Theme::BeginCombo("##FashionOutfits", std::format("Saved Outfits ({})", Settings::SavedOutfits.size()).c_str()))
        {
            for (const auto &outfit : Settings::SavedOutfits)
            {
                ImGui::PushID(&outfit);
                if (const auto *profession = Professions::Find(outfit.profession); profession != nullptr)
                {
                    Professions::RenderIcon(*profession, ImGui::GetTextLineHeight());
                    ImGui::SameLine();
                }
                if (ImGui::Selectable(outfit.name.c_str(), outfit.name == outfit_name))
                    load_outfit(outfit);
                ImGui::PopID();
            }
            if (Settings::SavedOutfits.empty())
                ImGui::TextDisabled("Choose some skins and click Save.");
            ImGui::EndCombo();
        }
        if (!has_skins())
            return;

        const auto name_width = Theme::Scaled(150.0f);
        continue_line(name_width);
        ImGui::SetNextItemWidth(name_width);
        ImGui::InputTextWithHint("##FashionOutfitName", "Name of the outfit", outfit_name, sizeof(outfit_name));
        const auto is_saved = find_outfit(outfit_name) != Settings::SavedOutfits.end();
        continue_line(button_width("Replace"));
        if (Theme::Button(is_saved ? "Replace###SaveOutfit" : "Save###SaveOutfit"))
            save_outfit();
        if (is_saved)
        {
            const auto is_confirmed = confirmed_deletion == outfit_name;
            const auto *label = is_confirmed ? "Really Delete?###DeleteOutfit" : "Delete###DeleteOutfit";
            continue_line(button_width("Really Delete?"));
            if (Theme::Button(label) && is_confirmed)
            {
                Settings::SavedOutfits.erase(find_outfit(outfit_name));
                Settings::Save(Globals::SettingsPath);
                confirmed_deletion.clear();
                outfit_name[0] = '\0';
            }
            else if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
                confirmed_deletion = ImGui::IsItemHovered() ? outfit_name : "";
        }
        continue_line(ImGui::GetFrameHeight() + button_width("Outfit Card"));
        Theme::Checkbox("Outfit Card", &show_card);
    }

    void copy_link(const std::string &link, const char *hint)
    {
        ImGui::SetClipboardText(link.c_str());
        copied_text = hint;
    }

    void render_controls()
    {
        render_profession_combo();
        ImGui::SameLine();
        if (Theme::Button("Roll"))
            roll();
        if (has_skins())
        {
            ImGui::SameLine();
            if (Theme::Button("Copy Chat Link"))
                copy_link(template_link(), "Copied the outfit! Paste it into the chat, send it, then right-click the link and choose Inspect.");
            ImGui::SameLine();
            if (Theme::Button("Clear"))
            {
                pieces = {};
                outfit_name[0] = '\0';
                copied_text.clear();
            }
        }
        ImGui::SameLine();
        Theme::Checkbox("Random Dyes", &use_dyes);
        if (!unlocked_skins.empty())
        {
            ImGui::SameLine();
            Theme::Checkbox("Roll Only Unlocked", &unlocked_only);
        }

        render_saved_outfits();

        if (is_incomplete || !error.empty())
        {
            ImGui::TextColored(ERROR_COLOR, "%s", error.empty() ? "Some data could not be loaded." : error.c_str());
            ImGui::SameLine();
            if (Theme::Button("Try Again"))
                request_data();
        }
        if (!copied_text.empty())
            ImGui::TextColored(Theme::AccentColor(), "%s", copied_text.c_str());
        else
            ImGui::TextDisabled("Roll an outfit or click a slot to choose from all skins. Slots with \"Keep\" stay in the next roll.");
    }

    /* The weapon types that the class can use in the selected slot */
    void render_weapon_combo()
    {
        std::vector<std::string> kinds;
        for (const auto &type : weapon_types[chosen_profession->name])
        {
            if (selected_slot == MainHand ? type.main_hand || type.two_handed : (selected_slot == OffHand ? type.off_hand : type.aquatic))
                kinds.push_back(type.name);
        }
        if (kinds.empty())
        {
            browsed_weapon.clear();
            return;
        }
        if (std::ranges::find(kinds, browsed_weapon) == kinds.end())
            browsed_weapon = kinds.front();

        ImGui::SetNextItemWidth(Theme::Scaled(110.0f));
        if (Theme::BeginCombo("##FashionWeapon", browsed_weapon.c_str()))
        {
            for (const auto &kind : kinds)
            {
                if (ImGui::Selectable(kind.c_str(), kind == browsed_weapon))
                    browsed_weapon = kind;
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
    }

    bool contains_ignoring_case(const std::string &text, const std::string_view part)
    {
        return !std::ranges::search(text, part, [](const unsigned char left, const unsigned char right)
                                    { return std::tolower(left) == std::tolower(right); })
                    .empty() ||
               part.empty();
    }

    void render_skin_tooltip(const Skin &skin)
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(skin.name.c_str());
        if (!unlocked_skins.empty())
            ImGui::TextDisabled(is_unlocked(skin) ? "Unlocked" : "Not unlocked");
        for (const auto &race : skin.races)
            ImGui::TextDisabled("Only for %s", race.c_str());
        ImGui::EndTooltip();
    }

    /* All skins for the selected slot, the ones that are not unlocked are darker. */
    void render_browser(const ImVec2 &size)
    {
        ImGui::BeginChild("FashionBrowser", size);
        const auto is_weapon = selected_slot == MainHand || selected_slot == OffHand || selected_slot == AquaticWeapon;
        if (is_weapon)
            render_weapon_combo();
        if (!unlocked_skins.empty())
        {
            auto filter_index = static_cast<int>(filter);
            ImGui::SetNextItemWidth(Theme::Scaled(100.0f));
            if (Theme::Combo("##FashionFilter", &filter_index, "All\0Unlocked\0Locked\0"))
                filter = static_cast<Filter>(filter_index);
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##FashionSearch", "Search", search, sizeof(search));

        std::vector<const Skin *> shown;
        const auto &chosen = pieces[selected_slot].skin;
        for (const auto &skin : skins[is_weapon ? browsed_weapon : armor_kind(selected_slot)])
        {
            const auto fits_filter = unlocked_skins.empty() || filter == Filter::All || (filter == Filter::Unlocked) == is_unlocked(skin);
            if (fits_filter && contains_ignoring_case(skin.name, search))
                shown.push_back(&skin);
        }
        ImGui::TextDisabled("%s: %zu skins", SLOT_NAMES[selected_slot], shown.size());

        ImGui::BeginChild("FashionSkins");
        const auto icon_size = Theme::Scaled(40.0f);
        const auto spacing = Theme::Scaled(4.0f);
        const auto columns = (std::max)(static_cast<size_t>((ImGui::GetContentRegionAvail().x + spacing) / (icon_size + spacing)), size_t{1});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, spacing));
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>((shown.size() + columns - 1) / columns), icon_size + spacing);
        const Skin *hovered = nullptr;
        while (clipper.Step())
        {
            for (auto index = clipper.DisplayStart * columns; index < (std::min)(clipper.DisplayEnd * columns, shown.size()); ++index)
            {
                const auto &skin = *shown[index];
                if (index % columns != 0)
                    ImGui::SameLine();
                const auto position = ImGui::GetCursorScreenPos();
                const auto end = ImVec2(position.x + icon_size, position.y + icon_size);
                const auto is_hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(position, end);
                const auto hover = Theme::Animate(ImGui::GetID(std::to_string(skin.id).c_str()), is_hovered ? 1.0f : 0.0f);
                const auto alpha = unlocked_skins.empty() || is_unlocked(skin) ? 1.0f : 0.45f;
                render_icon(skin, icon_size, alpha + (1.0f - alpha) * hover);
                ImGui::GetWindowDrawList()->AddRectFilled(position, end, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.14f * hover)), Theme::Scaled(3.0f));
                if (chosen.has_value() && chosen->id == skin.id && !is_spinning(selected_slot))
                    ImGui::GetWindowDrawList()->AddRect(position, end, IM_COL32_WHITE, Theme::Scaled(3.0f), 0, Theme::Scaled(2.5f));
                if (is_hovered)
                    hovered = &skin;
            }
        }
        ImGui::PopStyleVar();
        if (hovered != nullptr)
        {
            render_skin_tooltip(*hovered);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                choose(*hovered);
        }
        ImGui::EndChild();
        ImGui::EndChild();
    }

    int current_race()
    {
        return Globals::MumbleIdentity != nullptr ? static_cast<int>(Globals::MumbleIdentity->Race) : SkinPictures::Look{}.race;
    }

    /* Returns the pictures to show: only the skin, or the whole armor set with it. */
    std::vector<SkinPictures::Picture> render_picture_controls(const Skin &skin)
    {
        const auto piece = SkinPictures::OfPiece(skin.id, skin.name, skin.is_armor);
        if (SkinPictures::OfArmorSet(skin.id, {}).empty())
            return {piece};

        Theme::Checkbox("Whole Set", &show_whole_set);
        if (!show_whole_set && !piece.file.empty())
            return {piece};

        const auto race_width = Theme::Scaled(85.0f);
        const auto gender_width = Theme::Scaled(80.0f);
        const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x * 2.0f + race_width + gender_width <= line_end)
            ImGui::SameLine();
        auto race = preview_race.value_or(current_race());
        ImGui::SetNextItemWidth(race_width);
        if (Theme::Combo("##FashionRace", &race, "Asura\0Charr\0Human\0Norn\0Sylvari\0"))
            preview_race = race;
        ImGui::SameLine();
        auto gender_index = Settings::FashionMale ? 1 : 0;
        ImGui::SetNextItemWidth(gender_width);
        if (Theme::Combo("##FashionGender", &gender_index, "Female\0Male\0"))
        {
            Settings::FashionMale = gender_index == 1;
            Settings::Save(Globals::SettingsPath);
        }

        const auto look = SkinPictures::Look{race, Settings::FashionMale};
        return show_whole_set ? SkinPictures::OfArmorSet(skin.id, look) : SkinPictures::OfArmorSkin(skin.id, look);
    }

    /* The visible parts of a picture, with their size compared to each other */
    CropRow crops_of(const SkinPictures::Picture &picture, const Texture_t &texture)
    {
        const auto ratio = static_cast<float>(texture.Width) / static_cast<float>(texture.Height);
        auto areas = picture.areas;
        if (areas.empty())
            areas = {{ImVec2(0.0f, 0.0f), ImVec2(ratio, 1.0f)}};

        CropRow crops;
        for (const auto &area : areas)
        {
            const auto start = ImVec2((std::max)(area.start.x, 0.0f), (std::max)(area.start.y, 0.0f));
            const auto end = ImVec2((std::min)(area.end.x, ratio), (std::min)(area.end.y, 1.0f));
            crops.push_back(Crop{(ImTextureID)texture.Resource, ImVec2(start.x / ratio, start.y), ImVec2(end.x / ratio, end.y),
                                 ImVec2((end.x - start.x) * picture.zoom, (end.y - start.y) * picture.zoom)});
        }
        return crops;
    }

    ImVec2 size_of(const CropRow &row)
    {
        ImVec2 size;
        for (const auto &crop : row)
            size = ImVec2(size.x + crop.size.x, (std::max)(size.y, crop.size.y));
        return size;
    }

    /* How large the rows can be so that all of them fit into the space */
    float scale_of(const std::vector<CropRow> &rows, const ImVec2 &space, const float gap)
    {
        auto scale = FLT_MAX;
        auto height = 0.0f;
        for (const auto &row : rows)
        {
            const auto size = size_of(row);
            scale = (std::min)(scale, (space.x - gap * static_cast<float>(row.size() - 1)) / size.x);
            height += size.y;
        }
        return (std::min)(scale, (space.y - gap * static_cast<float>(rows.size() - 1)) / height);
    }

    /* Below each other or next to each other, whichever shows them larger */
    void render_crops(const std::vector<CropRow> &crops_by_picture, const ImVec2 &space)
    {
        const auto gap = Theme::Scaled(6.0f);
        const auto single_row = std::vector<CropRow>{crops_by_picture | std::views::join | std::ranges::to<CropRow>()};
        const auto &rows = scale_of(crops_by_picture, space, gap) >= scale_of(single_row, space, gap) ? crops_by_picture : single_row;
        const auto scale = scale_of(rows, space, gap);

        auto position = ImGui::GetCursorScreenPos();
        const auto center = position.x + space.x * 0.5f;
        for (const auto &row : rows)
        {
            const auto size = size_of(row);
            position.x = center - (size.x * scale + gap * static_cast<float>(row.size() - 1)) * 0.5f;
            for (const auto &crop : row)
            {
                const auto end = ImVec2(position.x + crop.size.x * scale, position.y + crop.size.y * scale);
                ImGui::GetWindowDrawList()->AddImageRounded(crop.texture, position, end, crop.uv_start, crop.uv_end, IM_COL32_WHITE, Theme::Scaled(6.0f));
                position.x = end.x + gap;
            }
            position.y += size.y * scale + gap;
        }
    }

    void render_pictures(const std::vector<SkinPictures::Picture> &pictures)
    {
        const auto available = ImGui::GetContentRegionAvail();
        const auto space = ImVec2(available.x, available.y - ImGui::GetTextLineHeightWithSpacing());
        const auto start = ImGui::GetCursorPos();
        std::vector<CropRow> crops;
        auto is_loading = false;
        for (const auto &picture : pictures)
        {
            if (picture.file.empty())
                continue;
            const auto name = SkinPictures::CacheName(picture.file);
            const auto *texture = Icons::FromUrl(name, SkinPictures::Url(picture.file));
            if (texture != nullptr && texture->Resource != nullptr && texture->Width > 0 && texture->Height > 0)
                crops.push_back(crops_of(picture, *texture));
            else
                is_loading = is_loading || Icons::IsLoading(name);
        }

        if (is_loading)
            ImGui::TextDisabled("Loading the pictures...");
        else if (crops.empty())
            ImGui::TextDisabled("There is no picture of this skin.");
        else
            render_crops(crops, space);

        ImGui::SetCursorPos(ImVec2(start.x, start.y + space.y + ImGui::GetStyle().ItemSpacing.y));
        ImGui::TextDisabled("Pictures: Guild Wars 2 Wiki");
    }

    void render_preview(const ImVec2 &size)
    {
        ImGui::BeginChild("FashionPreview", size);
        const auto &skin = pieces[selected_slot].skin;
        if (!skin.has_value() || is_spinning(selected_slot))
            ImGui::TextDisabled(skin.has_value() ? "Rolling..." : "Choose a skin to see it here.");
        else
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(Theme::AccentColor(), "%s", skin->name.c_str());
            ImGui::PopTextWrapPos();
            if (is_unlocked(*skin))
                ImGui::TextDisabled("Unlocked");
            else if (item_prices.IsLoading())
                ImGui::TextDisabled("Loading the price...");
            else
                render_skin_price(*skin);
            if (Theme::Button("Copy Skin Link"))
                copy_link(skin_link(skin->id), "Copied the skin! Paste it into the chat, send it, then click the link.");
            render_pictures(render_picture_controls(*skin));
        }
        ImGui::EndChild();
    }

    std::string coin_text(const long long copper)
    {
        const auto gold = copper / 10000;
        const auto silver = copper % 10000 / 100;
        return gold > 0 ? std::format("{}g {}s", gold, silver) : std::format("{}s {}c", silver, copper % 100);
    }

    OutfitCard::Content card_content()
    {
        constexpr std::array RACE_NAMES = {"Asura", "Charr", "Human", "Norn", "Sylvari"};
        const auto look = SkinPictures::Look{preview_race.value_or(current_race()), Settings::FashionMale};
        const auto is_saved = find_outfit(outfit_name) != Settings::SavedOutfits.end();
        auto content = OutfitCard::Content{
            .title = is_saved ? std::string{outfit_name} : std::format("{} Outfit", chosen_profession->name),
            .subtitle = std::format("{}, {} {}", chosen_profession->name, RACE_NAMES[look.race], look.is_male ? "Male" : "Female"),
            .profession = chosen_profession->name,
            .accent_color = Theme::AccentColor(),
        };

        std::map<int, std::optional<int>> prices; // the same skin can be in both hands
        for (auto slot = 0; slot < SlotCount; ++slot)
        {
            const auto &skin = pieces[slot].skin;
            if (!skin.has_value())
                continue;

            const auto price = price_of(*skin);
            prices[skin->id] = price;
            auto picture = SkinPictures::OfPiece(skin->id, skin->name, skin->is_armor);
            if (picture.file.empty())
            {
                if (const auto both_sides = SkinPictures::OfArmorSkin(skin->id, look); !both_sides.empty())
                    picture = both_sides.front();
            }
            const auto *missing_price = items_with(*skin).empty() ? "Not on the trading post" : "Nobody sells it right now";
            content.pieces.push_back(OutfitCard::Piece{SLOT_NAMES[slot], skin->name, price.has_value() ? coin_text(*price) : missing_price,
                                                       Theme::RarityColor(skin->rarity), skin->id, skin->icon_url, std::move(picture)});
        }

        auto total = 0LL;
        auto unsold_count = 0;
        for (const auto &price : prices | std::views::values)
        {
            total += price.value_or(0);
            unsold_count += price.has_value() ? 0 : 1;
        }
        content.price = total > 0 ? coin_text(total) : "-";
        if (unsold_count > 0)
            content.price_note = std::format("{} of {} can't be bought", unsold_count, prices.size());

        if (use_dyes && palette.front().id != DYE_REMOVER_ID)
        {
            for (const auto &dye : palette)
                content.dyes.push_back(OutfitCard::Dye{dye.name, dye.color});
        }
        return content;
    }

    /* The previous card stays until the new one is there. */
    void render_card(const ImVec2 &size)
    {
        ImGui::BeginGroup();
        if (!has_skins())
        {
            ImGui::TextDisabled("Roll an outfit or choose some skins to see the card.");
            ImGui::EndGroup();
            return;
        }

        if (Theme::Button("Copy Image"))
            is_copy_requested = true;
        ImGui::SameLine();

        const auto spins = std::ranges::any_of(std::views::iota(0, static_cast<int>(SlotCount)), [](const int slot)
                                               { return pieces[slot].skin.has_value() && is_spinning(slot); });
        static const Texture_t *texture = nullptr;
        auto is_card_loading = spins || item_prices.IsLoading();
        if (!is_card_loading)
        {
            const auto content = card_content();
            texture = OutfitCard::Texture(content, is_card_loading);
            if (is_copy_requested && !is_card_loading)
            {
                is_copy_requested = false;
                copy_status = OutfitCard::Copy(content).value_or(false) ? "Copied! Paste it with Ctrl+V." : "The image could not be copied.";
            }
        }
        if (is_card_loading && !is_copy_requested)
            copy_status = "For Discord";
        ImGui::TextDisabled("%s", spins ? "Rolling..." : (is_card_loading ? "Loading the pictures..." : copy_status));

        if (texture != nullptr && texture->Resource != nullptr && texture->Width > 0)
        {
            const auto width = static_cast<float>(texture->Width);
            const auto height = static_cast<float>(texture->Height);
            const auto scale = (std::min)({size.x / width, (size.y - ImGui::GetFrameHeightWithSpacing()) / height, 1.0f});
            ImGui::Image((ImTextureID)texture->Resource, ImVec2(width * scale, height * scale));
        }
        ImGui::EndGroup();
    }

    void render_content(const float available_height)
    {
        if (is_loading())
        {
            if (skin_batch_count == 0)
                ImGui::TextUnformatted("Loading all skins...");
            else
                ImGui::Text("Loading all skins... %zu%%", (skin_batch_count - skin_futures.size()) * 100 / skin_batch_count);
            return;
        }

        render_controls();
        ImGui::Spacing();
        request_prices();

        /* the outfit is next to the skins if there is enough space */
        const auto &style = ImGui::GetStyle();
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto is_wide = width >= Theme::Scaled(900.0f);
        const auto outfit_width = is_wide ? width * 0.33f : width;
        const auto preview_width = is_wide ? width * 0.32f : width * 0.45f;
        const auto browser_width = width - preview_width - style.ItemSpacing.x - (is_wide ? outfit_width + style.ItemSpacing.x : 0.0f);
        const auto height = (std::max)(available_height - ImGui::GetCursorPosY() - style.WindowPadding.y - style.ItemSpacing.y, Theme::Scaled(420.0f));

        ImGui::BeginGroup();
        render_outfit(outfit_width);
        ImGui::EndGroup();
        if (is_wide)
            ImGui::SameLine();
        if (show_card)
        {
            render_card(is_wide ? ImVec2(width - outfit_width - style.ItemSpacing.x, height) : ImVec2(width, FLT_MAX));
            return;
        }
        render_browser(ImVec2(browser_width, height));
        ImGui::SameLine();
        render_preview(ImVec2(preview_width, height));
    }
}

void Fashion::Render(const float width)
{
    if (loaded_key != Settings::APIKey)
        request_data();
    store_data();
    if (chosen_profession == nullptr)
        chosen_profession = Professions::Current() != nullptr ? Professions::Current() : &Professions::All().front();

    /* the card is as high as its content was in the previous frame */
    static auto content_height = 0.0f;
    const auto available_height = ImGui::GetContentRegionAvail().y;
    Theme::BeginCard("Fashion", ImVec2(width, Theme::CardHeight(0, 0, content_height)));
    const auto content_start = ImGui::GetCursorPosY();
    render_content(available_height);
    content_height = ImGui::GetCursorPosY() - content_start;
    Theme::EndCard();
}
