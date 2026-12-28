# GW2 HelperBox++ User Guide (Private Version)

GW2 HelperBox++ is an addon for Guild Wars 2. This guide is for the private version, `GW2HB.dll`. It has everything from the [public version](README_PUBLIC.md), and also trading post prices, orders, calculators, and squad notes.

| Tab | What it is for | Only private |
| --- | --- | --- |
| [Prices](#prices) | Prices and profits, watchlist, scripts | Yes |
| [Orders](#orders) | Your orders, delivery box, and trade history | Yes |
| [Calculators](#calculators) | Profit, gems, currencies, and salvaging | Yes |
| [Collections](#collections) | What is missing, and what it costs | |
| [Completions](#completions) | Weekly and daily clears of all your accounts | |
| [Characters](#characters) | Your characters and their gear | |
| [Squad Notes](#squad-notes) | Notes about players, shared with friends | Yes |
| [Roulette](#roulette) | A random boss, spec, and role | |
| [Wingman](#wingman) | Kills, logs, and player cards | |
| [Fashion](#fashion) | Outfits from all skins | |
| [Settings](#settings) | API keys, design, popups, and tabs | |

## Installation

You need [Nexus](https://raidcore.gg/Nexus), the addon loader for Guild Wars 2.

1. Close the game.
2. Put `GW2HB.dll` into the `addons` folder of your Guild Wars 2 installation, for example `C:\Program Files\Guild Wars 2\addons`.
3. Start the game and load **GW2HB** in the addon list of Nexus.

When you open the Prices tab for the first time, the addon downloads three programs from GitHub to `addons\GW2HB`: the price server (`GW2TP_Python.exe`), the forge script (`GW2_Forge.exe`), and the auto clicker (`GW2_AutoClicker.exe`). The price server starts on its own, the other two only when you click their buttons.

Only use one version at a time. If `GW2HelperBoxPublic.dll` is in the same folder, remove it.

**Optional:** install the **RealTime API** addon in Nexus. With it, the addon knows your account name and who is in your party or squad.

To update, close the game and replace the DLL. Your settings stay.

If a new version cannot replace these programs, check in the Task Manager if one of them is still running and stop it.

## Open the window

- Click the GW2 HelperBox++ icon in the Nexus quick access bar at the top of the screen.
- Or set a key for `KB_TOGGLE_GW2HB` in the keybinds of Nexus. There is none at the start.
- `Esc` closes the window.

## Add your API key

Most of the tabs that show your own account need an API key.

1. Create a key on [account.arena.net/applications](https://account.arena.net/applications) with the permissions from the table.
2. Open the **Settings** tab, paste the key into the row **Main**, and click **Save**.
3. To add more accounts, enter a name and a key in the last row and click **Add**. You can choose these accounts in Orders, Completions, and Characters.

| Permission | Needed for |
| --- | --- |
| account | Everything, it is always included |
| tradingpost | Orders, delivery box, trade history, and order popups |
| wallet | Currency Converter in Calculators |
| progression | Completions, and the open bosses in Roulette |
| unlocks | Collections, and "Roll Only Unlocked" in Fashion |
| characters | Characters |
| builds, inventories | Gear Doctor and infinite gathering tools in Characters |

If a permission is missing, only the features that need it do not work. The addon only reads your data, an API key cannot change anything in your account.

Prices, Squad Notes, Roulette, Wingman, and Fashion also work without a key.

## The tabs

### Prices

- Tables with the prices and profits of gear, crafting, runes, sigils, relics, and Mystic Forge recipes. Choose a group in the list at the top.
- Click the star of a table to add it to **Favourites**.
- **Refresh Data** loads all prices again.
- **Watchlist:** add any item by its item ID, with a name of your choice. With **Price alerts** you get a popup when the price reaches your limit. Each alert comes once until you change its limit, and 0 turns it off.
- **Start Forge Script** and **Start Auto Clicker** start these programs with the number that you enter. `Ctrl+C` while the window is open stops a running script.

> **Be careful with the scripts.** ArenaNet has rules against programs that play or click for you, and breaking them can cost you your account. Read the [policy on third-party programs](https://help.guildwars2.com/hc/en-us/articles/360013625034-Policy-Third-Party-Programs) first. You do not need the scripts for anything else in the addon.

### Orders

- Choose one of your accounts at the top.
- **Delivery box:** what you can pick up.
- **Buy and sell orders:** those that were outbid or undercut come first. The summary shows how much gold is in your orders.
- **Tracked Material Totals:** how many materials you ordered, also in stacks.
- **Trade History and Profit:** what you spent and earned in up to 90 days, and the profit of your flips after the fees of 15%.
- Popups tell you when an order was filled or is outdated. You can turn them off in the settings.

### Calculators

- **Profit Calculator:** the profit from a buy and a sell price after the fees.
- **Gem <-> Gold Exchange:** both directions, with the current rate.
- **Krait materials:** what you need for the krait weapons.
- **Currency Converter:** what the currencies in your wallet are worth in gold.
- **Salvage or Sell:** search an item to see if you should salvage or sell it. It uses the ecto rate from the settings.

### Collections

Shows the Black Lion weapon collections, minis, and dyes that you have not finished, and what the missing parts cost.

- **Buy Order** is the price if you wait for a seller, **Instant Buy** the price if you buy right now.
- Sort by price, by the number of missing items, or by the difference between both prices.
- **Skip** hides a collection that you do not want.
- **Check for newly finished** loads your unlocks again.
- Turn on **Show Weapon Collection and Armor** in the settings for more collections from the trading post.

### Completions

Shows what you have done this week and today.

- **Raid bounties:** the ones of today and the next days. You can copy them as text or as an image.
- **All accounts:** the weekly clears of all your accounts in one table. Click an account to select it.
- **Selected account:** Wizard's Vault, strikes, raids, dungeons, and world bosses, with the time until the resets.
- **Copy Open Bosses** copies the raid and strike bosses that you still need.
- Click the picture of a boss to open its wiki page.

### Characters

- All characters of an account with level, playtime, age, and deaths. Click a column to sort.
- The crafting disciplines, and which character has an infinite gathering tool.
- **Gear Doctor:** click **Check Gear** to find missing runes, sigils, and infusions.

### Squad Notes

Write notes about the players that you meet. This needs the RealTime API addon to see who is in your squad.

- The upper table shows your squad right now. Write a note next to a player, it is saved on its own.
- **All Accounts** has every player with an entry. You can search, sort, and filter by who blocked a player. **Latest Matches** has the noted players of the last 7 days.
- When a player with a note joins your squad, a popup shows the note.
- **Add Blocked Players** adds the players on your block list. It is missing in builds without the private `GW2_RE` module.

There are two ways to share notes with friends. The notes of your friends are shown under their names and never change your own.

- **With a file:** click **Show My File** and send the file to a friend, who adds it with **Merge**.
- **With a shared folder:** open **Sync with Friends** and choose a OneDrive, Google Drive, or Dropbox folder that all of you can open. Your notes and how often you saw each player are then shared there and stay in sync. **Stop Sharing** removes your file from the folder again.

### Roulette

Rolls a random boss and spec if you cannot decide what to play.

1. Choose the bosses: raids, strikes by expansion, normal mode (NM) or challenge mode (CM), or only bosses that are still open this week.
2. Click the spec icons to add or remove specs. A right-click changes all specs of the profession.
3. Click **Spin**.

- With **Boons** turned on, a role is rolled too: heal, boon DPS, or DPS.
- In a party or squad, you can roll for everybody. Each subgroup gets quickness and alacrity.
- You can add players by hand, choose the specs and the role of each player, and reroll a single player.
- **Copy Image** and **Copy Text** share the result. A double-click on the result card copies the image, too.

### Wingman

Shows public statistics from [GW2 Wingman](https://gw2wingman.nevermindcreations.de). It only knows players whose logs were uploaded there.

- **Choose a player:** enter an account name like `Name.1234`, or click yourself, somebody in your squad, or one of the Top 10. Capital letters matter.
- **Bosses:** kills, kill proofs from KillProof.me, best DPS, rank, and fastest kill, for the current patch or all time.
- **Latest Logs:** the latest 50 logs of the chosen content, with your DPS in percent of the top log. Click a boss to open the log, and a day to close or open it. **Fails** also shows the failed tries.
- **Player Cards:** one card each for raids, strikes, and fractals. Drag them or use the arrows, and click **Copy Picture** to share one.
- **Boss:** choose the picture on your own cards in this list below them. "Most Kills" uses the boss that you killed most.
- **Export Top 100:** saves the cards of the 100 best players as pictures, for a card game with 25 quartets. This takes some minutes.
- **Refresh** loads the player and the Top 10 again.

### Fashion

Put together an outfit from all skins.

- **Roll** makes a random outfit for the chosen class. Slots with **Keep** stay as they are.
- Click a slot to choose a skin yourself, with a preview and the price on the trading post.
- **Copy Chat Link** copies the outfit. Paste it into the chat, send it, then right-click the link and choose Inspect.
- Save outfits under a name, and share them as an image with **Outfit Card**.

### Settings

- API keys, theme, and font size.
- **Popup Duration** and **Hide Notifications While In Combat** for all popups.
- **Start Tab:** the tab that the window opens with.
- **Tabs:** hide the groups that you do not need.
- **Prices:** run the scripts without a window, the ecto rate for salvaging, and **Update Scripts** to download the programs again.
- **Orders:** which popups you get, also for your other accounts, and the account that the Orders tab shows first.
- **Collections:** show silver and copper in prices, and more collections.
- **Completions:** show or hide dungeons, world bosses, and raid events that are not bosses.

## Your data

- Everything is saved on your computer in `addons\GW2HB`. Your API keys are in `settings.json` there **as plain text**, so do not share this file.
- API keys are only sent to the official Guild Wars 2 API.
- The names of players that you look up are sent to GW2 Wingman and KillProof.me. Pictures come from the Guild Wars 2 Wiki and the servers of ArenaNet.
- `squad_notes.json` has your notes and `friend_notes.json` the ones that you merged. Make a copy of them before you delete the folder.

## Troubleshooting

- **The window does not open:** check that GW2HB is loaded in Nexus.
- **A tab is missing:** turn on its group in **Settings > Tabs**.
- **"The API key needs the ... permission":** create a new key with this permission and save it. A key cannot be changed later.
- **The squad is empty:** install the RealTime API addon. Players who joined before GW2HB was loaded only appear after they rejoin.
- **Wingman does not know a player:** check the four digits and the capital letters. Players without uploaded logs are not there.
- **"Waiting for the price server":** the first start takes longer because of the download. If nothing happens, check if your antivirus blocked `GW2TP_Python.exe`, then click **Update Scripts** in the settings.

## Good to know

GW2 HelperBox++ is a fan project and not made or supported by ArenaNet. You use it at your own risk. 
