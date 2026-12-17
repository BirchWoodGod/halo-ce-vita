/*
CE_GAME_STATE.C

A Custom Edition server's word on the game, as plain numbers in range
(ce_game_state.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_game_state.h"

#include <math.h>
#include <string.h>

/* ---------- fields */

static int word_of(const struct ce_delta *delta, int field, unsigned int *out)
{
	int count;
	const unsigned int *value = ce_delta_value(delta, field, &count);

	if (!value || count != 1)
		return 0;
	*out = *value;
	return 1;
}

/* an array field of count numbers (16 or 2), or NULL */
static const unsigned int *array_of(const struct ce_delta *delta, int field, int count)
{
	int had;
	const unsigned int *values = ce_delta_value(delta, field, &had);

	return values && had == count ? values : NULL;
}

/* a 32-bit number as signed, within the most either way */
static int score_of(unsigned int value)
{
	int score = (int)value;

	return score > CE_GAME_STATE_SCORE ? CE_GAME_STATE_SCORE : score < -CE_GAME_STATE_SCORE ? -CE_GAME_STATE_SCORE :
		score;
}

/* a time in seconds, 0 to a day */
static int seconds_of(unsigned int value)
{
	return value > CE_GAME_STATE_SECONDS ? CE_GAME_STATE_SECONDS : (int)value;
}

static int scores_of(const struct ce_delta *delta, int field, int out[CE_GAME_STATE_SLOTS], int seconds)
{
	const unsigned int *values = array_of(delta, field, CE_GAME_STATE_SLOTS);
	int index;

	if (!values)
		return 0;
	for (index = 0; index < CE_GAME_STATE_SLOTS; index++)
		out[index] = seconds ? seconds_of(values[index]) : score_of(values[index]);
	return 1;
}

/* an object number field: 1 to 511, or 0 */
static int number_of(const struct ce_delta *delta, int field)
{
	unsigned int number;

	return word_of(delta, field, &number) && number > 0 && number < CE_GAME_STATE_OBJECTS ? (int)number : 0;
}

/* a 16-bit count */
static int count_of(const struct ce_delta *delta, int field)
{
	unsigned int value;

	return word_of(delta, field, &value) ? (int)(value & 0xffff) : 0;
}

/* a flag's number (0 to 31) or -1 */
static int flag_of(unsigned int value)
{
	return value < 32 ? (int)value : -1;
}

/* ---------- public code */

int ce_game_type_state_read(const struct ce_delta *delta, struct ce_game_type_state *out)
{
	unsigned int value;
	int index;

	memset(out, 0, sizeof(*out));
	out->type = delta->type;
	out->team_with_flag = -1;
	out->hill = -1;
	out->rally_flag = -1;
	for (index = 0; index < CE_GAME_STATE_SLOTS; index++)
		out->first_flag[index] = -1;
	switch (delta->type)
	{
	case CE_GAME_STATE_SLAYER:
		/* (individual_score, team_score) */
		out->have_individual = scores_of(delta, 0, out->individual, 0);
		out->have_team = scores_of(delta, 1, out->team, 0);
		return 1;
	case CE_GAME_STATE_CTF:
	{
		/* (flag_swap_timer, score, team_with_flag) */
		const unsigned int *scores = array_of(delta, 1, 2);

		if ((out->have_swap_timer = word_of(delta, 0, &value)) != 0)
			out->swap_timer = value > (unsigned int)CE_GAME_STATE_SECONDS * 30 ? CE_GAME_STATE_SECONDS * 30 : (int)value;
		if (scores)
		{
			out->have_ctf_scores = 1;
			out->ctf_scores[0] = score_of(scores[0]);
			out->ctf_scores[1] = score_of(scores[1]);
		}
		if (word_of(delta, 2, &value) && value < 2)
		{
			out->have_team_with_flag = 1;
			out->team_with_flag = (int)value;
		}
		return 1;
	}
	case CE_GAME_STATE_ODDBALL:
	{
		/* (individual_score, team_score, current_ball_owner: seconds, and
		each slot's ball plus one) */
		const unsigned int *owners = array_of(delta, 2, CE_GAME_STATE_SLOTS);

		out->have_individual = scores_of(delta, 0, out->individual, 1);
		out->have_team = scores_of(delta, 1, out->team, 1);
		if (owners)
		{
			out->have_ball_owners = 1;
			for (index = 0; index < CE_GAME_STATE_SLOTS; index++)
				out->ball_owner[index] = owners[index] <= CE_GAME_STATE_SLOTS ? (int)owners[index] : 0;
		}
		return 1;
	}
	case CE_GAME_STATE_KING:
		/* (score: seconds by team; hill_id) */
		out->have_team = scores_of(delta, 0, out->team, 1);
		if (word_of(delta, 1, &value) && value < CE_GAME_STATE_SLOTS)
			out->hill = (int)value;
		return 1;
	case CE_GAME_STATE_RACE:
	{
		/* (team_laps, first_flag, lap_bit_vector, lap_completed_value,
		rally_flag) */
		const unsigned int *first = array_of(delta, 1, CE_GAME_STATE_SLOTS);
		const unsigned int *laps = array_of(delta, 2, CE_GAME_STATE_SLOTS);

		if (scores_of(delta, 0, out->team, 0))
		{
			out->have_team = 1;
			for (index = 0; index < CE_GAME_STATE_SLOTS; index++)
				out->team[index] = out->team[index] < 0 ? 0 : out->team[index];
		}
		if (first && laps && word_of(delta, 3, &out->lap_completed))
		{
			out->have_race = 1;
			for (index = 0; index < CE_GAME_STATE_SLOTS; index++)
			{
				out->first_flag[index] = flag_of(first[index]);
				out->lap_flags[index] = laps[index];
			}
			out->rally_flag = word_of(delta, 4, &value) ? flag_of(value) : -1;
		}
		return 1;
	}
	}
	return 0;
}

