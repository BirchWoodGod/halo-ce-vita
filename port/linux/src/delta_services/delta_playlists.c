/*
DELTA_PLAYLISTS.C

Service 8, playlists (delta_playlists.h): the site's FIND GAME playlists
and a dedicated server's own, read through the backend. Service 10's
first part (delta_ratings.h) reads the same playlists: this copy's own
Halo 2 level in each, as the ratings service says it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_playlists.h"
#include "delta_titles.h"
#include "delta_ratings.h"
#include "../social.h"

#include <stdio.h>
#include <string.h>

int delta_playlists_list(int title, struct delta_playlist *rows, int most)
{
	static struct social_match match;
	static int serial = -1;
	const struct delta_services_backend *backend = delta_services_backend();
	int index, count = 0;

	/* (the site lists this copy's own title's playlists alone - each title
	its own list -: another title's are not heard here) */
	if (titles_known(title) != delta_title_current())
		return DELTA_SERVICE_NOT_YET;
	if (!backend->match_state || !backend->match_state(&match, &serial))
		return DELTA_SERVICE_OFFLINE;
	for (index = 0; rows && index < match.playlist_count && count < most; index++)
	{
		const struct social_match_playlist *from = &match.playlists[index];
		struct delta_playlist *out = &rows[count++];

		memset(out, 0, sizeof(*out));
		out->title = titles_known(title);
		delta_services_copy(out->id, (int)sizeof(out->id), from->id);
		delta_services_copy(out->name, (int)sizeof(out->name), from->name);
		out->teams = from->teams;
		out->type = from->teams ? DELTA_PLAYLIST_TEAMS : DELTA_PLAYLIST_ANY_PARTY;
		out->minimum_players = from->minimum;
		out->maximum_players = from->maximum;
		out->largest_party = from->largest_party;
		out->searching = from->searching;
		out->playing = from->playing;
		out->level = from->level;
		out->required_level = from->required_level;
		out->always_listed = from->always_listed;
	}
	return count;
}

int delta_playlists_lobby(char *name, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	const char *playlist = backend->lobby_playlist ? backend->lobby_playlist() : NULL;

	if (!name || size <= 0)
		return 0;
	delta_services_copy(name, size, playlist);
	return (int)strlen(name);
}

int delta_playlists_line(int title, char *text, int size)
{
	struct delta_playlist rows[DELTA_PLAYLISTS_MOST];
	int count;

	if (!text || size <= 0)
		return 0;
	if (delta_playlists_lobby(text, size) > 0)
		return (int)strlen(text);
	count = delta_playlists_list(title, rows, DELTA_PLAYLISTS_MOST);
	if (count == 1)
		delta_services_copy(text, size, rows[0].name);
	else if (count > 1)
		snprintf(text, (size_t)size, "%d playlists", count);
	else
		delta_services_copy(text, size, "Custom games");
	return (int)strlen(text);
}

int delta_playlists_search(int title, const char *playlist, int players)
{
	(void)title;
	(void)playlist;
	(void)players;
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- ratings (delta_ratings.h): the levels browser.c read from
the ratings service, on the playlists */

/* the site's playlists for this copy's title (NULL: none heard, or another
title's asked for) */
static const struct social_match *ratings_playlists(int title)
{
	static struct social_match match;
	static int serial = -1;
	const struct delta_services_backend *backend = delta_services_backend();

	if (titles_known(title) != delta_title_current())
		return NULL;
	if (!backend->match_state || !backend->match_state(&match, &serial))
		return NULL;
	return &match;
}

int delta_ratings_get(int title, const char *playlist, unsigned long long player, struct delta_rating *rating)
{
	const struct social_match *match;
	int index;

	if (rating)
	{
		memset(rating, 0, sizeof(*rating));
		rating->title = titles_known(title);
	}
	if (!rating || !playlist || player)
		return DELTA_SERVICE_NOT_YET;
	if (titles_known(title) != delta_title_current())
		return DELTA_SERVICE_NOT_YET;
	match = ratings_playlists(title);
	if (!match)
		return DELTA_SERVICE_OFFLINE;
	for (index = 0; index < match->playlist_count && index < SOCIAL_MATCH_PLAYLISTS; index++)
	{
		if (!strcmp(match->playlists[index].id, playlist) && match->playlists[index].level > 0)
		{
			rating->level = match->playlists[index].level;
			return DELTA_SERVICE_OK;
		}
	}
	return DELTA_SERVICE_NOT_YET;
}

int delta_ratings_best(int title, char *playlist, int size)
{
	const struct social_match *match = ratings_playlists(title);
	int index, best = 0;

	if (playlist && size > 0)
		playlist[0] = 0;
	if (!match)
		return 0;
	for (index = 0; index < match->playlist_count && index < SOCIAL_MATCH_PLAYLISTS; index++)
	{
		if (match->playlists[index].level > best)
		{
			best = match->playlists[index].level;
			delta_services_copy(playlist, size, match->playlists[index].name);
		}
	}
	return best;
}
