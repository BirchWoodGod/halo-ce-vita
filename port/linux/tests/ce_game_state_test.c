/*
CE_GAME_STATE_TEST.C

Tests of how our client reads a Custom Edition server's word on the game
(port/linux/src/ce_game_state.c): scores, game type states, statistics,
the game's end, kills and action results written by our own dedicated
server's writers (port/common/server/host/ce_messages.c) read back; reloads, which
our server doesn't send, made by hand; and fields made hostile by hand
refused, left out or put in range. Run by tools/test_ce_client.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_game_state.h"
#include "../src/ce_reader.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static struct ce_delta deltas[8];
static int delta_count;

static void keep(void *context, const struct ce_delta *delta)
{
	(void)context;
	if (delta_count < 8)
		deltas[delta_count++] = *delta;
}

/* the payload's deltas, read as our client reads them */
static void read_back(struct ce_payload *payload, unsigned char *out)
{
	struct ce_reader_visitor visitor;
	int length = ce_payload_end(payload);

	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = keep;
	delta_count = 0;
	CHECK(ce_read_server_payload(out, length, &visitor, NULL) >= 0);
}

static unsigned int mode_seen;
static int modes_count;

static void mode_of(void *context, unsigned int mode)
{
	(void)context;
	mode_seen = mode;
	modes_count++;
}

static void read_mode(struct ce_payload *payload, unsigned char *out)
{
	struct ce_reader_visitor visitor;
	int length = ce_payload_end(payload);

	memset(&visitor, 0, sizeof(visitor));
	visitor.postgame_mode = mode_of;
	modes_count = 0;
	CHECK(ce_read_server_payload(out, length, &visitor, NULL) >= 0);
}

static void put_word(struct ce_delta *delta, int field, int index, unsigned int value)
{
	delta->word[delta->field[field].first + index] = value;
}

/* a delta of one-number fields, made by hand */
static void make(struct ce_delta *delta, int type, const unsigned int *values, int count)
{
	int index;

	memset(delta, 0, sizeof(*delta));
	delta->type = type;
	delta->entries = 1;
	delta->fields = count;
	for (index = 0; index < count; index++)
	{
		delta->field[index].form = CE_FORM_WHOLE;
		delta->field[index].first = (unsigned short)index;
		delta->field[index].count = 1;
		delta->word[index] = values[index];
	}
	delta->words = count;
}

static void test_slayer(void)
{
	unsigned char out[512];
	struct ce_payload payload;
	struct ce_game_type_state read;
	int players[16], teams[16], index;

	for (index = 0; index < 16; index++)
	{
		players[index] = index;
		teams[index] = 100 + index;
	}
	players[3] = -2;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_slayer_scores(&payload, players, teams);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_GAME_STATE_SLAYER);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1);
	CHECK(read.have_individual && read.have_team && read.individual[5] == 5 && read.individual[3] == -2 &&
		read.team[15] == 115);
	/* (a score past the most either way: the most) */
	put_word(&deltas[0], 0, 1, 0x7fffffffu);
	put_word(&deltas[0], 1, 2, 0x80000000u);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1 && read.individual[1] == CE_GAME_STATE_SCORE &&
		read.team[2] == -CE_GAME_STATE_SCORE);
}

static void test_ctf(void)
{
	unsigned char out[128];
	struct ce_payload payload;
	struct ce_game_type_state read;
	int scores[2] = { 2, 1 };

	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_ctf_update(&payload, 600, scores, 1);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_GAME_STATE_CTF);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1);
	CHECK(read.have_ctf_scores && read.ctf_scores[0] == 2 && read.ctf_scores[1] == 1);
	CHECK(read.have_swap_timer && read.swap_timer == 600 && read.have_team_with_flag && read.team_with_flag == 1);
	/* (a team past the two: none; a timer past a day: a day) */
	put_word(&deltas[0], 2, 0, 7);
	put_word(&deltas[0], 0, 0, 0xffffffffu);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1 && !read.have_team_with_flag && read.team_with_flag == -1 &&
		read.swap_timer == CE_GAME_STATE_SECONDS * 30);
}

