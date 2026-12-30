/*
H2_BETRAYAL_RULES.H

Halo 2's betrayal boot rules as data, with no game in them, so that
tools/tests/h2_betrayal_rules_test.c tests them alone (h2_betrayal.c keeps
them in a game). What the Xbox game does, from Kirk's Halo 2 decomp
(kirklandsig/halo2-decompiled, src/player_betrayal_limits.cpp
player_betrayal_record_kill, player_betrayal_record_assist,
player_betrayal_limits_update, player_can_boot_betrayer, with the tuning of
src/network_tuning_defaults.cpp):

- a team kill adds 1 to the betrayer's score; an assist adds 0.5, cut to a
  whole number before and after (so it adds nothing), but it restarts the
  time until the score falls;
- the score falls by 1 when 10 minutes have passed since it last changed;
- at 3 (the threshold 2.9999) the betrayer is at the limit, and stays so
  until the score falls under it;
- a machine that asked for more than 2 boots can't ask again; that count
  falls by 1 an hour.

One change (Milenko, #4206): the host keeps each player's score for the
game, instead of trusting the betrayer's own copy to keep it between games.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H2_BETRAYAL_RULES_H
#define H2_BETRAYAL_RULES_H

/* (src/network_tuning_defaults.cpp: betrayal_decay_time,
boot_count_decay_time, betrayal_score_threshold, maximum_prior_boot_count,
betrayal_assist_weight; times in milliseconds) */
#define H2_BETRAYAL_DECAY_MS 600000UL
#define H2_BETRAYAL_BOOT_COUNT_DECAY_MS 3600000UL
#define H2_BETRAYAL_THRESHOLD 2.9999f
#define H2_BETRAYAL_MAXIMUM_PRIOR_BOOTS 2
#define H2_BETRAYAL_ASSIST_WEIGHT 0.5f
/* how long a betrayed player is asked whether to boot (the HUD's prompt) */
#define H2_BETRAYAL_PROMPT_MS 10000UL

/* a player's betrayal score: its level, when it last changed, and whether
it is at the limit */
struct h2_betrayal_score
{
	float level;
	unsigned long level_time;
	int reached;
};

/* a machine's boots asked for, and when that count last changed */
struct h2_betrayal_boots
{
	long count;
	unsigned long count_time;
};

static void h2_betrayal_score_check(
	struct h2_betrayal_score *score)
{
	score->reached = score->level >= H2_BETRAYAL_THRESHOLD;
}

/* a team kill by the player */
static void h2_betrayal_kill(
	struct h2_betrayal_score *score,
	unsigned long now)
{
	score->level_time = now;
	score->level = (float)(long)((float)(long)score->level + 1.0f);
	h2_betrayal_score_check(score);
}

/* an assist on a team kill: the weight cut to a whole number, as the
original does */
static void h2_betrayal_assist(
	struct h2_betrayal_score *score,
	unsigned long now)
{
	score->level_time = now;
	score->level = (float)(long)((float)(long)score->level + H2_BETRAYAL_ASSIST_WEIGHT);
	h2_betrayal_score_check(score);
}

/* time passing: one point off once the decay time has passed since the
last change (one a call, as the original's update) */
static void h2_betrayal_score_update(
	struct h2_betrayal_score *score,
	unsigned long now)
{
	if (score->level > 0.0f && now - score->level_time > H2_BETRAYAL_DECAY_MS)
	{
		score->level -= 1.0f;
		if (!(score->level > 0.0f))
			score->level = 0.0f;
		score->level_time = now;
		h2_betrayal_score_check(score);
	}
}

static int h2_betrayal_can_boot(
	struct h2_betrayal_boots const *boots)
{
	return boots->count <= H2_BETRAYAL_MAXIMUM_PRIOR_BOOTS;
}

static void h2_betrayal_boot_asked(
	struct h2_betrayal_boots *boots,
	unsigned long now)
{
	boots->count++;
	boots->count_time = now;
}

static void h2_betrayal_boots_update(
	struct h2_betrayal_boots *boots,
	unsigned long now)
{
	if (boots->count > 0 && now - boots->count_time > H2_BETRAYAL_BOOT_COUNT_DECAY_MS)
	{
		boots->count--;
		boots->count_time = now;
	}
}

/* a betrayed player's prompt: the first betrayer at the limit until the
player respawns, asked for H2_BETRAYAL_PROMPT_MS (betrayer -1: none) */
struct h2_betrayal_prompt
{
	long betrayer;
	unsigned long shown_time;
};

static void h2_betrayal_prompt_reset(
	struct h2_betrayal_prompt *prompt)
{
	prompt->betrayer = -1;
	prompt->shown_time = 0;
}

/* the player was killed by a teammate: the prompt for that betrayer, when
it is at the limit and no other was asked about since the respawn */
static int h2_betrayal_prompt_betrayed(
	struct h2_betrayal_prompt *prompt,
	long betrayer,
	struct h2_betrayal_score const *score,
	unsigned long now)
{
	if (prompt->betrayer != -1 || betrayer < 0 || !score->reached)
		return 0;
	prompt->betrayer = betrayer;
	prompt->shown_time = now;
	return 1;
}

static int h2_betrayal_prompt_shown(
	struct h2_betrayal_prompt const *prompt,
	unsigned long now)
{
	return prompt->betrayer != -1 && now - prompt->shown_time < H2_BETRAYAL_PROMPT_MS;
}

#endif
