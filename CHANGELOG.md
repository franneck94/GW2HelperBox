# Changelog

All notable changes to this project will be documented in this file.

## How To Update

0. Exit from the game and check if GW2 HelperBox++ is still active in Task Manager, if so -> stop it
1. Download the new DLL and place it in addon dir: XXX\GW2\addons\GW2HB
2. Delete all .exe files in addon dir: XXX\GW2\addons\GW2HB
3. Start the game and load the Addon. This will trigger the download of the updated. exe files
4. Restart the game

## 1.10.0

- Wingman: new 2:3 player cards with boss pictures and rank-colored borders. You can choose the boss on your own cards.
- Wingman: export the cards of the top 100 players to play a quartet card game.
- Wingman: the Top 10 are saved between game starts, and the latest logs are limited to 50 and can be collapsed by day.
- Orders: view any linked account (needs the "tradingpost" API permission), and the trade history period is remembered.
- Settings: choose the start tab, popup duration, default Orders account, and order popups for all linked accounts.
- Roulette: new button layout, and a double-click on the result card copies the image.
- Squad Notes: sort and filter the list of all accounts. The latest matches only show the last 7 days.
- Completions: bounties and the account overview moved to the top, and a click on a boss picture opens its wiki page.
- Public version: without the tabs Prices, Orders, Calculators, and Squad Notes, and it no longer saves who was in your squad.

## 1.9.0

- Orders: trade history of up to 90 days with what you spent, earned, and made with flips per item.
- Orders: popup when a buy or sell order is filled, and how much gold is in your orders.
- Completions: overview of the weekly clears of all accounts per raid wing, the time until the resets, and a button to copy the open bosses.
- Roulette: the spec icons show which specs can give quickness and alacrity, and the roles of a player are limited to what their specs can play.
- Roulette: a spin for one player also rolls the role (heal, boon DPS, or DPS), if "Boons" is turned on.
- Roulette: the squad is only shown while you are in a party or squad.
- Squad Notes: the popup when a player with a note is in your squad stays 10 seconds instead of 3.
- Squad Notes: a list of the latest matches with players that have a note, and the search also finds the text of the notes.
- Wingman: the latest logs of a player, with the DPS in percent of the top log of the same spec and of all specs.
- Wingman: the player card is less crowded, the kills per wing and the ranks are now slim lines at the bottom, and the boss artwork is larger.
- Roulette: added Alacrity Heal for Amalgam, Bladesworn, Mirage, and Vindicator, and Quickness Heal for Conduit.
- Fixed that only 50 buy and 50 sell orders were loaded, now it is up to 200 of each.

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
- Squad Notes: add the players on your block list.
- Settings: hide the tabs you do not need.
- Fixed wrong kills and specs in the Wingman tab, and tabs jumping back up when scrolling.

## 1.6.0

- New tabs: Roulette (random boss and spec), Wingman (player statistics and Raider Card), and Fashion (all skins and outfits).
- Calculators: Currency Converter and Salvage or Sell.
- Characters: Gear Doctor to check your equipment.
- Collections: missing dyes, and which collections you can afford.
- More themes and nicer popups.
- Some features need the API key permissions "wallet", "unlocks", and "builds" or "inventories".
- Fixed clears after the weekly reset, the empty Prices tab, and price alerts without a manual refresh.

## 1.5.0

- Collections: more weapons and armor with prices.
- New design with themes and font settings.

## 1.4.0

- Squad Notes: cloud sync, notes of friends, blocked players, and popups when players join.
- Collections: missing minis. Characters: infinite gathering tools.
- Moved the Watchlist and Delivery Box into the Prices and Orders tabs.
- Fixed lost squad notes, repeated popups, and scrolling.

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
