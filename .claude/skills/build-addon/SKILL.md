---
name: build-addon
description: Compile or build GW2 HelperBox, the DLL and its plugins. Use after changing C++ or CMake files, when asked to build or compile, and when a build fails with MSB3073, a locked DLL, or a missing compile_commands.json.
---

# Build

Run these from the root of the repository. A full build takes some minutes, so run it in the background.

## Only check that it compiles

Compiles the code, but changes no DLL and copies nothing to the game. This also works while the game runs.

```
cmake --build build --config Release --target first_party_libs -- -m -v:minimal -nologo
```

`src/entry.cpp` and the plugins are not part of it. After changing them, do the full build.

## Full build

```
cmake --build build --config Release --target GW2HB -- -m -v:minimal -nologo
```

This writes `bin/release/GW2HB.dll`, runs `../build_gw2hb_plugins.bat`, which writes each plugin to the `bin/release` of its repository, and copies them to `D:/GW2/addons` and, if it exists, to `D:/GW2_2/addons`.

If `build` does not exist yet: `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`.

## If it fails

- **MSB3073 or "Error copying file":** the game holds the DLL. Compiling and linking worked, and the DLL in `bin` is new. Check with `Get-Process Gw2-64 -ErrorAction SilentlyContinue`. Never stop the game. Say that the DLL is built but not installed, and that the same command copies it once the game is closed.
- **The copy of a plugin fails:** the build stops before `GW2HB.dll` is linked, check its time. Then run the check above, and `cmake --build build --config Release --target GW2HB -- -v:minimal -nologo -p:BuildProjectReferences=false`.
- **LNK2019 for a new file:** it is missing in `FIRST_PARTY_SOURCES` in `CMakeLists.txt`.
- **"No boss is called ...":** only a warning, a picture in `resources/boss_cards` has no known name.

Report which DLLs were built and whether they were copied. Compiling does not show that a feature works in the game, so say what should be tried there.

## clangd

`build/clangd` only has the `compile_commands.json` for clangd. Never build in it, it would write to the same `bin` folders. Create it again after adding files or changing `CMakeLists.txt`:

```
powershell -NoProfile -ExecutionPolicy Bypass -File common/scripts/create_clangd_database.ps1
```