static void test_oddball_king_race(void)
{
	unsigned char out[1024];
	struct ce_payload payload;
	struct ce_game_type_state read;
	unsigned int values[64];
	int index;

	/* (Oddball: seconds by slot and by team, each slot's ball plus one) */
	memset(values, 0, sizeof(values));
	values[2] = 40;
	values[16 + 1] = 90;
	values[32 + 2] = 1;
	values[32 + 5] = 99;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_game_type_update(&payload, CE_GAME_STATE_ODDBALL, values, 48);
	read_back(&payload, out);
	CHECK(delta_count == 1 && ce_game_type_state_read(&deltas[0], &read) == 1);
	CHECK(read.have_individual && read.individual[2] == 40 && read.have_team && read.team[1] == 90);
	CHECK(read.have_ball_owners && read.ball_owner[2] == 1 && read.ball_owner[5] == 0);
	/* (a time past a day: a day) */
	put_word(&deltas[0], 0, 0, 0xfffffff0u);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1 && read.individual[0] == CE_GAME_STATE_SECONDS);
	/* (King: seconds by team and the hill) */
	memset(values, 0, sizeof(values));
	values[0] = 30;
	values[16] = 3;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_game_type_update(&payload, CE_GAME_STATE_KING, values, 17);
	read_back(&payload, out);
	CHECK(delta_count == 1 && ce_game_type_state_read(&deltas[0], &read) == 1);
	CHECK(read.have_team && read.team[0] == 30 && read.hill == 3);
	put_word(&deltas[0], 1, 0, 40);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1 && read.hill == -1);
	/* (Race: laps by team, each slot's first flag and lap's flags, the
	lap's value and the rally flag) */
	memset(values, 0, sizeof(values));
	values[0] = 2;
	for (index = 0; index < 16; index++)
		values[16 + index] = 0xffffffffu;
	values[16 + 4] = 1;
	values[32 + 4] = 0x5;
	values[48] = 0x7;
	values[49] = 2;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_game_type_update(&payload, CE_GAME_STATE_RACE, values, 50);
	read_back(&payload, out);
	CHECK(delta_count == 1 && ce_game_type_state_read(&deltas[0], &read) == 1);
	CHECK(read.have_team && read.team[0] == 2 && read.have_race && read.first_flag[4] == 1 &&
		read.first_flag[0] == -1 && read.lap_flags[4] == 5 && read.lap_completed == 7 && read.rally_flag == 2);
	/* (negative laps: none) */
	put_word(&deltas[0], 0, 1, 0xffffff00u);
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 1 && read.team[1] == 0);
	/* (not a game type's state) */
	deltas[0].type = CE_GAME_STATE_STATISTICS;
	CHECK(ce_game_type_state_read(&deltas[0], &read) == 0);
}

static void test_statistics(void)
{
	unsigned char out[256];
	struct ce_payload payload;
	struct ce_player_statistics statistics;
	struct ce_player_statistics_read read;

	memset(&statistics, 0, sizeof(statistics));
	statistics.kills[0] = 7;
	statistics.assists[1] = 2;
	statistics.betrayals = 1;
	statistics.deaths = 4;
	statistics.suicides = 1;
	statistics.game_specific[2] = 3;
	statistics.multiplayer_special = 5;
	statistics.speed_multiplier = 1.5f;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_player_statistics(&payload, 9, &statistics);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_GAME_STATE_STATISTICS);
	CHECK(ce_player_statistics_read(&deltas[0], &read) == 1);
	CHECK(read.number == 9 && read.kills[0] == 7 && read.assists[1] == 2 && read.betrayals == 1 && read.deaths == 4 &&
		read.suicides == 1 && read.game_specific[2] == 3 && read.special == 5);
	CHECK(read.have_speed && fabsf(read.speed - 1.5f) < 0.001f);
	/* (a speed not a number, or past 10: 1; a special past 31 (none on the
	wire is -1): none) */
	{
		float bad = NAN;
		unsigned int word;

		memcpy(&word, &bad, sizeof(word));
		put_word(&deltas[0], 17, 0, word);
		put_word(&deltas[0], 15, 0, 0xffffffffu);
		CHECK(ce_player_statistics_read(&deltas[0], &read) == 1 && read.speed == 1.0f && read.special == -1);
		bad = 1e30f;
		memcpy(&word, &bad, sizeof(word));
		put_word(&deltas[0], 17, 0, word);
		CHECK(ce_player_statistics_read(&deltas[0], &read) == 1 && read.speed == 1.0f);
	}
	put_word(&deltas[0], 0, 0, 32);
	CHECK(ce_player_statistics_read(&deltas[0], &read) == 0);
}

