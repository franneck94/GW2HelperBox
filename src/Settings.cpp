#include <algorithm>
#include <filesystem>
#include <fstream>

#include "Settings.h"
#include "Shared.h"
#include "Theme.h"

const char *SHOW_WINDOW = "ShowWindow";
const char *THEME_NAME = "Theme";
const char *FONT_SIZE_PERCENT = "FontSizePercent";
const char *FORGE_VERSION = "ForgeVersion";
const char *BACKEND_VERSION = "BackendVersion";
const char *CLICKER_VERSION = "ClickerVersion";
const char *ECTO_RATE = "EctoRate";
const char *API_KEY = "APIKey";
const char *SHOW_API_KEYS = "ShowAPIKeys";
const char *SCRIPTS_IN_BACKGROUND = "ScriptsInBackground";
const char *SHOW_OUTDATED_ORDERS = "ShowOutdatedOrders";
const char *SHOW_FILLED_ORDERS = "ShowFilledOrders";
const char *ORDER_POPUPS_FOR_ALL_ACCOUNTS = "OrderPopupsForAllAccounts";
const char *ORDERS_ACCOUNT = "OrdersAccount";
const char *TRADE_HISTORY_DAYS = "TradeHistoryDays";
const char *POPUP_SECONDS = "PopupSeconds";
const char *START_TAB = "StartTab";
const char *LAST_TAB = "LastTab";
const char *HIDE_NOTIFICATIONS_IN_COMBAT = "HideNotificationsInCombat";
const char *SHOW_TRADING_TABS = "ShowTradingTabs";
const char *SHOW_RAIDING_TABS = "ShowRaidingTabs";
const char *SHOW_ACCOUNT_TABS = "ShowAccountTabs";
const char *RAID_BOSSES_ONLY = "RaidBossesOnly";
const char *SHOW_DUNGEONS = "ShowDungeons";
const char *SHOW_WORLD_BOSSES = "ShowWorldBosses";
const char *SHOW_COLLECTION_PRICE_SILVER = "ShowCollectionPriceSilver";
const char *SHOW_COLLECTION_PRICE_COPPER = "ShowCollectionPriceCopper";
const char *SHOW_OTHER_COLLECTIONS = "ShowOtherWeaponCollections";
const char *WHEEL_RAIDS = "WheelRaids";
const char *WHEEL_STRIKES = "WheelStrikes"; // of older versions, for all strikes
const char *WHEEL_IBS_STRIKES = "WheelIbsStrikes";
const char *WHEEL_EOD_STRIKES = "WheelEodStrikes";
const char *WHEEL_SOTO_STRIKES = "WheelSotoStrikes";
const char *WHEEL_OTHER_STRIKES = "WheelOtherStrikes";
const char *WHEEL_OPEN_BOSSES_ONLY = "WheelOpenBossesOnly";
const char *WHEEL_NORMAL_MODE = "WheelNormalMode";
const char *WHEEL_CHALLENGE_MODE = "WheelChallengeMode";
const char *FASHION_MALE = "FashionMale";
const char *SAVED_OUTFITS = "SavedOutfits";
const char *WINGMAN_PLAYER = "WingmanPlayer";
const char *WINGMAN_CARD_BOSSES = "WingmanCardBosses";
const char *WINGMAN_TOP_PLAYERS = "WingmanTopPlayers";
const char *WHEEL_EXCLUDED_SPECS = "WheelExcludedSpecs";
const char *WHEEL_PLAYER_EXCLUDED_SPECS = "WheelPlayerExcludedSpecs";
const char *WHEEL_ROLES = "WheelRoles";
const char *WHEEL_PLAYER_ROLES = "WheelPlayerRoles";
const char *SQUAD_NOTES_SYNC_FOLDER = "SquadNotesSyncFolder";
const char *SQUAD_NOTES_NAME = "SquadNotesName";
const char *SQUAD_NOTES_ID = "SquadNotesId";
const char *NOTIFIED_OUTDATED_ORDER_IDS = "NotifiedOutdatedOrderIds";
const char *CUSTOM_ITEMS = "CustomItems";
const char *WATCHLIST_PRICE_ALERTS = "WatchlistPriceAlerts";
const char *FAVOURITE_PRICES = "FavouritePrices";
const char *FINISHED_COLLECTIONS = "FinishedCollections";
const char *SKIPPED_COLLECTIONS = "SkippedCollections";
const char *SECONDARY_API_KEYS = "SecondaryAPIKeys";
const char *COMPLETION_CACHES = "CompletionCaches";
const char *CHARACTER_CACHES = "CharacterCaches";
const char *GEAR_CHECKS = "GearChecks";
const char *CUSTOM_ITEM_IDS_LEGACY = "CustomItemIds"; // pre-migration format: plain list of item IDs

