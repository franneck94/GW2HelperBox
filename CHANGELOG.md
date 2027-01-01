# Changelog

Changes of GW2 HelperBox++, `GW2HB.dll`.

## How To Update

1. Close the game.
2. Replace `GW2HB.dll` in the folder XXX\GW2\addons with the new one.
3. Re-Start the game.

## 2.2.0

- Wingman: the border of a player card fits to its boss and no longer shows the rank.
- Wingman: with "GW2-Combat-Replayer-Portable.exe" in a folder of PATH, a button in the latest logs of your own account opens the log in it, with your arcdps log if you have it. "Connect to GW2 Combat Replayer" in the settings turns it off.
- Characters: see the fractal level of the account and which mounts it has unlocked.
- Tier List: choose Raids, Strikes, or Fractals of the Wingman Top 100 in a drop-down next to it. "Fractals" can be selected now.
- Wingman: your own account is selected when you open the tab after starting the game.
- Raid Timer
  - Personal bests show the Wingman record of the patch and how far you are from it.
  - "Show Your Pace During Raid, Strike, and Fractal Fights" in the settings: a small window counts down to your best and the record.
  - Kill history: a small graph per boss shows your last 30 kill times in the selected group.
  - Night summary: kills, wipes, new bests, fight time, downtime, and the longest break.
  - Strikes and Fractal fights are timed too.
  - Strikes and fractals have their own sections of personal bests, closed at first.
  - Events such as Escort and Spirit Woods are listed in their wing instead of under the strikes.
  - New look like the Wingman tab: tables with wing colors and boss icons.
  - Groups: add your own, such as "Static", to keep separate best times for each.
  - Personal bests show your overall best next to the best of the selected group.

## 2.1.0

- Plugins
  - Plugins only load if you tick them in the settings. After updating, tick the ones you use.
- Tier List
  - New lists for fractals (including challenge modes) and raid wings, with pictures from the wiki.
- Roulette
  - Presets: save your chosen specs under a name, such as "Power DPS" or "Quick DPS".
  - The "Spin" button is now "Spin for Me". "Respin" in the middle of a wheel spins only that wheel again.
  - New history of your last 30 rolls.
  - "No repeats": skips bosses and specs you rolled in the last 2 hours.
- Raid Timer
  - New setting: after a kill, see how far you were from your best time, as a popup and in the fight list.
  - "Copy Session Image": share a picture of tonight's kills, wipes, fight times, and Wingman logs.

## 2.0.0

- There is only one version now, `GW2HB.dll`: delete `GW2HelperBoxPublic.dll`, and move the files from `addons\GW2HelperBoxPublic` to `addons\GW2HB` to keep your settings.
- Plugins: DLLs next to `GW2HB.dll` add more tabs.
- Settings: turn plugins off or on, and add others from a drop-down of the DLLs in the addons folder.
- Popups: an X in the top right corner closes them.
- New tab Raid Timer: times your raid and strike fights and keeps your best times per boss and wing. Needs the RealTime API addon.

## 1.11.0

- Wingman: click "Ranks and Kills" to hide or show the ranks, kills, and groups of a player.
- Wingman: player cards no longer pick a boss of wing 4 for the most kills.
- New icon in the quick access bar: a knife with a wing.
- New tab Tier List: drag specs, bosses, or the Wingman Top 100 players into the tiers S to D (shift-click repeats the last tier), search them by name, and copy the list as text or as an image, with a header title of your own. Tiers with several rows fill them evenly, and the image is only as wide as needed.
- Settings: choose how long popups stay, and whether they are hidden while in combat.
- Wingman: after a raid or strike kill, a popup shows your log as soon as Wingman has it. It can be turned off in the settings.
- Wingman: a log that is the best of all specs is purple in the latest logs.
- Wingman: click a player card to see it large.
- Wingman: choose a spec to see your best and fastest logs with it in the boss tables.
- Wingman: switch the boss tables between your best DPS and your best boon DPS.
- Wingman: players in the Top 100 have their place next to their name in the player list, on the player cards, and in the squad picture.
- Wingman: copy one picture of your squad, with the boss and the rank of each player.
- Wingman: the exported Top 100 cards are half as large as files.
- Wingman: the export of the Top 100 cards saves the DPS and the boon DPS players in one go, also for strikes and fractals.
- Wingman: the file names of the exported cards end with the boss on the card.
- Wingman: the export also saves "cards.json" with the data of each card.
- Wingman: in the latest logs, quickness and alacrity players are compared by their boon DPS with the top boon logs, and their logs are marked with "bDPS".

