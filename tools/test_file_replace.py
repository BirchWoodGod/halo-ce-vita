"""A file the game writes whole (the networks list's cache, a Chupathingy
Maps file kept, a map share's text, a saved game type) goes to a temporary
file beside it, which is then put in place over the old one in one step
(posix_replace_file: rename, or MoveFileExA with MOVEFILE_REPLACE_EXISTING
on Windows). The writes removed the old file first when rename refused,
which on Windows is always, so a crash between the two lost the file; and
their temporaries had fixed names (.new, .tmp), which two copies of the game
writing one file shared. The temporary is named for the process now
(posix_temporary_path).

The helper is compiled from posix_files.c; the writes are read for it."""
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
WRITES = {
    "networks_game.c": SRC / "networks_game.c",
    "map_repo_game.c": SRC / "map_repo_game.c",
    "map_share_files.c": SRC / "map_share_files.c",
    "gametype_folder.c": ROOT / "port" / "common" / "content" / "host" / "gametype_folder.c",
}

PROGRAM = r"""
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "port/linux/src/posix.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(int argc, char **argv)
{
	char temporary[64], expected[64], text[16] = {0};
	FILE *file;

	(void)argc;
	/* (named for this process, beside the file) */
	CHECK(posix_temporary_path(argv[1], temporary, sizeof(temporary)));
	snprintf(expected, sizeof(expected), "%s.%ld.new", argv[1], (long)getpid());
	CHECK(!strcmp(temporary, expected));
	/* (too long: refused, not cut short) */
	CHECK(!posix_temporary_path(argv[1], temporary, (posix_ulong)strlen(argv[1]) + 3));
	/* (put in place over the old file) */
	CHECK(posix_temporary_path(argv[1], temporary, sizeof(temporary)));
	CHECK((file = fopen(temporary, "wb")) && fputs("new", file) >= 0 && !fclose(file));
	CHECK(!posix_replace_file(temporary, argv[1]));
	CHECK((file = fopen(argv[1], "rb")) && fread(text, 1, sizeof(text) - 1, file) == 3 && !fclose(file));
	CHECK(!strcmp(text, "new"));
	CHECK(!(file = fopen(temporary, "rb")));
	return 0;
}
"""


def test_the_helper(tmp_path):
    if sys.platform == "win32":
        pytest.skip("built against the POSIX file layer")
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "replace.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "replace"
    subprocess.run([cc, "-std=gnu11", "-D_GNU_SOURCE", "-Wall", "-Werror", "-I", str(ROOT), str(source), str(SRC / "posix_files.c"),
                    "-o", str(binary)], check=True)
    (tmp_path / "f").write_text("old")
    result = subprocess.run([str(binary), "f"], capture_output=True, text=True, cwd=tmp_path)
    assert result.returncode == 0, result.stdout


def test_windows_names_the_temporary_for_its_process_too():
    windows = (ROOT / "port" / "windows" / "src" / "win32_files.c").read_text(encoding="utf-8")
    start = windows.index("int posix_temporary_path(")
    assert "GetCurrentProcessId()" in windows[start:windows.index("\n}\n", start)]


@pytest.mark.parametrize("name", sorted(WRITES))
def test_each_write_replaces_in_one_step(name):
    text = WRITES[name].read_text(encoding="utf-8")
    assert "posix_temporary_path(path, temporary," in text
    assert "posix_replace_file(temporary, path)" in text
    # (no fixed temporary names, and no old file removed to make room)
    assert '"%s.new"' not in text and '"%s.tmp"' not in text and '".new"' not in text
    assert "remove(path);\n\t\tok = rename(temporary, path)" not in text
    assert "remove(path);\n\tif (!ok || rename(temporary, path)" not in text
    assert "!remove(path) && !rename(temporary, path)" not in text


def test_the_delta_cache_replaces_in_one_step_on_desktop():
    # (consoles without the game list build delta.c without the desktop's
    # file layer, and keep their own rename)
    text = (SRC / "delta.c").read_text(encoding="utf-8")
    start = text.index("static void delta_cache_write(")
    write = text[start:text.index("\n}\n", start)]
    desktop = write[write.index("#ifdef HALO_GAME_BROWSER"):]
    assert desktop.index("posix_temporary_path(path, temporary, sizeof(temporary))") < desktop.index("#else")
    second = desktop.index("#ifdef HALO_GAME_BROWSER", 10)
    assert desktop.index("ok = ok && posix_replace_file(temporary, path) == 0;", second) < desktop.index("#else", second)
