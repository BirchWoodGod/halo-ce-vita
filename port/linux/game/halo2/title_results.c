/*
TITLE_RESULTS.C

A Halo 2 or Halo 3 game's full results as JSON (title_results.h,
docs/delta/title-results.md), from the plain records alone: no game in
it, so the host tests build it by itself (tools/test_title_results.py).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "title_results.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- the text */

struct text
{
	char *data;
	size_t length, room;
	int failed;
};

static void text_grow(struct text *text, size_t more)
{
	char *data;
	size_t room;

	if (text->failed || text->length + more + 1 <= text->room)
		return;
	room = text->room ? text->room : 4096;
	while (room < text->length + more + 1)
		room *= 2;
	data = (char *)realloc(text->data, room);
	if (!data)
	{
		text->failed = 1;
		return;
	}
	text->data = data;
	text->room = room;
}

static void text_append(struct text *text, char const *format, ...)
{
	va_list arguments;
	int length;
	char small[512];

	va_start(arguments, format);
	length = vsnprintf(small, sizeof(small), format, arguments);
	va_end(arguments);
	if (length < 0)
	{
		text->failed = 1;
		return;
	}
	text_grow(text, (size_t)length);
	if (text->failed)
		return;
	if ((size_t)length < sizeof(small))
		memcpy(text->data + text->length, small, (size_t)length + 1);
	else
	{
		va_start(arguments, format);
		vsnprintf(text->data + text->length, (size_t)length + 1, format, arguments);
		va_end(arguments);
	}
	text->length += (size_t)length;
}

/* a JSON string: control characters, quotes and backslashes escaped; the
rest (UTF-8) as it is */
static void text_string(struct text *text, char const *value)
{
	text_append(text, "\"");
	for (; value && *value; value++)
	{
		unsigned char character = (unsigned char)*value;

		if (character == '"' || character == '\\')
			text_append(text, "\\%c", character);
		else if (character < 0x20 || character == 0x7F)
			text_append(text, "\\u%04x", character);
		else
			text_append(text, "%c", character);
	}
	text_append(text, "\"");
}

/* a world coordinate, after separator (finite: a NaN or an infinity would
not be JSON, and is sent as 0) */
static void text_coordinate(struct text *text, char const *separator, float value)
{
	if (value - value != 0.0f)
		value = 0.0f;
	text_append(text, "%s%.3f", separator, (double)value);
}

/* a world position */
static void text_position(struct text *text, float const *position)
{
	int axis;

	text_append(text, "[");
	for (axis = 0; axis < 3; axis++)
		text_coordinate(text, axis ? ", " : "", position[axis]);
	text_append(text, "]");
}

static void text_counts(struct text *text, char const *name, struct title_results_count const *counts, int count)
{
	int index;

	text_append(text, ", \"%s\": {", name);
	for (index = 0; index < count; index++)
	{
		text_append(text, "%s", index ? ", " : "");
		text_string(text, counts[index].key);
		text_append(text, ": %ld", counts[index].value);
	}
	text_append(text, "}");
}

static char const *objective_name(int objective)
{
	switch (objective)
	{
	case TITLE_RESULTS_OBJECTIVE_FLAG: return "flag";
	case TITLE_RESULTS_OBJECTIVE_BOMB: return "bomb";
	case TITLE_RESULTS_OBJECTIVE_BALL: return "ball";
	case TITLE_RESULTS_OBJECTIVE_HILL: return "hill";
	case TITLE_RESULTS_OBJECTIVE_VIP: return "vip";
	case TITLE_RESULTS_OBJECTIVE_JUGGERNAUT: return "juggernaut";
	default: return "";
	}
}

/* ---------- public code */

void title_results_count_add(struct title_results_count *counts, int *count, int room, char const *key, long value)
{
	int index;

	for (index = 0; index < *count; index++)
	{
		if (!strcmp(counts[index].key, key))
		{
			counts[index].value += value;
			return;
		}
	}
	if (*count >= room)
		return;
	snprintf(counts[*count].key, sizeof(counts[*count].key), "%s", key);
	counts[*count].value = value;
	(*count)++;
}

struct title_results_weapon *title_results_weapon_of(struct title_results_player *player, char const *key)
{
	int index;

	if (!key || !key[0])
		return NULL;
	for (index = 0; index < player->weapon_count; index++)
	{
		if (!strcmp(player->weapons[index].key, key))
			return &player->weapons[index];
	}
	if (player->weapon_count >= TITLE_RESULTS_WEAPONS)
		return NULL;
	memset(&player->weapons[index], 0, sizeof(player->weapons[index]));
	snprintf(player->weapons[index].key, sizeof(player->weapons[index].key), "%s", key);
	player->weapons[index].damage_type = -1;
	player->weapon_count++;
	return &player->weapons[index];
}

