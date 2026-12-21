/*
DELTA_PRESENCE.H

Service 5, presence: which title a player is in, what they are doing, and
(when it can be joined) which game. Today a copy tells the site the game
it plays in by that game's invite (POST /v1/presence {"invite"}, browser.c
about once a minute in a Delta game; social.c's schedule), and friends see
it under the profile's privacy rules (strangers learn nothing).

What the game sends now: the title. browser.c adds "title" to another
title's presence with a game's invite (delta_titles.h); a Halo CE request
stays byte for byte what it is today. Not sent yet: the activity, and
presence without a game. delta_presence_fields below makes both (so a
friend can read "Playing Halo 2 · Campaign") and the site takes them; the
game calls it once presence without a game is built. The same privacy
switches cover both.

Halo 2's native presence blob (4 bytes: a magic, minutes, a state, a
session) maps to {title, activity, invite} in the stub table.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_PRESENCE_H
#define DELTA_PRESENCE_H

/* what a player is doing */
enum
{
	DELTA_ACTIVITY_NONE = 0,
	DELTA_ACTIVITY_MENUS,
	DELTA_ACTIVITY_CAMPAIGN,
	DELTA_ACTIVITY_MULTIPLAYER,
	DELTA_ACTIVITY_SPLITSCREEN,
	NUMBER_OF_DELTA_ACTIVITIES
};

/* an activity's key ("campaign"; "" for none) */
const char *delta_presence_activity_key(int activity);
/* an activity's words for a friend's row ("Campaign") */
const char *delta_presence_activity_words(int activity);

/* the members of POST /v1/presence besides the key: the invite (the
game's, "" none), then for a title other than Halo 1 its "title" and
"activity". Halo 1 with an invite: exactly social_presence_fields'. Its
length, -1 when there is nothing the site takes (no invite and Halo 1, an
invite that is not one, or no room) */
int delta_presence_fields(char *fields, int size, int title, int activity, const char *invite);

/* a friend's line for a title and activity ("Halo 2 · Campaign"; Halo 1's
"Halo · Campaign"): its length */
int delta_presence_line(int title, int activity, char *text, int size);

#endif
