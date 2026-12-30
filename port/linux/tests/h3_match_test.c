/*
H3_MATCH_TEST.C

Halo 3's matchmaking lobby (port/linux/game/halo2/h3_match.c) over a fake
Guide: what the lobby shows in each state, which playlist is picked, the
playlists' lines, and what START MATCHMAKING, B and help do. Built and run
by tools/test_h3_match.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <wchar.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define HALO_GUIDE
#include "../game/guide.h"
#include "../game/halo2/h3_match.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); failures++; } } while (0)

/* ---------- the fake Guide */

struct fake_playlist
{
	char const *id, *name;
	int teams, minimum, maximum, party, searching;
	boolean playable;
};

static struct
{
	boolean online, signed_in, busy, found, joined, member, down, can_cancel, no_game, looking, battle_rifles;
	struct fake_playlist playlists[4];
	short count;
	short searched;
	int cancels;
	char message[64];
	char opened[32];
	char search_id[40];
	int seconds, searching;
	/* (the site's answer: playlists, none for these files) and ODST's files in use (halo2_files.h's) */
	boolean no_playlists, odst;
} fake;

static void fake_reset(void)
{
	static struct fake_playlist const lists[] =
	{
		{ "h3_lone_wolves", "Lone Wolves", 0, 2, 8, 1, 3, TRUE },
		{ "h3_team_slayer", "Team Slayer", 2, 4, 8, 4, 0, TRUE },
		{ "h3_team_objective", "Team Objective", 2, 4, 8, 2, 0, TRUE },
		{ "h3_big_team", "Big Team Battle", 2, 8, 16, 8, 0, FALSE },
	};

	memset(&fake, 0, sizeof(fake));
	fake.online = fake.signed_in = TRUE;
	memcpy(fake.playlists, lists, sizeof(lists));
	fake.count = 4;
	fake.searched = NONE;
}

int halo3odst_files_picked(void)
{
	return fake.odst;
}

void platform_log(char const *format, ...) { (void)format; }

int config_boolean(char const *name)
{
	return !strcmp(name, "network.online") ? fake.online : 0;
}

short guide_match_access(void)
{
	if (fake.busy)
		return _guide_match_busy;
	if (fake.member)
		return _guide_match_leader_searches;
	if (fake.down || (fake.count <= 0 && !fake.no_playlists))
		return _guide_match_not_answering;
	if (fake.no_playlists)
		return _guide_match_no_playlists;
	return _guide_match_open;
}

void guide_match_refresh(void) {}
short guide_match_playlist_count(void) { return fake.count; }

boolean guide_match_playlist(short index, char *name, int name_size, char *value, int value_size)
{
	if (index < 0 || index >= fake.count)
	{
		snprintf(name, (size_t)name_size, "%s", "");
		snprintf(value, (size_t)value_size, "%s", "");
		return FALSE;
	}
	snprintf(name, (size_t)name_size, "%s", fake.playlists[index].name);
	if (!fake.playlists[index].playable)
	{
		snprintf(value, (size_t)value_size, "%s", "Missing maps");
		return FALSE;
	}
	snprintf(value, (size_t)value_size, "%d searching", fake.playlists[index].searching);
	return TRUE;
}

void guide_match_playlist_id(short index, char *id, int size)
{
	snprintf(id, (size_t)size, "%s", index >= 0 && index < fake.count ? fake.playlists[index].id : "");
}

boolean guide_match_playlist_size(short index, int *teams, int *minimum, int *maximum, int *largest_party)
{
	if (index < 0 || index >= fake.count)
		return FALSE;
	*teams = fake.playlists[index].teams;
	*minimum = fake.playlists[index].minimum;
	*maximum = fake.playlists[index].maximum;
	*largest_party = fake.playlists[index].party;
	return TRUE;
}

short guide_match_playlist_find(char const *id)
{
	short k;

	for (k = 0; k < fake.count; k++)
		if (!strcmp(fake.playlists[k].id, id) && fake.playlists[k].playable)
			return k;
	return NONE;
}

boolean guide_match_search(short index)
{
	if (!fake.playlists[index].playable)
		return FALSE;
	fake.searched = index;
	return TRUE;
}

boolean guide_match_can_cancel(void) { return fake.can_cancel; }

boolean guide_match_cancel(void)
{
	fake.cancels++;
	return TRUE;
}

char const *guide_match_message(void) { return fake.message; }

boolean guide_match_found(char *map, int map_size, char *game_type, int game_type_size, boolean *joined)
{
	snprintf(map, (size_t)map_size, "%s", fake.found ? "riverworld" : "");
	snprintf(game_type, (size_t)game_type_size, "%s", fake.found ? "slayer" : "");
	*joined = fake.found && fake.joined;
	return fake.found;
}

