#!/usr/bin/env python3
"""Scrape what wallet currencies can be turned into and what salvaging yields, and emit a C++ header.

Pipeline
--------
1. Read all vendor offers for each wallet currency from the Guild Wars 2 wiki.
2. Keep current offers that cost one currency (and coins) and give something to sell: an item from
   the trading post, or a container whose average contents are known from the drop research of the wiki.
3. Add the Mystic Forge promotions, which turn spirit shards into materials.
4. Read the salvage research of the wiki.
5. Write everything to ``src/ConversionData.h``. Prices are not part of it, the addon loads them.

Run it again after game updates that change vendors.

Examples
--------
    py scripts/scrape_conversions.py
"""

from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path
import re
import time

import requests

WIKI_API = "https://wiki.guildwars2.com/api.php"
GW2_API = "https://api.guildwars2.com/v2"
THREADS = 5
WIKI_RESULT_LIMIT = 5500  # the wiki does not return more results for one query

IGNORED_CURRENCIES = {"Coin", "Gem"}
# Where a currency is earned, Living World seasons count to the expansion they need
CURRENCY_CATEGORIES = {
    "Base Game": [
        "Astral Acclaim", "Badge of Honor", "Bandit Crest", "Festival Token", "Fractal Relic", "Guild Commendation",
        "Karma", "Laurel", "Proof of Heroics", "PvP League Ticket", "Spirit Shard",
    ],
    "Heart of Thorns": [
        "Airship Part", "Ley Line Crystal", "Lump of Aurillium", "Magnetite Shard", "Provisioner Token", "Unbound Magic",
    ],
    "Path of Fire": [
        "Blue Prophet Shard", "Elegy Mosaic", "Racing Medallion", "Testimony of Desert Heroics", "Trade Contract",
        "Tyrian Defense Seal", "Volatile Magic",
    ],
    "End of Dragons": ["Imperial Favor", "Jade Sliver", "Research Note", "Testimony of Jade Heroics"],
    "Secrets of the Obscure": ["Ancient Coin", "Calcified Gasp", "Pinch of Stardust", "Static Charge"],
    "Janthir Wilds": ["Ursus Oblige"],
    "Visions of Eternity": ["Testimony of Castoran Heroics"],
    "Other": [],  # everything that is not listed yet
}
SOLD_ITEM_FILTERS = ["Is tradable::true", "Has item type::Container"]
PURCHASE_CAPS = {
    "Has daily purchase cap": "per day",
    "Has weekly purchase cap": "per week",
    "Has seasonal purchase cap": "per season",
    "Has character purchase cap": "per character",
    "Has total purchase cap": "in total",
}
# These sell one item per day from a selection that changes, their offers have no limit on the wiki
ROTATING_VENDORS = {
    "Fractal Reliquary", "Karmic Converter", "Ley-Energy Matter Converter", "Sigurlina Jonsdottir", "Wizard's Gobbler",
}
DROP_PAGES = ("Drop rate", "Drop Rate", "drop rate", "research")

# Average results from https://wiki.guildwars2.com/wiki/Mystic_Forge/Material_Promotion
PROMOTIONS = {
    6.91: [
        "Ancient Bone", "Vicious Claw", "Vicious Fang", "Armored Scale",
        "Elaborate Totem", "Powerful Venom Sac", "Vial of Powerful Blood",
    ],
    18.51: [
        "Large Bone", "Large Claw", "Large Fang", "Large Scale",
        "Intricate Totem", "Potent Venom Sac", "Vial of Potent Blood",
    ],
    18.92: ["Orichalcum Ore", "Ancient Wood Log", "Gossamer Scrap", "Hardened Leather Section"],
    86.34: ["Mithril Ore", "Elder Wood Log", "Silk Scrap", "Thick Leather Section"],
    1.0: [
        "Charged Lodestone", "Corrupted Lodestone", "Crystal Lodestone", "Destroyer Lodestone",
        "Glacial Lodestone", "Molten Lodestone", "Onyx Lodestone", "Pile of Putrid Essence",
    ],
}
SPIRIT_SHARDS_PER_ITEM = {"Philosopher's Stone": 1 / 10, "Mystic Crystal": 3 / 5}
COINS_PER_ITEM = {"Bottle of Elonian Wine": 2560}

