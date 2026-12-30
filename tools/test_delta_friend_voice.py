"""The voice flag on friend rows (port/linux/src/delta_services/delta_social.c
and delta_presence.c, port/linux/src/delta_profile.c, Halo 2's FRIENDS in
port/linux/game/halo2/h2_menu.c):

- a friend's "voice" in the friends state (newer sites') is read, and an
  online friend with it gets DELTA_FRIEND_VOICE, Halo 2's friend record's
  voice flag (online_friends.cpp: online_friend_state_get_flags, 0x2);
  offline or not said, no flag;
- this copy says "voice": true with its presence only for a title other
  than Halo 1 and only while its voice chat is on, so Halo 1's request
  and a copy with voice off send what they always did;
- Halo 2's FRIENDS adds "Voice" to the row of a friend with the flag.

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
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"menus\", \"voice\": true},"
	"{\"handle\": \"caboose\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\", \"activity\": \"menus\"},"
	"{\"handle\": \"grif\", \"display\": \"\", \"since\": 1, \"online\": false, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"voice\": true}"
	"], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"a\"}";

static struct social_state parsed;

static int title(void) { return TITLE_HALO2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "church"); return 1; }
static int state(struct social_state *out, int *serial) { *out = parsed; *serial = 1; return DELTA_SERVICE_OK; }

static struct delta_services_backend backend;

int main(void)
{
	char fields[256], before[256];
	int length;

	backend.title = title;
	backend.profile_linked = linked;
	backend.social_state = state;
	delta_services_use(&backend);

	CHECK(delta_profile_parse_social(STATE, &parsed) == 1 && parsed.friend_count == 3, "the state read");
	CHECK(parsed.friends[0].voice == 1 && parsed.friends[1].voice == 0, "voice read; not said is 0");
	CHECK((delta_social_flags(TITLE_HALO2, "tucker") & DELTA_FRIEND_VOICE) != 0, "online with voice: the flag");
	CHECK(!(delta_social_flags(TITLE_HALO2, "caboose") & DELTA_FRIEND_VOICE), "not said: none");
	CHECK(!(delta_social_flags(TITLE_HALO2, "grif") & DELTA_FRIEND_VOICE), "offline: none");

	/* (this copy's presence) */
	length = delta_presence_fields_lobby(fields, sizeof(fields), TITLE_HALO2, DELTA_ACTIVITY_MENUS, "", DELTA_LOBBY_NONE);
	snprintf(before, sizeof(before), "%s", fields);
	CHECK(delta_presence_add_voice(fields, sizeof(fields), length, TITLE_HALO2, 0) == length && !strcmp(fields, before),
		"voice off: as before");
	CHECK(delta_presence_add_voice(fields, sizeof(fields), length, TITLE_HALO2, 1) > length &&
		strstr(fields, ", \"voice\": true") && !strncmp(fields, before, strlen(before)), "voice on: said, after the rest");
	length = delta_presence_fields_lobby(fields, sizeof(fields), TITLE_HALO1, DELTA_ACTIVITY_MENUS, "", DELTA_LOBBY_NONE);
	snprintf(before, sizeof(before), "%s", fields);
	CHECK(delta_presence_add_voice(fields, sizeof(fields), length, TITLE_HALO1, 1) == length && !strcmp(fields, before),
		"Halo 1: never");
	CHECK(delta_presence_add_voice(fields, sizeof(fields), -1, TITLE_HALO2, 1) == -1, "nothing to add to");
	length = delta_presence_fields_lobby(fields, 40, TITLE_HALO2, DELTA_ACTIVITY_MENUS, "", DELTA_LOBBY_NONE);
	CHECK(length < 0 || delta_presence_add_voice(fields, 40, length, TITLE_HALO2, 1) == -1, "no room: -1");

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


def test_friend_voice(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "friend_voice_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "friend_voice_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo2_says_and_shows_the_voice_flag():
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    presence = menu[menu.index("static void h2_menu_presence_update(void)"):]
    presence = presence[:presence.index("\n}\n")]
    assert "browser_presence_voice(h2_voice_on());" in presence
    rows = menu[menu.index("static void h2_menu_social_friend_rows(struct h2_menu_file_screen *shown, long *count)\n{"):]
    rows = rows[:rows.index("\n}\n")]
    assert "DELTA_FRIEND_VOICE" in rows and 'h2_menu_words("Voice")' in rows
    # (Halo 1's own presence never says it)
    discord = (GAME / "discord_game.c").read_text(encoding="utf-8")
    assert "browser_presence_voice" not in discord
