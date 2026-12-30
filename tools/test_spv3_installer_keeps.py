"""Tests that ADD SPV3, run again, never writes over a file in SPV3's folder
that isn't its release's without the player's yes
(port/common/modes/spv3/host/spv3_installer.c): such a file is kept and counted for the
setup screen's question, a missing one is still written, and the yes counts
for one run.

The installer is built as its fuzz target builds it
(tools/tests/host_fuzz/spv3_release), with that target's own small test
release (seeds/test_release.zip): none of SPV3's files.
"""
import json
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FUZZ = ROOT / "tools" / "tests" / "host_fuzz" / "spv3_release"
TARGET = json.loads((FUZZ / "target.json").read_text())
RELEASE = FUZZ / "seeds" / "test_release.zip"

MAIN = r'''
#include <stdio.h>
#include <stdlib.h>
#include "spv3_installer.h"

void platform_log(const char *format, ...)
{
	(void)format;
}

/* <release> <destination> <replace>: "<ok> <kept> <names>" */
int main(int argc, char **argv)
{
	char error[512] = "", names[200] = "";
	int ok, kept;

	if (argc < 4)
		return 2;
	spv3_installer_replace_others(atoi(argv[3]));
	ok = spv3_installer_install(argv[1], argv[2], NULL, NULL, error, (int)sizeof(error));
	kept = spv3_installer_kept(names, (int)sizeof(names));
	printf("%d %d %s\n", ok, kept, names);
	return 0;
}
'''


@pytest.fixture(scope="module")
def installer(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("spv3_installer_keeps")
    (folder / "main.c").write_text(MAIN, encoding="utf-8")
    command = [compiler, *TARGET["flags"], *[f"-I{ROOT / include}" for include in TARGET["includes"]],
        "-o", str(folder / "test"), str(folder / "main.c"), *[str(ROOT / source) for source in TARGET["sources"]]]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode:
        pytest.skip("the installer doesn't build alone here: " + built.stderr[-400:])

    def install(destination, replace=0):
        output = subprocess.run([str(folder / "test"), str(RELEASE), str(destination), str(replace)], check=True,
            capture_output=True, text=True).stdout.strip().split(" ", 2)
        return int(output[0]), int(output[1]), output[2] if len(output) > 2 else ""

    return install


def test_a_file_that_isnt_the_releases_is_kept_until_the_player_says_yes(installer, tmp_path):
    level = tmp_path / "assets_halo" / "spv3" / "test.yelo"
    script = tmp_path / "lua" / "spv3" / "modules" / "test.lua"

    # (a first install writes everything; nothing to ask)
    assert installer(tmp_path) == (1, 0, "")
    right = level.read_bytes()
    assert len(right) == 3000 and script.stat().st_size == 50

    # (right files: kept, nothing to ask)
    assert installer(tmp_path) == (1, 0, "")

    # (another version's file, of another size: kept as it is, and counted)
    other = b"another version's level" * 200
    level.write_bytes(other)
    assert installer(tmp_path) == (1, 1, "test.yelo")
    assert level.read_bytes() == other
    assert not level.with_name("test.yelo.part").exists()

    # (one of the release's size with other bytes: the same)
    changed = bytes(3000)
    level.write_bytes(changed)
    assert installer(tmp_path) == (1, 1, "test.yelo")
    assert level.read_bytes() == changed

    # (a missing file beside it is still written)
    script.unlink()
    assert installer(tmp_path) == (1, 1, "test.yelo")
    assert script.stat().st_size == 50 and level.read_bytes() == changed

    # (the player's yes: the release's file is back)
    assert installer(tmp_path, replace=1) == (1, 0, "")
    assert level.read_bytes() == right

    # (the yes counted for that run alone)
    level.write_bytes(other)
    assert installer(tmp_path) == (1, 1, "test.yelo")
    assert level.read_bytes() == other


def test_both_kinds_of_file_are_counted(installer, tmp_path):
    assert installer(tmp_path) == (1, 0, "")
    (tmp_path / "assets_halo" / "spv3" / "test.yelo").write_bytes(b"x")
    (tmp_path / "lua" / "spv3" / "modules" / "test.lua").write_bytes(b"-- mine\n")
    assert installer(tmp_path) == (1, 2, "test.lua and test.yelo")
    assert (tmp_path / "lua" / "spv3" / "modules" / "test.lua").read_bytes() == b"-- mine\n"
    assert installer(tmp_path, replace=1) == (1, 0, "")
    assert (tmp_path / "lua" / "spv3" / "modules" / "test.lua").stat().st_size == 50
