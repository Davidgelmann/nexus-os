#!/usr/bin/env python3
# Copyright 2026 NEXUS OS contributors. Licence: GPL-3.0-or-later
"""Renders a ribbon picture from its SVG source to PNG without colour bands.

Usage: ribbons.py SOURCE TARGET WIDTH

The SVG holds colours, opacities and curves. A plain SVG renderer shows them as
flat shapes. This script adds the soft light, works in floating point and dithers
the result, which rsvg-convert cannot do. The formulas are those of
desktop/nexus-ui/shaders/wallpaper.frag, so boot, login and shell look alike.

  rect      the ground
  ellipse   a light, whose strength falls off as a bell curve with this radius
  polygon   a ribbon. All points but the last two are its upper edge.
            data-fold: half height of the soft edge
            data-fade: distance in which the ribbon fades out, or none
"""

import sys
from xml.etree import ElementTree

import numpy as np
from PIL import Image

ROWS = 128  # drawn at a time, to need little memory


def colour(shape):
    value = shape.get("fill").lstrip("#")
    return np.array([int(value[i : i + 2], 16) for i in (0, 2, 4)], np.float32)


def coverage(shape, x, y):
    kind = shape.tag.rpartition("}")[2]
    if kind == "rect":
        return np.ones((y.size, x.size), np.float32)
    if kind == "ellipse":
        across = (x - float(shape.get("cx"))) / float(shape.get("rx"))
        down = (y - float(shape.get("cy"))) / float(shape.get("ry"))
        return np.exp(-(across**2) - down**2)
    if kind == "polygon":
        numbers = [float(n) for n in shape.get("points").replace(",", " ").split()]
        edge = np.interp(x, numbers[:-4:2], numbers[1:-4:2])
        fold = float(shape.get("data-fold"))
        depth = y - edge
        t = np.clip((depth + fold) / (2 * fold), 0, 1)
        result = t * t * (3 - 2 * t)
        if fade := shape.get("data-fade"):
            result = result * np.exp(-np.maximum(depth, 0) / float(fade))
        return result
    return None


def main():
    if len(sys.argv) != 4:
        sys.exit("Usage: ribbons.py SOURCE TARGET WIDTH")
    source, target, width = sys.argv[1], sys.argv[2], int(sys.argv[3])
    root = ElementTree.parse(source).getroot()
    scale = float(root.get("width")) / width
    height = round(float(root.get("height")) / scale)
    pixels = np.empty((height, width, 3), np.uint8)
    column = np.arange(width)
    x = (column + 0.5) * scale

    for top in range(0, height, ROWS):
        row = np.arange(top, min(top + ROWS, height))[:, None]
        picture = np.zeros((row.size, width, 3), np.float32)
        for shape in root:
            part = coverage(shape, x, (row + 0.5) * scale)
            if part is not None:
                part = part * float(shape.get("fill-opacity", 1))
                picture += part[..., None] * (colour(shape) - picture)
        # Interleaved gradient noise. Rounding up where it is high hides the steps.
        noise = (52.9829189 * ((0.06711056 * column + 0.00583715 * row) % 1)) % 1
        pixels[top : top + ROWS] = np.floor(picture + noise[..., None])

    Image.fromarray(pixels).save(target, optimize=True)


main()
