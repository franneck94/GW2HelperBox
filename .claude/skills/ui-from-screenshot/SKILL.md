---
name: ui-from-screenshot
description: Change the UI of GW2 HelperBox or one of its plugins after a screenshot with a short wish, like "make it nicer" or "add subsections". Use when the user pastes a picture of the addon and wants something changed.
---

# UI from a screenshot

1. Find the tab in the picture and its code: `src/*.cpp`, or the plugin repository for Squad Notes, Gear Check, Builds, Free Cam and Item Log.
2. Change only what the user named. Mention other problems that you see in one line.
3. If the wish can be read in two ways, ask one short question before changing code.
4. Build directly, without a mockup.

## House style: the Wingman tab

A plain list or plain text is not enough. See `src/WingmanTab.cpp` and `src/FightTimer.cpp`.

- `Theme::CollapsingHeader` for sections, only the most used one open.
- Tables with colored group rows: `WingmanTab::BeginGroupRow`.
- Big numbers as tiles: `WingmanTab::RenderTiles`.
- Boss and spec icons in front of names, the colors of wings, expansions and professions.
- `Theme` widgets instead of the ImGui ones.

## Placement

- A control sits next to what it belongs to. A choice that depends on another one goes directly behind it, not in a row of its own below.
- The window of the user is large, 1200 pixels or more.
- Two widgets with the same label in one window need `PushID`, else one of them cannot be clicked.

## Finish

Format, build with the `build-addon` skill, update `CHANGELOG.md`, and give two or three things to try in the game.
