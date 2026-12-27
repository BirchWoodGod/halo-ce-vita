/*
NETWORK_SERVICE.H

Which online service a copy's services come from: Delta, ours and the
default, or OGH.Live, a replacement for Xbox Live that covers some titles
(network.service: "delta" or "ogh_live"). Only the online services: sign-in,
presence, friends and invites, the game list, matchmaking, stats, title
storage and messages. The game's own traffic between players is the
title's protocol, whatever the service.

Each provider says which titles it covers and which services it serves.
A title it doesn't cover uses Delta: Halo 1 always does, so its play with
our older releases and with Legacy is never this header's. A service the
chosen provider doesn't serve is not available: nothing is asked of any
site for it, and the menus show its empty or off state. OGH.Live serves
none yet: its slot is here, and its adapter fills it.

Delta's services are all the site at network.browser_url
(network_service_site_for: the site a service asks, "" for none). With
Delta chosen, every site is the one it always was.

Header only, no game dependency: tools/test_network_service.py compiles it
alone.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef NETWORK_SERVICE_H
#define NETWORK_SERVICE_H

#include "titles.h"

/* the services a provider may serve */
enum
{
	/* not a provider's: Chupathingy's own (updates, crash reports and logs,
	clips, the chat filter's names, Delta's signed tables), always Delta's */
	NETWORK_SERVICE_NONE = 0,
	/* sign-in, the profile and its devices */
	NETWORK_SERVICE_IDENTITY,
	NETWORK_SERVICE_PRESENCE,
	/* friends, invites, the party and clans */
	NETWORK_SERVICE_SOCIAL,
	/* the game list: listing a hosted game, and the list */
	NETWORK_SERVICE_LIST,
	NETWORK_SERVICE_MATCHMAKING,
	/* finished games' reports and their events */
	NETWORK_SERVICE_STATS,
	/* title storage: the message of the day, tips, playlists' map sets */
	NETWORK_SERVICE_STORAGE,
	NETWORK_SERVICE_MESSAGES,
	NUMBER_OF_NETWORK_SERVICES
};

/* the providers (network.service's words, in this order) */
enum
{
	NETWORK_PROVIDER_DELTA = 0,
	NETWORK_PROVIDER_OGH_LIVE,
	NUMBER_OF_NETWORK_PROVIDERS
};

#define NETWORK_SERVICE_BIT(service) (1u << (service))
#define NETWORK_SERVICE_TITLE_BIT(title) (1u << (title))
#define NETWORK_SERVICE_EVERY_SERVICE (NETWORK_SERVICE_BIT(NUMBER_OF_NETWORK_SERVICES) - 2u)
#define NETWORK_SERVICE_EVERY_TITLE (NETWORK_SERVICE_TITLE_BIT(NUMBER_OF_TITLES) - 2u)

struct network_provider_row
{
	/* network.service's word */
	const char *key;
	/* its name, as players read it */
	const char *name;
	/* the titles it covers (NETWORK_SERVICE_TITLE_BIT) */
	unsigned int titles;
	/* the services it serves today (NETWORK_SERVICE_BIT) */
	unsigned int services;
};

/* a provider's row (an unknown one is Delta's) */
static inline const struct network_provider_row *network_provider_row(int provider)
{
	static const struct network_provider_row rows[NUMBER_OF_NETWORK_PROVIDERS] =
	{
		{ "delta", "Delta", NETWORK_SERVICE_EVERY_TITLE, NETWORK_SERVICE_EVERY_SERVICE },
		/* (Halo 2 and later; nothing served until its adapter lands) */
		{ "ogh_live", "OGH.Live",
			NETWORK_SERVICE_TITLE_BIT(TITLE_HALO2) | NETWORK_SERVICE_TITLE_BIT(TITLE_HALO3) |
				NETWORK_SERVICE_TITLE_BIT(TITLE_HALO3ODST),
			0u },
	};

	return &rows[provider > NETWORK_PROVIDER_DELTA && provider < NUMBER_OF_NETWORK_PROVIDERS ? provider :
		NETWORK_PROVIDER_DELTA];
}

/* network.service's word as a provider: anything else is Delta */
static inline int network_provider_from_key(const char *key)
{
	int provider, index;

	if (!key)
		return NETWORK_PROVIDER_DELTA;
	for (provider = NETWORK_PROVIDER_DELTA; provider < NUMBER_OF_NETWORK_PROVIDERS; provider++)
	{
		const char *own = network_provider_row(provider)->key;

		for (index = 0; own[index] && key[index] == own[index]; index++)
			;
		if (!own[index] && !key[index])
			return provider;
	}
	return NETWORK_PROVIDER_DELTA;
}

/* the provider a title's services come from, with network.service's word:
the chosen one where it covers the title, Delta otherwise (Halo 1 always) */
static inline int network_provider_for(const char *key, int title)
{
	int provider = network_provider_from_key(key);

	title = titles_known(title);
	if (title == TITLE_HALO1 || !(network_provider_row(provider)->titles & NETWORK_SERVICE_TITLE_BIT(title)))
		return NETWORK_PROVIDER_DELTA;
	return provider;
}

/* whether a provider serves a service (Chupathingy's own: always) */
static inline int network_provider_serves(int provider, int service)
{
	if (service <= NETWORK_SERVICE_NONE || service >= NUMBER_OF_NETWORK_SERVICES)
		return 1;
	return (network_provider_row(provider)->services & NETWORK_SERVICE_BIT(service)) != 0;
}

