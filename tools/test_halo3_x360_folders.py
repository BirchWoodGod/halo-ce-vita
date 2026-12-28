"""Halo 3 (Xbox 360) on the setup screen's PLAY: the folders its files are
found in (port/linux/src/halo2_files.c), as players lay them out, and what
the row says when a folder is there but its files are not (launcher.c's
title_none_help).

Found: the disc's maps files loose in maps_halo3_xbox360 (any case), the
disc's maps folder copied whole (maps_halo3_xbox360/maps), the disc
extracted to a folder of its own name inside it (maps_halo3_xbox360/Halo 3/
maps, with default.xex beside maps), and the same in assets_halo. Not
found, and said why: a folder with MCC's files, one with shared.map but
none of Halo 3's levels, a disc image or a Games on Demand package left in
the folder. And PLAY has room for every title: none is cut off the list.

The fixtures are empty stand-ins made here: each map is a header of a few
bytes that says which game's cache it is, never a game file. halo2_files.c
is compiled with small stand-ins for the platform layer and run on them.

    python3 -m pytest tools/test_halo3_x360_folders.py
"""
import re
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FILES = ROOT / "port" / "linux" / "src" / "halo2_files.c"
LAUNCHER = ROOT / "port" / "common" / "ui" / "host" / "launcher.c"

STANDINS = r"""
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "posix.h"

const char *platform_data_root(void) { return getenv("TEST_ROOT"); }
void platform_log(const char *format, ...)
{
	va_list list;

	va_start(list, format);
	fputs("log: ", stderr);
	vfprintf(stderr, format, list);
	fputs("\n", stderr);
	va_end(list);
}
const char *config_string(const char *name) { (void)name; return getenv("TEST_PICK"); }
int steam_workshop_mcc_folder(const char *relative, char *path, unsigned long size)
{
	(void)relative; (void)path; (void)size;
	return 0;
}
int steam_workshop_mcc_install(int which, char *path, unsigned long size)
{
	(void)which; (void)path; (void)size;
	return 0;
}
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long size)
{
	snprintf(host_path, size, "%s", xbox_path);
}
/* (the moves of older folders: never in these runs) */
int posix_is_link(const char *path) { (void)path; return 0; }
int posix_rename_directory(const char *from, const char *to) { (void)from; (void)to; return -1; }
int posix_make_directory_link(const char *target, const char *path) { (void)target; (void)path; return -1; }
void *posix_directory_open(const char *path) { return opendir(path); }
int posix_directory_next(void *directory, char *name, posix_ulong size)
{
	struct dirent *entry;

	while ((entry = readdir((DIR *)directory)) != NULL)
	{
		if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
		{
			snprintf(name, size, "%s", entry->d_name);
			return 1;
		}
	}
	return 0;
}
void posix_directory_close(void *directory) { closedir((DIR *)directory); }
int posix_find_entry_case_insensitive(const char *folder, const char *name, char *result, posix_ulong size)
{
	char found[256];
	void *directory = posix_directory_open(folder);
	int got = 0;

	while (directory && !got && posix_directory_next(directory, found, sizeof(found)))
	{
		if (!strcasecmp(found, name))
		{
			snprintf(result, size, "%s", found);
			got = 1;
		}
	}
	if (directory)
		posix_directory_close(directory);
	return got;
}
int posix_stat(const char *path, struct posix_file_information *information)
{
	struct stat got;

	if (stat(path, &got))
		return -1;
	memset(information, 0, sizeof(*information));
	information->flags = S_ISDIR(got.st_mode) ? _posix_file_is_directory : 0;
	information->size_low = (posix_ulong)got.st_size;
	return 0;
}
"""

