# Changelog

All notable changes to this project will be documented in this file.

## How To Update

0. Exit from the game and check if GW2 HelperBox++ is still active in Task Manager, if so -> stop it
1. Download the new DLL and place it in addon dir: XXX\GW2\addons\GW2HB
2. Delete all .exe files in addon dir: XXX\GW2\addons\GW2HB
3. Start the game and load the Addon. This will trigger the download of the updated. exe files
4. Restart the game

## Unreleased

- Added the "Copy Image" button to today's raid bounties in the Completions tab. It copies them as a picture with artwork of the bosses, for example for Discord.
- Split "Copy for Discord" in the Roulette tab into "Copy Text" and "Copy Image". The image shows the boss and the spec, or the specs of the whole squad by subgroup.
- Added the "Add Blocked Players" button to the Squad Notes tab, which adds the players on your block list in the game to your notes.
- Added NM and CM to the Roulette tab to roll the mode of the boss as well. Without them the mode is ignored as before.
- Split the strikes filter in the Roulette tab into IBS, EoD, SotO, and other strikes.
- Added settings to hide the tabs you do not need: trading, raiding, and account and skins.
- Added a list of players to pick from to the Wingman tab: your own account, your squad, and the top 10 of the raid leaderboard.
- The Raider Card in the Wingman tab is now always shown, and the copied picture has twice the resolution.
- Added the kill proofs from KillProof.me for each boss to the Wingman tab.
- Added to the Wingman tab how many of the last kills of a player had more than 35% less DPS than the top log of the same spec at the same boss, for all specs together and for each one. Boon supports are compared with boon supports, and kills as healer are not counted.
- Split the boss table in the Wingman tab into one table each for raids, strikes, and fractals, which can be collapsed. The raids are grouped by wing and the strikes by expansion, each in its own color and with the total kills.
- Moved the most played specs in the Wingman tab below the boss tables.
- All themes now color only the accents like the Gold theme, with the same neutral backgrounds. Black keeps its darker background.
- The Collections tab now only counts the gold in your wallet for the collections you can afford, not your other currencies.
- The Characters tab now only shows crafting disciplines with level 400 or higher.
- The Gear Doctor now only reports missing runes, sigils, and infusions. By default it hides the characters that are ready and shows all details.
- The Gear Doctor now keeps the results of the last check for each account, so they are still there after a restart.
- Fixed the most played specs in the Wingman tab not matching the Wingman website, as golem kills were missing.
- Fixed the kills and most played specs in the boss table of the Wingman tab always being those of all time, also for the current patch.
- Fixed the Wingman and Calculators tabs jumping back up when scrolling down.

## 1.6.0

- Added missing dyes with their colours and prices to the Collections tab.
- Added a Currency Converter to the Calculators tab that shows how to get the most gold from laurels, spirit shards, volatile magic and other currencies, grouped by expansion (needs an API key with the "wallet" permission to show your own amounts).
- Added Salvage or Sell to the Calculators tab for ectos and unidentified gear, with a search for any other item.
- Added a Roulette tab with wheels for a raid or strike boss and a spec (elite specs and base classes), with filters for finished bosses and unwanted specs. One player can spin for the whole squad and copy the result for Discord.
- Added a Wingman tab that shows the GW2 Wingman statistics of any account name: ranks, kills, most played specs, and the best DPS and fastest kill at every boss, for the current patch or all time.
- Added Raider Cards to the Wingman tab: a trading card of any player with rank, main spec, signature boss, and best DPS that can be copied as a picture for Discord.
- Added the Gear Doctor to the Characters tab. It checks the equipment templates of all level 80 characters for empty infusion slots, missing runes and sigils, broken rune sets, and a single piece with other stats (needs an API key with the "builds" or "inventories" permission).
- Added a Fashion tab with all skins of the game: search them by slot, look at pictures of weapons and of armor sets on every race, and put an outfit together. A roulette rolls random outfits from your unlocked skins and dyes (needs an API key with the "unlocks" permission) or from all of them. The outfit is copied as one chat link, so you can preview it in game. It also shows what the missing skins of an outfit cost on the trading post.
- Renamed the "Weapons" and "Other Weapons" sections of the Collections tab to "Black Lion Weapon Collection" and "Weapon Collection".
- Added what your currencies and your gold are worth to the Collections tab, and which open collections that is enough for (needs an API key with the "wallet" permission).
- Added coin icons, a green or red flash when a price changes, class icons and colours in the Characters tab, and the "My Class" theme that follows the class you are playing.
- Added six pastel themes: Rosa, Peach, Lemon, Mint, Sky, and Lavender.
- Added two bolder themes: Julia Rosa and Julia Purple.
- Redesigned the popups: they slide in, show an icon, and have a bar for the time left.
- Completions are now refreshed on their own when they are older than 5 minutes.
- Fixed the Completions tab showing the clears of last week after the reset, and strikes not being updated when none or all of them were done.
- Fixed the Prices tab staying empty when the price server had not started yet or was still being downloaded.
- Fixed price alerts only being checked after a manual refresh, now they are checked every minute, even while the window is closed.
- Fixed today's raid bounties not being marked as done for Dhuum, Cardinal Adina, and Cardinal Sabir.

## 1.5.0

- Updated build paths to support configurable primary and secondary Guild Wars 2 installations.
- Expanded the Collections tab with more weapon and armor pricing, the Sun Core collection, and optional Other Weapons and Armor sections.
- Improved collection behaviour for skipped/restored collections, locked entries, and mini-list scrolling.
- Redesigned the addon theme and refined tabs, tables, cards, colours, favourites, sticky headers, and Krait calculations.
- Added addon theme and font settings, including Nexus Style, and improved API key and settings organization.
- Fixed profit calculation colours and moved skill cast debugging from the addon to GW2 RotaHelper debug builds.

## 1.4.0

- Added missing minis, merge/share tools, blocked players, and join popups to Squad Notes and Collections.
- Added optional cloud sync for Squad Notes and support for multiple friends' names and notes.
- Added infinite gathering-tool characters, refresh controls, order price differences, and more Completions settings.
- Combined the Watchlist and Delivery Box into the main Prices and Orders tabs.
- Improved debug memory-reading tools, Nexus API support, sticky tab controls, and Collections and Characters layouts.
- Fixed character table layout, mouse-wheel scrolling, repeated squad counting/popups, price-alert resets, and saved-note file corruption.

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
