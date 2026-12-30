---
name: add-boss-card
description: Add or replace the prepared picture of a boss for the Wingman player cards in resources/boss_cards. Use when a new boss card picture was added or should be used, or when the build warns "No boss is called ...".
---

# Add a boss card

`resources/boss_cards/README.md` has the format of the pictures and the names of all bosses.

1. **Look at the picture.** It should be portrait, 2:3, at least 1200 x 1800, with a frame and without texts. Say so if it is not, but do not change the picture yourself.
2. **Find the boss** in the list of the README. For a strike the name is the one of the strike, not of the boss: Minister Li is "Kaineng Overlook". If you are not sure who it is, ask.
3. **Set the name:** a file that is called exactly like the boss needs nothing else. For any other name, add a line `"<file name without extension>|<boss name>"` to `CARD_FILE_NAMES` in `cmake/CardPictures.cmake`, in alphabetical order. One file can have several lines, for more than one boss.
4. **One picture per boss:** if the boss already has one, ask which of them should stay. Do not delete the old one without asking.
5. **Compile** with the `build-addon` skill. There must be no warning "No boss is called ..." for this file, and the number in "Boss card pictures: ..." goes up by one for a new file.
6. **Changelog:** add the entry to `CHANGELOG.md`, the Squad Notes changelog refers to it.

## The boss is not in the list

Then the addon does not know it yet, and a picture is not enough. It also needs its artwork in `ART_FILES` in `src/BossPictures.cpp`, and `python scripts/cut_out_bosses.py` has to run again, which needs `rembg[cpu]` and takes a while. Ask before you start with this.
