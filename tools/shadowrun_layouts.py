#!/usr/bin/env python3
"""Writes port/linux/game/shadowrun_layouts_data.h, the Shadowrun prototype's
multiplayer layouts for its 2005 campaign map, from
port/assets/shadowrun/missionlet_layouts.json (shadowrun_layouts.c reads
the header). Run it after changing the json:

    python3 tools/shadowrun_layouts.py          # write the header
    python3 tools/shadowrun_layouts.py --check  # exit 1 if it is out of date

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIBRARY = ROOT / "port/assets/shadowrun/missionlet_layouts.json"
OUTPUT = ROOT / "port/linux/game/shadowrun_layouts_data.h"
NAME = re.compile(r"^[a-z0-9_]{1,31}$")
MAXIMUM_STARTS = 16


def number(value):
    return f"{float(value):.2f}f"


def point(values, count, what):
    if len(values) != count or not all(isinstance(v, (int, float)) for v in values):
        sys.exit(f"{LIBRARY.name}: {what}: {count} numbers wanted, got {values!r}")
    return "{ " + ", ".join(number(v) for v in values) + " }"


def text(value):
    return json.dumps(str(value), ensure_ascii=True)


def build():
    library = json.loads(LIBRARY.read_text())
    lines = [
        "/*",
        "SHADOWRUN_LAYOUTS_DATA.H",
        "",
        "The Shadowrun prototype's multiplayer layouts for The Artifact",
        f"({library['map']}): written by tools/shadowrun_layouts.py from",
        "port/assets/shadowrun/missionlet_layouts.json; not edited by hand.",
        f"Credit: {library['credit']}.",
        "*/",
        "",
        f"#define SHADOWRUN_LAYOUTS_MAP {text(library['map'])}",
        f"#define SHADOWRUN_LAYOUTS_DEFAULT {text(library['default'])}",
        f"#define SHADOWRUN_LAYOUTS_DEFAULT_SLAYER {text(library['default_slayer'])}",
        f"#define SHADOWRUN_LAYOUTS_CREDIT {text(library['credit'])}",
        f"#define SHADOWRUN_LAYOUT_MAXIMUM_STARTS {MAXIMUM_STARTS}",
        "",
        "static struct shadowrun_layout const shadowrun_layouts[] =",
        "{",
    ]
    names = set()
    for layout in library["layouts"]:
        name = layout["name"]
        if not NAME.match(name) or name in names:
            sys.exit(f"{LIBRARY.name}: bad or repeated layout name {name!r}")
        names.add(name)
        for team in ("red", "blue"):
            if not 1 <= len(layout[team]) <= MAXIMUM_STARTS:
                sys.exit(f"{LIBRARY.name}: {name}: 1 to {MAXIMUM_STARTS} {team} starts")
        lines.append("\t{")
        if layout["kind"] not in ("artifact", "slayer"):
            sys.exit(f"{LIBRARY.name}: {name}: kind is artifact or slayer")
        lines.append(f"\t\t{text(name)}, {text(layout['title'])}, {'TRUE' if layout['kind'] == 'artifact' else 'FALSE'},")
        lines.append(f"\t\t{point(layout['pickup'], 3, name + ' pickup')},")
        lines.append(f"\t\t{point(layout['goal'], 3, name + ' goal')},")
        for team in ("red", "blue"):
            starts = layout[team]
            lines.append(f"\t\t{len(starts)},")
            lines.append("\t\t{")
            for start in starts:
                lines.append(f"\t\t\t{point(start, 4, name + ' ' + team)},")
            lines.append("\t\t},")
        lines.append("\t},")
    if library["default_slayer"] not in names:
        sys.exit(f"{LIBRARY.name}: the Slayer default {library['default_slayer']!r} is not a layout")
    if library["default"] not in names:
        sys.exit(f"{LIBRARY.name}: the default {library['default']!r} is not a layout")
    lines.append("};")
    return "\n".join(lines) + "\n"


def main():
    header = build()
    if "--check" in sys.argv:
        if not OUTPUT.exists() or OUTPUT.read_text() != header:
            print(f"{OUTPUT.relative_to(ROOT)} is out of date: run tools/shadowrun_layouts.py")
            return 1
        return 0
    OUTPUT.write_text(header)
    print(f"wrote {OUTPUT.relative_to(ROOT)} ({header.count(chr(10))} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
