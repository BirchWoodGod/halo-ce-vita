"""Project Ark's Halo 3: where the player's own Halo 3 maps are found
(port/linux/src/ark_files.c, ark_files_halo3_folder).

ark_files.c is compiled with HALO_ARK against stand-ins for the file system
helpers and the Steam library search, and run on made-up folders: each
holds a shared.map of eight header bytes and nothing else, so no game file
is needed. A folder counts for Halo 3 once its shared.map is the Xbox
360's (big-endian, version 11) or MCC's (little-endian, version 13) with no
textures.dat beside it, and one of Halo 3's own levels sits beside it (an
empty file of its name here); Halo 2's MCC folder (with textures.dat) stays
Project Ark's own, and Reach's and ODST's folders, whose shared.map looks
the same, count for nothing.

ARK_TEST_MCC_INSTALL=<MCC's install folder> also runs the search on the real
install's haloreach/maps (and halo3/maps, halo3odst/maps where they hold
maps), read in place through a link: nothing is copied."""
import os
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port" / "linux" / "src"

POSIX_H = r"""
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
enum { _posix_file_is_directory = 1 << 0 };
struct posix_file_information { int flags; };
static int posix_stat(const char *path, struct posix_file_information *information)
{
	struct stat s;
	if (stat(path, &s))
		return -1;
	information->flags = S_ISDIR(s.st_mode) ? _posix_file_is_directory : 0;
	return 0;
}
static void *posix_directory_open(const char *path) { return opendir(path); }
static int posix_directory_next(void *directory, char *name, unsigned long size)
{
	struct dirent *entry;
	while ((entry = readdir(directory)))
	{
		if (entry->d_name[0] == '.')
			continue;
		snprintf(name, size, "%s", entry->d_name);
		return 1;
	}
	return 0;
}
static void posix_directory_close(void *directory) { closedir(directory); }
static int posix_find_entry_case_insensitive(const char *directory, const char *name, char *found,
	unsigned long size)
{
	void *folder = posix_directory_open(directory);
	char entry[256];
	int result = 0;
	while (folder && !result && posix_directory_next(folder, entry, sizeof(entry)))
	{
		if (!strcasecmp(entry, name))
		{
			snprintf(found, size, "%s", entry);
			result = 1;
		}
	}
	if (folder)
		posix_directory_close(folder);
	return result;
}
"""

