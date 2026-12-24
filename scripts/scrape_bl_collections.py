#!/usr/bin/env python3
"""Scrape weapon and armor skin collections and emit a C++ header.

Pipeline
--------
1. Gather weapon collection achievements and skin IDs from the official GW2 API.
2. Read every weapon collection from the Black Lion Collections wiki page,
    follow each collection's weapon-skin links, and extract the skin ID from the
    skin page's ``gamelink`` element.
3. Take missing skin names from the API and look for missing items among everything
    on the trading post, as some wiki pages do not match the usual format.
4. Gather all other weapon and armor collections whose skins are all on the trading post
    from the official GW2 API.
5. Write the collection names and ``(skin_id, skin_name)`` pairs to
    ``src/CollectionSkinIDs.h``.

Run this on a network that can reach ``wiki.guildwars2.com`` and
``api.guildwars2.com`` (a corporate proxy may block them).

Examples
--------
    py scripts/scrape_bl_collections.py
    py scripts/scrape_bl_collections.py --insecure   # skip TLS verification
"""

from __future__ import annotations

import argparse
from html.parser import HTMLParser
from pathlib import Path
import time
from urllib.parse import urljoin

import requests

BLACK_LION_CATEGORY = "Black Lion Collections"
WIKI_COLLECTIONS_URL = "https://wiki.guildwars2.com/wiki/Black_Lion_Collections"
GW2_API = "https://api.guildwars2.com/v2"

USER_AGENT = (
    "GW2TP-collection-scraper/1.0 (https://github.com/franneck94/Gw2TP)"
)


def make_session(insecure: bool) -> requests.Session:
    session = requests.Session()
    session.headers.update({"User-Agent": USER_AGENT})
    if insecure:
        session.verify = False
        requests.packages.urllib3.disable_warnings()  # type: ignore[attr-defined]
    return session


def get_json(session: requests.Session, url: str, params: dict) -> dict:
    for attempt in range(4):
        try:
            response = session.get(url, params=params, timeout=30)
            response.raise_for_status()
            return response.json()
        except requests.RequestException:
            if attempt == 3:
                raise
            time.sleep(1.5 * (attempt + 1))
    return {}


def get_by_ids(session: requests.Session, endpoint: str, ids: list[int]) -> list[dict]:
    entries: list[dict] = []
    for start in range(0, len(ids), 200):
        chunk = ",".join(str(entry_id) for entry_id in ids[start : start + 200])
        entries += get_json(session, f"{GW2_API}/{endpoint}", {"ids": chunk})
    return entries


def bit_ids(achievement: dict, bit_type: str) -> list[int]:
    return [
        bit["id"]
        for bit in achievement.get("bits", [])
        if bit.get("type") == bit_type and "id" in bit
    ]


def fetch_item_sets(session: requests.Session) -> list[dict]:
    """Return all achievements that are collections."""
    print("API: listing achievement ids")
    ids = get_json(session, f"{GW2_API}/achievements", {})
    print(f"API: {len(ids)} achievements; fetching details")
    return [
        achievement
        for achievement in get_by_ids(session, "achievements", ids)
        if achievement.get("type") == "ItemSet"
    ]


def find_named_collections(item_sets: list[dict]) -> dict[str, list[int]]:
    """Return the skin IDs of everything that is called a weapon collection."""
    collections: dict[str, list[int]] = {}
    for achievement in item_sets:
        skin_ids = bit_ids(achievement, "Skin")
        if skin_ids and "Weapon Collection" in achievement.get("name", ""):
            collections[achievement["name"].strip()] = skin_ids
    print(f"API: found {len(collections)} weapon collections")
    return collections


def fetch_tradeable_skins(session: requests.Session) -> dict[int, list[tuple[int, str]]]:
    """Return the ID and name of the items on the trading post that unlock each skin."""
    ids = get_json(session, f"{GW2_API}/commerce/prices", {})
    print(f"API: looking for skins in {len(ids)} tradeable items")
    skin_items: dict[int, list[tuple[int, str]]] = {}
    equipment: list[tuple[int, tuple[int, str]]] = []
    for item in get_by_ids(session, "items", ids):
        for skin_id in item.get("details", {}).get("skins", []):
            skin_items.setdefault(skin_id, []).append((item["id"], item["name"]))
        if item["type"] in ("Weapon", "Armor") and "default_skin" in item:
            equipment.append((item["default_skin"], (item["id"], item["name"])))

    # items that only unlock the skin come before equipment that has it
    for skin_id, item in equipment:
        skin_items.setdefault(skin_id, []).append(item)
    return skin_items


