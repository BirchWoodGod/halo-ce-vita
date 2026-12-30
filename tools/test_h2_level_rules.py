"""Halo 2's matchmaking levels (port/linux/game/halo2/h2_level_rules.h): the
level thresholds and their half-level hold, levels shown 1 to 50, the
built-in matching table and the lowest level read back from it, a party's
levels with guests left out, its search range, and the playlists a
player's access level lists and lets a party search. The numbers are the
Xbox game's (Kirk's Halo 2 decomp, as cited in the header).

The header is compiled with the system's C compiler and its rules run."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "port" / "linux" / "game" / "halo2" / "h2_level_rules.h"

PROGRAM = r"""
#include <stdio.h>
#include "h2_level_rules.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

int main(void)
{
	int failed = 0, k, lowest, start, highest;
	signed char table[H2_LEVEL_TABLE];
	struct h2_level_party party;

	/* the thresholds (network_tuning_defaults.cpp) */
	CHECK(h2_level_threshold(0) == 0);
	CHECK(h2_level_threshold(1) == 100);
	CHECK(h2_level_threshold(7) == 1600);
	CHECK(h2_level_threshold(8) == 2000);
	CHECK(h2_level_threshold(39) == 17500);
	CHECK(h2_level_threshold(40) == 18100);
	CHECK(h2_level_threshold(45) == 26100);
	CHECK(h2_level_threshold(49) == 44500);
	CHECK(h2_level_threshold(50) == H2_RATING_MOST);
	CHECK(h2_level_threshold(127) == H2_RATING_MOST);
	for (k = 1; k < H2_LEVELS; k++)
		CHECK(h2_level_threshold(k) > h2_level_threshold(k - 1));

	/* a rating's level */
	CHECK(h2_level_for_rating(0, 0) == 0);
	CHECK(h2_level_for_rating(99, 0) == 0);
	CHECK(h2_level_for_rating(100, 0) == 1);
	CHECK(h2_level_for_rating(17499, 0) == 38);
	CHECK(h2_level_for_rating(44500, 0) == 49);
	CHECK(h2_level_for_rating(H2_RATING_MOST - 1, 0) == 49);
	/* (the top rating itself: straight to 127, as the original) */
	CHECK(h2_level_for_rating(H2_RATING_MOST, 0) == 127);
	/* (a level held until the rating is half a level under it) */
	CHECK(h2_level_for_rating(800, 5) == 5);
	CHECK(h2_level_for_rating(751, 5) == 5);
	CHECK(h2_level_for_rating(750, 5) == 4);
	CHECK(h2_level_for_rating(700, 5) == 4);
	CHECK(h2_level_for_rating(800, 0) == 4);
	CHECK(h2_level_for_rating(800, H2_LEVEL_NONE) == 4);
	/* (two levels down is no hold) */
	CHECK(h2_level_for_rating(450, 5) == 3);

	/* shown 1 to 50 */
	CHECK(h2_level_shown(H2_LEVEL_NONE) == 0);
	CHECK(h2_level_shown(0) == 1);
	CHECK(h2_level_shown(49) == 50);
	CHECK(h2_level_shown(127) == 50);
	CHECK(h2_level_kept(0) == H2_LEVEL_NONE);
	CHECK(h2_level_kept(1) == 0);
	CHECK(h2_level_kept(50) == 49);
	for (k = 0; k < H2_LEVELS; k++)
		CHECK(h2_level_kept(h2_level_shown(k)) == k);

	/* the built-in table (matchmaking_hopper_defaults.cpp) */
	CHECK(h2_level_default_highest(0) == 5);
	CHECK(h2_level_default_highest(5) == 10);
	CHECK(h2_level_default_highest(6) == 12);
	CHECK(h2_level_default_highest(15) == 21);
	CHECK(h2_level_default_highest(16) == 23);
	CHECK(h2_level_default_highest(25) == 32);
	CHECK(h2_level_default_highest(26) == 34);
	CHECK(h2_level_default_highest(30) == 38);
	CHECK(h2_level_default_highest(31) == 40);
	CHECK(h2_level_default_highest(35) == 44);
	CHECK(h2_level_default_highest(36) == 46);
	CHECK(h2_level_default_highest(117) == 127);
	CHECK(h2_level_default_highest(127) == 127);
	for (k = 0; k < H2_LEVEL_TABLE; k++)
		table[k] = (signed char)h2_level_default_highest(k);
	CHECK(h2_level_table_valid(table));

	/* the lowest level that matches up to a level */
	CHECK(h2_level_lowest_matched(0, NULL) == 0);
	CHECK(h2_level_lowest_matched(5, NULL) == 0);
	CHECK(h2_level_lowest_matched(6, NULL) == 1);
	CHECK(h2_level_lowest_matched(10, NULL) == 5);
	CHECK(h2_level_lowest_matched(20, NULL) == 14);
	CHECK(h2_level_lowest_matched(20, table) == 14);
	for (k = 0; k < H2_LEVEL_TABLE; k++)
		CHECK(h2_level_highest_matched(h2_level_lowest_matched(k, NULL), NULL) >= k);

	/* a playlist's own table: every level matches itself alone */
	for (k = 0; k < H2_LEVEL_TABLE; k++)
		table[k] = (signed char)k;
	CHECK(h2_level_table_valid(table));
	CHECK(h2_level_lowest_matched(20, table) == 20);
	CHECK(h2_level_highest_matched(20, table) == 20);
	table[3] = 2;
	CHECK(!h2_level_table_valid(table));

	/* a player counted at least as high as its machine's highest matches */
	CHECK(h2_level_counted(3, 20, NULL) == 14);
	CHECK(h2_level_counted(18, 20, NULL) == 18);
	CHECK(h2_level_counted(3, H2_LEVEL_NONE, NULL) == 3);
	CHECK(h2_level_counted(H2_LEVEL_NONE, 20, NULL) == H2_LEVEL_NONE);

	/* a party's levels: guests and unrated players left out */
	{
		int levels[4] = { 10, 20, H2_LEVEL_NONE, 30 };
		int guests[4] = { 0, 0, 0, 1 };

		h2_level_party_of(levels, guests, 4, &party);
		CHECK(party.minimum == 10 && party.maximum == 20 && party.average == 15 && party.rated == 2);
		h2_level_party_of(levels, NULL, 4, &party);
		CHECK(party.minimum == 10 && party.maximum == 30 && party.average == 20 && party.rated == 3);
		h2_level_party_of(levels + 2, guests + 2, 2, &party);
		CHECK(party.rated == 0 && party.minimum == H2_LEVEL_NONE && party.maximum == H2_LEVEL_NONE &&
			party.average == H2_LEVEL_NONE);
		CHECK(!h2_level_search_range(&party, NULL, &lowest, &start, &highest));
	}

	/* its search: from the lowest its highest matches, to the highest that matches */
	{
		int levels[2] = { 10, 20 };
		int alone[1] = { 10 };

		h2_level_party_of(levels, NULL, 2, &party);
		CHECK(h2_level_search_range(&party, NULL, &lowest, &start, &highest));
		CHECK(lowest == 14 && start == 14 && highest == 20);
		h2_level_party_of(alone, NULL, 1, &party);
		CHECK(h2_level_search_range(&party, NULL, &lowest, &start, &highest));
		CHECK(lowest == 5 && start == 10 && highest == 16);
	}

	/* a playlist's required level, against the access levels */
	CHECK(h2_playlist_listed(0, 0, 0));
	CHECK(!h2_playlist_listed(3, 0, 2));
	CHECK(h2_playlist_listed(3, 0, 3));
	CHECK(h2_playlist_listed(3, 1, 0));
	{
		int access[3] = { 3, 1, 7 };

		CHECK(h2_playlist_party_allowed(1, access, 3));
		CHECK(!h2_playlist_party_allowed(2, access, 3));
		CHECK(h2_playlist_party_allowed(7, access + 2, 1));
		CHECK(h2_playlist_party_allowed(5, access, 0));
	}
	return failed != 0;
}
"""


def test_h2_level_rules(tmp_path):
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
