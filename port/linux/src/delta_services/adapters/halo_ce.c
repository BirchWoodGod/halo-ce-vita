/*
HALO_CE.C

The Halo CE adapter: today's calls as the services' backend (the game
list's thread in browser.c, the friends state, the site's playlists, the
copy's title), and what Halo CE's own records say to the services. Halo CE
keeps its own code paths: nothing in its play calls the services, so it
plays exactly as before; this is where its menus will ask them.

- identity: the copy's player key's public ID and its profile's handle;
- sessions: the game list's announce and list (no title: Halo CE's);
- content: Halo CE's joins check their maps themselves (ce_join.c);
- presence: the game's invite, as browser.c sends it today;
- social: the friends state the Guide reads;
- playlists: the site's FIND GAME playlists.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../delta_services.h"
#include "../delta_presence.h"
#include "delta_adapters.h"
#include "../../browser.h"
#include "../../social.h"
#include "titles.h"

#include <stdio.h>
#include <string.h>

static int live_social_state(struct social_state *state, int *serial)
{
	switch (browser_social_get(state, serial))
	{
	case BROWSER_SOCIAL_LOADED:
		return DELTA_SERVICE_OK;
	case BROWSER_SOCIAL_UNLINKED:
		return DELTA_SERVICE_OFFLINE;
	}
	return DELTA_SERVICE_WAITING;
}

static void live_social_where(int in_game, int screen_open)
{
	browser_social_where(in_game, screen_open);
}

/* (a friend's game joined: the Guide's JOIN's ask, its answer read by the
ask's serial) */
static int live_social_join(const char *handle)
{
	struct browser_social_result result;

	if (!browser_social_act(BROWSER_SOCIAL_JOIN, handle))
		return 0;
	browser_social_result(&result);
	return result.serial > 0 ? result.serial : 0;
}

static int live_social_join_answer(int serial, char *link, int size, char *line, int line_size)
{
	struct browser_social_result result;

	browser_social_result(&result);
	if (result.serial != serial || result.action != BROWSER_SOCIAL_JOIN)
		return DELTA_SERVICE_REFUSED;
	if (result.state == BROWSER_SOCIAL_BUSY)
		return DELTA_SERVICE_WAITING;
	if (result.state == BROWSER_SOCIAL_DONE && browser_social_take_join(link, size))
		return DELTA_SERVICE_OK;
	if (line && line_size > 0)
		snprintf(line, (size_t)line_size, "%s", result.message);
	return DELTA_SERVICE_REFUSED;
}

static int live_match_state(struct social_match *match, int *serial)
{
	return browser_match_get(match, serial);
}

void delta_adapter_live_backend(struct delta_services_backend *backend)
{
	memset(backend, 0, sizeof(*backend));
	backend->title = title_current;
	backend->player_id = browser_player_id;
	backend->profile_linked = browser_profile_linked;
	backend->social_state = live_social_state;
	backend->social_where = live_social_where;
	backend->social_keep = browser_social_keep;
	backend->match_state = live_match_state;
	backend->social_join = live_social_join;
	backend->social_join_answer = live_social_join_answer;
}

int delta_adapter_halo_ce_activity(int in_menus, int campaign, int networked, int local_players)
{
	if (in_menus)
		return DELTA_ACTIVITY_MENUS;
	if (campaign)
		return DELTA_ACTIVITY_CAMPAIGN;
	if (!networked && local_players > 1)
		return DELTA_ACTIVITY_SPLITSCREEN;
	return DELTA_ACTIVITY_MULTIPLAYER;
}
