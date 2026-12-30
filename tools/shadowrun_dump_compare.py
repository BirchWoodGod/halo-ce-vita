#!/usr/bin/env python3
"""Compare two machines' Shadowrun map dumps: do they hold the same tags?

Each machine runs with HALO_SHADOWRUN_DUMP=tags (the Xbox's
[shadowrun] dump = "tags"), and HALO_SHADOWRUN_CLASHES=1 (clashes = "1")
for the clash lists, then loads the maps. Its debug.txt then has, for each
Shadowrun map, a line a tag ("srtag|group|path|hash"), one for the map
("srmap|scenario|tags|hash"), the merge's clashes ("clash|...") and, with
"fields:<text>", a line a field ("srfield|group|path|place|value"):
port/common/modes/shadowrun/game/shadowrun_content.c.

    tools/shadowrun_dump_compare.py A/debug.txt B/debug.txt [more A=B pairs]

or with folders: every debug.txt under A compared with B's by map. It says
for each map seen on both sides whether every tag is the same, at the same
index, and where not, which tags (and fields and clashes, when dumped)
differ. A network game names tags by index, so the order is compared too.
The tags a machine adds of its own after the merge (the desktop's menus)
never travel and are set aside, as are widget definitions (DeLa) its menus
change in place. Exit 0 when
every map is the same on both sides, 1 when one differs.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""

import os
import re
import sys

LINE = re.compile(r"(srtag|srfield|srmap|clash)\|(.*?)\s*$")
# (a log's line said again at once is collapsed: the Xbox's and the desktop's
# "(the line "..." was said n more times)", its text cut short with "...",
# and the desktop's "last line repeated n times")
REPEAT = re.compile(r'\(the line "(.*)" was said (\d+) more times?\)')
LAST = re.compile(r"last line repeated (\d+) times")


def local(key):
    """a machine's own interface tag, which never travels: a widget
    definition (DeLa), changed in place by the desktop's menus"""
    return key[0] == "DeLa"


def map_key(scenario):
    name = scenario.replace("/", "\\").split("\\")[-1]
    return name.split("@")[0].lower()


def fresh():
    return {"tags": {}, "order": [], "hashes": [], "fields": {}, "clashes": []}


def repeat_tag(target, text, times):
    """a log's collapsed repeats of a tag's line ("srtag|..." text, perhaps cut
    short with "..."): the copies go after its last one"""
    prefix = text[:-3] if text.endswith("...") else text
    for index in range(len(target["order"]) - 1, -1, -1):
        key, value = target["order"][index], target["hashes"][index]
        line = "srtag|%s|%s|%s" % (key[0], key[1], value)
        if line == prefix or (prefix != text and line.startswith(prefix)):
            target["order"][index + 1:index + 1] = [key] * times
            target["hashes"][index + 1:index + 1] = [value] * times
            return True
    return False


def read(paths):
    """{map: {"tags": {(group, path): hash}, "order": [...], "fields": {...},
    "clashes": [...], "count": n, "hash": h}} from debug.txt files; the log
    collapses a line said again at once, so those are counted back in"""
    maps = {}
    for path in paths:
        pending = fresh()
        closed = None
        previous = None
        with open(path, "r", encoding="latin-1") as file:
            for text in file:
                repeated = REPEAT.search(text)
                if repeated:
                    inner = repeated.group(1)
                    at = inner.find("srtag|")
                    if at >= 0:
                        times = int(repeated.group(2))
                        if not repeat_tag(pending, inner[at:], times) and closed:
                            repeat_tag(closed, inner[at:], times)
                    continue
                last = LAST.search(text)
                if last:
                    if previous and previous[0] == "srtag":
                        repeat_tag(pending, "srtag|" + "|".join(previous[1][:3]), int(last.group(1)))
                    continue
                found = LINE.search(text)
                if not found:
                    continue
                kind, rest = found.group(1), found.group(2).split("|")
                previous = (kind, rest)
                if kind == "srtag" and len(rest) >= 3:
                    key = (rest[0], rest[1])
                    pending["tags"][key] = rest[2]
                    pending["order"].append(key)
                    pending["hashes"].append(rest[2])
                elif kind == "srfield" and len(rest) >= 4:
                    pending["fields"][(rest[0], rest[1], rest[2])] = "|".join(rest[3:])
                elif kind == "clash":
                    pending["clashes"].append("|".join(rest))
                elif kind == "srmap" and len(rest) >= 3:
                    pending["count"] = int(rest[1])
                    pending["hash"] = rest[2]
                    pending["shared"] = int(rest[3]) if len(rest) >= 4 else None
                    maps[map_key(rest[0])] = pending
                    closed = pending
                    pending = fresh()
    return maps


