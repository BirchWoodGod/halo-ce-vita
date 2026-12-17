/*
OPENSAUCE_MOD_SETS.C

An OpenSauce map's mod data set (opensauce_mod_sets.h): its name read from
the map's OpenSauce header, and which map's set the resource checks hold to
the resource maps' own (ce_resources.c), the map being checked's or the map
opened's, as ce_map_checks.c keeps the rest of what it checked.

OpenSauce's layout is read from its source (GPL-3.0) as facts
(cache_files_structures_yelo.hpp: mod_name, a tag string at +0x40 of its
header; CacheFiles.cpp: a set's files are switched to only for a non-empty
name); no code of it is here.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "errors.h"
#include "opensauce_mod_sets.h"

#include <stdio.h>
#include <string.h>

#ifdef OPENSAUCE_MAPS

/* ---------- globals */

struct opensauce_mod_set
{
	/* the map asks for a set (its flag bit 1) */
	boolean asked;
	char name[OPENSAUCE_MOD_SET_NAME_SIZE];
};

static struct
{
	boolean checking;
	/* the map being checked's, and the map opened's */
	struct opensauce_mod_set checking_set;
	struct opensauce_mod_set opened_set;
	char map_name[64];
} opensauce_mod_sets;

/* ---------- private code */

static boolean opensauce_mod_set_character(
	char character)
{
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
		(character >= '0' && character <= '9') || character == '_' || character == '-';
}

/* the set's name in OpenSauce's header (yelo: size bytes from its signature,
OPENSAUCE_MOD_SET_HEADER_SIZE for all of it) into name
(OPENSAUCE_MOD_SET_NAME_SIZE bytes, empty unless it is named):
_opensauce_mod_set_* */
static short opensauce_mod_set_name(
	unsigned char const *yelo,
	unsigned long size,
	char *name)
{
	unsigned long length;

	name[0] = 0;
	if (!yelo || size < OPENSAUCE_MOD_SET_HEADER_SIZE)
		return _opensauce_mod_set_invalid;
	yelo += OPENSAUCE_MOD_SET_NAME_OFFSET;
	for (length = 0; length < OPENSAUCE_MOD_SET_NAME_SIZE && yelo[length]; length++)
	{
		if (!opensauce_mod_set_character((char)yelo[length]))
			return _opensauce_mod_set_invalid;
	}
	/* (its terminator within the tag string: at most 31 characters) */
	if (length == OPENSAUCE_MOD_SET_NAME_SIZE)
		return _opensauce_mod_set_invalid;
	if (!length)
		return _opensauce_mod_set_unnamed;
	memcpy(name, yelo, length);
	name[length] = 0;
	return _opensauce_mod_set_named;
}

/* ---------- public code */

void opensauce_mod_set_check_started(
	char const *map_name)
{
	opensauce_mod_sets.checking = TRUE;
	memset(&opensauce_mod_sets.checking_set, 0, sizeof(opensauce_mod_sets.checking_set));
	snprintf(opensauce_mod_sets.map_name, sizeof(opensauce_mod_sets.map_name), "%s", map_name ? map_name : "?");
}

boolean opensauce_mod_set_header(
	unsigned char const *yelo,
	unsigned long size)
{
	struct opensauce_mod_set *set = &opensauce_mod_sets.checking_set;

	memset(set, 0, sizeof(*set));
	if (opensauce_mod_set_name(yelo, size, set->name) == _opensauce_mod_set_invalid)
	{
		error(_error_silent, "OpenSauce map %s: its mod data set's name isn't one (letters, digits, '_' and '-', "
			"at most 31): refused", opensauce_mod_sets.map_name);
		return FALSE;
	}
	set->asked = TRUE;
	return TRUE;
}

boolean opensauce_mod_set_accepted(
	void)
{
	return opensauce_mod_sets.checking && opensauce_mod_sets.checking_set.asked;
}

void opensauce_mod_set_check_done(
	boolean passed)
{
	struct opensauce_mod_set const *set = &opensauce_mod_sets.checking_set;

	if (passed)
	{
		opensauce_mod_sets.opened_set = *set;
		if (set->asked)
		{
			error(_error_silent, "OpenSauce map %s: its mod data set %s isn't read; every resource it takes "
				"from one is the stock bitmaps.map, sounds.map and loc.map's own, so it plays with those",
				opensauce_mod_sets.map_name, set->name[0] ? set->name : "(unnamed)");
		}
	}
	opensauce_mod_sets.checking = FALSE;
	memset(&opensauce_mod_sets.checking_set, 0, sizeof(opensauce_mod_sets.checking_set));
}

char const *opensauce_mod_set_stock(
	void)
{
	struct opensauce_mod_set const *set = opensauce_mod_sets.checking ? &opensauce_mod_sets.checking_set :
		&opensauce_mod_sets.opened_set;

	return set->asked ? set->name : NULL;
}

#endif
