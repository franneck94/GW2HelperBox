"""Find the character in the armor pictures of the wiki.

All pictures with the same race, gender and side show the same pose, only the position and the size are different.
So the edges in a picture are compared with the average edges of up to 64 pictures with the same pose. These are in
``armor_poses.png``, with one row for each pose and one column for each direction of the edges. Bright places have
more edges than the rest of the character, gray ones do not count.
"""

from __future__ import annotations

from functools import cache
from pathlib import Path
from typing import NamedTuple

import numpy as np
from PIL import Image

REFERENCE = Path(__file__).with_suffix(".png")
DIRECTIONS = 6
HEIGHT, WIDTH = 192, 256  # of one pose in the reference
HEAD, SOLES, CENTER = 26, 176, 128  # where the body is in it
CANVAS = 256  # enough space for the pictures in all tried sizes
PICTURE_HEIGHTS = range(140, 240, 2)  # the tried sizes, large ones are for small characters with a tall hat
MIN_SCORE = 0.1045  # lower ones are close-ups, or pictures with two characters


class Body(NamedTuple):
    """Where the character is, compared to the height of the picture"""

    center: float
    head: float  # the top of it
    height: float


def blur(layers: np.ndarray) -> np.ndarray:
    for axis in (1, 2):
        layers = (np.roll(layers, 1, axis) + 2 * layers + np.roll(layers, -1, axis)) / 4
    return layers


def find_edges(picture: Image.Image, height: int) -> np.ndarray:
    """Return one layer for each direction, with the picture in the upper left corner."""
    width = round(picture.width * height / picture.height)
    pixels = np.asarray(picture.resize((width, height), Image.Resampling.BILINEAR), np.float32) / 255
    right, down = np.zeros_like(pixels), np.zeros_like(pixels)
    right[:, 1:-1] = pixels[:, 2:] - pixels[:, :-2]
    down[1:-1] = pixels[2:] - pixels[:-2]
    strongest = (right**2 + down**2).argmax(2)[..., None]  # of the three colors
    right, down = (np.take_along_axis(change, strongest, 2)[..., 0] for change in (right, down))

    strength = np.hypot(right, down)
    strength /= strength + 0.08  # so that outlines do not count much more than the rest
    direction = np.arctan2(down, right) % np.pi / np.pi * DIRECTIONS
    layers = np.zeros((DIRECTIONS, CANVAS, CANVAS), np.float32)
    for layer in range(DIRECTIONS):
        difference = np.abs(direction - layer)
        difference = np.minimum(difference, DIRECTIONS - difference)
        layers[layer, :height, :width] = (strength * np.clip(1 - difference, 0, None))[:, :CANVAS]
    return blur(blur(layers))


@cache
def reference_spectrum(pose: int) -> np.ndarray:
    row = np.asarray(Image.open(REFERENCE), np.float32)[pose * HEIGHT : (pose + 1) * HEIGHT] - 128
    layers = row.reshape(HEIGHT, DIRECTIONS, WIDTH).swapaxes(0, 1)
    return np.conj(np.fft.rfft2(layers / np.linalg.norm(layers), (CANVAS, CANVAS)))


def find_body(picture: Image.Image, pose: int) -> tuple[Body, float]:
    """Return the body and how well the picture fits to the pose."""
    offsets = (np.arange(CANVAS) + CANVAS // 2) % CANVAS - CANVAS // 2
    down, right = offsets[:, None], offsets[None, :]
    best = Body(0, 0, 0), 0.0
    for height in PICTURE_HEIGHTS:
        layers = find_edges(picture, height)
        scores = np.fft.irfft2((np.fft.rfft2(layers) * reference_spectrum(pose)).sum(0), (CANVAS, CANVAS)) / np.linalg.norm(layers)
        # the character is on the picture from head to foot, more or less in the middle
        in_height = (HEAD + down > -0.03 * height) & (SOLES + down > 0.88 * height) & (SOLES + down < 1.04 * height)
        in_width = np.abs((CENTER + right) / (height * picture.width / picture.height) - 0.5) < 0.15
        scores = np.where(in_height & in_width, scores, 0)
        row, column = np.unravel_index(scores.argmax(), scores.shape)
        if scores[row, column] > best[1]:
            body = Body((CENTER + offsets[column]) / height, (HEAD + offsets[row]) / height, (SOLES - HEAD) / height)
            best = body, float(scores[row, column])
    return best


def legs_apart(picture: Image.Image, body: Body, start: float, end: float) -> float:
    """Return the share of rows with a gap between the legs. Start and end of the rows are compared to the height of the body."""
    pixels = np.asarray(picture, np.float32)
    rows = pixels[round((body.head + start * body.height) * picture.height) : round((body.head + end * body.height) * picture.height)]
    border = max(picture.width // 30, 3)
    left, right = (round((body.center + side * 0.06 * body.height) * picture.height) for side in (-1, 1))
    is_background = np.zeros((len(rows), right - left), bool)
    for background in (rows[:, :border], rows[:, -border:]):
        is_background |= np.linalg.norm(rows[:, left:right] - np.median(background, (0, 1)), axis=2) < 45
    gap = max(round(0.016 * body.height * picture.height), 3)  # narrow ones are bright lines on the armor
    windows = np.lib.stride_tricks.sliding_window_view(is_background, gap, 1)
    return float(np.mean(np.any(np.all(windows, axis=2), axis=1)))
