#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "nlohmann/json.hpp"

using json = nlohmann::json;

/* For the Completions and Characters tabs */
struct SecondaryAccount
{
    std::string name; // user-defined label shown in the account pickers
    std::string api_key;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SecondaryAccount, name, api_key)

struct SquadMember
{
    std::string account_name;
    std::string character_name;
    int subgroup = 0; // 0 for parties, 1-15 for squads
    bool is_self = false;
    bool is_commander = false;
    bool is_lieutenant = false;
    bool is_in_instance = false;
};

struct CharacterCrafting
{
    std::string discipline;
    int rating = 0;
    bool active = false; // at most two disciplines can be active at a time
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CharacterCrafting, discipline, rating, active)

struct CharacterInfo
{
    std::string name;
    std::string race;
    std::string profession;
    int level = 0;
    long long age_seconds = 0; // total time played, as reported by the API
    std::string created;       // ISO 8601 creation timestamp
    int deaths = 0;
    int inventory_slots = 0;    // sum of the sizes of all equipped bags
    bool has_inventory = false; // false when the API key is missing the "inventories" scope
    std::vector<CharacterCrafting> crafting;
    bool has_equipment = false;           // like has_inventory, also false for data saved before the tools were added
    std::array<int, 3> gathering_tools{}; // item ids of the harvesting sickle, logging axe and mining pick, 0 if none
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CharacterInfo, name, race, profession, level, age_seconds,
                                                created, deaths, inventory_slots, has_inventory, crafting, has_equipment, gathering_tools)

/* Of the Fashion tab, with 0 for slots without a skin */
struct SavedOutfit
{
    std::string name;
    std::string profession;
    std::vector<int> skin_ids;
    std::vector<int> dye_ids; // empty without dyes
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SavedOutfit, name, profession, skin_ids, dye_ids)

/* Of one equipment template */
struct GearReport
{
    std::string character;
    std::string profession;
    std::string template_name;
    bool is_active = false;
    std::vector<std::string> findings; // empty if nothing is missing
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(GearReport, character, profession, template_name, is_active, findings)

struct GearCheck
{
    long long checked = 0; // unix time in seconds
    std::vector<GearReport> reports;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(GearCheck, checked, reports)

enum class DailyRaidBounty
{
    ShiverpeaksPass,
    VoiceAndClawOfTheFallen,
    FraenirOfJormag,
    Gorseval,
    Cairn,
    MursaatOverseer,
    AetherbladeHideout,
    CardinalSabir,
    WhisperOfJormag,
    ValeGuardian,
    CosmicObservatory,
    ColdWar,
    Boneskinner,
    Sabetha,
    XunlaiJadeJunkyard,
    TempleOfFebe,
    KeepConstruct,
    Kela,
    Slothasor,
    Matthias,
    Xera,
    Samarog,
    ConjuredAmalgamate,
    TwinLargos,
    Decima,
    CardinalAdina,
    OldLionsCourt,
    Ura,
    KainengOverlook,
    Deimos,
    Qadim,
    QadimThePeerless,
    SoullessHorror,
    HarvestTemple,
    Dhuum,
    Greer,
    Count,
};

struct RaidEvent
{
    std::string id;
    bool is_boss = false;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RaidEvent, id, is_boss)

struct RaidWing
{
    std::string id;
    std::vector<RaidEvent> events;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RaidWing, id, events)

struct WizardVaultObjective
{
    int id = 0;
    std::string title;
    std::string track;
    int acclaim = 0;
    int progress_current = 0;
    int progress_complete = 0;
    bool claimed = false;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(WizardVaultObjective, id, title, track, acclaim,
                                                progress_current, progress_complete, claimed)

struct CompletionCache
{
    std::vector<RaidWing> raid_wings;
    std::vector<std::pair<std::string, std::vector<std::string>>> dungeon_defs;
    std::vector<std::string> world_bosses;
    std::set<std::string> cleared_raid_events;
    std::set<std::string> cleared_strike_events;
    std::set<std::string> cleared_dungeon_paths;
    std::set<std::string> killed_world_bosses;
    std::vector<WizardVaultObjective> wizard_vault_weekly;
    long long refreshed = 0; // unix time in seconds, everything from before a reset is outdated
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CompletionCache, raid_wings, dungeon_defs, world_bosses,
                                                cleared_raid_events, cleared_strike_events, cleared_dungeon_paths,
                                                killed_world_bosses, wizard_vault_weekly, refreshed)

struct MiniEntry
{
    int id = 0;
    int item_id = 0;
    std::string name;
};

struct DyeEntry
{
    int item_id = 0;
    std::string name;
    std::string rarity;
    std::array<int, 3> color = {};
};

struct NeededRow
{
    std::string name;
    int buy_order;   // highest buy order (copper)
    int instant_buy; // lowest sell listing (copper)
    bool has_price;
    std::array<int, 3> color = {}; // of a dye, black for everything else
};

struct LockedCollection
{
    std::string name;
    std::vector<NeededRow> rows;
    long long total_buy_order = 0;
    long long total_instant_buy = 0;
    bool has_any_price = false;
    std::string extra_items; // what the achievement needs besides the skins
};

/* Minis or dyes */
struct MissingUnlocks
{
    std::vector<LockedCollection> collections; // everything missing that can be traded
    std::vector<std::string> account_bound;
    std::vector<std::string> unlocked;
    bool loaded = false;
    bool prices_incomplete = false;
    std::string error;
};
