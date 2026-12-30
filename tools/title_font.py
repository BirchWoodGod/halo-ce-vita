#!/usr/bin/env python3
"""Builds Chupathingy Titles, the typeface of the menus' classic titles
(port/assets/fonts):

    python tools/title_font.py             # port/assets/fonts/ChupathingyTitles-Regular.ttf
    python tools/title_font.py --measure   # how the maps space its letters (titles.json)

The maps' titles are set in a commercial typeface, which cannot be shipped.
Chupathingy Titles is Halo Classic Title, by Aaron Summers (2026), a
recreation of Halo's large menu font that its author dedicated to the public
domain (CC0 1.0: port/assets/fonts/Classic-Title-LICENSE.txt). Its outlines,
its spacing and its kerning are Halo Classic Title's own
(port/assets/fonts/classic_title.ttf, unmodified). Only its names and its
vertical metrics change.

The vertical metrics are the ones the menus were laid out with: those of the
earlier Chupathingy Titles (Newtown: ascent 729 and descent 190 over capitals
719 tall, the descent stored as a positive number, a line gap of 0), scaled
by the capitals' height. The overlay sizes a title by its ascent less its
descent (stb_truetype's stbtt_ScaleForPixelHeight, posix_ui_font.c), so a
title drawn live (ONLINE GAMES, the Delta Profile, the setup screen) keeps
its capitals' size and its baseline.

--measure solves, by least squares over the letter pairs of the maps' title
pictures (tools/title_assets.py places each letter where it covers the old
one best and records where: port/assets/titles/titles.json), the space
beside each letter and the pairs that still differ by 10 units or more, in
the source's units, to compare with the font's own spacing.

Chupathingy Titles is under the SIL Open Font License 1.1
(ChupathingyTitles-OFL.txt), without a Reserved Font Name. Needs
fontTools (and NumPy for --measure).
"""

import sys
from pathlib import Path

from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port/assets/fonts/classic_title.ttf"
OUTPUT = ROOT / "port/assets/fonts/ChupathingyTitles-Regular.ttf"
TITLES = ROOT / "port/assets/titles/titles.json"
FAMILY = "Chupathingy Titles"
POSTSCRIPT = "ChupathingyTitles"
VERSION = "3.000"
COPYRIGHT = ("Chupathingy Titles: Halo Classic Title, by Aaron Summers (2026), dedicated by its author to the "
             "public domain (CC0 1.0); prepared for the menus by OpenRift and The Chupathingy Project Authors (2026)")

# the earlier titles' vertical metrics, in its units: (ascent, descent as a
# positive number, Windows ascent, Windows descent) over capitals CAPITALS tall
METRICS = (729, 190, 964, 234)
CAPITALS = 719


def ink(font: TTFont, character: str) -> tuple:
    """A character's glyph name and its outline's left and right."""
    name = font.getBestCmap()[ord(character)]
    glyph = font["glyf"][name]
    return name, glyph.xMin, glyph.xMax


def build(output: Path = OUTPUT) -> Path:
    font = TTFont(SOURCE)
    capitals = font["glyf"][font.getBestCmap()[ord("H")]].yMax
    ascent, descent, win_ascent, win_descent = (round(value * capitals / CAPITALS) for value in METRICS)
    hhea, os2 = font["hhea"], font["OS/2"]
    hhea.ascent, hhea.descent, hhea.lineGap = ascent, descent, 0
    os2.sTypoAscender, os2.sTypoDescender, os2.sTypoLineGap = ascent, descent, 0
    os2.usWinAscent, os2.usWinDescent = win_ascent, win_descent
    names = {
        0: COPYRIGHT,
        1: FAMILY,
        2: "Regular",
        3: f"{POSTSCRIPT}-Regular;{VERSION}",
        4: f"{FAMILY} Regular",
        5: f"Version {VERSION}",
        6: f"{POSTSCRIPT}-Regular",
        8: "Aaron Summers",
        9: "Aaron Summers",
        13: "This Font Software is licensed under the SIL Open Font License, Version 1.1.",
        14: "https://openfontlicense.org",
    }
    table = font["name"]
    for name_id, text in names.items():
        table.removeNames(nameID=name_id)
        table.setName(text, name_id, 3, 1, 0x409)
        table.setName(text, name_id, 1, 0, 0)
    font["head"].fontRevision = float(VERSION)
    font.save(output)
    return output


def measure():
    """The spacing, kerning and space the maps' titles place the letters
    with (titles.json), in the source's units, printed to compare with the
    font's own."""
    import json

    import numpy as np

    font = TTFont(SOURCE)
    cap = font["glyf"][font.getBestCmap()[ord("H")]].yMax
    observations, seen = [], set()
    for title in json.loads(TITLES.read_text())["assets"]:
        if (title["tag"], title["text"]) in seen:
            continue    # (a selected item's text is placed as its other frame's)
        seen.add((title["tag"], title["text"]))
        units = cap / title["cap"]
        letters, spaced, space = [], [], False
        for character in title["text"]:
            if character == " ":
                space = True
                continue
            letters.append(character)
            spaced.append(space)
            space = False
        for index in range(len(letters) - 1):
            a, b = letters[index], letters[index + 1]
            _, x_min, x_max = ink(font, a)
            gap = (title["lefts"][index + 1] - title["lefts"][index]) * units - (x_max - x_min)
            observations.append((title["name"], a, b, spaced[index + 1], gap))
    characters = sorted({c for o in observations for c in o[1:3]})
    column = {}
    for c in characters:
        column["left", c], column["right", c] = len(column), len(column) + 1
    column["space"] = len(column)
    for name in sorted({o[0] for o in observations}):
        column["title", name] = len(column)
    rows, values = [], []
    for name, a, b, space, gap in observations:
        row = np.zeros(len(column))
        row[column["right", a]] += 1
        row[column["left", b]] += 1
        row[column["title", name]] += 2 if space else 1
        if space:
            row[column["space"]] += 1
        rows.append(row)
        values.append(gap)
    # (the titles' own spacing averages nothing; the letters' left and right
    # spaces balance as the source's do)
    rows.append(10 * np.array([1.0 if isinstance(key, tuple) and key[0] == "title" else 0.0 for key in column]))
    values.append(0)
    row = np.zeros(len(column))
    balance = 0
    for c in characters:
        name, x_min, x_max = ink(font, c)
        row[column["left", c]], row[column["right", c]] = 1, -1
        balance += x_min - (font["hmtx"][name][0] - x_max)
    rows.append(10 * row)
    values.append(10 * balance)
    solution, *_ = np.linalg.lstsq(np.array(rows), np.array(values), rcond=None)
    residuals = {}
    for (name, a, b, space, gap), row in zip(observations, rows):
        if not space:
            residuals.setdefault(a + b, []).append(gap - row @ solution)
    kerning = {pair: round(float(np.median(r))) for pair, r in sorted(residuals.items()) if abs(np.median(r)) >= 10}
    spacing = {c: (round(float(solution[column["left", c]])), round(float(solution[column["right", c]])))
               for c in characters}
    print("SPACE =", round(float(solution[column["space"]])))
    print("SPACING =", spacing)
    print("KERNING =", kerning)


if __name__ == "__main__":
    if sys.argv[1:] == ["--measure"]:
        measure()
    else:
        print(build(Path(sys.argv[1]) if len(sys.argv) > 1 else OUTPUT))
