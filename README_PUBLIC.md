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
3. Start the game and load **GW2HelperBox Public** in the addon list of Nexus.
4. Install the **RealTime API** (RTAPI) addon as well. You find it in the addon library of Nexus.

GW2 HelperBox++ gets your account name and the players in your party or squad from the RealTime API. Without it, Roulette cannot roll for your squad, and Wingman does not list your squad members.

Only use one version at a time. If `GW2HB.dll` is in the same folder, remove it.

To update, close the game and replace the DLL. Your settings stay.

## Open the window

- Click the GW2 HelperBox++ icon in the Nexus quick access bar at the top of the screen.
- Or set a key for `KB_TOGGLE_GW2HB_PUBLIC` in the keybinds of Nexus. There is none at the start.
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

The numbers in the pictures belong to the list below each picture. The names of the players and characters in them are made up.

### Collections

Shows the Black Lion weapon collections, minis, and dyes that you have not finished, and what the missing parts cost.

![Collections tab with an opened weapon collection](docs/images/collections.png)

1. Choose how the list is sorted.
2. The price of all open collections together.
3. Hide this collection.
4. The missing parts and their prices.

- **Buy Order** is the price if you wait for a seller, **Instant Buy** the price if you buy right now.
- Sort by price, by the number of missing items, or by the difference between both prices.
- **Skip** hides a collection that you do not want.
- **Check for newly finished** loads your unlocks again.
- Turn on **Show Weapon Collection and Armor** in the settings for more collections from the trading post.

### Completions

Shows what you have done this week and today.

![Completions tab with raid bounties, all accounts, and the clears of the week](docs/images/completions.png)

1. Today's raid bounties. A green check mark means done.
2. The weekly clears of all your accounts.
3. The progress of the selected account.
4. Copy the bosses that you still need.
5. The bosses by expansion or raid wing.

- **Raid bounties:** the ones of today and the next days. You can copy them as text or as an image.
- **All accounts:** the weekly clears of all your accounts in one table. Click an account to select it.
- **Selected account:** Wizard's Vault, strikes, raids, dungeons, and world bosses, with the time until the resets.
- **Copy Open Bosses** copies the raid and strike bosses that you still need.
- Click the picture of a boss to open its wiki page.

### Characters

![Characters tab with the character table, Gear Doctor, and crafting](docs/images/characters.png)

1. The totals of the account.
2. All characters. Click a column to sort.
3. Look for missing runes, sigils, and infusions.
4. The crafting disciplines of each character.

- All characters of an account with level, playtime, age, and deaths. Click a column to sort.
- The crafting disciplines, and which character has an infinite gathering tool.
- **Gear Doctor:** click **Check Gear** to find missing runes, sigils, and infusions.

### Roulette

Rolls a random boss and spec if you cannot decide what to play.

1. Choose the bosses: raids, strikes by expansion, normal mode (NM) or challenge mode (CM), or only bosses that are still open this week.
2. Click the spec icons to add or remove specs. A right-click changes all specs of the profession.
3. Click **Spin**.

![Roulette tab with the boss wheel and the spec wheel](docs/images/roulette.png)

1. Which bosses are on the wheel.
2. Which specs are on the wheel.
3. Roll for yourself.
4. Roll for the whole squad.

After a roll for the squad, the result is below the wheels:

![Result card and squad table after a roll for the squad](docs/images/roulette_squad.png)

1. Share the result as an image or as text.
2. The result card.
3. What each player can play, and the role they want.
4. Roll again for one player.
5. Add a player by hand.

Good to know:

- With **Boons** turned on, a role is rolled too: heal, boon DPS, or DPS.
- In a party or squad, you can roll for everybody. Each subgroup gets quickness and alacrity.
- You can add players by hand, choose the specs and the role of each player, and reroll a single player.
- **Copy Image** and **Copy Text** share the result. A double-click on the result card copies the image, too.

### Wingman

