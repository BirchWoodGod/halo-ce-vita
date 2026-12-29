# SPDX-FileCopyrightText: 2026 The Chupathingy contributors
# SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
# SPDX-License-Identifier: GPL-3.0-or-later
"""The titles are one table: titles.h's numbers and keys are the registry's
(docs/delta/registry.json, "titles"), which is what the site and a node
read. A number is never reused and never moves, a title the game knows is
in the registry under the same key, and a registry row the game doesn't
know yet says it is reserved.

Reads the two files; needs no compiler."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEADER = (ROOT / "port" / "linux" / "include" / "titles.h").read_text(encoding="utf-8")
REGISTRY = json.loads((ROOT / "docs" / "delta" / "registry.json").read_text(encoding="utf-8"))["titles"]["rows"]


def header_numbers():
    """{number: "HALO2"} from the enum"""
    return {int(number): name for name, number in re.findall(r"^\tTITLE_([A-Z0-9]+) = (\d+),", HEADER, re.M)}


def header_keys():
    """the keys of titles_row's table, in its order (the title numbers)"""
    table = re.search(r"rows\[NUMBER_OF_TITLES\] =\s*\{(.*?)\n\t\};", HEADER, re.S).group(1)
    return re.findall(r'^\t\t\{ "([a-z0-9]+)",', table, re.M)


def test_the_header_is_whole():
    numbers = header_numbers()
    assert sorted(numbers) == list(range(len(numbers))), "the titles' numbers run from 0 with no gap"
    assert len(header_keys()) == len(numbers), "one row of names for each title"
    assert [name.lower() for _, name in sorted(numbers.items())] == header_keys(), "a title's key is its name in the enum"


def test_the_registry_has_every_title_of_the_game():
    registry = {row["value"]: row["key"] for row in REGISTRY}
    assert len(registry) == len(REGISTRY), "a number used twice"
    assert len(set(registry.values())) == len(REGISTRY), "a key used twice"
    for number, key in enumerate(header_keys()):
        assert registry.get(number) == key, f"title {number} is {key} in titles.h"


def test_a_title_only_in_the_registry_is_reserved():
    known = len(header_keys())
    for row in REGISTRY:
        if row["value"] >= known:
            assert "reserved" in row["meaning"], f"{row['key']} is not in titles.h yet: its row says reserved"
