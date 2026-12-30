"""The environment a game started again gets (port/linux/src/posix_update.c,
launch_environment_from): an AppImage's own LD_LIBRARY_PATH swapped back for
the caller's, and Steam's SteamAppId and SteamGameId put back as the game
started with them once the Workshop's Steam bridge set MCC's
(posix_steam_bridge.c). Under Steam's Game Mode, gamescope knows the game's
window by SteamGameId: a game started again with MCC's lost its window. The
logic, taken from the source, compiled and run here.

    python3 -m pytest tools/test_launch_environment.py
"""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "src" / "posix_update.c").read_text(encoding="utf-8")


def logic():
	start = SOURCE.index("#define LAUNCH_HOST_PREFIX")
	end = SOURCE.index("static char **launch_environment(void)", start)
	return SOURCE[start:end]


PROGRAM = r"""
#include <stdio.h>
#include <string.h>
%s
int main(int count, char **arguments)
{
	static char made[1 + LAUNCH_KEPT_COUNT][LAUNCH_MADE_SIZE];
	char *to[64];
	int got = launch_environment_from(arguments + 1, to, 64, made), index;

	if (got < 0)
	{
		printf("unchanged\n");
		return 0;
	}
	for (index = 0; index < got; index++)
		printf("%%s\n", to[index]);
	return to[got] != NULL;
}
"""


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
	if not compiler:
		pytest.skip("no C compiler")
	folder = tmp_path_factory.mktemp("launch_environment")
	source = folder / "launch_environment.c"
	source.write_text(PROGRAM % logic(), encoding="utf-8")
	binary = folder / "launch_environment"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(binary), str(source)], check=True)
	return binary


def run(program, *entries):
	result = subprocess.run([str(program), *entries], check=True, capture_output=True, text=True)
	return result.stdout.splitlines()


def test_nothing_kept_leaves_the_environment(program):
	assert run(program, "HOME=/home/a", "SteamGameId=123") == ["unchanged"]


def test_steam_ids_put_back(program):
	got = run(program, "HOME=/home/a", "SteamAppId=976730", "SteamGameId=976730",
		"CHUPATHINGYCE_HOST_SteamAppId=0:", "CHUPATHINGYCE_HOST_SteamGameId=1:12345678901234567890")
	assert got == ["HOME=/home/a", "SteamGameId=12345678901234567890"]


def test_steam_ids_put_back_both(program):
	got = run(program, "SteamAppId=976730", "CHUPATHINGYCE_HOST_SteamAppId=1:", "SteamGameId=976730",
		"CHUPATHINGYCE_HOST_SteamGameId=1:999", "PATH=/usr/bin")
	assert got == ["PATH=/usr/bin", "SteamAppId=", "SteamGameId=999"]


def test_appimage_library_path(program):
	got = run(program, "LD_LIBRARY_PATH=/tmp/.mount_x/usr/lib", "CHUPATHINGYCE_HOST_LD_LIBRARY_PATH=/opt/lib",
		"SteamGameId=1")
	assert got == ["SteamGameId=1", "LD_LIBRARY_PATH=/opt/lib"]


def test_appimage_library_path_none_before(program):
	got = run(program, "LD_LIBRARY_PATH=/tmp/.mount_x/usr/lib", "CHUPATHINGYCE_HOST_LD_LIBRARY_PATH=")
	assert got == []


def test_a_name_that_only_starts_the_same_stays(program):
	got = run(program, "SteamGameIdOther=5", "SteamGameId=976730", "CHUPATHINGYCE_HOST_SteamGameId=0:")
	assert got == ["SteamGameIdOther=5"]
