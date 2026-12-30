"""List changelog entries that were added to a version after it was released."""

from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
CHANGELOGS = ["../GW2_SquadNotes/CHANGELOG.md", "CHANGELOG.md"]


def git(*arguments: str) -> str | None:
    result = subprocess.run(["git", *arguments], cwd=ROOT, capture_output=True, encoding="utf-8")
    return result.stdout if result.returncode == 0 else None


def entries_by_version(text: str) -> dict[str, list[str]]:
    versions: dict[str, list[str]] = {}
    current = None
    for line in text.splitlines():
        if match := re.fullmatch(r"## (\d+\.\d+\.\d+)\s*", line):
            current = versions.setdefault(match[1], [])
        elif current is not None and line.startswith("- "):
            current.append(line.strip())
    return versions


def main() -> int:
    tags = {tag for tag in (git("tag") or "").split() if re.fullmatch(r"\d+\.\d+\.\d+", tag)}
    header = (ROOT / "src" / "Version.h").read_text(encoding="utf-8")
    version = ".".join(re.search(rf"#define {part} (\d+)", header)[1] for part in ("MAJOR", "MINOR", "BUILD"))
    print(f"Version.h: {version}, {'already released' if version in tags else 'not released yet'}")

    is_wrong = version in tags
    for name in CHANGELOGS:
        if not (ROOT / name).exists():
            print(f"\n{name} is missing, not checked")
            continue
        now = entries_by_version((ROOT / name).read_text(encoding="utf-8"))
        if version not in now:
            print(f"\n{name}: there is no section {version}")
            is_wrong = True
        for tag in sorted(tags & now.keys(), key=lambda tag: [int(part) for part in tag.split(".")]):
            old_text = git("show", f"{tag}:{name}")
            # until 1.10.0, CHANGELOG.md was another file
            if old_text is None or [int(part) for part in tag.split(".")] <= [1, 10, 0]:
                continue
            released = entries_by_version(old_text).get(tag, [])
            added = [entry for entry in now[tag] if entry not in released]
            if added:
                is_wrong = True
                print(f"\n{name}: not in {tag} when it was released")
                print("\n".join(f"  {entry}" for entry in added))
    if not is_wrong:
        print("All entries are under the right version.")
    return 1 if is_wrong else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
