"""Tests a Halo 2 or Halo 3 report line's "carnage" member
(port/linux/game/halo2/title_report.c) through
port/linux/tests/title_report_test.c: what the site's POST /v1/report and
/v1/client_report take (the list server's title_reports.py): Halo 2's own
24 medals by report keys, its best spree, head shots and seconds alive;
Halo 3's medals by the map's names; JSON that parses, or nothing at all
when it does not fit.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCES = [ROOT / "port" / "linux" / "tests" / "title_report_test.c",
           ROOT / "port" / "linux" / "game" / "halo2" / "title_report.c",
           ROOT / "port" / "linux" / "game" / "halo2" / "h2_medals_protocol.c"]
# the site's rule for a medal's key (list_server.py MEDAL_KEY)
KEY = re.compile(r"^[a-z][a-z0-9_]{0,31}\Z")


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    harness = tmp_path_factory.mktemp("title_report") / "title_report_test"
    subprocess.run([cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-o", str(harness), *map(str, SOURCES)],
                   check=True)
    result = subprocess.run([str(harness)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "FAIL" not in result.stdout, result.stdout
    return result.stdout.splitlines()


def cases(lines):
    found = {}
    for line in lines:
        if line.startswith("case "):
            _, name, body = line.split(" ", 2)
            found[name] = json.loads(body)["carnage"]
    return found


def test_halo2_line(output):
    found = cases(output)
    assert found["h2_none"] == {"set": "halo2", "medals": {}, "best_spree": 0, "head_shots": 0, "alive": 0}
    assert found["h2_some"] == {"set": "halo2", "medals": {"multiple_kill_2": 2, "sniper_kill": 1, "kills_in_a_row_5": 1},
                                "best_spree": 6, "head_shots": 2, "alive": 245}
    # (every one of the 24, each at the record's most)
    assert len(found["h2_all"]["medals"]) == 24
    assert set(found["h2_all"]["medals"].values()) == {255}


def test_halo2_extra_medals(output):
    # (our extras after Halo 2's 24, in the same "medals" map)
    found = cases(output)
    assert found["h2_extras"]["medals"] == {"multiple_kill_2": 2, "sniper_kill": 1, "kills_in_a_row_5": 1,
                                            "killjoy": 1, "kill_from_the_grave": 2}
    assert list(found["h2_extras"]["medals"])[-2:] == ["killjoy", "kill_from_the_grave"]
    extras = [line.split(" ", 1)[1] for line in output if line.startswith("extra ")]
    keys = [line.split(" ", 1)[1] for line in output if line.startswith("key ")]
    assert extras == ["killjoy", "kill_from_the_grave"]
    assert all(KEY.match(key) for key in extras) and not set(extras) & set(keys)
    # (no more than the eight spare slots of the original's record)
    assert len(extras) <= 8
    assert "extra-past []" in output


def test_halo2_keys(output):
    keys = [line.split(" ", 1)[1] for line in output if line.startswith("key ")]
    assert len(keys) == 24 and len(set(keys)) == 24
    assert all(KEY.match(key) for key in keys)
    # (the postgame report's order: chains, kinds, sprees, objectives)
    assert keys[:2] == ["multiple_kill_2", "multiple_kill_3"] and keys[-1] == "bomb_defused"
    assert "key-past []" in output


def test_halo3_line(output):
    found = cases(output)
    # (a count of 0 and names of no key left out, a name said twice its
    # first, a count past 999 cut there)
    assert found["h3_some"] == {"set": "halo3", "medals": {"double_kill": 3, "triple_kill": 1, "lives": 1,
                                                           "steaktacular": 999,
                                                           "thisnamehasspacesandrunsonfarpas": 1}}
    assert found["h3_none"] == {"set": "halo3", "medals": {}}
    assert all(KEY.match(key) for key in found["h3_some"]["medals"])


def test_halo3_keys(output):
    assert "h3key 1 [killjoy]" in output
    assert "h3key 0 []" in output
    assert "h3key 1 [lives]" in output


def test_too_small_is_nothing(output):
    # (a member cut short is no JSON: none is written)
    assert "empty h2_small" in output and "empty h3_small" in output
