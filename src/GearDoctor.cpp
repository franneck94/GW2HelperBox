#include <algorithm>
#include <array>
#include <chrono>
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
        std::string name;
        std::string rarity;
        std::string detail_type; // like "Greatsword" or "Rune"
        int level = 0;
        int infusion_slots = 0; // without the one for enrichments
        int stats = 0;          // 0 if they can be chosen
        int built_in_upgrade = 0;
        bool only_agony = false; // for infusions
        bool is_known = true;
    };
    using Items = std::map<int, Item>;

    struct Piece
    {
        const Slot *slot;
        const Item *item;
        std::vector<int> upgrades;
        std::vector<int> infusions;
        std::string stats;
    };

    struct Examination
    {
        std::future<json> characters_future;
        std::vector<std::future<json>> items_futures;
        std::future<json> stats_future;
        json characters;
        std::vector<GearDoctor::Report> reports;
        std::string error;
        bool is_running = false;
        bool is_done = false;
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
    std::vector<int> ids_of(const json &entry, const char *key)
    {
        std::vector<int> ids;
        if (const auto list = entry.find(key); list != entry.end() && list->is_array())
        {
            for (const auto &id : *list)
            {
                if (id.is_number_integer() && id.get<int>() > 0)
                    ids.push_back(id.get<int>());
            }
        }
        return ids;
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
                              {
                                  ids.insert(entry.value("id", 0));
                                  ids.insert_range(ids_of(entry, "upgrades"));
                                  ids.insert_range(ids_of(entry, "infusions"));
                              } });
        ids.erase(0);
        return ids;
    }

    Items parse_items(const json &data)
    {
        Items items;
        for (const auto &entry : data)
        {
            Item item;
            item.name = entry.value("name", std::string{});
            item.rarity = entry.value("rarity", std::string{});
            item.level = entry.value("level", 0);
            const auto details = entry.value("details", json::object());
            item.detail_type = details.value("type", std::string{});
            if (const auto suffix = details.find("suffix_item_id"); suffix != details.end() && suffix->is_number_integer())
                item.built_in_upgrade = suffix->get<int>();
            for (const auto &slot : details.value("infusion_slots", json::array()))
            {
                if (std::ranges::contains(slot.value("flags", std::vector<std::string>{}), "Infusion"))
                    ++item.infusion_slots;
            }
            const auto infix = details.value("infix_upgrade", json::object());
            item.stats = infix.value("id", 0);
            const auto attributes = infix.value("attributes", json::array());
            item.only_agony = !attributes.empty() && std::ranges::all_of(attributes, [](const json &attribute)
                                                                         { return attribute.value("attribute", std::string{}) == "AgonyResistance"; });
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

    /* The runes or sigils in a piece */
    std::vector<const Item *> upgrades_of(const Piece &piece, const Items &items)
    {
        std::vector<const Item *> upgrades;
        for (const auto id : piece.upgrades)
        {
            if (const auto *upgrade = find_item(items, id); upgrade != nullptr)
                upgrades.push_back(upgrade);
        }
        return upgrades;
    }

    class Checkup
    {
    public:
        Checkup(const std::vector<Piece> &pieces, const Items &items) : pieces(pieces), items(items) {}

        std::vector<GearDoctor::Finding> Run(const bool misses_relic)
        {
            check_empty_slots();
            if (misses_relic)
                add(GearDoctor::Severity::Problem, "No relic");
            check_quality();
            check_runes();
            check_sigils();
            check_infusions();
            check_stats();
            std::ranges::stable_sort(findings, {}, &GearDoctor::Finding::severity);
            return std::move(findings);
        }

    private:
        void add(const GearDoctor::Severity severity, std::string text)
        {
            findings.push_back(GearDoctor::Finding{severity, std::move(text)});
        }

        const Piece *find_piece(const std::string_view slot_id) const
        {
            const auto piece = std::ranges::find(pieces, slot_id, [](const Piece &entry)
                                                 { return entry.slot->id; });
            return piece != pieces.end() ? &*piece : nullptr;
        }

        void check_empty_slots()
        {
            std::vector<std::string> names;
            for (const auto &slot : SLOTS)
            {
                if (slot.type != SlotType::Weapon && find_piece(slot.id) == nullptr)
                    names.push_back(slot.name);
            }
            /* the second set is optional, as not every profession has one */
            if (find_piece("WeaponA1") == nullptr && find_piece("WeaponB1") == nullptr)
                names.push_back("Weapons");
            for (const auto &[main_hand, off_hand, name] : {std::tuple{"WeaponA1", "WeaponA2", "Set 1 off hand"}, std::tuple{"WeaponB1", "WeaponB2", "Set 2 off hand"}})
            {
                const auto *weapon = find_piece(main_hand);
                if (weapon != nullptr && weapon->item->is_known && !is_two_handed(*weapon->item) && find_piece(off_hand) == nullptr)
                    names.push_back(name);
            }
            if (!names.empty())
                add(GearDoctor::Severity::Problem, "Empty slots: " + join(names));
        }

        void check_quality()
        {
            std::vector<std::string> weak;
            std::vector<std::string> exotic;
            for (const auto &piece : pieces)
            {
                const auto &rarity = piece.item->rarity;
                if (rarity == "Exotic" && piece.item->level >= MAX_LEVEL)
                    exotic.push_back(piece.slot->name);
                else if (rarity != "Ascended" && rarity != "Legendary")
                    weak.push_back(std::format("{} ({}, level {})", piece.slot->name, rarity, piece.item->level));
            }
            if (!weak.empty())
                add(GearDoctor::Severity::Problem, "Weak gear: " + join(weak));
            if (!exotic.empty())
                add(GearDoctor::Severity::Hint, "Exotic instead of ascended: " + join(exotic));
        }

        void check_weak_upgrades(const std::vector<std::pair<const Piece *, const Item *>> &upgrades)
        {
            for (const auto &[piece, upgrade] : upgrades)
            {
                if (upgrade->rarity != "Exotic" && upgrade->rarity != "Ascended" && upgrade->rarity != "Legendary")
                    add(GearDoctor::Severity::Problem, std::format("{}: {} is only {}", piece->slot->name, upgrade->name, upgrade->rarity));
            }
        }

        void check_runes()
        {
            std::vector<std::string> without_rune;
            std::vector<std::pair<const Piece *, const Item *>> runes;
            std::map<std::string, int> counts;
            for (const auto &piece : pieces)
            {
                if (piece.slot->type != SlotType::Armor)
                    continue;
                const auto upgrades = upgrades_of(piece, items);
                if (piece.upgrades.empty())
                    without_rune.push_back(piece.slot->name);
                for (const auto *rune : upgrades)
                {
                    runes.emplace_back(&piece, rune);
                    ++counts[rune->name];
                }
            }
            if (!without_rune.empty())
                add(GearDoctor::Severity::Problem, "No rune: " + join(without_rune));
            check_weak_upgrades(runes);
            /* it is not known what was chosen for a legendary one */
            const auto has_legendary = std::ranges::any_of(runes, [](const auto &entry)
                                                           { return entry.second->rarity == "Legendary"; });
            if (counts.size() > 1 && !has_legendary)
            {
                std::vector<std::string> names;
                for (const auto &[name, count] : counts)
                    names.push_back(std::format("{}x {}", count, name));
                add(GearDoctor::Severity::Check, "Not a full set of runes: " + join(names));
            }
        }

        void check_sigils()
        {
            std::vector<std::string> without_sigil;
            std::vector<std::pair<const Piece *, const Item *>> sigils;
            for (const auto &[main_hand, off_hand, name] : {std::tuple{"WeaponA1", "WeaponA2", "Set 1"}, std::tuple{"WeaponB1", "WeaponB2", "Set 2"}})
            {
                std::map<const Item *, int> counts;
                for (const auto *slot_id : {main_hand, off_hand})
                {
                    const auto *piece = find_piece(slot_id);
                    if (piece == nullptr || !piece->item->is_known)
                        continue;
                    const auto sigil_slots = is_two_handed(*piece->item) ? size_t{2} : size_t{1};
                    if (piece->upgrades.size() < sigil_slots)
                        without_sigil.push_back(sigil_slots == 2 && piece->upgrades.size() == 1 ? std::format("{} (1 of 2)", piece->slot->name) : piece->slot->name);
                    for (const auto *sigil : upgrades_of(*piece, items))
                    {
                        sigils.emplace_back(piece, sigil);
                        ++counts[sigil];
                    }
                }
                for (const auto &[sigil, count] : counts)
                {
                    if (count > 1 && sigil->rarity != "Legendary")
                        add(GearDoctor::Severity::Problem, std::format("{} has {} twice, they do not stack", name, sigil->name));
                }
            }
            if (!without_sigil.empty())
                add(GearDoctor::Severity::Problem, "No sigil: " + join(without_sigil));
            check_weak_upgrades(sigils);
        }

        void check_infusions()
        {
            auto slots = 0;
            auto empty = 0;
            auto only_agony = 0;
            std::vector<std::string> names;
            for (const auto &piece : pieces)
            {
                slots += piece.item->infusion_slots;
                /* the amulet has an enrichment instead of infusions */
                const auto missing = piece.item->infusion_slots - static_cast<int>(piece.infusions.size());
                if (missing > 0)
                {
                    empty += missing;
                    names.push_back(missing > 1 ? std::format("{} ({})", piece.slot->name, missing) : piece.slot->name);
                }
                for (const auto id : piece.infusions)
                {
                    if (const auto *infusion = find_item(items, id); infusion != nullptr && infusion->only_agony)
                        ++only_agony;
                }
            }
            if (empty > 0)
                add(GearDoctor::Severity::Problem, std::format("{} of {} infusion slots are empty: {}", empty, slots, join(names)));
            if (only_agony > 0)
                add(GearDoctor::Severity::Hint, std::format("{} {} only agony resistance and no other stat", only_agony, only_agony == 1 ? "infusion gives" : "infusions give"));
        }

        void check_stats()
        {
            std::map<std::string, std::vector<const Piece *>> by_stats;
            auto known_pieces = size_t{0};
            for (const auto &piece : pieces)
            {
                if (piece.stats.empty())
                    continue;
                by_stats[piece.stats].push_back(&piece);
                ++known_pieces;
            }
            if (by_stats.size() < 2)
                return;

            const auto &[main_stats, main_pieces] = *std::ranges::max_element(by_stats, {}, [](const auto &entry)
                                                                              { return entry.second.size(); });
            const auto is_single = [](const auto &entry)
            { return entry.second.size() == 1; };
            /* with more of them it is a mixed build */
            if (main_pieces.size() * 2 < known_pieces || std::ranges::count_if(by_stats, is_single) != 1)
                return;
            const auto &[stats, single] = *std::ranges::find_if(by_stats, is_single);
            add(GearDoctor::Severity::Check, std::format("{} is the only piece with {} stats, most are {}", single.front()->slot->name, stats, main_stats));
        }

        const std::vector<Piece> &pieces;
        const Items &items;
        std::vector<GearDoctor::Finding> findings;
    };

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

    void update(Examination &examination)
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
            examination.stats_future = request("itemstats?lang=en&ids=all");
        }

        if (!is_ready(examination.stats_future) || !std::ranges::all_of(examination.items_futures, is_ready))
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
        const auto stats = examination.stats_future.get();
        auto reports = GearDoctor::Examine(examination.characters, items, stats);
        examination = Examination{};
        examination.reports = std::move(reports);
        examination.is_done = true;
    }

    ImVec4 color_of(const GearDoctor::Severity severity)
    {
        switch (severity)
        {
        case GearDoctor::Severity::Problem:
            return Theme::WARNING_TEXT_COLOR;
        case GearDoctor::Severity::Check:
            return CHECK_COLOR;
        default:
            return Theme::MUTED_TEXT_COLOR;
        }
    }

    void render_summary(const GearDoctor::Report &report)
    {
        const auto count = [&report](const GearDoctor::Severity severity)
        { return std::ranges::count(report.findings, severity, &GearDoctor::Finding::severity); };
        const auto problems = count(GearDoctor::Severity::Problem);
        const auto checks = count(GearDoctor::Severity::Check);
        if (problems > 0)
            ImGui::TextColored(color_of(GearDoctor::Severity::Problem), "%s", std::format("{} {}", problems, problems == 1 ? "problem" : "problems").c_str());
        if (checks > 0)
        {
            if (problems > 0)
                ImGui::SameLine();
            ImGui::TextColored(color_of(GearDoctor::Severity::Check), "%s", std::format("{} to check", checks).c_str());
        }
        if (problems == 0 && checks == 0)
            ImGui::TextColored(OK_COLOR, "Ready to raid");
    }

    void render_report(const GearDoctor::Report &report, const bool is_open)
    {
        const auto *profession = Professions::Find(report.profession);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, profession != nullptr ? profession->color : ImGui::GetStyleColorVec4(ImGuiCol_Text));
        auto flags = ImGuiTreeNodeFlags_SpanFullWidth | (is_open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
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
        for (const auto &[severity, text] : report.findings)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, color_of(severity));
            ImGui::TextWrapped("%s", text.c_str());
            ImGui::PopStyleColor();
        }
    }
}

