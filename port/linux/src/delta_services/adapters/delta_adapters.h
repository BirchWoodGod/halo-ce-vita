/*
DELTA_ADAPTERS.H

The titles' adapters to the Delta services (delta_services.h): thin, one
per title and way in.

- halo_ce.c: Halo CE, through today's calls (and the backend the others
  share: one Delta for every title on this engine);
- game_files_io.c: the game files service's fetching and cache, through
  today's calls, for every title;
- ark_halo2.c, ark_halo3.c: Project Ark's Halo 2 and Halo 3 menus, which
  call the services directly: their data providers (the player's name,
  friends, the playlist, ranks), Delta's data or a placeholder;
- halo2_core_stubs.c, halo3_core_stubs.c: plans, not wired. Native cores
  (none exists yet) whose online library calls (Halo 2's XOnline and XNet
  calls, Halo 3's XSession, XUser and Guide calls) would each map to one
  service. Nothing in the game calls them; the services' tests read them.
  Only the call names and the answer each gets are here: no library code.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_ADAPTERS_H
#define DELTA_ADAPTERS_H

struct delta_services_backend;
struct delta_social_friend;

/* ---------- Halo CE (halo_ce.c) */

/* a backend of today's calls */
void delta_adapter_live_backend(struct delta_services_backend *backend);
/* Halo CE's activity (delta_presence.h) by where the player is */
int delta_adapter_halo_ce_activity(int in_menus, int campaign, int networked, int local_players);

/* ---------- game files (game_files_io.c) */

/* the game files service polled with today's calls (the game list's
thread, each round: delta_config_files_poll says when it asks) */
void delta_adapter_game_files_poll(void);

/* ---------- Project Ark's menus (ark_halo2.c, ark_halo3.c) */

enum
{
	ARK_MENU_NAME_SIZE = 32,
	ARK_MENU_LINE_SIZE = 128,
	ARK_MENU_FRIENDS_MOST = 16,
};

/* the player a title's menus name */
struct ark_menu_player
{
	char name[ARK_MENU_NAME_SIZE];
	/* the name is the Delta Tag (signed in), else the profile's */
	int delta;
	unsigned long long id;
};

/* a summary line of what Delta has for a title's Xbox Live menu */
struct ark_menu_live
{
	struct ark_menu_player player;
	/* "3 of 12 friends online", "No friends yet", "Not signed in to Delta" */
	char friends[ARK_MENU_LINE_SIZE];
	/* "Team Slayer", "Custom games" */
	char playlist[ARK_MENU_LINE_SIZE];
	/* the rank, or the not-yet line */
	char rank[ARK_MENU_LINE_SIZE];
};

/* the services started for Project Ark (today's calls, with the lobby's
playlist the dedicated server tells): once a run */
void ark_halo2_services_start(void);
/* the player of a profile (the game's profile index: its name the
fallback) */
void ark_halo2_menu_player(long profile_index, struct ark_menu_player *player);
/* the friends Halo 2's menus list, up to most: the count, or
DELTA_SERVICE_OFFLINE / _WAITING, with one placeholder row in rows[0]
saying why ("Sign in to Delta to see your friends.") */
int ark_halo2_menu_friends(struct delta_social_friend *rows, int most);
/* the playlist line ("Team Slayer", "Custom games") */
int ark_halo2_menu_playlist(char *text, int size);
/* the rank line: DELTA_SERVICE_NOT_YET and its line until ranks land */
int ark_halo2_menu_rank(char *text, int size);
/* everything the Xbox Live menu shows, and its one line ("Signed in as
Alpaca · 3 of 12 friends online · Team Slayer") */
void ark_halo2_menu_live(long profile_index, struct ark_menu_live *live);
int ark_halo2_menu_live_line(const struct ark_menu_live *live, char *text, int size);
/* A on a friend's row (by their handle): DELTA_SERVICE_WAITING (asked:
the answer by ark_halo2_menu_join_answer), else not joinable and line the
plain line the menu shows ("Playing Halo 3", "They're
offline.") - delta_social_join */
int ark_halo2_menu_join(const char *handle, char *line, int size);
/* its answer: DELTA_SERVICE_OK and the link the mode's invite join takes,
_WAITING, or _REFUSED and the site's line */
int ark_halo2_menu_join_answer(char *link, int size, char *line, int line_size);

/* the logon status Halo 2's sign-in screens read (its own codes), by how
this copy's sign-in to Delta stands */
enum
{
	ARK_LOGON_NO_ACCOUNT = 0,
	ARK_LOGON_CONNECTION_ESTABLISHED = 1,
	ARK_LOGON_UPDATE_REQUIRED = 3,
	ARK_LOGON_CANNOT_ACCESS_SERVICE = 4,
	ARK_LOGON_INVALID_USER = 6,
	ARK_LOGON_PENDING = 10,
};
int ark_halo2_logon_status(void);

/* Halo 3's, the same providers (ark_halo3.c); the game-side hooks that
show them are Halo 3's front end's */
void ark_halo3_menu_player(long profile_index, struct ark_menu_player *player);
int ark_halo3_menu_friends(struct delta_social_friend *rows, int most);
int ark_halo3_menu_playlist(char *text, int size);
int ark_halo3_menu_rank(char *text, int size);
void ark_halo3_menu_live(long profile_index, struct ark_menu_live *live);
int ark_halo3_menu_join(const char *handle, char *line, int size);

/* ---------- native cores' stub tables (halo2_core_stubs.c, halo3_core_stubs.c):
a plan, not wired. No game code calls these; the tests check them */

/* how a stub answers (each call's own success or "none") */
enum
{
	/* done with the service's data (users, friends, sessions) */
	DELTA_STUB_SERVICE = 0,
	/* done, nothing to do (startup, cleanup, a task's close) */
	DELTA_STUB_SUCCEED,
	/* answers none (no messages, no new content): the caller shows nothing */
	DELTA_STUB_EMPTY,
	/* fails as it does offline today (the caller's own message) */
	DELTA_STUB_FAIL,
};

struct delta_stub_row
{
	/* the library call's name */
	const char *name;
	/* its service (delta_services.h) */
	int service;
	int answer;
	/* what the service gives it */
	const char *note;
};

/* a core's table: the count, rows in *rows */
int delta_stubs_halo2(const struct delta_stub_row **rows);
int delta_stubs_halo3(const struct delta_stub_row **rows);
/* a call's row in a table (by name), NULL for one not in it */
const struct delta_stub_row *delta_stub_find(const struct delta_stub_row *rows, int count, const char *name);

#endif