int title_results_weapon_key(struct title_results_game *game, char const *key)
{
	int index;
	int room = (int)(sizeof(game->weapon_keys) / sizeof(game->weapon_keys[0]));

	if (!key || !key[0])
		return -1;
	for (index = 0; index < game->weapon_key_count; index++)
	{
		if (!strcmp(game->weapon_keys[index], key))
			return index;
	}
	if (game->weapon_key_count >= room)
		return -1;
	snprintf(game->weapon_keys[index], sizeof(game->weapon_keys[index]), "%s", key);
	game->weapon_key_count++;
	return index;
}

struct title_results_event *title_results_event_add(struct title_results_game *game)
{
	struct title_results_event *event;

	if (game->event_count >= TITLE_RESULTS_EVENTS)
	{
		game->events_dropped++;
		return NULL;
	}
	event = &game->events[game->event_count++];
	memset(event, 0, sizeof(*event));
	event->player = event->other = -1;
	event->weapon = -1;
	return event;
}

/* (the room full) every other one of each player's positions dropped, so
the whole game stays covered evenly, and the interval doubled */
static void positions_thin(struct title_results_game *game)
{
	int seen[TITLE_RESULTS_PLAYERS];
	int index, kept = 0;

	memset(seen, 0, sizeof(seen));
	for (index = 0; index < game->position_count; index++)
	{
		struct title_results_position const *row = &game->positions[index];
		int slot = row->player >= 0 && row->player < TITLE_RESULTS_PLAYERS ? row->player : 0;

		if (seen[slot]++ % 2)
			continue;
		game->positions[kept++] = *row;
	}
	game->positions_dropped += game->position_count - kept;
	game->position_count = kept;
	game->positions_seconds = game->positions_seconds > 0 ? game->positions_seconds * 2 : 1;
}

void title_results_position_add(struct title_results_game *game, float seconds, int player, float const *position)
{
	struct title_results_position *row;

	if (game->position_count >= TITLE_RESULTS_POSITIONS)
		positions_thin(game);
	row = &game->positions[game->position_count++];
	row->seconds = seconds;
	row->player = player;
	memcpy(row->position, position, sizeof(row->position));
}

void title_results_free(char *json)
{
	free(json);
}

char *title_results_own_json(struct title_results_game const *game, int const *local, int local_count, size_t *length)
{
	struct text text = { NULL, 0, 0, 0 };
	int index, other;

	text_append(&text, "{\"version\": %d, \"kind\": \"own\", \"title\": ", TITLE_RESULTS_VERSION);
	text_string(&text, game->title ? game->title : "");
	/* the game, as the host's document names it */
	text_append(&text, ",\n \"game\": {");
	if (game->invite[0])
	{
		text_append(&text, "\"invite\": ");
		text_string(&text, game->invite);
		text_append(&text, ", ");
	}
	text_append(&text, "\"map\": ");
	text_string(&text, game->map);
	text_append(&text, ", \"gametype\": ");
	text_string(&text, game->gametype);
	if (game->playlist[0])
	{
		text_append(&text, ", \"playlist\": ");
		text_string(&text, game->playlist);
	}
	text_append(&text, ", \"teams\": %d, \"ended\": %ld},\n \"reporter\": {\"slots\": [", game->teams ? 1 : 0,
		game->ended);
	for (index = 0, other = 0; local && index < local_count; index++)
	{
		if (local[index] < 0 || local[index] >= game->player_count || !game->players[local[index]].used)
			continue;
		text_append(&text, "%s%d", other++ ? ", " : "", local[index]);
	}
	text_append(&text, "]},\n \"teams\": [");
	for (index = 0, other = 0; index < game->team_count; index++)
	{
		struct title_results_team const *team = &game->team_rows[index];

		if (!team->used)
			continue;
		text_append(&text, "%s{\"team\": %d, \"place\": %d, \"score\": %ld}", other++ ? ", " : "", team->team,
			team->place, team->score);
	}
	text_append(&text, "],\n \"players\": [");
	for (index = 0, other = 0; index < game->player_count; index++)
	{
		struct title_results_player const *player = &game->players[index];

		if (!player->used)
			continue;
		text_append(&text, "%s\n  {\"slot\": %d, \"name\": ", other++ ? "," : "", index);
		text_string(&text, player->name);
		text_append(&text, ", \"team\": %d, \"bot\": %s, \"quit\": %s, \"place\": %d, \"score\": %ld, "
			"\"kills\": %ld, \"deaths\": %ld, \"assists\": %ld, \"betrayals\": %ld, \"suicides\": %ld}",
			player->team, player->bot ? "true" : "false", player->quit ? "true" : "false", player->place, player->score,
			player->kills, player->deaths, player->assists, player->betrayals, player->suicides);
	}
	text_append(&text, "]}\n");
	if (text.failed)
	{
		free(text.data);
		return NULL;
	}
	if (length)
		*length = text.length;
	return text.data;
}

