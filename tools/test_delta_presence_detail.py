"""Presence activity with its detail, for Halo 1 and Halo 2
(port/linux/src/delta_services/delta_presence.c and delta_social.c,
port/linux/src/discord_activity.c, port/linux/game/discord_game.c, Halo 2's
port/linux/game/halo2/h2_menu.c):

- a detail goes only when it is plain (1 to 64 bytes, no quote, backslash
  or control character), after the rest, for any title; none leaves the
  fields as they were;
- Halo 1's detail is the game's own words: "Slayer on Blood Gulch", "Team
  Slayer on ...", "Heroic", "Co-op, Legendary", nothing in the menus;
- a friend's detail from the friends state goes on their line after the
  activity ("Campaign, Heroic");
- both titles say it only with debug.presence_detail on, and the Legacy
  wire never hears of it.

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
#include "discord_activity.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const STATE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\"},"
	" \"friends\": ["
	"{\"handle\": \"tucker\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"campaign\", \"detail\": \"Heroic\"},"
	"{\"handle\": \"caboose\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"campaign\"}"
	"], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"a\"}";

static struct social_state parsed;

static int title(void) { return TITLE_HALO2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "church"); return 1; }
static int state(struct social_state *out, int *serial) { *out = parsed; *serial = 1; return DELTA_SERVICE_OK; }

static struct delta_services_backend backend;

int main(void)
{
	struct delta_social_friend rows[4];
	struct discord_activity_game game;
	char fields[256], before[256], text[96];
	int length, count;

	CHECK(delta_presence_detail_plain("Slayer on Blood Gulch") && delta_presence_detail_plain("Caf\xc3\xa9"), "plain");
	CHECK(!delta_presence_detail_plain("") && !delta_presence_detail_plain(NULL) && !delta_presence_detail_plain("a\"b") &&
		!delta_presence_detail_plain("a\\b") && !delta_presence_detail_plain("a\nb") &&
		!delta_presence_detail_plain("0123456789012345678901234567890123456789012345678901234567890123456789"), "not plain");

	length = delta_presence_fields_lobby(fields, sizeof(fields), TITLE_HALO1, DELTA_ACTIVITY_CAMPAIGN, "", DELTA_LOBBY_NONE);
	snprintf(before, sizeof(before), "%s", fields);
	CHECK(delta_presence_add_detail(fields, sizeof(fields), length, "") == length && !strcmp(fields, before), "none: as before");
	CHECK(delta_presence_add_detail(fields, sizeof(fields), length, "a\"b") == length && !strcmp(fields, before),
		"not plain: as before");
	CHECK(delta_presence_add_detail(fields, sizeof(fields), length, "Heroic") > length &&
		!strncmp(fields, before, strlen(before)) && strstr(fields, ", \"detail\": \"Heroic\""), "Halo 1's, after the rest");
	length = delta_presence_fields_lobby(fields, 30, TITLE_HALO1, DELTA_ACTIVITY_CAMPAIGN, "", DELTA_LOBBY_NONE);
	CHECK(delta_presence_add_detail(fields, 30, length, "Legendary on a long day") == -1 && !fields[0], "no room");
	CHECK(!strcmp(delta_presence_difficulty_words(2), "Heroic") && !delta_presence_difficulty_words(4)[0], "difficulties");

	memset(&game, 0, sizeof(game));
	game.screen = DISCORD_SCREEN_CAMPAIGN;
	game.difficulty = 3;
	CHECK(discord_activity_presence_detail(&game, text, sizeof(text)) > 0 && !strcmp(text, "Legendary"), "the campaign");
	game.coop = 1;
	CHECK(discord_activity_presence_detail(&game, text, sizeof(text)) > 0 && !strcmp(text, "Co-op, Legendary"), "co-op");
	memset(&game, 0, sizeof(game));
	game.screen = DISCORD_SCREEN_MULTIPLAYER;
	game.mode = DISCORD_MODE_SLAYER;
	snprintf(game.map, sizeof(game.map), "%s", "bloodgulch");
	CHECK(discord_activity_presence_detail(&game, text, sizeof(text)) > 0 && !strcmp(text, "Slayer on Blood Gulch"),
		"multiplayer");
	game.teams = 1;
	CHECK(discord_activity_presence_detail(&game, text, sizeof(text)) > 0 && !strcmp(text, "Team Slayer on Blood Gulch"),
		"team slayer");
	game.screen = DISCORD_SCREEN_MENUS;
	CHECK(discord_activity_presence_detail(&game, text, sizeof(text)) == 0 && !text[0], "the menus: none");

	backend.title = title;
	backend.profile_linked = linked;
	backend.social_state = state;
	delta_services_use(&backend);
	CHECK(delta_profile_parse_social(STATE, &parsed) == 1 && !strcmp(parsed.friends[0].detail, "Heroic"), "read");
	count = delta_social_friends(TITLE_HALO2, rows, 4);
	CHECK(count == 2, "the rows");
	count = delta_social_people(TITLE_HALO2, rows, 4);
	CHECK(count == 2 && (!strcmp(rows[0].status, "Campaign, Heroic") || !strcmp(rows[1].status, "Campaign, Heroic")),
		"a friend's line with their detail");
	CHECK(!strcmp(rows[0].status, "Campaign") || !strcmp(rows[1].status, "Campaign"), "none said: as before");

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


def test_both_titles_say_it_only_with_the_debug_setting():
    discord = (GAME / "discord_game.c").read_text(encoding="utf-8")
    assert 'config_boolean("debug.presence_detail")' in discord and "browser_presence_detail(detail);" in discord
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    presence = menu[menu.index("static void h2_menu_presence_update(void)"):]
    presence = presence[:presence.index("\n}\n")]
    assert 'config_boolean("debug.presence_detail")' in presence and "browser_presence_detail(detail);" in presence
    config = (SRC / "port_config.c").read_text(encoding="utf-8")
    assert '{ "debug.presence_detail", _config_boolean, "false"' in config
    # (the network game's code never sees it)
    for path in (ROOT / "source" / "networking").glob("*.c"):
        assert "presence_detail" not in path.read_text(encoding="utf-8", errors="replace"), path.name
