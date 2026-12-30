"""Halo 2's levels and hopper rules as the game reads them from the site
(port/linux/src/delta_profile.c): the ratings service's answer (GET
/v2/ratings/players/<account>: this copy's level per playlist, the title's
alone, 1 to 50), and the hopper rules a Halo 2 playlist may carry on
/v1/match (required_level, always_listed), never a level there.

Needs a C compiler; no game assets."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
MONOCYPHER = ROOT / "port" / "third_party" / "monocypher"

PROGRAM = r"""
#include "social.h"
#include "delta_profile.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	char playlists[4][SOCIAL_MATCH_ID_SIZE];
	int levels[4], count;
	static struct social_match match;

	/* ---------- the ratings service's answer */
	count = delta_profile_parse_ratings(
		"{\"account_id\": \"00112233445566778899aabbccddeeff\", \"items\": ["
		"{\"title\": \"halo2\", \"playlist\": \"h2_team_slayer\", \"model\": \"h2_levels\", \"level\": 12,"
		" \"highest_level\": 14, \"games\": 30, \"wins\": 17, \"updated_at\": 5},"
		"{\"title\": \"halo3\", \"playlist\": \"h3_team_slayer\", \"model\": \"h3_skill\", \"level\": 30},"
		"{\"title\": \"halo2\", \"playlist\": \"h2_rumble_pit\", \"level\": 1},"
		"{\"title\": \"halo2\", \"playlist\": \"h2_big\", \"level\": 0},"
		"{\"title\": \"halo2\", \"playlist\": \"h2_odd\", \"level\": 51}],"
		" \"next\": null, \"titles\": {\"halo3\": {\"rank\": 3}}}", "halo2", playlists, levels, 4);
	CHECK(count == 2, "Halo 2's levels alone, 1 to 50");
	CHECK(!strcmp(playlists[0], "h2_team_slayer") && levels[0] == 12, "a playlist's level");
	CHECK(!strcmp(playlists[1], "h2_rumble_pit") && levels[1] == 1, "level 1");
	CHECK(delta_profile_parse_ratings("{\"items\": [], \"next\": null, \"hidden\": true}", "halo2", playlists, levels, 4) == 0,
		"a hidden record: none");
	CHECK(delta_profile_parse_ratings("{\"error\": {\"code\": \"not_found\"}}", "halo2", playlists, levels, 4) == -1,
		"an error: not an answer");
	CHECK(delta_profile_parse_ratings("nope", "halo2", playlists, levels, 4) == -1, "not JSON");
	CHECK(delta_profile_parse_ratings("{\"items\": [{\"title\": \"halo2\", \"playlist\": \"a\", \"level\": 3},"
		" {\"title\": \"halo2\", \"playlist\": \"b\", \"level\": 4}]}", "halo2", playlists, levels, 1) == 1,
		"no more than room for");

	/* ---------- /v1/match: Halo 2's hopper rules, never a level */
	CHECK(delta_profile_parse_match("{\"playlists\": [{\"id\": \"h2_ranked\", \"name\": \"Ranked\", \"teams\": 2,"
		" \"min_players\": 2, \"max_players\": 8, \"largest_party\": 4, \"searching\": 3, \"level\": 9,"
		" \"required_level\": 3, \"always_listed\": false},"
		" {\"id\": \"h2_open\", \"name\": \"Open\", \"required_level\": 12, \"always_listed\": true},"
		" {\"id\": \"h2_plain\", \"name\": \"Plain\", \"required_level\": -2}]}", &match), "the playlists read");
	CHECK(match.playlist_count == 3, "three playlists");
	CHECK(match.playlists[0].required_level == 3 && !match.playlists[0].always_listed && !match.playlists[0].level,
		"a required level; a level on /v1/match isn't taken");
	CHECK(match.playlists[1].required_level == 7 && match.playlists[1].always_listed, "past 7: 7; always listed");
	CHECK(!match.playlists[2].required_level && !match.playlists[2].always_listed, "none: listed to everyone");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = sorted(SERVICES.glob("*.c")) + [SERVICES / "adapters" / "halo2_core_stubs.c",
                                          SERVICES / "adapters" / "halo3_core_stubs.c",
                                          SRC / "social.c", SRC / "discord_activity.c", SRC / "game_files.c",
                                          ROOT / "port" / "common" / "content" / "game" / "content_sha256.c",
                                          MONOCYPHER / "monocypher.c", MONOCYPHER / "monocypher-ed25519.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_levels_read(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "levels_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "levels_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    # (delta_profile.c is the game list's: HALO_GAME_BROWSER)
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", f"-I{MONOCYPHER}", "-o",
                    str(binary), str(source), str(SRC / "delta_profile.c")] + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo1_asks_no_ranks():
    # (the levels are asked only by another title's copy, after its playlists)
    source = (SRC / "browser.c").read_text(encoding="utf-8")
    assert "if (parsed && title && linked && !matchmaking.ratings_absent && elapsed(matchmaking.ratings_failed, RATINGS_RETRY))" in source


def test_ranks_off_degrade():
    # (a site without the service, or an answer that isn't its, is not asked
    # again; a failure otherwise waits before the next ask)
    source = (SRC / "browser.c").read_text(encoding="utf-8")
    body = source[source.index("static void update_match_levels"):]
    body = body[:body.index("\n}\n")]
    assert "status == 404 || status == 501 || (status == 200 && count < 0)" in body
    assert "matchmaking.ratings_failed = p2p_now();" in body
    assert '"/v2/ratings/players/"' in source
