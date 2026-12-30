/*
DELTA_SERVICES.H

Delta's shape: one network for every title the engine plays. Each
online feature is one Delta service, and each title reaches it through a
thin adapter (adapters/): Halo CE through today's calls, Project Ark's Halo 2
and Halo 3 menus through their menu data providers, and the native cores'
online library calls through their stub tables.

Each service has one header here (delta_titles.h, delta_identity.h, ...).
Where the service exists today (titles, identity, sessions and the game
list, content checks, presence, social, game files, the playlists FIND GAME
lists) its calls read the real thing; every other call returns DELTA_SERVICE_NOT_YET,
and delta_service_not_yet() says, in a line a player can read, what is
coming. docs/delta/services.md lists them.

Nothing here talks to the network or draws: the services read what
today's code already keeps (the game list's thread, the friends state)
through a backend (struct delta_services_backend), which adapters/halo_ce.c
fills with today's calls and a test fills with its own. No backend: every
service answers DELTA_SERVICE_OFFLINE. Nothing in Halo CE's play calls any of
this: its own code paths are unchanged.

Every record the services make carries a title (titles.h); a record without
one is Halo CE's, so old clients keep working.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_SERVICES_H
#define DELTA_SERVICES_H

struct social_state;
struct social_match;
struct delta_clans_roster;
struct social_party;

/* the services, in docs/delta/services.md's order; numbers kept */
enum
{
	DELTA_SERVICE_TITLES = 1,
	DELTA_SERVICE_IDENTITY,
	DELTA_SERVICE_SESSIONS,
	DELTA_SERVICE_CONTENT,
	DELTA_SERVICE_PRESENCE,
	DELTA_SERVICE_SOCIAL,
	DELTA_SERVICE_CONFIG_FILES,
	DELTA_SERVICE_PLAYLISTS,
	DELTA_SERVICE_STATS,
	DELTA_SERVICE_RATINGS,
	DELTA_SERVICE_BANS,
	DELTA_SERVICE_INBOX,
	DELTA_SERVICE_FILE_SHARE,
	DELTA_SERVICE_ACHIEVEMENTS,
	NUMBER_OF_DELTA_SERVICES
};

/* what a service call comes to (0 or more: done, a count where it says) */
enum
{
	DELTA_SERVICE_OK = 0,
	/* the service isn't built yet: delta_service_not_yet() says what's coming */
	DELTA_SERVICE_NOT_YET = -1,
	/* no Delta here: internet play off, or no profile on this copy */
	DELTA_SERVICE_OFFLINE = -2,
	/* asked: the answer comes later (ask again) */
	DELTA_SERVICE_WAITING = -3,
	/* the network said no */
	DELTA_SERVICE_REFUSED = -4,
	/* the call's arguments are not something the service takes */
	DELTA_SERVICE_BAD = -5,
};

/* how this copy's sign-in to Delta stands (the backend's logon) */
enum
{
	/* asked, no answer yet */
	DELTA_LOGON_PENDING = 0,
	DELTA_LOGON_SIGNED_IN,
	/* this copy counts for no Delta profile */
	DELTA_LOGON_NO_PROFILE,
	/* the site isn't answering */
	DELTA_LOGON_SITE_DOWN,
	/* the site takes this build's sign-in no more (its old key turned off) */
	DELTA_LOGON_TOO_OLD,
	/* this device was signed out of its profile (revoked) */
	DELTA_LOGON_REVOKED,
	/* the online service chosen for this title (network.service) isn't
	available yet: network_service.h */
	DELTA_LOGON_UNAVAILABLE,
};

/* how far along a service is */
enum
{
	DELTA_SERVICE_PLANNED = 0,
	/* some of it exists today (for some titles) */
	DELTA_SERVICE_PARTIAL,
	DELTA_SERVICE_LIVE,
};

struct delta_service_row
{
	int service;
	/* its key ("identity"), the delta-server module and path name */
	const char *key;
	const char *name;
	int status;
	/* when the rest lands ("0.9.3", "P1", "after New Year") */
	const char *release;
	/* the line a not-yet call shows */
	const char *not_yet;
};