# Kits of one group have the same results. The cost is the one per use of the first kit.
KIT_GROUPS = {
    "Copper-Fed / Basic": (3, ("copper-fed", "basic")),
    "Runecrafter's / Journeyman's": (30, ("runecrafter", "journeyman")),
    "Silver-Fed / Mystic / Master's": (60, ("silver-fed", "mystic", "master")),
}
MIN_SALVAGED = 100
UNIDENTIFIED_GEAR = [
    "Piece of Common Unidentified Gear", "Piece of Unidentified Gear", "Piece of Rare Unidentified Gear",
]
SALVAGE_PAGES = [
    "Glob of Ectoplasm/salvage research",
    "Hard Leather Strap/salvage research",
]


@dataclass
class Offer:
    currency: str
    name: str
    source: str
    cost: float
    coins: int
    items: list[tuple[int, float]]  # item ID and amount, negative for items it costs
    limit: str = ""
    requirement: str = ""


@dataclass
class Salvage:
    item_id: int
    kit: str
    items: list[tuple[int, float]] = field(default_factory=list)


session = requests.Session()
session.headers["User-Agent"] = "Mozilla/5.0"


def get_json(url: str, params: dict) -> dict | list:
    for attempt in range(4):
        try:
            response = session.post(url, data=params, timeout=60) if url == WIKI_API else session.get(url, params=params, timeout=60)
            response.raise_for_status()
            return response.json()
        except requests.RequestException:
            if attempt == 3:
                raise
            time.sleep(1.5 * (attempt + 1))
    return {}


def in_parallel(function, values) -> list:
    with ThreadPoolExecutor(THREADS) as executor:
        return list(executor.map(function, values))


def ask(query: str) -> dict[str, dict]:
    """Return the printouts of all results of a semantic wiki query."""
    results: dict[str, dict] = {}
    offset = 0
    while True:
        response = get_json(WIKI_API, {"action": "ask", "format": "json", "query": f"{query}|limit=500|offset={offset}"})
        page = response["query"]["results"]
        if page:
            results.update({name: result["printouts"] for name, result in page.items()})
        offset = response.get("query-continue-offset", 0)
        if not offset:
            return results
        if offset >= WIKI_RESULT_LIMIT:
            raise RuntimeError(f"Too many results, split this query: {query}")


def wikitext(page: str) -> str:
    response = get_json(WIKI_API, {"action": "parse", "format": "json", "prop": "wikitext", "redirects": 1, "page": page})
    return response["parse"]["wikitext"]["*"]


def existing_pages(titles: list[str]) -> list[str]:
    def check(chunk: list[str]) -> list[str]:
        pages = get_json(WIKI_API, {"action": "query", "format": "json", "titles": "|".join(chunk)})["query"]["pages"]
        return [page["title"] for page in pages.values() if "pageid" in page]

    chunks = [titles[start : start + 50] for start in range(0, len(titles), 50)]
    return [title for found in in_parallel(check, chunks) for title in found]


def fetch_items(ids: list[int]) -> list[dict]:
    chunks = [",".join(map(str, ids[start : start + 200])) for start in range(0, len(ids), 200)]
    return [item for items in in_parallel(lambda chunk: get_json(f"{GW2_API}/items", {"ids": chunk}), chunks) for item in items]


def read_item_names(path: Path) -> dict[str, int]:
    """Return the IDs of the tradeable items whose name belongs to one item only."""
    entries = re.findall(r'\{(\d+), "((?:[^"\\]|\\.)*)"\}', path.read_text(encoding="utf-8"))
    counts = Counter(name for _, name in entries)
    return {name.replace('\\"', '"'): int(item_id) for item_id, name in entries if counts[name] == 1}


def plain_text(text: str) -> str:
    text = re.sub(r"\[\[(?:[^\]|]*\|)?([^\]]*)\]\]", r"\1", text)
    return re.sub(r"\s+", " ", re.sub(r"<[^>]*>|'{2,}|\{\{[^}]*\}\}", "", text)).strip()


