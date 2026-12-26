#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <format>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "imgui.h"
#include "nlohmann/json.hpp"

#include "httpclient/httpclient.h"

#include "GearDoctor.h"
#include "Professions.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"

using json = nlohmann::json;

namespace
{
    constexpr auto MAX_LEVEL = 80;
    constexpr auto MIN_PIECES = 6; // a template with less is not meant to be used
    constexpr auto ITEMS_PER_REQUEST = 150;
    const auto OK_COLOR = ImVec4(0.55f, 0.85f, 0.5f, 1.0f);
    const auto CHECK_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);

    enum class SlotType
    {
        Armor,
        Weapon,
        Trinket
    };

    struct Slot
    {
        std::string_view id; // in the API
        const char *name;
        SlotType type;
    };
    /* without the underwater slots */
    constexpr auto SLOTS = std::array{
        Slot{"Helm", "Helm", SlotType::Armor},
        Slot{"Shoulders", "Shoulders", SlotType::Armor},
        Slot{"Coat", "Chest", SlotType::Armor},
        Slot{"Gloves", "Gloves", SlotType::Armor},
        Slot{"Leggings", "Leggings", SlotType::Armor},
        Slot{"Boots", "Boots", SlotType::Armor},
        Slot{"WeaponA1", "Set 1 main hand", SlotType::Weapon},
        Slot{"WeaponA2", "Set 1 off hand", SlotType::Weapon},
        Slot{"WeaponB1", "Set 2 main hand", SlotType::Weapon},
        Slot{"WeaponB2", "Set 2 off hand", SlotType::Weapon},
        Slot{"Backpack", "Back", SlotType::Trinket},
        Slot{"Accessory1", "Accessory 1", SlotType::Trinket},
        Slot{"Accessory2", "Accessory 2", SlotType::Trinket},
        Slot{"Amulet", "Amulet", SlotType::Trinket},
        Slot{"Ring1", "Ring 1", SlotType::Trinket},
        Slot{"Ring2", "Ring 2", SlotType::Trinket},
    };

    struct Item
    {
        std::string detail_type; // like "Greatsword"
        int infusion_slots = 0;  // without the one for enrichments
        bool has_built_in_upgrade = false;
        bool is_known = true;
    };
    using Items = std::map<int, Item>;

    struct Piece
    {
        const Slot *slot;
        const Item *item;
        int upgrades = 0; // runes or sigils
        int infusions = 0;
    };

    struct Examination
    {
        std::future<json> characters_future;
        std::vector<std::future<json>> items_futures;
        json characters;
        std::string error;
        bool is_running = false;
    };
    std::map<std::string, Examination> examinations; // by API key

    /* An empty answer for errors. The parsing runs in the background, as the answer for all characters is large. */
    std::future<json> request(const std::string &path)
    {
        const auto promise = std::make_shared<std::promise<json>>();
        const auto url = "https://api.guildwars2.com/v2/" + path;
        HTTPClient::GetRequestAsync(std::wstring(url.begin(), url.end()), [promise](const std::string &response)
                                    { promise->set_value(json::parse(response, nullptr, false)); });
        return promise->get_future();
    }

    bool is_ready(const std::future<json> &future)
    {
        return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    /* Empty slots can be null. */
    int count_ids(const json &entry, const char *key)
    {
        const auto list = entry.find(key);
        if (list == entry.end() || !list->is_array())
            return 0;
        return static_cast<int>(std::ranges::count_if(*list, [](const json &id)
                                                      { return id.is_number_integer() && id.get<int>() > 0; }));
    }

    /* Calls the function for each equipment template. */
    void for_each_template(const json &characters, const std::function<void(const json &character, const json &equipment_tab)> &function)
    {
        for (const auto &character : characters)
        {
            const auto tabs = character.find("equipment_tabs");
            if (character.value("level", 0) < MAX_LEVEL || tabs == character.end() || !tabs->is_array())
                continue;
            for (const auto &tab : *tabs)
            {
                if (tab.is_object() && tab.contains("equipment") && tab.at("equipment").is_array())
                    function(character, tab);
            }
        }
    }

    std::set<int> item_ids(const json &characters)
    {
        std::set<int> ids;
        for_each_template(characters, [&ids](const json &, const json &tab)
                          {
                              for (const auto &entry : tab.at("equipment"))
                                  ids.insert(entry.value("id", 0)); });
        ids.erase(0);
        return ids;
    }

    Items parse_items(const json &data)
    {
        Items items;
        for (const auto &entry : data)
        {
            Item item;
            const auto details = entry.value("details", json::object());
            item.detail_type = details.value("type", std::string{});
            const auto suffix = details.find("suffix_item_id");
            item.has_built_in_upgrade = suffix != details.end() && suffix->is_number_integer() && suffix->get<int>() != 0;
            for (const auto &slot : details.value("infusion_slots", json::array()))
            {
                if (std::ranges::contains(slot.value("flags", std::vector<std::string>{}), "Infusion"))
                    ++item.infusion_slots;
            }
            items[entry.value("id", 0)] = std::move(item);
        }
        return items;
    }

    std::string join(const std::vector<std::string> &texts)
    {
        std::string joined;
        for (const auto &text : texts)
            joined += (joined.empty() ? "" : ", ") + text;
        return joined;
    }

    bool is_two_handed(const Item &item)
    {
        /* "Harpoon" is the spear, "Speargun" the harpoon gun */
        constexpr auto TYPES = std::array<std::string_view, 9>{"Greatsword", "Hammer", "LongBow", "Rifle", "ShortBow", "Staff", "Harpoon", "Speargun", "Trident"};
        return std::ranges::contains(TYPES, std::string_view{item.detail_type});
    }

    const Item *find_item(const Items &items, const int id)
    {
        const auto item = items.find(id);
        return item != items.end() ? &item->second : nullptr;
    }

    /* Adds the slot, with the number if more than one is missing. */
    void add_missing(std::vector<std::string> &names, const Piece &piece, const int missing)
    {
        if (missing > 0)
            names.push_back(missing > 1 ? std::format("{} ({})", piece.slot->name, missing) : piece.slot->name);
    }

    std::vector<std::string> find_missing(const std::vector<Piece> &pieces)
    {
        std::vector<std::string> runes;
        std::vector<std::string> sigils;
        std::vector<std::string> infusions;
        for (const auto &piece : pieces)
        {
            if (piece.slot->type == SlotType::Armor)
                add_missing(runes, piece, 1 - piece.upgrades);
            else if (piece.slot->type == SlotType::Weapon && piece.item->is_known)
                add_missing(sigils, piece, (is_two_handed(*piece.item) ? 2 : 1) - piece.upgrades);
            add_missing(infusions, piece, piece.item->infusion_slots - piece.infusions);
        }

        std::vector<std::string> findings;
        for (const auto &[label, names] : {std::pair{"No rune", &runes}, std::pair{"No sigil", &sigils}, std::pair{"No infusion", &infusions}})
        {
            if (!names->empty())
                findings.push_back(std::format("{}: {}", label, join(*names)));
        }
        return findings;
    }

    void fail(Examination &examination, std::string error)
    {
        examination = Examination{};
        examination.error = std::move(error);
    }

    void start(Examination &examination, const std::string &api_key)
    {
        examination = Examination{};
        examination.is_running = true;
        /* without the version there are no templates in the answer */
        examination.characters_future = request("characters?ids=all&v=2021-07-15T13:00:00.000Z&access_token=" + HTTPClient::EncodeUrl(api_key));
    }

    std::string format_time(const std::time_t time)
    {
        std::tm local{};
        char text[20] = {};
        if (localtime_s(&local, &time) == 0)
            std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local);
        return text;
    }

    void update(Examination &examination, const std::string &api_key)
    {
        if (examination.characters_future.valid())
        {
            if (!is_ready(examination.characters_future))
                return;
            examination.characters = examination.characters_future.get();
            const auto &characters = examination.characters;
            if (!characters.is_array())
            {
                fail(examination, characters.is_object() ? characters.value("text", std::string{"The characters could not be loaded."}) : "The GW2 API could not be reached.");
                return;
            }
            if (std::ranges::none_of(characters, [](const json &character)
                                     { return character.contains("equipment_tabs"); }))
            {
                fail(examination, "The API key needs the \"characters\" permission and \"builds\" or \"inventories\".");
                return;
            }

            const auto ids = item_ids(characters);
            for (const auto &chunk : ids | std::views::chunk(ITEMS_PER_REQUEST))
            {
                std::string list;
                for (const auto id : chunk)
                    list += (list.empty() ? "" : ",") + std::to_string(id);
                examination.items_futures.push_back(request("items?lang=en&ids=" + list));
            }
        }

        if (!std::ranges::all_of(examination.items_futures, is_ready))
            return;
        auto items = json::array();
        for (auto &future : examination.items_futures)
        {
            const auto part = future.get();
            if (!part.is_array())
            {
                fail(examination, "The items could not be loaded.");
                return;
            }
            items.insert(items.end(), part.begin(), part.end());
        }
        Settings::GearChecks[api_key] = GearCheck{std::time(nullptr), GearDoctor::Examine(examination.characters, items)};
        Settings::Save(Globals::SettingsPath);
        examination = Examination{};
    }

    void render_summary(const GearReport &report)
    {
        if (report.findings.empty())
            ImGui::TextColored(OK_COLOR, "Ready to raid");
        else
            ImGui::TextColored(Theme::WARNING_TEXT_COLOR, "%zu %s", report.findings.size(), report.findings.size() == 1 ? "problem" : "problems");
    }

    void render_report(const GearReport &report)
    {
        const auto *profession = Professions::Find(report.profession);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, profession != nullptr ? profession->color : ImGui::GetStyleColorVec4(ImGuiCol_Text));
        auto flags = ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen;
        if (report.findings.empty())
            flags |= ImGuiTreeNodeFlags_Leaf;
        const auto open = ImGui::TreeNodeEx("##Report", flags, "%s", report.character.c_str());
        ImGui::PopStyleColor();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(report.template_name.c_str());
        if (report.is_active)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(active)");
        }
        ImGui::TableNextColumn();
        render_summary(report);
        if (!open)
            return;

        ImGui::TreePop();
        for (const auto &text : report.findings)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::WARNING_TEXT_COLOR);
            ImGui::TextWrapped("%s", text.c_str());
            ImGui::PopStyleColor();
        }
    }
}

