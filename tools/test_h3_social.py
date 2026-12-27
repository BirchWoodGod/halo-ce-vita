"""Halo 3's friends list and player card (port/linux/game/halo2/h3_social.c,
h3_menu_social.inc, h3_menu_basic.c's FRIENDS) on Delta's friends service.

- the list is the service's people with Halo 3's title: invites first,
  requests, friends online and offline, requests sent, then players met
  lately who aren't on it yet;
- each player's card offers what fits them: an invite's answers, a
  request's, Join Game, Send Game Invite, Service Record, File Share,
  Send Friend Request, Remove Friend;
- a join and an accepted invite go through Halo 3's invite join, a
  refusal and a service that isn't here yet are said as the site says
  them; the actions reach the service as the existing acts;
- the canned friends state outside release builds is read by the game's
  own parser and changed by the actions as the site would;
- the 360's Y and the basic front end's FRIENDS row open it;
- the clan: the friends list's first row, its roster (this player first,
  then the recruits waiting) or the clans that recruited the player, and
  each card's clan actions as the player's rank allows; Recruit to Clan on
  a friend's card; the acts reach the clans service by its own words.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
LINUX = ROOT / "port" / "linux"
SRC = LINUX / "src"
SERVICES = SRC / "delta_services"
INCLUDE = LINUX / "include"
HALO2 = LINUX / "game" / "halo2"

STATE = r"""{"you": {"handle": "church", "display": "Church"},
 "friends": [
  {"handle": "sarge", "display": "Sarge", "since": 1, "online": true, "playing": true, "joinable": true,
   "game": {"name": "Sarge's game", "map": "riverworld", "engine": 2, "teams": true, "players": 6, "maximum_players": 16},
   "title": "halo3", "activity": "custom"},
  {"handle": "tucker", "display": "Tucker", "since": 1, "online": true, "playing": true, "joinable": true,
   "game": {"name": "Tucker's game", "map": "guardian", "engine": 2, "teams": false, "players": 5, "maximum_players": 16},
   "title": "halo3", "activity": "custom"},
  {"handle": "simmons", "display": "Simmons", "since": 1, "online": true, "playing": true, "joinable": false,
   "game": null, "title": "halo2", "activity": "multiplayer"},
  {"handle": "grif", "display": "Grif", "since": 1, "online": false, "playing": false, "joinable": false, "game": null}
 ],
 "requests": {"incoming": [{"handle": "donut", "display": "Donut", "time": 1766800000}],
              "outgoing": [{"handle": "doc", "display": "Doc", "time": 1766800000}]},
 "invites": [],
 "pending_invites": [{"id": "a1b2c3d4e5f60718", "from": "sarge", "display": "Sarge", "time": 1766800000,
   "expires": 4102444800, "game": {"name": "Sarge's game", "map": "riverworld", "engine": 2, "teams": true,
   "players": 6, "maximum_players": 16}, "title": "halo3"}],
 "recent": [{"handle": "lopez", "display": "Lopez", "time": 1766800000, "map": "guardian", "friend": false,
   "requested": false}],
 "cursor": "test-1"}
"""

CLAN = r"""{"clan": {"id": 4, "name": "Blood Gulch Blues", "tag": "BGB", "motto": "Defend the base.",
  "rank": "leader", "count": 4, "hidden": 0, "more": 0,
  "members": [
   {"handle": "tucker", "display": "Tucker", "rank": "officer", "you": false, "online": true, "playing": true},
   {"handle": "church", "display": "Church", "rank": "leader", "you": true, "online": true, "playing": false},
   {"handle": "caboose", "display": "Caboose", "rank": "member", "you": false, "online": true, "playing": false},
   {"handle": "grif", "display": "Grif", "rank": "member", "you": false, "online": false, "playing": false}]},
 "clan_invites": [], "clan_invited": [{"handle": "sister"}]}
"""

PROGRAM = r"""
#include "titles.h"
#include "h3_social.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

void platform_log(char const *format, ...) { (void)format; }
static unsigned long clock_now = 1000;
unsigned long system_milliseconds(void) { return clock_now; }
void ark_halo2_services_start(void) {}
int title_current(void) { return TITLE_HALO3; }
static int hosting;
int p2p_hosting_invite(char *text, int size) { if (hosting) snprintf(text, (size_t)size, "%s", "0123456789abcdef0123"); return hosting; }
int p2p_joined_invite(char *text, int size) { (void)text; (void)size; return 0; }
static char joined[256];
int halo2_mode_join_invite(char const *link, int open) { (void)open; snprintf(joined, sizeof(joined), "%s", link); return 1; }
char const *h3_match_map_name(char const *id) { return !strcmp(id, "guardian") ? "Guardian" : !strcmp(id, "riverworld") ? "Valhalla" : id; }

