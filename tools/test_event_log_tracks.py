"""Delta Stats' tracks for the site's game viewer (port/linux/src/event_log.c;
docs/delta/stats.md, "The batch"): each living player's place and facing at
network.events_tracks' interval, kept apart from the events, thinned evenly
when full (every other row of each player, the interval doubled), and a
batch without tracks exactly as before (neither member).

Needs a C compiler; no game, no network.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""

import json
import shutil
import subprocess
from collections import Counter
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
MOST = 60000


def compiler():
    for name in ("cc", "clang", "gcc"):
        if shutil.which(name):
            return name
    pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    built = tmp_path_factory.mktemp("event_log_tracks") / "event_log_tracks_test"
    subprocess.run([compiler(), "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
                    str(ROOT / "tools/tests/event_log_tracks_test.c"), str(SRC / "event_log.c"), "-lm",
                    "-o", str(built)], check=True)
    return built


def batch(program, milliseconds, players, rows):
    return json.loads(subprocess.run([str(program), str(milliseconds), str(players), str(rows)],
                                     capture_output=True, text=True, check=True).stdout)


def test_no_tracks_asked_for_no_members(program):
    document = batch(program, 0, 4, 10)
    assert "tracks" not in document and "tracks" not in document["limits"]


def test_rows_at_the_interval_with_facing(program):
    document = batch(program, 500, 2, 3)
    assert document["tracks"] == [
        [0.0, 0, 0.0, 0.0, 1.0, 90], [0.0, 1, 0.0, 1.0, 1.0, 270],
        [0.5, 0, 1.0, 0.0, 1.0, 90], [0.5, 1, 1.0, 1.0, 1.0, 270],
        [1.0, 0, 2.0, 0.0, 1.0, 90], [1.0, 1, 2.0, 1.0, 1.0, 270]]
    assert document["limits"]["tracks"] == {"rows": 6, "most": MOST, "seconds": 0.5, "dropped": 0}


def test_full_thins_each_player_evenly_to_the_end(program):
    players, rows = 16, 4000
    document = batch(program, 500, players, rows)
    tracks, limits = document["tracks"], document["limits"]["tracks"]
    assert len(tracks) == limits["rows"] <= MOST
    assert limits["seconds"] == 1.0 and limits["dropped"] > 0
    per_player = Counter(row[1] for row in tracks)
    assert len(set(per_player.values())) == 1 and len(per_player) == players
    # (every player is covered from the start to the last row)
    last = max(row[0] for row in tracks)
    for player in range(players):
        times = [row[0] for row in tracks if row[1] == player]
        assert times[0] == 0.0 and times[-1] == last
