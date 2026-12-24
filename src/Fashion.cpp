#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <future>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "nlohmann/json.hpp"

#include "Fashion.h"
#include "Icons.h"
#include "Professions.h"
#include "Settings.h"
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
        SlotCount,
    };
    constexpr std::array<const char *, SlotCount> SLOT_NAMES = {"Helm", "Shoulders", "Chest", "Gloves", "Leggings", "Boots", "Back", "Main Hand", "Off Hand"};
    constexpr std::array<const char *, MainHand> ARMOR_TYPES = {"Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots", "Back"}; // as in the API

    struct Skin
    {
        int id = 0;
        std::string name;
        std::string icon_url;
        std::string kind;                            // see kind_of()
        std::vector<std::string> races;              // empty for all
        std::array<bool, DYE_CHANNELS> dyeable = {}; // which channels can have a dye
    };

    struct Dye
    {
        int id = DYE_REMOVER_ID;
        std::string name;
        std::array<int, 3> color = {};
    };

    struct WeaponType
    {
        std::string name;
        bool main_hand = false;
        bool off_hand = false;
        bool two_handed = false;
    };

    struct Piece
    {
        std::optional<Skin> skin;
        bool keep = false;
    };

    std::mt19937 random_engine{std::random_device{}()};

    std::string loaded_key;
    std::string error;
    std::optional<std::future<std::string>> account_skins_future;
    std::optional<std::future<std::string>> account_dyes_future;
    std::optional<std::future<std::string>> colors_future;
    std::optional<std::future<std::string>> professions_future;
    std::vector<std::future<std::string>> skin_futures;
    size_t skin_batch_count = 0;
    bool is_incomplete = false;

    std::map<std::string, std::vector<Skin>> skins; // the unlocked ones by kind
    std::vector<Dye> dyes;                          // the unlocked ones
    std::map<std::string, std::vector<WeaponType>> weapon_types; // by profession

    const Profession *chosen_profession = nullptr;
    std::array<Piece, SlotCount> pieces;
    std::array<Dye, DYE_CHANNELS> palette;
    bool use_dyes = true;
    bool keep_dyes = false;
    std::optional<double> roll_time;
    bool copied = false;

    bool is_ready(const std::future<std::string> &future)
    {
        return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    bool is_loading()
    {
        return account_skins_future.has_value() || account_dyes_future.has_value() || colors_future.has_value() || professions_future.has_value() || !skin_futures.empty();
    }

    void request_data()
    {
        loaded_key = Settings::APIKey;
        error.clear();
        is_incomplete = false;
        skins.clear();
        dyes.clear();
        weapon_types.clear();
        skin_futures.clear();
        skin_batch_count = 0;
        pieces = {};
        roll_time.reset();
        if (loaded_key.empty())
            return;

        const auto token = std::wstring(loaded_key.begin(), loaded_key.end());
        account_skins_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/skins?access_token=" + token);
        account_dyes_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/dyes?access_token=" + token);
        colors_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/colors?lang=en&ids=all");
        /* without this version it leaves out newer weapons */
        professions_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/professions?ids=all&v=latest");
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

    void store_skins(const json &response)
    {
        for (const auto &entry : response)
        {
            auto skin = Skin{entry.value("id", 0), entry.value("name", std::string{}), entry.value("icon", std::string{}), kind_of(entry),
                             entry.value("restrictions", std::vector<std::string>{})};
            if (skin.name.empty() || skin.kind.empty())
                continue;

            const auto channels = entry.value("details", json::object()).value("dye_slots", json::object()).value("default", json::array());
            for (size_t channel = 0; channel < (std::min)(channels.size(), skin.dyeable.size()); ++channel)
                skin.dyeable[channel] = !channels[channel].is_null();
            skins[skin.kind].push_back(std::move(skin));
        }
    }

    void store_dyes(const json &account_dyes, const json &colors)
    {
        const auto ids = account_dyes.get<std::vector<int>>();
        for (const auto &color : colors)
        {
            const auto id = color.value("id", 0);
            if (id != DYE_REMOVER_ID && std::ranges::find(ids, id) != ids.end())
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
                if (!has_flag("Aquatic") || name == "Spear")
                    types.push_back(WeaponType{name, has_flag("Mainhand"), has_flag("Offhand"), has_flag("TwoHand")});
            }
        }
    }

    void store_data()
    {
        try
        {
            if (account_skins_future.has_value() && is_ready(*account_skins_future))
            {
                const auto response = json::parse(std::exchange(account_skins_future, std::nullopt)->get());
                if (response.is_array())
                    request_skins(response.get<std::vector<int>>());
                else
                    error = response.value("text", std::string{"Unexpected response from GW2 API."}) + " (the API key needs the \"unlocks\" permission)";
            }
            if (account_dyes_future.has_value() && is_ready(*account_dyes_future) && colors_future.has_value() && is_ready(*colors_future))
            {
                const auto account_dyes = std::exchange(account_dyes_future, std::nullopt)->get();
                const auto colors = std::exchange(colors_future, std::nullopt)->get();
                store_dyes(json::parse(account_dyes), json::parse(colors));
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

    /* Cultural armor only fits the race it belongs to. */
    std::vector<const Skin *> wearable_skins(const std::string &kind)
    {
        std::vector<const Skin *> wearable;
        const auto entry = skins.find(kind);
        if (entry == skins.end())
            return wearable;

        for (const auto &skin : entry->second)
        {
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

    void roll()
    {
        for (auto slot = 0; slot < static_cast<int>(ARMOR_TYPES.size()); ++slot)
        {
            if (!pieces[slot].keep)
                pieces[slot].skin = random_skin(slot == Back ? ARMOR_TYPES[slot] : std::string(chosen_profession->armor_weight) + " " + ARMOR_TYPES[slot]);
        }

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

        if (!keep_dyes && !dyes.empty())
            std::ranges::generate(palette, []
                                  { return random_entry(dyes); });
        roll_time = ImGui::GetTime();
        copied = false;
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

        add(0); // aquabreather
        for (const auto slot : {Back, Coat, Boots, Gloves, Helm, Leggings, Shoulders})
            add_dyed_skin(pieces[slot]);
        add_dyed_skin({}); // outfit
        add(0);            // aquatic weapons
        add(0);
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
        if (!ImGui::BeginCombo("##FashionClass", chosen_profession->name))
            return;

        for (const auto &profession : Professions::All())
        {
            Professions::RenderIcon(profession, ImGui::GetTextLineHeight());
            ImGui::SameLine();
            if (ImGui::Selectable(profession.name, &profession == chosen_profession) && &profession != chosen_profession)
            {
                chosen_profession = &profession;
                pieces = {};
                roll_time.reset();
            }
        }
        ImGui::EndCombo();
    }

    /* Shows random names until the slot stops. */
    void render_skin(const int slot)
    {
        const auto size = Theme::Scaled(24.0f);
        const auto &piece = pieces[slot];
        if (!piece.skin.has_value())
        {
            ImGui::Dummy(ImVec2(size, size));
            ImGui::SameLine();
            ImGui::TextDisabled(slot == OffHand && is_two_handed(pieces[MainHand].skin) ? "Two-handed weapon" : "-");
            return;
        }

        const auto seconds = ImGui::GetTime() - *roll_time;
        if (!piece.keep && seconds < FIRST_STOP_SECONDS + STOP_INTERVAL_SECONDS * slot)
        {
            const auto &candidates = skins[piece.skin->kind];
            const auto step = static_cast<size_t>(seconds * 20.0) * 7919 + static_cast<size_t>(slot) * 31;
            ImGui::Dummy(ImVec2(size, size));
            ImGui::SameLine();
            ImGui::TextDisabled("%s", candidates[step % candidates.size()].name.c_str());
            return;
        }

        const auto *icon = Icons::FromUrl("skin_" + std::to_string(piece.skin->id), piece.skin->icon_url);
        if (icon != nullptr && icon->Resource != nullptr)
            ImGui::Image((ImTextureID)icon->Resource, ImVec2(size, size));
        else
            ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
        ImGui::TextUnformatted(piece.skin->name.c_str());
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

    void render_outfit()
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("FashionTable", 3, flags))
            return;

        ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(90.0f));
        ImGui::TableSetupColumn("Skin", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Keep", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(45.0f));
        ImGui::TableHeadersRow();
        const auto render_row = [](const char *name, const auto &render_content, bool *keep)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name);
            ImGui::TableNextColumn();
            render_content();
            ImGui::TableNextColumn();
            if (keep != nullptr)
                ImGui::Checkbox((std::string("##Keep") + name).c_str(), keep);
        };
        for (auto slot = 0; slot < SlotCount; ++slot)
            render_row(SLOT_NAMES[slot], [slot]
                       { render_skin(slot); }, pieces[slot].skin.has_value() ? &pieces[slot].keep : nullptr);
        if (use_dyes && !dyes.empty())
            render_row("Dyes", render_palette, &keep_dyes);
        ImGui::EndTable();
    }

    void render_content()
    {
        if (Settings::APIKey.empty())
        {
            ImGui::TextDisabled("Add an API key in the Settings tab to roll outfits from your unlocked skins.");
            return;
        }
        if (!error.empty())
        {
            ImGui::TextColored(ERROR_COLOR, "%s", error.c_str());
            if (ImGui::Button("Try Again"))
                request_data();
            return;
        }

        render_profession_combo();
        ImGui::SameLine();
        if (is_loading())
        {
            if (skin_batch_count == 0)
                ImGui::TextUnformatted("Loading your skins...");
            else
                ImGui::Text("Loading your skins... %zu%%", (skin_batch_count - skin_futures.size()) * 100 / skin_batch_count);
            return;
        }

        if (ImGui::Button("Roll"))
            roll();
        if (roll_time.has_value())
        {
            ImGui::SameLine();
            if (ImGui::Button("Copy Chat Link"))
            {
                ImGui::SetClipboardText(template_link().c_str());
                copied = true;
            }
        }
        ImGui::SameLine();
        ImGui::Checkbox("Random Dyes", &use_dyes);
        if (is_incomplete)
        {
            ImGui::SameLine();
            ImGui::TextColored(ERROR_COLOR, "Some skins could not be loaded.");
            ImGui::SameLine();
            if (ImGui::Button("Try Again"))
                request_data();
        }

        if (!roll_time.has_value())
            return;
        if (copied)
            ImGui::TextColored(Theme::AccentColor(), "Copied! Paste it into the chat, send it, then right-click the link and choose Inspect.");
        else
            ImGui::TextDisabled("One chat link contains the whole outfit. Tick \"Keep\" for the parts that should stay in the next roll.");
        render_outfit();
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
    Theme::BeginCard("Fashion Roulette", ImVec2(width, Theme::CardHeight(0, 0, content_height)));
    const auto content_start = ImGui::GetCursorPosY();
    render_content();
    content_height = ImGui::GetCursorPosY() - content_start;
    Theme::EndCard();
}
