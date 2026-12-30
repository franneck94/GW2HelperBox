#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <future>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "nexus/Nexus.h"

#include "ItemPrices.h"
#include "Settings.h"
#include "Squad.h"
#include "Theme.h"
#include "Types.h"

class Render
{
public:
    bool &show_window;

    void render();

    Render(bool &show_window) : show_window(show_window) {}

private:
    enum class CollectionSort
    {
        InstantBuy,
        BuyOrder,
        ItemsNeeded,
        TotalDiff,
    };

    using SkinCollections = std::map<std::string, std::vector<std::pair<int, std::string>>>; // name -> skin IDs and names

    void collections_child();
    void refresh_collections();
    NeededRow find_needed_row(int skin_id, const std::string &skin_name) const;
    void render_skin_collections(const std::string &title, const SkinCollections &collections, const ImVec4 &color, ImGuiTreeNodeFlags flags);
    void request_minis();
    void store_minis();
    void request_dyes();
    void store_dyes();
    void render_missing_unlocks(const std::string &title, const char *column_name, const ImVec4 &color, MissingUnlocks &unlocks);
    void sort_collections(std::vector<LockedCollection> &collections) const;
    void render_locked_collection(const LockedCollection &entry, bool can_skip);
    void roulette_child();
    void update_wheel_clears();
    void settings_child();
    void weekly_child();
    void characters_child();
    void update_infinite_gathering_tools();
    void render_infinite_gathering_tools();
    std::optional<std::future<std::string>> account_skins_future;
    std::set<int> unlocked_skins;
    bool account_skins_requested = false;
    bool account_skins_loaded = false;
    std::string account_skins_error;

    std::vector<std::future<std::string>> collection_price_futures;
    std::map<int, std::pair<int, int>> collection_item_prices; // item_id -> {buy_unit, sell_unit} copper
    bool collection_prices_requested = false;
    bool collection_prices_loaded = false;
    CollectionSort collection_sort = CollectionSort::InstantBuy;
    bool collections_sort_ascending = true;

    std::optional<std::future<std::string>> account_minis_future;
    std::optional<std::future<std::string>> minis_def_future;
    static constexpr std::size_t MINI_PRICE_BATCH_SIZE = 200;
    std::vector<std::future<std::string>> mini_price_futures;
    std::optional<std::future<std::string>> mini_collections_future;
    std::vector<MiniEntry> locked_minis; // everything missing, only filled until the prices arrive
    MissingUnlocks minis;

    std::optional<std::future<std::string>> account_dyes_future;
    std::optional<std::future<std::string>> dyes_def_future;
    std::vector<DyeEntry> locked_dyes; // like locked_minis
    ItemPrices dye_prices;
    MissingUnlocks dyes;

    bool is_start_tab_opened = false;

    std::optional<std::future<std::string>> raids_def_future;
    std::optional<std::future<std::string>> dungeons_def_future;
    std::optional<std::future<std::string>> account_raids_future;
    std::optional<std::future<std::string>> account_dungeons_future;
    std::optional<std::future<std::string>> worldbosses_def_future;
    std::optional<std::future<std::string>> account_worldbosses_future;
    std::optional<std::future<std::string>> weekly_strikes_future;
    std::optional<std::future<std::string>> wizard_vault_weekly_future;
    bool weekly_requested = false;
    bool weekly_loaded = false;
    std::string weekly_error;
    std::string weekly_strikes_error;
    std::string wizard_vault_weekly_error;
    int completions_account_index = 0; // 0 = main account, 1..N = secondary keys
    std::string loaded_completions_account_key;
    std::chrono::sys_seconds shown_completions_reset{};         // the last reset before the shown data
    std::map<std::string, long long> completions_request_times; // unix time by API key
    std::string weekly_request_account_key;
    std::string weekly_request_account_name;
    std::vector<std::pair<std::string, std::string>> completions_refresh_queue; // name and API key
    std::set<std::string> failed_completions_accounts;
    std::vector<RaidWing> raid_wings;
    std::vector<std::pair<std::string, std::vector<std::string>>> dungeon_defs; // dungeon id -> path ids
    std::vector<std::string> world_bosses;                                      // all world boss ids
    std::set<std::string> cleared_raid_events;
    std::set<std::string> cleared_strike_events;
    std::set<std::string> cleared_dungeon_paths;
    std::set<std::string> killed_world_bosses;
    std::vector<WizardVaultObjective> wizard_vault_weekly;

    std::optional<std::future<std::string>> wheel_raids_future;
    std::optional<std::future<std::string>> wheel_strikes_future;
    std::set<std::string> wheel_raid_clears;
    std::set<std::string> wheel_strike_clears;
    std::optional<std::string> wheel_clears_key; // the clears belong to
    std::chrono::steady_clock::time_point wheel_clears_time{};
    std::string wheel_clears_hint;

    std::optional<std::future<std::string>> characters_future;
    std::vector<CharacterInfo> characters;
    bool characters_requested = false;
    bool characters_loaded = false;
    std::string characters_error;
    int characters_account_index = 0; // 0 = main account, 1..N = secondary keys
    std::string loaded_characters_account_key;
    std::string characters_request_account_key;
    std::string characters_request_account_name;
    std::vector<std::pair<std::string, std::string>> characters_refresh_queue; // name and API key
    std::set<std::string> failed_characters_accounts;
    std::optional<std::future<std::string>> gathering_tools_future;
    std::set<int> requested_gathering_tools;
    std::map<int, std::string> infinite_gathering_tools; // item id and name
    bool gathering_tools_failed = false;
    float characters_table_width = 0.0f; // to show all columns in full, measured in the previous frame
    std::array<float, 9> characters_column_widths = {};
};
