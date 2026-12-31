/*
H3_MATCH.C

(Halo 3 mode) Matchmaking from Halo 3's menus on Delta (h3_match.h).

The Guide does the work (guide.c's guide_match_*): the site lists Halo 3's
playlists alone (/v1/match?title=halo3), A on START MATCHMAKING searches
the picked one for the whole party, the leader's B stops it, and a game
found is joined with its ticket through Halo 3's own invite join
(guide.c's match_join, halo2_mode_join_invite). A failed join goes back
to the queue the way PARTY's does. This file turns that into what Halo 3's
lobby shows: the state, the picked playlist and its line, and one status
line.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef H3_MATCH_TEST
/* (the unit test's: tools/test_h3_match.py) */
#include <wchar.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define HALO_GUIDE
#else
#include "halo_console_features.h"
#include "cseries.h"
#endif
#include "../guide.h"
#include "h3_match.h"
#ifndef H3_MATCH_TEST
#include "../../src/delta_services/delta_services.h"
#include "../../src/delta_services/delta_party.h"
#include "h3_account.h"
#endif

#include <stdio.h>
#include <string.h>

void platform_log(char const *format, ...);
int config_boolean(char const *name);
/* (halo2_files.h) whether ODST's files are the ones in use */
int halo3odst_files_picked(void);

char const *h3_match_map_name(char const *id)
{
	/* (the multiplayer maps' file names, and Halo 3's names for them) */
	static char const *const names[][2] =
	{
		{ "construct", "Construct" }, { "riverworld", "Valhalla" }, { "cyberdyne", "The Pit" },
		{ "deadlock", "High Ground" }, { "guardian", "Guardian" }, { "isolation", "Isolation" },
		{ "chill", "Narrows" }, { "shrine", "Sandtrap" }, { "snowbound", "Snowbound" },
		{ "zanzibar", "Last Resort" }, { "salvation", "Epitaph" }, { "bunkerworld", "Standoff" },
		{ "armory", "Rat's Nest" }, { "chillout", "Cold Storage" }, { "descent", "Assembly" },
		{ "docks", "Longshore" }, { "fortress", "Citadel" }, { "ghosttown", "Ghost Town" },
		{ "lockout", "Blackout" }, { "midship", "Heretic" }, { "sandbox", "Sandbox" },
		{ "sidewinder", "Avalanche" }, { "spacecamp", "Orbital" }, { "warehouse", "Foundry" },
		{ "s3d_edge", "Edge" }, { "s3d_turf", "Icebox" }, { "s3d_waterfall", "Waterfall" },
	};
	unsigned k;

	for (k = 0; id && k < sizeof(names) / sizeof(names[0]); k++)
	{
		if (!strcmp(names[k][0], id))
			return names[k][1];
	}
	return id ? id : "";
}

char const *h3_match_game_type_name(char const *id)
{
	static char const *const names[][2] =
	{
		{ "slayer", "Slayer" }, { "team_slayer", "Team Slayer" }, { "ctf", "Capture the Flag" },
		{ "one_flag", "One Flag" }, { "oddball", "Oddball" }, { "team_oddball", "Team Oddball" },
		{ "king", "Crazy King" }, { "team_king", "Team King" }, { "bomb", "Assault" },
		{ "assault", "Assault" }, { "territories", "Territories" }, { "juggernaut", "Juggernaut" },
		{ "infection", "Infection" }, { "vip", "VIP" }, { "rockets", "Rockets" },
		{ "elimination", "Elimination" },
	};
	unsigned k;

	for (k = 0; id && k < sizeof(names) / sizeof(names[0]); k++)
	{
		if (!strcmp(names[k][0], id))
			return names[k][1];
	}
	return id ? id : "";
}

#ifndef HALO_GUIDE