namespace Settings
{
    std::mutex Mutex;
    json Settings = json::object();

    void Load(std::filesystem::path SettingsPath)
    {
        if (!std::filesystem::exists(SettingsPath))
        {
            return;
        }

        Settings::Mutex.lock();
        {
            try
            {
                std::ifstream file(SettingsPath);
                Settings = json::parse(file);
                file.close();
            }
            catch (json::parse_error &ex)
            {
                Globals::APIDefs->Log(LOGL_WARNING, Globals::ADDON_NAME, "Settings.json could not be parsed.");
                Globals::APIDefs->Log(LOGL_WARNING, Globals::ADDON_NAME, ex.what());
            }
        }
        Settings::Mutex.unlock();

        /* Widget */
        if (!Settings[SHOW_WINDOW].is_null())
            Settings[SHOW_WINDOW].get_to<bool>(ShowWindow);
        if (!Settings[THEME_NAME].is_null())
            Settings[THEME_NAME].get_to<std::string>(ThemeName);
        if (!Settings[FONT_SIZE_PERCENT].is_null())
            FontSizePercent = std::clamp(Settings[FONT_SIZE_PERCENT].get<int>(), Theme::MIN_FONT_SIZE_PERCENT, Theme::MAX_FONT_SIZE_PERCENT);
        if (!Settings[FORGE_VERSION].is_null())
            Settings[FORGE_VERSION].get_to<std::string>(ForgeVersion);
        if (!Settings[BACKEND_VERSION].is_null())
            Settings[BACKEND_VERSION].get_to<std::string>(BackendVersion);
        if (!Settings[CLICKER_VERSION].is_null())
            Settings[CLICKER_VERSION].get_to<std::string>(ClickerVersion);
        if (!Settings[ECTO_RATE].is_null())
            Settings[ECTO_RATE].get_to<float>(EctoRate);
        if (!Settings[API_KEY].is_null())
            Settings[API_KEY].get_to<std::string>(APIKey);
        if (!Settings[SHOW_API_KEYS].is_null())
            Settings[SHOW_API_KEYS].get_to<bool>(ShowAPIKeys);
        if (!Settings[SCRIPTS_IN_BACKGROUND].is_null())
            Settings[SCRIPTS_IN_BACKGROUND].get_to<bool>(ScriptsInBackground);
        if (!Settings[SHOW_OUTDATED_ORDERS].is_null())
            Settings[SHOW_OUTDATED_ORDERS].get_to<bool>(ShowOutdatedOrders);
        if (!Settings[SHOW_FILLED_ORDERS].is_null())
            Settings[SHOW_FILLED_ORDERS].get_to<bool>(ShowFilledOrders);
        if (!Settings[ORDER_POPUPS_FOR_ALL_ACCOUNTS].is_null())
            Settings[ORDER_POPUPS_FOR_ALL_ACCOUNTS].get_to<bool>(OrderPopupsForAllAccounts);
        if (!Settings[ORDERS_ACCOUNT].is_null())
            Settings[ORDERS_ACCOUNT].get_to<std::string>(OrdersAccount);
        if (!Settings[TRADE_HISTORY_DAYS].is_null())
            Settings[TRADE_HISTORY_DAYS].get_to<int>(TradeHistoryDays);
        if (!Settings[POPUP_SECONDS].is_null())
            Settings[POPUP_SECONDS].get_to<int>(PopupSeconds);
        if (!Settings[START_TAB].is_null())
            Settings[START_TAB].get_to<std::string>(StartTab);
        if (!Settings[LAST_TAB].is_null())
            Settings[LAST_TAB].get_to<std::string>(LastTab);
        if (!Settings[HIDE_NOTIFICATIONS_IN_COMBAT].is_null())
            Settings[HIDE_NOTIFICATIONS_IN_COMBAT].get_to<bool>(HideNotificationsInCombat);
        if (!Settings[SHOW_TRADING_TABS].is_null())
            Settings[SHOW_TRADING_TABS].get_to<bool>(ShowTradingTabs);
        if (!Settings[SHOW_RAIDING_TABS].is_null())
            Settings[SHOW_RAIDING_TABS].get_to<bool>(ShowRaidingTabs);
        if (!Settings[SHOW_ACCOUNT_TABS].is_null())
            Settings[SHOW_ACCOUNT_TABS].get_to<bool>(ShowAccountTabs);
        if (!Settings[RAID_BOSSES_ONLY].is_null())
            Settings[RAID_BOSSES_ONLY].get_to<bool>(RaidBossesOnly);
        if (!Settings[SHOW_DUNGEONS].is_null())
            Settings[SHOW_DUNGEONS].get_to<bool>(ShowDungeons);
        if (!Settings[SHOW_WORLD_BOSSES].is_null())
            Settings[SHOW_WORLD_BOSSES].get_to<bool>(ShowWorldBosses);
        if (!Settings[SHOW_COLLECTION_PRICE_SILVER].is_null())
            Settings[SHOW_COLLECTION_PRICE_SILVER].get_to<bool>(ShowCollectionPriceSilver);
        if (!Settings[SHOW_COLLECTION_PRICE_COPPER].is_null())
            Settings[SHOW_COLLECTION_PRICE_COPPER].get_to<bool>(ShowCollectionPriceCopper);
        if (!Settings[SHOW_OTHER_COLLECTIONS].is_null())
            Settings[SHOW_OTHER_COLLECTIONS].get_to<bool>(ShowOtherCollections);
        if (!Settings[WHEEL_RAIDS].is_null())
            Settings[WHEEL_RAIDS].get_to<bool>(WheelRaids);
        if (!Settings[WHEEL_STRIKES].is_null())
            WheelIbsStrikes = WheelEodStrikes = WheelSotoStrikes = WheelOtherStrikes = Settings[WHEEL_STRIKES].get<bool>();
        if (!Settings[WHEEL_IBS_STRIKES].is_null())
            Settings[WHEEL_IBS_STRIKES].get_to<bool>(WheelIbsStrikes);
        if (!Settings[WHEEL_EOD_STRIKES].is_null())
            Settings[WHEEL_EOD_STRIKES].get_to<bool>(WheelEodStrikes);
        if (!Settings[WHEEL_SOTO_STRIKES].is_null())
            Settings[WHEEL_SOTO_STRIKES].get_to<bool>(WheelSotoStrikes);
        if (!Settings[WHEEL_OTHER_STRIKES].is_null())
            Settings[WHEEL_OTHER_STRIKES].get_to<bool>(WheelOtherStrikes);
        if (!Settings[WHEEL_OPEN_BOSSES_ONLY].is_null())
            Settings[WHEEL_OPEN_BOSSES_ONLY].get_to<bool>(WheelOpenBossesOnly);
        if (!Settings[WHEEL_NORMAL_MODE].is_null())
            Settings[WHEEL_NORMAL_MODE].get_to<bool>(WheelNormalMode);
        if (!Settings[WHEEL_CHALLENGE_MODE].is_null())
            Settings[WHEEL_CHALLENGE_MODE].get_to<bool>(WheelChallengeMode);
        if (!Settings[FASHION_MALE].is_null())
            Settings[FASHION_MALE].get_to<bool>(FashionMale);
        if (!Settings[SAVED_OUTFITS].is_null())
            Settings[SAVED_OUTFITS].get_to<std::vector<SavedOutfit>>(SavedOutfits);
        /* older versions saved an empty name instead of the default player */
        if (Settings[WINGMAN_PLAYER].is_string() && !Settings[WINGMAN_PLAYER].get<std::string>().empty())
            Settings[WINGMAN_PLAYER].get_to<std::string>(WingmanPlayer);
        if (!Settings[WINGMAN_CARD_BOSSES].is_null())
            Settings[WINGMAN_CARD_BOSSES].get_to<std::map<std::string, std::map<std::string, std::string>>>(WingmanCardBosses);
        if (!Settings[WINGMAN_TOP_PLAYERS].is_null())
            Settings[WINGMAN_TOP_PLAYERS].get_to<std::map<std::string, std::vector<std::string>>>(WingmanTopPlayers);
        if (!Settings[WHEEL_EXCLUDED_SPECS].is_null())
            Settings[WHEEL_EXCLUDED_SPECS].get_to<std::set<std::string>>(WheelExcludedSpecs);
        if (!Settings[WHEEL_PLAYER_EXCLUDED_SPECS].is_null())
            Settings[WHEEL_PLAYER_EXCLUDED_SPECS].get_to<std::map<std::string, std::set<std::string>>>(WheelPlayerExcludedSpecs);
        if (!Settings[WHEEL_ROLES].is_null())
            Settings[WHEEL_ROLES].get_to<bool>(WheelRoles);
        if (!Settings[WHEEL_PLAYER_ROLES].is_null())
            Settings[WHEEL_PLAYER_ROLES].get_to<std::map<std::string, std::string>>(WheelPlayerRoles);
        if (!Settings[SQUAD_NOTES_SYNC_FOLDER].is_null())
            Settings[SQUAD_NOTES_SYNC_FOLDER].get_to<std::string>(SquadNotesSyncFolder);
        if (!Settings[SQUAD_NOTES_NAME].is_null())
            Settings[SQUAD_NOTES_NAME].get_to<std::string>(SquadNotesName);
        if (!Settings[SQUAD_NOTES_ID].is_null())
            Settings[SQUAD_NOTES_ID].get_to<std::string>(SquadNotesId);
        if (!Settings[NOTIFIED_OUTDATED_ORDER_IDS].is_null())
            Settings[NOTIFIED_OUTDATED_ORDER_IDS].get_to<std::set<long long>>(NotifiedOutdatedOrderIds);
        if (!Settings[CUSTOM_ITEMS].is_null())
            Settings[CUSTOM_ITEMS].get_to<std::vector<CustomItem>>(CustomItems);
        else if (!Settings[CUSTOM_ITEM_IDS_LEGACY].is_null())
        {
            /* migrate the old plain-ID watchlist format */
            std::vector<int> legacy_ids;
            Settings[CUSTOM_ITEM_IDS_LEGACY].get_to<std::vector<int>>(legacy_ids);
            for (const auto item_id : legacy_ids)
                CustomItems.push_back(CustomItem{item_id, ""});
        }

        if (!Settings[WATCHLIST_PRICE_ALERTS].is_null())
            Settings[WATCHLIST_PRICE_ALERTS].get_to<std::vector<WatchlistPriceAlert>>(WatchlistPriceAlerts);

        if (!Settings[FAVOURITE_PRICES].is_null())
            Settings[FAVOURITE_PRICES].get_to<std::set<std::string>>(FavouritePrices);
        if (!Settings[FINISHED_COLLECTIONS].is_null())
            Settings[FINISHED_COLLECTIONS].get_to<std::set<std::string>>(FinishedCollections);
        if (!Settings[SKIPPED_COLLECTIONS].is_null())
            Settings[SKIPPED_COLLECTIONS].get_to<std::set<std::string>>(SkippedCollections);

        if (!Settings[SECONDARY_API_KEYS].is_null())
            Settings[SECONDARY_API_KEYS].get_to<std::vector<SecondaryAccount>>(SecondaryAPIKeys);

        if (!Settings[COMPLETION_CACHES].is_null())
            Settings[COMPLETION_CACHES].get_to<std::map<std::string, CompletionCache>>(CompletionCaches);

        if (!Settings[CHARACTER_CACHES].is_null())
            Settings[CHARACTER_CACHES].get_to<std::map<std::string, std::vector<CharacterInfo>>>(CharacterCaches);

        if (!Settings[GEAR_CHECKS].is_null())
            Settings[GEAR_CHECKS].get_to<std::map<std::string, GearCheck>>(GearChecks);
    }

