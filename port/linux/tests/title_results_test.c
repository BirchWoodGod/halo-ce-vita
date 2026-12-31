/*
TITLE_RESULTS_TEST.C

A Halo 2 game's full results document (port/linux/game/halo2/
title_results.c), written from records made here and printed whole for
tools/test_title_results.py to read as JSON: a full game (every part of the
document), a name that needs escaping, a position that is not a number, a
game past its events' room, and a Halo 3 game's own members (its medal
slots, a weapon's damage reporting type, the VIP and juggernaut holders,
sampled positions, positions past their room thinned, and a verified
player's home network beside a bot without one).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../game/halo2/title_results.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct title_results_game game;

static void player(int slot, char const *name, int team, int bot, long kills, long deaths)
{
	struct title_results_player *entry = &game.players[slot];

	entry->used = 1;
	snprintf(entry->name, sizeof(entry->name), "%s", name);
	entry->team = team;
	entry->bot = bot;
	entry->machine = slot;
	entry->color = slot;
	entry->place = slot;
	entry->score = kills;
	entry->kills = kills;
	entry->deaths = deaths;
	entry->left = -1;
	title_results_count_add(entry->statistics, &entry->statistic_count, TITLE_RESULTS_STATISTICS, "kills", kills);
	title_results_count_add(entry->statistics, &entry->statistic_count, TITLE_RESULTS_STATISTICS, "games_played", 1);
	title_results_count_add(entry->statistics, &entry->statistic_count, TITLE_RESULTS_STATISTICS, "most_kills_in_a_row", 2);
	title_results_count_add(entry->statistics, &entry->statistic_count, TITLE_RESULTS_STATISTICS, "most_kills_in_a_row", 1);
	title_results_count_add(entry->medals, &entry->medal_count, TITLE_RESULTS_MEDALS, "multiple_kill_2", slot ? 0 : 2);
	game.player_count = slot + 1 > game.player_count ? slot + 1 : game.player_count;
}

static void print(char const *name)
{
	size_t length = 0;
	char *json = title_results_json(&game, &length);

	if (!json || strlen(json) != length)
	{
		printf("FAIL %s\n", name);
		return;
	}
	printf("case %s %s", name, json);
	/* (one line a case: the document's own newlines taken out) */
	free(json);
}

