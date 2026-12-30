"""Achievements earned in the game and sent as badges (port/linux/game/
achievements_rules.h): Halo 2 earns them only on MCC's files, with sending
on, signed in, in a game that counts; each earned one waits in the queue
until the services take it, once, and the queue survives its file."""
import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
XBOX, MCC = 1, 2


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("achievements_rules") / "achievements_rules_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(GAME),
		str(ROOT / "tools/tests/achievements_rules_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *args):
	return subprocess.run([str(program), *map(str, args)], capture_output=True, text=True, check=True).stdout


@pytest.mark.parametrize("title, files, sending, signed_in, not_counted, may", [
	(2, MCC, 1, 1, 0, 1),
	# (the Xbox game had none)
	(2, XBOX, 1, 1, 0, 0),
	(2, MCC, 0, 1, 0, 0),
	(2, MCC, 1, 0, 0, 0),
	(2, MCC, 1, 1, 1, 0),
	# (Halo 1 and Halo 3 are not this sender's)
	(1, MCC, 1, 1, 0, 0),
	(3, 0, 1, 1, 0, 0),
])
def test_who_may_earn(program, title, files, sending, signed_in, not_counted, may):
	assert int(run(program, "may", title, files, sending, signed_in, not_counted)) == may


def test_queue_reports_each_once(program):
	lines = run(program, "queue", 5, 9, 5, 0, 12).splitlines()
	assert lines[:5] == ["add 1", "add 1", "add 0", "add 0", "add 1"]
	report = json.loads(lines[5].split(" ", 1)[1])
	assert report == {"title": "halo2", "file_set": "mcc",
		"earned": [{"id": 5, "at": 1002}, {"id": 9, "at": 1003}, {"id": 12, "at": 1006}]}
	assert lines[6] == "read 3 of 3"
	assert lines[7:] == ["left 0", "report none"]


def test_a_big_queue_is_sent_in_parts(program):
	ids = list(range(1, 41))
	lines = run(program, "queue", *ids).splitlines()
	first = json.loads(lines[len(ids)].split(" ", 1)[1])
	assert [e["id"] for e in first["earned"]] == ids[:32]
	assert lines[-2] == "left 8"
	assert [e["id"] for e in json.loads(lines[-1].split(" ", 1)[1])["earned"]] == ids[32:]


def test_a_full_queue_keeps_the_oldest(program):
	count, first = map(int, run(program, "full").split())
	assert count == 256 and first == 1


def test_a_damaged_file_is_read_as_far_as_it_goes(program):
	assert int(run(program, "read", "2 5 100\nnonsense\n2 6 101\n2 x 1\n")) == 2
