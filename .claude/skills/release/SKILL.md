---
name: release
description: Prepare a release of GW2 HelperBox - put the changelog entries under the right version, check Version.h and the readmes, and build the DLLs. Use when asked to release, to prepare or bump a version, or to check whether the changelogs are right.
---

# Prepare a release

Do not commit, tag, push, or upload anything unless the user asks for that step. If only the changelogs should be checked, do steps 1 to 3.

1. **Find the versions.** Run `git fetch --tags`. The last tag, like `1.10.0`, is the last release, and `src/Version.h` has the next version. If that version already has a tag, ask which one comes next: usually the middle number goes up.
2. **Look for entries under the wrong version:**

   ```
   python .claude/skills/release/check_changelogs.py
   ```

   It lists the entries of released versions that were not there at their release. Such an entry belongs to the next version, unless only its wording changed or the feature already was in the code of that tag (`git grep <text> <tag> -- src`).
3. **Compare the entries with the code.** Read `git log <tag>..HEAD` and `git diff <tag> -- src`.
   - Every change that players notice has an entry, and every entry has its change.
   - `../GW2_SquadNotes/CHANGELOG.md` only has the changes of the Squad Notes tab and refers to `CHANGELOG.md`, which has all others.
   - A bug that was never released needs no entry.
   - Move entries without changing their wording.
4. **Check `README.md` and `../GW2_SquadNotes/README.md`** for features that work differently now. Say if a picture in `docs/images` is outdated, new ones have to be made in the game.
5. **Build the DLL and the plugin** with the `build-addon` skill. The last build has to be newer than the last change of the code and of `Version.h`.
6. **Report:** the version, the changelog of each version, what you moved or added, the paths of the DLLs, and what is still open. Then offer the remaining steps: commit, the tag (only the number, like `2.0.0`), push, and the release on GitHub with the DLLs. Attach the plugin `../GW2_SquadNotes/bin/release/GW2HB_SquadNotes.dll` in a zip file, not as a DLL of its own: the updater of Nexus takes a DLL of the release and may take the wrong one.
