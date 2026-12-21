/*
DELTA_SOCIAL.H

Service 6, social: one friends list for every title (the site's friends,
requests, blocks and privacy rules, social.c), invites that name the game,
and parties. Today's friends state (POST /v1/social/state, polled by the
game list's thread while the player is somewhere that shows it) is read
through the backend; a title's menus get it as plain rows.

Invites and a party's go name the title of the game they lead to ("title":
"halo2"); a Halo CE one is byte for byte what it is today. A friend's row
says the title they play once the site sends it (today's state has no
title: their game's line is Halo CE's).

Messages (Halo 2's voice mail, Halo 3's message compose) are the inbox's,
later. Mutes on the profile come with the inbox.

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

/* not yet: messages (an inbox) and mutes kept on the profile; NOT_YET */
int delta_social_messages(int title);

#endif