MAIN = r"""
#include <stdio.h>
#include "halo2_files.h"

int main(void)
{
	char path[1024];

	if (halo2_files_set_folder(3, HALO2_FILES_SET_XBOX360, path, sizeof(path)))
		printf("found=%s\nmissing=%s\n", path, halo2_files_set_missing(3, HALO2_FILES_SET_XBOX360));
	else
		printf("found=\nwhy=%s\n", halo2_files_none_why(3, HALO2_FILES_SET_XBOX360));
	return 0;
}
"""

# Halo 3's levels, as halo2_files.h names them (a few of them)
LEVELS = ("guardian.map", "construct.map", "010_jungle.map")


def x360_header():
	"""A stand-in Xbox 360 Halo 3 cache header: 'head', version 11 big-endian, 'foot' at 0x2FFC."""
	header = bytearray(0x3000)
	header[0:4] = b"head"
	header[4:8] = struct.pack(">I", 11)
	header[0x2FFC:0x3000] = b"foot"
	return bytes(header)


def mcc_header():
	"""A stand-in MCC Halo 3 cache header: 'head', version 13 little-endian, 'foot' at 0x3FFC."""
	header = bytearray(0x4000)
	header[0:4] = b"daeh"
	header[4:8] = struct.pack("<I", 13)
	header[0x3FFC:0x4000] = b"toof"
	return bytes(header)


def disc_maps(folder, header=None, levels=LEVELS, menu=True, info=True):
	folder.mkdir(parents=True, exist_ok=True)
	header = header or x360_header()
	(folder / "shared.map").write_bytes(header)
	if menu:
		(folder / "mainmenu.map").write_bytes(header)
	for level in levels:
		(folder / level).write_bytes(header)
	if info:
		(folder / "info").mkdir(exist_ok=True)
	return folder


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
	if not compiler:
		pytest.skip("needs a C compiler")
	build = tmp_path_factory.mktemp("build")
	source = FILES.read_text(encoding="utf-8")
	# (the stand-ins' platform.h and steam_workshop.h, found before the real ones)
	source = source.replace('#include "../game/content_map_header.h"', '#include "content_map_header.h"')
	(build / "halo2_files.c").write_text(source, encoding="utf-8")
	(build / "platform.h").write_text(
		"const char *platform_data_root(void);\nvoid platform_log(const char *format, ...);\n"
		"void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);\n",
		encoding="utf-8")
	(build / "steam_workshop.h").write_text(
		"enum { STEAM_WORKSHOP_PATH_SIZE = 512 };\n"
		"int steam_workshop_mcc_folder(const char *relative, char *path, unsigned long size);\n"
		"int steam_workshop_mcc_install(int which, char *path, unsigned long size);\n", encoding="utf-8")
	(build / "standins.c").write_text(STANDINS, encoding="utf-8")
	(build / "main.c").write_text(MAIN, encoding="utf-8")
	output = build / "finder"
	subprocess.run([compiler, "-std=c99", "-DHALO_HALO2", "-D_DEFAULT_SOURCE", "-D_DARWIN_C_SOURCE",
		"-I", str(build), "-I", str(ROOT / "port" / "linux" / "src"), "-I", str(ROOT / "port" / "linux" / "game"),
		str(build / "halo2_files.c"), str(build / "standins.c"), str(build / "main.c"), "-o", str(output)],
		check=True)
	return output


def run(program, root, pick="halo3_xbox360"):
	result = subprocess.run([str(program)], env={"TEST_ROOT": str(root), "TEST_PICK": pick}, capture_output=True,
		text=True, check=True)
	return dict(line.split("=", 1) for line in result.stdout.splitlines())