/* (a build with no Guide: no search; the lobby says so) */
void h3_match_open(void) {}
void h3_match_view(struct h3_match_view *view)
{
	memset(view, 0, sizeof(*view));
	view->state = _h3_match_none;
	view->chosen = -1;
	snprintf(view->status, sizeof(view->status), "%s", "Matchmaking isn't in this version.");
}
short h3_match_playlist_count(void) { return 0; }
int h3_match_playlist(short index, char *name, int name_size, char *line, int line_size)
{
	(void)index;
	if (name_size > 0)
		name[0] = 0;
	if (line_size > 0)
		line[0] = 0;
	return 0;
}
int h3_match_choose(short index) { (void)index; return 0; }
int h3_match_start(void) { return 0; }
boolean h3_match_matchmade(void) { return FALSE; }
int h3_match_cancel(void) { return 0; }
int h3_match_help(void) { return 0; }
int h3_match_server_list(void) { return 0; }
int h3_match_party(char names[][32], int most, int *leader) { (void)names; (void)most; *leader = -1; return 0; }

#else

static struct
{
	/* the playlist picked (its ID: the list can change under it) */
	char chosen[40];
	/* the state last logged */
	short said;
	/* (START MATCHMAKING's search asked for and the Guide still sending it: searching already, so the 360's
	searching screen stays up) */
	boolean asked;
} h3_match = { "", -1, FALSE };

static short state_now(void)
{
	short access;

	/* (a search already on goes on, internet play or not: it can be stopped) */
	if (!guide_match_can_cancel() && !config_boolean("network.online"))
		return _h3_match_offline;
	access = guide_match_access();
	if (h3_match.asked && access != _guide_match_busy)
	{
		if (!strcmp(guide_match_message(), "Sending"))
			return _h3_match_searching;
		h3_match.asked = FALSE;
	}
	if (access == _guide_match_busy)
	{
		char map[48], game_type[48];
		boolean joined;

		h3_match.asked = FALSE;
		return guide_match_found(map, sizeof(map), game_type, sizeof(game_type), &joined) ? _h3_match_found : _h3_match_searching;
	}
	if (access == _guide_match_leader_searches)
		return _h3_match_member;
	if (access == _guide_match_not_answering)
		return _h3_match_down;
	/* (none of the site's playlists for these files; and none for ODST's at all: its copy asks for Halo 3's, whose
	playlists play maps ODST's files haven't got) */
	if (access == _guide_match_no_playlists || halo3odst_files_picked())
		return _h3_match_no_playlists;
	return _h3_match_ready;
}

void h3_match_open(void)
{
	guide_match_refresh();
	h3_match.said = -1;
	platform_log("h3 match: the matchmaking lobby (%d playlists)", (int)guide_match_playlist_count());
}

short h3_match_playlist_count(void)
{
	return guide_match_playlist_count();
}

int h3_match_playlist(short index, char *name, int name_size, char *line, int line_size)
{
	char value[48];
	int teams = 0, minimum = 0, maximum = 0, party = 0;
	boolean can = guide_match_playlist(index, name, name_size, value, sizeof(value));
	char size[48];

	if (line_size <= 0)
		return can;
	line[0] = 0;
	if (!guide_match_playlist_size(index, &teams, &minimum, &maximum, &party))
		return 0;
	/* (MCC's line: how it's played and by how many, then how many search it, or why it can't be searched) */
	if (teams >= 2 && maximum >= teams)
		snprintf(size, sizeof(size), teams == 2 ? "%d vs %d" : "%d teams of %d", teams == 2 ? maximum / 2 : teams, maximum / teams);
	else if (minimum > 0 && maximum > minimum)
		snprintf(size, sizeof(size), "Free for all, %d-%d players", minimum, maximum);
	else
		snprintf(size, sizeof(size), "Free for all");
	if (party > 1)
		snprintf(line, (size_t)line_size, "%s. Parties up to %d. %s.", size, party, value);
	else
		snprintf(line, (size_t)line_size, "%s. %s.", size, value);
	return can;
}

/* the playlist picked: the one chosen if it's still listed, else the first that can be searched, else the first */
static short chosen_index(void)
{
	short count = guide_match_playlist_count(), k, found;
	char name[48], value[48];

	if (h3_match.chosen[0] && (found = guide_match_playlist_find(h3_match.chosen)) != NONE)
		return found;
	for (k = 0; k < count; k++)
	{
		if (guide_match_playlist(k, name, sizeof(name), value, sizeof(value)))
			return k;
	}
	return count > 0 ? 0 : NONE;
}