def fetch_vendor_offers(currency: str) -> list[tuple[Offer, list[int]]]:
    """Return the current offers for the currency without their items, and the IDs of what is sold."""
    query = f"[[Has item cost.Has item currency::{currency}]][[Has availability::Current]]"
    printouts = "|?Sells item|?Sells item.Has game id|?Has item quantity|?Has item cost|?Has vendor|?Has vendor section|?Has requirement"
    printouts += "".join(f"|?{cap}" for cap in PURCHASE_CAPS)
    parts = [f"{query}[[Sells item.{item_filter}]]" for item_filter in SOLD_ITEM_FILTERS]

    offers = []
    for subject, result in (entry for part in parts for entry in ask(part + printouts).items()):
        if "historical" in subject.lower() or not result["Sells item"] or not result["Has vendor"]:
            continue
        costs: dict[str, float] = {}
        for cost in result["Has item cost"]:
            if cost["Has item currency"]["item"] and cost["Has item value"]["item"]:
                costs[cost["Has item currency"]["item"][0]] = float(cost["Has item value"]["item"][0].replace(",", ""))
        if len(costs) != len(result["Has item cost"]) or not costs.get(currency) or set(costs) - {currency, "Coin"}:
            continue

        quantity = (result["Has item quantity"] or [1])[0]
        limits = [f"{result[cap][0]:g} {period}" for cap, period in PURCHASE_CAPS.items() if result[cap]]
        vendor = re.sub(r" \([^)]*\)$", "", result["Has vendor"][0]["fulltext"].partition("/")[0])
        if vendor in ROTATING_VENDORS:
            limits = ["1 per day, changing selection"]
        for period in ("Daily", "Weekly"):
            if not limits and period in (result["Has vendor section"] or [""])[0]:
                limits = [f"{period.lower()} limit"]
        offer = Offer(
            currency=currency,
            name=result["Sells item"][0]["fulltext"].partition("#")[0],
            source=vendor,
            cost=costs[currency] / quantity,
            coins=round(costs.get("Coin", 0) / quantity),
            items=[],
            limit=", ".join(limits),
            requirement=plain_text((result["Has requirement"] or [""])[0]),
        )
        offers.append((offer, result["Has game id"]))
    return offers


def fetch_container_contents(names: list[str], item_ids: dict[str, int]) -> dict[str, list[tuple[int, float]]]:
    """Return the average amount of each tradeable item in the containers that have drop research."""
    pages = existing_pages([f"{name}/{suffix}" for name in names for suffix in DROP_PAGES])
    pages = [page for page in pages if page.rpartition("/")[2] in DROP_PAGES]

    def fetch(page: str) -> tuple[str, list[tuple[int, float]]]:
        amounts: dict[int, float] = defaultdict(float)
        for drop in ask(f"[[-Has subobject::{page}]][[Has drop rate::+]]|?Has drop rate|?Has drop rate label").values():
            if drop["Has drop rate"] and drop["Has drop rate label"]:
                item_id = item_ids.get(drop["Has drop rate label"][0])
                if item_id is not None and drop["Has drop rate"][0] > 0:
                    amounts[item_id] += drop["Has drop rate"][0]
        return page.rpartition("/")[0], list(amounts.items())

    return {name: items for name, items in in_parallel(fetch, pages) if items}


def fetch_offers(item_ids: dict[str, int]) -> list[Offer]:
    currencies = [
        currency["name"]
        for currency in get_json(f"{GW2_API}/currencies", {"ids": "all", "lang": "en"})
        if currency["name"] and currency["name"] not in IGNORED_CURRENCIES
    ]
    found = [offer for offers in in_parallel(fetch_vendor_offers, dict.fromkeys(currencies)) for offer in offers]
    print(f"Wiki: {len(found)} offers for {len(set(currencies))} currencies")

    tradeable = set(get_json(f"{GW2_API}/commerce/prices", {}))
    # some items have a second, account bound version, then it is not clear which one the vendor sells
    sellable = {item_id for _, ids in found if ids and tradeable.issuperset(ids) for item_id in ids}
    bound = {
        item["id"]
        for item in fetch_items(sorted(sellable))
        if {"AccountBound", "SoulbindOnAcquire"}.intersection(item["flags"])
    }
    contents = fetch_container_contents(sorted({offer.name for offer, ids in found if not sellable.issuperset(ids)}), item_ids)
    print(f"Wiki: drop research for {len(contents)} containers")

    offers_per_vendor = Counter((offer.currency, offer.source) for offer, _ in found)
    best: dict[tuple, Offer] = {}
    for offer, ids in found:
        if ids and sellable.issuperset(ids) and not bound.intersection(ids):
            offer.items = [(min(ids), 1.0)]
        elif offer.name in contents:
            offer.items = contents[offer.name]
        else:
            continue

        # many vendors have the same offer, prefer those without a limit and then the most common vendor
        key = (offer.currency, offer.name, offer.cost, offer.coins)
        rank = lambda candidate: (not candidate.limit, not candidate.requirement, offers_per_vendor[candidate.currency, candidate.source])
        if key not in best or rank(offer) > rank(best[key]):
            best[key] = offer
    return list(best.values())


