"""The setup screen's PLAY as a shelf (launcher.game_list = "shelf",
port/linux/src/launcher.c): the installed titles first, then the others,
four to a line; the D-pad and arrows move across a line and between the
lines and the two shelves, keeping the column, and left of the first column
goes out to the sections; the lines shown scroll so the title picked shows,
with its shelf's heading when it is on its shelf's first line. The shelf's
logic, taken from the source, compiled and run here.

    python3 -m pytest tools/test_launcher_shelf.py
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "src" / "launcher.c").read_text(encoding="utf-8")


def shelf_logic():
	start = SOURCE.index("enum\n{\n\tSHELF_COLUMNS = 4,")
	end = SOURCE.index("static int shelf_shown(void);", start)
	return SOURCE[start:end]


def maximum_modes():
	match = re.search(r"\bMAXIMUM_MODES = (\d+),", SOURCE)
	assert match
	return int(match.group(1))


PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
enum { MAXIMUM_MODES = %d };
%s
int main(int argc, char **argv)
{
	/* order <installed flags...> | move <place> <count> <ready> <dx> <dy> |
	lines <count> <ready> | scroll <count> <ready> <place> <scroll> <room> */
	int index;

	if (argc >= 2 && argv[1][0] == 'o')
	{
		int installed[MAXIMUM_MODES], order[MAXIMUM_MODES], count = argc - 2, ready;

		for (index = 0; index < count; index++)
			installed[index] = atoi(argv[2 + index]);
		ready = shelf_order(installed, count, order);
		printf("%%d", ready);
		for (index = 0; index < count; index++)
			printf(" %%d", order[index]);
		printf("\n");
	}
	else if (argc >= 7 && argv[1][0] == 'm')
		printf("%%d\n", shelf_move(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), atoi(argv[6])));
	else if (argc >= 4 && argv[1][0] == 'l')
	{
		int lines[SHELF_MAXIMUM_LINES], count = shelf_lines(atoi(argv[2]), atoi(argv[3]), lines);

		for (index = 0; index < count; index++)
			printf("%%s%%d", index ? " " : "", lines[index]);
		printf("\n");
	}
	else if (argc >= 7 && argv[1][0] == 's')
	{
		int lines[SHELF_MAXIMUM_LINES], count = shelf_lines(atoi(argv[2]), atoi(argv[3]), lines);
		float heights[SHELF_MAXIMUM_LINES];

		/* (the drawing's: a heading 15 high, a line of banners 60) */
		for (index = 0; index < count; index++)
			heights[index] = lines[index] < 0 ? 15.0f : 60.0f;
		printf("%%d\n", shelf_scroll(lines, heights, count, atoi(argv[3]), atoi(argv[4]), atoi(argv[5]),
			(float)atof(argv[6])));
	}
	else
		return 2;
	return 0;
}
"""


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
	if not cc:
		pytest.skip("no C compiler")
	directory = tmp_path_factory.mktemp("shelf")
	source = directory / "shelf.c"
	source.write_text(PROGRAM % (maximum_modes(), shelf_logic()))
	binary = directory / "shelf"
	subprocess.run([cc, "-std=c11", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
		check=True)
	return binary


def run(program, *arguments):
	return subprocess.run([str(program), *map(str, arguments)], capture_output=True, text=True,
		check=True).stdout.split()


def test_order_installed_first(program):
	# Halo, Halo 2 not installed, CE+ installed, Stubbs not, SPV3 installed
	assert run(program, "o", 1, 0, 1, 0, 1) == ["3", "0", "2", "4", "1", "3"]
	assert run(program, "o", 0, 0) == ["0", "0", "1"]
	assert run(program, "o", 1) == ["1", "0"]


def move(program, place, count, ready, dx, dy):
	return int(run(program, "m", place, count, ready, dx, dy)[0])


def test_move_across_a_line(program):
	# six installed (two lines: 0-3, 4-5), two not (6-7)
	assert move(program, 0, 8, 6, 1, 0) == 1
	assert move(program, 3, 8, 6, 1, 0) == 3, "right of the last column stays"
	assert move(program, 5, 8, 6, 1, 0) == 5, "right of a shelf's last title stays"
	assert move(program, 1, 8, 6, -1, 0) == 0
	assert move(program, 0, 8, 6, -1, 0) == -1, "left of the first column goes out to the sections"
	assert move(program, 4, 8, 6, -1, 0) == -1
	assert move(program, 6, 8, 6, -1, 0) == -1
	assert move(program, 7, 8, 6, 1, 0) == 7


def test_move_between_lines_and_shelves(program):
	assert move(program, 1, 8, 6, 0, 1) == 5, "down keeps the column"
	assert move(program, 3, 8, 6, 0, 1) == 5, "down to a shorter line: its last"
	assert move(program, 5, 8, 6, 0, 1) == 7, "down from the last installed line: NOT INSTALLED's, same column"
	assert move(program, 4, 8, 6, 0, 1) == 6
	assert move(program, 6, 8, 6, 0, 1) == 6, "down from the last line stays"
	assert move(program, 7, 8, 6, 0, -1) == 5, "up from NOT INSTALLED: INSTALLED's last line"
	assert move(program, 5, 8, 6, 0, -1) == 1
	assert move(program, 2, 8, 6, 0, -1) == 2, "up from the first line stays"
	# one installed, three not: up from the third not installed lands on the one
	assert move(program, 3, 4, 1, 0, -1) == 0
	assert move(program, 0, 4, 1, 0, 1) == 1
	# none installed, or all
	assert move(program, 2, 3, 0, 0, -1) == 2
	assert move(program, 0, 3, 0, 0, 1) == 0
	assert move(program, 2, 3, 3, 0, 1) == 2


def test_lines(program):
	assert run(program, "l", 8, 6) == ["-1", "0", "4", "-2", "6"]
	assert run(program, "l", 2, 2) == ["-1", "0"]
	assert run(program, "l", 3, 0) == ["-2", "0"]
	assert run(program, "l", 9, 8) == ["-1", "0", "4", "-2", "8"]


def scroll(program, count, ready, place, first, room):
	return int(run(program, "s", count, ready, place, first, room)[0])


def test_scroll_keeps_the_picked_shown(program):
	# everything fits (two headings, two lines: 150)
	assert scroll(program, 6, 4, 5, 0, 167) == 0
	# eight titles, room for 167 of 210: the first line picked shows from the top
	assert scroll(program, 8, 6, 0, 0, 167) == 0
	assert scroll(program, 8, 6, 4, 0, 167) == 0
	# NOT INSTALLED's first line picked: its heading shows with it
	assert scroll(program, 8, 6, 6, 0, 167) == 2
	# and back up: INSTALLED's first line with its heading
	assert scroll(program, 8, 6, 1, 2, 167) == 0
	# a scroll past what's needed comes back when there is room
	assert scroll(program, 4, 2, 0, 3, 167) == 0