int h3_match_choose(short index)
{
	char id[40], name[48], value[48];

	/* (NONE: no pick, the first that can be searched) */
	if (index < 0 || index >= guide_match_playlist_count())
	{
		h3_match.chosen[0] = 0;
		return 0;
	}
	/* (one this copy can't search isn't picked: its line says why) */
	if (!guide_match_playlist(index, name, sizeof(name), value, sizeof(value)))
	{
		platform_log("h3 match: %s can't be picked (%s)", name, value);
		return 0;
	}
	guide_match_playlist_id(index, id, sizeof(id));
	snprintf(h3_match.chosen, sizeof(h3_match.chosen), "%s", id);
	platform_log("h3 match: playlist %s picked", id);
	return 1;
}

/* (a local player's sign-in record keeps them out of matchmaking - h3_account.c -: the line why; FALSE when none) */
static boolean banned(char *why, int size)
{
#ifndef H3_MATCH_TEST
	return h3_account_matchmaking_refused(why, size);
#else
	(void)why;
	(void)size;
	return FALSE;
#endif
}

void h3_match_view(struct h3_match_view *view)
{
	char playlist[40], map[48], game_type[48];
	int seconds = 0, searching = 0;
	boolean looking = FALSE, no_game = FALSE, joined = FALSE;
	char const *message = guide_match_message();

	memset(view, 0, sizeof(*view));
	view->state = state_now();
	/* (no playlist for these files: none picked - ODST's copy hears Halo 3's, none of them its own) */
	view->chosen = view->state == _h3_match_no_playlists ? NONE : chosen_index();
	if (view->chosen != NONE)
		h3_match_playlist(view->chosen, view->playlist, sizeof(view->playlist), view->playlist_line, sizeof(view->playlist_line));
	view->can_cancel = guide_match_can_cancel();
	if (guide_match_searching(playlist, sizeof(playlist), &seconds, &searching, &looking, &no_game))
	{
		short index = guide_match_playlist_find(playlist);

		/* (the search's own playlist - a party member's is its leader's) */
		if (index != NONE)
		{
			view->chosen = index;
			h3_match_playlist(index, view->playlist, sizeof(view->playlist), view->playlist_line, sizeof(view->playlist_line));
		}
		snprintf(view->time, sizeof(view->time), "%d:%02d", seconds / 60, seconds % 60);
		view->searching = searching;
		view->looking = looking;
	}
	view->no_game = no_game;
	view->guest = !guide_signed_in();
	if (guide_match_found(map, sizeof(map), game_type, sizeof(game_type), &joined))
	{
		snprintf(view->map, sizeof(view->map), "%s", h3_match_map_name(map));
		snprintf(view->game_type, sizeof(view->game_type), "%s", h3_match_game_type_name(game_type));
		view->joined = joined;
	}
	switch (view->state)
	{
	case _h3_match_offline:
		snprintf(view->status, sizeof(view->status), "Internet play is off. Turn it on in the Delta Guide.");
		break;
	case _h3_match_down:
		snprintf(view->status, sizeof(view->status), "Matchmaking isn't answering right now.");
		break;
	case _h3_match_no_playlists:
		/* (A opens the server list) */
		snprintf(view->status, sizeof(view->status), "No Halo 3 playlist for these files. Press A for the server list.");
		break;
	case _h3_match_member:
		snprintf(view->status, sizeof(view->status), "Your party leader picks the playlist.");
		break;
	case _h3_match_searching:
		if (view->looking)
			snprintf(view->status, sizeof(view->status), "Players found. Looking for a server... %s", view->time);
		else
			snprintf(view->status, sizeof(view->status), "Searching... %s. %d searching.", view->time, view->searching);
		break;
	case _h3_match_found:
		snprintf(view->status, sizeof(view->status), "Game found: %s on %s%s. %s", view->game_type, view->map,
			guide_match_battle_rifles() ? ", BR starts" : "", view->joined ? "Joined." : "Joining...");
		break;
	default:
		snprintf(view->status, sizeof(view->status), "%s", view->no_game ? "No game found. Try again." :
			view->chosen == NONE ? "No Halo 3 playlists are on now." : view->guest ? "Ready. Playing as a guest." : "Ready");
		break;
	}
	/* (an action out, or the site's refusal, for a few seconds) */
	if (message && message[0] && view->state != _h3_match_offline)
		snprintf(view->status, sizeof(view->status), "%s", message);
	/* (ready, with a player banned from matchmaking: why START MATCHMAKING won't search) */
	else if (view->state == _h3_match_ready)
	{
		char why[H3_MATCH_LINE];

		if (banned(why, (int)sizeof(why)))
			snprintf(view->status, sizeof(view->status), "%s", why);
	}
	if (h3_match.said != view->state)
	{
		static char const *const words[NUMBER_OF_H3_MATCH_STATES] =
		{
			"none", "offline", "not answering", "party member", "ready", "searching", "game found", "no playlist for these files"
		};

		h3_match.said = view->state;
		platform_log("h3 match: %s", words[view->state]);
	}
}