int ce_player_statistics_read(const struct ce_delta *delta, struct ce_player_statistics_read *out)
{
	unsigned int number, value;
	int index;

	memset(out, 0, sizeof(*out));
	out->special = -1;
	out->speed = 1.0f;
	if (delta->type != CE_GAME_STATE_STATISTICS || !word_of(delta, 0, &number) || number >= CE_GAME_STATE_PLAYERS)
		return 0;
	out->number = (int)number;
	for (index = 0; index < 4; index++)
	{
		out->kills[index] = count_of(delta, 1 + index);
		out->assists[index] = count_of(delta, 5 + index);
	}
	out->betrayals = count_of(delta, 9);
	out->deaths = count_of(delta, 10);
	out->suicides = count_of(delta, 11);
	for (index = 0; index < 3; index++)
		out->game_specific[index] = count_of(delta, 12 + index);
	if (word_of(delta, 15, &value) && value < CE_GAME_STATE_PLAYERS)
		out->special = (int)value;
	if ((out->have_odd_man_out = word_of(delta, 16, &value)) != 0)
		out->odd_man_out = value ? 1 : 0;
	if (word_of(delta, 17, &value))
	{
		float speed;

		memcpy(&speed, &value, sizeof(speed));
		out->have_speed = 1;
		out->speed = speed >= 0.0f && speed <= 10.0f ? speed : 1.0f;
	}
	return 1;
}

int ce_game_mode_value(unsigned int mode)
{
	return mode <= CE_GAME_STATE_LAST_MODE ? (int)mode : -1;
}

int ce_game_mode_read(const struct ce_delta *delta)
{
	unsigned int mode;

	if (delta->type != CE_GAME_STATE_MODE || !word_of(delta, 0, &mode))
		return -1;
	return ce_game_mode_value(mode);
}

int ce_unit_kill_read(const struct ce_delta *delta, struct ce_unit_kill *out)
{
	unsigned int value;

	memset(out, 0, sizeof(*out));
	out->respawn_ticks = -1;
	if (delta->type != CE_GAME_STATE_UNIT_KILL || !(out->unit = number_of(delta, 0)))
		return 0;
	out->died = word_of(delta, 2, &value) && value;
	/* (a respawn time: 32 bits, signed; one not yet set is -1) */
	if (word_of(delta, 11, &value) && (int)value >= 0)
		out->respawn_ticks = (int)value > CE_GAME_STATE_RESPAWN_TICKS ? CE_GAME_STATE_RESPAWN_TICKS : (int)value;
	return 1;
}

