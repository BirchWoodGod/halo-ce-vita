"""Halo 3's armor unlocks (port/linux/src/armor_unlock_rules.h): what each
piece needs on Delta. The staff chest needs an account mark; Recon and the
achievement and gamerscore pieces stay locked until a grant or achievements
can carry them, and Hayabusa until a grant or skulls can; the campaign
pieces and base are open.

The header is compiled with the system's C compiler and its rules run."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "port" / "linux" / "src" / "armor_unlock_rules.h"

PROGRAM = r"""
#include <stdio.h>
#include "armor_unlock_rules.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

int main(void)
{
	int failed = 0;
	unsigned staff = ARMOR_UNLOCK_PROOF_STAFF, none = 0;

	/* the pieces, by MCC's names and the Xbox 360's */
	CHECK(armor_unlock_of("mp_bungie") == ARMOR_UNLOCK_STAFF);
	CHECK(armor_unlock_of("bungie") == ARMOR_UNLOCK_STAFF);
	CHECK(armor_unlock_of("mp_recon") == ARMOR_UNLOCK_GRANT);
	CHECK(armor_unlock_of("mp_ninja") == ARMOR_UNLOCK_GRANT);
	CHECK(armor_unlock_of("mp_katana") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_security") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("marathon") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_mark_v") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("markv") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_odst") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_rogue") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_scout") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_scythe") == ARMOR_UNLOCK_ACHIEVEMENT);
	CHECK(armor_unlock_of("mp_predator") == ARMOR_UNLOCK_ACHIEVEMENT);
	/* Hayabusa: the original's skulls, locked until a grant carries it */
	CHECK(armor_unlock_of("mp_hayabusa") == ARMOR_UNLOCK_SKULLS);
	CHECK(armor_unlock_of("ryu") == ARMOR_UNLOCK_SKULLS);
	/* campaign pieces, base and anything else: open */
	CHECK(armor_unlock_of("mp_eva") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of("mp_eod") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of("mp_cqb") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of("cobra") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of("mp_raptor") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of("mp_blades") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of("base") == ARMOR_UNLOCK_OPEN);
	CHECK(armor_unlock_of(NULL) == ARMOR_UNLOCK_OPEN);
	/* who opens what */
	CHECK(armor_unlock_open(ARMOR_UNLOCK_OPEN, none));
	CHECK(!armor_unlock_open(ARMOR_UNLOCK_STAFF, none));
	CHECK(armor_unlock_open(ARMOR_UNLOCK_STAFF, staff));
	CHECK(!armor_unlock_open(ARMOR_UNLOCK_GRANT, staff));
	CHECK(!armor_unlock_open(ARMOR_UNLOCK_ACHIEVEMENT, staff));
	CHECK(!armor_unlock_open(ARMOR_UNLOCK_SKULLS, ~0u));
	CHECK(!armor_unlock_open(NUMBER_OF_ARMOR_UNLOCKS, ~0u));
	/* the marks: developer, tester, owner; nothing else */
	CHECK(armor_unlock_marked(0x01000000UL));
	CHECK(armor_unlock_marked(0x02000000UL));
	CHECK(armor_unlock_marked(0x04000000UL));
	CHECK(!armor_unlock_marked(0x0000003FUL));
	CHECK(!armor_unlock_marked(0x80000000UL));
	return failed != 0;
}
"""


def test_armor_unlock_rules(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "rules.c"
    source.write_text(PROGRAM, encoding="utf-8")
    program = tmp_path / "rules"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(HEADER.parent), str(source), "-o", str(program)],
                   check=True)
    result = subprocess.run([str(program)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