static struct h3_social_row rows[H3_SOCIAL_ROWS];
static int count;

static struct h3_social_row const *row_of(char const *handle)
{
	int k;

	count = h3_social_rows(rows, H3_SOCIAL_ROWS);
	for (k = 0; k < count; k++)
		if (!strcmp(rows[k].handle, handle))
			return &rows[k];
	return NULL;
}

static int index_of(char const *handle)
{
	int k;

	for (k = 0; k < count; k++)
		if (!strcmp(rows[k].handle, handle))
			return k;
	return -1;
}

/* the card's actions for a player, as a list of their words joined by "," */
static void card(char const *handle, char *text, int size)
{
	short actions[H3_SOCIAL_ACTIONS];
	struct h3_social_row const *row = row_of(handle);
	int n, k;

	text[0] = 0;
	if (!row || !h3_social_card_open(row))
		return;
	n = h3_social_actions(actions, H3_SOCIAL_ACTIONS);
	for (k = 0; k < n; k++)
		snprintf(text + strlen(text), (size_t)(size - (int)strlen(text)), "%s%s", k ? "," : "", h3_social_action_name(actions[k]));
}

static int act(char const *handle, short action)
{
	struct h3_social_row const *row = row_of(handle);

	return row && h3_social_card_open(row) && h3_social_act(action);
}

static struct h3_social_row clan_rows[H3_SOCIAL_ROWS];
static int clan_count;

static struct h3_social_row const *clan_row_of(char const *handle)
{
	int k;

	clan_count = h3_social_clan_rows(clan_rows, H3_SOCIAL_ROWS);
	for (k = 0; k < clan_count; k++)
		if (!strcmp(clan_rows[k].handle, handle))
			return &clan_rows[k];
	return NULL;
}

static void clan_card(char const *handle, char *text, int size)
{
	short actions[H3_SOCIAL_ACTIONS];
	struct h3_social_row const *row = clan_row_of(handle);
	int n, k;

	text[0] = 0;
	if (!row || !h3_social_card_open(row))
		return;
	n = h3_social_actions(actions, H3_SOCIAL_ACTIONS);
	for (k = 0; k < n; k++)
		snprintf(text + strlen(text), (size_t)(size - (int)strlen(text)), "%s%s", k ? "," : "", h3_social_action_name(actions[k]));
}

static int clan_act(char const *handle, short action)
{
	struct h3_social_row const *row = clan_row_of(handle);

	return row && h3_social_card_open(row) && h3_social_act(action);
}