def fetch_promotions(item_ids: dict[str, int]) -> list[Offer]:
    def fetch(entry: tuple[str, float]) -> Offer:
        name, amount = entry
        recipe = re.search(r"\{\{\s*[Rr]ecipe\s*\|(?:(?!\}\}).)*type = Promotion(?:(?!\}\}).)*\}\}", wikitext(name), re.S)
        if recipe is None:
            raise RuntimeError(f"No promotion recipe found for {name}")
        shards = 0.0
        coins = 0
        items = [(item_ids[name], amount)]
        for count, ingredient in re.findall(r"ingredient\d\s*=\s*(\d+) ([^|}\n]+)", recipe[0]):
            ingredient = ingredient.strip()
            if ingredient in SPIRIT_SHARDS_PER_ITEM:
                shards += int(count) * SPIRIT_SHARDS_PER_ITEM[ingredient]
            elif ingredient in COINS_PER_ITEM:
                coins += int(count) * COINS_PER_ITEM[ingredient]
            else:
                items.append((item_ids[ingredient], -float(count)))
        return Offer("Spirit Shard", name, "Mystic Forge", shards, coins, items)

    return in_parallel(fetch, [(name, amount) for amount, names in PROMOTIONS.items() for name in names])


def kit_group(kit: str) -> str | None:
    return next((group for group, (_, names) in KIT_GROUPS.items() if kit.strip().lower().startswith(names)), None)


def template_arguments(template: str) -> list[str]:
    """Split the content of a template at its own separators, not at those of links and templates inside."""
    arguments = [""]
    depth = 0
    for part in re.split(r"(\{\{|\}\}|\[\[|\]\]|\|)", template):
        if part in ("{{", "[["):
            depth += 1
        elif part in ("}}", "]]"):
            depth -= 1
        if part == "|" and depth == 0:
            arguments.append("")
        else:
            arguments[-1] += part
    return [argument.strip() for argument in arguments]


def templates(text: str, name: str) -> list[list[str]]:
    found = []
    for start in re.finditer(r"\{\{\s*" + re.escape(name) + r"\s*\|", text):
        depth = 1
        for brace in re.finditer(r"\{\{|\}\}", text[start.end() :]):
            depth += 1 if brace[0] == "{{" else -1
            if depth == 0:
                found.append(template_arguments(text[start.end() : start.end() + brace.start()]))
                break
    return found


def named_arguments(arguments: list[str]) -> dict[str, str]:
    return {key.strip(): value.strip() for key, separator, value in (argument.partition("=") for argument in arguments) if separator}


def positional_arguments(arguments: list[str]) -> list[str]:
    return [argument for argument in arguments if argument and not re.match(r"[\w\s]+=", argument)]


def number(text: str) -> float:
    digits = re.match(r"\s*(\d[\d,]*(?:\.\d+)?)", text)
    return float(digits[1].replace(",", "")) if digits else 0.0


def averages(totals: dict[str, float], salvaged: float, item_ids: dict[str, int]) -> list[tuple[int, float]]:
    return [(item_ids[name], amount / salvaged) for name, amount in totals.items() if amount > 0 and name in item_ids]


