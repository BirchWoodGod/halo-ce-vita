"""A film's file (port/linux/game/film_rules.h, recorded by films.c): every
tick's actions come back whole from their change masks, a film cut short is
read no further than it goes, chunks are walked and skipped, names are
clean, and only the recorder's own films are ever pruned."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("film_rules") / "film_rules_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(GAME),
		str(ROOT / "tools/tests/film_rules_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *args):
	return subprocess.run([str(program), *map(str, args)], capture_output=True, text=True, check=True).stdout


@pytest.mark.parametrize("players", [1, 2, 8, 16, 128])
def test_every_tick_comes_back_whole(program, players):
	run(program, "round", players, 3000)


def test_films_stay_small(program):
	# (16 players, a minute: well under a raw recording's 32 bytes a player a tick)
	ticks = 30 * 60
	size = int(run(program, "round", 16, ticks))
	assert size < 16 * 32 * ticks / 2
	# (one player: about a byte a tick when still, under 12 aiming)
	assert int(run(program, "round", 1, ticks)) < 12 * ticks


def test_a_cut_film_is_refused_not_overread(program):
	length, refused = map(int, run(program, "cut").split())
	assert refused == length


def test_a_bad_player_index_is_refused(program):
	assert run(program, "bad").strip() == "-1"


def test_chunks_are_walked_and_a_cut_one_stops(program):
	lines = run(program, "chunks").splitlines()
	assert lines == ["BILD 5", "INFO 0", "end -1", "valid 0"]


@pytest.mark.parametrize("map_name, expected", [
	("levels\\test\\bloodgulch\\bloodgulch", "film-20261229-070509-bloodgulch.film"),
	("maps/Custom Map (v2)", "film-20261229-070509-custom_map__v2_.film"),
	("", "film-20261229-070509-game.film"),
	("x" * 80, "film-20261229-070509-" + "x" * 32 + ".film"),
])
def test_names(program, map_name, expected):
	assert run(program, "name", map_name).split() == [expected, "1"]


@pytest.mark.parametrize("name, recorded", [
	("film-20261229-070509-bloodgulch.film", 1),
	("my best game.film", 0),
	("film-2026122-070509-x.film", 0),
	("film-20261229-070509-x.film.part", 0),
	("saved/film-20261229-070509-x.film", 0),
])
def test_only_recorded_films_are_pruned(program, name, recorded):
	assert int(run(program, "recorded", name)) == recorded


@pytest.mark.parametrize("count, keep, pruned", [(0, 25, 0), (25, 25, 0), (30, 25, 5), (3, 0, 2)])
def test_prune_keeps_the_newest(program, count, keep, pruned):
	assert int(run(program, "prune", count, keep)) == pruned
