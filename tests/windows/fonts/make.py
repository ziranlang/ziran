#!/usr/bin/env python3
"""Draw the font files for tests/windows/text_pixels.c. Needs fontTools and brotli.

A is a square of 800 units, 1000 units wide with its sides. The heavy font fills all
1000 units. Its file has another family name, as fonts from the web often do.
"""
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

HERE = Path(__file__).resolve().parent


def draw(family, weight, side):
    def box(size):
        pen = TTGlyphPen(None)
        if size:
            left, right = (1000 - size) // 2, (1000 + size) // 2
            pen.moveTo((left, 0))
            pen.lineTo((left, size))
            pen.lineTo((right, size))
            pen.lineTo((right, 0))
            pen.closePath()
        return pen.glyph()

    font = FontBuilder(1000, isTTF=True)
    font.setupGlyphOrder([".notdef", "space", "A"])
    font.setupCharacterMap({32: "space", 65: "A"})
    font.setupGlyf({".notdef": box(0), "space": box(0), "A": box(side)})
    font.setupHorizontalMetrics({
        ".notdef": (1000, 0), "space": (1000, 0), "A": (1000, (1000 - side) // 2)})
    font.setupHorizontalHeader(ascent=1000, descent=-200)
    font.setupNameTable({"familyName": family, "styleName": "Regular",
                         "fullName": family, "psName": family.replace(" ", "")})
    font.setupOS2(usWeightClass=weight, sTypoAscender=1000, sTypoDescender=-200,
                  usWinAscent=1000, usWinDescent=200)
    font.setupPost()
    font.font["head"].created = font.font["head"].modified = 3849120000
    font.font.recalcTimestamp = False
    return font.font


regular = draw("Ziran Test Page", 400, 800)
regular.save(HERE / "regular.ttf")
for flavor in ("woff", "woff2"):
    regular.flavor = flavor
    regular.save(HERE / f"regular.{flavor}")
draw("Ziran Test Page Heavy", 700, 1000).save(HERE / "heavy.ttf")
