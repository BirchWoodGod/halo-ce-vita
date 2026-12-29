/*
ARK_HALO2.C

(Halo 2 mode) The Project Ark (Halo 2) adapter: what Halo 2's menus show
of Delta, from the services directly (Ark runs Halo 2's content on this
engine and its netcode; nothing here is Xbox Live's).

- the player: the profile's Delta Tag when this copy is signed in to
  Delta (identity), else the Halo 2 name the profile keeps (title_profile.c);
- friends: the profile's one friends list (social), a placeholder row
  saying why when there are none to show, each friend's title named when
  it is another; A on one joins their game through the invite join, or
  says why not;
- the playlist: the one the dedicated server tells its lobby (kind 56,
  h2_lobby_info.c), else what the title's playlists are (playlists);
- ranks: this copy's best Halo 2 level (ratings), as the site's playlists
  say it, else the line that says ranks are coming.

The providers for Halo 3 are the same with its title (ark_halo3.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"

#include "../delta_services.h"
#include "../delta_identity.h"
#include "../delta_playlists.h"
#include "../delta_ratings.h"
#include "../delta_social.h"
#include "../delta_titles.h"
#include "delta_adapters.h"
#include "ark_menu.h"
#include "../../../game/halo2/title_profile.h"
#include "../../port_config.h"
#include "network_service.h"

#include <stdio.h>
#include <string.h>

char const *h2_lobby_info_playlist_title(void);

static char const *ark_lobby_playlist(void)
{
	return h2_lobby_info_playlist_title();
}

/* (a provider that serves nothing yet: its title, and a sign-in that says
so; every other service answers DELTA_SERVICE_OFFLINE) */
static int unavailable_logon(void)
{
	return DELTA_LOGON_UNAVAILABLE;
}

void ark_halo2_services_start(void)
{
	static struct delta_services_backend backend;
	static boolean started;

	if (started)
		return;
	started = TRUE;
	/* (the chosen online service, network_service.h: Delta's backend is
	today's calls; OGH.Live has no adapter yet) */
	if (network_provider_for(config_string("network.service"), title_current()) != NETWORK_PROVIDER_DELTA)
	{
		memset(&backend, 0, sizeof(backend));
		backend.title = title_current;
		backend.logon = unavailable_logon;
		delta_services_use(&backend);
		return;
	}
	delta_adapter_live_backend(&backend);
	backend.lobby_playlist = ark_lobby_playlist;
	delta_services_use(&backend);
}

/* ---------- the providers, for either of Project Ark's titles */

void ark_menu_player_for(int title, long profile_index, struct ark_menu_player *player)
{
	struct delta_identity_user user;
	char local[ARK_MENU_NAME_SIZE];

	ark_halo2_services_start();
	memset(player, 0, sizeof(*player));
	if (!title_profile_name_get(profile_index, title, local, sizeof(local)))
		snprintf(local, sizeof(local), "%s", "Player");
	delta_identity_user(title, 0, local, &user);
	snprintf(player->name, sizeof(player->name), "%s", user.name[0] ? user.name : local);
	player->delta = user.delta;
	player->id = user.id;
}

int ark_menu_friends_for(int title, struct delta_social_friend *rows, int most)
{
	int count;

	ark_halo2_services_start();
	if (!rows || most <= 0)
		return DELTA_SERVICE_BAD;
	/* (everyone on the list - invites, requests, friends - with the game's
	own flags: delta_social_people) */
	count = delta_social_people(title, rows, most);
	if (count > 0)
		return count;
	memset(&rows[0], 0, sizeof(rows[0]));
	snprintf(rows[0].name, sizeof(rows[0].name), "%s", count == 0 ? "NO FRIENDS YET" :
		count == DELTA_SERVICE_WAITING ? "LOADING" : "NOT SIGNED IN");
	snprintf(rows[0].status, sizeof(rows[0].status), "%s",
		count == 0 ? "Add a friend by their Delta handle, then play together here." :
		count == DELTA_SERVICE_WAITING ? "Your Delta friends list is on its way." :
		"Sign in to Delta from the Guide to see your friends here.");
	return count;
}