int h3_match_start(void)
{
	short state = state_now(), index;
	char name[48], value[48], id[40], why[H3_MATCH_LINE];

	if (state != _h3_match_ready)
	{
		platform_log("h3 match: START MATCHMAKING: can't search now (%d)", (int)state);
		return 0;
	}
	/* (Halo 3's own check, before the search: a player banned from matchmaking) */
	if (banned(why, (int)sizeof(why)))
	{
		platform_log("h3 match: START MATCHMAKING: %s", why);
		return 0;
	}
	index = chosen_index();
	if (index == NONE || !guide_match_playlist(index, name, sizeof(name), value, sizeof(value)))
	{
		platform_log("h3 match: START MATCHMAKING: %s can't be searched (%s)", index == NONE ? "no playlist" : name,
			index == NONE ? "none listed" : value);
		return 0;
	}
	guide_match_playlist_id(index, id, sizeof(id));
	if (!guide_match_search(index))
	{
		platform_log("h3 match: %s not searched (%s)", id, guide_match_message()[0] ? guide_match_message() : "refused");
		return 0;
	}
	snprintf(h3_match.chosen, sizeof(h3_match.chosen), "%s", id);
	h3_match.asked = TRUE;
	platform_log("h3 match: searching %s", id);
	return 1;
}

boolean h3_match_matchmade(void)
{
	char map[48], game_type[48];
	boolean joined = FALSE;

	return guide_match_found(map, sizeof(map), game_type, sizeof(game_type), &joined) && joined;
}

int h3_match_cancel(void)
{
	if (!guide_match_can_cancel())
		return 0;
	platform_log("h3 match: search stopped");
	return guide_match_cancel();
}

#ifndef H3_MATCH_TEST
int h3_match_party(char names[][32], int most, int *leader)
{
	static struct delta_party party;
	int count = 0, k;

	*leader = -1;
	if (delta_party_get(&party) != DELTA_SERVICE_OK || !party.has)
		return 0;
	for (k = 0; k < party.count && count < most; k++)
	{
		snprintf(names[count], 32, "%s", party.members[k].name);
		if (party.members[k].leader)
			*leader = count;
		count++;
	}
	return count;
}
#endif

int h3_match_server_list(void)
{
	if (state_now() != _h3_match_no_playlists)
		return 0;
	platform_log("h3 match: no Halo 3 playlist for these files: the server list");
	return 1;
}

int h3_match_help(void)
{
	short state = state_now();

	if (state == _h3_match_offline)
	{
		platform_log("h3 match: internet play is off: the Guide on its setting");
		guide_open_setting("network.online");
		return 1;
	}
	if (state == _h3_match_member || state == _h3_match_down)
	{
		platform_log("h3 match: the Guide's PARTY");
		guide_open_party();
		return 1;
	}
	if (!guide_signed_in())
	{
		platform_log("h3 match: sign in: the Guide's FRIENDS");
		guide_open_friends();
		return 1;
	}
	return 0;
}

#endif
