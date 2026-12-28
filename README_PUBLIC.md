# GW2 HelperBox++ User Guide (Public Version)

GW2 HelperBox++ is an addon for Guild Wars 2. It shows your weekly clears, collections, characters, and raid statistics in a window in the game. This guide is for the public version, `GW2HelperBoxPublic.dll`.

| Tab | What it is for |
| --- | --- |
| [Collections](#collections) | What is missing, and what it costs |
| [Completions](#completions) | Weekly and daily clears of all your accounts |
| [Characters](#characters) | Your characters and their gear |
| [Roulette](#roulette) | A random boss, spec, and role |
| [Wingman](#wingman) | Kills, logs, and player cards |
| [Fashion](#fashion) | Outfits from all skins |
| [Settings](#settings) | API keys, design, and tabs |

## Installation

You need [Nexus](https://raidcore.gg/Nexus), the addon loader for Guild Wars 2.

1. Close the game.
2. Put `GW2HelperBoxPublic.dll` into the `addons` folder of your Guild Wars 2 installation, for example `C:\Program Files\Guild Wars 2\addons`.
3. Start the game and load **GW2HB** in the addon list of Nexus.
4. Install the **RealTime API** (RTAPI) addon as well. You find it in the addon library of Nexus.

GW2 HelperBox++ gets your account name and the players in your party or squad from the RealTime API. Without it, Roulette cannot roll for your squad, and Wingman does not list your squad members.

Only use one version at a time. If `GW2HB.dll` is in the same folder, remove it.

To update, close the game and replace the DLL. Your settings stay.

## Open the window

- Click the GW2 HelperBox++ icon in the Nexus quick access bar at the top of the screen.
- Or set a key for `KB_TOGGLE_GW2HB` in the keybinds of Nexus. There is none at the start.
- `Esc` closes the window.

## Add your API key

Most of the tabs that show your own account need an API key.

1. Create a key on [account.arena.net/applications](https://account.arena.net/applications) with the permissions from the table.
2. Open the **Settings** tab, paste the key into the row **Main**, and click **Save**.
3. To add more accounts, enter a name and a key in the last row and click **Add**. You can choose these accounts in Completions and Characters.

| Permission | Needed for |
| --- | --- |
| account | Everything, it is always included |
| progression | Completions, and the open bosses in Roulette |
| unlocks | Collections, and "Roll Only Unlocked" in Fashion |
| characters | Characters |
| builds, inventories | Gear Doctor and infinite gathering tools in Characters |

If a permission is missing, only the features that need it do not work. The addon only reads your data, an API key cannot change anything in your account.

Roulette, Wingman, and Fashion also work without a key.

## The tabs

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
- **Start Tab:** the tab that the window opens with.
- **Tabs:** hide the groups that you do not need.
- **Collections:** show silver and copper in prices, and more collections.
- **Completions:** show or hide dungeons, world bosses, and raid events that are not bosses.

## Your data

- Everything is saved on your computer in `addons\GW2HB`. Your API keys are in `settings.json` there **as plain text**, so do not share this file.
- API keys are only sent to the official Guild Wars 2 API.
- The names of players that you look up are sent to GW2 Wingman and KillProof.me. Pictures come from the Guild Wars 2 Wiki and the servers of ArenaNet.
- The addon does not save who was in your squad, and it does not download or start other programs.

## Troubleshooting

- **The window does not open:** check that GW2HB is loaded in Nexus.
- **A tab is missing:** turn on its group in **Settings > Tabs**.
- **"The API key needs the ... permission":** create a new key with this permission and save it. A key cannot be changed later.
- **The squad is empty:** install the RealTime API addon in Nexus, see [Installation](#installation). Players who joined before GW2HB was loaded only appear after they rejoin.
- **Wingman does not know a player:** check the four digits and the capital letters. Players without uploaded logs are not there.

## Good to know

GW2 HelperBox++ is a fan project and not made or supported by ArenaNet. You use it at your own risk. Found a bug? Please [open an issue](https://github.com/franneck94/GW2HelperBox/issues).
