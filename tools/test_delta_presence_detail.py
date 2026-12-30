"""Presence detail, as keys, for Halo 2 and on friends' rows
(port/linux/src/delta_services/delta_presence.c and delta_social.c,
port/linux/src/delta_profile.c, Halo 2's port/linux/game/halo2/h2_menu.c):

- the detail goes as keys after the rest (delta_presence_detail_fields, as
  Halo 3's does): Halo 2's campaign difficulty ("heroic") and a playlist's
  stage, never words a player typed; Halo 1 says none;
- a friend's detail from the friends state (any title's: "difficulty",
  "coop", "game_type") goes on their line after the activity in words
  ("Campaign, Co-op, Heroic"); a key not known says nothing;
- Halo 2 says it only with debug.presence_detail on, and the Legacy wire
  never hears of it.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
GAME = ROOT / "port" / "linux" / "game"

PROGRAM = r"""
#include "delta_services.h"
#include "delta_social.h"
#include "delta_presence.h"
#include "titles.h"
#include "social.h"
#include "delta_profile.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const STATE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\"},"
	" \"friends\": ["
	"{\"handle\": \"tucker\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"campaign\", \"difficulty\": \"heroic\","
	" \"coop\": true},"
	"{\"handle\": \"caboose\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"campaign\"},"
	"{\"handle\": \"grif\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"custom\", \"game_type\": \"team_slayer\"},"
	"{\"handle\": \"simmons\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"custom\", \"game_type\": \"Mine \\\"lol\\\"\"}"
	"], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"a\"}";

static struct social_state parsed;

static int title(void) { return TITLE_HALO2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "church"); return 1; }
static int state(struct social_state *out, int *serial) { *out = parsed; *serial = 1; return DELTA_SERVICE_OK; }

static struct delta_services_backend backend;

static int has_status(struct delta_social_friend *rows, int count, const char *status)
{
	int index;

	for (index = 0; index < count; index++)
	{
		if (!strcmp(rows[index].status, status))
			return 1;
	}
	return 0;
}

int main(void)
{
	struct delta_social_friend rows[8];
	struct delta_presence_detail detail;
	char fields[256];
	int count;

	CHECK(!strcmp(delta_presence_difficulty_key(2), "heroic") && !delta_presence_difficulty_key(4)[0] &&
		!delta_presence_difficulty_key(-1)[0], "difficulty keys");
	CHECK(!strcmp(delta_presence_difficulty_words("legendary"), "Legendary") && !delta_presence_difficulty_words("x")[0] &&
		!delta_presence_difficulty_words(NULL)[0], "difficulty words");
	CHECK(!strcmp(delta_presence_game_type_words("team_slayer"), "Team Slayer") &&
		!delta_presence_game_type_words("mine")[0], "game type words");

	memset(&detail, 0, sizeof(detail));
	detail.difficulty = delta_presence_difficulty_key(2);
	CHECK(delta_presence_detail_fields(fields, sizeof(fields), TITLE_HALO2, &detail) > 0 &&
		!strcmp(fields, ", \"difficulty\": \"heroic\""), "Halo 2's campaign");
	memset(&detail, 0, sizeof(detail));
	detail.stage = "playing";
	CHECK(delta_presence_detail_fields(fields, sizeof(fields), TITLE_HALO2, &detail) > 0 &&
		!strcmp(fields, ", \"stage\": \"playing\""), "Halo 2's playlist game");
	CHECK(delta_presence_detail_fields(fields, sizeof(fields), TITLE_HALO1, &detail) == 0 && !fields[0], "Halo 1: none");

	backend.title = title;
	backend.profile_linked = linked;
	backend.social_state = state;
	delta_services_use(&backend);
	CHECK(delta_profile_parse_social(STATE, &parsed) == 1 && !strcmp(parsed.friends[0].difficulty, "heroic") &&
		parsed.friends[0].coop && !strcmp(parsed.friends[2].game_type, "team_slayer"), "read");
	count = delta_social_people(TITLE_HALO2, rows, 8);
	CHECK(count == 4, "the rows");
	CHECK(has_status(rows, count, "Campaign, Co-op, Heroic"), "a friend's line with their detail");
	CHECK(has_status(rows, count, "Campaign"), "none said: as before");
	CHECK(has_status(rows, count, "Custom game, Team Slayer"), "a game type's words");
	CHECK(has_status(rows, count, "Custom game"), "a key not known: nothing more");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = [SERVICES / "delta_services.c", SERVICES / "delta_social.c", SERVICES / "delta_presence.c", SERVICES / "delta_titles.c",
           SERVICES / "delta_identity.c", SRC / "social.c", SRC / "discord_activity.c", SRC / "delta_profile.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_presence_detail(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "presence_detail_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "presence_detail_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo2_says_it_only_with_the_debug_setting():
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    presence = menu[menu.index("static void h2_menu_presence_update(void)"):]
    presence = presence[:presence.index("\n}\n")]
    assert 'config_boolean("debug.presence_detail")' in presence
    assert "delta_presence_detail_fields(members, (int)sizeof(members), TITLE_HALO2, &detail)" in presence
    assert "browser_presence_detail(TITLE_HALO2, members);" in presence
    config = (SRC / "port_config.c").read_text(encoding="utf-8")
    assert '{ "debug.presence_detail", _config_boolean, "false"' in config
    # (Halo 1's copy says no detail, and the network game's code never sees it)
    assert "browser_presence_detail" not in (GAME / "discord_game.c").read_text(encoding="utf-8")
    for path in (ROOT / "source" / "networking").glob("*.c"):
        assert "presence_detail" not in path.read_text(encoding="utf-8", errors="replace"), path.name
