/*
DELTA_SETTINGS_RULES.H

Settings that follow the profile, part of the social service: each title's
own settings kept on the Delta profile, so a second machine starts with
them (POST /v1/social/settings, behind the site's settings sync; docs:
"Settings"). The original kept them on the profile too: Halo 2 in its
Bungie.net user file, Halo 3 in its Live profile's title data
(c_player_profile_storage).

- Each title names the fields it syncs (delta_settings_field), each with
  its kind. Halo 1's and Halo 2's are the Halo profile's controller
  settings (player_profile.h) and their mouse and button rows in
  config.toml. Nothing that is the machine's own (video, sound devices,
  key bindings, paths) is ever sent.
- The site keeps one flat object per title, at most 8 KiB, names of 1 to
  64 of a-z, 0-9, _ and ., values text (200 bytes), numbers, true or
  false. The newest "changed" wins: a save older than the kept set, or as
  old, gets "kept": false and the kept set, which this copy then takes.
- What this copy does with a title's set (delta_settings_decide): keep it,
  send its own, or take the site's.

This file only names the fields, builds a save and decides; the files and
the network are the caller's. Nothing here is on any game's wire, and
Halo 1's Legacy wire is unchanged. Header only, no game dependency
(tools/test_delta_settings_rules.py).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_SETTINGS_RULES_H
#define DELTA_SETTINGS_RULES_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	/* the site's limits */
	DELTA_SETTINGS_BYTES = 8192,
	DELTA_SETTINGS_NAME_MOST = 64,
	DELTA_SETTINGS_TEXT_MOST = 200,
};

/* a field's kind */
enum
{
	DELTA_SETTING_NUMBER = 1,
	DELTA_SETTING_BOOLEAN,
	DELTA_SETTING_TEXT,
};

struct delta_settings_field
{
	const char *name;
	int kind;
};

/* what to do with a title's settings */
enum
{
	/* nothing: the same set both sides */
	DELTA_SETTINGS_KEEP = 0,
	/* this copy's set goes up */
	DELTA_SETTINGS_SEND,
	/* the site's set is newer: it is written here */
	DELTA_SETTINGS_TAKE,
};

/* a title's synced field (index 0 up), NULL past its last; NULL for a title
with none (Halo 3's are its own, in its own code). Titles as the site
names them: "halo1", "halo2" */
static inline const struct delta_settings_field *delta_settings_field(const char *title, int index)
{
	/* (the Halo profile's controller settings, then its config.toml rows:
	the same names for both games, each title its own set) */
	static const struct delta_settings_field halo[] =
	{
		{ "controller.button_preset", DELTA_SETTING_NUMBER },
		{ "controller.joystick_preset", DELTA_SETTING_NUMBER },
		{ "controller.look_sensitivity", DELTA_SETTING_NUMBER },
		{ "controller.invert_look", DELTA_SETTING_BOOLEAN },
		{ "controller.vibration", DELTA_SETTING_BOOLEAN },
		{ "controller.autocenter", DELTA_SETTING_BOOLEAN },
		{ "mouse.sensitivity", DELTA_SETTING_NUMBER },
		{ "mouse.invert", DELTA_SETTING_BOOLEAN },
	};
	static const struct delta_settings_field halo2[] =
	{
		{ "controller.button_layout", DELTA_SETTING_TEXT },
	};
	int count = (int)(sizeof(halo) / sizeof(halo[0]));

	if (!title || index < 0)
		return NULL;
	if (strcmp(title, "halo1") && strcmp(title, "halo2"))
		return NULL;
	if (index < count)
		return &halo[index];
	if (!strcmp(title, "halo2") && index - count < (int)(sizeof(halo2) / sizeof(halo2[0])))
		return &halo2[index - count];
	return NULL;
}

/* a title's field by its name, NULL for one it doesn't sync */
static inline const struct delta_settings_field *delta_settings_find(const char *title, const char *name)
{
	const struct delta_settings_field *field;
	int k;

	for (k = 0; name && (field = delta_settings_field(title, k)) != NULL; k++)
	{
		if (!strcmp(field->name, name))
			return field;
	}
	return NULL;
}