static void test_mode_and_kill(void)
{
	unsigned char out[128];
	struct ce_payload payload;
	struct ce_unit_kill kill;
	int mode;

	/* (the reader gives a whole mode delta to its own callback) */
	for (mode = 0; mode <= 3; mode++)
	{
		ce_payload_begin(&payload, out, sizeof(out));
		ce_payload_put_postgame_mode(&payload, mode);
		read_mode(&payload, out);
		CHECK(modes_count == 1 && ce_game_mode_value(mode_seen) == mode);
	}
	CHECK(ce_game_mode_value(4) == -1 && ce_game_mode_value(0xffffffffu) == -1);
	/* (and one read field by field) */
	{
		struct ce_delta delta;
		unsigned int value = 2;

		make(&delta, CE_GAME_STATE_MODE, &value, 1);
		CHECK(ce_game_mode_read(&delta) == 2);
		value = 9;
		make(&delta, CE_GAME_STATE_MODE, &value, 1);
		CHECK(ce_game_mode_read(&delta) == -1);
		make(&delta, CE_GAME_STATE_KING, &value, 1);
		CHECK(ce_game_mode_read(&delta) == -1);
	}
	/* (a unit killed, and its player's wait) */
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_unit_killed(&payload, 33, 150);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_GAME_STATE_UNIT_KILL);
	CHECK(ce_unit_kill_read(&deltas[0], &kill) == 1 && kill.unit == 33 && kill.respawn_ticks == 150);
	/* (a wait past ten minutes: ten; one negative: not had; no unit:
	refused) */
	put_word(&deltas[0], 11, 0, 0x7fffffffu);
	CHECK(ce_unit_kill_read(&deltas[0], &kill) == 1 && kill.respawn_ticks == CE_GAME_STATE_RESPAWN_TICKS);
	put_word(&deltas[0], 11, 0, 0xffffffffu);
	CHECK(ce_unit_kill_read(&deltas[0], &kill) == 1 && kill.respawn_ticks == -1);
	put_word(&deltas[0], 0, 0, 0);
	CHECK(ce_unit_kill_read(&deltas[0], &kill) == 0);
}

static void test_hud_messages(void)
{
	unsigned char out[128];
	struct ce_payload payload;
	struct ce_hud_message read;
	struct ce_hud_death death;
	struct ce_delta hostile;
	unsigned int message;

	/* (killed by a player: the killer's handle, as our server writes it) */
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_hud_message(&payload, 2, CE_HUD_KILLED_BY_PLAYER, 0xe8a40001u);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_GAME_STATE_HUD_MESSAGE);
	CHECK(ce_hud_message_read(&deltas[0], &read) == 1 && read.number == 2 && read.message == CE_HUD_KILLED_BY_PLAYER &&
		read.handle == 0xe8a40001u);
	CHECK(ce_hud_death_of(&read, &death) == 1 && death.kind == CE_HUD_DEATH_KILLED_BY &&
		death.handle == 0xe8a40001u && !death.friendly_fire && !death.by_vehicle);
	/* (each of the game's messages that tell a death) */
	read.handle = 0xe8a40001u;
	for (message = 0; message < 32; message++)
	{
		int expected;

		read.message = (int)message;
		expected = message == 1 || message == 2 || message == 3 ? CE_HUD_DEATH_DIED :
			message == 4 || message == 5 ? CE_HUD_DEATH_KILLED_BY :
			message == 6 ? CE_HUD_DEATH_SELF :
			message >= 7 && message <= 19 ? CE_HUD_DEATH_KILLED : CE_HUD_DEATH_NONE;
		CHECK(ce_hud_death_of(&read, &death) == (expected != CE_HUD_DEATH_NONE) && death.kind == expected);
		CHECK(death.friendly_fire == (message == 5 || message == 13));
		CHECK(death.by_vehicle == (message == 3));
		CHECK(death.handle == (expected == CE_HUD_DEATH_KILLED_BY || expected == CE_HUD_DEATH_KILLED ?
			0xe8a40001u : 0));
	}
	/* (a kill that names no player: none) */
	read.handle = 0;
	read.message = CE_HUD_KILLED_BY_PLAYER;
	CHECK(ce_hud_death_of(&read, &death) == 0);
	read.message = CE_HUD_KILLED_ENEMY;
	CHECK(ce_hud_death_of(&read, &death) == 0);
	read.message = CE_HUD_KILLED_BY_SELF;
	CHECK(ce_hud_death_of(&read, &death) == 1 && death.kind == CE_HUD_DEATH_SELF);
	/* (a plain number or none where a handle goes: no handle) */
	hostile = deltas[0];
	put_word(&hostile, 2, 0, 5);
	CHECK(ce_hud_message_read(&hostile, &read) == 1 && read.handle == 0);
	put_word(&hostile, 2, 0, 0xffffffffu);
	CHECK(ce_hud_message_read(&hostile, &read) == 1 && read.handle == 0);
	/* (a message past the most, a player past 31, another delta: refused) */
	hostile = deltas[0];
	put_word(&hostile, 1, 0, CE_GAME_STATE_HUD_MESSAGES);
	CHECK(ce_hud_message_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 0, 0, 32);
	CHECK(ce_hud_message_read(&hostile, &read) == 0);
	hostile = deltas[0];
	hostile.type = CE_GAME_STATE_UNIT_KILL;
	CHECK(ce_hud_message_read(&hostile, &read) == 0);
}

