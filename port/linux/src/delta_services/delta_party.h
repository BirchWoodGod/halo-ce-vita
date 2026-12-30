/*
DELTA_PARTY.H

Service 6, social: parties, for a title's own screens. One party service
for every title (the site's /v1/party, party.py): up to 8 players, a
leader who says where the party goes, who can join (anyone, friends or
invite only), invites to friends, a friend's party joined from their row,
kicks and the lead passed on. Halo 1 shows it in the Guide's PARTY; Halo 2
shows it as its squad (game/halo2/h2_party.c), Halo 3's lobby next.

The party plays its leader's title: each ask names the copy's title (a
Halo 1 copy's asks are byte for byte as they were), and the leader's says
the party's. The leader's lobby is the party's session: the leader's copy
tells the party its game (delta_party_go) as it hosts or joins one, and a
member's copy in the same title follows it (delta_party_follow) through the
title's own invite join.

Nothing here talks to the network: the party is read, and its actions
asked for, through the backend (delta_services.h), as the friends are.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_PARTY_H
#define DELTA_PARTY_H

enum
{
	DELTA_PARTY_LARGEST = 8,
	DELTA_PARTY_MEMBER_ID_SIZE = 12,
	DELTA_PARTY_ID_SIZE = 20,
	DELTA_PARTY_NAME_SIZE = 32,
	DELTA_PARTY_HANDLE_SIZE = 24,
	DELTA_PARTY_LINK_SIZE = 192,
	DELTA_PARTY_LINE_SIZE = 96,
	DELTA_PARTY_MOST_INVITES = 8,
};

/* who can join: the site's "who_can_join" ("anyone", "friends", "invite") */
enum
{
	DELTA_PARTY_ANYONE = 0,
	DELTA_PARTY_FRIENDS,
	DELTA_PARTY_INVITE_ONLY,
};

struct delta_party_member
{
	char id[DELTA_PARTY_MEMBER_ID_SIZE];
	/* their Delta Tag, or a copy's game name */
	char name[DELTA_PARTY_NAME_SIZE];
	/* "" for a copy with no profile */
	char handle[DELTA_PARTY_HANDLE_SIZE];
	int leader;
	int you;
};

/* a friend's invite to their party */
struct delta_party_invite
{
	char party[DELTA_PARTY_ID_SIZE];
	char from[DELTA_PARTY_HANDLE_SIZE];
	char name[DELTA_PARTY_NAME_SIZE];
	int size;
	/* the party's title (titles.h's) */
	int title;
};

struct delta_party
{
	/* in a party */
	int has;
	char id[DELTA_PARTY_ID_SIZE];
	/* this player leads it; it has a leader at all */
	int leader;
	int has_leader;
	/* DELTA_PARTY_ANYONE, _FRIENDS or _INVITE_ONLY */
	int rule;
	/* what it plays (titles.h's: its leader's title) */
	int title;
	int largest;
	int count;
	struct delta_party_member members[DELTA_PARTY_LARGEST];
	/* the leader's game, for a member: its serial (0: none), its
	halo://join link or why not ("Can't follow: the game is full."), and
	its title */
	long long go_serial;
	char go_join[DELTA_PARTY_LINK_SIZE];
	char go_error[DELTA_PARTY_LINE_SIZE];
	int go_title;
	/* invites to other parties */
	int invite_count;
	struct delta_party_invite invites[DELTA_PARTY_MOST_INVITES];
};

/* a friend's party as their row shows it (size 0: none, or not shown) */
struct delta_party_presence
{
	int size;
	int largest;
	int title;
	int with_you;
	int joinable;
};

/* the party now: DELTA_SERVICE_OK (party filled; has 0: in none), or
_OFFLINE (no Delta here) */
int delta_party_get(struct delta_party *party);
/* a friend's party, by their handle, as their row says it: 1 if they are
in one, else 0 (presence zeroed) */
int delta_party_of_friend(const char *handle, struct delta_party_presence *presence);
/* who can join, the site's word for it ("friends") and back */
const char *delta_party_rule_key(int rule);
int delta_party_rule_of_key(const char *key);

/* the actions, asked of the site (the answer by delta_party_answer):
DELTA_SERVICE_WAITING (asked), _BAD (not something the site takes),
_OFFLINE, or _REFUSED (one is still out) */
int delta_party_create(void);
int delta_party_invite(const char *handle);
int delta_party_accept(const char *party_id);
int delta_party_decline(const char *party_id);
int delta_party_join_friend(const char *handle);
int delta_party_leave(void);
int delta_party_kick(const char *member_id);
int delta_party_lead(const char *member_id);
int delta_party_set_rule(int rule);
/* the last action's answer: DELTA_SERVICE_OK, _WAITING, or _REFUSED (line:
why, in a plain line) */
int delta_party_answer(char *line, int size);

/* the leader's game (its halo://join link or invite code), told to the
party: once per game, as the leader hosts or joins it */
void delta_party_go(const char *invite);

/* what a member's copy does with the leader's go (seen: the go serial it
last acted on; current: the game it is in, "" for none; hosting: it hosts
others): */
enum
{
	/* nothing new */
	DELTA_PARTY_FOLLOW_NONE = 0,
	/* the leader's game is this one */
	DELTA_PARTY_FOLLOW_THERE,
	/* can't: the line says why */
	DELTA_PARTY_FOLLOW_CANT,
	/* another title's game: the line names it */
	DELTA_PARTY_FOLLOW_OTHER_TITLE,
	/* follow: link is the game's halo://join link */
	DELTA_PARTY_FOLLOW_GO,
};
int delta_party_follow(const struct delta_party *party, int title, long long seen, const char *current,
	int hosting, char *link, int link_size, char *line, int line_size);

/* a title's own menus follow the leader (1), so the Guide doesn't offer it
too; 0 when they stop */
void delta_party_title_follows(int on);
int delta_party_title_following(void);

#endif
