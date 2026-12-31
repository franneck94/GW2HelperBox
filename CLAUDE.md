# GW2 HelperBox

An addon for Guild Wars 2: C++23, Dear ImGui 1.80, loaded by Nexus. Windows and Visual Studio 2022 only, the only automated test is the target `fight_tracker_tests` (`tests/`).

@.github/copilot-instructions.md

## Addon and plugins

- There is one version, `bin/release/GW2HB.dll`, with the entry `src/entry.cpp`. All of it is public.
- Squad Notes is a plugin: `GW2HB_SquadNotes.dll` with its sources in the repository `../GW2_SquadNotes`, loaded by `src/PluginHost.cpp` from the folder of `GW2HB.dll`. Files named `GW2HB_*.dll` are loaded, others only if the user added them in the settings. The interface is `src/PluginApi.h`, raise `PLUGIN_API_VERSION` whenever it changes. A plugin has its own globals and its own copy of `Theme` and ImGui.
- Each plugin builds on its own into its own `bin/release`. `../build_gw2hb_plugins.bat`, outside of the repositories, builds all of them, the target `GW2HB` runs it if it is there. Add a new plugin to it, not to `CMakeLists.txt`.
- The tab Builds is the plugin in `../GW2_BuildLibrary`. Its test is the target `build_code_tests` in its own `build` folder.
- Gear Check, Free Cam, and Item Log are plugins in `../GW2_GearCheck`, `../GW2_FreeCam`, and `../GW2_EctoLog`, they need `GW2_RE`.
- `GW2_RE` is a private submodule of `../GW2_SquadNotes`. Never mention it, or anything that needs it, in `CHANGELOG.md` or the readmes of this repository.

## Changelogs and readmes

- A change that users notice goes into `CHANGELOG.md`. `../GW2_SquadNotes/CHANGELOG.md` only lists changes of the Squad Notes tab and refers to `CHANGELOG.md` for everything else.
- `README.md` is the only user guide. Update it if the usage changes, and keep squad notes out of it: they are in `../GW2_SquadNotes/README.md`.
- New entries go under the version in `src/Version.h`. If a git tag with that version exists, it is already released: ask for the next version instead of adding to it.
- One line per change, for players and not for developers: `- Wingman: click a player card to see it large.`

## Other repositories

- Prices, orders, and calculators are in `../GW2_TraderBox`, an addon of its own.
- `common` is the submodule `GW2_AddonCommon` with the code that both addons use: Theme, Popup, Icons, Wiki, ItemPrices, Professions, KeyboardCapture, Shared, and `httpclient`. A change there also changes GW2_TraderBox: build both, and commit and push it in `common` before the addon.

## Code

- Build with the `build-addon` skill. The game locks the DLLs while it runs, never stop it.
- Format only the files that you changed: `clang-format -i src/File.cpp`. Not `GW2_RE`, it has its own style.
- `Globals.cpp` is only for the addon, a plugin defines `Globals::ADDON_NAME` itself.
- A new `.cpp` file has to be added to `FIRST_PARTY_SOURCES` in `CMakeLists.txt`.
- Do not edit or read these generated headers as a whole, they are large: `src/SkinItemData.h`, `src/SkinPictureData.h`, `src/CollectionSkinIDs.h`, `resources/*_data.h`. Scripts in `scripts/` write them.
- `src/Render.cpp` has more than 5000 lines. Search in it, and put new features into their own files.
- Nothing may block the render thread. Requests go through `HTTPClient`, slow work into its own thread that ends before the DLL is unloaded.

## No reverse engineering or memory reading

- This repository, `common` included, never reads the memory of the game, hooks its functions or uses anything else that was reverse engineered. Only the official interfaces: the GW2 API, Nexus, RealTime API, MumbleLink, arcdps logs, and public websites.
- If a feature would need it, say so before writing code, with what it needs and why. Only after the user agrees, build it as a plugin with its own repository, never in this one.

## How to work

- Requests are short. If one can be read in two ways, ask one short question before changing code.
- Reply in English and short.
- After a change, give two or three things to try in the game and what should happen.
- If the game runs and the DLL was not copied, say so in one line.
- New UI looks like the Wingman tab, see the `ui-from-screenshot` skill. Build it directly, without a mockup.
- Commit only when asked: `common` first, then each repository that changed. Tags and releases are made by the user.
- Ask before sending the name of an account to a website, also for a test.

## Plugin repositories

- They are `../GW2_SquadNotes`, `../GW2_BuildLibrary`, `../GW2_GearCheck`, `../GW2_FreeCam` and `../GW2_EctoLog`. Read the `CLAUDE.md` of one before changing it, if it has one.
- Each has its own `build` folder and git repository, the target is `GW2HB_<name>`.
