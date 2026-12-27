/*
H3_ONLINE_RULES.H

(Halo 3 mode) The rules of h3_online.c without the engine's state, so a
test can run them (tools/test_h3_online_rules.py):

- what a player is doing, from where the front end is and what the game
  plays, as Halo 3's rich presence said it: a mode's lobby, the search, a
  campaign at its difficulty (alone or co-op), a custom game of its game
  type, Forge on its map, Theater - the activity, and the rest as Delta's
  presence detail (delta_presence.h);
- which tip shows: Halo 3's party host picked one of 32 at random every
  tip_cycle_time seconds (15 in the Xbox 360's mainmenu.map) and shared its
  number with the party, each machine showing that one of its own tips. Here
  the number comes from the clock's slot instead, so every member of a
  party shows the same tip with nothing sent; never the same number twice
  running, as Halo 3's.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_ONLINE_RULES_H
#define H3_ONLINE_RULES_H

#include "h3_online.h"
#include "../../src/delta_services/delta_presence.h"

#include <stdio.h>
#include <string.h>

enum
{
	/* Halo 3's own (the Xbox 360's mainmenu.map, searching_constants' tip_cycle_time) */
	H3_ONLINE_TIP_CYCLE_SECONDS = 15,
	/* the numbers a tip is picked from (Halo 3's: a random number's top five bits) */
	H3_ONLINE_TIP_PICKS = 32,
	H3_ONLINE_KEY_SIZE = 32,
};

/* where in it the player is */
enum
{
	_h3_online_stage_none,
	_h3_online_stage_lobby,
	_h3_online_stage_searching,
	_h3_online_stage_playing,
	NUMBER_OF_H3_ONLINE_STAGES
};

/* what the game says */
struct h3_online_inputs
{
	/* a level of a game up (not the front end's) */
	int in_game;
	/* that game a campaign mission (no game engine) */
	int campaign;
	/* the campaign's difficulty (0 easy .. 3 legendary) and how many play it */
	int difficulty;
	int players;
	/* the game Forge's, one matchmaking found, more than one player on this machine with no network game */
	int forge;
	int matchmade;
	int split_screen;
	/* the game type's key (slayer, ctf...) and the level's file name (guardian), "" none */
	char const *game_type;
	char const *map;
	/* the front end's place (_h3_online_where_*), and a lobby hosted here for the game list */
	short where;
	int listed;
};

struct h3_online_presence
{
	/* DELTA_ACTIVITY_* and DELTA_LOBBY_* (delta_presence.h) */
	int activity;
	int lobby;
	/* _h3_online_stage_* */
	int stage;
	/* the campaign's difficulty (-1 none), co-op, the game type's and the map's keys ("" none) */
	int difficulty;
	int coop;
	char game_type[H3_ONLINE_KEY_SIZE];
	char map[H3_ONLINE_KEY_SIZE];
};

static char const *const h3_online_stage_keys[NUMBER_OF_H3_ONLINE_STAGES] = { "", "lobby", "searching", "playing" };
static char const *const h3_online_difficulty_keys[4] = { "easy", "normal", "heroic", "legendary" };

/* a key as Delta takes one: [a-z0-9_], at most H3_ONLINE_KEY_SIZE - 1, lowercase; "" when it is not one */
static void h3_online_key(char *out, char const *text)
{
	int n = 0;

	out[0] = 0;
	for (; text && text[n] && n < H3_ONLINE_KEY_SIZE - 1; n++)
	{
		char c = text[n] >= 'A' && text[n] <= 'Z' ? (char)(text[n] - 'A' + 'a') : text[n];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
		{
			out[0] = 0;
			return;
		}
		out[n] = c;
	}
	out[text && text[n] ? 0 : n] = 0;
}

