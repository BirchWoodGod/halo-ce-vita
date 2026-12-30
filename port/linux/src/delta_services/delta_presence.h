/*
DELTA_PRESENCE.H

Service 5, presence: which title a player is in, what they are doing, and
(when it can be joined) which game. Today a copy tells the site the game
it plays in by that game's invite (POST /v1/presence {"invite"}, browser.c
about once a minute in a Delta game; social.c's schedule), and friends see
it under the profile's privacy rules (strangers learn nothing).

What the game sends: a title's menus and game say what the player is doing
(browser_presence_activity, about once a second: the title, the activity,
and who its lobby takes), and browser.c's thread sends it, made by
delta_presence_fields: the title (not for Halo 1), the activity, the
game's invite when it has one, the lobby (not for Halo 1). A Halo 1 game
with an invite is byte for byte what it always was. Sent on a change, at
most one every DELTA_PRESENCE_GAP, and once every DELTA_PRESENCE_HEARTBEAT
(delta_presence_due), so a friend reads "Playing Halo 2 · Custom game"
soon after it changes. The same privacy switches cover all of it.

Halo 3 says more, as its rich presence did (delta_presence_detail_fields,
browser_presence_detail): the stage (a lobby, the search, a game), a
campaign's difficulty and co-op, a custom game's game type, a Forge game's
level - keys alone, never words a player typed - after the rest.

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
	/* a custom game's lobby or game, a playlist's (newer sites') */
	DELTA_ACTIVITY_CUSTOM,
	DELTA_ACTIVITY_MATCHMAKING,
	/* Halo 3's Forge and Theater (a lobby or a game of either) */
	DELTA_ACTIVITY_FORGE,
	DELTA_ACTIVITY_THEATER,
	NUMBER_OF_DELTA_ACTIVITIES
};

/* who a lobby takes (the site's "lobby"; none: the profile's "who can
join" alone), as Halo 2's lobby privacy has them */
enum
{
	DELTA_LOBBY_NONE = 0,
	DELTA_LOBBY_OPEN,
	DELTA_LOBBY_FRIENDS,
	DELTA_LOBBY_INVITE,
	DELTA_LOBBY_CLOSED,
	NUMBER_OF_DELTA_LOBBIES
};

/* what more a title says of it (Halo 3's, as its rich presence did): each a
key - [a-z0-9_], at most DELTA_PRESENCE_KEY_SIZE - 1 - or NULL / "" for none */
struct delta_presence_detail
{
	/* "lobby", "searching", "playing" */
	const char *stage;
	/* a campaign's: "easy" .. "legendary", and more than one player in it */
	const char *difficulty;
	int coop;
	/* a custom game's game type ("slayer"), a Forge game's level ("shrine") */
	const char *game_type;
	const char *map;
};

/* the schedule: a change goes no sooner than this after the last one sent,
and the same is sent again this often */
enum
{
	DELTA_PRESENCE_GAP = 10000,
	DELTA_PRESENCE_HEARTBEAT = 60000,
	DELTA_PRESENCE_FIELDS_SIZE = 256,
	DELTA_PRESENCE_KEY_SIZE = 32,
	/* the room the detail's members take at most */
	DELTA_PRESENCE_DETAIL_SIZE = 160,
};

struct delta_presence_schedule
{
	/* something was sent, when, and what */
	int sent;
	unsigned long last;
	char said[DELTA_PRESENCE_FIELDS_SIZE];
};

/* an activity's key ("campaign"; "" for none) */
const char *delta_presence_activity_key(int activity);
/* an activity's words for a friend's row ("Campaign") */
const char *delta_presence_activity_words(int activity);

/* a lobby's key ("invite"; "" for none) */
const char *delta_presence_lobby_key(int lobby);
/* a lobby's key read back: DELTA_LOBBY_*, DELTA_LOBBY_NONE for one not known */
int delta_presence_lobby_of(const char *key);
/* an activity's key read back: DELTA_ACTIVITY_*, DELTA_ACTIVITY_NONE for one not known */
int delta_presence_activity_of(const char *key);

/* the members of POST /v1/presence besides the key: the invite (the
game's, "" none), then for a title other than Halo 1 its "title" and
"activity". Halo 1 with an invite: exactly social_presence_fields'; Halo 1
without one: its "activity" alone. Its length, -1 when there is nothing
the site takes (no invite and no activity, an invite that is not one, or
no room) */
int delta_presence_fields(char *fields, int size, int title, int activity, const char *invite);
/* the same with who the lobby takes (DELTA_LOBBY_*: "lobby", not for Halo 1) */
int delta_presence_fields_lobby(char *fields, int size, int title, int activity, const char *invite, int lobby);

/* fields with ", \"voice\": true" added for a title other than Halo 1 whose
player has voice chat on (Halo 2's friend record's voice flag; nothing for
Halo 1 or with voice off, so those are as they were): the new length, or
-1 when it doesn't fit (fields then empty). length: fields' length now */
int delta_presence_add_voice(char *fields, int size, int length, int title, int voice);
/* the detail's members, to follow the others (", \"stage\": \"lobby\", ...":
not for Halo 1 or no title; Halo 2 sends its own only with
debug.presence_detail): their length, 0 for none, -1 when one is not a key
or there is no room (then fields is "") */
int delta_presence_detail_fields(char *fields, int size, int title, const struct delta_presence_detail *detail);
/* a campaign difficulty's key (0 "easy" to 3 "legendary"; "" for another) */
const char *delta_presence_difficulty_key(int difficulty);
/* a detail's words for a friend's row: a difficulty's ("heroic": "Heroic")
and a game type's ("team_slayer": "Team Slayer"); "" for a key not known */
const char *delta_presence_difficulty_words(const char *key);
const char *delta_presence_game_type_words(const char *key);

/* whether fields go now: 1 when they differ from the last sent and
DELTA_PRESENCE_GAP has passed since it went (or nothing went yet), or
DELTA_PRESENCE_HEARTBEAT has; then they count as sent. now: a millisecond
clock's (compared by difference) */
int delta_presence_due(struct delta_presence_schedule *schedule, const char *fields, unsigned long now);
/* the schedule started over (the player's choices changed): the next
fields go at once */
void delta_presence_restart(struct delta_presence_schedule *schedule);

/* a friend's line for a title and activity ("Halo 2 · Campaign"; Halo 1's
"Halo · Campaign"): its length */
int delta_presence_line(int title, int activity, char *text, int size);

#endif