char *title_results_json(struct title_results_game const *game, size_t *length)
{
	struct text text = { NULL, 0, 0, 0 };
	int index, other;

	text_append(&text, "{\"version\": %d, \"title\": ", TITLE_RESULTS_VERSION);
	text_string(&text, game->title ? game->title : "");
	/* the server */
	text_append(&text, ",\n \"server\": {\"name\": ");
	text_string(&text, game->server_name);
	text_append(&text, ", \"build\": ");
	text_string(&text, game->build);
	text_append(&text, ", \"platform\": ");
	text_string(&text, game->platform);
	/* the game */
	text_append(&text, "},\n \"game\": {\"id\": ");
	text_string(&text, game->id);
	if (game->invite[0])
	{
		text_append(&text, ", \"invite\": ");
		text_string(&text, game->invite);
	}
	text_append(&text, ", \"map\": ");
	text_string(&text, game->map);
	text_append(&text, ", \"scenario\": ");
	text_string(&text, game->scenario);
	text_append(&text, ", \"gametype\": ");
	text_string(&text, game->gametype);
	if (game->playlist[0])
	{
		text_append(&text, ", \"playlist\": ");
		text_string(&text, game->playlist);
	}
	text_append(&text, ", \"engine\": %d, \"teams\": %d, \"bots\": %s, \"started\": %ld, \"ended\": %ld, \"end_reason\": ",
		game->engine, game->teams ? 1 : 0, game->bots ? "true" : "false", game->started, game->ended);
	text_string(&text, game->end_reason[0] ? game->end_reason : "other");
	text_append(&text, ", \"variant\": {");
	for (index = 0; index < game->setting_count; index++)
	{
		text_append(&text, "%s", index ? ", " : "");
		text_string(&text, game->settings[index].key);
		text_append(&text, ": %ld", game->settings[index].value);
	}
	text_append(&text, "}},\n \"teams\": [");
	for (index = 0, other = 0; index < game->team_count; index++)
	{
		struct title_results_team const *team = &game->team_rows[index];

		if (!team->used)
			continue;
		text_append(&text, "%s{\"team\": %d, \"place\": %d, \"score\": %ld, \"kills\": %ld, \"deaths\": %ld, \"assists\": %ld, "
			"\"betrayals\": %ld, \"suicides\": %ld}", other++ ? ", " : "", team->team, team->place, team->score, team->kills,
			team->deaths, team->assists, team->betrayals, team->suicides);
	}
	text_append(&text, "],\n \"machines\": [");
	for (index = 0, other = 0; index < game->machine_count; index++)
	{
		struct title_results_machine const *machine = &game->machines[index];

		if (!machine->used)
			continue;
		text_append(&text, "%s{\"machine\": %d, \"host\": %s, \"initial_host\": %s, \"connected\": %s, \"bot\": %s}",
			other++ ? ", " : "", machine->index, machine->host ? "true" : "false", machine->initial_host ? "true" : "false",
			machine->connected ? "true" : "false", machine->bot ? "true" : "false");
	}
	/* the players */
	text_append(&text, "],\n \"players\": [");
	for (index = 0; index < game->player_count; index++)
	{
		struct title_results_player const *player = &game->players[index];
		int weapon;

		text_append(&text, "%s\n  {\"slot\": %d, \"name\": ", index ? "," : "", index);
		text_string(&text, player->name);
		text_append(&text, ", \"team\": %d, \"bot\": %s, \"quit\": %s, \"machine\": %d", player->team,
			player->bot ? "true" : "false", player->quit ? "true" : "false", player->machine);
		if (player->home[0])
		{
			text_append(&text, ", \"home\": ");
			text_string(&text, player->home);
		}
		if (player->color >= 0)
			text_append(&text, ", \"color\": %d", player->color);
		text_append(&text, ", \"place\": %d, \"score\": %ld, \"kills\": %ld, \"deaths\": %ld, \"assists\": %ld, \"betrayals\": %ld, "
			"\"suicides\": %ld, \"joined\": %ld, \"left\": %ld", player->place, player->score, player->kills, player->deaths,
			player->assists, player->betrayals, player->suicides, player->joined, player->left);
		text_counts(&text, "statistics", player->statistics, player->statistic_count);
		text_counts(&text, "medals", player->medals, player->medal_count);
		if (player->medal_slot_count > 0)
			text_counts(&text, "medal_slots", player->medal_slots, player->medal_slot_count);
		text_append(&text, ", \"weapons\": [");
		for (weapon = 0; weapon < player->weapon_count; weapon++)
		{
			struct title_results_weapon const *entry = &player->weapons[weapon];

			text_append(&text, "%s{\"weapon\": ", weapon ? ", " : "");
			text_string(&text, entry->key);
			text_append(&text, ", \"kills\": %u, \"deaths\": %u, \"betrayals\": %u, \"suicides\": %u, \"headshots\": %u, "
				"\"shots_fired\": %u, \"shots_hit\": %u", (unsigned)entry->kills, (unsigned)entry->deaths,
				(unsigned)entry->betrayals, (unsigned)entry->suicides, (unsigned)entry->headshots,
				(unsigned)entry->shots_fired, (unsigned)entry->shots_hit);
			if (entry->damage_type >= 0)
				text_append(&text, ", \"damage_type\": %d", entry->damage_type);
			text_append(&text, "}");
		}
		/* who they killed and who killed them, by slot */
		text_append(&text, "], \"versus\": {\"killed\": [");
		for (other = 0; other < game->player_count; other++)
			text_append(&text, "%s%u", other ? ", " : "", (unsigned)player->versus[other]);
		text_append(&text, "], \"killed_by\": [");
		for (other = 0; other < game->player_count; other++)
			text_append(&text, "%s%u", other ? ", " : "", (unsigned)game->players[other].versus[index]);
		text_append(&text, "]}}");
	}
	/* the events */
	text_append(&text, "],\n \"weapons\": [");
	for (index = 0; index < game->weapon_key_count; index++)
	{
		text_append(&text, "%s", index ? ", " : "");
		text_string(&text, game->weapon_keys[index]);
	}
	text_append(&text, "],\n \"events\": [");
	for (index = 0; index < game->event_count; index++)
	{
		struct title_results_event const *event = &game->events[index];

		text_append(&text, "%s\n  {\"t\": %.1f, ", index ? "," : "", (double)event->seconds);
		switch (event->kind)
		{
		case TITLE_RESULTS_EVENT_KILL:
			text_append(&text, "\"kind\": \"kill\", \"killer\": %d, \"victim\": %d, \"weapon\": %d", event->player, event->other,
				event->weapon);
			if (event->marks & TITLE_RESULTS_KILL_KILLER_POSITION)
			{
				text_append(&text, ", \"killer_pos\": ");
				text_position(&text, event->position);
			}
			if (event->marks & TITLE_RESULTS_KILL_VICTIM_POSITION)
			{
				text_append(&text, ", \"victim_pos\": ");
				text_position(&text, event->other_position);
			}
			if (event->marks & TITLE_RESULTS_KILL_HEADSHOT)
				text_append(&text, ", \"headshot\": true");
			if (event->marks & TITLE_RESULTS_KILL_BETRAYAL)
				text_append(&text, ", \"betrayal\": true");
			if (event->marks & TITLE_RESULTS_KILL_SUICIDE)
				text_append(&text, ", \"suicide\": true");
			break;
		case TITLE_RESULTS_EVENT_HOLDER:
		case TITLE_RESULTS_EVENT_FLAG_SCORE:
			text_append(&text, "\"kind\": \"%s\", \"player\": %d, \"objective\": \"%s\", \"pos\": ",
				event->kind == TITLE_RESULTS_EVENT_HOLDER ? "holder" : "flag_score", event->player,
				objective_name(event->objective));
			text_position(&text, event->position);
			break;
		default:
			text_append(&text, "\"kind\": \"other\"");
			break;
		}
		text_append(&text, "}");
	}
	text_append(&text, "]");
	/* the sampled positions, as the events batch's rows: [t, slot,
	x, y, z] */
	if (game->position_count > 0)
	{
		text_append(&text, ",\n \"positions\": [");
		for (index = 0; index < game->position_count; index++)
		{
			struct title_results_position const *row = &game->positions[index];
			int axis;

			text_append(&text, "%s[%.1f, %d", index ? (index % 8 ? ", " : ",\n  ") : "\n  ", (double)row->seconds,
				row->player);
			for (axis = 0; axis < 3; axis++)
				text_coordinate(&text, ", ", row->position[axis]);
			text_append(&text, "]");
		}
		text_append(&text, "]");
	}
	text_append(&text, ",\n \"limits\": {\"events\": %d, \"dropped\": %ld", TITLE_RESULTS_EVENTS, game->events_dropped);
	if (game->position_count > 0)
		text_append(&text, ", \"positions\": %d, \"positions_seconds\": %d, \"positions_dropped\": %ld",
			TITLE_RESULTS_POSITIONS, game->positions_seconds, game->positions_dropped);
	text_append(&text, "}}\n");
	if (text.failed)
	{
		free(text.data);
		return NULL;
	}
	if (length)
		*length = text.length;
	return text.data;
}