static void h3_online_presence_make(struct h3_online_inputs const *in, struct h3_online_presence *out)
{
	memset(out, 0, sizeof(*out));
	out->difficulty = -1;
	if (in->in_game)
	{
		out->stage = _h3_online_stage_playing;
		if (in->campaign)
		{
			out->activity = DELTA_ACTIVITY_CAMPAIGN;
			out->difficulty = in->difficulty >= 0 && in->difficulty < 4 ? in->difficulty : -1;
			out->coop = in->players > 1;
		}
		else if (in->forge)
		{
			/* (Halo 3's said the map) */
			out->activity = DELTA_ACTIVITY_FORGE;
			h3_online_key(out->map, in->map);
		}
		else
		{
			out->activity = in->matchmade ? DELTA_ACTIVITY_MATCHMAKING : in->split_screen ? DELTA_ACTIVITY_SPLITSCREEN :
				DELTA_ACTIVITY_CUSTOM;
			/* (Halo 3's said a custom game's game type) */
			if (out->activity != DELTA_ACTIVITY_MATCHMAKING)
				h3_online_key(out->game_type, in->game_type);
			out->lobby = out->activity == DELTA_ACTIVITY_CUSTOM && in->listed ? DELTA_LOBBY_OPEN : DELTA_LOBBY_NONE;
		}
		return;
	}
	out->stage = _h3_online_stage_lobby;
	switch (in->where)
	{
	case _h3_online_where_campaign_lobby: out->activity = DELTA_ACTIVITY_CAMPAIGN; break;
	case _h3_online_where_matchmaking_lobby: out->activity = DELTA_ACTIVITY_MATCHMAKING; break;
	case _h3_online_where_searching:
		out->activity = DELTA_ACTIVITY_MATCHMAKING;
		out->stage = _h3_online_stage_searching;
		break;
	case _h3_online_where_custom_lobby:
		out->activity = DELTA_ACTIVITY_CUSTOM;
		out->lobby = in->listed ? DELTA_LOBBY_OPEN : DELTA_LOBBY_NONE;
		break;
	case _h3_online_where_forge_lobby: out->activity = DELTA_ACTIVITY_FORGE; break;
	case _h3_online_where_theater_lobby: out->activity = DELTA_ACTIVITY_THEATER; break;
	default:
		/* (the main menu, a front end not up) */
		out->activity = DELTA_ACTIVITY_MENUS;
		out->stage = _h3_online_stage_none;
		break;
	}
}

/* the presence's detail as Delta's presence takes it (delta_presence_detail_fields) */
static void h3_online_presence_detail(struct h3_online_presence const *presence, struct delta_presence_detail *detail)
{
	memset(detail, 0, sizeof(*detail));
	detail->stage = h3_online_stage_keys[presence->stage];
	detail->difficulty = presence->difficulty >= 0 ? h3_online_difficulty_keys[presence->difficulty] : NULL;
	detail->coop = presence->coop;
	detail->game_type = presence->game_type;
	detail->map = presence->map;
}

/* the tip number for a time (seconds since 1970) and the cycle's seconds: one of H3_ONLINE_TIP_PICKS, never the
one of the slot before */
static unsigned h3_online_tip_pick(unsigned long long seconds, unsigned cycle)
{
	unsigned long long slot = seconds / (cycle ? cycle : H3_ONLINE_TIP_CYCLE_SECONDS);
	unsigned long long mixed = (slot + 1) * 0x9E3779B97F4A7C15ull, before = slot * 0x9E3779B97F4A7C15ull;
	unsigned pick = (unsigned)(mixed >> 59), last = (unsigned)(before >> 59);

	return pick == last ? (pick + 1) % H3_ONLINE_TIP_PICKS : pick;
}

/* the presence in one line for the log ("matchmaking, searching"; "campaign, playing, legendary, co-op") */
static int h3_online_presence_said(struct h3_online_presence const *presence, char *text, int size)
{
	int length = snprintf(text, (size_t)size, "%s%s%s%s%s%s%s%s%s", delta_presence_activity_key(presence->activity),
		presence->stage ? ", " : "", h3_online_stage_keys[presence->stage],
		presence->difficulty >= 0 ? ", " : "", presence->difficulty >= 0 ? h3_online_difficulty_keys[presence->difficulty] : "",
		presence->coop ? ", co-op" : "", presence->game_type[0] ? ", " : "", presence->game_type,
		presence->map[0] ? ", map " : "");

	if (length < 0 || length >= size)
		return 0;
	return length + snprintf(text + length, (size_t)(size - length), "%s", presence->map);
}

#endif
