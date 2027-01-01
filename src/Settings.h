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
    extern std::string APIKey;
    extern bool ShowAPIKeys;
    extern bool ShowBestDifference;
    extern bool ShowLivePace;
    extern std::map<std::string, std::map<std::string, std::vector<int>>> RaidKillHistory; // latest last, by group and boss
    extern bool ShowLogPopups;
    extern int PopupSeconds;     // how long a popup stays
    extern std::string StartTab; // empty for the one that was used last
    extern std::string LastTab;
    extern bool HideNotificationsInCombat;
    extern bool ShowRaidingTabs;
    extern bool ShowAccountTabs;
    extern bool RaidBossesOnly;
    extern bool ShowDungeons;
    extern bool ShowWorldBosses;
    extern bool ShowCollectionPriceSilver;
    extern bool ShowCollectionPriceCopper;
    extern bool ShowOtherCollections;
    extern bool ConnectReplayer;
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
    extern std::map<std::string, std::vector<std::string>> WingmanTopPlayers;           // the last known ones by type of the content, best first
    extern std::set<std::string> WheelExcludedSpecs;
    extern std::map<std::string, std::set<std::string>> WheelPlayerExcludedSpecs;            // of the other players
    extern std::map<std::string, std::set<std::string>> WheelSpecPresets;                    // own included specs, by name of the preset
    extern std::map<std::string, std::map<std::string, std::vector<std::string>>> TierLists; // names by tier, by kind of the list
    extern std::map<std::string, std::string> TierListHeaders;                               // custom ones by kind of the list
    extern bool WheelRoles;
    extern bool WheelNoRepeats;
    extern std::map<std::string, std::int64_t> WheelRecentBosses;                       // when they were rolled
    extern std::map<std::string, std::map<std::string, std::int64_t>> WheelRecentSpecs; // by player, the own name is empty
    extern std::vector<std::string> WheelHistory;                                       // newest first
    extern std::map<std::string, std::string> WheelPlayerRoles;                         // a name of SquadRoles::WISHES, by account
    extern std::set<std::string> EnabledPlugins;                                        // file names, ticked by the user
    extern std::map<std::string, int> RaidBestTimes;                                    // in milliseconds, by boss or wing
    extern std::map<std::string, std::map<std::string, int>> RaidGroupBestTimes;        // the same for each own group
    extern std::string RaidGroup;                                                       // the selected one, empty for the default
    extern std::set<std::string> FinishedCollections;
    extern std::set<std::string> SkippedCollections;
    extern std::vector<SecondaryAccount> SecondaryAPIKeys;
    extern std::map<std::string, CompletionCache> CompletionCaches;
    extern std::map<std::string, std::vector<CharacterInfo>> CharacterCaches;
    extern std::map<std::string, GearCheck> GearChecks; // the last ones, by API key
}

#endif
