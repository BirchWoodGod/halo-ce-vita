/*
DELTA_SOCIAL.H

Service 6, social: one friends list for every title (the site's friends,
requests, blocks and privacy rules, social.c), invites that name the game,
and parties. Today's friends state (POST /v1/social/state, polled by the
game list's thread while the player is somewhere that shows it) is read
through the backend; a title's menus get it as plain rows.

Invites and a party's go name the title of the game they lead to ("title":
"halo2"); a Halo CE one is byte for byte what it is today. A friend's row
says the title they play when the site sends it (the friends state's
"title", under the same privacy rules as their game: nothing to a player
they block, while they appear offline or hide their game): one online in
another title reads "Playing Halo 2" (a hidden one, or one not known here,
"Playing another game"). With none said, their line is as
it always was.

Joining a friend (A on their row) goes the way an invite does: the site's
POST /v1/social/join hands out their game's invite, or says why not, and
the title's own join path takes the link (its map files checked and its
refusals shown as for any invite). A friend in another title is only
named: "Playing Halo 3", nothing else offered.

Halo 2's own screens keep each player on its friends list as the game's
friend record does: a set of flags (DELTA_FRIEND_*, the record's own bits:
online, voice, playing, joinable, a request in or out, an invite to this
title's game or another's, an invite sent), which pick the rows' order and
what A offers on one (delta_social_people, delta_social_act). An invite is
kept on Delta until it is answered (the site's pending invites), so a copy
started later offers it at START (delta_social_pending).

A friend in another title: joining them asks first ("Start Halo 3 to join
them?"), as this engine starts again in another title's mode
(delta_social_join_any gives the link).

Messages - friend requests, game invites, party invites and clan
recruits in one list, with what was read - are the inbox's (delta_inbox.h),
answered through delta_social_act. No voice mail; mutes on the profile
come later.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_SOCIAL_H
#define DELTA_SOCIAL_H

enum
{
	DELTA_SOCIAL_NAME_SIZE = 32,
	DELTA_SOCIAL_STATUS_SIZE = 96,
	DELTA_SOCIAL_HANDLE_SIZE = 24,
	DELTA_SOCIAL_INVITE_ID_SIZE = 40,
};

/* a player's flags on the friends list, Halo 2's friend record's bits */
enum
{
	DELTA_FRIEND_ONLINE = 1 << 0,
	/* online with their voice chat on (the friends state's "voice") */
	DELTA_FRIEND_VOICE = 1 << 1,
	DELTA_FRIEND_PLAYING = 1 << 2,
	DELTA_FRIEND_JOINABLE = 1 << 3,
	/* a friend request from them, one to them */
	DELTA_FRIEND_REQUEST_IN = 1 << 4,
	DELTA_FRIEND_REQUEST_OUT = 1 << 5,
	/* an invite from them to a game of this title, of another */
	DELTA_FRIEND_INVITE_HERE = 1 << 6,
	DELTA_FRIEND_INVITE_OTHER = 1 << 7,
	/* an invite this player sent them lately */
	DELTA_FRIEND_INVITE_SENT = 1 << 8,
};

/* what A on a player can do (delta_social_act) */
enum
{
	DELTA_SOCIAL_ACT_ADD = 0,
	DELTA_SOCIAL_ACT_ACCEPT,
	DELTA_SOCIAL_ACT_DECLINE,
	DELTA_SOCIAL_ACT_REMOVE,
	DELTA_SOCIAL_ACT_BLOCK,
	DELTA_SOCIAL_ACT_UNBLOCK,
	DELTA_SOCIAL_ACT_CANCEL,
	/* to this copy's game */
	DELTA_SOCIAL_ACT_INVITE,
	/* an invite kept on Delta, by its ID */
	DELTA_SOCIAL_ACT_INVITE_ACCEPT,
	DELTA_SOCIAL_ACT_INVITE_DECLINE,
	/* a message (delta_inbox.h's), by its ID: read, and its answer (an
	accepted game invite's link as INVITE_ACCEPT's) */
	DELTA_SOCIAL_ACT_MESSAGE_READ,
	DELTA_SOCIAL_ACT_MESSAGE_ACCEPT,
	DELTA_SOCIAL_ACT_MESSAGE_DECLINE,
	NUMBER_OF_DELTA_SOCIAL_ACTS
};

/* a friend as a title's menus list them */
struct delta_social_friend
{
	char handle[DELTA_SOCIAL_HANDLE_SIZE];
	/* their Delta Tag, as the title's menus can show it */
	char name[DELTA_SOCIAL_NAME_SIZE];
	/* "Slayer · Blood Gulch · 11/16", "Online", "Offline" */
	char status[DELTA_SOCIAL_STATUS_SIZE];
	int online;
	int playing;
	int joinable;
	/* the title they play (titles.h's; 0: not said) */
	int title;
	/* DELTA_FRIEND_*; and the ID of their invite (pending, else
	short-lived), "" for none */
	unsigned flags;
	char invite[DELTA_SOCIAL_INVITE_ID_SIZE];
	/* the title their invite leads to (0: Halo 1's or not said) */
	int invite_title;
};

/* an invite as a title's menus offer it (at START, at launch) */
struct delta_social_invite
{
	char id[DELTA_SOCIAL_INVITE_ID_SIZE];
	char handle[DELTA_SOCIAL_HANDLE_SIZE];
	char name[DELTA_SOCIAL_NAME_SIZE];
	/* its game's line ("Slayer · Lockout"), "" none known */
	char game[DELTA_SOCIAL_STATUS_SIZE];
	int title;
	long long expires;
};