def fetch_other_collections(
    session: requests.Session,
    item_sets: list[dict],
    tradeable_skins: dict[int, list[tuple[int, str]]],
    skin_names: dict[int, str],
) -> tuple[dict[str, list[int]], dict[str, list[int]], dict[str, str]]:
    """Return the weapon and armor collections outside of the Black Lion category that can be bought completely.

    The last result names the other items a collection asks for, such as trophies.
    """
    categories: dict[int, str] = {}
    for category in get_json(session, f"{GW2_API}/achievements/categories", {"ids": "all"}):
        for achievement in category["achievements"]:
            achievement_id = achievement["id"] if isinstance(achievement, dict) else achievement
            categories[achievement_id] = category["name"]

    candidates = [
        achievement
        for achievement in item_sets
        if categories.get(achievement["id"], BLACK_LION_CATEGORY) != BLACK_LION_CATEGORY
        # one or two trophies are fine, but not a list of crafted parts
        and len(bit_ids(achievement, "Skin")) > 5 * len(bit_ids(achievement, "Item"))
        and all(skin_id in tradeable_skins for skin_id in bit_ids(achievement, "Skin"))
    ]
    skin_ids = {skin_id for achievement in candidates for skin_id in bit_ids(achievement, "Skin")}
    skins = {skin["id"]: skin for skin in get_by_ids(session, "skins", sorted(skin_ids))}

    collections: dict[str, dict[str, list[int]]] = {"Weapon": {}, "Armor": {}}
    extra_items: dict[str, str] = {}
    for achievement in candidates:
        collection_skins = bit_ids(achievement, "Skin")
        types = {skins[skin_id]["type"] for skin_id in collection_skins}
        if types != {"Weapon"} and types != {"Armor"}:
            continue
        name = achievement["name"].strip()
        collections[types.pop()][name] = collection_skins
        skin_names.update({skin_id: skins[skin_id]["name"] for skin_id in collection_skins})
        if item_ids := bit_ids(achievement, "Item"):
            extra_items[name] = ", ".join(item["name"] for item in get_by_ids(session, "items", item_ids))
    weapons, armor = collections["Weapon"], collections["Armor"]
    print(f"API: found {len(weapons)} other weapon and {len(armor)} armor collections on the trading post")
    return weapons, armor, extra_items


class CollectionLinkParser(HTMLParser):
    """Extract weapon collection links from the Black Lion Collections page."""

    def __init__(self) -> None:
        super().__init__()
        self.collections: dict[str, str] = {}
        self._collection_href = ""
        self._collection_title = ""
        self._in_collection_heading = False

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        attributes = dict(attrs)
        element_id = attributes.get("id") or ""
        if tag == "th" and "Weapon_Collection" in element_id:
            self._in_collection_heading = True
        elif tag == "a" and self._in_collection_heading:
            href = attributes.get("href")
            title = attributes.get("title")
            if href and title and title.endswith("Weapon Collection"):
                self._collection_href = href
                self._collection_title = title

    def handle_endtag(self, tag: str) -> None:
        if tag == "th" and self._in_collection_heading:
            if self._collection_href and self._collection_title:
                self.collections[self._collection_title] = self._collection_href
            self._in_collection_heading = False
            self._collection_href = ""
            self._collection_title = ""


class SkinLinkParser(HTMLParser):
    """Extract weapon links matching a collection's base name."""

    def __init__(self, collection_base_name: str) -> None:
        super().__init__()
        self.collection_base_name = collection_base_name
        self.skins: dict[str, str] = {}

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag != "a":
            return
        attributes = dict(attrs)
        href = attributes.get("href") or ""
        title = attributes.get("title") or ""
        if (
            href.startswith("/wiki/")
            and title.startswith(f"{self.collection_base_name} ")
        ):
            self.skins[title] = href