/* 1 when a name is one the site takes */
static inline int delta_settings_name_valid(const char *name)
{
	size_t k, length;

	if (!name)
		return 0;
	length = strlen(name);
	if (!length || length > DELTA_SETTINGS_NAME_MOST)
		return 0;
	for (k = 0; k < length; k++)
	{
		char c = name[k];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
			return 0;
	}
	return 1;
}

/* 1 when a text value can go as it is: at most 200 bytes of printable
ASCII other than " and \ (a layout's name, as config.toml keeps it) */
static inline int delta_settings_text_plain(const char *text)
{
	size_t k, length;

	if (!text)
		return 0;
	length = strlen(text);
	if (length > DELTA_SETTINGS_TEXT_MOST)
		return 0;
	for (k = 0; k < length; k++)
	{
		unsigned char c = (unsigned char)text[k];

		if (c < 0x20 || c > 0x7E || c == '"' || c == '\\')
			return 0;
	}
	return 1;
}

/* a set being built: the JSON object's members so far */
struct delta_settings_save
{
	char *text;
	int size;
	int length;
	int count;
	int failed;
};

static inline void delta_settings_begin(struct delta_settings_save *save, char *text, int size)
{
	save->text = text;
	save->size = size;
	save->length = 0;
	save->count = 0;
	save->failed = !text || size <= 2;
	if (!save->failed)
		save->text[0] = 0;
}

/* a field added, as its kind says (value its text: "1.5", "true", a name);
0 when it isn't the title's, its value isn't one, or there is no room */
static inline int delta_settings_add(struct delta_settings_save *save, const char *title, const char *name,
	const char *value)
{
	const struct delta_settings_field *field = delta_settings_find(title, name);
	char member[DELTA_SETTINGS_NAME_MOST + DELTA_SETTINGS_TEXT_MOST + 16];
	int written;

	if (save->failed || !field || !delta_settings_name_valid(name) || !value)
		return 0;
	if (field->kind == DELTA_SETTING_BOOLEAN)
	{
		if (strcmp(value, "true") && strcmp(value, "false"))
			return 0;
		written = snprintf(member, sizeof(member), "%s\"%s\": %s", save->count ? ", " : "", name, value);
	}
	else if (field->kind == DELTA_SETTING_NUMBER)
	{
		char *end = NULL;
		double number = strtod(value, &end);

		if (!value[0] || !end || *end || number != number || number > 1e9 || number < -1e9)
			return 0;
		written = snprintf(member, sizeof(member), "%s\"%s\": %.6g", save->count ? ", " : "", name, number);
	}
	else
	{
		if (!delta_settings_text_plain(value))
			return 0;
		written = snprintf(member, sizeof(member), "%s\"%s\": \"%s\"", save->count ? ", " : "", name, value);
	}
	if (written <= 0 || written >= (int)sizeof(member) || save->length + written + 2 >= save->size ||
		save->length + written + 2 > DELTA_SETTINGS_BYTES)
	{
		return 0;
	}
	memcpy(save->text + save->length, member, (size_t)written + 1);
	save->length += written;
	save->count++;
	return 1;
}

/* the save's JSON members for POST /v1/social/settings (no braces: the
caller adds its key), with the set as an object: their length, or -1 (no
room, an empty set, or not a title that syncs) */
static inline int delta_settings_save_fields(char *fields, int size, const char *title,
	const struct delta_settings_save *save, long long changed)
{
	int written;

	if (!fields || size <= 0 || save->failed || !save->count || !delta_settings_field(title, 0))
		return -1;
	written = snprintf(fields, (size_t)size, "\"action\": \"save\", \"title\": \"%s\", \"settings\": {%s}, \"changed\": %lld",
		title, save->text, changed > 0 ? changed : 0);
	if (written <= 0 || written >= size)
	{
		fields[0] = 0;
		return -1;
	}
	return written;
}

/* what to do with a title's settings: local_changed when this copy's set
last changed (0: never), sent the "changed" this copy last saved or took,
site_changed the site's set's (0: none kept) */
static inline int delta_settings_decide(long long local_changed, long long sent, long long site_changed)
{
	/* (changed here since it last matched: up, if it's newer than the
	site's; the site says kept: false otherwise, and that set is taken) */
	if (local_changed > sent && local_changed > site_changed)
		return DELTA_SETTINGS_SEND;
	if (site_changed > sent && site_changed > local_changed)
		return DELTA_SETTINGS_TAKE;
	return DELTA_SETTINGS_KEEP;
}

#endif