def files(where):
    if os.path.isdir(where):
        return [os.path.join(folder, name) for folder, _, names in os.walk(where) for name in names
                if name.lower().endswith("debug.txt")]
    return [where]


def compare(name, a, b, out):
    same = True
    notes = []
    shared = {}
    own = {}
    for side, dump in (("A", a), ("B", b)):
        entries = list(zip(dump["order"], dump["hashes"]))
        end = dump["shared"] if dump.get("shared") else len(entries)
        shared[side] = [(index, key, value) for index, (key, value) in enumerate(entries[:end])]
        own[side] = entries[end:]
    for side, dump in (("A", a), ("B", b)):
        if dump.get("count") is not None and dump["count"] != len(dump["order"]):
            same = False
            notes.append("    %s: the log has %d of the map's %d tags (lines lost)" % (side, len(dump["order"]), dump["count"]))
    pairs = list(zip(shared["A"], shared["B"]))
    moved = [(x, y) for x, y in pairs if x[1] == y[1] and x[0] != y[0]]
    other = [(x, y) for x, y in pairs if x[1] != y[1]]
    differ = [(x, y) for x, y in pairs if x[1] == y[1] and x[2] != y[2] and not local(x[1])]
    widgets = [(x, y) for x, y in pairs if x[1] == y[1] and x[2] != y[2] and local(x[1])]
    if len(shared["A"]) != len(shared["B"]) or moved or other or differ:
        same = False
    out.append("%-16s %s  shared tags %d / %d, each at the same index%s; this machine's own after them %d / %d" % (
        name, "SAME" if same else "DIFFERENT", len(shared["A"]), len(shared["B"]),
        "" if not (moved or other) else " NOT", len(own["A"]), len(own["B"])))
    if widgets:
        out.append("    (%d widget definitions changed in place by a machine's own menus, set aside)" % len(widgets))
    out.extend(notes)
    if moved:
        out.append("    %d shared tags at other indices, first %s %s at %d / %d" % (
            len(moved), moved[0][0][1][0], moved[0][0][1][1], moved[0][0][0], moved[0][1][0]))
    for x, y in other[:20]:
        out.append("    index %d / %d: %s %s / %s %s" % (x[0], y[0], x[1][0], x[1][1], y[1][0], y[1][1]))
    if len(other) > 20:
        out.append("    ... %d more" % (len(other) - 20))
    if len(shared["A"]) != len(shared["B"]):
        longer, side = (shared["A"], "A") if len(shared["A"]) > len(shared["B"]) else (shared["B"], "B")
        for index, key, _ in longer[len(pairs):][:20]:
            out.append("    only in %s: %s %s (index %d)" % (side, key[0], key[1], index))
    for x, y in differ:
        out.append("    differs:   %s %s (%s / %s)" % (x[1][0], x[1][1], x[2], y[2]))
    fields_a, fields_b = a["fields"], b["fields"]
    for key in sorted(set(fields_a) | set(fields_b)):
        if fields_a.get(key) != fields_b.get(key) and not local((key[0], key[1])):
            out.append("      field %s %s %s: %s / %s" % (key[0], key[1], key[2], fields_a.get(key, "-"),
                                                        fields_b.get(key, "-")))
    if a["clashes"] or b["clashes"]:
        clashes_a, clashes_b = set(a["clashes"]), set(b["clashes"])
        if clashes_a != clashes_b:
            same = False
            out.append("    clashes %d / %d, %d only in A, %d only in B" % (
                len(a["clashes"]), len(b["clashes"]), len(clashes_a - clashes_b), len(clashes_b - clashes_a)))
            for line in sorted(clashes_a - clashes_b)[:40]:
                out.append("      A: " + line)
            for line in sorted(clashes_b - clashes_a)[:40]:
                out.append("      B: " + line)
    return same


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    a = read([path for where in argv[0::2] for path in files(where)])
    b = read([path for where in argv[1::2] for path in files(where)])
    out = []
    every = True
    for name in sorted(set(a) & set(b)):
        every = compare(name, a[name], b[name], out) and every
    for name in sorted(set(a) ^ set(b)):
        out.append("%-16s only dumped by %s" % (name, "A" if name in a else "B"))
    print("\n".join(out))
    print("every map the same on both sides" if every and set(a) & set(b) else "NOT the same")
    return 0 if every and set(a) & set(b) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
