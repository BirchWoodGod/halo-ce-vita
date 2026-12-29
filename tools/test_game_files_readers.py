"""The game files' JSON readers (port/linux/src/game_files_readers.h; the
formats: docs/delta/services.md, "The JSON kinds"): network settings with a
playlist's over the title's, playlists' names and lines, game sets and ban
texts. A file reads whole or not at all: anything wrong in it and every
answer is the built-in one, as with no file; a member a reader doesn't
know is passed over.

Needs a C compiler; no game, no network.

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
SRC = ROOT / "port" / "linux" / "src"
DEFAULTS = {"events_positions": 2, "base_search_time": 240000, "latency_offset": -50}


def compiler():
    for name in ("cc", "clang", "gcc"):
        if shutil.which(name):
            return name
    pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    built = tmp_path_factory.mktemp("game_files_readers") / "game_files_readers_test"
    subprocess.run([compiler(), "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
                    str(ROOT / "tools/tests/game_files_readers_test.c"), "-o", str(built)], check=True)
    return built


@pytest.fixture
def run(program, tmp_path):
    def run(kind, document, argument):
        path = tmp_path / "file.json"
        path.write_bytes(document if isinstance(document, bytes) else
                         (document if isinstance(document, str) else json.dumps(document, ensure_ascii=False)).encode())
        return subprocess.run([str(program), kind, str(path), str(argument)], capture_output=True, text=True,
                              check=True).stdout.split("\n")
    return run


def network(run, document, playlist=""):
    lines = run("network", document, playlist)
    values = dict((line.split()[0], int(line.split()[1])) for line in lines[:3])
    return values, lines[3] == "read 1"


# ---------- network.json

NETWORK = {"version": 1, "settings": {"events_positions": 4, "latency_offset": -200},
           "playlists": {"team_slayer": {"events_positions": 10, "base_search_time": 60000},
                         "rumble": {"latency_offset": 300}}}


def test_network_title_settings_then_the_playlists(run):
    assert network(run, NETWORK) == ({"events_positions": 4, "base_search_time": 240000, "latency_offset": -200}, True)
    assert network(run, NETWORK, "team_slayer") == (
        {"events_positions": 10, "base_search_time": 60000, "latency_offset": -200}, True)
    assert network(run, NETWORK, "rumble")[0]["latency_offset"] == 300
    # (a playlist the file doesn't name: the title's)
    assert network(run, NETWORK, "doubles")[0] == network(run, NETWORK)[0]


def test_network_passes_over_what_it_does_not_know(run):
    document = {"version": 1, "later": {"a": [1, 2, {"b": "c"}]},
                "settings": {"not_a_setting_here": "text", "events_positions": 6, "another": [1, 2]}}
    assert network(run, document) == ({**DEFAULTS, "events_positions": 6}, True)
    assert network(run, {"version": 1}) == (DEFAULTS, True)


@pytest.mark.parametrize("document", [
    # (out of range, here or in another playlist's: the file doesn't read)
    {"version": 1, "settings": {"events_positions": 61}},
    {"version": 1, "settings": {"latency_offset": -1001}},
    {"version": 1, "settings": {}, "playlists": {"rumble": {"events_positions": 99}}},
    # (not a whole number)
    {"version": 1, "settings": {"events_positions": 2.5}},
    {"version": 1, "settings": {"events_positions": "2"}},
    # (another version, none, or not an object)
    {"version": 2, "settings": {"events_positions": 4}},
    {"settings": {"events_positions": 4}},
    [1, 2],
    # (a playlist ID that isn't one, or named twice)
    {"version": 1, "playlists": {"Team Slayer": {}}},
    '{"version": 1, "playlists": {"rumble": {}, "rumble": {"events_positions": 4}}}',
    # (a setting twice)
    '{"version": 1, "settings": {"events_positions": 4, "events_positions": 5}}',
    # (something after the object, or cut short)
    '{"version": 1, "settings": {"events_positions": 4}} x',
    '{"version": 1, "settings": {"events_positions": 4}',
    b"",
])
def test_network_that_does_not_read_is_the_built_in_values(run, document):
    assert network(run, document, "rumble") == (DEFAULTS, False)


# ---------- playlists.json

PLAYLISTS = {"version": 1, "playlists": [
    {"id": "team_slayer", "name": "Team Slayer", "description": "Four on four.", "later": {"x": 1}},
    {"id": "rumble", "name": "Rumble Pit"},
    {"id": "big_team", "name": "Gran equipo", "description": "Ocho contra ocho, en español."},
]}


def test_playlist_names_and_lines(run):
    assert run("playlist", PLAYLISTS, "team_slayer")[:3] == ["read 1", "Team Slayer", "Four on four."]
    assert run("playlist", PLAYLISTS, "rumble")[:3] == ["read 1", "Rumble Pit", ""]
    assert run("playlist", PLAYLISTS, "big_team")[:3] == ["read 1", "Gran equipo", "Ocho contra ocho, en español."]
    assert run("playlist", PLAYLISTS, "doubles")[:3] == ["read 0", "", ""]


@pytest.mark.parametrize("playlists", [
    [{"id": "rumble", "name": "A"}, {"id": "rumble", "name": "B"}],
    [{"id": "rumble", "name": ""}],
    [{"id": "rumble"}],
    [{"name": "Rumble"}],
    [{"id": "rumble", "name": "Two\nlines"}],
    [{"id": "rumble", "name": "x" * 48}],
    [{"id": "Rumble", "name": "Rumble"}],
])
def test_playlists_that_do_not_read(run, playlists):
    assert run("playlist", {"version": 1, "playlists": playlists}, "rumble")[:3] == ["read 0", "", ""]


def test_playlists_most(run):
    many = [{"id": f"p{index}", "name": f"P {index}"} for index in range(64)]
    assert run("playlist", {"version": 1, "playlists": many}, "p63")[:2] == ["read 1", "P 63"]
    many.append({"id": "p64", "name": "P 64"})
    assert run("playlist", {"version": 1, "playlists": many}, "p0")[0] == "read 0"


# ---------- game_sets.json

GAME_SETS = {"version": 1, "game_sets": [
    {"id": "team_slayer", "entries": [{"map": "lockout", "variant": "Team Slayer", "weight": 3},
                                      {"map": "midship", "variant": "Team Slayer"}]},
    {"id": "ctf", "entries": [{"map": "beavercreek", "variant": "CTF", "later": True}]},
]}


def test_game_sets(run):
    assert run("game_set", GAME_SETS, "team_slayer")[:3] == ["read 1", "lockout Team Slayer 3", "midship Team Slayer 1"]
    assert run("game_set", GAME_SETS, "ctf")[:2] == ["read 1", "beavercreek CTF 1"]
    assert run("game_set", GAME_SETS, "oddball")[:2] == ["read 0", ""]


@pytest.mark.parametrize("game_sets", [
    [{"id": "ctf", "entries": []}],
    [{"id": "ctf", "entries": [{"map": "beavercreek"}]}],
    [{"id": "ctf", "entries": [{"map": "beavercreek", "variant": "CTF", "weight": 0}]}],
    [{"id": "ctf", "entries": [{"map": "beavercreek", "variant": "CTF", "weight": 1001}]}],
    [{"id": "ctf", "entries": [{"map": "beavercreek", "variant": "CTF"}] * 33}],
    [{"id": "ctf", "entries": [{"map": "a", "variant": "b"}]}, {"id": "ctf", "entries": [{"map": "a", "variant": "b"}]}],
])
def test_game_sets_that_do_not_read(run, game_sets):
    assert run("game_set", {"version": 1, "game_sets": game_sets}, "ctf")[:2] == ["read 0", ""]


# ---------- ban_texts.json

BAN_TEXTS = {"version": 1, "texts": {"1": "Cheating.", "2": "Quitting games early.", "65535": "Last."}}


def test_ban_texts(run):
    assert run("ban_text", BAN_TEXTS, 1)[:2] == ["read 1", "Cheating."]
    assert run("ban_text", BAN_TEXTS, 65535)[:2] == ["read 1", "Last."]
    assert run("ban_text", BAN_TEXTS, 3)[:2] == ["read 0", ""]


@pytest.mark.parametrize("texts", [
    {"0": "Zero."},
    {"65536": "Past."},
    {"01": "Leading zero."},
    {"one": "Not a number."},
    {"1": ""},
    {"1": "A\tcontrol."},
])
def test_ban_texts_that_do_not_read(run, texts):
    assert run("ban_text", {"version": 1, "texts": {"2": "Two.", **texts}}, 2)[:2] == ["read 0", ""]


def test_ban_text_reason_twice(run):
    assert run("ban_text", '{"version": 1, "texts": {"1": "A.", "2": "B.", "1": "C."}}', 2)[:2] == ["read 0", ""]
