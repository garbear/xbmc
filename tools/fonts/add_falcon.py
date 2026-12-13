#!/usr/bin/env python3
"""Add the OASIS Falcon to the Kodi edition of Twemoji Mozilla."""

import argparse
from pathlib import Path
from xml.etree import ElementTree

from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables.C_O_L_R_ import LayerRecord
from fontTools.ttLib.tables.C_P_A_L_ import Color


def add_falcon(font, artwork):
    if 0xF0315 in font.getBestCmap() or font.getBestCmap().get(0xF0314) != "uF0314":
        raise ValueError("Use the Kodi font from ac2ecbc44ea7 as input")

    # The SVG's 640-unit square shares the Kodi diamond's center (320, 192).
    group = ElementTree.parse(artwork).find("{*}g")
    matrix = group.get("transform").removeprefix("matrix(").removesuffix(")")
    a, b, c, d, x, y = map(float, matrix.split())
    transform = (a, -b, c, -d, x, 512 - y)
    (palette,) = font["CPAL"].palettes
    layers = []
    for index, path in enumerate(group.findall("{*}path")):
        color = Color.fromHex(path.attrib["fill"])
        if color not in palette:
            palette.append(color)

        pen = TTGlyphPen(None)
        parse_path(path.attrib["d"], TransformPen(Cu2QuPen(pen, 0.5), transform))
        glyph = pen.glyph()
        glyph.recalcBounds(font["glyf"])
        if not (0 <= glyph.xMin <= glyph.xMax <= 640 and -128 <= glyph.yMin <= glyph.yMax <= 512):
            raise ValueError(f"Layer {index} extends outside the SVG viewBox")

        # The first path is also the monochrome silhouette.
        name = f"falcon{index}" if index else "uF0315"
        font["glyf"][name] = glyph
        font["hmtx"][name] = (640, glyph.xMin)
        layers.append(LayerRecord(name, palette.index(color)))

    font["CPAL"].numPaletteEntries = len(palette)
    font["COLR"].ColorLayers["uF0315"] = layers
    for table in font["cmap"].tables:
        if table.isUnicode() and table.format == 12:
            table.cmap[0xF0315] = "uF0315"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with TTFont(args.base, recalcTimestamp=False) as font:
        add_falcon(font, Path(__file__).with_name("falcon.svg"))
        font.save(args.output)
