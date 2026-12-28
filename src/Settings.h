#ifndef SETTINGS_H
#define SETTINGS_H

#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "mumble/Mumble.h"
#include "nexus/Nexus.h"
#include "rtapi/RTAPI.hpp"

#include "Types.h"

extern const char *SHOW_WINDOW;
extern const char *FORGE_VERSION;
extern const char *BACKEND_VERSION;
extern const char *CLICKER_VERSION;

namespace Settings
{
    extern std::mutex Mutex;
    extern json Settings;

    void Load(std::filesystem::path SettingsPath);
    void Save(std::filesystem::path SettingsPath);

    void ToggleShowWindow(std::filesystem::path SettingsPath);

    extern bool ShowWindow;
    extern std::string ThemeName;
    extern int FontSizePercent;
    extern std::string ForgeVersion;
    extern std::string BackendVersion;
    extern std::string ClickerVersion;
    extern float EctoRate;
    extern std::string BackendVersion;
    extern std::string ClickerVersion;
    extern std::string APIKey;
    extern bool ShowAPIKeys;
    extern bool ScriptsInBackground;
    extern bool ShowOutdatedOrders;
    extern bool ShowFilledOrders;
    extern bool OrderPopupsForAllAccounts;
    extern std::string OrdersAccount; // the name of the one that the Orders tab shows first, empty for the main account
    extern int TradeHistoryDays;      // the last chosen period
    extern int PopupSeconds;          // how long a popup stays
    extern std::string StartTab;      // empty for the one that was used last
    extern std::string LastTab;
    extern bool HideNotificationsInCombat;
    extern bool ShowTradingTabs;
    extern bool ShowRaidingTabs;
    extern bool ShowAccountTabs;
    extern bool RaidBossesOnly;
    extern bool ShowDungeons;
    extern bool ShowWorldBosses;
    extern bool ShowCollectionPriceSilver;
    extern bool ShowCollectionPriceCopper;
    extern bool ShowOtherCollections;
    extern bool WheelRaids;
    extern bool WheelIbsStrikes;
    extern bool WheelEodStrikes;
    extern bool WheelSotoStrikes;
    extern bool WheelOtherStrikes;
    extern bool WheelOpenBossesOnly;
    extern bool WheelNormalMode;
    extern bool WheelChallengeMode;
    extern bool FashionMale;
    extern std::vector<SavedOutfit> SavedOutfits;
    extern std::string WingmanPlayer;
    extern std::map<std::string, std::map<std::string, std::string>> WingmanCardBosses; // chosen for the player cards, by account and type of the content
    extern std::map<std::string, std::vector<std::string>> WingmanTopPlayers; // the last known ones by type of the content, best first
    extern std::set<std::string> WheelExcludedSpecs;
    extern std::map<std::string, std::set<std::string>> WheelPlayerExcludedSpecs; // of the other players
    extern bool WheelRoles;
    extern std::map<std::string, std::string> WheelPlayerRoles; // a name of SquadRoles::WISHES, the own name is empty
    extern std::string SquadNotesSyncFolder;
    extern std::string SquadNotesName;
    extern std::string SquadNotesId;
    extern std::set<long long> NotifiedOutdatedOrderIds;
    extern std::vector<CustomItem> CustomItems;
    extern std::vector<WatchlistPriceAlert> WatchlistPriceAlerts;
    extern std::set<std::string> FavouritePrices;
    extern std::set<std::string> FinishedCollections;
    extern std::set<std::string> SkippedCollections;
    extern std::vector<SecondaryAccount> SecondaryAPIKeys;
    extern std::map<std::string, CompletionCache> CompletionCaches;
    extern std::map<std::string, std::vector<CharacterInfo>> CharacterCaches;
    extern std::map<std::string, GearCheck> GearChecks; // the last ones, by API key
}

#endif