int ce_action_result_read(const struct ce_delta *delta, struct ce_player_action_result *out)
{
	unsigned int number, result, seat;

	memset(out, 0, sizeof(*out));
	out->seat = -1;
	if (delta->type != CE_GAME_STATE_ACTION_RESULT || !word_of(delta, 0, &number) || number >= CE_GAME_STATE_PLAYERS ||
		!word_of(delta, 3, &result) || result >= CE_GAME_STATE_ACTION_RESULTS)
	{
		return 0;
	}
	out->number = (int)number;
	out->result = (int)result;
	out->object = number_of(delta, 2);
	if (word_of(delta, 4, &seat) && seat < CE_GAME_STATE_SEATS)
		out->seat = (int)seat;
	out->dropped = number_of(delta, 5);
	return 1;
}

int ce_reload_read(const struct ce_delta *delta, struct ce_reload *out)
{
	unsigned int magazine, value;

	memset(out, 0, sizeof(*out));
	out->type = delta->type;
	if (delta->type < CE_GAME_STATE_RELOAD_START || delta->type > CE_GAME_STATE_RELOAD_CANCEL ||
		!(out->weapon = number_of(delta, 0)) || !word_of(delta, 1, &magazine) || magazine > 1 ||
		!word_of(delta, 2, &value))
	{
		return 0;
	}
	out->magazine = (int)magazine;
	out->total = (int)(value & 0xffff);
	if (delta->type != CE_GAME_STATE_RELOAD_PICKUP && word_of(delta, 3, &value))
	{
		out->have_loaded = 1;
		out->loaded = (int)(value & 0xffff);
	}
	return 1;
}

int ce_hud_message_read(const struct ce_delta *delta, struct ce_hud_message *out)
{
	unsigned int number, message, handle;

	memset(out, 0, sizeof(*out));
	if (delta->type != CE_GAME_STATE_HUD_MESSAGE || !word_of(delta, 0, &number) || number >= CE_GAME_STATE_PLAYERS ||
		!word_of(delta, 1, &message) || message >= CE_GAME_STATE_HUD_MESSAGES)
	{
		return 0;
	}
	out->number = (int)number;
	out->message = (int)message;
	/* (a player's handle has its salt in the upper half; a plain number
	there, or none (NONE: all bits), names no player) */
	if (word_of(delta, 2, &handle) && (handle >> 16) != 0 && handle != 0xffffffffu)
		out->handle = handle;
	return 1;
}

int ce_hud_death_of(const struct ce_hud_message *message, struct ce_hud_death *out)
{
	memset(out, 0, sizeof(*out));
	switch (message->message)
	{
	case CE_HUD_KILLED_BY_UNKNOWN:
	case CE_HUD_KILLED_BY_BIPED:
		out->kind = CE_HUD_DEATH_DIED;
		return 1;
	case CE_HUD_KILLED_BY_VEHICLE:
		out->kind = CE_HUD_DEATH_DIED;
		out->by_vehicle = 1;
		return 1;
	case CE_HUD_KILLED_BY_SELF:
		out->kind = CE_HUD_DEATH_SELF;
		return 1;
	case CE_HUD_KILLED_BY_PLAYER:
	case CE_HUD_KILLED_BY_FRIENDLY_FIRE:
		if (!message->handle)
			return 0;
		out->kind = CE_HUD_DEATH_KILLED_BY;
		out->handle = message->handle;
		out->friendly_fire = message->message == CE_HUD_KILLED_BY_FRIENDLY_FIRE;
		return 1;
	}
	/* (a kill's own: killed an enemy, a friend, a double kill to a killing
	spree, each with a score or not) */
	if (message->message >= CE_HUD_DOUBLE_KILL && message->message <= CE_HUD_KILLED_ENEMY_WITH_SCORE)
	{
		if (!message->handle)
			return 0;
		out->kind = CE_HUD_DEATH_KILLED;
		out->handle = message->handle;
		out->friendly_fire = message->message == CE_HUD_KILLED_FRIENDLY;
		return 1;
	}
	return 0;
}
