/*
DELTA_PLAYLISTS.H

Service 8, playlists: matchmaking's lists of games. Today:

- the site's playlists FIND GAME searches (GET/POST /v1/match, social.h's
  social_match): Halo CE's, and a playlist that says no title is Halo
  CE's;
- the playlist a dedicated server plays (its playlist title, which Halo 2's
  pregame lobby shows: kind 56, h2_lobby_info.c), real for any title.

Playlists v2 (after New Year) follow Halo 3's model: playlist types (any
party, parties of one, teams, teams with party limits, parties up to a
team), team and party sizes, imbalance, guests, a skill range that widens,
vetoes, and game sets that name variant and map files the player already
has (MCC's included, never hosted). Halo 2's menus get them as its 16
playlist records; Halo 3's as its playlist and game set files.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_PLAYLISTS_H
#define DELTA_PLAYLISTS_H

enum
{
	DELTA_PLAYLIST_ID_SIZE = 40,
	DELTA_PLAYLIST_NAME_SIZE = 48,
	/* Halo 2's playlist records hold 16 */
	DELTA_PLAYLISTS_MOST = 16,
};

/* a playlist's type (Halo 2's and Halo 3's five) */
enum
{
	DELTA_PLAYLIST_ANY_PARTY = 1,
	DELTA_PLAYLIST_PARTIES_OF_ONE,
	DELTA_PLAYLIST_TEAMS,
	DELTA_PLAYLIST_TEAMS_PARTY_LIMITS,
	DELTA_PLAYLIST_PARTIES_UP_TO_A_TEAM,
};

struct delta_playlist
{
	int title;
	char id[DELTA_PLAYLIST_ID_SIZE];
	char name[DELTA_PLAYLIST_NAME_SIZE];
	int type;
	/* 0: free for all */
	int teams;
	int minimum_players;
	int maximum_players;
	int largest_party;
	/* players searching it now, and in its games now (0: the site doesn't
	say) */
	int searching;
	int playing;
	/* (Halo 2's hopper rules) this copy's level in it (1 to 50, 0 none
	yet), the access level it needs (0 to 7), listed to everyone anyway */
	int level;
	int required_level;
	int always_listed;
};

/* the playlists for a title, up to most: the count (0 none), or
DELTA_SERVICE_OFFLINE (no matchmaking here) / _NOT_YET (a title whose
playlists come with v2) */
int delta_playlists_list(int title, struct delta_playlist *rows, int most);
/* the playlist the game this copy is in plays (a dedicated server's) into
name: its length, 0 for none (a custom game) */
int delta_playlists_lobby(char *name, int size);
/* a menu line for title: the lobby's playlist, else the title's playlists
("Team Slayer", "4 playlists", "Custom games"): its length */
int delta_playlists_line(int title, char *text, int size);

/* not yet: a search with v2's rules (party, skill range, vetoes); NOT_YET */
int delta_playlists_search(int title, const char *playlist, int players);

#endif
