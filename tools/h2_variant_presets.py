#!/usr/bin/env python3
"""Halo 2's built-in game variants, read from a mainmenu.map.

    h2_variant_presets.py MAINMENU_MAP [--defaults]

Halo 2 builds its built-in variants from the main menu's game variant
settings tag (goof), not from its code's defaults alone. Kirk's decomp:
ui_game_variant_build_default @0x1489b5
(menus_and_screens/ui_definition.cpp:95) lays the tag's per-game-type
defaults over variant_defaults_initialize's, and
game_variant_settings_add_presets @0x149f88
(game_rules/game_variant_presets.cpp:17) lays each preset's settings over
those. This prints each preset with the settings it changes, by the setting
tags' names (the layouts are game_variant_settings.h and
game_variant_presets.h). --defaults also prints each game type's defaults.
The map is opened read-only; nothing is written.
"""

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from h2_damage_table import Cache  # noqa: E402

# the default sets' order (the saved file types, game_variant_settings.h)
ENGINES = ["slayer", "king", "(2)", "oddball", "juggernaut", "(5)", "ctf", "assault", "territories"]
DEFAULTS = ["slayer", "oddball", "juggernaut", "king", "ctf", "assault", "territories"]


def settings_names(c, goof):
    """setting index: the setting tag's short name"""
    names = {}
    count, categories = c.block(goof + 0x18)
    for k in range(count):
        n, refs = c.block(categories + 0x18 * k + 8)
        for r in range(n):
            t = c.reference(refs + 8 * r)
            if t is not None:
                names[c.r32(c.tag(t).address)] = c.name(t).split("\\")[-1]
    return names


def pairs(c, block, names):
    n, at = c.block(block)
    return ["%s %d" % (names.get(c.r32(at + 8 * k), "#%d" % c.r32(at + 8 * k)), c.r32(at + 8 * k + 4))
            for k in range(n)]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("map")
    ap.add_argument("--defaults", action="store_true", help="also print each game type's defaults")
    a = ap.parse_args()
    c = Cache(a.map)
    goof = next(c.tags_of("goof"), None)
    if goof is None:
        sys.exit("%s: no game variant settings tag" % a.map)
    names = settings_names(c, goof.address)
    print("%s: %s map, build %s, %s" % (a.map, c.kind, c.build or "-", c.name(goof.index)))
    if a.defaults:
        for k, engine in enumerate(ENGINES):
            got = pairs(c, goof.address + 0x30 + 0x14 * k + 8, names)
            if got:
                print("defaults %s: %s" % (engine, ", ".join(got)))
    count, presets = c.block(goof.address + 0x28)
    for k in range(count):
        p = presets + 0x14 * k
        index = c.r32(p + 4)
        kind = DEFAULTS[index] if index < len(DEFAULTS) else "#%d" % index
        print("preset %d %s (%s): %s" % (k, c.string(c.r32(p)), kind,
              ", ".join(pairs(c, p + 8, names)) or "the defaults"))


if __name__ == "__main__":
    main()