/* whether a provider serves anything yet */
static inline int network_provider_available(int provider)
{
	return network_provider_row(provider)->services != 0;
}

/* the service a request to Delta's site is (its path, "/v1/..."): one
table, so a new request is one row */
static inline int network_service_of_path(const char *path)
{
	static const struct
	{
		const char *prefix;
		int service;
	} paths[] =
	{
		/* (Chupathingy's own first: the longer rows before the shorter) */
		{ "/v1/delta/", NETWORK_SERVICE_NONE },
		{ "/v1/blocked-names", NETWORK_SERVICE_NONE },
		{ "/v1/game/clip/", NETWORK_SERVICE_NONE },
		{ "/v1/identity/", NETWORK_SERVICE_IDENTITY },
		{ "/v1/link", NETWORK_SERVICE_IDENTITY },
		{ "/v1/connect/", NETWORK_SERVICE_IDENTITY },
		{ "/v1/profiles/", NETWORK_SERVICE_IDENTITY },
		{ "/v1/game/profile", NETWORK_SERVICE_IDENTITY },
		{ "/v1/game/unlink", NETWORK_SERVICE_IDENTITY },
		{ "/v1/game/privacy", NETWORK_SERVICE_IDENTITY },
		{ "/v1/game/appearance", NETWORK_SERVICE_IDENTITY },
		{ "/v1/game/players", NETWORK_SERVICE_IDENTITY },
		{ "/v1/presence", NETWORK_SERVICE_PRESENCE },
		{ "/v1/social/messages", NETWORK_SERVICE_MESSAGES },
		{ "/v1/social/", NETWORK_SERVICE_SOCIAL },
		{ "/v1/game/friends", NETWORK_SERVICE_SOCIAL },
		{ "/v1/game/clan", NETWORK_SERVICE_SOCIAL },
		{ "/v1/party", NETWORK_SERVICE_SOCIAL },
		{ "/v1/games.txt", NETWORK_SERVICE_LIST },
		{ "/v1/anchors.txt", NETWORK_SERVICE_LIST },
		{ "/v1/announce", NETWORK_SERVICE_LIST },
		{ "/v1/withdraw", NETWORK_SERVICE_LIST },
		{ "/v1/match", NETWORK_SERVICE_MATCHMAKING },
		{ "/v1/report", NETWORK_SERVICE_STATS },
		{ "/v1/client_report", NETWORK_SERVICE_STATS },
		{ "/v1/claim", NETWORK_SERVICE_STATS },
		{ "/v1/events", NETWORK_SERVICE_STATS },
		{ "/v1/title_results", NETWORK_SERVICE_STATS },
		{ "/v1/files/", NETWORK_SERVICE_STORAGE },
		{ "/v1/playlists/", NETWORK_SERVICE_STORAGE },
	};
	int row, index;

	if (!path)
		return NETWORK_SERVICE_NONE;
	for (row = 0; row < (int)(sizeof(paths) / sizeof(paths[0])); row++)
	{
		const char *prefix = paths[row].prefix;

		for (index = 0; prefix[index] && path[index] == prefix[index]; index++)
			;
		if (!prefix[index])
			return paths[row].service;
	}
	return NETWORK_SERVICE_NONE;
}

/* the site a service asks for a title, with network.service's word and
Delta's site (network.browser_url): Delta's where Delta serves the title
(every site as it always was), "" where the chosen provider doesn't serve
the service (nothing asked) */
static inline const char *network_service_site_for(int service, const char *key, int title, const char *delta_site)
{
	int provider = network_provider_for(key, title);

	if (!delta_site)
		delta_site = "";
	if (service <= NETWORK_SERVICE_NONE || service >= NUMBER_OF_NETWORK_SERVICES ||
		provider == NETWORK_PROVIDER_DELTA)
	{
		return delta_site;
	}
	/* (a provider's own sites come with its adapter; none serves yet) */
	return "";
}

/* a site and a path joined into url (size bytes, cut to fit), the site with
or without its final slash: every URL the services ask is built so */
static inline void network_service_join(char *url, int size, const char *site, const char *path)
{
	int length = 0, used = 0, index;

	if (!url || size <= 0)
		return;
	if (!site)
		site = "";
	if (!path)
		path = "";
	while (site[length])
		length++;
	while (length && site[length - 1] == '/')
		length--;
	for (index = 0; index < length && used < size - 1; index++)
		url[used++] = site[index];
	for (index = 0; path[index] && used < size - 1; index++)
		url[used++] = path[index];
	url[used] = 0;
}

/* the same, for this copy: its title and its settings (port_config.h's
config_string and titles.h's title_current, where both are) */
#define NETWORK_SERVICE_SITE(service) \
	network_service_site_for((service), config_string("network.service"), title_current(), \
		config_string("network.browser_url"))
/* whether this copy's chosen provider serves a service */
#define NETWORK_SERVICE_SERVED(service) \
	network_provider_serves(network_provider_for(config_string("network.service"), title_current()), (service))

/* the line a menu shows for a provider that serves nothing yet */
#define NETWORK_SERVICE_UNAVAILABLE_LINE "OGH.Live isn't available yet."

#endif