int ark_menu_playlist_for(int title, char *text, int size)
{
	ark_halo2_services_start();
	return delta_playlists_line(title, text, size);
}

int ark_menu_rank_for(int title, char *text, int size)
{
	char playlist[DELTA_PLAYLIST_NAME_SIZE];
	int level;

	ark_halo2_services_start();
	/* (this copy's best level, as the site's playlists say it) */
	level = delta_ratings_best(title, playlist, (int)sizeof(playlist));
	if (level > 0)
	{
		snprintf(text, (size_t)size, "Level %d in %s", level, playlist);
		return DELTA_SERVICE_OK;
	}
	snprintf(text, (size_t)size, "%s", delta_service_not_yet(DELTA_SERVICE_RATINGS));
	return DELTA_SERVICE_NOT_YET;
}

void ark_menu_live_for(int title, long profile_index, struct ark_menu_live *live)
{
	struct delta_social_summary summary;

	memset(live, 0, sizeof(*live));
	ark_menu_player_for(title, profile_index, &live->player);
	delta_social_summarize(&summary);
	delta_social_summary_line(&summary, live->friends, (int)sizeof(live->friends));
	ark_menu_playlist_for(title, live->playlist, (int)sizeof(live->playlist));
	ark_menu_rank_for(title, live->rank, (int)sizeof(live->rank));
}

int ark_menu_join_for(int title, const char *handle, char *line, int size)
{
	ark_halo2_services_start();
	return delta_social_join(title, handle, line, size);
}

/* ---------- Halo 2's */

void ark_halo2_menu_player(long profile_index, struct ark_menu_player *player)
{
	ark_menu_player_for(TITLE_HALO2, profile_index, player);
}

int ark_halo2_menu_friends(struct delta_social_friend *rows, int most)
{
	return ark_menu_friends_for(TITLE_HALO2, rows, most);
}

int ark_halo2_menu_playlist(char *text, int size)
{
	return ark_menu_playlist_for(TITLE_HALO2, text, size);
}

int ark_halo2_menu_rank(char *text, int size)
{
	return ark_menu_rank_for(TITLE_HALO2, text, size);
}

void ark_halo2_menu_live(long profile_index, struct ark_menu_live *live)
{
	ark_menu_live_for(TITLE_HALO2, profile_index, live);
}

int ark_halo2_menu_join(const char *handle, char *line, int size)
{
	return ark_menu_join_for(TITLE_HALO2, handle, line, size);
}

int ark_halo2_menu_join_answer(char *link, int size, char *line, int line_size)
{
	return delta_social_join_answer(link, size, line, line_size);
}

int ark_halo2_logon_status(void)
{
	const struct delta_services_backend *backend;

	ark_halo2_services_start();
	backend = delta_services_backend();
	switch (backend->logon ? backend->logon() : DELTA_LOGON_NO_PROFILE)
	{
	case DELTA_LOGON_SIGNED_IN:
		return ARK_LOGON_CONNECTION_ESTABLISHED;
	case DELTA_LOGON_NO_PROFILE:
		return ARK_LOGON_NO_ACCOUNT;
	case DELTA_LOGON_SITE_DOWN:
		return ARK_LOGON_CANNOT_ACCESS_SERVICE;
	case DELTA_LOGON_TOO_OLD:
		return ARK_LOGON_UPDATE_REQUIRED;
	case DELTA_LOGON_REVOKED:
		return ARK_LOGON_INVALID_USER;
	case DELTA_LOGON_UNAVAILABLE:
		return ARK_LOGON_CANNOT_ACCESS_SERVICE;
	}
	return ARK_LOGON_PENDING;
}

int ark_halo2_menu_live_line(const struct ark_menu_live *live, char *text, int size)
{
	int length;

	if (!text || size <= 0)
		return 0;
	length = snprintf(text, (size_t)size, "%s %s - %s - %s",
		live->player.delta ? "Signed in to Delta as" : "Playing as", live->player.name, live->friends,
		live->playlist);
	if (length < 0)
		length = 0;
	return length < size ? length : size - 1;
}
