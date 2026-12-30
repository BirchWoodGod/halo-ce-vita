/*
SECOND_SCREEN.C

A dual-screen handheld's second screen (the AYN Thor's bottom panel, the
Retroid Pocket Duo's, the AYANEO Pocket DS's, Retroid's add-on), or any
display Android offers for a presentation: the app draws it
(port/android/app: SecondScreen.java), this hands it what the game knows,
five times a second, as display.second_screen says:

- "tracker": the motion tracker, larger. Only what the HUD's tracker has
  (motion_sensor_port_blips): no enemy it doesn't show.
- "scoreboard": the players, their teams, scores, kills and deaths.
- "map": the map's overhead picture with its spawns and objectives (the
  site's, cached by the app), this player and the teammates on it. Never
  an enemy.
- "chat": the chat's last lines.

As lines of text, one thing each:
	mode <tracker|scoreboard|map|chat>
	game <halo|halo2|halo3>
	map <name>
	self <x> <y> <facing> <team>
	range <tracker's range>
	blip <0 friend|1 enemy|2 friendly vehicle|3 enemy vehicle|4 objective> <x> <y>
	mate <x> <y>
	teams <red> <blue>
	player <team> <score> <kills> <deaths> <1 this machine's|0> <name>
	chat <line>
x and y are world units (a blip's from the player's eye). "off" sends
nothing; nor does a phone with one screen (the app says it has none).

Android's 64-bit app only: called from the frame's end
(android64_handheld.c), on the game's thread.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_ANDROID) && defined(HALO_64BIT)

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/motion_sensor.h"
#include "main/main.h"
#include "memory/data.h"
#include "units/units.h"
#include "chat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* the platform layer's */
const char *config_string(const char *name);
unsigned long config_changes(void);
#ifdef HALO_HALO2
boolean halo2_mode_active(void);
boolean halo3_mode_active(void);
#endif

/* the snapshot's text for the app (android64_handheld.c hands it on) */
int second_screen_snapshot(char *text, int size);

enum
{
	SNAPSHOT_BLIPS = 32,
	SNAPSHOT_CHAT_LINES = 8,
};

/* one line onto the text; the text's length */
static int add(char *text, int size, int used, const char *format, ...) __attribute__((format(printf, 4, 5)));

static int add(char *text, int size, int used, const char *format, ...)
{
	va_list arguments;
	int written;

	if (used >= size - 1)
		return used;
	va_start(arguments, format);
	written = vsnprintf(text + used, (size_t)(size - used), format, arguments);
	va_end(arguments);
	if (written < 0)
		return used;
	used += written;
	return used < size ? used : size - 1;
}

/* the game's UCS-2 name as UTF-8, with no line breaks */
static void name_text(const wchar_t *name, int length, char *out, int size)
{
	int used = 0, index;

	for (index = 0; index < length && name[index] && used < size - 4; index++)
	{
		unsigned long code = (unsigned short)name[index];

		if (code < 0x20)
			code = ' ';
		if (code < 0x80)
			out[used++] = (char)code;
		else if (code < 0x800)
		{
			out[used++] = (char)(0xC0 | (code >> 6));
			out[used++] = (char)(0x80 | (code & 0x3F));
		}
		else
		{
			out[used++] = (char)(0xE0 | (code >> 12));
			out[used++] = (char)(0x80 | ((code >> 6) & 0x3F));
			out[used++] = (char)(0x80 | (code & 0x3F));
		}
	}
	out[used] = 0;
}

/* the map's own name, the last part of its path, in lower case */
static void map_name(char *out, int size)
{
	/* (the map loaded, as the stats log has it: main_get_map_name() is the
	campaign's, a10 in a multiplayer game) */
	const char *path = cache_file_loaded_map_name();
	const char *part = path;
	int used = 0;

	out[0] = 0;
	if (!path)
		return;
	for (; *path; path++)
	{
		if (*path == '\\' || *path == '/')
			part = path + 1;
	}
	for (; *part && used < size - 1; part++)
	{
		char letter = *part;

		out[used++] = letter >= 'A' && letter <= 'Z' ? (char)(letter - 'A' + 'a') : letter;
	}
	out[used] = 0;
}

