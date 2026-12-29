"""Joining a friend and their title (port/linux/src/social.c, delta_profile.c,
delta_services/delta_social.c).

- the friends state's "title" is read by its key (none is 0, one this
  build doesn't know -1), and nothing else of a friend's row changes;
- a friend's line names another title ("Playing Halo 3"),
  as Halo 1's Guide and Halo 2's FRIENDS show it; with no title said, or
  their own title, the line is as before (Halo 1's Guide unchanged);
- A on a friend: a friend in the same title is asked of the site (the
  invite join takes its link), one in another title is only named, one
  offline or not in a game gets the site's own words; the site's refusal
  line comes back as it is;
- Halo 1's requests stay byte for byte (no title field is sent for Halo 1).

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
#include "delta_titles.h"
#include "social.h"
#include "delta_profile.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const STATE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\"},"
	" \"friends\": ["
	"{\"handle\": \"tucker\", \"display\": \"Tucker\", \"since\": 1, \"online\": true, \"playing\": true,"
	" \"joinable\": true, \"game\": {\"name\": \"Tucker's game\", \"map\": \"lockout\", \"engine\": 2,"
	" \"teams\": false, \"players\": 2, \"maximum_players\": 16}, \"title\": \"halo2\","
	" \"title_name\": \"Project Ark (Halo 2)\", \"activity\": \"multiplayer\"},"
	"{\"handle\": \"caboose\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo3\", \"title_name\": \"Project Ark (Halo 3)\","
	" \"activity\": \"menus\"},"
	"{\"handle\": \"donut\", \"display\": \"Donut\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo1\", \"title_name\": \"Halo\", \"activity\": \"menus\"},"
	"{\"handle\": \"simmons\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": true,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo2\"},"
	"{\"handle\": \"grif\", \"display\": \"\", \"since\": 1, \"online\": false, \"playing\": false,"
	" \"joinable\": false, \"game\": null},"
	"{\"handle\": \"sarge\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null, \"title\": \"halo9\"}"
	"], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"abc\"}";

/* the same state as a site from before titles says it */
static const char *const OLD_STATE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\"},"
	" \"friends\": ["
	"{\"handle\": \"tucker\", \"display\": \"Tucker\", \"since\": 1, \"online\": true, \"playing\": true,"
	" \"joinable\": true, \"game\": {\"name\": \"Tucker's game\", \"map\": \"lockout\", \"engine\": 2,"
	" \"teams\": false, \"players\": 2, \"maximum_players\": 16}},"
	"{\"handle\": \"caboose\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null},"
	"{\"handle\": \"donut\", \"display\": \"Donut\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null},"
	"{\"handle\": \"simmons\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": true,"
	" \"joinable\": false, \"game\": null},"
	"{\"handle\": \"grif\", \"display\": \"\", \"since\": 1, \"online\": false, \"playing\": false,"
	" \"joinable\": false, \"game\": null},"
	"{\"handle\": \"sarge\", \"display\": \"\", \"since\": 1, \"online\": true, \"playing\": false,"
	" \"joinable\": false, \"game\": null}"
	"], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"abc\"}";

/* ---------- a test backend: the state above, and a site that answers joins */

static struct social_state parsed;
static int fake_title = TITLE_HALO2;
static int join_asks, join_serial = 40, join_answer = DELTA_SERVICE_WAITING;
static char join_handle[32];
static const char *join_line = "";

static int title(void) { return fake_title; }
static int player_id(char *text, int size) { snprintf(text, (size_t)size, "%s", "8123456789abcdef00112233445566ff"); return 1; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "church"); return 1; }
static int state(struct social_state *out, int *serial) { *out = parsed; *serial = 3; return DELTA_SERVICE_OK; }
static int join(const char *handle)
{
	join_asks++;
	snprintf(join_handle, sizeof(join_handle), "%s", handle);
	return ++join_serial;
}
static int join_result(int serial, char *link, int size, char *line, int line_size)
{
	if (serial != join_serial)
		return DELTA_SERVICE_REFUSED;
	if (join_answer == DELTA_SERVICE_OK)
		snprintf(link, (size_t)size, "%s", "halo://join/0123456789abcdef0123");
	else if (join_answer == DELTA_SERVICE_REFUSED)
		snprintf(line, (size_t)line_size, "%s", join_line);
	return join_answer;
}

static struct delta_services_backend backend;

static const struct social_friend *by_handle(const struct social_state *read, const char *handle)
{
	int index;

	for (index = 0; index < read->friend_count; index++)
	{
		if (!strcmp(read->friends[index].handle, handle))
			return &read->friends[index];
	}
	return NULL;
}

int main(void)
{
	struct social_state old;
	char a[256], b[256], link[192];
	int index, answer;

	/* ---------- the state's titles */
	CHECK(delta_profile_parse_social(STATE, &parsed) == 1 && parsed.friend_count == 6, "the state read");
	CHECK(delta_profile_parse_social(OLD_STATE, &old) == 1 && old.friend_count == 6, "an old site's state read");
	CHECK(by_handle(&parsed, "tucker")->title == TITLE_HALO2, "a friend's title");
	CHECK(by_handle(&parsed, "caboose")->title == TITLE_HALO3, "Halo 3");
	CHECK(by_handle(&parsed, "donut")->title == TITLE_HALO1, "Halo 1");
	CHECK(by_handle(&parsed, "grif")->title == 0, "none said: 0");
	CHECK(by_handle(&parsed, "sarge")->title == -1, "a title this build doesn't know: -1");
	for (index = 0; index < 6; index++)
	{
		struct social_friend with = parsed.friends[index];

		with.title = 0;
		/* (and what they're doing, the lobby: read since) */
		memset(with.activity, 0, sizeof(with.activity));
		memset(with.lobby, 0, sizeof(with.lobby));
		CHECK(!memcmp(&with, &old.friends[index], sizeof(with)), "the rest of a friend's row as before");
	}

	/* ---------- their lines */
	for (index = 0; index < 6; index++)
	{
		/* (no title said: as before, whatever this copy's title) */
		social_friend_status(&old.friends[index], a, sizeof(a));
		social_friend_status_in(&old.friends[index], TITLE_HALO1, b, sizeof(b));
		CHECK(!strcmp(a, b), "Halo 1 with no title said: the line as before");
		social_friend_status_in(&old.friends[index], TITLE_HALO2, b, sizeof(b));
		CHECK(!strcmp(a, b), "Halo 2 with no title said: the line as before");
	}
	social_friend_status_in(by_handle(&parsed, "tucker"), TITLE_HALO1, a, sizeof(a));
	CHECK(!strcmp(a, "Playing Halo 2"), "Halo 1's Guide: a friend in Halo 2");
	social_friend_status_in(by_handle(&parsed, "tucker"), TITLE_HALO2, a, sizeof(a));
	social_friend_status(by_handle(&parsed, "tucker"), b, sizeof(b));
	CHECK(!strcmp(a, b) && strstr(a, "16"), "the same title: their game's line");
	social_friend_status_in(by_handle(&parsed, "caboose"), TITLE_HALO2, a, sizeof(a));
	CHECK(!strcmp(a, "Playing Halo 3"), "Halo 2's FRIENDS: a friend in Halo 3");
	social_friend_status_in(by_handle(&parsed, "donut"), TITLE_HALO2, a, sizeof(a));
	CHECK(!strcmp(a, "Playing Halo"), "Halo 2's FRIENDS: a friend in Halo 1");
	social_friend_status_in(by_handle(&parsed, "donut"), TITLE_HALO1, a, sizeof(a));
	CHECK(!strcmp(a, "Online"), "Halo 1's Guide: a friend in Halo 1, as before");
	social_friend_status_in(by_handle(&parsed, "sarge"), TITLE_HALO2, a, sizeof(a));
	CHECK(!strcmp(a, "Playing another game"), "a title not known here: another game");
	{
		struct social_friend hidden = *by_handle(&parsed, "caboose");

		hidden.title = TITLE_HALO3ODST;
		social_friend_status_in(&hidden, TITLE_HALO1, a, sizeof(a));
		CHECK(!strcmp(a, "Playing another game"), "a hidden title is never named");
		CHECK(social_friend_join_check(&hidden, TITLE_HALO3, a, sizeof(a)) == SOCIAL_FRIEND_JOIN_OTHER_TITLE &&
			!strcmp(a, "Playing another game"), "nor joined");
	}
	social_friend_status_in(by_handle(&parsed, "grif"), TITLE_HALO2, a, sizeof(a));
	CHECK(!strcmp(a, "Offline"), "offline");
	{
		/* (a title said while offline: not shown, as the site never says one then) */
		struct social_friend gone = *by_handle(&parsed, "caboose");

		gone.online = 0;
		social_friend_status_in(&gone, TITLE_HALO2, a, sizeof(a));
		CHECK(!strcmp(a, "Offline"), "offline names no title");
	}

	/* ---------- whether A joins */
	CHECK(social_friend_join_check(by_handle(&parsed, "tucker"), TITLE_HALO2, a, sizeof(a)) == SOCIAL_FRIEND_JOIN_ASK &&
		!a[0], "the same title, in a game: ask the site");
	CHECK(social_friend_join_check(by_handle(&parsed, "simmons"), TITLE_HALO2, a, sizeof(a)) == SOCIAL_FRIEND_JOIN_ASK,
		"in a game the site won't hand out: still asked (the site says why)");
	CHECK(social_friend_join_check(by_handle(&parsed, "caboose"), TITLE_HALO2, a, sizeof(a)) ==
		SOCIAL_FRIEND_JOIN_OTHER_TITLE && !strcmp(a, "Playing Halo 3"), "another title: named");
	CHECK(social_friend_join_check(by_handle(&parsed, "tucker"), TITLE_HALO1, a, sizeof(a)) ==
		SOCIAL_FRIEND_JOIN_OTHER_TITLE && !strcmp(a, "Playing Halo 2"), "Halo 1: a Halo 2 game, named");
	CHECK(social_friend_join_check(by_handle(&parsed, "grif"), TITLE_HALO2, a, sizeof(a)) == SOCIAL_FRIEND_JOIN_NO &&
		!strcmp(a, "They're offline."), "offline: the site's words");
	CHECK(social_friend_join_check(by_handle(&parsed, "donut"), TITLE_HALO1, a, sizeof(a)) == SOCIAL_FRIEND_JOIN_NO &&
		!strcmp(a, "They're not in a game."), "not in a game: the site's words");
	CHECK(social_friend_join_check(&old.friends[0], TITLE_HALO1, a, sizeof(a)) == SOCIAL_FRIEND_JOIN_ASK,
		"Halo 1, an old site: JOIN as before");
	CHECK(social_friend_join_check(&old.friends[0], TITLE_HALO2, NULL, 0) == SOCIAL_FRIEND_JOIN_OTHER_TITLE,
		"no title said is Halo 1's (no line asked for)");

	/* ---------- Halo 1's requests unchanged */
	CHECK(social_join_fields(a, sizeof(a), "tucker") > 0 && !strcmp(a, "\"friend\": \"tucker\""),
		"the join request is Halo 1's, byte for byte");

	/* ---------- the social service's join, as Halo 2's FRIENDS asks it */
	memset(&backend, 0, sizeof(backend));
	backend.title = title;
	backend.player_id = player_id;
	backend.profile_linked = linked;
	backend.social_state = state;
	delta_services_use(&backend);
	CHECK(delta_social_join(TITLE_HALO2, "tucker", a, sizeof(a)) == DELTA_SERVICE_REFUSED &&
		!strcmp(a, "Can't join right now."), "a backend that can't join: a plain line");
	backend.social_join = join;
	backend.social_join_answer = join_result;
	CHECK(delta_social_join_answer(link, sizeof(link), a, sizeof(a)) == DELTA_SERVICE_BAD, "no join asked");
	CHECK(delta_social_join(TITLE_HALO2, "caboose", a, sizeof(a)) == DELTA_SERVICE_REFUSED &&
		!strcmp(a, "Playing Halo 3") && !join_asks, "another title: named, the site not asked");
	CHECK(delta_social_join(TITLE_HALO2, "grif", a, sizeof(a)) == DELTA_SERVICE_REFUSED &&
		!strcmp(a, "They're offline.") && !join_asks, "offline: not asked");
	CHECK(delta_social_join(TITLE_HALO2, "nobody", a, sizeof(a)) == DELTA_SERVICE_REFUSED &&
		!strcmp(a, "No such player.") && !join_asks, "not a friend");
	answer = delta_social_join(TITLE_HALO2, "tucker", a, sizeof(a));
	CHECK(answer == DELTA_SERVICE_WAITING && join_asks == 1 && !strcmp(join_handle, "tucker"), "asked");
	CHECK(delta_social_join_answer(link, sizeof(link), a, sizeof(a)) == DELTA_SERVICE_WAITING, "waiting");
	join_answer = DELTA_SERVICE_OK;
	CHECK(delta_social_join_answer(link, sizeof(link), a, sizeof(a)) == DELTA_SERVICE_OK &&
		!strcmp(link, "halo://join/0123456789abcdef0123"), "the link, for the invite join");
	CHECK(delta_social_join_answer(link, sizeof(link), a, sizeof(a)) == DELTA_SERVICE_BAD, "taken once");
	join_answer = DELTA_SERVICE_REFUSED;
	join_line = "Their game isn't listed.";
	CHECK(delta_social_join(TITLE_HALO2, "simmons", a, sizeof(a)) == DELTA_SERVICE_WAITING, "simmons asked");
	CHECK(delta_social_join_answer(link, sizeof(link), a, sizeof(a)) == DELTA_SERVICE_REFUSED &&
		!strcmp(a, "Their game isn't listed.") && !link[0], "the site's refusal, as it says it");
	join_line = "";
	CHECK(delta_social_join(TITLE_HALO2, "tucker", a, sizeof(a)) == DELTA_SERVICE_WAITING &&
		delta_social_join_answer(link, sizeof(link), a, sizeof(a)) == DELTA_SERVICE_REFUSED &&
		!strcmp(a, "Can't join right now."), "a refusal with no words: a plain line");
	{
		struct delta_social_friend rows[8];
		int count = delta_social_friends(TITLE_HALO2, rows, 8);

		CHECK(count == 6, "the rows");
		CHECK(rows[0].title == TITLE_HALO2 && rows[1].title == TITLE_HALO3, "the rows' titles");
		CHECK(!strcmp(rows[1].status, "Playing Halo 3"), "a row names another title");
		CHECK(!strcmp(rows[2].status, "Playing Halo"), "a Halo 1 friend from Halo 2");
	}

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


def test_friend_titles_and_join(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "friend_join_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "friend_join_check"
    # (delta_profile.c is the game list's: HALO_GAME_BROWSER)
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo2_friends_join_through_the_invite_join():
    # (A on a friend's row: the social service, then Halo 2 mode's invite
    # join, which checks the host's map files as for any invite)
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    choose = menu[menu.index("static void h2_menu_friend_choose("):menu.index("static void h2_menu_choose(")]
    assert "ark_halo2_menu_join(" in choose
    assert "halo2_mode_join_invite(link, 0)" in choose
    assert "h2_menu_error_open(" in choose
    # (the old error sound for every friend is gone)
    assert "delta_service_not_yet(DELTA_SERVICE_SOCIAL)" not in menu


def test_halo1_guide_names_titles_and_joins_its_own():
    guide = (ROOT / "port" / "common" / "ui" / "game" / "guide.c").read_text(encoding="utf-8")
    assert "social_friend_status(" not in guide
    assert guide.count("social_friend_status_in(buddy, title_current()") == 2
    options = guide[guide.index("static short item_options("):guide.index("case _item_invite:", guide.index("static short item_options("))]
    assert "SOCIAL_FRIEND_JOIN_OTHER_TITLE" in options
