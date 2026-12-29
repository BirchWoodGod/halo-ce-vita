"""Android's quit (port/linux/src/sdl_platform.c, android_exit_success): the
game's exit handlers run, then _exit, before the destructors of libraries
loaded ahead of the game's. exit() alone ran those - Android's UI renderer's
(libhwui) - while its render thread still used them, and quitting ended in
an abort and a crash report (#3893).

The helper, taken from the source, is compiled and run here with a stand-in
for such a library (its destructor registered before the game's library
loads) and a handler of the game's (registered as it runs).

    python3 -m pytest tools/test_android_quit_exit.py
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "src" / "sdl_platform.c").read_text(encoding="utf-8")


def helper():
	start = SOURCE.index("static volatile int android_exit_quietly;")
	end = SOURCE.index("#define PLATFORM_EXIT_SUCCESS() android_exit_success()", start)
	return SOURCE[start:end]


PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* (a library loaded ahead of the game's: its destructor registered first) */
static void library_destructor(void) { printf("library destructor\n"); fflush(stdout); }
__attribute__((constructor(101))) static void library_load(void) { atexit(library_destructor); }

%s

static void game_handler(void) { printf("game handler\n"); }

int main(int argc, char **argv)
{
	atexit(game_handler);
	if (argc > 1)
		exit(EXIT_SUCCESS);
	android_exit_success();
	return 1;
}
"""


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	cc = shutil.which("cc")
	if not cc:
		pytest.skip("no C compiler")
	folder = tmp_path_factory.mktemp("android_quit")
	(folder / "quit.c").write_text(PROGRAM % helper(), encoding="utf-8")
	subprocess.run([cc, "-o", str(folder / "quit"), str(folder / "quit.c")], check=True)
	return folder / "quit"


def test_quit_skips_the_libraries_destructors(program):
	out = subprocess.run([str(program)], capture_output=True, text=True)
	assert out.returncode == 0
	assert "game handler" in out.stdout
	assert "library destructor" not in out.stdout


def test_other_exits_unchanged(program):
	out = subprocess.run([str(program), "plain"], capture_output=True, text=True)
	assert out.returncode == 0
	assert "game handler" in out.stdout and "library destructor" in out.stdout


def test_quit_paths_use_it():
	for line in ('platform_log("quit from the menus");', 'platform_release_window();\n\tPLATFORM_EXIT_SUCCESS();'):
		assert line in SOURCE
	assert re.search(r'platform_log\("quit from the menus"\);\s*PLATFORM_EXIT_SUCCESS\(\);', SOURCE)
