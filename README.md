# GW2 HelperBox++ User Guide

GW2 HelperBox++ is an addon for Guild Wars 2. It shows your weekly clears, collections, characters, and raid statistics in a window in the game.

Downloads are on the [releases page](https://github.com/franneck94/GW2HelperBox/releases), the changes are in the [changelog](CHANGELOG.md). For prices, orders, and calculators, there is another addon: [GW2 TraderBox](https://github.com/franneck94/GW2_TraderBox).

| Tab | What it is for |
| --- | --- |
| [Collections](#collections) | What is missing, and what it costs |
| [Completions](#completions) | Weekly and daily clears of all your accounts |
| [Characters](#characters) | Your characters and their gear |
| [Roulette](#roulette) | A random boss, spec, and role |
| [Tier List](#tier-list) | Specs and bosses ranked in tiers |
| [Raid Timer](#raid-timer) | Fight times and personal bests |
| [Wingman](#wingman) | Kills, logs, and player cards |
| [Fashion](#fashion) | Outfits from all skins |
| [Settings](#settings) | API keys, design, popups, and tabs |

## Installation

You need [Nexus](https://raidcore.gg/Nexus), the addon loader for Guild Wars 2.

1. Close the game.
2. Put `GW2HB.dll` into the `addons` folder of your Guild Wars 2 installation, for example `C:\Program Files\Guild Wars 2\addons`.
3. Start the game and load **GW2HB** in the addon list of Nexus.
4. Install the **RealTime API** (RTAPI) addon as well. You find it in the addon library of Nexus.

GW2 HelperBox++ gets your account name and the players in your party or squad from the RealTime API. Without it, Roulette cannot roll for your squad, and Wingman does not list your squad members.

To update, close the game and replace the DLL. Your settings stay.

If you used `GW2HelperBoxPublic.dll`: delete it, and move the files from `addons\GW2HelperBoxPublic` to `addons\GW2HB` to keep your settings. A keybind has to be set again.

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
| progression | Completions, the open bosses in Roulette, and the fractal level in Characters |
| unlocks | Collections, "Roll Only Unlocked" in Fashion, and mounts in Characters |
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
- **Fractal Level** and **Mounts** show the level of the account and which mounts it has unlocked.
- The crafting disciplines, and which character has an infinite gathering tool.
- **Gear Doctor:** click **Check Gear** to find missing runes, sigils, and infusions.

### Roulette

Rolls a random boss and spec if you cannot decide what to play.

1. Choose the bosses: raids, strikes by expansion, normal mode (NM) or challenge mode (CM), or only bosses that are still open this week.
2. Click the spec icons to add or remove specs. A right-click changes all specs of the profession.
3. Click **Spin for Me**. **Respin** in the middle of a wheel rolls only that wheel again.

![Roulette tab with the boss wheel and the spec wheel](docs/images/roulette.png)

1. Which bosses are on the wheel.
2. Which specs are on the wheel.
3. Roll for yourself.
4. Roll for the whole squad.

After a roll for the squad, the squad table is next to or below the wheels, and the result card is at the bottom:

![Result card and squad table after a roll for the squad](docs/images/roulette_squad.png)

1. Share the result as an image or as text.
2. The result card.
3. What each player can play, and the role they want.
4. Roll again for one player.
5. Add a player by hand.

Good to know:

- Other players start without the base classes. Change it under **Can play**.
- With **Boons** turned on, a role is rolled too: heal, boon DPS, or DPS.
- In a party or squad of up to 10 players, you can roll for everybody. Each subgroup gets quickness and alacrity.
- **Presets:** choose your specs, type a name such as "Quick DPS" below the icons, and click **Save**. Pick the preset in the drop-down to choose these specs again.
- **No repeats** leaves out the bosses and specs of the last 2 hours, unless nothing else is left.
- **History of rolls** below the card lists your last 30 rolls.
- You can add players by hand, choose the specs and the role of each player, and reroll a single player.
- **Copy Image** and **Copy Text** share the result. A double-click on the result card copies the image, too.

### Tier List

Rank the specs, bosses, fractals, raid wings, or the best players of Wingman in the tiers S to D.

- Choose **Classes and Specs**, **Bosses**, **Fractals** (with their challenge modes), **Wings**, or **Wingman Top 100** (the players of Raids, Strikes, or Fractals, chosen in the drop-down next to it).
- Drag an icon into a tier, or onto another icon to place it in front of that one. Right-click to remove it.
- Type in **Search a name** to find one among those that are not ranked yet.
- Shift-click an icon to put it into the tier that you used last.
- Type in the field below the buttons to set your own header title. Leave it empty for the default one.
- **Compare** shows the list that a friend copied with **Copy Text** below yours. Hover an icon to see your tier for it.
- **Copy Image** and **Copy Text** share the list, **Reset** empties it. Both lists are saved.

### Raid Timer

Times your fights in raids, strikes, and fractals. It needs the **RealTime API** addon.

**Fights**

- The timer starts and stops with your combat. A detected death of the boss counts as a kill.
- If a kill or the boss was not detected, choose the boss and click **Mark as Kill**.
- **Night summary** counts kills, wipes and new bests, and shows fight time, downtime, and the longest break since your first fight.
- **Copy Session Image** shares the kills, wipes and fight times since you started the game, with your spec and DPS from Wingman for uploaded logs.

**Personal bests**

- **Raid bests** has each wing with its bosses and events. **Strike bests** (by expansion) and **Fractal bests** are closed at first.
- Best times are saved per boss, and per wing if you kill all its bosses in one visit. Events are not needed for a wing time. Right-click a best to remove it.
- **Overall** is your fastest time of all groups, the column next to it has the best of the selected group.
- **Record** is the fastest Wingman kill of the current patch, with the gap to your overall best. The timer does not know whether you fought in CM.
- **History** draws the last 30 kill times of the selected group, a falling line means faster kills. Hover it for the times, right-click to remove it.

**Groups**

- Type a name such as "Static" and click **Add Group** to keep separate best times.
- A kill counts for the group that is selected during the fight. For a wing time, keep the same group for all its bosses.

**Settings**

- **Show the Difference to Your Best Time After a Kill:** a popup, and the difference in the fight list.
- **Show Your Pace During Raid, Strike, and Fractal Fights:** a small window with the time left to your best and the record.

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

- **Choose a player:** your own account is selected at first. Enter an account name like `Name.1234`, or click yourself, somebody in your squad, or one of the Top 10. Capital letters matter. A number like `#42` is their place in the Top 100, which is also on their player cards.
- **Bosses:** kills, kill proofs from KillProof.me, best DPS, rank, and fastest kill, for the current patch or all time.
- **Boss tables:** switch between **DPS** and **Boon DPS** to see your best logs with quickness or alacrity. There is no rank column for boon DPS. Choose a spec in the list next to it to see your best and fastest logs with this spec.
- **Latest Logs:** the latest 50 logs of the chosen content, with your DPS in percent of the top log. With quickness or alacrity, your boon DPS (DPS times boon uptime) is compared with the top boon logs. These logs are marked with **bDPS**. Click a boss to open the log, and a day to close or open it. **Fails** also shows the failed tries. If `GW2-Combat-Replayer-Portable.exe` is in a folder of your `PATH`, the **>** button in your own latest logs watches the log in [GW2 Combat Replayer](https://github.com/franneck94/GW2_CombatReplayer). It opens your arcdps log of the fight from `Documents\Guild Wars 2\addons\arcdps\arcdps.cbtlogs`, or else the one on Wingman. Restart the game after changing `PATH`. "Connect to GW2 Combat Replayer" in the settings turns the button off. A golden percentage is the best of your spec, a purple one the best of all specs.
- **Log popup:** after a fight in a raid or strike, a popup at the top left shows your log as soon as Wingman has it. This needs the RealTime API addon, and your logs have to be uploaded to Wingman. It checks for about 6 minutes, and you can turn it off in the settings.

  ![Latest Logs with one closed day](docs/images/wingman_logs.png)

  1. Open the list of the latest logs.
  2. Also show failed tries.
  3. Click a day to close or open it.
  4. Your DPS in percent of the top log with the same spec, and with any spec.

- **Squad picture:** in a squad, open **Squad** in the player list and click **Copy Squad Picture**. It has the boss and the rank of each player, for raids, strikes, or fractals as chosen for the Top 10.
- **Player Cards:** one card each for raids, strikes, and fractals. Drag them or use the arrows, and click **Copy Picture** to share one. Click the card in the middle to see it large, and click again to close it.
- **Boss:** choose the picture on your own cards in this list below them. "Most Kills" uses the boss that you killed most.

  ![Player card for raids with the Boss list and the Copy Picture button](docs/images/wingman_cards.png)

- **Export Top 100:** saves the cards of the 100 best DPS and the 100 best boon DPS players as pictures, for a card game with 25 quartets. This takes some minutes. The cards do not show bosses of wing 4. Each of the two groups has its own folder. The file "cards.json" next to the two folders has the data of all cards.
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
- **Popup Duration** and **Hide Notifications While In Combat** for the log popup.
- **Start Tab:** the tab that the window opens with.
- **Tabs:** hide the groups that you do not need.
- **Plugins:** tick the plugins that you want, none are on by default. You can also add others.
- **Collections:** show silver and copper in prices, and more collections.
- **Completions:** show or hide dungeons, world bosses, and raid events that are not bosses.

## Your data

- Everything is saved on your computer in `addons\GW2HB`. Your API keys are in `settings.json` there **as plain text**, so do not share this file.
- API keys are only sent to the official Guild Wars 2 API.
- The names of players that you look up are sent to GW2 Wingman and KillProof.me. Pictures come from the Guild Wars 2 Wiki and the servers of ArenaNet.
- The addon does not save who was in your squad, and it does not download or start other programs. Plugins can do more, their guides say what they save.

## Troubleshooting

- **The window does not open:** check that GW2HB is loaded in Nexus.
- **A tab is missing:** turn on its group in **Settings > Tabs**.
- **"The API key needs the ... permission":** create a new key with this permission and save it. A key cannot be changed later.
- **The squad is empty:** install the RealTime API addon in Nexus, see [Installation](#installation). Players who joined before the addon was loaded only appear after they rejoin.
- **Wingman does not know a player:** check the four digits and the capital letters. Players without uploaded logs are not there.

## Good to know

GW2 HelperBox++ is a fan project and not made or supported by ArenaNet. You use it at your own risk. Found a bug? Please [open an issue](https://github.com/franneck94/GW2HelperBox/issues).

## Building

The code that is shared with GW2 TraderBox is in the submodule [common](https://github.com/franneck94/GW2_AddonCommon). Get all of them with `git submodule update --init`.

## Contributing

Contributions are welcome! Please feel free to submit a Pull Request.

## License

This project is licensed under the MIT License - see the LICENSE file for details.

## Acknowledgments

- ArenaNet for Guild Wars 2 and its API
- The Guild Wars 2 community for inspiration