def fetch_gear_salvage(name: str, item_ids: dict[str, int]) -> list[Salvage]:
    """Read the tables of unidentified gear, there is one for each kit."""
    text = re.sub(r"<!--.*?-->", "", wikitext(f"{name}/Salvage Rate"), flags=re.S)
    results = []
    for section in re.split(r"^==(?!=)", text, flags=re.M):
        title = section.partition("==")[0]
        header = templates(section, "SDRH")
        if not title.strip().startswith("Direct salvage") or not header:
            continue
        keys = named_arguments(header[0])
        columns = {keys[f"s{index}"]: item for index, item in enumerate(positional_arguments(header[0]), 1) if f"s{index}" in keys}
        totals: dict[str, float] = defaultdict(float)
        salvaged = 0.0
        for line in map(named_arguments, templates(section, "SDRL")):
            salvaged += number(line.get("Total", ""))
            for key, item in columns.items():
                totals[item] += number(line.get(key, ""))
        group = kit_group(title.rpartition(" with ")[2])
        if group is not None and salvaged >= MIN_SALVAGED:
            results.append(Salvage(item_ids[name], group, averages(totals, salvaged, item_ids)))
    return results


def read_salvage_lines(page: str) -> tuple[list[str], dict[str, list[float]]]:
    """Return the columns and the sums per kit (or per kind of upgrade)."""
    text = re.sub(r"<!--.*?-->", "", wikitext(page), flags=re.S)
    header = templates(text, "Salvage research header")
    if not header:
        return [], {}
    columns = [column.strip() for column in named_arguments(header[0])["icon links"].split(",")]
    sums: dict[str, list[float]] = {}
    for line in map(positional_arguments, templates(text, "Salvage research line")):
        values = [number(value) for value in line[1 : len(columns) + 1]]  # some have a signature after them
        if len(values) != len(columns):
            continue
        key = kit_group(line[0]) or line[0]
        sums[key] = [total + value for total, value in zip(sums.get(key, [0.0] * len(values)), values)]
    return columns, {key: total for key, total in sums.items() if total[0] >= MIN_SALVAGED}


def fetch_salvage(item_ids: dict[str, int]) -> list[Salvage]:
    results = [result for gear in in_parallel(lambda name: fetch_gear_salvage(name, item_ids), UNIDENTIFIED_GEAR) for result in gear]

    search = get_json(
        WIKI_API, {"action": "query", "format": "json", "list": "search", "srlimit": 200, "srsearch": 'intitle:"salvage research"'}
    )
    pages = set(SALVAGE_PAGES) | {
        page["title"] for page in search["query"]["search"] if page["title"].lower().endswith("/salvage research")
    }
    pages = sorted(page for page in pages if page.rpartition("/")[0] in item_ids)
    for page, (columns, sums) in zip(pages, in_parallel(read_salvage_lines, pages)):
        for group in KIT_GROUPS:
            if group in sums:
                salvaged, *amounts = sums[group]
                items = averages(dict(zip(columns[1:], amounts)), salvaged, item_ids)
                if items:
                    results.append(Salvage(item_ids[page.rpartition("/")[0]], group, items))
    return results


def fetch_upgrade_salvage() -> dict[tuple[str, str], tuple[float, float]]:
    """Return the average number of motes and of charms or symbols from each kind of rune and sigil."""
    results = {}
    for kind in ("Rune", "Sigil"):
        _, sums = read_salvage_lines(f"{kind}/salvage research")
        for size in ("Minor", "Major", "Superior"):
            if size in sums:
                salvaged, motes, extras = sums[size]
                results[kind, size] = (motes / salvaged, extras / salvaged)
    return results