std::vector<GearDoctor::Report> GearDoctor::Examine(const json &characters, const json &items_data, const json &stats_data)
{
    const auto items = parse_items(items_data);
    std::map<int, std::string> stats;
    if (stats_data.is_array())
    {
        for (const auto &entry : stats_data)
            stats[entry.value("id", 0)] = entry.value("name", std::string{});
    }

    auto character_list = characters.get<std::vector<json>>();
    std::ranges::stable_sort(character_list, std::greater{}, [](const json &character)
                             { return character.value("age", 0LL); });
    const auto sorted_characters = json(std::move(character_list));

    const auto is_relic = [](const json &entry)
    { return entry.value("slot", std::string{}) == "Relic"; };
    /* the documentation of the API does not mention relics, so one is only missing if it sends other ones */
    auto knows_relics = false;
    for_each_template(sorted_characters, [&](const json &, const json &tab)
                      { knows_relics = knows_relics || std::ranges::any_of(tab.at("equipment"), is_relic); });

    std::vector<Report> reports;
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
                              static const auto unknown_item = Item{.name = "Unknown", .rarity = "Ascended", .level = MAX_LEVEL, .is_known = false};
                              auto piece = Piece{&slot, item != nullptr ? item : &unknown_item, ids_of(*entry, "upgrades"), ids_of(*entry, "infusions"), {}};
                              if (piece.upgrades.empty() && piece.item->built_in_upgrade != 0)
                                  piece.upgrades.push_back(piece.item->built_in_upgrade);
                              const auto stats_id = entry->contains("stats") ? entry->at("stats").value("id", 0) : piece.item->stats;
                              if (const auto name = stats.find(stats_id); name != stats.end())
                                  piece.stats = name->second;
                              pieces.push_back(std::move(piece));
                          }
                          if (pieces.size() < MIN_PIECES)
                              return;

                          Report report;
                          report.character = character.value("name", std::string{});
                          report.profession = character.value("profession", std::string{});
                          report.template_name = tab.value("name", std::string{});
                          if (report.template_name.empty())
                              report.template_name = std::format("Template {}", tab.value("tab", 0));
                          report.is_active = tab.value("is_active", false);
                          report.findings = Checkup{pieces, items}.Run(knows_relics && std::ranges::none_of(tab.at("equipment"), is_relic));
                          reports.push_back(std::move(report)); });
    return reports;
}