STEAM_H = r"""
enum { STEAM_WORKSHOP_PATH_SIZE = 512 };
int steam_workshop_mcc_install(int which, char *path, unsigned long size);
"""

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include "ark_files.h"
const char *platform_data_root(void) { return getenv("TEST_ROOT"); }
void platform_log(const char *format, ...) { (void)format; }
int steam_workshop_mcc_install(int which, char *path, unsigned long size)
{
	const char *install = getenv("TEST_MCC");
	if (which || !install || !install[0])
		return 0;
	snprintf(path, size, "%s", install);
	return 1;
}
int main(void)
{
	char path[512];
	int halo3 = ark_files_halo3_folder(path, sizeof(path));
	printf("halo3 %d %d %s\n", halo3, ark_files_halo3_local(), halo3 ? path : "-");
	int ark = ark_files_folder(path, sizeof(path));
	printf("ark %d %s\n", ark, ark ? path : "-");
	return 0;
}
"""

X360 = b"head" + struct.pack(">I", 11)
MCC = b"daeh" + struct.pack("<I", 13)
OTHER = b"daeh" + struct.pack("<I", 7)


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    work = tmp_path_factory.mktemp("ark_halo3")
    # (ark_files.c's quoted includes look beside it first: its copy sits with the stand-ins)
    for name in ("ark_files.c", "ark_files.h"):
        shutil.copy(SOURCE / name, work / name)
    (work / "posix.h").write_text("#include <stdio.h>\n#include <string.h>\n" + POSIX_H)
    (work / "steam_workshop.h").write_text(STEAM_H)
    (work / "harness.c").write_text(HARNESS)
    binary = work / "harness"
    subprocess.run([compiler, "-std=gnu11", "-DHALO_ARK", "-Wall", "-Werror", "-Wno-unused-function",
                    "-o", str(binary), str(work / "harness.c"), str(work / "ark_files.c")], check=True)
    return binary


# (a level of Halo 3's own, Valhalla, and ones of Reach's and ODST's)
HALO3_LEVEL = "riverworld.map"
REACH_LEVELS = ("m10.map", "20_sword_slayer.map", "forge_halo.map")
ODST_LEVELS = ("h100.map", "sc100.map", "c100.map", "l300.map")


def folder(path, shared=None, textures=False, levels=(HALO3_LEVEL,)):
    path.mkdir(parents=True)
    if shared is not None:
        (path / "shared.map").write_bytes(shared)
    if textures:
        (path / "textures.dat").write_bytes(b"")
    for level in levels:
        (path / level).write_bytes(b"")
    return path


def run(program, root, mcc=None):
    environment = {"TEST_ROOT": str(root), "TEST_MCC": str(mcc) if mcc else ""}
    lines = subprocess.run([str(program)], env=environment, capture_output=True, text=True,
                           check=True).stdout.splitlines()
    return dict((line.split(" ", 1)[0], line.split(" ", 1)[1]) for line in lines)


def test_the_360_discs_maps_beside_maps(program, tmp_path):
    found = folder(tmp_path / "data" / "Maps_Halo3", X360)
    assert run(program, tmp_path / "data")["halo3"] == f"1 1 {found}"


def test_mccs_maps_beside_maps(program, tmp_path):
    found = folder(tmp_path / "data" / "maps_halo3", MCC)
    assert run(program, tmp_path / "data")["halo3"] == f"1 1 {found}"


def test_halo_2s_mcc_folder_is_arks_not_halo_3s(program, tmp_path):
    folder(tmp_path / "data" / "maps_halo3", MCC, textures=True)
    halo2 = folder(tmp_path / "data" / "maps_ark", MCC, textures=True)
    result = run(program, tmp_path / "data")
    assert result["halo3"].startswith("0 ")
    assert result["ark"] == f"1 {halo2}"


def test_no_shared_map_or_another_version(program, tmp_path):
    folder(tmp_path / "a" / "maps_halo3")
    assert run(program, tmp_path / "a")["halo3"].startswith("0 ")
    folder(tmp_path / "b" / "maps_halo3", OTHER)
    assert run(program, tmp_path / "b")["halo3"].startswith("0 ")


def test_mccs_install_read_in_place(program, tmp_path):
    (tmp_path / "data").mkdir()
    install = tmp_path / "mcc"
    found = folder(install / "halo3" / "maps", MCC)
    folder(install / "halo2" / "h2_maps_win64_dx11", MCC, textures=True)
    result = run(program, tmp_path / "data", install)
    assert result["halo3"] == f"1 0 {found}"
    # (and Project Ark's own search still finds Halo 2's folder, not Halo 3's)
    assert result["ark"] == f"1 {install / 'halo2' / 'h2_maps_win64_dx11'}"


def test_the_data_roots_folder_first(program, tmp_path):
    local = folder(tmp_path / "data" / "maps_halo3", X360)
    install = tmp_path / "mcc"
    folder(install / "halo3" / "maps", MCC)
    assert run(program, tmp_path / "data", install)["halo3"] == f"1 1 {local}"


def test_reachs_and_odsts_maps_arent_halo_3s(program, tmp_path):
    # (MCC's Reach shared.map: 'daeh', version 13, no textures.dat, as Halo 3's)
    folder(tmp_path / "a" / "maps_halo3", MCC, levels=REACH_LEVELS)
    assert run(program, tmp_path / "a")["halo3"].startswith("0 ")
    folder(tmp_path / "b" / "maps_halo3", MCC, levels=ODST_LEVELS)
    assert run(program, tmp_path / "b")["halo3"].startswith("0 ")
    # (ODST's 360 disc: big-endian, version 11, as Halo 3's)
    folder(tmp_path / "c" / "maps_halo3", X360, levels=ODST_LEVELS)
    assert run(program, tmp_path / "c")["halo3"].startswith("0 ")
    # (nor Reach's or ODST's folder in MCC's install)
    (tmp_path / "d").mkdir()
    install = tmp_path / "mcc"
    folder(install / "halo3" / "maps", MCC, levels=REACH_LEVELS)
    assert run(program, tmp_path / "d", install)["halo3"].startswith("0 ")


def test_a_halo_3_header_with_no_level_beside_it(program, tmp_path):
    folder(tmp_path / "data" / "maps_halo3", X360, levels=())
    assert run(program, tmp_path / "data")["halo3"].startswith("0 ")


def test_a_real_mcc_install_read_in_place(program, tmp_path):
    install = os.environ.get("ARK_TEST_MCC_INSTALL")
    if not install or not Path(install).is_dir():
        pytest.skip("ARK_TEST_MCC_INSTALL isn't set to MCC's install")
    install = Path(install)
    games = {name: install / name / "maps" for name in ("halo3", "haloreach", "halo3odst")}
    games = {name: maps for name, maps in games.items() if (maps / "shared.map").is_file()}
    if not games:
        pytest.skip("no Gen3 game's maps in that install")
    for name, maps in games.items():
        root = tmp_path / name
        root.mkdir()
        # (a link to the real folder, never a copy)
        (root / "maps_halo3").symlink_to(maps, target_is_directory=True)
        result = run(program, root)["halo3"]
        if name == "halo3":
            assert result == f"1 1 {root / 'maps_halo3'}", name
        else:
            assert result.startswith("0 "), name
