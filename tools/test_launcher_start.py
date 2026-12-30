"""When the setup screen opens at start by itself (port/common/ui/host/launcher.c,
start_open_reasons): anywhere but gamescope (the Steam Deck's Game Mode) for
each reason - launcher.show_at_start "always", the mode question, "ask each
time" -; under gamescope only for what the player set: "always", or "ask
each time" picked, so a plain Game Mode start still plays the default
(#1027). The logic, taken from the source, compiled and run here.

    python3 -m pytest tools/test_launcher_start.py
"""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "ui" / "host" / "launcher.c").read_text(encoding="utf-8")


def logic():
	start = SOURCE.index("enum\n{\n\tSTART_ALWAYS = 1,")
	end = SOURCE.index("\n}\n", SOURCE.index("static int start_open_reasons(", start)) + 3
	return SOURCE[start:end]


PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
%s
int main(int count, char **arguments)
{
	(void)count;
	printf("%%d\n", start_open_reasons(atoi(arguments[1]), atoi(arguments[2]), atoi(arguments[3])));
	return 0;
}
"""

ALWAYS, ASKED, ASKS = 1, 2, 4


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
	if not compiler:
		pytest.skip("no C compiler")
	folder = tmp_path_factory.mktemp("launcher_start")
	source = folder / "launcher_start.c"
	source.write_text(PROGRAM % logic(), encoding="utf-8")
	binary = folder / "launcher_start"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(binary), str(source)], check=True)
	return binary


def reasons(program, given, by_itself, asks_chosen):
	result = subprocess.run([str(program), str(given), str(int(by_itself)), str(int(asks_chosen))], check=True,
		capture_output=True, text=True)
	return int(result.stdout)


@pytest.mark.parametrize("given", [0, ALWAYS, ASKED, ASKS, ALWAYS | ASKS, ASKED | ASKS])
def test_off_gamescope_every_reason_opens(program, given):
	assert reasons(program, given, True, False) == given
	assert reasons(program, given, True, True) == given


def test_gamescope_plain_start_plays_the_default(program):
	# (the mode question, and "ask each time" as it is before anything is picked)
	assert reasons(program, ASKED | ASKS, False, False) == 0
	assert reasons(program, ASKS, False, False) == 0


def test_gamescope_always_opens(program):
	assert reasons(program, ALWAYS, False, False) == ALWAYS
	assert reasons(program, ALWAYS | ASKS, False, False) == ALWAYS


def test_gamescope_ask_each_time_picked_opens(program):
	assert reasons(program, ASKS, False, True) == ASKS


def test_gamescope_nothing_to_open_for(program):
	# (a title made the default: no reason, it plays)
	assert reasons(program, 0, False, True) == 0
	assert reasons(program, 0, False, False) == 0
