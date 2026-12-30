---
name: update-game-data
description: Update the generated headers with skins and collections of Guild Wars 2 by running the scraper scripts, and check the result. Use when asked to update the game data, or after a game update that added skins or collections.
---

# Update the game data

The scripts read the official API and the wiki, and overwrite headers in `src`. They need Python with `requests`, `numpy`, and `Pillow`.

| Script in `scripts/` | Writes | Run it when |
|---|---|---|
| `scrape_bl_collections.py` | `CollectionSkinIDs.h` | there are new collections |
| `scrape_skin_items.py` | `SkinItemData.h` | there are new skins |
| `scrape_skin_pictures.py` | `SkinPictureData.h` | there are new skins |

1. **Check that `git status` is clean** for these headers, so that a bad result can be undone. If not, ask first.
2. **Run only the scripts that are needed,** in the background and one after the other. The wiki limits requests, so do not run them at the same time. `scrape_skin_pictures.py` only looks at new pictures. Never delete its header, without it the script needs about two hours.
3. **Check each header** before you go on:
   - `git diff --stat` and some of the changed lines. The files are too large to read as a whole.
   - Most updates only add entries. If many are gone, or the file is much smaller, a request probably failed: do not keep it, find the cause.
   - The names are correct English, without broken characters or HTML.
4. **Compile** with the `build-addon` skill.
5. **Changelog:** add an entry if players notice it, like new collections.
6. **Report** how many entries were added and removed per header, and which scripts failed or were skipped.

The names of items and the offers of vendors are in `../GW2_TraderBox`, with their scripts. The pictures of bosses are not part of this, see the `add-boss-card` skill.