int main(void)
{
	struct title_results_event *event;
	struct title_results_weapon *weapon;
	int index;

	memset(&game, 0, sizeof(game));
	game.title = "halo2";
	snprintf(game.id, sizeof(game.id), "%s", "0123456789abcdef0123456789abcdef");
	snprintf(game.map, sizeof(game.map), "%s", "lockout");
	snprintf(game.scenario, sizeof(game.scenario), "%s", "scenarios\\multi\\lockout\\lockout");
	snprintf(game.gametype, sizeof(game.gametype), "%s", "Slayer");
	snprintf(game.playlist, sizeof(game.playlist), "%s", "slayer");
	snprintf(game.server_name, sizeof(game.server_name), "%s", "Halo 2 [D]");
	snprintf(game.build, sizeof(game.build), "%s", "0.9.3a");
	snprintf(game.platform, sizeof(game.platform), "%s", "linux-x64-server");
	snprintf(game.end_reason, sizeof(game.end_reason), "%s", "score");
	game.engine = 2;
	game.started = 1000;
	game.ended = 1300;
	game.bots = 1;
	game.settings[game.setting_count].value = 25;
	snprintf(game.settings[game.setting_count++].key, sizeof(game.settings[0].key), "%s", "score_to_win");
	game.machines[0].used = 1;
	game.machines[0].host = game.machines[0].initial_host = game.machines[0].connected = 1;
	game.machine_count = 1;
	player(0, "Walter \"W\" \\", -1, 0, 3, 1);
	player(1, "Bot 1", -1, 1, 1, 3);
	game.players[0].versus[1] = 3;
	game.players[1].versus[0] = 1;
	weapon = title_results_weapon_of(&game.players[0], "objects\\weapons\\rifle\\battle_rifle");
	weapon->kills = 3;
	weapon->headshots = 2;
	weapon->shots_fired = 36;
	weapon->shots_hit = 20;
	if (title_results_weapon_of(&game.players[0], "objects\\weapons\\rifle\\battle_rifle") != weapon)
		printf("FAIL weapon_again\n");
	event = title_results_event_add(&game);
	event->kind = TITLE_RESULTS_EVENT_KILL;
	event->seconds = 12.5f;
	event->player = 0;
	event->other = 1;
	event->weapon = title_results_weapon_key(&game, "objects\\weapons\\rifle\\battle_rifle");
	event->marks = TITLE_RESULTS_KILL_HEADSHOT | TITLE_RESULTS_KILL_KILLER_POSITION | TITLE_RESULTS_KILL_VICTIM_POSITION;
	event->position[0] = 1.0f;
	event->other_position[2] = -2.5f;
	event = title_results_event_add(&game);
	event->kind = TITLE_RESULTS_EVENT_HOLDER;
	event->player = 0;
	event->objective = TITLE_RESULTS_OBJECTIVE_HILL;
	{
		volatile float zero = 0.0f;

		event->position[0] = zero / zero;
	}
	print("full");
	printf("\n");
	/* a copy's own result: its players the second and a slot past the
	game's (left out) */
	{
		static int const local[] = { 1, 40 };
		size_t length = 0;
		char *json = title_results_own_json(&game, local, 2, &length);

		if (!json || strlen(json) != length)
			printf("FAIL own\n");
		else
			printf("case own %s\n", json);
		free(json);
	}
	/* past the room: the rest dropped and counted */
	for (index = game.event_count; index < TITLE_RESULTS_EVENTS + 5; index++)
	{
		event = title_results_event_add(&game);
		if (event)
			event->kind = TITLE_RESULTS_EVENT_FLAG_SCORE;
	}
	print("full_events");
	printf("\n");
	/* Halo 3's: the medal slots, a weapon's damage reporting type (one weapon
	without), the VIP's and the juggernaut's holder events */
	memset(&game, 0, sizeof(game));
	game.title = "halo3";
	snprintf(game.id, sizeof(game.id), "%s", "fedcba9876543210fedcba9876543210");
	snprintf(game.map, sizeof(game.map), "%s", "guardian");
	snprintf(game.gametype, sizeof(game.gametype), "%s", "VIP");
	player(0, "Spartan", 0, 0, 2, 0);
	title_results_count_add(game.players[0].medal_slots, &game.players[0].medal_slot_count, TITLE_RESULTS_MEDALS,
		"multiple_kill_2", 1);
	title_results_count_add(game.players[0].medal_slots, &game.players[0].medal_slot_count, TITLE_RESULTS_MEDALS,
		"sniper_kill", 2);
	snprintf(game.players[0].home, sizeof(game.players[0].home), "%s", "chupathingy.org");
	player(1, "Bot 1", 1, 1, 0, 2);
	weapon = title_results_weapon_of(&game.players[0], "h3\\sniper_rifle");
	weapon->kills = 2;
	weapon->damage_type = 14;
	weapon = title_results_weapon_of(&game.players[0], "globals");
	weapon->deaths = 1;
	event = title_results_event_add(&game);
	event->kind = TITLE_RESULTS_EVENT_HOLDER;
	event->player = 0;
	event->objective = TITLE_RESULTS_OBJECTIVE_VIP;
	event = title_results_event_add(&game);
	event->kind = TITLE_RESULTS_EVENT_HOLDER;
	event->player = 0;
	event->objective = TITLE_RESULTS_OBJECTIVE_JUGGERNAUT;
	/* (sampled positions: one not a number sent as 0) */
	game.positions_seconds = 2;
	{
		float where[3] = { 1.5f, -2.25f, 3.0f };
		volatile float zero = 0.0f;

		title_results_position_add(&game, 2.0f, 0, where);
		where[1] = zero / zero;
		title_results_position_add(&game, 4.0f, 0, where);
	}
	print("halo3");
	printf("\n");
	/* positions past the room: every other one of each player's dropped, the
	interval doubled, and each player still there to the end */
	memset(&game, 0, sizeof(game));
	game.title = "halo3";
	player(0, "Spartan", 0, 0, 0, 0);
	player(1, "Elite", 1, 1, 0, 0);
	game.positions_seconds = 2;
	for (index = 0; index < TITLE_RESULTS_POSITIONS + 2; index++)
	{
		float where[3] = { (float)index, 0.0f, 0.0f };

		title_results_position_add(&game, (float)(index / 2) * 2.0f, index % 2, where);
	}
	print("halo3_positions");
	printf("\n");
	return 0;
}
