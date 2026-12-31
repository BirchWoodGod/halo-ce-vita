"""Tests a Halo 2 or Halo 3 game's full results document
(port/linux/game/halo2/title_results.c, docs/delta/title-results.md)
through port/linux/tests/title_results_test.c: JSON that parses, with every
part the services keep (the game, its variant, teams, machines, each
player's statistics, medals, weapons and versus, the events with where they
were), names escaped, positions always numbers, events past the room
dropped and counted, and Halo 3's own members (medal slots, a weapon's
damage reporting type, the VIP and juggernaut holders) written only when a
game has them, and its sampled positions (rows as the events batch's,
thinned evenly past their room) only when it has some, and a verified
player's home network (none for a player without a card).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCES = [ROOT / "port" / "linux" / "tests" / "title_results_test.c",
           ROOT / "port" / "linux" / "game" / "halo2" / "title_results.c"]
REGISTRY = ROOT / "docs" / "delta" / "registry.json"


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


@pytest.fixture(scope="module")
def cases(tmp_path_factory):
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    harness = tmp_path_factory.mktemp("title_results") / "title_results_test"
    subprocess.run([cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-o", str(harness), *map(str, SOURCES)],
                   check=True)
    result = subprocess.run([str(harness)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "FAIL" not in result.stdout, result.stdout
    found, name, lines = {}, None, []
    for line in result.stdout.splitlines():
        if line.startswith("case "):
            if name:
                found[name] = json.loads("\n".join(lines))
            _, name, rest = line.split(" ", 2)
            lines = [rest]
        elif name:
            lines.append(line)
    if name:
        found[name] = json.loads("\n".join(lines))
    return found


def test_full_document(cases):
    doc = cases["full"]
    assert (doc["version"], doc["title"]) == (1, "halo2")
    assert doc["server"] == {"name": "Halo 2 [D]", "build": "0.9.3a", "platform": "linux-x64-server"}
    game = doc["game"]
    assert (game["id"], game["map"], game["gametype"], game["playlist"], game["engine"]) == \
        ("0123456789abcdef0123456789abcdef", "lockout", "Slayer", "slayer", 2)
    assert (game["started"], game["ended"], game["end_reason"], game["bots"]) == (1000, 1300, "score", True)
    assert game["variant"] == {"score_to_win": 25}
    assert doc["machines"] == [{"machine": 0, "host": True, "initial_host": True, "connected": True, "bot": False}]
    walter, bot = doc["players"]
    assert walter["name"] == 'Walter "W" \\'
    assert bot["bot"] is True and walter["bot"] is False
    # (a count said twice adds up)
    assert walter["statistics"] == {"kills": 3, "games_played": 1, "most_kills_in_a_row": 3}
    assert walter["medals"] == {"multiple_kill_2": 2}
    assert walter["weapons"] == [{"weapon": "objects\\weapons\\rifle\\battle_rifle", "kills": 3, "deaths": 0, "betrayals": 0,
                                  "suicides": 0, "headshots": 2, "shots_fired": 36, "shots_hit": 20}]
    assert walter["versus"] == {"killed": [0, 3], "killed_by": [0, 1]}
    assert bot["versus"] == {"killed": [1, 0], "killed_by": [3, 0]}
    assert doc["weapons"] == ["objects\\weapons\\rifle\\battle_rifle"]
    kill, holder = doc["events"]
    assert kill == {"t": 12.5, "kind": "kill", "killer": 0, "victim": 1, "weapon": 0, "killer_pos": [1.0, 0.0, 0.0],
                    "victim_pos": [0.0, 0.0, -2.5], "headshot": True}
    # (a position that is not a number is sent as 0)
    assert holder["kind"] == "holder" and holder["objective"] == "hill" and holder["pos"] == [0.0, 0.0, 0.0]
    assert doc["limits"] == {"events": 4000, "dropped": 0}


def test_events_past_room(cases):
    doc = cases["full_events"]
    assert len(doc["events"]) == 4000
    assert doc["limits"]["dropped"] == 5


def test_own_result(cases):
    own, full = cases["own"], cases["full"]
    assert own["version"] == 1 and own["kind"] == "own" and own["title"] == full["title"]
    assert own["reporter"] == {"slots": [1]}
    assert own["game"]["map"] == full["game"]["map"] and own["game"]["ended"] == full["game"]["ended"]
    # (the scoreboard alone, every line the host's has, nothing more)
    keys = {"slot", "name", "team", "bot", "quit", "place", "score", "kills", "deaths", "assists", "betrayals",
            "suicides"}
    assert [set(player) for player in own["players"]] == [keys] * len(full["players"])
    for mine, host in zip(own["players"], full["players"]):
        assert {key: mine[key] for key in keys - {"slot"}} == {key: host[key] for key in keys - {"slot"}}
    assert [{"team": t["team"], "place": t["place"], "score": t["score"]} for t in full["teams"]] == own["teams"]
    assert not {"events", "machines", "weapons", "server", "positions"} & set(own)


def test_halo3_members(cases):
    doc = cases["halo3"]
    assert doc["title"] == "halo3"
    spartan = doc["players"][0]
    assert spartan["medal_slots"] == {"multiple_kill_2": 1, "sniper_kill": 2}
    sniper, other = spartan["weapons"]
    assert sniper["weapon"] == "h3\\sniper_rifle" and sniper["damage_type"] == 14
    # (a weapon without a damage reporting type has no member)
    assert other["weapon"] == "globals" and "damage_type" not in other
    assert [event["objective"] for event in doc["events"]] == ["vip", "juggernaut"]


def test_halo3_positions(cases):
    doc = cases["halo3"]
    # (rows as the events batch's [t, player, x, y, z]; not a number: 0)
    assert doc["positions"] == [[2.0, 0, 1.5, -2.25, 3.0], [4.0, 0, 1.5, 0.0, 3.0]]
    assert doc["limits"] == {"events": 4000, "dropped": 0, "positions": 16000, "positions_seconds": 2,
                             "positions_dropped": 0}


def test_halo3_positions_past_room(cases):
    doc = cases["halo3_positions"]
    rows = doc["positions"]
    limits = doc["limits"]
    assert limits["positions_seconds"] == 4
    assert len(rows) + limits["positions_dropped"] == 16002
    assert len(rows) <= 16000
    # (each player keeps every other sample, from the start to the end)
    for slot in (0, 1):
        own = [row for row in rows if row[1] == slot]
        assert len(own) == 4001
        assert own[0][0] == 0.0 and own[-1][0] == 16000.0
        assert all(b[0] - a[0] == 4.0 for a, b in zip(own, own[1:]))


def test_halo3_home(cases):
    spartan, bot = cases["halo3"]["players"]
    assert spartan["home"] == "chupathingy.org"
    assert "home" not in bot


def test_halo2_has_no_halo3_members(cases):
    doc = cases["full"]
    assert "positions" not in doc
    for player in doc["players"]:
        assert "home" not in player
        assert "medal_slots" not in player
        assert all("damage_type" not in weapon for weapon in player["weapons"])


def test_registered():
    registry = json.loads(REGISTRY.read_text())
    versions = {(entry["title"], entry["version"]) for entry in registry["title_results"]}
    assert ("halo2", 1) in versions and ("halo3", 1) in versions
