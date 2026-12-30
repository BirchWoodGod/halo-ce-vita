/*
H3_ONLINE.H

(Halo 3 mode) What Halo 3 asked Xbox Live for about the player, answered by
Delta's services:

- presence: what the player is doing, told to Delta's presence about once a
  second (delta_presence.h), as Halo 3 set its rich presence contexts (mode,
  difficulty, game type, map, the search) at most once a second on a change;
- the message of the day, which Halo 3 read from its title storage
  (motd.bin) for the headquarters pane: the Halo 3 set's motd from Delta's
  game files (delta_config_files.h);
- the tips the matchmaking search screen showed (matchmaking_tips.bin): the
  Halo 3 set's tips, a new one every tip_cycle_time seconds.

The rules alone (no engine state) are h3_online_rules.h.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_ONLINE_H
#define H3_ONLINE_H

/* where a front end is, for presence (h3_menu.c's and h3_menu_basic.c's) */
enum
{
	_h3_online_where_none,
	_h3_online_where_main,
	_h3_online_where_campaign_lobby,
	_h3_online_where_matchmaking_lobby,
	_h3_online_where_searching,
	_h3_online_where_custom_lobby,
	_h3_online_where_forge_lobby,
	_h3_online_where_theater_lobby,
	NUMBER_OF_H3_ONLINE_WHERES
};

/* (once a frame, Halo 3 mode: h3_menu_update) presence told, at most once a second */
void h3_online_update(void);

/* the message of the day: its heading and its text, the Halo 3 set's; FALSE when there is none */
int h3_online_motd(char *heading, int heading_size, char *text, int text_size);

/* the search screen's tip now (cycle: its seconds, 0 for Halo 3's own); FALSE when there are none */
int h3_online_tip(int cycle_seconds, char *text, int size);

/* the front ends' (h3_menu.c, h3_menu_basic.c): where each is, _h3_online_where_none when not up */
short h3_menu_online_where(void);
short h3_menu_basic_online_where(void);

#endif
