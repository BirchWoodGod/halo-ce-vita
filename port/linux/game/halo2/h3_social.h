/*
H3_SOCIAL.H

(Halo 3 mode) Friends and the player card in Halo 3's menus, on Delta's
friends service (delta_social.h, service 6): what both front ends show -
the Xbox 360's, drawn from mainmenu.map's screens (h3_menu.c), and the
basic front end for files without that map (h3_menu_basic.c).

The original's flow: Y on the main menu, a lobby or the searching screen
showed the console's friends list, and a friend's card offered Halo 3's
own actions, Service Record, File Share and Join Game. Here Y opens the
friends list in Halo 3's selection screen (one row a friend, their status
beside it), and A a player's card, Halo 3's player select screen, whose
actions are Halo 3's where it has one and Delta's otherwise:

- Join Game (a friend in a Halo 3 game that takes players), Accept and
  Decline Game Invite (an invite of theirs waiting);
- Service Record and File Share: Delta's line that those services are
  coming, until they are (delta_stats.h, delta_file_share.h);
- Send Game Invite (this player in an online game), Send Friend Request,
  Accept and Decline Friend Request, Cancel Friend Request, Remove Friend.

A join goes through Halo 3's own invite join (halo2_mode_join_invite),
which opens the custom games lobby. Nothing here is new on the wire: each
action is one the friends service already has.

Clans (Delta's, service 12: Halo 3 had none; delta_clans.h): the friends
list's first row is the player's clan. Its screen lists the roster with
each member's rank and where they are, the players it recruited, or the
clans that recruited the player; a member's card offers what the
player's rank may do to theirs (Promote to Officer, Demote to Member,
Make Leader, Kick From Clan; Leave Clan on one's own), a recruit's Take
Back Recruit, a recruiting clan's Join Clan and Decline. Recruit to Clan
is on a friend's card. What a rank may do is the site's to decide.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_SOCIAL_H
#define H3_SOCIAL_H

enum
{
	H3_SOCIAL_ROWS = 64,
	H3_SOCIAL_ACTIONS = 8,
	H3_SOCIAL_NAME = 32,
	H3_SOCIAL_LINE = 160,
};

/* a row's kind, beside the friends service's own flags (DELTA_FRIEND_*) */
enum
{
	/* a player met lately, not on the friends list */
	H3_SOCIAL_RECENT = 1 << 16,
	/* the friends list's clan row: A opens the clan's screen */
	H3_SOCIAL_CLAN_ROW = 1 << 17,
	/* the clan's screen's rows: a member, a recruit waiting, a clan that recruited the player */
	H3_SOCIAL_MEMBER = 1 << 18,
	H3_SOCIAL_RECRUITED = 1 << 19,
	H3_SOCIAL_CLAN_INVITE = 1 << 20,
	/* the member is this player */
	H3_SOCIAL_YOU = 1 << 21,
};

/* what the player card offers */
enum
{
	_h3_social_join,
	_h3_social_invite_accept,
	_h3_social_invite_decline,
	_h3_social_service_record,
	_h3_social_file_share,
	_h3_social_invite,
	_h3_social_add,
	_h3_social_accept,
	_h3_social_decline,
	_h3_social_cancel,
	_h3_social_remove,
	/* (clans) */
	_h3_social_recruit,
	_h3_social_unrecruit,
	_h3_social_promote,
	_h3_social_demote,
	_h3_social_transfer,
	_h3_social_kick,
	_h3_social_leave,
	_h3_social_clan_join,
	_h3_social_clan_decline,
	NUMBER_OF_H3_SOCIAL_ACTIONS
};

/* a friends list row */
struct h3_social_row
{
	/* their Delta handle ("" for the row that says why there are none) */
	char handle[24];
	char name[H3_SOCIAL_NAME];
	/* where they are ("Playing Halo 2", "Online", "Offline"), the line the list shows beside them */
	char status[96];
	/* the list's second column: "Friend Request", "Game Invite", "Online", "Offline", their game's mode */
	char column[32];
	unsigned flags;
	/* (a member's rank, delta_clans.h's; a recruiting clan's ID) */
	short rank;
	int clan;
};

/* the friends screen opened or closed: the friends asked for while it is up */
void h3_social_screen(int open);
/* the friends list, invites first, then requests, friends online and offline, then requests sent: the count (one row
saying why when there are none: no friends yet, loading, not signed in) */
int h3_social_rows(struct h3_social_row *rows, int most);
/* the description under the list for a row: their status, and what A does */
void h3_social_row_line(struct h3_social_row const *row, char *text, int size);

/* the clan's screen: its rows (the roster - this player's own row first -, then the players it recruited; with no
clan, the clans that recruited the player; one row saying why when none), its title ("[BGB] Blood Gulch Blues",
"CLAN"), and the line under the list for a row */
int h3_social_clan_rows(struct h3_social_row *rows, int most);
void h3_social_clan_title(char *text, int size);
void h3_social_clan_line(struct h3_social_row const *row, char *text, int size);

/* the player card opened on a row (FALSE for the row that says why there are none) */
int h3_social_card_open(struct h3_social_row const *row);
/* the card's player: name and status (their flags as they are now) */
void h3_social_card(char *name, int name_size, char *status, int status_size);
/* the card's actions, in the order the card lists them: their count */
int h3_social_actions(short *actions, int most);
/* an action's words (Halo 3's where the original has them: Join Game, Service Record, File Share, Send Friend
Request) and the line saying what it does */
char const *h3_social_action_name(short action);
char const *h3_social_action_line(short action);
/* an action asked for: 1 asked (its answer comes with h3_social_update), else 0 and h3_social_said has why */
int h3_social_act(short action);
/* whether an action or a join is out */
int h3_social_busy(void);

/* each frame a front end is up: the answers taken, a join's link joined through Halo 3's invite join */
void h3_social_update(void);
/* a line for the front end's dialog (a refusal, a service's not-yet line, what an action did), taken once: its title
("FRIENDS", "SERVICE RECORD") and text. FALSE for none */
int h3_social_said(char *title, int title_size, char *text, int text_size);
/* an action finished (taken once): the card is done with, the list shows the change */
int h3_social_done(void);

#endif
