/*
DELTA_SESSIONS.C

Service 3, sessions and the game list (delta_sessions.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_sessions.h"
#include "delta_titles.h"
#include "../social.h"

#include <stdio.h>
#include <string.h>

int delta_session_join_link(const char *invite, char *link, int size)
{
	int length;

	if (!link || size <= 0)
		return -1;
	link[0] = 0;
	if (!social_presence_invite_valid(invite))
		return -1;
	length = snprintf(link, (size_t)size, "halo://join/%s", invite);
	if (length < 0 || length >= size)
	{
		link[0] = 0;
		return -1;
	}
	return length;
}

int delta_session_list_query(int title, char *query, int size)
{
	const char *key = delta_title_field(titles_known(title));
	int length;

	if (!query || size <= 0)
		return -1;
	query[0] = 0;
	if (!key)
		return 0;
	length = snprintf(query, (size_t)size, "title=%s", key);
	if (length < 0 || length >= size)
	{
		query[0] = 0;
		return -1;
	}
	return length;
}

int delta_session_listed_for(int game_title, int own_title)
{
	return titles_known(game_title) == titles_known(own_title);
}

void delta_session_slots(struct delta_session *session, int private_slots)
{
	int open;

	if (!session)
		return;
	open = session->maximum_players - session->players;
	if (open < 0)
		open = 0;
	if (private_slots < 0)
		private_slots = 0;
	session->private_open = private_slots < open ? private_slots : open;
	session->public_open = session->privacy == DELTA_SESSION_PUBLIC ? open - session->private_open : 0;
	if (session->privacy != DELTA_SESSION_PUBLIC)
		session->private_open = open;
}

int delta_session_create_matchmade(int title, const char *playlist, struct delta_session *session)
{
	(void)title;
	(void)playlist;
	if (session)
		memset(session, 0, sizeof(*session));
	return DELTA_SERVICE_NOT_YET;
}
