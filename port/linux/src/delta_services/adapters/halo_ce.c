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
- social: the friends state the Guide reads, and its party;
- playlists: the site's FIND GAME playlists.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../delta_services.h"
#include "../delta_presence.h"
#include "../delta_social.h"
#include "delta_adapters.h"
#include "../delta_clans.h"
#include "../../browser.h"
#include "../../delta_profile.h"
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

/* (the party's actions: the Guide's PARTY's asks, their answers by serial) */
static int live_party_act(const char *action, const char *value)
{
	struct browser_social_result result;

	if (!browser_party_act(action, value, ""))
		return 0;
	browser_party_result(&result);
	return result.serial > 0 ? result.serial : 0;
}

static int live_party_answer(int serial, char *line, int line_size)
{
	struct browser_social_result result;

	browser_party_result(&result);
	if (result.serial != serial)
		return DELTA_SERVICE_REFUSED;
	if (result.state == BROWSER_SOCIAL_BUSY)
		return DELTA_SERVICE_WAITING;
	if (result.state == BROWSER_SOCIAL_DONE)
		return DELTA_SERVICE_OK;
	if (line && line_size > 0)
		snprintf(line, (size_t)line_size, "%s", result.message);
	return DELTA_SERVICE_REFUSED;
}

/* (an action on a player: its BROWSER_SOCIAL_* by DELTA_SOCIAL_ACT_*) */
static const int live_acts[NUMBER_OF_DELTA_SOCIAL_ACTS] =
{
	BROWSER_SOCIAL_REQUEST, BROWSER_SOCIAL_ACCEPT, BROWSER_SOCIAL_DECLINE, BROWSER_SOCIAL_REMOVE, BROWSER_SOCIAL_BLOCK,
	BROWSER_SOCIAL_UNBLOCK, BROWSER_SOCIAL_CANCEL, BROWSER_SOCIAL_INVITE, BROWSER_SOCIAL_INVITE_ACCEPT,
	BROWSER_SOCIAL_INVITE_DECLINE, BROWSER_SOCIAL_MESSAGE_READ, BROWSER_SOCIAL_MESSAGE_ACCEPT, BROWSER_SOCIAL_MESSAGE_DECLINE,
};

static int live_social_act(int act, const char *handle)
{
	struct browser_social_result result;

	if (act < 0 || act >= NUMBER_OF_DELTA_SOCIAL_ACTS || !browser_social_act(live_acts[act], handle))
		return 0;
	browser_social_result(&result);
	return result.serial > 0 ? result.serial : 0;
}

static int live_social_act_answer(int serial, char *link, int size, char *line, int line_size)
{
	struct browser_social_result result;

	browser_social_result(&result);
	if (result.serial != serial)
		return DELTA_SERVICE_REFUSED;
	if (result.state == BROWSER_SOCIAL_BUSY)
		return DELTA_SERVICE_WAITING;
	if (result.state == BROWSER_SOCIAL_DONE)
	{
		/* (an accepted invite's link, once) */
		if (result.action == BROWSER_SOCIAL_INVITE_ACCEPT && !browser_social_take_join(link, size))
			return DELTA_SERVICE_REFUSED;
		/* (an accepted message: a game invite's link, none for the others) */
		if (result.action == BROWSER_SOCIAL_MESSAGE_ACCEPT && !browser_social_take_join(link, size) && link && size > 0)
			link[0] = 0;
		return DELTA_SERVICE_OK;
	}
	if (line && line_size > 0)
		snprintf(line, (size_t)line_size, "%s", result.message);
	return DELTA_SERVICE_REFUSED;
}

static int live_logon(void)
{
	static const int logons[] =
	{
		DELTA_LOGON_PENDING, DELTA_LOGON_SIGNED_IN, DELTA_LOGON_NO_PROFILE, DELTA_LOGON_SITE_DOWN, DELTA_LOGON_TOO_OLD,
		DELTA_LOGON_REVOKED,
	};
	int logon = browser_delta_logon();

	return logon >= 0 && logon < (int)(sizeof(logons) / sizeof(logons[0])) ? logons[logon] : DELTA_LOGON_PENDING;
}

