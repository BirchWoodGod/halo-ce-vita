/*
CE_GAME_STATE_FUZZ.C

libFuzzer's entry for how our client reads a Custom Edition server's word
on the game (port/linux/src/ce_game_state.c), behind the payload reader
(ce_reader.c) as the game has it: each input one payload (its length field
set to match half the time, the compact motion half the time), each delta
read as a game type's state, statistics, the game's mode, a kill, an
action's result and a reload, and every number that comes out checked
against its range. Built by tools/test_host_fuzz.py (target
ce_game_state).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_game_state.h"
#include "../src/ce_reader.h"
#include "../src/ce_wire.h"

#include <stdint.h>
#include <string.h>

static void in_range(int value, int low, int high)
{
	if (value < low || value > high)
		__builtin_trap();
}

static void delta(void *context, const struct ce_delta *read)
{
	struct ce_game_type_state state;
	struct ce_player_statistics_read statistics;
	struct ce_unit_kill kill;
	struct ce_player_action_result result;
	struct ce_reload reload;
	struct ce_hud_message message;
	struct ce_hud_death death;
	int index;

	(void)context;
	if (ce_game_type_state_read(read, &state))
	{
		for (index = 0; index < CE_GAME_STATE_SLOTS; index++)
		{
			in_range(state.individual[index], -CE_GAME_STATE_SCORE, CE_GAME_STATE_SCORE);
			in_range(state.team[index], -CE_GAME_STATE_SCORE, CE_GAME_STATE_SCORE);
			in_range(state.ball_owner[index], 0, CE_GAME_STATE_SLOTS);
			in_range(state.first_flag[index], -1, 31);
			/* (times: seconds, never negative) */
			if (state.type == CE_GAME_STATE_ODDBALL || state.type == CE_GAME_STATE_KING)
			{
				in_range(state.individual[index], 0, CE_GAME_STATE_SECONDS);
				in_range(state.team[index], 0, CE_GAME_STATE_SECONDS);
			}
			if (state.type == CE_GAME_STATE_RACE)
				in_range(state.team[index], 0, CE_GAME_STATE_SCORE);
		}
		in_range(state.ctf_scores[0], -CE_GAME_STATE_SCORE, CE_GAME_STATE_SCORE);
		in_range(state.ctf_scores[1], -CE_GAME_STATE_SCORE, CE_GAME_STATE_SCORE);
		in_range(state.swap_timer, 0, CE_GAME_STATE_SECONDS * 30);
		in_range(state.team_with_flag, -1, 1);
		in_range(state.hill, -1, CE_GAME_STATE_SLOTS - 1);
		in_range(state.rally_flag, -1, 31);
	}
	if (ce_player_statistics_read(read, &statistics))
	{
		in_range(statistics.number, 0, CE_GAME_STATE_PLAYERS - 1);
		for (index = 0; index < 4; index++)
		{
			in_range(statistics.kills[index], 0, 65535);
			in_range(statistics.assists[index], 0, 65535);
		}
		for (index = 0; index < 3; index++)
			in_range(statistics.game_specific[index], 0, 65535);
		in_range(statistics.betrayals, 0, 65535);
		in_range(statistics.deaths, 0, 65535);
		in_range(statistics.suicides, 0, 65535);
		in_range(statistics.special, -1, CE_GAME_STATE_PLAYERS - 1);
		if (!(statistics.speed >= 0.0f && statistics.speed <= 10.0f))
			__builtin_trap();
	}
	in_range(ce_game_mode_read(read), -1, CE_GAME_STATE_LAST_MODE);
	if (ce_unit_kill_read(read, &kill))
	{
		in_range(kill.unit, 1, CE_GAME_STATE_OBJECTS - 1);
		in_range(kill.respawn_ticks, -1, CE_GAME_STATE_RESPAWN_TICKS);
	}
	if (ce_action_result_read(read, &result))
	{
		in_range(result.number, 0, CE_GAME_STATE_PLAYERS - 1);
		in_range(result.result, 0, CE_GAME_STATE_ACTION_RESULTS - 1);
		in_range(result.object, 0, CE_GAME_STATE_OBJECTS - 1);
		in_range(result.seat, -1, CE_GAME_STATE_SEATS - 1);
		in_range(result.dropped, 0, CE_GAME_STATE_OBJECTS - 1);
	}
	if (ce_hud_message_read(read, &message))
	{
		in_range(message.number, 0, CE_GAME_STATE_PLAYERS - 1);
		in_range(message.message, 0, CE_GAME_STATE_HUD_MESSAGES - 1);
		if ((message.handle && !(message.handle >> 16)) || message.handle == 0xffffffffu)
			__builtin_trap();
		if (ce_hud_death_of(&message, &death))
		{
			in_range(death.kind, CE_HUD_DEATH_DIED, CE_HUD_DEATH_KILLED);
			/* (a kill names its other player) */
			if ((death.kind == CE_HUD_DEATH_KILLED_BY || death.kind == CE_HUD_DEATH_KILLED) != (death.handle != 0))
				__builtin_trap();
		}
	}
	if (ce_reload_read(read, &reload))
	{
		in_range(reload.weapon, 1, CE_GAME_STATE_OBJECTS - 1);
		in_range(reload.magazine, 0, 1);
		in_range(reload.total, 0, 65535);
		in_range(reload.loaded, 0, 65535);
	}
}

static void postgame_mode(void *context, unsigned int mode)
{
	(void)context;
	in_range(ce_game_mode_value(mode), -1, CE_GAME_STATE_LAST_MODE);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char payload[CE_PACKET_SIZE];
	struct ce_reader_visitor visitor;
	int length = size > CE_PACKET_SIZE ? CE_PACKET_SIZE : (int)size;

	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = delta;
	visitor.postgame_mode = postgame_mode;
	if (!length)
		return 0;
	/* (the compact motion half the time) */
	visitor.compact = data[0] >> 1 & 1;
	memcpy(payload, data, (size_t)length);
	if (data[0] & 1 && length >= 2)
	{
		payload[0] = (unsigned char)length;
		payload[1] = (unsigned char)((payload[1] & 0xf8) | ((length >> 8) & 7));
	}
	ce_read_server_payload(payload, length, &visitor, NULL);
	return 0;
}
