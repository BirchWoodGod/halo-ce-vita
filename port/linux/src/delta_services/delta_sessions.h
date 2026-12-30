/*
DELTA_SESSIONS.H

Service 3, sessions and the game list: a game's record (its title, map,
players and open slots, privacy) and how a player gets into it (its
halo://join invite, the join token). Today's game list (browser.c's
announce and list, p2p_lobby.c's rows) is this service: every announce of
a title other than Halo CE says its title ("title": "halo2") and is closed
to other titles' copies (titles.h), and a copy lists its own title's games.

The record below is what a title's menus and a native core's session calls
(Halo 2's XOnlineMatchSession*, Halo 3's XSession*) read and write; the
game list's announce fills it today. Matchmade sessions (a playlist's
search making one) come with playlists v2.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_SESSIONS_H
#define DELTA_SESSIONS_H

enum
{
	/* an invite's 64 (or a password game's 44) hexadecimal digits */
	DELTA_SESSION_INVITE_SIZE = 65,
	DELTA_SESSION_NAME_SIZE = 64,
	DELTA_SESSION_MAP_SIZE = 64,
	DELTA_SESSION_LINK_SIZE = 96,
	/* Halo 2's session attributes (XOnlineMatchSession's 7 numbers) */
	DELTA_SESSION_ATTRIBUTES = 7,
};

/* who may join */
enum
{
	DELTA_SESSION_PUBLIC = 0,
	DELTA_SESSION_FRIENDS,
	DELTA_SESSION_INVITE_ONLY,
};

struct delta_session
{
	int title;
	char invite[DELTA_SESSION_INVITE_SIZE];
	char name[DELTA_SESSION_NAME_SIZE];
	char map[DELTA_SESSION_MAP_SIZE];
	/* the playlist it is for ("" a custom game) */
	char playlist[DELTA_SESSION_NAME_SIZE];
	int players;
	int maximum_players;
	/* the open slots, public and private (a private slot is a friend's or
	an invite's) */
	int public_open;
	int private_open;
	int privacy;
	int locked;
	/* a native core's own numbers (Halo 2: playlist, skill, ...), kept as
	they are */
	long attributes[DELTA_SESSION_ATTRIBUTES];
};

/* the join link of an invite ("halo://join/<invite>"): its length, -1 for
an invite that is not one */
int delta_session_join_link(const char *invite, char *link, int size);
/* the query a copy of title asks the game list with ("title=halo2"; Halo
1's: "", the list's own default), into query: its length */
int delta_session_list_query(int title, char *query, int size);
/* whether a game of game_title is shown to a copy of own_title (the list
filter): the same title, Halo 1 for anything that says none */
int delta_session_listed_for(int game_title, int own_title);
/* the open slots of a record (public first): fills public_open and
private_open from players, maximum_players and the private slots kept */
void delta_session_slots(struct delta_session *session, int private_slots);

/* not yet: a matchmade session (a playlist search making one); NOT_YET */
int delta_session_create_matchmade(int title, const char *playlist, struct delta_session *session);

#endif
