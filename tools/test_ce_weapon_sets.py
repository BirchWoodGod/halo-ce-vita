"""Weapon sets on the Custom Edition wire (#3945). Custom Edition numbers
them as Halo PC does, normal to human 0 to 9, then covenant 10, classic 11
and heavy 12; ours has the Xbox's No Grenades at 10, before those three.
ce_messages.c maps them both ways, and the server's settings
(server_ce.c) and a joined game's (ce_session.c) go through it."""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HOST = ROOT / "port" / "linux" / "host"
# (the server's units; their headers are still in HOST)
HOST_UNITS = ROOT / "port" / "common" / "server" / "host"

DRIVER = r"""
#include "ce_messages.h"
#include <stdio.h>

int main(void)
{
	long ours;
	unsigned int theirs;

	for (ours = -1; ours <= 14; ours++)
		printf("%u ", ce_weapon_set_to_ce(ours));
	printf("\n");
	for (theirs = 0; theirs <= 13; theirs++)
		printf("%ld ", ce_weapon_set_from_ce(theirs));
	printf("\n");
	return 0;
}
"""


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    cc = next((shutil.which(n) for n in ("clang", "cc", "gcc") if shutil.which(n)), None)
    if not cc:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("ce_weapons")
    (folder / "driver.c").write_text(DRIVER, encoding="utf-8")
    result = subprocess.run([cc, "-std=gnu11", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror", f"-I{HOST}", str(folder / "driver.c"),
                             str(HOST_UNITS / "ce_messages.c"), "-o", str(folder / "driver"), "-lm"], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    return subprocess.run([str(folder / "driver")], capture_output=True, text=True, check=True).stdout.split("\n")


def test_ours_to_custom_editions(output):
    # (-1 and 14, none: normal; 10, No Grenades: normal; 11 to 13: 10 to 12)
    assert output[0].split() == "0 0 1 2 3 4 5 6 7 8 9 0 10 11 12 0".split()


def test_custom_editions_to_ours(output):
    assert output[1].split() == "0 1 2 3 4 5 6 7 8 9 11 12 13 0".split()


def test_both_sides_of_the_wire_map_them():
    server = (HOST_UNITS / "server_ce.c").read_text(encoding="utf-8")
    assert "settings->universal[16] = ce_weapon_set_to_ce(universal->weapon_set);" in server
    session = (ROOT / "port" / "linux" / "game" / "ce_session.c").read_text(encoding="utf-8")
    assert "universal->weapon_set = ce_weapon_set_from_ce(settings->universal[16]);" in session
    messages = (HOST_UNITS / "ce_messages.c").read_text(encoding="utf-8")
    assert "if (universal[16] < CE_WEAPON_SETS)" in messages