    void Save(std::filesystem::path SettingsPath)
    {
        Settings::Mutex.lock();
        {
            Settings[SHOW_WINDOW] = ShowWindow;
            Settings[THEME_NAME] = ThemeName;
            Settings[FONT_SIZE_PERCENT] = FontSizePercent;
            Settings[FORGE_VERSION] = ForgeVersion;
            Settings[BACKEND_VERSION] = BackendVersion;
            Settings[CLICKER_VERSION] = ClickerVersion;
            Settings[ECTO_RATE] = EctoRate;
            Settings[API_KEY] = APIKey;
            Settings[SHOW_API_KEYS] = ShowAPIKeys;
            Settings[SCRIPTS_IN_BACKGROUND] = ScriptsInBackground;
            Settings[SHOW_OUTDATED_ORDERS] = ShowOutdatedOrders;
            Settings[SHOW_FILLED_ORDERS] = ShowFilledOrders;
            Settings[ORDER_POPUPS_FOR_ALL_ACCOUNTS] = OrderPopupsForAllAccounts;
            Settings[ORDERS_ACCOUNT] = OrdersAccount;
            Settings[TRADE_HISTORY_DAYS] = TradeHistoryDays;
            Settings[POPUP_SECONDS] = PopupSeconds;
            Settings[START_TAB] = StartTab;
            Settings[LAST_TAB] = LastTab;
            Settings[HIDE_NOTIFICATIONS_IN_COMBAT] = HideNotificationsInCombat;
            Settings[SHOW_TRADING_TABS] = ShowTradingTabs;
            Settings[SHOW_RAIDING_TABS] = ShowRaidingTabs;
            Settings[SHOW_ACCOUNT_TABS] = ShowAccountTabs;
            Settings[RAID_BOSSES_ONLY] = RaidBossesOnly;
            Settings[SHOW_DUNGEONS] = ShowDungeons;
            Settings[SHOW_WORLD_BOSSES] = ShowWorldBosses;
            Settings[SHOW_COLLECTION_PRICE_SILVER] = ShowCollectionPriceSilver;
            Settings[SHOW_COLLECTION_PRICE_COPPER] = ShowCollectionPriceCopper;
            Settings[SHOW_OTHER_COLLECTIONS] = ShowOtherCollections;
            Settings[WHEEL_RAIDS] = WheelRaids;
            Settings[WHEEL_IBS_STRIKES] = WheelIbsStrikes;
            Settings[WHEEL_EOD_STRIKES] = WheelEodStrikes;
            Settings[WHEEL_SOTO_STRIKES] = WheelSotoStrikes;
            Settings[WHEEL_OTHER_STRIKES] = WheelOtherStrikes;
            Settings[WHEEL_OPEN_BOSSES_ONLY] = WheelOpenBossesOnly;
            Settings[WHEEL_NORMAL_MODE] = WheelNormalMode;
            Settings[WHEEL_CHALLENGE_MODE] = WheelChallengeMode;
            Settings[FASHION_MALE] = FashionMale;
            Settings[SAVED_OUTFITS] = SavedOutfits;
            Settings[WINGMAN_PLAYER] = WingmanPlayer;
            Settings[WINGMAN_CARD_BOSSES] = WingmanCardBosses;
            Settings[WINGMAN_TOP_PLAYERS] = WingmanTopPlayers;
            Settings[WHEEL_EXCLUDED_SPECS] = WheelExcludedSpecs;
            Settings[WHEEL_PLAYER_EXCLUDED_SPECS] = WheelPlayerExcludedSpecs;
            Settings[WHEEL_ROLES] = WheelRoles;
            Settings[WHEEL_PLAYER_ROLES] = WheelPlayerRoles;
            Settings[SQUAD_NOTES_SYNC_FOLDER] = SquadNotesSyncFolder;
            Settings[SQUAD_NOTES_NAME] = SquadNotesName;
            Settings[SQUAD_NOTES_ID] = SquadNotesId;
            Settings[NOTIFIED_OUTDATED_ORDER_IDS] = NotifiedOutdatedOrderIds;
            Settings[CUSTOM_ITEMS] = CustomItems;
            Settings[WATCHLIST_PRICE_ALERTS] = WatchlistPriceAlerts;
            Settings[FAVOURITE_PRICES] = FavouritePrices;
            Settings[FINISHED_COLLECTIONS] = FinishedCollections;
            Settings[SKIPPED_COLLECTIONS] = SkippedCollections;
            Settings[SECONDARY_API_KEYS] = SecondaryAPIKeys;
            Settings[COMPLETION_CACHES] = CompletionCaches;
            Settings[CHARACTER_CACHES] = CharacterCaches;
            Settings[GEAR_CHECKS] = GearChecks;

            std::ofstream file(SettingsPath);
            file << Settings.dump(1, '\t') << std::endl;

            file.close();
        }
        Settings::Mutex.unlock();
    }