def cpp_string(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def cpp_number(value: float) -> str:
    text = f"{value:.4f}".rstrip("0").rstrip(".")
    return (text if "." in text else text + ".0") + "f"


def category_index(currency: str) -> int:
    for index, currencies in enumerate(CURRENCY_CATEGORIES.values()):
        if currency in currencies:
            return index
    print(f"{currency} is missing in CURRENCY_CATEGORIES")
    return len(CURRENCY_CATEGORIES) - 1


def write_header(path: Path, offers: list[Offer], salvage: list[Salvage], upgrades: dict) -> None:
    currency_ids: dict[str, int] = {}
    currency_icons: dict[str, str] = {}
    for currency in get_json(f"{GW2_API}/currencies", {"ids": "all", "lang": "en"}):
        currency_ids[currency["name"]] = currency["id"]
        currency_icons[currency["name"]] = currency["icon"]

    items: list[tuple[int, float]] = []

    def add_items(new_items: list[tuple[int, float]]) -> str:
        items.extend(new_items)
        return f"{len(items) - len(new_items)}, {len(new_items)}"

    offers.sort(key=lambda offer: (offer.currency, offer.name, offer.cost))
    offer_lines = [
        f"        {{{currency_ids[offer.currency]}, {cpp_string(offer.name)}, {cpp_string(offer.source)}, "
        f"{cpp_number(offer.cost)}, {offer.coins}, {add_items(offer.items)}, {cpp_string(offer.limit)}, {cpp_string(offer.requirement)}}},"
        for offer in offers
    ]
    salvage_lines = [
        f"        {{{result.item_id}, {cpp_string(result.kit)}, {KIT_GROUPS[result.kit][0]}, {add_items(result.items)}}},"
        for result in salvage
    ]
    item_lines = [f"        {{{item_id}, {cpp_number(amount)}}}," for item_id, amount in items]
    currency_lines = [
        f"        {{{currency_ids[name]}, {cpp_string(name)}, {cpp_string(currency_icons[name])}, {category_index(name)}}},"
        for name in sorted({offer.currency for offer in offers})
    ]
    upgrade_lines = [
        f"        {{{cpp_string(kind)}, {cpp_string(size)}, {cpp_number(motes)}, {cpp_number(extras)}}},"
        for (kind, size), (motes, extras) in upgrades.items()
    ]

    newline = "\n"
    path.write_text(
        f"""// Auto-generated by scripts/scrape_conversions.py — do not edit by hand.
// Offers: {len(offers)}, salvage results: {len(salvage)}

#pragma once

#include <cstddef>

namespace ConversionData
{{
    struct Currency
    {{
        int id;
        const char *name;
        const char *icon_url;
        int category; // index in CURRENCY_CATEGORIES
    }};

    struct ItemAmount
    {{
        int item_id;
        float amount; // average per purchase or salvaged item, negative for items it costs
    }};

    struct Offer
    {{
        int currency_id;
        const char *name;
        const char *source; // vendor or Mystic Forge
        float cost;
        int coins; // additional cost in copper
        std::size_t first_item;
        std::size_t item_count;
        const char *limit;
        const char *requirement;
    }};

    struct Salvage
    {{
        int item_id;
        const char *kit;
        int kit_cost; // copper per use
        std::size_t first_item;
        std::size_t item_count;
    }};

    struct UpgradeSalvage
    {{
        const char *kind;
        const char *size;
        float motes;
        float extras; // charms of runes, symbols of sigils
    }};

    inline constexpr const char *CURRENCY_CATEGORIES[] = {{
{newline.join(f"        {cpp_string(name)}," for name in CURRENCY_CATEGORIES)}
    }};

    inline constexpr Currency CURRENCIES[] = {{
{newline.join(currency_lines)}
    }};

    /* The items of all offers and salvage results */
    inline constexpr ItemAmount ITEMS[] = {{
{newline.join(item_lines)}
    }};

    inline constexpr Offer OFFERS[] = {{
{newline.join(offer_lines)}
    }};

    inline constexpr Salvage SALVAGE[] = {{
{newline.join(salvage_lines)}
    }};

    inline constexpr UpgradeSalvage UPGRADE_SALVAGE[] = {{
{newline.join(upgrade_lines)}
    }};
}}
""",
        encoding="utf-8",
        newline="\r\n",
    )


def main() -> None:
    source_directory = Path(__file__).resolve().parent.parent / "src"
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=Path, default=source_directory / "ConversionData.h")
    arguments = parser.parse_args()

    item_ids = read_item_names(source_directory / "ItemNames.h")
    offers = fetch_offers(item_ids) + fetch_promotions(item_ids)
    salvage = fetch_salvage(item_ids)
    write_header(arguments.output, offers, salvage, fetch_upgrade_salvage())
    print(f"Wrote {len(offers)} offers and {len(salvage)} salvage results to {arguments.output}")


if __name__ == "__main__":
    main()
