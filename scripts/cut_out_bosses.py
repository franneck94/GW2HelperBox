#!/usr/bin/env python3
"""
Cut the bosses out of their artwork for the background of the Wingman cards.

Writes resources/BossCutouts_data.h. There are two kinds of bosses:
- Own pictures in resources/boss_art, named like the boss in ART_FILES (src/BossPictures.cpp) and with a transparent
  background. They are part of the addon.
- For all others a small mask, which the addon applies to the picture that it loads from the wiki.
Has to run again when one of these pictures changes.

Needs: pip install "rembg[cpu]" pillow
"""

import colorsys
import functools
import io
import re
import urllib.parse
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image
from rembg import new_session, remove
from scipy import ndimage

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "resources" / "BossCutouts_data.h"
OWN_ART = ROOT / "resources" / "boss_art"
ART_CACHE = ROOT / "build" / "boss_art"
MAX_MASK_SIZE = 360
MAX_OWN_MASK_SIZE = 700
MAX_OWN_ART_SIZE = 1200
GRAY_LEVELS = 16
MIN_COVERAGE = 0.012  # of a row or column to belong to the figure

# All bosses cover about the same area of the card, in pixels of the card (600 x 864, see src/RaiderCard.cpp)
FIGURE_AREA = 80_000
VISIBLE_HEIGHT = 330  # between the header and the texts, the rest of tall bosses is behind the texts
MAX_FIGURE_WIDTH = 640  # the outermost parts may be behind the border
MAX_FIGURE_HEIGHT = 1150
CUT_OFF_HEIGHT = 620  # from the top of the card to behind the texts, if the artwork ends in the middle of the boss

# Landscapes without a figure
WITHOUT_FIGURE = {"Spirit Woods", "Escort", "Twisted Castle", "River of Souls", "Gate", "Camp"}

# Left and right end in the artwork, for bosses with a long weapon that would make them small
VISIBLE_PART = {"Dhuum": (330, 690)}

# From 0 to 360, where the most vivid color of the picture is not the one that the boss is known for
THEME_HUES: dict[str, int] = {}


@functools.cache
def model():
    return new_session("isnet-general-use")


def load_art(file: str) -> Image.Image:
    path = ART_CACHE / file
    if not path.exists():
        url = f"https://wiki.guildwars2.com/wiki/Special:Redirect/file/{urllib.parse.quote(file)}?width=900"
        request = urllib.request.Request(url, headers={"User-Agent": "boss-cutout-script/1.0"})
        with urllib.request.urlopen(request, timeout=60) as response:
            ART_CACHE.mkdir(parents=True, exist_ok=True)
            path.write_bytes(response.read())
    return Image.open(path).convert("RGB")


def find_figure(file: str, art: Image.Image) -> Image.Image:
    """The model is slow, so its masks are kept next to the artwork."""
    path = ART_CACHE / f"{file}.mask.png"
    if not path.exists() or path.stat().st_mtime < (ART_CACHE / file).stat().st_mtime:
        remove(art, session=model(), only_mask=True).convert("L").save(path)
    return Image.open(path).convert("L")


def figure_box(mask: Image.Image) -> tuple[int, int, int, int] | None:
    """Without thin remains of the background, which would make the figure small."""
    solid = mask.point(lambda value: 255 if value > 128 else 0)
    # the average of each row and column
    rows = list(solid.resize((1, mask.height), Image.Resampling.BOX).tobytes())
    columns = list(solid.resize((mask.width, 1), Image.Resampling.BOX).tobytes())
    ys = [y for y, average in enumerate(rows) if average > 255 * MIN_COVERAGE]
    xs = [x for x, average in enumerate(columns) if average > 255 * MIN_COVERAGE]
    return (xs[0], ys[0], xs[-1] + 1, ys[-1] + 1) if xs and ys else None


def load_own_art(path: Path) -> tuple[bytes, Image.Image]:
    """The colors as a JPEG file, because it is a lot smaller than a PNG file, and the transparency."""
    art = Image.open(path).convert("RGBA")
    art.thumbnail((MAX_OWN_ART_SIZE, MAX_OWN_ART_SIZE), Image.Resampling.LANCZOS)
    pixels = np.array(art)
    alpha = pixels[:, :, 3]

    # without single pixels next to the figure
    labels, _ = ndimage.label(alpha > 128)
    sizes = np.bincount(labels.ravel())
    sizes[0] = 0
    is_figure = ndimage.binary_dilation((sizes > sizes.max() * 0.002)[labels], iterations=2)
    alpha = np.where(is_figure, alpha, 0).astype(np.uint8)

    # continue the colors behind the edge, otherwise it would get dark
    nearest = ndimage.distance_transform_edt(alpha < 200, return_distances=False, return_indices=True)
    colors = np.where((alpha > 0)[:, :, None], pixels[:, :, :3], pixels[:, :, :3][tuple(nearest)])
    output = io.BytesIO()
    Image.fromarray(colors.astype(np.uint8)).save(output, "JPEG", quality=88, optimize=True)
    return output.getvalue(), Image.fromarray(alpha)


