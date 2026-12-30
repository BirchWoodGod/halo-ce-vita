"""Halo 3's sign-in record (port/linux/game/halo2/h3_account_rules.h): the
armor proofs a Delta grant (CGRT) and an account mark give, the pieces held
for achievements opened by their own bit alone, and Halo 3's ban bits for
matchmaking and voice. The header is compiled with the system's C compiler
and its rules run."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

PROGRAM = r"""
#include <stdio.h>
#include "h3_account_rules.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

int main(void)
{
	int failed = 0;
	struct h3_account a;
	unsigned proofs;

	/* no grant, no mark: base and the open pieces alone */
	memset(&a, 0, sizeof(a));
	proofs = h3_account_proofs(&a);
	CHECK(proofs == 0);
	CHECK(h3_account_piece_open("base", proofs) && h3_account_piece_open("mp_cqb", proofs));
	CHECK(!h3_account_piece_open("mp_bungie", proofs) && !h3_account_piece_open("mp_ninja", proofs));
	CHECK(!h3_account_piece_open("mp_katana", proofs));
	/* an account mark: the staff chest */
	a.staff = 1;
	proofs = h3_account_proofs(&a);
	CHECK(h3_account_piece_open("bungie", proofs) && !h3_account_piece_open("recon", proofs));
	/* the grant's bits: 0x1 the staff chest, 0x2 Recon */
	memset(&a, 0, sizeof(a));
	a.granted = 1;
	a.unlocks = 0x1;
	CHECK(h3_account_piece_open("mp_bungie", h3_account_proofs(&a)));
	a.unlocks = 0x2;
	proofs = h3_account_proofs(&a);
	CHECK(h3_account_piece_open("mp_recon", proofs) && h3_account_piece_open("ninja", proofs) && !h3_account_piece_open("mp_bungie", proofs));
	/* bits not given for the title do nothing (a grant not checked: none) */
	a.granted = 0;
	CHECK(!h3_account_piece_open("mp_recon", h3_account_proofs(&a)));
	/* each piece held for achievements, its own bit alone */
	a.granted = 1;
	a.unlocks = 0x200;
	proofs = h3_account_proofs(&a);
	CHECK(h3_account_piece_open("mp_katana", proofs));
	CHECK(!h3_account_piece_open("mp_security", proofs) && !h3_account_piece_open("mp_markv", proofs) &&
		!h3_account_piece_open("mp_odst", proofs));
	CHECK(h3_account_piece_bit("mp_security") == 0x100 && h3_account_piece_bit("marathon") == 0x100);
	CHECK(h3_account_piece_bit("katana") == 0x200 && h3_account_piece_bit("mp_mark_v") == 0x400 && h3_account_piece_bit("markv") == 0x400);
	CHECK(h3_account_piece_bit("mp_odst") == 0x800 && h3_account_piece_bit("mp_rogue") == 0x1000 && h3_account_piece_bit("mp_scout") == 0x2000);
	CHECK(h3_account_piece_bit("mp_scythe") == 0x4000 && h3_account_piece_bit("mp_predator") == 0x8000);
	CHECK(h3_account_piece_bit("mp_bungie") == 0 && h3_account_piece_bit("base") == 0 && h3_account_piece_bit(NULL) == 0);
	/* a piece bit never opens a staff or Recon piece, nor every achievement piece (0x4 is not the grant's) */
	a.unlocks = 0xFF00;
	proofs = h3_account_proofs(&a);
	CHECK(!h3_account_piece_open("mp_bungie", proofs) && !h3_account_piece_open("mp_recon", proofs));
	CHECK(!(proofs & ARMOR_UNLOCK_PROOF_ACHIEVEMENT));
	a.unlocks = 0xFFFFFFFFUL;
	CHECK(!(h3_account_proofs(&a) & ARMOR_UNLOCK_PROOF_ACHIEVEMENT));
	/* bans: matchmaking bit 1, voice in matchmaking bit 7 */
	memset(&a, 0, sizeof(a));
	CHECK(!h3_account_matchmaking_banned(&a) && h3_account_voice_allowed(&a, 1));
	a.ban_flags = H3_ACCOUNT_BAN_MATCHMAKING;
	CHECK(h3_account_matchmaking_banned(&a) && h3_account_voice_allowed(&a, 1));
	a.ban_flags = H3_ACCOUNT_BAN_VOICE;
	CHECK(!h3_account_matchmaking_banned(&a) && !h3_account_voice_allowed(&a, 1) && h3_account_voice_allowed(&a, 0));
	CHECK(H3_ACCOUNT_BAN_MATCHMAKING == 2 && H3_ACCOUNT_BAN_VOICE == 0x80);
	printf("%s\n", failed ? "FAILED" : "ok");
	return failed != 0;
}
"""


@pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")
def test_h3_account_rules(tmp_path):
    source = tmp_path / "rules.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "rules"
    subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(HALO2), str(source), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip() == "ok"