int second_screen_snapshot(char *text, int size)
{
	const char *mode = config_string("display.second_screen");
	long player_index;
	struct player_datum *self;
	char name[64];
	int used = 0;

	if (!mode || !strcmp(mode, "off"))
		return 0;
	used = add(text, size, used, "mode %s\n", mode);
#ifdef HALO_HALO2
	used = add(text, size, used, "game %s\n", halo3_mode_active() ? "halo3" : halo2_mode_active() ? "halo2" : "halo");
#else
	used = add(text, size, used, "game halo\n");
#endif
	map_name(name, sizeof(name));
	used = add(text, size, used, "map %s\n", name);
	/* (the frames before the game's globals are made: the start's own
	drawing, before game_initialize) */
	if (!players_globals || !player_data || !game_in_progress())
		return used;
	player_index = local_player_get_player_index(0);
	self = player_index != NONE ? player_get(player_index) : NULL;
	if (self && self->unit_index != NONE)
	{
		real_point3d eye;
		char types[SNAPSHOT_BLIPS];
		real_point2d offsets[SNAPSHOT_BLIPS];
		real yaw, range;
		short count, index;

		unit_get_camera_position(self->unit_index, &eye);
		count = motion_sensor_port_blips(0, SNAPSHOT_BLIPS, types, offsets, &yaw, &range);
		used = add(text, size, used, "self %.2f %.2f %.3f %ld\n", (double)eye.x, (double)eye.y, (double)yaw,
			(long)self->team_index);
		used = add(text, size, used, "range %.1f\n", (double)range);
		if (!strcmp(mode, "tracker"))
		{
			for (index = 0; index < count; index++)
				used = add(text, size, used, "blip %d %.2f %.2f\n", types[index], (double)offsets[index].x,
					(double)offsets[index].y);
		}
		else if (!strcmp(mode, "map"))
		{
			/* (the objectives the tracker points at, and the teammates in a
			team game: never an enemy) */
			for (index = 0; index < count; index++)
			{
				if (types[index] == 4)
					used = add(text, size, used, "blip 4 %.2f %.2f\n", (double)offsets[index].x,
						(double)offsets[index].y);
			}
			if (game_engine && game_engine_has_teams())
			{
				struct data_iterator iterator;
				struct player_datum *player;

				data_iterator_new(&iterator, player_data);
				while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
				{
					real_point3d where;

					if (player == self || player->team_index != self->team_index || player->unit_index == NONE)
						continue;
					unit_get_camera_position(player->unit_index, &where);
					used = add(text, size, used, "mate %.2f %.2f\n", (double)where.x, (double)where.y);
				}
			}
		}
	}
	if (!strcmp(mode, "scoreboard") && game_engine)
	{
		struct data_iterator iterator;
		struct player_datum *player;

		if (game_engine_has_teams())
			used = add(text, size, used, "teams %ld %ld\n", game_engine_get_team_score(0),
				game_engine_get_team_score(1));
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			name_text(player->name, NUMBEROF(player->name), name, sizeof(name));
			used = add(text, size, used, "player %ld %ld %d %d %d %s\n", (long)player->team_index,
				game_engine->get_player_score(iterator.datum_index, FALSE), (int)player->statistics.kills[0],
				(int)player->statistics.deaths, player->local_player_index != NONE ? 1 : 0, name);
		}
	}
	if (!strcmp(mode, "chat"))
	{
		char lines[SNAPSHOT_CHAT_LINES][160];
		int count = chat_recent_lines(lines, SNAPSHOT_CHAT_LINES), index;

		for (index = 0; index < count; index++)
		{
			char *end;

			for (end = lines[index]; *end; end++)
			{
				if (*end == '\n' || *end == '\r')
					*end = ' ';
			}
			used = add(text, size, used, "chat %s\n", lines[index]);
		}
	}
	return used;
}

#endif
