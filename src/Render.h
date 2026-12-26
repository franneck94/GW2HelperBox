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

#include "Data.h"
#include "ItemPrices.h"
#include "Settings.h"
#include "SquadNotes.h"
#include "Theme.h"
#include "Types.h"

class Render
{
public:
    constexpr static auto NUMBER_COLUMN_WIDTH_PX = 25.0F;
    constexpr static auto OFFSET_PX = 40.0F;

    Data data;
    bool &show_window;

    void render();
    void initialize_memory_reader();
    void shutdown_memory_reader();

    Render(bool &show_window) : show_window(show_window) {}

private:
    enum class PriceFilter
    {
        Favourites,
        All,
        Gear,
        Craft,
        Runes,
        Forges,
        Sigils,
        Relics,
    };

    enum class CollectionSort
    {
        InstantBuy,
        BuyOrder,
        ItemsNeeded,
        TotalDiff,
    };

    using SkinCollections = std::map<std::string, std::vector<std::pair<int, std::string>>>; // name -> skin IDs and names

    void render_table(const std::string &request_id, float width);
    void top_section_child();

    void table_child();
    void render_tables_for_commands(const std::set<std::string> &commands, Theme::ColumnLayout &layout);
    void my_orders_child();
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
    void delivery_child();
    void calculators_child();
    void roulette_child();
    void update_wheel_clears();
    void settings_child();
    void weekly_child();
    void characters_child();
    void update_infinite_gathering_tools();
    void render_infinite_gathering_tools();
    void squad_notes_child();
    void render_all_accounts(const std::map<std::string, AccountNote> &own_notes, const FriendNotes &friend_notes, const std::string &filter, float controls_start);
    /* The people with a note who were in a group with us, the latest first */
    void render_latest_matches(const std::map<std::string, AccountNote> &own_notes, const FriendNotes &friend_notes, const std::vector<SquadMember> &squad,
                               const std::string &filter, float table_height);
    void render_squad_notes_sharing();
    void render_squad_notes_sync();
    void update_squad_notes_sync();
    void show_own_squad_notes_file();
    void apply_picked_squad_notes_path();
    void merge_squad_notes(SharedNotes shared);
    void render_note_input(const std::string &account_name);

    void render_custom_item_table(const std::string &request_id, const std::string &display_name, float width);
    void watchlist_child();

    void update_outdated_order_notifications();
    void render_squad_note_notifications(float &offset_y);
    void render_outdated_order_notifications(float &offset_y);
    void update_filled_order_notifications();
    void render_filled_order_notifications(float &offset_y);
    void update_watchlist_price_alerts();
    void render_watchlist_price_alert_notifications();

    std::vector<OutdatedOrderNotification> outdated_order_notifications;
    std::vector<OutdatedOrderNotification> pending_outdated_order_notifications;
    std::vector<FilledOrderNotification> filled_order_notifications;
    std::vector<FilledOrderNotification> pending_filled_order_notifications;
    std::chrono::steady_clock::time_point last_my_orders_poll_time{};
    bool my_orders_polling_started = false;
    bool outdated_order_baseline_initialized = false;
    std::vector<PriceAlertNotification> watchlist_price_alert_notifications;
    std::vector<PriceAlertNotification> pending_watchlist_price_alert_notifications;
    ItemPrices watchlist_prices; // only for the alerts, the tables have their own ones
    std::optional<std::chrono::steady_clock::time_point> watchlist_poll_time;
    bool watchlist_alerts_evaluated = true;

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

    std::optional<PriceFilter> price_filter; // active filter for the Prices tab tables, chosen when the tab is first shown

    std::optional<std::future<std::string>> delivery_future;
    long long delivery_coins = 0;
    std::vector<std::pair<int, int>> delivery_items; // {item_id, count} ready to pick up
    bool delivery_requested = false;
    bool delivery_loaded = false;
    std::string delivery_error;

    std::vector<std::future<std::string>> delivery_name_futures;
    std::map<int, std::string> delivery_item_names; // item_id -> name
    bool delivery_names_requested = false;
    bool delivery_names_loaded = false;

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

    static constexpr std::size_t NOTE_BUFFER_SIZE = 512;
    std::map<std::string, std::vector<char>> note_buffers; // account name -> editable note text
    int input_generation = 0; // part of the note field IDs, changes whenever their text is replaced
    int unnamed_notes_generation = 0;
    float squad_notes_controls_height = 0.0f; // between and below the tables, measured in the previous frame
    std::string squad_notes_message;
    bool squad_notes_message_is_error = false;
    std::optional<SharedNotes> unnamed_notes; // picked file that does not say whose notes it has
    char unnamed_notes_name[64] = {};
    bool picking_sync_folder = false;                            // whether the open file dialog is for the sync folder or a merge
    std::array<std::string, 3> applied_sync_config;              // folder, name and ID the sync is running with
    std::vector<SquadNoteNotification> squad_note_notifications; // shown one after another
};
