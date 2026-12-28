"""One PLAY row for each game, Halo 2 and Halo 3 (port/common/ui/host/launcher.c,
halo2_files.c, settings_rows.c, port_config.c).

The row plays one set of the game's files: the one [halo2] menus or
[halo3] menus names, where those files are here, else the other one that
is here. The setting is offered only when both are here. The four picks
by set (halo2_xbox and the rest) stay as ids: a pick named for a run plays
its own set, an older launcher.mode naming one moves into the game's
setting, and the bare game ids name the row.

    python3 -m pytest tools/test_launcher_game_rows.py
"""
import itertools
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
FILES = (SRC / "halo2_files.c").read_text(encoding="utf-8")
HEADER = (SRC / "halo2_files.h").read_text(encoding="utf-8")
LAUNCHER = (ROOT / "port" / "common" / "ui" / "host" / "launcher.c").read_text(encoding="utf-8")
ROWS = (SRC / "settings_rows.c").read_text(encoding="utf-8")
CONFIG = (SRC / "port_config.c").read_text(encoding="utf-8")


def function(text, signature):
	start = text.index(signature)
	return text[start:text.index("\n}\n", start) + 3]


def plain_c():
	start = FILES.index("/* (plain C: tools/test_launcher_game_rows.py) */")
	end = FILES.index("/* (end of the plain C) */", start)
	return FILES[start:end]


PROGRAM = r"""
#include <stdio.h>
%s
int main(void)
{
	int wanted, base, mcc;

	for (wanted = 0; wanted < 2; wanted++)
		for (base = 0; base < 2; base++)
			for (mcc = 0; mcc < 2; mcc++)
				printf("%%d %%d %%d %%d\n", wanted, base, mcc, halo2_files_row_choose(wanted, base, mcc));
	return 0;
}
"""


@pytest.fixture(scope="module")
def choices(tmp_path_factory):
	cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
	if not cc:
		pytest.skip("no C compiler")
	folder = tmp_path_factory.mktemp("rows")
	(folder / "rows.c").write_text(PROGRAM % plain_c(), encoding="utf-8")
	subprocess.run([cc, "-std=c11", "-Wall", "-Werror", "-o", str(folder / "rows"), str(folder / "rows.c")], check=True)
	out = subprocess.run([str(folder / "rows")], check=True, capture_output=True, text=True).stdout
	table = {}
	for line in out.split("\n"):
		if line:
			wanted, base, mcc, picked = (int(word) for word in line.split())
			table[(wanted, base, mcc)] = picked
	return table


@pytest.mark.parametrize("wanted,base,mcc", list(itertools.product((0, 1), repeat=3)))
def test_every_combination_of_files_plays_the_right_set(choices, wanted, base, mcc):
	picked = choices[(wanted, base, mcc)]
	if base and mcc:
		# (both here: the setting's)
		assert picked == wanted
	elif base or mcc:
		# (one here: that one, whatever the setting says)
		assert picked == (1 if mcc else 0)
	else:
		# (none: the console's set, whose row says where its files go)
		assert picked == 0


def test_the_setting_is_offered_only_with_both_sets_here():
	shown = function(ROWS, "static int row_shown(int row)")
	assert '"halo2.menus") && halo2_files_row_choices(2) < 2' in shown
	assert '"halo3.menus") && halo2_files_row_choices(3) < 2' in shown
	choices = function(FILES, "int halo2_files_row_choices(int game)\n{\n\tif")
	assert "halo2_files_set_folder(game, row_base_set(game), NULL, 1024) +" in choices
	assert "halo2_files_set_folder(game, HALO2_FILES_SET_MCC, NULL, 1024)" in choices
	# (each game's choices are its own sets' names, the console's first)
	assert 'halo2_menus_choices[] = { "xbox", "mcc", NULL }' in ROWS
	assert 'halo3_menus_choices[] = { "xbox360", "mcc", NULL }' in ROWS
	assert '{ "halo2.menus", { "xbox", "mcc", NULL }, "\\"xbox\\"" }' in CONFIG
	assert '{ "halo3.menus", { "xbox360", "mcc", NULL }, "\\"xbox360\\"" }' in CONFIG
	# (the Guide asks for a restart; the setup screen's PLAY follows at once)
	assert '"HALO 2 MENUS", "halo2.menus", _kind_choices, halo2_menus_choices, halo2_menus_names,\n\t  _restart_in_game' in ROWS
	assert "title_rows_follow();" in function(LAUNCHER, "static void cycle(const struct row *row, int step)")


def test_one_row_for_each_game():
	find = function(LAUNCHER, "static void modes_find(void)\n{")
	assert "launcher_titles[index - 1].delta_title == launcher_titles[index].delta_title" in find
	assert "launcher_title_find(halo2_files_row_pick(launcher_titles[index].delta_title))" in find
	# (named as the game: "Halo 2", "Halo 3")
	assert "mode_add(title->id, title->game, title->tag, title->set_folder," in find
	# (the row's set: the setting's, when its files are here)
	row_set = function(FILES, "const char *halo2_files_row_set(int game)")
	assert "config_string(halo2_files_menus_key(game))" in row_set
	assert "!strcasecmp(wanted, HALO2_FILES_SET_MCC)" in row_set


def test_old_ids_name_the_row():
	find = function(LAUNCHER, "static int mode_find(const char *id)")
	assert "int game = halo2_files_pick(id, NULL);" in find
	assert "halo2_files_pick(launcher.modes[index].id, NULL) == game" in find
	# (the picks by set and the bare ids stay ids: halo2_files.c's table)
	for pick in ("HALO2_FILES_MODE_ID_MCC", "HALO2_FILES_MODE_ID_XBOX", "HALO3_FILES_MODE_ID_MCC",
	             "HALO3_FILES_MODE_ID_XBOX360", "HALO2_FILES_MODE_ID, 2, NULL", "HALO3_FILES_MODE_ID, 3, NULL"):
		assert "{ " + pick in FILES, pick


def test_a_pick_named_for_a_run_plays_its_own_set():
	pick = function(LAUNCHER, "static int title_row_pick(const char *id)")
	assert "!halo2_files_set_folder(title->delta_title, title->set, NULL, 1024)" in pick
	assert "title_row_set(&launcher.modes[index], title);" in pick
	start = function(LAUNCHER, "void launcher_at_start(void)")
	# (with its files not here: the setup screen says so, never the other set)
	assert "if (game && set && index >= 0 && !title_row_pick(named))\n\t\t\tindex = -1;" in start


def test_an_older_launcher_mode_moves_into_the_games_setting():
	move = function(LAUNCHER, "static void title_rows_move_default(void)")
	assert "int game = halo2_files_pick(named, &set);" in move
	# (the player's own setting kept, where the file has one)
	assert "if (!config_chosen(key) && !config_write(key, set))" in move
	assert "config_launcher_mode_choose(bare)" in move
	start = function(LAUNCHER, "void launcher_at_start(void)")
	assert start.index("title_rows_move_default();") < start.index("modes_find();")
	# (a row made the default is saved by the game's id)
	default = function(LAUNCHER, "static void mode_make_default(int index)")
	assert "config_launcher_mode_choose(game == 3 ? HALO3_FILES_MODE_ID : HALO2_FILES_MODE_ID);" in default
	# (the set's name is the setting's value: halo2_mcc -> "mcc", halo3_xbox360 -> "xbox360")
	assert '#define HALO2_FILES_SET_XBOX360 "xbox360"' in HEADER
	assert '"halo3.menus", _config_string, "\\"xbox360\\""' in CONFIG
