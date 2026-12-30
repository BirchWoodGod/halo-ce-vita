/*
H2_PARTY.H

(Halo 2 mode) Halo 2's squad is a Delta party (delta_party.h): the PARTY
dialog over Xbox Live's FRIENDS, invites to it offered in Halo 2's own
question, the friends' rows saying their party, and the squad leader's
lobby as the party's session - the leader's copy tells the party the game
it hosts or joins, and the members' copies follow it into that lobby
through Halo 2's own invite join.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H2_PARTY_H
#define H2_PARTY_H

#include "h2_menu.h"

/* each frame Halo 2's menus are up (asking: a question may be put to the
player now - the main menu or XBOX LIVE on top): the leader's game told,
a member following it, an invite offered, an action's answer shown */
void h2_party_update(unsigned long now, int asking);
/* FRIENDS' PARTY row: its words and its line */
void h2_party_friends_row(char *words, int words_size, char *line, int line_size);
/* the PARTY dialog's header and rows */
void h2_party_fill(struct h2_menu_file_screen *shown);
/* a row of it chosen (by its id): 1 if it was one of the party's */
int h2_party_choose(char const *id);
/* a friend's row: their party said after their line */
void h2_party_friend_line(char const *handle, char *line, int size);
/* A on a friend's row: 1 if it joined their party (they're in one that
takes this player, and not in a game to join instead), else 0 */
int h2_party_friend_chosen(char const *handle, int playing);

/* (h2_menu.c) the error dialog over the menus with this line; a question
(title, message, its two answers; chosen: the first's deed, the second's
other): 1 if asked */
void h2_menu_party_error(char const *text);
int h2_menu_party_ask(char const *title, char const *message, char const *yes, char const *no,
	void (*chosen)(void), void (*other)(void));

#endif