class SkinIdParser(HTMLParser):
    """Extract skin and item IDs from a skin page."""

    def __init__(self) -> None:
        super().__init__()
        self.skin_id: int | None = None
        self.item_id: int | None = None

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag != "span":
            return
        attributes = dict(attrs)
        if attributes.get("class") != "gamelink":
            return
        raw_id = attributes.get("data-id")
        if not raw_id or not raw_id.isdigit():
            return
        if attributes.get("data-type") == "skin":
            self.skin_id = int(raw_id)
        elif attributes.get("data-type") == "item":
            self.item_id = int(raw_id)


class AcquisitionSkinLinkParser(HTMLParser):
    """Extract the consumable skin link from an item's Acquisition section."""

    def __init__(self, item_name: str) -> None:
        super().__init__()
        self.skin_href = ""
        self.skin_name = f"{item_name} Skin"

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag != "a":
            return
        attributes = dict(attrs)
        if attributes.get("title") == self.skin_name:
            self.skin_href = attributes.get("href") or ""


def fetch_wiki_collections(
    session: requests.Session,
) -> tuple[dict[str, list[int]], dict[int, str], dict[int, int]]:
    """Fetch weapon collections and skin IDs directly from the wiki pages."""
    print(f"Wiki: reading {WIKI_COLLECTIONS_URL}")
    page = session.get(WIKI_COLLECTIONS_URL, timeout=30)
    page.raise_for_status()
    collection_parser = CollectionLinkParser()
    collection_parser.feed(page.text)
    print(f"Wiki: found {len(collection_parser.collections)} weapon collections")

    collections: dict[str, list[int]] = {}
    skin_names: dict[int, str] = {}
    skin_to_item: dict[int, int] = {}
    for collection_name, collection_href in collection_parser.collections.items():
        collection_url = urljoin(WIKI_COLLECTIONS_URL, collection_href)
        collection_page = session.get(collection_url, timeout=30)
        collection_page.raise_for_status()
        collection_base_name = collection_name.removesuffix(" Weapon Collection")
        skin_parser = SkinLinkParser(collection_base_name)
        skin_parser.feed(collection_page.text)

        skin_ids: list[int] = []
        for item_name, item_href in skin_parser.skins.items():
            item_page = session.get(urljoin(WIKI_COLLECTIONS_URL, item_href), timeout=30)
            item_page.raise_for_status()
            acquisition_parser = AcquisitionSkinLinkParser(item_name)
            acquisition_parser.feed(item_page.text)
            if not acquisition_parser.skin_href:
                continue

            skin_page = session.get(
                urljoin(WIKI_COLLECTIONS_URL, acquisition_parser.skin_href),
                timeout=30,
            )
            skin_page.raise_for_status()
            id_parser = SkinIdParser()
            id_parser.feed(skin_page.text)
            if id_parser.skin_id is not None:
                skin_ids.append(id_parser.skin_id)
                skin_names[id_parser.skin_id] = item_name
                if id_parser.item_id is not None:
                    skin_to_item[id_parser.skin_id] = id_parser.item_id
        if skin_ids:
            collections[collection_name] = skin_ids
        print(f"  {collection_name}: {len(skin_ids)} skins")

    return collections, skin_names, skin_to_item


def add_missing_data(
    session: requests.Session,
    collections: dict[str, list[int]],
    skin_names: dict[int, str],
    skin_to_item: dict[int, int],
    tradeable_skins: dict[int, list[tuple[int, str]]],
) -> None:
    """Fill in skin names and tradeable items that the wiki pages did not give."""
    skin_ids = {skin_id for ids in collections.values() for skin_id in ids}
    for skin in get_by_ids(session, "skins", sorted(skin_ids - skin_names.keys())):
        skin_names[skin["id"]] = skin["name"]

    unmapped = skin_ids - skin_to_item.keys()
    for skin_id in unmapped & tradeable_skins.keys():
        skin_to_item[skin_id] = tradeable_skins[skin_id][0][0]
    print(f"API: {len(unmapped - skin_to_item.keys())} skins are not tradeable")


