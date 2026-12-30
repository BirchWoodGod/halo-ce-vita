"""The setup screen's PLAY as a shelf (launcher.game_list = "shelf",
port/common/ui/host/launcher.c): the installed titles first, then the others,
four to a line; the D-pad and arrows move across a line and between the
lines and the two shelves, keeping the column, and left of the first column
goes out to the sections; the lines shown scroll so the title picked shows,
with its shelf's heading when it is on its shelf's first line. A title's
picture is the player's own (banners/<id>_hero for the wide one, then
banners/<id>, .png then .jpg), then for a title played from MCC's own files
Steam's library art for MCC (its hero for both: its header carries MCC's
logo), read in place from appcache/librarycache by its older flat names,
then its newer folder of the app's; else none (the banner
is drawn). The shelf's logic, taken from the source, compiled and run here,
on folders made for the test.

    python3 -m pytest tools/test_launcher_shelf.py
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "ui" / "host" / "launcher.c").read_text(encoding="utf-8")


def shelf_logic():
	start = SOURCE.index("enum\n{\n\tSHELF_COLUMNS = 4,")
	end = SOURCE.index("static int shelf_shown(void);", start)
	return SOURCE[start:end]


def maximum_modes():
	match = re.search(r"\bMAXIMUM_MODES = (\d+),", SOURCE)
	assert match
	return int(match.group(1))


PROGRAM = r"""
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
enum { MAXIMUM_MODES = %d };
/* (posix.h's, stood in for) */
static void *posix_directory_open(const char *path) { return opendir(path); }
static int posix_directory_next(void *directory, char *name, unsigned long size)
{
	struct dirent *entry;

	while ((entry = readdir(directory)) != NULL)
	{
		if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
		{
			snprintf(name, size, "%%s", entry->d_name);
			return 1;
		}
	}
	return 0;
}
static void posix_directory_close(void *directory) { closedir(directory); }
static int posix_find_entry_case_insensitive(const char *folder, const char *name, char *result, unsigned long size)
{
	char found[256];
	void *directory = posix_directory_open(folder);
	int got = 0;

	while (directory && !got && posix_directory_next(directory, found, sizeof(found)))
	{
		if (!strcasecmp(found, name))
		{
			snprintf(result, size, "%%s", found);
			got = 1;
		}
	}
	if (directory)
		posix_directory_close(directory);
	return got;
}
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
	else if (argc >= 6 && argv[1][0] == 'a')
	{
		/* art <hero|banner> <data root> <id> <from mcc> [steam folder...] */
		char steam[8][SHELF_STEAM_PATH], path[1024] = "";
		int count = 0, found;

		for (index = 6; index < argc && count < 8; index++)
			snprintf(steam[count++], SHELF_STEAM_PATH, "%%s", argv[index]);
		found = shelf_art_find(argv[2][0] == 'h' ? SHELF_ART_HERO : SHELF_ART_BANNER, argv[3], argv[4],
			atoi(argv[5]), (const char (*)[SHELF_STEAM_PATH])steam, count, path, sizeof(path));
		printf("%%d %%s\n", found, found ? path : "-");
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


def art(program, kind, root, mode, from_mcc, *steam):
	found, path = run(program, "a", kind, root, mode, from_mcc, *steam)
	return int(found), path


def touch(path):
	path.parent.mkdir(parents=True, exist_ok=True)
	path.write_bytes(b"")


def test_art_search_order(program, tmp_path):
	data = tmp_path / "data"
	data.mkdir()
	steam = tmp_path / "Steam"
	other = tmp_path / "Library2"
	cache = steam / "appcache" / "librarycache"
	# nothing anywhere: drawn
	assert art(program, "hero", data, "halo2", 1, steam, other) == (0, "-")
	# Steam's newer folder, in a hashed folder inside the app's
	touch(cache / "976730" / "0f3a9c" / "library_hero.jpg")
	touch(cache / "976730" / "0f3a9c" / "header.jpg")
	assert art(program, "hero", data, "halo2", 1, other, steam) == (3, str(cache / "976730" / "0f3a9c" / "library_hero.jpg"))
	# a banner takes Steam's hero too (its header carries MCC's logo, under the title's name)
	assert art(program, "banner", data, "halo2", 1, other, steam) == (3, str(cache / "976730" / "0f3a9c" / "library_hero.jpg"))
	# ... or in the app's folder itself, which comes first
	touch(cache / "976730" / "library_hero.jpg")
	assert art(program, "hero", data, "halo2", 1, steam) == (3, str(cache / "976730" / "library_hero.jpg"))
	# the older flat names come before the folder
	touch(cache / "976730_header.jpg")
	assert art(program, "hero", data, "halo2", 1, steam) == (2, str(cache / "976730_header.jpg")), \
		"the flat header, before the folder's hero"
	assert art(program, "banner", data, "halo2", 1, steam) == (2, str(cache / "976730_header.jpg"))
	touch(cache / "976730_library_hero.jpg")
	assert art(program, "hero", data, "halo2", 1, steam) == (2, str(cache / "976730_library_hero.jpg"))
	assert art(program, "banner", data, "halo2", 1, steam) == (2, str(cache / "976730_library_hero.jpg"))
	# a title not played from MCC's files never takes Steam's
	assert art(program, "hero", data, "vanilla", 0, steam) == (0, "-")
	# the player's own over everything: <id>, then <id>_hero for the wide one, .png before .jpg, any case
	touch(data / "Banners" / "halo2.JPG")
	assert art(program, "hero", data, "halo2", 1, steam) == (1, str(data / "Banners" / "halo2.JPG"))
	assert art(program, "banner", data, "halo2", 1, steam) == (1, str(data / "Banners" / "halo2.JPG"))
	touch(data / "Banners" / "halo2.png")
	assert art(program, "banner", data, "halo2", 1, steam) == (1, str(data / "Banners" / "halo2.png"))
	touch(data / "Banners" / "halo2_hero.jpg")
	assert art(program, "hero", data, "halo2", 1, steam) == (1, str(data / "Banners" / "halo2_hero.jpg"))
	assert art(program, "banner", data, "halo2", 1, steam) == (1, str(data / "Banners" / "halo2.png")), \
		"the wide one's file is the hero's alone"
	touch(data / "Banners" / "vanilla.png")
	assert art(program, "hero", data, "vanilla", 0, steam) == (1, str(data / "Banners" / "vanilla.png"))
