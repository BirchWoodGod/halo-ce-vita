/*
DELTA_SERVICES.C

The services' table (delta_services.h), the backend they read, and the
words a not-yet call shows.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"

#include <stddef.h>
#include <string.h>

static const struct delta_service_row rows[NUMBER_OF_DELTA_SERVICES] =
{
	{ 0, "", "", DELTA_SERVICE_PLANNED, "", "" },
	{ DELTA_SERVICE_TITLES, "titles", "Titles", DELTA_SERVICE_LIVE, "0.9.3", "" },
	{ DELTA_SERVICE_IDENTITY, "identity", "Identity", DELTA_SERVICE_LIVE, "0.9.3", "" },
	{ DELTA_SERVICE_SESSIONS, "sessions", "Sessions and the game list", DELTA_SERVICE_PARTIAL, "0.9.3",
		"Matchmade sessions come with playlists." },
	{ DELTA_SERVICE_CONTENT, "content", "Content checks", DELTA_SERVICE_PARTIAL, "0.9.3",
		"Map sets for this game are coming." },
	{ DELTA_SERVICE_PRESENCE, "presence", "Presence", DELTA_SERVICE_PARTIAL, "P1",
		"Friends will see what you're playing soon." },
	{ DELTA_SERVICE_SOCIAL, "social", "Friends and invites", DELTA_SERVICE_PARTIAL, "P1",
		"Invites in this game are coming." },
	{ DELTA_SERVICE_CONFIG_FILES, "config_files", "Game files", DELTA_SERVICE_PARTIAL, "P1",
		"News and tips from Delta are coming." },
	{ DELTA_SERVICE_PLAYLISTS, "playlists", "Playlists", DELTA_SERVICE_PARTIAL, "after New Year",
		"Matchmaking playlists for this game are coming." },
	{ DELTA_SERVICE_STATS, "stats", "Stats", DELTA_SERVICE_PARTIAL, "P1",
		"Stats for this game are coming." },
	{ DELTA_SERVICE_RATINGS, "ratings", "Ranks", DELTA_SERVICE_PLANNED, "after New Year",
		"Ranks are coming." },
	{ DELTA_SERVICE_BANS, "bans", "Matchmaking bans", DELTA_SERVICE_PLANNED, "after New Year",
		"" },
	{ DELTA_SERVICE_INBOX, "inbox", "Messages", DELTA_SERVICE_PLANNED, "after New Year",
		"Messages are coming." },
	{ DELTA_SERVICE_FILE_SHARE, "file_share", "File share", DELTA_SERVICE_PLANNED, "after New Year",
		"File share is coming." },
	{ DELTA_SERVICE_ACHIEVEMENTS, "achievements", "Achievements", DELTA_SERVICE_PLANNED, "after New Year",
		"Achievements are coming as badges." },
};

const struct delta_service_row *delta_service_row(int service)
{
	return service > 0 && service < NUMBER_OF_DELTA_SERVICES ? &rows[service] : NULL;
}

const char *delta_service_not_yet(int service)
{
	const struct delta_service_row *row = delta_service_row(service);

	return row ? row->not_yet : "";
}

const char *delta_service_result_text(int result)
{
	switch (result)
	{
	case DELTA_SERVICE_NOT_YET: return "not yet";
	case DELTA_SERVICE_OFFLINE: return "offline";
	case DELTA_SERVICE_WAITING: return "waiting";
	case DELTA_SERVICE_REFUSED: return "refused";
	case DELTA_SERVICE_BAD: return "bad request";
	}
	return result >= 0 ? "ok" : "unknown";
}

/* ---------- the backend */

static const struct delta_services_backend empty_backend;
static const struct delta_services_backend *used;

void delta_services_use(const struct delta_services_backend *backend)
{
	used = backend;
}

const struct delta_services_backend *delta_services_backend(void)
{
	return used ? used : &empty_backend;
}

void delta_services_copy(char *destination, int size, const char *text)
{
	int length;

	if (!destination || size <= 0)
		return;
	if (!text)
		text = "";
	length = (int)strlen(text);
	if (length >= size)
	{
		/* (back to the start of a character: never half of one) */
		length = size - 1;
		while (length > 0 && ((unsigned char)text[length] & 0xC0) == 0x80)
			length--;
	}
	memcpy(destination, text, (size_t)length);
	destination[length] = 0;
}