def write_header(
    output: Path,
    matched: dict[str, list[int]],
    skin_names: dict[int, str],
    skin_to_item: dict[int, int],
    other: dict[str, list[int]],
    armor: dict[str, list[int]],
    other_skin_items: dict[int, list[tuple[int, str]]],
    other_extra_items: dict[str, str],
) -> None:
    def escape(value: str) -> str:
        return value.replace("\\", "\\\\").replace('"', '\\"')

    lines = [
        "// Auto-generated by scripts/scrape_bl_collections.py — do not edit by hand.",
        f"// Black Lion Chest skin collections: {len(matched)}",
        f"// Other weapon collections on the trading post: {len(other)}",
        f"// Armor collections on the trading post: {len(armor)}",
        "",
        "#pragma once",
        "",
        "#include <map>",
        "#include <string>",
        "#include <utility>",
        "#include <vector>",
        "",
        "namespace CollectionSkins",
        "{",
        "    using Collections = std::map<std::string, std::vector<std::pair<int, std::string>>>;",
    ]

    def add_collections(variable: str, collections: dict[str, list[int]]) -> None:
        lines.extend(["", f"    inline const Collections {variable} = {{"])
        for name in sorted(collections):
            entries = ", ".join(
                f'{{{skin_id}, "{escape(skin_names.get(skin_id, "Skin "+str(skin_id)))}"}}'
                for skin_id in collections[name]
            )
            lines.append(f'        {{"{escape(name)}", {{{entries}}}}},')
        lines.append("    };")

    add_collections("COLLECTIONS", matched)
    add_collections("OTHER_COLLECTIONS", other)
    add_collections("ARMOR_COLLECTIONS", armor)
    lines += [
        "",
        "    inline const std::map<int, int> SKIN_TO_ITEM = {",
    ]
    for skin_id in sorted(skin_to_item):
        lines.append(f"        {{{skin_id}, {skin_to_item[skin_id]}}},")
    lines.append("    };")
    lines += [
        "",
        "    /* All items that unlock a skin of the other weapon and the armor collections, often several items have the same one.",
        "       Sorted by skin ID. A plain array, because a map of this size is too much startup code for the compiler. */",
        "    struct SkinItem",
        "    {",
        "        int skin_id;",
        "        int item_id;",
        "        const char *name;",
        "    };",
        "    inline constexpr SkinItem OTHER_SKIN_ITEMS[] = {",
    ]
    for skin_id in sorted(other_skin_items):
        for item_id, name in other_skin_items[skin_id]:
            lines.append(f'        {{{skin_id}, {item_id}, "{escape(name)}"}},')
    lines.append("    };")
    lines += [
        "",
        "    /* What the other weapon and the armor collections need besides the skins. */",
        "    inline const std::map<std::string, std::string> OTHER_EXTRA_ITEMS = {",
    ]
    for name in sorted(other_extra_items):
        lines.append(f'        {{"{escape(name)}", "{escape(other_extra_items[name])}"}},')
    lines.append("    };")
    lines += ["}", ""]
    output.write_text("\n".join(lines), encoding="utf-8")
    print(
        f"Wrote {output} ({len(matched)} collections, {len(skin_names)} skins, {len(skin_to_item)} items)"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--insecure",
        action="store_true",
        help="Disable TLS certificate verification (corporate proxies).",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path(__file__).resolve().parent.parent
        / "src"
        / "CollectionSkinIDs.h",
        help="Header file to write.",
    )
    args = parser.parse_args()

    session = make_session(args.insecure)

    item_sets = fetch_item_sets(session)
    api_collections = find_named_collections(item_sets)
    wiki_collections, skin_names, skin_to_item = fetch_wiki_collections(session)
    for collection_name, skin_ids in wiki_collections.items():
        api_collections.setdefault(collection_name, skin_ids)
    tradeable_skins = fetch_tradeable_skins(session)
    add_missing_data(session, api_collections, skin_names, skin_to_item, tradeable_skins)

    other, armor, extra_items = fetch_other_collections(session, item_sets, tradeable_skins, skin_names)
    other_skin_items = {skin_id: tradeable_skins[skin_id] for ids in [*other.values(), *armor.values()] for skin_id in ids}

    write_header(args.output, api_collections, skin_names, skin_to_item, other, armor, other_skin_items, extra_items)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