boolean guide_match_battle_rifles(void) { return fake.found && fake.battle_rifles; }

boolean guide_match_searching(char *playlist, int size, int *seconds, int *searching, boolean *looking, boolean *no_game)
{
	boolean on = fake.busy && !fake.found;

	snprintf(playlist, (size_t)size, "%s", on ? fake.search_id : "");
	*seconds = on ? fake.seconds : 0;
	*searching = on ? fake.searching : 0;
	*looking = on && fake.looking;
	*no_game = fake.no_game;
	return on;
}

boolean guide_signed_in(void) { return fake.signed_in; }
void guide_open_setting(char const *key) { snprintf(fake.opened, sizeof(fake.opened), "setting %s", key); }
void guide_open_party(void) { snprintf(fake.opened, sizeof(fake.opened), "party"); }
void guide_open_friends(void) { snprintf(fake.opened, sizeof(fake.opened), "friends"); }

/* ---------- the tests */

static void test_ready_picks_first_searchable(void)
{
	struct h3_match_view view;

	fake_reset();
	h3_match_choose(-1);
	h3_match_open();
	h3_match_view(&view);
	CHECK(view.state == _h3_match_ready);
	CHECK(!strcmp(view.status, "Ready"));
	CHECK(view.chosen == 0);
	CHECK(!strcmp(view.playlist, "Lone Wolves"));
	CHECK(!strcmp(view.playlist_line, "Free for all, 2-8 players. 3 searching."));
	CHECK(!view.guest);
}

static void test_playlist_lines(void)
{
	char name[48], line[160];

	fake_reset();
	CHECK(h3_match_playlist(1, name, sizeof(name), line, sizeof(line)));
	CHECK(!strcmp(line, "4 vs 4. Parties up to 4. 0 searching."));
	CHECK(h3_match_playlist(2, name, sizeof(name), line, sizeof(line)));
	CHECK(!strcmp(line, "4 vs 4. Parties up to 2. 0 searching."));
	/* (one this copy can't play: its reason, and it can't be searched) */
	CHECK(!h3_match_playlist(3, name, sizeof(name), line, sizeof(line)));
	CHECK(!strcmp(name, "Big Team Battle"));
	CHECK(!strcmp(line, "8 vs 8. Parties up to 8. Missing maps."));
	CHECK(!h3_match_playlist(9, name, sizeof(name), line, sizeof(line)));
}

static void test_pick_and_search(void)
{
	struct h3_match_view view;

	fake_reset();
	CHECK(h3_match_choose(2));
	h3_match_view(&view);
	CHECK(view.chosen == 2 && !strcmp(view.playlist, "Team Objective"));
	CHECK(h3_match_start());
	CHECK(fake.searched == 2);
	/* (the Guide still sending the ticket: searching already) */
	snprintf(fake.message, sizeof(fake.message), "%s", "Sending");
	h3_match_view(&view);
	CHECK(view.state == _h3_match_searching);
	/* (sent and refused: ready again, the Guide's line said) */
	snprintf(fake.message, sizeof(fake.message), "%s", "Party too big");
	h3_match_view(&view);
	CHECK(view.state == _h3_match_ready && !strcmp(view.status, "Party too big"));
	fake.message[0] = 0;
	/* (the pick stays for the run; a playlist gone from the list falls back to the first) */
	fake.count = 2;
	h3_match_view(&view);
	CHECK(view.chosen == 0);
	/* (one that can't be searched is never started) */
	fake_reset();
	CHECK(!h3_match_choose(3));
	CHECK(h3_match_choose(1));
	h3_match_view(&view);
	CHECK(view.chosen == 1);
}

static void test_first_unplayable_skipped(void)
{
	struct h3_match_view view;

	fake_reset();
	h3_match_choose(-1);
	fake.playlists[0].playable = FALSE;
	h3_match_view(&view);
	CHECK(view.chosen == 1);
}

static void test_searching_and_cancel(void)
{
	struct h3_match_view view;

	fake_reset();
	fake.busy = fake.can_cancel = TRUE;
	snprintf(fake.search_id, sizeof(fake.search_id), "%s", "h3_team_slayer");
	fake.seconds = 75;
	fake.searching = 2;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_searching);
	CHECK(!strcmp(view.time, "1:15"));
	CHECK(!strcmp(view.playlist, "Team Slayer"));
	CHECK(!strcmp(view.status, "Searching... 1:15. 2 searching."));
	CHECK(view.can_cancel);
	/* (a second START while searching starts nothing) */
	CHECK(!h3_match_start());
	fake.looking = TRUE;
	h3_match_view(&view);
	CHECK(!strcmp(view.status, "Players found. Looking for a server... 1:15"));
	CHECK(h3_match_cancel() && fake.cancels == 1);
	fake.can_cancel = FALSE;
	CHECK(!h3_match_cancel() && fake.cancels == 1);
}