def test_loose_files_in_the_folder(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3_xbox360")
	found = run(program, tmp_path)
	assert found["found"] == str(tmp_path / "maps_halo3_xbox360")
	assert found["missing"] == ""


def test_folder_name_in_any_case(program, tmp_path):
	disc_maps(tmp_path / "Maps_Halo3_Xbox360")
	assert run(program, tmp_path)["found"] == str(tmp_path / "Maps_Halo3_Xbox360")


def test_the_disc_maps_folder_copied_whole(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3_xbox360" / "Maps")
	assert run(program, tmp_path)["found"] == str(tmp_path / "maps_halo3_xbox360" / "Maps")


def test_the_disc_extracted_to_a_folder_of_its_own(program, tmp_path):
	disc = tmp_path / "maps_halo3_xbox360" / "Halo 3 (World)"
	disc_maps(disc / "maps")
	(disc / "default.xex").write_bytes(b"XEX2")
	(disc / "bink").mkdir()
	assert run(program, tmp_path)["found"] == str(disc / "maps")


def test_the_disc_folder_in_assets_halo(program, tmp_path):
	disc = tmp_path / "assets_halo" / "maps_halo3_xbox360" / "Halo 3"
	disc_maps(disc / "maps")
	assert run(program, tmp_path)["found"] == str(disc / "maps")


def test_the_older_single_folder_still_counts(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3")
	assert run(program, tmp_path)["found"] == str(tmp_path / "maps_halo3")


def test_no_menu_or_info_is_found_but_said(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3_xbox360", menu=False, info=False)
	found = run(program, tmp_path)
	assert found["found"]
	assert "mainmenu.map" in found["missing"] and "info" in found["missing"]


def test_mcc_files_are_not_the_xbox_360_pick(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3_xbox360", header=mcc_header())
	found = run(program, tmp_path)
	assert found["found"] == ""
	assert "Looked in maps_halo3_xbox360" in found["why"]


def test_shared_map_without_a_halo3_level(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3_xbox360", levels=("zanzibar.map",))
	found = run(program, tmp_path)
	assert found["found"] == ""
	assert "maps_halo3_xbox360: none of Halo 3's own levels" in found["why"]


def test_wrong_files_one_folder_down_do_not_pass(program, tmp_path):
	disc_maps(tmp_path / "maps_halo3_xbox360" / "Halo 3" / "maps", levels=())
	assert run(program, tmp_path)["found"] == ""


def test_a_disc_image_left_in_the_folder(program, tmp_path):
	folder = tmp_path / "maps_halo3_xbox360"
	folder.mkdir()
	(folder / "Halo 3.iso").write_bytes(b"")
	found = run(program, tmp_path)
	assert found["found"] == ""
	assert "a disc image: add it in MAPS" in found["why"]


def test_a_games_on_demand_package(program, tmp_path):
	package = tmp_path / "maps_halo3_xbox360" / "4D5307E6" / "00007000"
	(package / "0123456789ABCDEF.data").mkdir(parents=True)
	(package / "0123456789ABCDEF.data" / "Data0000").write_bytes(b"")
	found = run(program, tmp_path)
	assert found["found"] == ""
	assert "a Games on Demand package" in found["why"]


def test_no_folder_at_all(program, tmp_path):
	assert run(program, tmp_path)["why"] == "No maps_halo3_xbox360 folder here."


def test_play_has_room_for_every_title():
	"""PLAY's list: Halo, the player's packs, Stubbs, Shadowrun, the four Halo 2 and Halo 3 picks, ODST and
	the packs to get. With room for 8, Halo 3 (Xbox 360), the fourth pick, was cut off once a player had two
	map packs of their own."""
	source = LAUNCHER.read_text(encoding="utf-8")
	maximum = int(re.search(r"\bMAXIMUM_MODES = (\d+),", source).group(1))
	assert maximum >= 16
	adding = source[source.index("static struct mode *mode_add("):]
	adding = adding[:adding.index("\n}\n")]
	assert "no room for" in adding


def test_the_row_says_what_was_found():
	source = LAUNCHER.read_text(encoding="utf-8")
	helper = source[source.index("static void title_none_help("):]
	helper = helper[:helper.index("\n}\n")]
	assert "halo2_files_none_why" in helper
	assert source.count("title_none_help(mode->id, row->help") == 2