    void ToggleShowWindow(std::filesystem::path SettingsPath)
    {
        ShowWindow = !ShowWindow;

        Save(SettingsPath);
    }

    bool ShowWindow = true;
    std::string ThemeName = Theme::DEFAULT_NAME;
    int FontSizePercent = 100;
    std::string ForgeVersion = "0.1.0";
    std::string BackendVersion = "0.1.0";
    std::string ClickerVersion = "0.1.0";
    float EctoRate = 0.90f;
    std::string APIKey;
    bool ShowAPIKeys = false;
    bool ScriptsInBackground = true;
    bool ShowOutdatedOrders = true;
    bool ShowFilledOrders = true;
    bool OrderPopupsForAllAccounts = false;
    std::string OrdersAccount;
    int TradeHistoryDays = 7;
    int PopupSeconds = 10;
    std::string StartTab;
    std::string LastTab;
    bool HideNotificationsInCombat = true;
    bool ShowTradingTabs = true;
    bool ShowRaidingTabs = true;
    bool ShowAccountTabs = true;
    bool RaidBossesOnly = false;
    bool ShowDungeons = true;
    bool ShowWorldBosses = true;
    bool ShowCollectionPriceSilver = false;
    bool ShowCollectionPriceCopper = false;
    bool ShowOtherCollections = false;
    bool WheelRaids = true;
    bool WheelIbsStrikes = true;
    bool WheelEodStrikes = true;
    bool WheelSotoStrikes = true;
    bool WheelOtherStrikes = true;
    bool WheelOpenBossesOnly = false;
    bool WheelNormalMode = false;
    bool WheelChallengeMode = false;
    bool FashionMale = false;
    std::vector<SavedOutfit> SavedOutfits;
    std::string WingmanPlayer = "Kerkhoven.8264";
    std::map<std::string, std::map<std::string, std::string>> WingmanCardBosses;
    std::map<std::string, std::vector<std::string>> WingmanTopPlayers;
    std::set<std::string> WheelExcludedSpecs;
    std::map<std::string, std::set<std::string>> WheelPlayerExcludedSpecs;
    bool WheelRoles = true;
    std::map<std::string, std::string> WheelPlayerRoles;
    std::string SquadNotesSyncFolder;
    std::string SquadNotesName;
    std::string SquadNotesId;
    std::set<long long> NotifiedOutdatedOrderIds;
    std::vector<CustomItem> CustomItems;
    std::vector<WatchlistPriceAlert> WatchlistPriceAlerts;
    std::set<std::string> FavouritePrices;
    std::set<std::string> FinishedCollections;
    std::set<std::string> SkippedCollections;
    std::vector<SecondaryAccount> SecondaryAPIKeys;
    std::map<std::string, CompletionCache> CompletionCaches;
    std::map<std::string, std::vector<CharacterInfo>> CharacterCaches;
    std::map<std::string, GearCheck> GearChecks;
}
