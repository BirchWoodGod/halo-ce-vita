/*
DELTA_TITLES.C

Service 1, titles (delta_titles.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_titles.h"

#include <stdio.h>
#include <string.h>

static const struct delta_title rows[DELTA_TITLE_ROWS] =
{
	{ TITLE_UNKNOWN, "unknown", "Halo", "", 0, 1, 1, 16, 4, 15, "" },
	{ TITLE_HALO1, "halo1", "Halo", "", 0x4D530004ul, 0, 1, 16, 4, 15, "vanilla" },
	{ TITLE_HALO2, "halo2", "Project Ark (Halo 2)", "ARK", 0x4D530064ul, 0, 1, 16, 4, 15, "ark" },
	{ TITLE_HALO3, "halo3", "Project Ark (Halo 3)", "H3", 0x4D5307E6ul, 0, 0, 16, 4, 15, "halo3" },
	{ TITLE_STUBBS, "stubbs", "Stubbs the Zombie", "STUB", 0, 0, 0, 4, 2, 15, "stubbs" },
	{ TITLE_SHADOWRUN, "shadowrun", "Shadowrun", "SR", 0, 0, 1, 16, 1, 15, "s" },
	{ DELTA_TITLE_ODST, "halo3odst", "Project Ark (Halo 3: ODST)", "ODST", 0x4D530877ul, 1, 0, 4, 4, 15, "halo3" },
	{ DELTA_TITLE_REACH, "reach", "Halo: Reach", "REACH", 0x4D53085Bul, 1, 0, 16, 4, 15, "" },
};

/* (titles.h's numbers are this table's first rows; Reach the one past) */
typedef char delta_titles_rows_check[NUMBER_OF_TITLES == DELTA_TITLE_REACH && DELTA_TITLE_REACH == 7 ? 1 : -1];

const struct delta_title *delta_title(int title)
{
	return title >= 0 && title < DELTA_TITLE_ROWS ? &rows[title] : NULL;
}

const struct delta_title *delta_title_by_console_id(unsigned long console_title_id)
{
	int title;

	for (title = TITLE_HALO1; console_title_id && title < DELTA_TITLE_ROWS; title++)
	{
		if (rows[title].console_title_id == console_title_id)
			return &rows[title];
	}
	return NULL;
}

const struct delta_title *delta_title_at(int index, int with_hidden)
{
	int title;

	for (title = TITLE_HALO1; title < DELTA_TITLE_ROWS; title++)
	{
		if (rows[title].hidden && !with_hidden)
			continue;
		if (index-- == 0)
			return &rows[title];
	}
	return NULL;
}

int delta_title_current(void)
{
	const struct delta_services_backend *backend = delta_services_backend();

	return backend->title ? titles_known(backend->title()) : TITLE_HALO1;
}

const char *delta_title_field(int title)
{
	return titles_report_key(title);
}

int delta_title_append_field(char *fields, int size, int title)
{
	const char *key = delta_title_field(title);
	int length, added;

	if (!fields || size <= 0)
		return -1;
	length = (int)strlen(fields);
	if (!key)
		return length;
	added = snprintf(fields + length, (size_t)(size - length), "%s\"title\": \"%s\"", length ? ", " : "", key);
	if (added < 0 || added >= size - length)
	{
		fields[length] = 0;
		return -1;
	}
	return length + added;
}
