"""Halo 2's betrayal boot rules (port/linux/game/halo2/h2_betrayal_rules.h),
as the Xbox game has them (Kirk's Halo 2 decomp, src/player_betrayal_limits.cpp
and src/network_tuning_defaults.cpp): a team kill adds 1, an assist adds
nothing but restarts the decay, the score falls by 1 after 10 minutes, 3 is
the limit, a machine with more than 2 boots asked can't ask again, and that
count falls by 1 an hour. The betrayed player is asked for 10 seconds,
about the first betrayer at the limit only, until they respawn."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"
MINUTE = 60000


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("h2_betrayal_rules") / "h2_betrayal_rules_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(HALO2),
		str(ROOT / "tools/tests/h2_betrayal_rules_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *events):
	return subprocess.run([str(program), *events], capture_output=True, text=True, check=True).stdout.split("\n")[:-1]


def test_three_team_kills_reach_the_limit(program):
	assert run(program, "kill@0", "kill@1000", "kill@2000") == ["1 0", "2 0", "3 1"]


def test_an_assist_adds_nothing(program):
	assert run(program, "kill@0", "assist@1000", "assist@2000") == ["1 0", "1 0", "1 0"]


def test_the_score_falls_a_point_ten_minutes_after_it_last_changed(program):
	lines = run(program, "kill@0", "kill@0", "kill@0", f"tick@{10 * MINUTE}", f"tick@{10 * MINUTE + 1}",
		f"tick@{20 * MINUTE + 1}", f"tick@{20 * MINUTE + 2}")
	assert lines == ["1 0", "2 0", "3 1", "3 1", "2 0", "2 0", "1 0"]


def test_an_assist_restarts_the_decay(program):
	lines = run(program, "kill@0", f"assist@{9 * MINUTE}", f"tick@{10 * MINUTE + 1}", f"tick@{19 * MINUTE + 1}")
	assert lines == ["1 0", "1 0", "1 0", "0 0"]


def test_more_than_two_boots_stop_a_machine_asking(program):
	assert run(program, "boot@0", "boot@0", "boot@0") == ["1 1", "2 1", "3 0"]
	# (an hour after the last, one falls off)
	assert run(program, "boot@0", "boot@0", "boot@0", f"boots@{60 * MINUTE + 1}") == ["1 1", "2 1", "3 0", "2 1"]


def test_the_prompt_is_for_a_betrayer_at_the_limit(program):
	# (not at the limit: no prompt)
	assert run(program, "kill@0", "betrayed@0") == ["1 0", "-1 0"]
	lines = run(program, "kill@0", "kill@0", "kill@0", "betrayed@1000", "prompt@10999", "prompt@11000")
	assert lines[3:] == ["7 1", "7 1", "7 0"]


def test_the_prompt_waits_for_a_respawn(program):
	lines = run(program, "kill@0", "kill@0", "kill@0", "betrayed@0", "betrayed@5000", "respawn@6000", "betrayed@7000")
	assert lines[3:] == ["7 1", "7 1", "-1 0", "7 1"]