/* (the clan: the profile's, as the friends poll last read it) */
static int live_clan_roster(struct delta_clans_roster *roster)
{
	static struct delta_profile profile;
	struct browser_profile_status status;
	int index;

	/* (asked for when it's old or missing; the friends poll keeps it fresh) */
	browser_profile_load(0);
	browser_profile_get(&status, &profile);
	if (status.state == BROWSER_PROFILE_NO_KEY || status.state == BROWSER_PROFILE_NO_LIST)
		return DELTA_SERVICE_OFFLINE;
	if (!status.has_profile)
		return DELTA_SERVICE_WAITING;
	if (!profile.linked)
		return DELTA_SERVICE_OFFLINE;
	roster->in_clan = profile.has_clan && profile.clan.id > 0;
	if (roster->in_clan)
	{
		roster->id = profile.clan.id;
		delta_services_copy(roster->name, (int)sizeof(roster->name), profile.clan.name);
		delta_services_copy(roster->tag, (int)sizeof(roster->tag), profile.clan.tag);
		delta_services_copy(roster->motto, (int)sizeof(roster->motto), profile.clan.motto);
		roster->rank = delta_clans_rank(profile.clan.rank);
		roster->count = profile.clan.count;
		roster->hidden = profile.clan.hidden;
		roster->more = profile.clan.more;
		for (index = 0; index < profile.clan.member_count && index < DELTA_CLANS_MEMBERS; index++)
		{
			const struct delta_profile_clan_member *member = &profile.clan.members[index];
			struct delta_clans_member *out = &roster->members[roster->member_count++];

			delta_services_copy(out->handle, (int)sizeof(out->handle), member->handle);
			delta_services_copy(out->display, (int)sizeof(out->display), member->display);
			out->rank = delta_clans_rank(member->rank);
			out->you = member->you;
			out->online = member->online;
			out->playing = member->playing;
		}
		for (index = 0; index < profile.clan_invited_count && index < DELTA_CLANS_MEMBERS; index++)
		{
			delta_services_copy(roster->recruited[roster->recruited_count++], DELTA_CLANS_HANDLE_SIZE,
				profile.clan_invited[index]);
		}
	}
	for (index = 0; index < profile.invite_count && index < DELTA_CLANS_INVITES; index++)
	{
		struct delta_clans_invite *out = &roster->invites[roster->invite_count++];

		out->id = profile.invites[index].id;
		delta_services_copy(out->name, (int)sizeof(out->name), profile.invites[index].name);
		delta_services_copy(out->tag, (int)sizeof(out->tag), profile.invites[index].tag);
		out->count = profile.invites[index].count;
	}
	return DELTA_SERVICE_OK;
}

static int live_clan_act(const char *action, const char *handle, const char *value, int clan)
{
	if (!strcmp(action, "accept") || !strcmp(action, "decline") || !strcmp(action, "leave"))
	{
		browser_profile_clan(action, clan);
		return 1;
	}
#ifndef HALO_CONSOLE_NO_GUIDE
	if (!strcmp(action, "create"))
		return browser_profile_clan_create(value, handle);
	if (!strcmp(action, "rank"))
		return browser_profile_clan_rank(handle, value);
	return browser_profile_clan_member(action, handle);
#else
	(void)handle;
	(void)value;
	return 0;
#endif
}

static int live_clan_act_answer(char *line, int line_size)
{
	struct browser_profile_status status;

	browser_profile_get(&status, NULL);
	if (status.action == BROWSER_PROFILE_ACTION_WORKING)
		return DELTA_SERVICE_WAITING;
	if (status.action == BROWSER_PROFILE_ACTION_DONE)
		return DELTA_SERVICE_OK;
	if (line && line_size > 0)
		snprintf(line, (size_t)line_size, "%s", status.message);
	return DELTA_SERVICE_REFUSED;
}

static int live_match_state(struct social_match *match, int *serial)
{
	return browser_match_get(match, serial);
}

static int live_privacy_set(const char *field, int value)
{
	browser_profile_privacy(field, value);
	return 1;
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
	backend->party_get = browser_party_get;
	backend->party_act = live_party_act;
	backend->party_answer = live_party_answer;
	backend->party_go = browser_party_go;
	backend->social_act = live_social_act;
	backend->social_act_answer = live_social_act_answer;
	backend->logon = live_logon;
	backend->clan_roster = live_clan_roster;
	backend->clan_act = live_clan_act;
	backend->clan_act_answer = live_clan_act_answer;
	backend->privacy_set = live_privacy_set;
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
