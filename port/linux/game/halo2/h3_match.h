/*
H3_MATCH.H

(Halo 3 mode) Matchmaking from Halo 3's menus, on Delta: the site's Halo 3
playlists (its own list, no other title's), searched through the Guide's
one search (guide.h's guide_match_*), so PARTY in the Guide shows the same
search. Both front ends use it: the Xbox 360's matchmaking lobby, drawn
from the 360's mainmenu.map (h3_menu.c), and the basic front end's
MATCHMAKING for MCC's files, which have no menu screens (h3_menu_basic.c).
Which of the two is up is h3_menu_basic_active's choice.

The flow is the 360's: the lobby, PLAYLIST to pick one, START MATCHMAKING,
the search, the game found and joined. Added the way MCC does it: each
playlist's size and how many search it, cancel at any time (B), and the
reason in plain words when it can't search.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_MATCH_H
#define H3_MATCH_H

enum
{
	/* a build without the Guide (the consoles, the dedicated server) */
	_h3_match_none,
	/* internet play off (network.online) */
	_h3_match_offline,
	/* no playlists heard: the site's matchmaking isn't answering */
	_h3_match_down,
	/* in a party, not its leader: the leader searches */
	_h3_match_member,
	/* the playlists to pick from, nothing searched */
	_h3_match_ready,
	_h3_match_searching,
	_h3_match_found,
	/* the site answered, but none of its playlists is for this copy's files (the Xbox 360's before theirs are on,
	ODST's): the server list instead */
	_h3_match_no_playlists,
	NUMBER_OF_H3_MATCH_STATES
};

enum
{
	H3_MATCH_NAME = 48,
	H3_MATCH_LINE = 160,
};

struct h3_match_view
{
	short state;
	/* the playlist picked (its index, -1 for none), its name and its line:
	"4 vs 4, 0 searching" */
	short chosen;
	char playlist[H3_MATCH_NAME];
	char playlist_line[H3_MATCH_LINE];
	/* the lobby's status line: the search, the game found, or why it can't
	search; a refusal or "Sending" for a few seconds */
	char status[H3_MATCH_LINE];
	/* searching: "0:42", the players searching, a server being looked for */
	char time[16];
	int searching;
	int looking;
	/* found: the map's and game type's names ("Valhalla", "Slayer"), and
	whether it was joined */
	char map[H3_MATCH_NAME];
	char game_type[H3_MATCH_NAME];
	int joined;
	/* whether B or the row stops the search (searching, and it leads) */
	int can_cancel;
	/* the last search ended with no game */
	int no_game;
	/* not signed in to Delta: a guest searches too; Y signs in */
	int guest;
};

/* the lobby opened: the map sets found again, the playlists asked for */
void h3_match_open(void);
void h3_match_view(struct h3_match_view *view);
short h3_match_playlist_count(void);
/* a playlist's name and its line ("Free for all, 2-8 players. 3
searching.", or why it can't be searched); nonzero when it can be */
int h3_match_playlist(short index, char *name, int name_size, char *line, int line_size);
/* PLAYLIST's pick (kept for this run; -1 none: the first that can be
searched): nonzero if picked, zero for one that can't be searched */
int h3_match_choose(short index);
/* START MATCHMAKING: the picked playlist searched; nonzero if it was */
int h3_match_start(void);
/* the leader's search stopped; nonzero if it was */
int h3_match_cancel(void);
/* help where it can't search, or for a guest: internet play off opens
the Guide on that setting, a party member's or a site not answering the
Guide's PARTY, a guest's the Guide's FRIENDS to sign in; nonzero if it
opened */
int h3_match_help(void);
/* no playlist for this copy's set of files (_h3_match_no_playlists):
nonzero, and the front end opens its server list instead (the 360's XBOX
LIVE GAMES, the basic front end's ONLINE GAMES) */
int h3_match_server_list(void);
/* the party the lobby lists (its members' names, the leader's place in
leader, -1 for none): how many, 0 when not in one */
int h3_match_party(char names[][32], int most, int *leader);
/* whether the game this copy is in was found and joined by the search */
boolean h3_match_matchmade(void);
/* the site's map and game type IDs, as Halo 3 names them */
char const *h3_match_map_name(char const *id);
char const *h3_match_game_type_name(char const *id);

#endif