Shows public statistics from [GW2 Wingman](https://gw2wingman.nevermindcreations.de). It only knows players whose logs were uploaded there.

![Wingman tab with the player list, ranks, and boss table](docs/images/wingman.png)

1. Enter an account name.
2. The players in your squad.
3. The best players of the current patch.
4. Load the data again, or open the profile on the Wingman website.
5. The ranks of the player.
6. Choose the content.
7. Switch between the current patch and all time.

- **Choose a player:** enter an account name like `Name.1234`, or click yourself, somebody in your squad, or one of the Top 10. Capital letters matter.
- **Bosses:** kills, kill proofs from KillProof.me, best DPS, rank, and fastest kill, for the current patch or all time.
- **Latest Logs:** the latest 50 logs of the chosen content, with your DPS in percent of the top log. Click a boss to open the log, and a day to close or open it. **Fails** also shows the failed tries.

  ![Latest Logs with one closed day](docs/images/wingman_logs.png)

  1. Open the list of the latest logs.
  2. Also show failed tries.
  3. Click a day to close or open it.
  4. Your DPS in percent of the top log with the same spec, and with any spec.

- **Player Cards:** one card each for raids, strikes, and fractals. Drag them or use the arrows, and click **Copy Picture** to share one.
- **Boss:** choose the picture on your own cards in this list below them. "Most Kills" uses the boss that you killed most.

  ![Player card for raids with the Boss list and the Copy Picture button](docs/images/wingman_cards.png)

- **Export Top 100:** saves the cards of the 100 best players as pictures, for a card game with 25 quartets. This takes some minutes.
- **Refresh** loads the player and the Top 10 again.

### Fashion

Put together an outfit from all skins.

![Fashion tab with a rolled outfit, the skin list, and the preview](docs/images/fashion.png)

1. Make a random outfit.
2. Copy the outfit for the chat.
3. Save the outfit, or show it as an image.
4. Keep this slot in the next roll.
5. All skins for the selected slot. Darker ones are not unlocked.
6. The preview of the selected skin.

- **Roll** makes a random outfit for the chosen class. Slots with **Keep** stay as they are.
- Click a slot to choose a skin yourself, with a preview and the price on the trading post.
- **Copy Chat Link** copies the outfit. Paste it into the chat, send it, then right-click the link and choose Inspect.
- Save outfits under a name, and share them as an image with **Outfit Card**.

### Settings

![Settings tab](docs/images/settings.png)

1. Your API keys.
2. Theme and font size.
3. The tab that the window opens with.
4. Hide the groups of tabs that you do not need.

- API keys, theme, and font size.
- **Start Tab:** the tab that the window opens with.
- **Tabs:** hide the groups that you do not need.
- **Collections:** show silver and copper in prices, and more collections.
- **Completions:** show or hide dungeons, world bosses, and raid events that are not bosses.

## Your data

- Everything is saved on your computer in `addons\GW2HelperBoxPublic`. Your API keys are in `settings.json` there **as plain text**, so do not share this file.
- API keys are only sent to the official Guild Wars 2 API.
- The names of players that you look up are sent to GW2 Wingman and KillProof.me. Pictures come from the Guild Wars 2 Wiki and the servers of ArenaNet.
- The addon does not save who was in your squad, and it does not download or start other programs.

## Troubleshooting

- **The window does not open:** check that GW2HelperBox Public is loaded in Nexus.
- **A tab is missing:** turn on its group in **Settings > Tabs**.
- **"The API key needs the ... permission":** create a new key with this permission and save it. A key cannot be changed later.
- **The squad is empty:** install the RealTime API addon in Nexus, see [Installation](#installation). Players who joined before the addon was loaded only appear after they rejoin.
- **Wingman does not know a player:** check the four digits and the capital letters. Players without uploaded logs are not there.

## Good to know

GW2 HelperBox++ is a fan project and not made or supported by ArenaNet. You use it at your own risk. Found a bug? Please [open an issue](https://github.com/franneck94/GW2HelperBox/issues).
