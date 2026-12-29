/*
DELTA_APPEARANCE.C

Appearance sync's requests, answers and choices (delta_appearance.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_appearance.h"
#include "../json_reader.h"

#include <stdio.h>
#include <string.h>

/* each title's fields, as titles.txt names them (the site's appearance.py
keeps the same list) */
static const char *const title_fields[][DELTA_APPEARANCE_FIELDS + 1] =
{
	{ NULL },
	{ "color", NULL },
	{ "appearance", NULL },
	{ "model", "armor", "colors", "emblem", NULL },
};

const char *delta_appearance_field(int title, int index)
{
	if (title < 1 || title >= (int)(sizeof(title_fields) / sizeof(title_fields[0])) || index < 0 ||
		index >= DELTA_APPEARANCE_FIELDS)
	{
		return NULL;
	}
	return title_fields[title][index];
}

static int field_known(int title, const char *field)
{
	const char *name;
	int index;

	for (index = 0; (name = delta_appearance_field(title, index)) != NULL; index++)
	{
		if (!strcmp(name, field))
			return 1;
	}
	return 0;
}

int delta_appearance_value_plain(const char *value)
{
	size_t length;

	if (!value || !value[0])
		return 0;
	for (length = 0; value[length]; length++)
	{
		char c = value[length];

		if (length >= DELTA_APPEARANCE_VALUE - 1)
			return 0;
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '_' ||
			c == '-'))
		{
			return 0;
		}
	}
	return 1;
}

int delta_appearance_add(struct delta_appearance_look *look, const char *field, const char *value)
{
	int index;

	if (!look || !field || !field_known(look->title, field) || !delta_appearance_value_plain(value))
		return 0;
	for (index = 0; index < look->count; index++)
	{
		if (!strcmp(look->field[index], field))
			break;
	}
	if (index >= DELTA_APPEARANCE_FIELDS)
		return 0;
	snprintf(look->field[index], sizeof(look->field[index]), "%s", field);
	snprintf(look->value[index], sizeof(look->value[index]), "%s", value);
	if (index == look->count)
		look->count++;
	return 1;
}

const char *delta_appearance_value(const struct delta_appearance_look *look, const char *field)
{
	int index;

	for (index = 0; look && index < look->count; index++)
	{
		if (!strcmp(look->field[index], field))
			return look->value[index];
	}
	return NULL;
}

int delta_appearance_save_fields(char *fields, int size, const struct delta_appearance_look *look, long base_serial)
{
	int length, added, index;

	if (!fields || size <= 0)
		return -1;
	fields[0] = 0;
	if (!look || look->count <= 0 || base_serial < 0)
		return -1;
	length = snprintf(fields, (size_t)size, "\"title\": %d, \"base_serial\": %ld, \"look\": {", look->title, base_serial);
	if (length < 0 || length >= size)
	{
		fields[0] = 0;
		return -1;
	}
	for (index = 0; index < look->count; index++)
	{
		/* (plain values only, so nothing in them needs escaping) */
		if (!delta_appearance_value_plain(look->value[index]))
		{
			fields[0] = 0;
			return -1;
		}
		added = snprintf(fields + length, (size_t)(size - length), "%s\"%s\": \"%s\"", index ? ", " : "",
			look->field[index], look->value[index]);
		if (added < 0 || added >= size - length)
		{
			fields[0] = 0;
			return -1;
		}
		length += added;
	}
	if (length + 2 > size)
	{
		fields[0] = 0;
		return -1;
	}
	fields[length++] = '}';
	fields[length] = 0;
	return length;
}

