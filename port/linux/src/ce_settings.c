/*
CE_SETTINGS.C

A Custom Edition server's game settings, made safe (ce_settings.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_settings.h"

#include <string.h>

enum
{
	/* the universal variant's fields (in the wire's order: ce_messages.c) */
	UNIVERSAL_FRIENDLY_FIRE_PENALTY = 21,
	UNIVERSAL_TIME_LIMIT = 23,
	TICKS_A_SECOND = 30,
	/* a 16-bit signed number's most */
	SHORT_MOST = 32767,
};

/* a text of at most size bytes (terminated or not) into out (out_size,
terminated): printable ASCII, anything else '?' */
static void printable_copy(char *out, size_t out_size, const char *text, size_t size)
{
	size_t index;

	for (index = 0; index + 1 < out_size && index < size && text[index]; index++)
	{
		unsigned char character = (unsigned char)text[index];

		out[index] = character >= 0x20 && character < 0x7f ? (char)character : '?';
	}
	out[index] = 0;
}

static size_t bounded_length(const char *text, size_t size)
{
	size_t length = 0;

	while (length < size && text[length])
		length++;
	return length;
}

/* a map name as the join takes one (ce_join.c): letters, digits, '_', '-'
and '.', the dot never first and never two together */
static int map_name_valid(const char *name, size_t length)
{
	size_t index;

	for (index = 0; index < length; index++)
	{
		char character = name[index];

		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9') || character == '_' || character == '-' ||
			(character == '.' && index > 0 && name[index - 1] != '.')))
		{
			return 0;
		}
	}
	return length > 0;
}

int ce_settings_clean(const struct ce_game_settings *settings, const char *challenge_map,
	struct ce_settings_clean *clean)
{
	size_t map_length, challenge_length;
	int index;

	memset(clean, 0, sizeof(*clean));
	/* (the map: the challenge's, the name the join checked and the map we
	proved; the settings must name the same) */
	challenge_length = challenge_map ? bounded_length(challenge_map, CE_SETTINGS_MAP + 1) : 0;
	map_length = bounded_length(settings->map, sizeof(settings->map));
	if (!challenge_length || challenge_length > CE_SETTINGS_MAP || !map_name_valid(challenge_map, challenge_length) ||
		map_length != challenge_length ||
		memcmp(settings->map, challenge_map, map_length) != 0)
	{
		return CE_SETTINGS_OTHER_MAP;
	}
	memcpy(clean->map, challenge_map, challenge_length);
	clean->map[challenge_length] = 0;
	if (settings->engine < CE_SETTINGS_FIRST_ENGINE || settings->engine > CE_SETTINGS_LAST_ENGINE)
		return CE_SETTINGS_ENGINE;
	clean->engine = settings->engine;
	printable_copy(clean->name, sizeof(clean->name), settings->name, sizeof(settings->name));
	printable_copy(clean->variant_name, sizeof(clean->variant_name), settings->variant_name,
		sizeof(settings->variant_name));
	clean->maximum_players = settings->maximum_players < 1 ? 1 :
		settings->maximum_players > CE_SETTINGS_PLAYERS ? CE_SETTINGS_PLAYERS : settings->maximum_players;
	clean->difficulty = settings->difficulty >= 0 && settings->difficulty < CE_SETTINGS_DIFFICULTIES ?
		settings->difficulty : 1;
	/* (the wire's ticks, unsigned: a number too big for the game's 16 bits
	is its most) */
	clean->friendly_fire_penalty = settings->universal[UNIVERSAL_FRIENDLY_FIRE_PENALTY] / TICKS_A_SECOND >
		SHORT_MOST ? SHORT_MOST : (int)(settings->universal[UNIVERSAL_FRIENDLY_FIRE_PENALTY] / TICKS_A_SECOND);
	clean->time_limit = settings->universal[UNIVERSAL_TIME_LIMIT] / (60 * TICKS_A_SECOND) > SHORT_MOST ?
		SHORT_MOST : (int)(settings->universal[UNIVERSAL_TIME_LIMIT] / (60 * TICKS_A_SECOND));
	/* (the roster: each slot, its player or empty. Every slot, whatever the
	count says: Custom Edition's server keeps its players in their slots, so
	one who left leaves a gap, and its count is how many there are, not the
	last slot) */
	for (index = 0; index < CE_SETTINGS_PLAYERS && index < CE_GAME_PLAYERS; index++)
	{
		const struct ce_network_player *slot = &settings->players[index];
		struct ce_settings_player *player = &clean->players[index];

		if (!slot->name[0] || (unsigned int)slot->machine >= CE_SETTINGS_MACHINES)
			continue;
		player->present = 1;
		printable_copy(player->name, sizeof(player->name), slot->name, sizeof(slot->name));
		player->color = (unsigned int)slot->color < CE_SETTINGS_COLORS ? slot->color : 0;
		player->machine = slot->machine;
		player->team = (unsigned int)slot->team < CE_SETTINGS_TEAMS ? slot->team : index;
		clean->player_count = index + 1;
	}
	return CE_SETTINGS_OK;
}

int ce_settings_roster_changes(const struct ce_settings_clean *before, const struct ce_settings_clean *after,
	struct ce_roster_change out[CE_ROSTER_CHANGES])
{
	int count = 0, pass, index;

	/* (those who left first: a slot is free before another takes it) */
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < CE_SETTINGS_PLAYERS; index++)
		{
			const struct ce_settings_player *was = &before->players[index], *now = &after->players[index];
			int same = was->present && now->present && was->machine == now->machine &&
				strcmp(was->name, now->name) == 0;

			if (same || (pass == 0 ? !was->present : !now->present))
				continue;
			out[count].slot = index;
			out[count].change = pass == 0 ? CE_ROSTER_LEFT : CE_ROSTER_JOINED;
			count++;
		}
	}
	return count;
}