## 1.10.0

- The public version is now a DLL of its own, "GW2HelperBox Public", with its own settings folder and keybind. Enter your API key again.
- Without the tabs Prices, Orders, Calculators, and Squad Notes, and it no longer saves who was in your squad.
- Wingman: new 2:3 player cards with boss pictures and rank-colored borders. You can choose the boss on your own cards.
- Wingman: export the cards of the top 100 players to play a quartet card game.
- Wingman: the Top 10 are saved between game starts, and the latest logs are limited to 50 and can be collapsed by day.
- Settings: choose the start tab.
- Roulette: new button layout, and a double-click on the result card copies the image.
- Completions: bounties and the account overview moved to the top, and a click on a boss picture opens its wiki page.

## 1.9.0

- Completions: overview of the weekly clears of all accounts per raid wing, the time until the resets, and a button to copy the open bosses.
- Roulette: the spec icons show which specs can give quickness and alacrity, and the roles of a player are limited to what their specs can play.
- Roulette: a spin for one player also rolls the role (heal, boon DPS, or DPS), if "Boons" is turned on.
- Roulette: the squad is only shown while you are in a party or squad.
- Roulette: added Alacrity Heal for Amalgam, Bladesworn, Mirage, and Vindicator, and Quickness Heal for Conduit.
- Wingman: the latest logs of a player, with the DPS in percent of the top log of the same spec and of all specs.
- Wingman: the player card is less crowded, the kills per wing and the ranks are now slim lines at the bottom, and the boss artwork is larger.

## 1.8.0

- Wingman: raids, strikes, and fractals have their own colors, banners, ranks, and Top 10, and each has its own player card to swipe through.
- Wingman: fractal bosses are grouped by fractal.
- Roulette: the squad roll also gives out the roles (heal, boon DPS, DPS) with quickness and alacrity in each subgroup, and you can set the role of each player.
- Fashion: save outfits, share them as a card with pictures, prices, and dyes, and rarity borders on the skin icons.
- Completions: progress rings for the Wizard's Vault, strikes, raids, bounties, dungeons, and world bosses.
- Buttons, tabs, and boss cards fade softly, and a line slides to the active tab.
- Collections: removed the line about how many collections you can afford.

## 1.7.0

- Completions: strikes, raids, and bounties as cards with boss artwork, raid bounties of the next 7 days, and buttons to share the bounties as text or image.
- Roulette: copy the result as text or image, roll NM or CM, filter strikes by expansion, choose the specs of each player, and see the result as a card.
- Wingman: list of players to pick from, kill proofs from KillProof.me, and bosses grouped by wing and expansion.
- Fashion: the preview shows only the chosen armor piece from the front and back, the whole set is optional.
- Gear Doctor: only reports missing runes, sigils, and infusions, and keeps the last results.
- Settings: hide the tabs you do not need.
- Fixed wrong kills and specs in the Wingman tab, and tabs jumping back up when scrolling.

## 1.6.0

- New tabs: Roulette (random boss and spec), Wingman (player statistics and Raider Card), and Fashion (all skins and outfits).
- Characters: Gear Doctor to check your equipment.
- Collections: missing dyes, and which collections you can afford.
- More themes.
- Some features need the API key permissions "wallet", "unlocks", and "builds" or "inventories".
- Fixed clears after the weekly reset.

## 1.5.0

- Collections: more weapons and armor with prices.
- New design with themes and font settings.

## 1.4.0

- Collections: missing minis. Characters: infinite gathering tools.
- Fixed scrolling.

## 1.3.0

- Added a price-difference column to the collections tables showing the spread between buy order and instant buy values.
- Improved the collection pricing view with clearer buy-order and instant-buy totals for each set.

## 1.2.0

- Added Wizard Vault
- Added Weekly Stike Clears
- Added Daily Raids

## 1.0.0

- Restarted project as GW2HelperBox++
