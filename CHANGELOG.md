# Changelog

All notable changes to this project will be documented in this file.

## How To Update

0. Exit from the game and check if GW2 HelperBox++ is still active in Task Manager, if so -> stop it
1. Download the new DLL and place it in addon dir: XXX\GW2\addons\GW2HB
2. Delete all .exe files in addon dir: XXX\GW2\addons\GW2HB
3. Start the game and load the Addon. This will trigger the download of the updated. exe files
4. Restart the game

## Unreleased

- CMake now checks the `GW2_INSTALL_PATH` environment variable before falling back to `D:/GW2`.
- Builds are also copied to the addons directory of a second game installation if it exists, `D:/GW2_2` by default (`GW2_SECOND_INSTALL_PATH` in CMake).
- Moved the total price of all open weapon collections into the "Weapons" section of the Collections tab.
- The "Locked - No Price Data" heading in the Collections tab is only shown if there are such collections.
- The Collections tab now has prices for the Abaddon's, Aetherized, Cavalier, Shifting Sands, War God's and Winter's weapon collections and for the missing hammers of the Merciless and Spectral collections. Skins that were only shown as a number have their name.
- Added optional "Other Weapons" and "Armor" sections to the Collections tab with the 37 weapon and 8 armor collections outside of the Black Lion category that can be bought on the trading post, such as Destroyer Weapons or Exotic Attire. Turn them on with "Show Other Weapons and Armor" in the Settings tab. If several items have the same skin, the cheapest one is listed.
- Added the Sun Core Weapon Collection to the Collections tab.
- Restoring a skipped collection checks it again and loads its prices.
- The addon window has its own look now: dark colors with golden accents, rounded corners and more space between the elements. Other addons are not affected.
- Gold, silver and copper have their own colors in the Prices, Orders and Calculators tabs.
- The outdated orders in the Orders tab have red headings and the up to date ones green headings.
- The calculators are shown as cards of the same width, and the last row of the Krait materials is no longer cut off.
- The tables in the Prices tab always fill the width of the window and are directly below each other, without gaps after short tables.
- Added favourites to the Prices tab: click the star of a table to add it. If there are favourites, only they are shown at first, otherwise all tables.
- The tables in the Characters tab fill the width of the window, the name column takes a quarter of it.
- The Krait calculators show the total crafting cost and the profit for the chosen amount, based on the prices and the ecto rate of the Prices tab.
- The tabs at the top of the window stay visible while scrolling.
- Fixed scrolling in the Collections tab getting stuck in the "Account Bound" and "Unlocked" mini lists. They now scroll together with the tab.
- The Settings tab is sorted by the tabs the settings are used in, settings for several tabs are in the "General" section. It lists all added API keys, which are shown as "*" unless you tick "Show API Keys".
- Added a theme and a font size to the Settings tab. Both only change this addon. "Nexus Style" uses the look you set in Nexus.
- The result of the profit calculator is colored correctly for amounts without silver and copper.
- Moved the skill cast list and its comparison with RTAPI from the Memory Reader tab to debug builds of GW2 RotaHelper.

## 1.4.0

- Added a list of the minis missing from your account to the Collections tab. Tradeable minis are grouped by the mini collections of the game with the buy order and instant-buy prices of each collection and mini, account bound minis are listed separately.
- Added a "Merge" button to the Squad Notes tab to load the notes from another player's file. They are shown separately under that player's name with how often they saw each account, and do not change your own notes. If several people have a note on the same player, each of them has their own row. The file dialog starts in the Downloads folder.
- Added a "Show My File" button to the Squad Notes tab that creates a file with your notes and shows it in its folder, so you can share it. It carries your account name or a nickname of your choice.
- Added an "Add Blocked Players" button to the Squad Notes tab that adds the players on your block list in the game to your notes. Like the Memory Reader tab, it is only part of debug builds.
- Added a popup in the top left corner when someone with a note joins your squad or party or is invited to it. Several popups are shown one after another for 3 seconds each.
- Added an optional squad notes sync with friends through a shared cloud folder. Notes and how often each person saw an account are shown separately per friend. The notes of your friends stay available after turning the sync off.
- Added a "Refresh All Accounts" button to the Completions and Characters tabs.
- Added a list of the characters with infinite gathering tools to the Characters tab.
- Added a price difference column to the outdated buy and sell orders.
- Added a list of your skill casts with the skill ID and whether the cast was successful to the Memory Reader tab, which is only part of debug builds. A cast that is stopped after the skill has already taken effect counts as successful, with quickness and slow taken into account.
- Moved the memory reading of debug builds to a separate private repository. The addon builds without it, only the Memory Reader tab and the "Add Blocked Players" button are missing then. The list of skill casts says right away if the needed code is missing from the game file, which usually means the game was updated.
- Added a comparison of the skill casts read from memory with the ones from the combat events of the RTAPI addon to the Memory Reader tab.
- Updated the Nexus API to version 6 and the Mumble and RTAPI headers to their latest versions.
- Added options to hide the dungeons and world bosses in the Completions tab. Like the option to show only the bosses of raids, they are in the Settings tab.
- Merged the Watchlist into the Prices tab and the Delivery Box into the Orders tab.
- The table in the Squad Notes tab now uses the whole height of the window, and all saved accounts are listed without ticking a checkbox first.
- The controls of the Collections tab and the column names of its tables now stay visible while scrolling.
- Split the Collections tab into a "Weapons" section at the top and a "Minis" section below it.
- Fixed cut off column names and an empty column at the end of the table in the Characters tab, and the sections below disappearing when that table was scrolled out of view. It also stays sorted after a refresh now.
- Fixed the mouse wheel scrolling a different list than the one under the mouse.
- Fixed squad notes counting players again after every map change.
- Fixed popups for outdated orders and price alerts appearing more than once. A price alert is armed again when its threshold is changed.
- Fixed squad_notes.json being overwritten with an empty list if it could not be read.

## 1.3.0

- Added a price-difference column to the collections tables showing the spread between buy order and instant buy values.
- Improved the collection pricing view with clearer buy-order and instant-buy totals for each set.

## 1.2.0

- Added Wizard Vault
- Added Weekly Stike Clears
- Added Daily Raids

## 1.1.0

- Merged Orders & Material Orders Tab
- Added Squad Notes Feature

## 1.0.0

- Restarted project as GW2HelperBox++