static int clans(void)
{
	char text[512], title[64], line[200];

	h3_social_screen(1);
	count = h3_social_rows(rows, H3_SOCIAL_ROWS);
	CHECK(count == 8 && (rows[0].flags & H3_SOCIAL_CLAN_ROW) && !strcmp(rows[0].column, "[BGB]"), "the clan first on FRIENDS");
	CHECK(!h3_social_card_open(&rows[0]), "the clan's row opens its screen, not a card");
	clan_count = h3_social_clan_rows(clan_rows, H3_SOCIAL_ROWS);
	h3_social_clan_title(title, (int)sizeof(title));
	CHECK(!strcmp(title, "[BGB] Blood Gulch Blues"), title);
	CHECK(clan_count == 5 && !strcmp(clan_rows[0].handle, "church") && (clan_rows[0].flags & H3_SOCIAL_YOU) &&
		!strcmp(clan_rows[0].column, "Leader"), "this player's own row first");
	CHECK(!strcmp(clan_rows[1].handle, "tucker") && !strcmp(clan_rows[1].column, "Officer"), "then the roster");
	CHECK(!strcmp(clan_rows[4].handle, "sister") && !strcmp(clan_rows[4].column, "Recruit Sent"), "then the recruits");
	h3_social_clan_line(NULL, line, (int)sizeof(line));
	CHECK(strstr(line, "You: Leader. 4 members.") != NULL, line);

	clan_card("church", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Leave Clan,Service Record,File Share"), text);
	clan_card("tucker", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Demote to Member,Make Leader,Kick From Clan,Service Record,File Share"), text);
	clan_card("caboose", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Promote to Officer,Make Leader,Kick From Clan,Send Friend Request,Service Record,File Share"), text);
	clan_card("sister", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Take Back Recruit"), text);
	card("sarge", text, (int)sizeof(text));
	CHECK(strstr(text, "Recruit to Clan,Service Record") != NULL, "a friend outside the clan: recruit");
	card("tucker", text, (int)sizeof(text));
	CHECK(!strstr(text, "Recruit to Clan"), "a member: no recruit");

	CHECK(clan_act("caboose", _h3_social_promote), "a promotion asked");
	h3_social_update();
	CHECK(h3_social_done() && !strcmp(clan_row_of("caboose")->column, "Officer"), "Caboose an officer");
	CHECK(act("sarge", _h3_social_recruit), "a recruit asked");
	h3_social_update();
	CHECK(h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) && !strcmp(title, "CLAN") &&
		!strcmp(line, "Recruited. They get a message."), line);
	CHECK(clan_row_of("sarge") && (clan_row_of("sarge")->flags & H3_SOCIAL_RECRUITED), "Sarge's recruit waiting");
	CHECK(clan_act("church", _h3_social_leave), "leaving asked");
	h3_social_update();
	clan_count = h3_social_clan_rows(clan_rows, H3_SOCIAL_ROWS);
	CHECK(clan_count == 1 && !strcmp(clan_rows[0].name, "NO CLAN") && !clan_rows[0].handle[0], "no clan now");
	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}

int main(int argc, char **argv)
{
	char text[512], title[32], line[200], name[32], status[96];

	setenv("HALO_TEST_H3_SOCIAL", argv[1], 1);
	if (argc > 2)
	{
		setenv("HALO_TEST_H3_CLAN", argv[2], 1);
		return clans();
	}
	h3_social_screen(1);
	count = h3_social_rows(rows, H3_SOCIAL_ROWS);

	/* ---------- the list's order and its second column */
	CHECK(count == 7, "everyone on the list, and the recent player");
	CHECK(index_of("sarge") == 0 && !strcmp(rows[0].column, "Game Invite"), "an invite first");
	CHECK(index_of("donut") == 1 && !strcmp(rows[1].column, "Friend Request"), "then a request");
	CHECK(index_of("tucker") < index_of("grif") && index_of("simmons") < index_of("grif"), "online before offline");
	CHECK(index_of("doc") == count - 2 && !strcmp(rows[count - 2].column, "Request Sent"), "a request sent after them");
	CHECK(index_of("lopez") == count - 1 && !strcmp(rows[count - 1].column, "Recent Player"), "a recent player last");
	CHECK(!strcmp(row_of("grif")->column, "Offline"), "offline said");
	CHECK(!strcmp(row_of("simmons")->column, "Playing Halo 2"), "another title named");
	h3_social_row_line(row_of("lopez"), line, (int)sizeof(line));
	CHECK(strstr(line, "You played with them lately.") && strstr(line, "Guardian"), line);
	CHECK(strstr(row_of("tucker")->status, "Guardian") != NULL && !strstr(row_of("tucker")->status, "guardian"),
		"a map named as Halo 3 names it");

	/* ---------- each card's actions */
	card("sarge", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Accept Game Invite,Decline Game Invite,Service Record,File Share,Remove Friend"), text);
	card("tucker", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Join Game,Service Record,File Share,Remove Friend"), text);
	hosting = 1;
	card("tucker", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Join Game,Send Game Invite,Service Record,File Share,Remove Friend"), "hosting: an invite to send");
	hosting = 0;
	card("grif", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Service Record,File Share,Remove Friend"), "offline: no join");
	card("donut", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Accept Friend Request,Decline Friend Request,Service Record,File Share"), text);
	card("doc", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Cancel Friend Request,Service Record,File Share"), text);
	card("lopez", text, (int)sizeof(text));
	CHECK(!strcmp(text, "Send Friend Request,Service Record,File Share"), text);
	h3_social_card(name, (int)sizeof(name), status, (int)sizeof(status));
	CHECK(!strcmp(name, "Lopez"), "the card's name");

	/* ---------- Service Record and File Share: the services' own lines until they're here */
	CHECK(!act("tucker", _h3_social_service_record), "Service Record asks nothing");
	CHECK(h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) && !strcmp(title, "SERVICE RECORD") &&
		!strcmp(line, "Stats for this game are coming."), "Service Record: Delta's line");
	CHECK(!act("tucker", _h3_social_file_share), "File Share asks nothing");
	CHECK(h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) && !strcmp(title, "FILE SHARE") &&
		!strcmp(line, "File share is coming."), "File Share: Delta's line");
	CHECK(!h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)), "a line is said once");

	/* ---------- joins */
	CHECK(!act("simmons", _h3_social_join), "another title: not asked");
	CHECK(h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) && !strcmp(line, "Playing Halo 2"), line);
	setenv("HALO_TEST_H3_SOCIAL_JOIN", "!Their game is full.", 1);
	CHECK(act("tucker", _h3_social_join) && h3_social_busy(), "a join asked");
	CHECK(!act("tucker", _h3_social_remove), "one at a time");
	CHECK(h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) && !strcmp(line, "Still sending. Try again in a moment."), line);
	h3_social_update();
	CHECK(!h3_social_busy() && h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) &&
		!strcmp(line, "Their game is full.") && !joined[0], "the site's refusal said, nothing joined");
	setenv("HALO_TEST_H3_SOCIAL_JOIN", "halo://join/0123456789abcdef0123", 1);
	CHECK(act("tucker", _h3_social_join), "a join asked again");
	h3_social_update();
	CHECK(!strcmp(joined, "halo://join/0123456789abcdef0123") && h3_social_done(), "joined through Halo 3's invite join");
	CHECK(!h3_social_done(), "done is said once");

	/* ---------- requests and invites change the list as the site would */
	CHECK(act("donut", _h3_social_accept), "a request accepted");
	h3_social_update();
	CHECK(h3_social_done() && row_of("donut") && !strcmp(row_of("donut")->column, "Offline"), "Donut a friend now");
	CHECK(act("lopez", _h3_social_add), "a request sent");
	h3_social_update();
	CHECK(h3_social_said(title, (int)sizeof(title), line, (int)sizeof(line)) && !strcmp(line, "Friend request sent."), line);
	CHECK(row_of("lopez") && !strcmp(row_of("lopez")->column, "Request Sent"), "Lopez's request waiting");
	CHECK(act("grif", _h3_social_remove), "a friend removed");
	h3_social_update();
	CHECK(!row_of("grif"), "Grif gone");
	joined[0] = 0;
	CHECK(act("sarge", _h3_social_invite_accept), "an invite accepted");
	h3_social_update();
	CHECK(!strcmp(joined, "halo://join/0123456789abcdef0123"), "the invite's game joined");
	CHECK(row_of("sarge") && strcmp(row_of("sarge")->column, "Game Invite"), "the invite answered");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = [HALO2 / "h3_social.c", SERVICES / "delta_services.c", SERVICES / "delta_social.c", SERVICES / "delta_clans.c",
           SERVICES / "delta_presence.c", SERVICES / "delta_titles.c", SERVICES / "delta_identity.c",
           SERVICES / "delta_planned.c", SRC / "social.c", SRC / "discord_activity.c", SRC / "delta_profile.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_h3_social(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "h3_social_check.c"
    source.write_text(PROGRAM)
    state = tmp_path / "state.json"
    state.write_text(STATE)
    binary = tmp_path / "h3_social_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-enum-compare", "-Wno-format-truncation",
                    "-Werror", "-DH3_SOCIAL_TEST", "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{HALO2}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary),
                    str(source)] + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary), str(state)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")
    clan = tmp_path / "clan.json"
    clan.write_text(CLAN)
    result = subprocess.run([str(binary), str(state), str(clan)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_front_ends_open_friends():
    menu = (HALO2 / "h3_menu.c").read_text(encoding="utf-8")
    social = (HALO2 / "h3_menu_social.inc").read_text(encoding="utf-8")
    basic = (HALO2 / "h3_menu_basic.c").read_text(encoding="utf-8")
    # (the 360's: Y on the main menu, the lobbies and the searching screen; Halo 3's own screens)
    assert '#include "h3_menu_social.inc"' in menu
    assert "case _h3m_y:" in menu and "h3s_open_friends(screen)" in menu
    assert "_gamepad_analog_button_y" in menu
    assert "ui\\\\halox\\\\common\\\\player_select\\\\player_select" in menu
    assert "screen != _h3m_screen_main && !H3M_IS_LOBBY(screen) && screen != _h3m_screen_searching" in social
    # (the basic front end's FRIENDS row, where the build has Delta)
    assert "rows[count++] = _basic_main_friends;" in basic
    assert "h3_social_act(basic_social.actions[focus])" in basic