/* a player this player played with lately (RECENT) */
struct delta_social_recent
{
	char handle[DELTA_SOCIAL_HANDLE_SIZE];
	char name[DELTA_SOCIAL_NAME_SIZE];
	char status[DELTA_SOCIAL_STATUS_SIZE];
	int is_friend;
	int requested;
	/* their Halo 2 look (appearance sync's "appearance": colors, emblem,
	flags, model), "" not known */
	char halo2_look[48];
};

/* the summary a menu line shows */
struct delta_social_summary
{
	/* DELTA_SERVICE_OK (loaded), _WAITING (not yet), _OFFLINE (no profile) */
	int state;
	int friends;
	int online;
	int requests;
	int invites;
};

/* this player's friends, online first (the site's order), as title's
menus show them, up to most: the count, or DELTA_SERVICE_OFFLINE (no
profile here) or _WAITING (not loaded yet). Asks the friends state to be
polled (a friends screen is open) */
int delta_social_friends(int title, struct delta_social_friend *rows, int most);
/* the counts (summary->state as delta_social_friends') */
void delta_social_summarize(struct delta_social_summary *summary);
/* a menu line of the summary ("3 of 12 friends online", "No friends yet",
"Not signed in to Delta"): its length */
int delta_social_summary_line(const struct delta_social_summary *summary, char *text, int size);

/* a title's friends screen opened (1) or closed (0): told to the network
only when it changes, so an opening asks for the friends soon once */
void delta_social_screen(int open);

/* this player's own Delta Tag (the state's name, else the profile's
handle) and handle: 1, or 0 with no profile here */
int delta_social_own_tag(char *tag, int size, char *handle, int handle_size);

/* the members of POST /v1/social/invite (to a friend's handle, the game's
invite or ""), with the game's title when it says one: as
social_invite_fields', a Halo 1 invite byte for byte; -1 when not valid */
int delta_social_invite_fields(char *fields, int size, int title, const char *handle, const char *invite);

/* A on a friend's row in title's menus: DELTA_SERVICE_WAITING (asked: the
answer by delta_social_join_answer), else DELTA_SERVICE_REFUSED with line
a plain line why ("Playing Halo 3", "They're offline.", "Can't join right
now."), or _OFFLINE (no profile here; line says so) */
int delta_social_join(int title, const char *handle, char *line, int size);
/* the join's answer: DELTA_SERVICE_OK (link: the friend's game's
halo://join link, for the title's own invite join), _WAITING, or
_REFUSED (line: the site's reason, "Their game is full.") */
int delta_social_join_answer(char *link, int size, char *line, int line_size);

/* everyone on the friends list as Halo 2's screens list them, up to most:
those with an invite first, then requests to this player, friends online,
friends offline, then requests this player sent; each with its flags. The
count, or DELTA_SERVICE_OFFLINE / _WAITING as delta_social_friends' */
int delta_social_people(int title, struct delta_social_friend *rows, int most);
/* the invites waiting for this player, newest first (those kept on Delta;
a site from before them: the short-lived ones), up to most: the count, or
DELTA_SERVICE_OFFLINE / _WAITING */
int delta_social_pending(int title, struct delta_social_invite *rows, int most);
/* RECENT: the players played with lately, up to most: the count, or
DELTA_SERVICE_OFFLINE / _WAITING */
int delta_social_recent(struct delta_social_recent *rows, int most);
/* A on a recent player's row: their game asked of the site as a friend's
is (POST /v1/social/join: the site says whether it takes this player - a
game open to anyone does), answered by delta_social_join_answer. As
delta_social_join, with "They aren't on your recent players." for a handle
not on the list */
int delta_social_join_recent(const char *handle, char *line, int size);
/* a Halo 2 look's model and first color: 1 when look is one (8 numbers up
to 255), else 0 (*model 0 Spartan, 1 Elite) */
int delta_social_halo2_look(const char *look, int *model, int *color);
/* a row's flags, as delta_social_people makes them (for a friend's
handle): 0 for none known */
unsigned delta_social_flags(int title, const char *handle);

/* an action (DELTA_SOCIAL_ACT_*) on a player by handle (an invite's ID for
the invite answers): DELTA_SERVICE_WAITING (asked: delta_social_act_answer),
or _REFUSED / _OFFLINE with line why ("Still sending. Try again in a
moment.") */
int delta_social_act(int act, const char *handle, char *line, int size);
/* its answer: DELTA_SERVICE_OK (link: an accepted invite's halo://join
link, "" for the others), _WAITING, or _REFUSED (line: the site's words) */
int delta_social_act_answer(char *link, int size, char *line, int line_size);
/* a friend in another title's game asked for anyway, after the player
said yes to starting that title (delta_social_join's other-title line):
as delta_social_join, with *other the title they play */
int delta_social_join_any(int title, const char *handle, int *other, char *line, int size);

/* Appear Offline (Halo 2's own row; the Guide's privacy switch): 1 when
this player appears offline to friends, 0 when not, or
DELTA_SERVICE_OFFLINE / _WAITING as delta_social_friends'. A choice just
made reads as made until the friends state says it, or a few states later
(the site said no) */
int delta_social_appear_offline(void);
/* Appear Offline chosen (1) or not (0): the profile's privacy setting
("appear_offline") asked of the site. DELTA_SERVICE_WAITING (asked), or
_OFFLINE (no profile here) */
int delta_social_set_appear_offline(int on);

/* how many messages are unread (delta_inbox.h's), or DELTA_SERVICE_OFFLINE
/ _WAITING as delta_social_friends'; 0 from a site that sends none */
int delta_social_messages(int title);

/* the friends state as last read (delta_inbox.c reads its messages), or
NULL with *answer DELTA_SERVICE_OFFLINE / _WAITING */
struct social_state;
const struct social_state *delta_social_state(int *answer);

#endif