void GearDoctor::RenderReports(const std::vector<Report> &reports)
{
    static auto only_active = true;
    static auto only_findings = false;
    ImGui::Checkbox("Only active templates", &only_active);
    ImGui::SameLine();
    ImGui::Checkbox("Hide the ones that are ready", &only_findings);

    std::vector<const Report *> shown;
    for (const auto &report : reports)
    {
        const auto is_ready_to_raid = std::ranges::all_of(report.findings, [](const Finding &finding)
                                                          { return finding.severity == Severity::Hint; });
        if ((!only_active || report.is_active) && (!only_findings || !is_ready_to_raid))
            shown.push_back(&report);
    }
    if (shown.empty())
    {
        ImGui::TextDisabled(reports.empty() ? "There are no level 80 characters with gear." : "Nothing to show with these filters.");
        return;
    }
    /* cut off after 19 bytes */
    const std::string current_name = Globals::MumbleIdentity != nullptr ? Globals::MumbleIdentity->Name : "";
    std::ranges::stable_partition(shown, [&current_name](const Report *report)
                                  { return !current_name.empty() && report->character.starts_with(current_name); });

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (!ImGui::BeginTable("GearDoctorTable", 3, flags))
        return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Template", ImGuiTableColumnFlags_WidthStretch, 0.9f);
    ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthStretch, 2.4f);
    ImGui::TableHeadersRow();
    for (auto index = 0; index < static_cast<int>(shown.size()); ++index)
    {
        ImGui::PushID(shown[index]);
        render_report(*shown[index], index == 0);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void GearDoctor::Render(const std::string &api_key)
{
    ImGui::Spacing();
    ImGui::TextColored(Theme::AccentColor(), "Gear Doctor");
    ImGui::Separator();

    auto &examination = examinations[api_key];
    try
    {
        if (examination.is_running)
            update(examination);
    }
    catch (const std::exception &)
    {
        fail(examination, "Unexpected response from GW2 API.");
    }
    if (examination.is_running)
    {
        ImGui::TextUnformatted("Checking the gear...");
        return;
    }

    if (ImGui::Button(examination.is_done ? "Check Again" : "Check Gear"))
        start(examination, api_key);
    if (!examination.error.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(CHECK_COLOR, "%s", examination.error.c_str());
    }
    else if (!examination.is_done)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("Looks for empty infusion slots, missing runes and sigils, and odd stats.");
    }
    else
    {
        ImGui::SameLine();
        RenderReports(examination.reports);
    }
}