/* a service's row; NULL for a number that is not one */
const struct delta_service_row *delta_service_row(int service);
/* the line a not-yet call of the service shows ("" for none) */
const char *delta_service_not_yet(int service);
/* a result's words, for logs ("not yet", "offline", ...) */
const char *delta_service_result_text(int result);

/* the backend: where the services read today's state. Any member may be
NULL (that part answers DELTA_SERVICE_OFFLINE) */
struct delta_services_backend
{
	/* this copy's title (titles.h's title_current) */
	int (*title)(void);
	/* this copy's public player ID, 32 hexadecimal digits: 1, else 0 */
	int (*player_id)(char *text, int size);
	/* this copy counts for a Delta profile: 1 and its handle, else 0 */
	int (*profile_linked)(char *handle, int size);
	/* the friends state when its serial is not *serial: one of
	DELTA_SERVICE_OK (state filled), _WAITING (not loaded yet; a state it
	had is kept), _OFFLINE (not linked) */
	int (*social_state)(struct social_state *state, int *serial);
	/* where the player is (in a game, a friends screen open): told when
	it changes; a friends screen opening asks for the state soon */
	void (*social_where)(int in_game, int screen_open);
	/* the friends state still wanted (it is polled while asked for), with
	what social_where said left as it is */
	void (*social_keep)(void);
	/* the site's playlists: 1 when it has matchmaking, else 0 */
	int (*match_state)(struct social_match *match, int *serial);
	/* the playlist the game this copy is in names (a dedicated server's),
	"" or NULL for none */
	const char *(*lobby_playlist)(void);
	/* a friend's game joined (POST /v1/social/join, by their handle): the
	ask's serial (above 0), or 0 when one is still out */
	int (*social_join)(const char *handle);
	/* that ask's answer: DELTA_SERVICE_OK (link: its halo://join link,
	taken once), _WAITING, or _REFUSED (line: why, in the site's words) */
	int (*social_join_answer)(int serial, char *link, int size, char *line, int line_size);
	/* the party (social.h's) when its serial is not *serial (delta_party.h) */
	void (*party_get)(struct social_party *party, int *serial);
	/* a party action asked for (social_party_fields' action and value): the
	ask's serial (above 0), or 0 when one is still out */
	int (*party_act)(const char *action, const char *value);
	/* that ask's answer: DELTA_SERVICE_OK, _WAITING, or _REFUSED (line: why) */
	int (*party_answer)(int serial, char *line, int line_size);
	/* the leader's game told to the party */
	void (*party_go)(const char *invite);
	/* an action on a player (delta_social.h's DELTA_SOCIAL_ACT_*; a handle,
	or an invite's ID): the ask's serial (above 0), 0 when one is still out */
	int (*social_act)(int act, const char *handle);
	/* that ask's answer, as social_join_answer's (link: an accepted
	invite's) */
	int (*social_act_answer)(int serial, char *link, int size, char *line, int line_size);
	/* how this copy's sign-in stands: DELTA_LOGON_* */
	int (*logon)(void);
	/* the profile's clan (delta_clans.h's roster, its names as the site
	has them): DELTA_SERVICE_OK, _WAITING (not loaded yet) or _OFFLINE */
	int (*clan_roster)(struct delta_clans_roster *roster);
	/* a change to it asked of the site's /v1/game/clan (action its word:
	"create", "invite", "uninvite", "kick", "rank", "transfer", "leave",
	"accept", "decline"; handle a member's or a new clan's tag, value a
	rank or a new clan's name, clan a recruit's clan): 1 when sent, else 0 */
	int (*clan_act)(const char *action, const char *handle, const char *value, int clan);
	/* that change's answer: DELTA_SERVICE_OK, _WAITING or _REFUSED (line:
	the site's words) */
	int (*clan_act_answer)(char *line, int line_size);
	/* a privacy setting of the profile changed (the site's /v1/game/privacy
	field, "appear_offline"): 1 when asked, else 0 */
	int (*privacy_set)(const char *field, int value);
};

/* the backend the services read from now on (NULL: none) */
void delta_services_use(const struct delta_services_backend *backend);
/* the backend in use (never NULL: an empty one when none is) */
const struct delta_services_backend *delta_services_backend(void);

/* text copied into a field of size bytes, cut at a whole UTF-8 character */
void delta_services_copy(char *destination, int size, const char *text);

#endif