static void test_found(void)
{
	struct h3_match_view view;

	fake_reset();
	fake.busy = fake.found = TRUE;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_found);
	CHECK(!strcmp(view.status, "Game found: Slayer on Valhalla. Joining..."));
	fake.joined = TRUE;
	h3_match_view(&view);
	CHECK(!strcmp(view.status, "Game found: Slayer on Valhalla. Joined."));
	/* (a battle rifle start says so) */
	fake.battle_rifles = TRUE;
	h3_match_view(&view);
	CHECK(!strcmp(view.status, "Game found: Slayer on Valhalla, BR starts. Joined."));
}

static void test_cannot_search(void)
{
	struct h3_match_view view;

	fake_reset();
	fake.online = FALSE;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_offline);
	CHECK(!strcmp(view.status, "Internet play is off. Turn it on in the Delta Guide."));
	CHECK(!h3_match_start());
	CHECK(h3_match_help() && !strcmp(fake.opened, "setting network.online"));
	/* (a search on when internet play went off can still be stopped) */
	fake.busy = fake.can_cancel = TRUE;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_searching);

	fake_reset();
	fake.down = TRUE;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_down && !strcmp(view.status, "Matchmaking isn't answering right now."));
	CHECK(!h3_match_server_list() && h3_match_help() && !strcmp(fake.opened, "party"));

	/* (the site answered, none of its playlists for these files - the Xbox 360's -: the server list, not PARTY) */
	fake_reset();
	fake.no_playlists = TRUE;
	fake.count = 0;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_no_playlists && !strcmp(view.status, "No Halo 3 playlist for these files. Press A for the server list."));
	CHECK(h3_match_server_list() && !h3_match_help() && !fake.opened[0]);
	CHECK(!h3_match_start());

	/* (ODST's files: Halo 3's playlists play maps it hasn't got) */
	fake_reset();
	fake.odst = TRUE;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_no_playlists && h3_match_server_list() && !h3_match_start());

	fake_reset();
	fake.member = TRUE;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_member && !strcmp(view.status, "Your party leader picks the playlist."));
	CHECK(!h3_match_start());
	CHECK(!h3_match_server_list() && h3_match_help() && !strcmp(fake.opened, "party"));

	fake_reset();
	fake.count = 0;
	h3_match_view(&view);
	CHECK(view.state == _h3_match_down);
}

static void test_guest_and_messages(void)
{
	struct h3_match_view view;

	fake_reset();
	fake.signed_in = FALSE;
	h3_match_view(&view);
	CHECK(view.guest && view.state == _h3_match_ready);
	CHECK(!strcmp(view.status, "Ready. Playing as a guest."));
	/* (a guest searches too; help signs in) */
	CHECK(h3_match_start());
	CHECK(h3_match_help() && !strcmp(fake.opened, "friends"));
	fake.signed_in = TRUE;
	fake.opened[0] = 0;
	CHECK(!h3_match_help() && !fake.opened[0]);
	/* (the site's refusal shows for a few seconds in the status) */
	snprintf(fake.message, sizeof(fake.message), "%s", "Party too big");
	h3_match_view(&view);
	CHECK(!strcmp(view.status, "Party too big"));
	fake.message[0] = 0;
	fake.no_game = TRUE;
	h3_match_view(&view);
	CHECK(!strcmp(view.status, "No game found. Try again."));
}

static void test_names(void)
{
	CHECK(!strcmp(h3_match_map_name("riverworld"), "Valhalla"));
	CHECK(!strcmp(h3_match_map_name("zanzibar"), "Last Resort"));
	CHECK(!strcmp(h3_match_map_name("unknown_map"), "unknown_map"));
	CHECK(!strcmp(h3_match_game_type_name("bomb"), "Assault"));
	CHECK(!strcmp(h3_match_game_type_name("team_slayer"), "Team Slayer"));
}

int main(void)
{
	test_ready_picks_first_searchable();
	test_playlist_lines();
	test_pick_and_search();
	test_first_unplayable_skipped();
	test_searching_and_cancel();
	test_found();
	test_cannot_search();
	test_guest_and_messages();
	test_names();
	if (failures)
		printf("%d failed\n", failures);
	return failures != 0;
}