/* one entry read into look: 1, or 0 when it isn't one (look->title 0 when
it was one this copy doesn't keep) */
static int read_entry(struct json *json, struct delta_appearance_look *look)
{
	char name[32], field[DELTA_APPEARANCE_NAME], value[DELTA_APPEARANCE_VALUE];
	struct delta_appearance_look fields;
	long long number;
	int good = 1, title = 0, has_serial = 0, has_look = 0;

	memset(look, 0, sizeof(*look));
	memset(&fields, 0, sizeof(fields));
	if (!take(json, '{'))
		return 0;
	if (take(json, '}'))
		return 1;
	do
	{
		if (!json_string(json, name, sizeof(name)) || !take(json, ':'))
			return 0;
		if (!strcmp(name, "title"))
		{
			if (!json_integer(json, 0, 1000, &number))
				return 0;
			title = (int)number;
		}
		else if (!strcmp(name, "serial"))
		{
			if (!json_integer(json, 0, 0x7fffffffLL, &number))
				return 0;
			look->serial = (long)number;
			has_serial = 1;
		}
		else if (!strcmp(name, "look"))
		{
			/* (read before the title may be known: checked below) */
			if (!take(json, '{'))
				return 0;
			has_look = 1;
			if (!take(json, '}'))
			{
				do
				{
					if (!json_string(json, field, sizeof(field)) || !take(json, ':'))
						return 0;
					if (!peek(json, '"'))
						return 0;
					if (!json_string(json, value, sizeof(value)))
					{
						/* (too long: not a look this copy keeps, the rest still read) */
						if (!json_skip(json, 1))
							return 0;
						good = 0;
						continue;
					}
					if (fields.count >= DELTA_APPEARANCE_FIELDS)
					{
						good = 0;
						continue;
					}
					snprintf(fields.field[fields.count], DELTA_APPEARANCE_NAME, "%s", field);
					snprintf(fields.value[fields.count], DELTA_APPEARANCE_VALUE, "%s", value);
					fields.count++;
				} while (take(json, ','));
				if (!take(json, '}'))
					return 0;
			}
		}
		else if (!json_skip(json, 1))
			return 0;
	} while (take(json, ','));
	if (!take(json, '}'))
		return 0;
	look->title = title;
	if (good && has_serial && has_look && delta_appearance_field(title, 0))
	{
		int index;

		for (index = 0; index < fields.count; index++)
		{
			if (!delta_appearance_add(look, fields.field[index], fields.value[index]))
				good = 0;
		}
	}
	else
		good = 0;
	if (!good || look->count <= 0)
		look->title = 0;
	return 1;
}

int delta_appearance_answer(const char *text, int length, struct delta_appearance_look *looks, int most)
{
	struct json json;
	struct json start;
	char name[32];
	int count = 0;

	if (!text || length < 0 || !looks || most <= 0)
		return -1;
	json.at = text;
	json.end = text + length;
	start = json;
	/* ({"looks": [...]}: the read; else one entry, a save's answer) */
	if (!take(&json, '{'))
		return -1;
	if (json_string(&json, name, sizeof(name)) && !strcmp(name, "looks") && take(&json, ':') && take(&json, '['))
	{
		if (take(&json, ']'))
			return take(&json, '}') ? 0 : -1;
		do
		{
			struct delta_appearance_look look;

			if (!read_entry(&json, &look))
				return -1;
			if (look.title && count < most)
				looks[count++] = look;
		} while (take(&json, ','));
		if (!take(&json, ']') || !take(&json, '}'))
			return -1;
		return count;
	}
	json = start;
	if (!read_entry(&json, &looks[0]))
		return -1;
	return looks[0].title ? 1 : 0;
}

int delta_appearance_decide(long synced, int edited, int local, const struct delta_appearance_look *site)
{
	if (!site || site->count <= 0)
		return local ? DELTA_APPEARANCE_SEND : DELTA_APPEARANCE_KEEP;
	/* (a newer look on the site wins, even over an edit made here on an older one) */
	if (site->serial > synced)
		return DELTA_APPEARANCE_TAKE;
	if (site->serial == synced)
		return edited && local ? DELTA_APPEARANCE_SEND : DELTA_APPEARANCE_KEEP;
	/* (the site's serial behind this copy's: it lost the look; it goes up again) */
	return local ? DELTA_APPEARANCE_SEND : DELTA_APPEARANCE_KEEP;
}