std::vector<GearReport> GearDoctor::Examine(const json &characters, const json &items_data)
{
    const auto items = parse_items(items_data);

    auto character_list = characters.get<std::vector<json>>();
    std::ranges::stable_sort(character_list, std::greater{}, [](const json &character)
                             { return character.value("age", 0LL); });
    const auto sorted_characters = json(std::move(character_list));

    std::vector<GearReport> reports;
    for_each_template(sorted_characters, [&](const json &character, const json &tab)
                      {
                          std::vector<Piece> pieces;
                          for (const auto &slot : SLOTS)
                          {
                              const auto &equipment = tab.at("equipment");
                              const auto entry = std::ranges::find_if(equipment, [&slot](const json &candidate)
                                                                      { return candidate.value("slot", std::string{}) == slot.id; });
                              if (entry == equipment.end())
                                  continue;
                              const auto *item = find_item(items, entry->value("id", 0));
                              /* items that the API does not know must not look like an empty slot */
                              static const auto unknown_item = Item{.is_known = false};
                              auto piece = Piece{&slot, item != nullptr ? item : &unknown_item, count_ids(*entry, "upgrades"), count_ids(*entry, "infusions")};
                              if (piece.upgrades == 0 && piece.item->has_built_in_upgrade)
                                  piece.upgrades = 1;
                              pieces.push_back(std::move(piece));
                          }
                          if (pieces.size() < MIN_PIECES)
                              return;

                          GearReport report;
                          report.character = character.value("name", std::string{});
                          report.profession = character.value("profession", std::string{});
                          report.template_name = tab.value("name", std::string{});
                          if (report.template_name.empty())
                              report.template_name = std::format("Template {}", tab.value("tab", 0));
                          report.is_active = tab.value("is_active", false);
                          report.findings = find_missing(pieces);
                          reports.push_back(std::move(report)); });
    return reports;
}