def theme_color(name: str, art: Image.Image, mask: Image.Image) -> tuple[int, int, int]:
    """The most common vivid color of the boss, in a brightness that fits to a background."""
    size = (200, 200)
    hues, saturations, values = np.array(art.convert("RGB").resize(size).convert("HSV"), dtype=float).reshape(-1, 3).T
    opacity = np.array(mask.resize(size), dtype=float).ravel() / 255
    saturations /= 255
    weights = opacity * saturations**2 * (values / 255)
    histogram = np.bincount(hues.astype(int), weights, 256)
    smooth = ndimage.gaussian_filter1d(histogram, 6, mode="wrap")
    hue = THEME_HUES[name] / 360 if name in THEME_HUES else int(smooth.argmax()) / 256
    # gray bosses get a quiet background
    vividness = float(np.average(saturations, weights=opacity * (values / 255) + 1e-6))
    red, green, blue = colorsys.hsv_to_rgb(hue, min(0.72, 0.30 + vividness * 0.7), 0.85)
    return round(red * 255), round(green * 255), round(blue * 255)


def width_on_card(mask: Image.Image) -> int:
    """The width with which the visible part of the boss covers FIGURE_AREA."""
    # how much of the figure is in the rows from the top to each row, in pixels of the mask
    areas = np.cumsum(np.array(mask, dtype=float).sum(axis=1) / 255)
    limit = min(MAX_FIGURE_WIDTH, MAX_FIGURE_HEIGHT * mask.width / mask.height)
    for width in range(100, int(limit)):
        scale = width / mask.width
        visible_rows = min(mask.height, max(1, int(VISIBLE_HEIGHT / scale)))
        if areas[visible_rows - 1] * scale**2 >= FIGURE_AREA:
            return width
    return int(limit)


def encode(mask: Image.Image) -> bytes:
    step = 255 // (GRAY_LEVELS - 1)
    indexed = Image.frombytes("P", mask.size, mask.point(lambda value: round(value / step)).tobytes())
    indexed.putpalette([channel for level in range(GRAY_LEVELS) for channel in (level * step,) * 3])
    output = io.BytesIO()
    indexed.save(output, "PNG", optimize=True, bits=4)
    return output.getvalue()


def main() -> None:
    source = (ROOT / "src" / "BossPictures.cpp").read_text(encoding="utf-8")
    art_files = dict(re.findall(r'\{"([^"]+)", "([^"]+\.jpg)"\}', source))

    data = bytearray()
    entries = []
    for name, file in sorted(art_files.items()):
        if name in WITHOUT_FIGURE:
            continue
        own_art = OWN_ART / f"{name}.png"
        jpeg = b""
        if own_art.exists():
            jpeg, mask = load_own_art(own_art)
            art = Image.open(io.BytesIO(jpeg))
        else:
            art = load_art(file)
            # without the faint remains of the background, and solid where the model was not sure
            mask = find_figure(file, art).point(lambda value: max(0, min(255, (value - 35) * 255 // 115)))
        art_width, art_height = mask.size
        if name in VISIBLE_PART and not jpeg:
            left, right = VISIBLE_PART[name]
            mask.paste(0, (0, 0, left, mask.height))
            mask.paste(0, (right, 0, mask.width, mask.height))
        box = figure_box(mask)
        if box is None:
            print(f"No figure found: {name}")
            continue
        color = theme_color(name, art.crop(box), mask.crop(box))
        mask = mask.crop(box)
        card_width = width_on_card(mask)
        if box[1] == 0 and box[3] == art_height and not jpeg:
            card_width = max(card_width, CUT_OFF_HEIGHT * mask.width // mask.height)
        max_size = MAX_OWN_MASK_SIZE if jpeg else MAX_MASK_SIZE
        mask.thumbnail((max_size, max_size))
        png = encode(mask)
        left, top, right, bottom = box
        entries.append(f'    {{"{name}", {art_width}, {art_height}, {left}, {top}, {right - left}, {bottom - top}, {len(data)}, {len(png)}, {len(jpeg)}, {color[0]}, {color[1]}, {color[2]}, {card_width}}},')
        data += png + jpeg

    lines = [",".join(map(str, data[start:start + 40])) for start in range(0, len(data), 40)]
    OUTPUT.write_text("// Auto-generated by scripts/cut_out_bosses.py\n\n#pragma once\n\n#include <cstdint>\n\n"
                      "struct BossCutoutEntry\n{\n    const char *name;\n    int art_width, art_height;\n    int x, y, width, height; // of the figure in the artwork\n    int offset, mask_size;   // of the mask, a PNG file\n    int art_size;            // of the artwork behind the mask, a JPEG file, 0 if it is on the wiki\n    int red, green, blue;    // that fit to the boss\n    int card_width;          // of the figure on the card, so that all have a similar size\n};\n\n"
                      "static constexpr BossCutoutEntry BOSS_CUTOUTS[] = {\n" + "\n".join(entries) + "\n};\n\n"
                      "static constexpr std::uint8_t BOSS_CUTOUT_DATA[] = {\n" + ",\n".join(lines) + "};\n", encoding="utf-8")
    print(f"{len(entries)} bosses, {len(data) // 1024} KB")


if __name__ == "__main__":
    main()
