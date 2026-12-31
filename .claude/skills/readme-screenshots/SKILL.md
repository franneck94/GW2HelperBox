---
name: readme-screenshots
description: Add or renew the screenshots of GW2 HelperBox in README.md, captured from the running game or pasted by the user. Use when asked for screenshots, pictures in the readme, or when a tab changed so much that its picture is wrong.
---

# README screenshots

## Get the picture

1. Say which tab, which state and which sections have to be open. The game must run with the current DLL.
2. Ask the user to open it, keep the game visible without other windows on top of it, and to say "now".
3. `powershell -NoProfile -ExecutionPolicy Bypass -File .claude/skills/readme-screenshots/capture.ps1 <scratchpad>/shot.png`
4. Read the picture. If it is black or shows something else, delete it and ask the user to paste a screenshot instead.

Never capture without the "now" of the user: the picture can show private things.

## Edit it

- Crop to the addon window, no chat, no other addons.
- Replace the names of accounts, characters and guilds with made-up ones, the README promises that. Check every name before saving.
- Draw numbered markers like in the existing pictures, and add the numbered list below the picture.
- Save to `docs/images/<tab>.png`. Squad Notes pictures belong to `../GW2_SquadNotes`.
- Use Python with PIL. Read the result before you say that it is done.