void GearDoctor::RenderReports(const std::vector<GearReport> &reports)
{
    static auto only_active = true;
    static auto only_findings = true;
    Theme::Checkbox("Only active templates", &only_active);
    ImGui::SameLine();
    Theme::Checkbox("Hide the ones that are ready", &only_findings);

    std::vector<const GearReport *> shown;
    for (const auto &report : reports)
    {
        if ((!only_active || report.is_active) && (!only_findings || !report.findings.empty()))
            shown.push_back(&report);
    }
    if (shown.empty())
    {
        if (reports.empty())
            ImGui::TextDisabled("There are no level 80 characters with gear.");
        else if (only_findings)
            ImGui::TextColored(OK_COLOR, "Nothing is missing, everybody is ready to raid.");
        else
            ImGui::TextDisabled("Nothing to show with these filters.");
        return;
    }
    /* cut off after 19 bytes */
    const std::string current_name = Globals::MumbleIdentity != nullptr ? Globals::MumbleIdentity->Name : "";
    std::ranges::stable_partition(shown, [&current_name](const GearReport *report)
                                  { return !current_name.empty() && report->character.starts_with(current_name); });

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (!ImGui::BeginTable("GearDoctorTable", 3, flags))
        return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Template", ImGuiTableColumnFlags_WidthStretch, 0.9f);
    ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthStretch, 2.4f);
    ImGui::TableHeadersRow();
    for (const auto *report : shown)
    {
        ImGui::PushID(report);
        render_report(*report);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void GearDoctor::Render(const std::string &api_key)
{
    ImGui::Spacing();
    auto &examination = examinations[api_key];
    try
    {
        if (examination.is_running)
            update(examination, api_key);
    }
    catch (const std::exception &)
    {
        fail(examination, "Unexpected response from GW2 API.");
    }

    const auto last_check = Settings::GearChecks.find(api_key);
    const auto has_check = last_check != Settings::GearChecks.end();
    ImGui::TextColored(Theme::AccentColor(), "Gear Doctor");
    if (has_check)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("Last check: %s", format_time(last_check->second.checked).c_str());
    }
    ImGui::Separator();
    if (examination.is_running)
    {
        ImGui::TextUnformatted("Checking the gear...");
        return;
    }

    if (Theme::Button(has_check ? "Check Again" : "Check Gear"))
        start(examination, api_key);
    if (!examination.error.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(CHECK_COLOR, "%s", examination.error.c_str());
    }
    else
    {
        ImGui::SameLine();
        if (!has_check)
            ImGui::TextDisabled("Looks for missing runes, sigils and infusions.");
    }
    if (has_check)
        RenderReports(last_check->second.reports);
}