static void test_action_results(void)
{
	unsigned char out[128];
	struct ce_payload payload;
	struct ce_action_result result;
	struct ce_player_action_result read;

	memset(&result, 0, sizeof(result));
	result.player = 4;
	result.weapon_pickup = 1;
	result.object = 77;
	result.result = 6;
	result.seat = 0xffff;
	result.dropped = 12;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_action_result(&payload, &result);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_GAME_STATE_ACTION_RESULT);
	CHECK(ce_action_result_read(&deltas[0], &read) == 1 && read.number == 4 && read.result == 6 && read.object == 77 &&
		read.seat == -1 && read.dropped == 12);
	/* (a seat) */
	put_word(&deltas[0], 4, 0, 2);
	CHECK(ce_action_result_read(&deltas[0], &read) == 1 && read.seat == 2);
	/* (a result the game doesn't have: refused) */
	put_word(&deltas[0], 3, 0, 12);
	CHECK(ce_action_result_read(&deltas[0], &read) == 0);
	put_word(&deltas[0], 3, 0, 0xffff);
	CHECK(ce_action_result_read(&deltas[0], &read) == 0);
}

static void test_reloads(void)
{
	struct ce_delta delta;
	struct ce_reload read;
	unsigned int start[4] = { 50, 0, 120, 4 }, pickup[3] = { 50, 1, 30 };

	make(&delta, CE_GAME_STATE_RELOAD_START, start, 4);
	CHECK(ce_reload_read(&delta, &read) == 1 && read.weapon == 50 && read.magazine == 0 && read.total == 120 &&
		read.have_loaded && read.loaded == 4);
	make(&delta, CE_GAME_STATE_RELOAD_PICKUP, pickup, 3);
	CHECK(ce_reload_read(&delta, &read) == 1 && read.magazine == 1 && read.total == 30 && !read.have_loaded);
	/* (a magazine past the second, no weapon, a number past 16 bits) */
	start[1] = 2;
	make(&delta, CE_GAME_STATE_RELOAD_FINISH, start, 4);
	CHECK(ce_reload_read(&delta, &read) == 0);
	start[1] = 0;
	start[0] = 0;
	make(&delta, CE_GAME_STATE_RELOAD_CANCEL, start, 4);
	CHECK(ce_reload_read(&delta, &read) == 0);
	start[0] = 600;
	make(&delta, CE_GAME_STATE_RELOAD_CANCEL, start, 4);
	CHECK(ce_reload_read(&delta, &read) == 0);
	start[0] = 50;
	start[2] = 0x12345678u;
	make(&delta, CE_GAME_STATE_RELOAD_CANCEL, start, 4);
	CHECK(ce_reload_read(&delta, &read) == 1 && read.total == 0x5678);
	/* (not a reload) */
	make(&delta, 42, start, 4);
	CHECK(ce_reload_read(&delta, &read) == 0);
}

int main(void)
{
	test_slayer();
	test_ctf();
	test_oddball_king_race();
	test_statistics();
	test_mode_and_kill();
	test_hud_messages();
	test_action_results();
	test_reloads();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
