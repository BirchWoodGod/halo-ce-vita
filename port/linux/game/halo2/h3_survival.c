/*
H3_SURVIVAL.C

port: Firefight's state on a Halo 3: ODST level (h3_survival.h).

The level's own scripts run a game of Firefight; this file is the engine's
side of what they call:
- the counters: a set is rounds_per_set rounds, a round waves_per_round
  waves (the scripts set both), then one bonus wave ends the set. A round's
  first wave is its initial one, its last its boss wave. Sets, rounds and
  waves count from 0, as the scripts compare them (the set's multiplier
  script takes set 0 as the first);
- the lives the team shares, the pregame flag, the set's score multiplier,
  the score.

What is NOT read from the player's files yet: the game variant (MCC's
odst_ff_*.bin: starting lives, their limit, the time limit, which squad
types each wave kind draws from, the skulls per round and set). Until its
reader lands the stand-ins below are used, each one a named constant here
and nowhere else; HALO_H3_SURVIVAL_LIVES=n sets the starting lives for a
test.

Picked from Halo 3: ODST's menu (FIREFIGHT, h3_menu_basic.c: h3_survival_pick)
or, for tests, HALO_H3_SURVIVAL=1 (ODST levels only); HALO_H3_SURVIVAL_LOG=1.
*/

#include "cseries.h"
#include "h3_survival.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);
boolean h3_level_odst(void);

/* stand-ins until the game variant is read (see above): not ODST's values */
enum
{
	H3_SURVIVAL_STAND_IN_LIVES = 7,
	H3_SURVIVAL_STAND_IN_MAXIMUM_LIVES = 10,
	H3_SURVIVAL_STAND_IN_WAVES_PER_ROUND = 5,
	H3_SURVIVAL_STAND_IN_ROUNDS_PER_SET = 3,
	H3_SURVIVAL_STAND_IN_BONUS_SECONDS = 60,
};

/* (the game over's line up this long before the main menu: the scripts' survival_end_game's 30 + 30 + 60 ticks) */
enum { H3V_OVER_TICKS = 4 * 30 };

static struct h3_survival_state h3v;
static long h3v_starting_lives, h3v_maximum_lives;
static long h3v_watched_count, h3v_event;   /* (the kills' and the events', below) */

static boolean log_on(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_SURVIVAL_LOG") && atoi(getenv("HALO_H3_SURVIVAL_LOG"));
	return on != 0;
}

/* (the menu's pick: h3_survival_pick) */
static boolean h3v_picked;
static long h3v_picked_insertion = NONE;
/* (the level's first Firefight start's insertion point, with none picked: h3_survival_level_insertion) */
static long h3v_level_insertion = NONE;

boolean h3_survival_asked(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_SURVIVAL");

	return (h3v_picked || (setting && atoi(setting) != 0)) && h3_level_odst();
}

void h3_survival_pick(boolean on, long insertion)
{
	h3v_picked = on;
	h3v_picked_insertion = on ? insertion : NONE;
	platform_log("h3 survival: %s from the menu (insertion point %ld)", on ? "Firefight picked" : "the campaign picked", h3v_picked_insertion);
}

long h3_insertion_asked(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_INSERTION");

	if (setting && setting[0])
		return atoi(setting);
	if (h3v_picked && h3v_picked_insertion != NONE)
		return h3v_picked_insertion;
	/* (Firefight with no insertion point picked: the one of the start the level was made at. Without it the
	players' starts were every insertion point's Firefight starts: on h100, Crater (Night)'s (7) and Rally
	(Night)'s (8), and a player put at one of Rally's was outside the structure BSP made, Crater's) */
	return h3_survival_asked() ? h3v_level_insertion : NONE;
}

void h3_survival_level_insertion(long insertion)
{
	h3v_level_insertion = insertion;
	if (insertion != NONE)
		platform_log("h3 survival: the level's first Firefight start is of insertion point %ld: its starts are the players'", insertion);
}

void h3_survival_begin(void)
{
	char const *lives = getenv("HALO_H3_SURVIVAL_LIVES");

	memset(&h3v, 0, sizeof(h3v));
	h3v.bonus_timer_since = NONE;
	h3v_event = NONE;
	h3v_watched_count = 0;
	if (!h3_survival_asked())
		return;
	h3v_starting_lives = lives && lives[0] ? atoi(lives) : H3_SURVIVAL_STAND_IN_LIVES;
	h3v_maximum_lives = h3v_starting_lives > H3_SURVIVAL_STAND_IN_MAXIMUM_LIVES ? h3v_starting_lives : H3_SURVIVAL_STAND_IN_MAXIMUM_LIVES;
	h3v.on = TRUE;
	h3v.pregame = TRUE;
	h3v.set = h3v.round = h3v.wave = NONE;
	h3v.waves_per_round = H3_SURVIVAL_STAND_IN_WAVES_PER_ROUND;
	h3v.rounds_per_set = H3_SURVIVAL_STAND_IN_ROUNDS_PER_SET;
	h3v.lives = h3v_starting_lives;
	h3v.multiplier = 1.0f;
	platform_log("h3 survival: a new game: %ld lives (a stand-in until the game variant is read)", h3v.lives);
}

struct h3_survival_state const *h3_survival_state(void)
{
	return &h3v;
}

short h3_survival_wave_kind(void)
{
	if (h3v.bonus)
		return _h3_survival_wave_bonus;
	if (h3v.wave <= 0)
		return _h3_survival_wave_initial;
	return h3v.wave >= h3v.waves_per_round - 1 ? _h3_survival_wave_boss : _h3_survival_wave_main;
}

void h3_survival_award(long points)
{
	if (h3v.on && !h3v.over && points > 0)
		h3v.score += (long)((float)points * h3v.multiplier + 0.5f);
}

/* the game over: the main menu once its line has been up its four seconds (each tick, the player's body or not) */
void h3_survival_over_update(void)
{
	if (!h3v.on || !h3v.over_ticks || ++h3v.over_ticks < H3V_OVER_TICKS)
		return;
	{
		void main_goto_main_menu(void);

		h3v.over_ticks = 0;
		platform_log("h3 survival: back to the main menu (a stand-in for the scripts' own ending)");
		main_goto_main_menu();
	}
}

boolean h3_survival_death(void)
{
	void players_respawn_at_checkpoint(void);

	if (!h3v.on)
		return FALSE;
	if (h3v.lives == 0)
	{
		if (!h3v.over)
			platform_log("h3 survival: no lives left: the game is over (set %d, round %d, wave %d, score %ld)", (int)h3v.set + 1,
				(int)h3v.round + 1, (int)h3v.wave + 1, h3v.score);
		/* (a STAND-IN for the level's own ending: its survival_end_game waits for survival_players_dead, plays about four
		seconds of sounds and calls game_won. The level's scripts are not walked while no player has a body, so that thread
		never gets there; the death has been watched for the engine's three seconds by now, and the game goes back to the
		main menu from here) */
		/* (its line - "Game Over" - up, and the menu four seconds on: h3_survival_over_update) */
		if (!h3v.over)
		{
			h3_survival_event("survival_game_over");
			h3v.over_ticks = 1;
		}
		h3v.over = TRUE;
		return TRUE;
	}
	if (h3v.lives > 0)
		h3v.lives--;
	h3v.deaths++;
	/* (made again without a revert: the engine's own respawn of dead players, the co-op game's) */
	players_respawn_at_checkpoint();
	platform_log("h3 survival: the player died: back in the game, %ld lives left", h3v.lives);
	return TRUE;
}

/* ---------- the score: a kill's points

Each enemy actor's unit is watched while it lives, with its points: its character's metagame points (ODST's char tag,
0x1E0: h3_characters_kill_points). When it dies, the player who last hurt it - its attackers' latest within three seconds
of the death, as the engine credits a kill (game_statistics.c) - scores its points, times the set's multiplier. A kill no
player made (an ally's, a fall) scores nothing. Not yet: the medals' and styles' bonuses, the skulls' multipliers, the
difficulty's (not read). HALO_H3_SURVIVAL_LOG=1: each kill in the log */

#include "game/game.h"
#include "game/players.h"
#include "game/game_allegiance.h"
#include "objects/objects.h"
#include "units/units.h"
#include "ai/actors.h"
#include "memory/data.h"
#include "tag_files/tag_groups.h"

long h3_characters_kill_points(char const *variant_tag_name);

enum { H3V_WATCHED = 512, H3V_CREDIT_TICKS = 90 };

static struct { long unit; short points; } h3v_watched[H3V_WATCHED];

static void kills_watch(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long player = local_player_get_player_index(0), player_unit;
	short player_team;

	if (!actor_data || player == NONE || (player_unit = player_get(player)->unit_index) == NONE || !object_try_and_get(player_unit))
		return;
	player_team = object_get(player_unit)->object.owner_team_index;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL && h3v_watched_count < H3V_WATCHED)
	{
		long unit = actor->meta.unit_index, k, points;

		if (unit == NONE || !object_try_and_get(unit) || !game_team_is_enemy(player_team, actor->meta.team_index))
			continue;
		for (k = 0; k < h3v_watched_count && h3v_watched[k].unit != unit; k++)
			;
		if (k < h3v_watched_count || actor->meta.variant_definition_index == NONE)
			continue;
		points = h3_characters_kill_points(tag_get_name(actor->meta.variant_definition_index));
		if (points <= 0)
			continue;
		h3v_watched[h3v_watched_count].unit = unit;
		h3v_watched[h3v_watched_count].points = (short)points;
		h3v_watched_count++;
	}
}

void h3_survival_kills_update(void)
{
	long k;

	if (!h3v.on)
	{
		h3v_watched_count = 0;
		return;
	}
	kills_watch();
	for (k = 0; k < h3v_watched_count; k++)
	{
		struct unit_datum *unit = (struct unit_datum *)object_try_and_get(h3v_watched[k].unit);
		long credited = NONE, a;
		unsigned long latest = 0;

		if (unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		if (unit)
		{
			for (a = 0; a < MAXIMUM_ATTACKERS_PER_UNIT; a++)
			{
				struct unit_attacker const *attacker = &unit->unit.attackers[a];

				if (attacker->player_index != NONE && player_try_and_get(attacker->player_index) &&
					attacker->game_time_stamp + H3V_CREDIT_TICKS >= (unsigned long)game_time_get() && attacker->game_time_stamp >= latest)
				{
					latest = attacker->game_time_stamp;
					credited = attacker->player_index;
				}
			}
		}
		if (credited != NONE)
		{
			long before = h3v.score;

			h3_survival_award(h3v_watched[k].points);
			if (log_on())
				platform_log("h3 survival: a kill: %s, %d points (x%.1f): score %ld", tag_get_name(unit->definition_index),
					(int)h3v_watched[k].points, h3v.multiplier, h3v.score);
			(void)before;
		}
		h3v_watched[k--] = h3v_watched[--h3v_watched_count];
	}
}

/* ---------- the events: the scripts' announcements (survival_mode_event_new), their words on the HUD's Firefight line

The names are the map's string ids; their words the map's English (h3_hud.c reads them). Shown four seconds. Not yet: the
announcer's lines and sounds the event lists give them */

static char const *const h3v_event_names[] =
{
	"survival_welcome", "survival_new_set", "survival_end_set", "survival_new_round", "survival_end_round", "survival_new_wave",
	"survival_end_wave", "survival_reinforcements", "survival_bonus_round", "survival_bonus_round_over", "survival_bonus_information",
	"survival_bonus_lives_awarded", "survival_awarded_lives", "survival_awarded_weapon", "survival_better_luck_next_time",
	"survival_5_lives_left", "survival_1_life_left", "survival_0_lives_left", "survival_last_man_standing",
	"survival_5_ai_remaining", "survival_2_ai_remaining", "survival_1_ai_remaining", "survival_game_over",
};

enum { H3V_EVENT_TICKS = 4 * 30 };

static long h3v_event_tick;

void h3_survival_event(char const *name)
{
	long k;

	if (!h3v.on || !name)
		return;
	for (k = 0; k < (long)(sizeof(h3v_event_names) / sizeof(h3v_event_names[0])); k++)
	{
		if (!strcmp(name, h3v_event_names[k]))
		{
			h3v_event = k;
			h3v_event_tick = (long)game_time_get();
			break;
		}
	}
	if (log_on())
		platform_log("h3 survival: event %s at tick %ld%s", name, (long)game_time_get(),
			k < (long)(sizeof(h3v_event_names) / sizeof(h3v_event_names[0])) ? "" : " (not one shown)");
}

long h3_survival_event_count(void)
{
	return (long)(sizeof(h3v_event_names) / sizeof(h3v_event_names[0]));
}

char const *h3_survival_event_name(long event)
{
	return event >= 0 && event < h3_survival_event_count() ? h3v_event_names[event] : NULL;
}

/* the bonus round's clock: its ticks left */
long h3_survival_bonus_ticks_left(void)
{
	long left = h3v.bonus_timer_ticks;

	if (h3v.bonus_timer_since != NONE)
		left -= (long)game_time_get() - h3v.bonus_timer_since;
	return left > 0 ? left : 0;
}

long h3_survival_event_shown(long *ticks)
{
	long age = (long)game_time_get() - h3v_event_tick;

	if (!h3v.on || h3v_event == NONE || age < 0 || age >= H3V_EVENT_TICKS)
		return NONE;
	if (ticks)
		*ticks = age;
	return h3v_event;
}

/* ---------- private code: the functions' names */

enum
{
	_value_enabled = 0,
	_value_set,
	_value_round,
	_value_wave,
	_value_lives,
	_value_maximum_lives,
	_value_team_lives,
	_value_zero,            /* (no limit, no debug round, no extras: 0) */
	_value_is_pregame,
	_value_can_start,
	_value_is_initial,
	_value_is_boss,
	_value_is_bonus,
	_value_wave_time_limit,
	_value_score,
	_statement_waves_per_round,
	_statement_rounds_per_set,
	_statement_lives,
	_statement_multiplier,
	_statement_pregame,
	_statement_new_set,
	_statement_new_wave,
	_statement_end_wave,
	_statement_end_set,
	_statement_award,
	_statement_bonus_target,
	_statement_bonus_timer_set,
	_statement_bonus_timer_show,
	_statement_bonus_timer_start,
	_statement_nothing,     /* (announcements, medals, the resurrection squad: nothing here yet) */
	FIRST_STATEMENT = _statement_waves_per_round,
};

static struct
{
	char const *name;
	short what;
} const h3v_names[] =
{
	{ "campaign_survival_enabled", _value_enabled },
	{ "survival_mode_set_get", _value_set }, { "survival_mode_round_get", _value_round }, { "survival_mode_wave_get", _value_wave },
	{ "survival_mode_lives_get", _value_lives }, { "survival_mode_max_lives", _value_maximum_lives },
	{ "survival_mode_get_shared_team_life_count", _value_team_lives },
	{ "survival_mode_get_set_count", _value_zero }, { "survival_mode_get_time_limit", _value_zero },
	{ "survival_mode_get_current_wave_time_limit", _value_wave_time_limit },
	{ "survival_mode_get_debug_bonus_round", _value_zero }, { "survival_mode_scenario_extras_enable", _value_zero },
	{ "survival_mode_scenario_boons_enable", _value_zero }, { "survival_mode_current_wave_is_flood", _value_zero },
	/* (no dropship carries a wave here yet: it is placed where it stands) */
	{ "survival_mode_current_wave_uses_dropship", _value_zero },
	{ "survival_mode_is_pregame", _value_is_pregame }, { "survival_mode_meets_set_start_requirements", _value_can_start },
	{ "survival_mode_current_wave_is_initial", _value_is_initial }, { "survival_mode_current_wave_is_boss", _value_is_boss },
	{ "survival_mode_current_wave_is_bonus", _value_is_bonus },
	{ "campaign_metagame_get_player_score", _value_score },
	{ "survival_mode_set_waves_per_round", _statement_waves_per_round }, { "survival_mode_set_rounds_per_set", _statement_rounds_per_set },
	{ "survival_mode_lives_set", _statement_lives }, { "survival_mode_set_multiplier_set", _statement_multiplier },
	{ "survival_mode_set_pregame", _statement_pregame }, { "survival_mode_begin_new_set", _statement_new_set },
	{ "survival_mode_begin_new_wave", _statement_new_wave }, { "survival_mode_end_wave", _statement_end_wave },
	{ "survival_mode_end_set", _statement_end_set }, { "campaign_metagame_award_points", _statement_award },
	{ "chud_bonus_round_set_target_score", _statement_bonus_target },
	{ "chud_bonus_round_set_timer", _statement_bonus_timer_set }, { "chud_bonus_round_show_timer", _statement_bonus_timer_show },
	{ "chud_bonus_round_start_timer", _statement_bonus_timer_start },
	{ "survival_mode_event_new", _statement_nothing }, { "survival_mode_award_hero_medal", _statement_nothing },
	{ "survival_mode_respawn_dead_players", _statement_nothing }, { "survival_mode_set_resurrection_squad_index", _statement_nothing },
};

static short name_what(char const *name)
{
	unsigned long k;

	for (k = 0; k < sizeof(h3v_names) / sizeof(h3v_names[0]); k++)
	{
		if (!strcmp(name, h3v_names[k].name))
			return h3v_names[k].what;
	}
	return NONE;
}

boolean h3_survival_names(char const *name)
{
	return name && name_what(name) != NONE;
}

boolean h3_survival_value(char const *name, float const *arguments, long count, float *value)
{
	short what = name_what(name);

	(void)arguments;
	(void)count;
	if (what == NONE || what >= FIRST_STATEMENT || !h3v.on)
		return FALSE;
	switch (what)
	{
	case _value_enabled: *value = 1.0f; break;
	case _value_set: *value = (float)h3v.set; break;
	case _value_round: *value = (float)h3v.round; break;
	case _value_wave: *value = (float)h3v.wave; break;
	case _value_lives: *value = (float)h3v.lives; break;
	case _value_maximum_lives: *value = (float)h3v_maximum_lives; break;
	case _value_team_lives: *value = (float)h3v_starting_lives; break;
	case _value_is_pregame: *value = h3v.pregame ? 1.0f : 0.0f; break;
	/* (a set may begin while the game is not over) */
	case _value_can_start: *value = h3v.over ? 0.0f : 1.0f; break;
	case _value_is_initial: *value = !h3v.bonus && h3v.wave == 0 ? 1.0f : 0.0f; break;
	case _value_is_boss: *value = !h3v.bonus && h3v.wave == h3v.waves_per_round - 1 ? 1.0f : 0.0f; break;
	case _value_is_bonus: *value = h3v.bonus ? 1.0f : 0.0f; break;
	/* (seconds: the bonus round's - the scripts' own k_survival_bonus_timer, 1800 ticks, until the variant is read -; the
	other waves have none) */
	case _value_wave_time_limit: *value = h3v.bonus ? (float)H3_SURVIVAL_STAND_IN_BONUS_SECONDS : 0.0f; break;
	/* (one player's: the team's score is the first's here, the others' 0, so the scripts' sum of four is the team's) */
	case _value_score: *value = count > 0 && arguments[0] == 0.0f ? (float)h3v.score : 0.0f; break;
	default: *value = 0.0f; break;
	}
	return TRUE;
}

boolean h3_survival_statement(char const *name, float const *arguments, long count)
{
	short what = name_what(name);
	float a = count > 0 ? arguments[0] : 0.0f;

	if (what == NONE || what < FIRST_STATEMENT || !h3v.on)
		return FALSE;
	switch (what)
	{
	case _statement_waves_per_round:
		if (a >= 1.0f)
			h3v.waves_per_round = (short)a;
		break;
	case _statement_rounds_per_set:
		if (a >= 1.0f)
			h3v.rounds_per_set = (short)a;
		break;
	case _statement_lives:
		h3v.lives = (long)a;
		break;
	case _statement_multiplier:
		h3v.multiplier = a;
		break;
	case _statement_pregame:
		h3v.pregame = a != 0.0f;
		break;
	case _statement_new_set:
		h3v.set++;
		h3v.round = 0;
		h3v.wave = NONE;
		h3v.bonus = FALSE;
		platform_log("h3 survival: set %d begins (score %ld, lives %ld)", (int)h3v.set + 1, h3v.score, h3v.lives);
		break;
	case _statement_new_wave:
		h3v.waves_begun++;
		if (h3v.wave + 1 < h3v.waves_per_round)
			h3v.wave++;
		else if (h3v.round + 1 < h3v.rounds_per_set)
			h3v.round++, h3v.wave = 0;
		else
			h3v.bonus = TRUE;
		if (h3v.bonus)
			platform_log("h3 survival: set %d's bonus round begins", (int)h3v.set + 1);
		else
			platform_log("h3 survival: set %d, round %d, wave %d begins (%s)", (int)h3v.set + 1, (int)h3v.round + 1, (int)h3v.wave + 1,
				h3v.wave == 0 ? "initial" : h3v.wave == h3v.waves_per_round - 1 ? "boss" : "main");
		break;
	case _statement_end_wave:
		platform_log("h3 survival: the wave is over (score %ld, lives %ld)", h3v.score, h3v.lives);
		break;
	case _statement_end_set:
		platform_log("h3 survival: set %d is over (score %ld)", (int)h3v.set + 1, h3v.score);
		break;
	case _statement_bonus_target:
		h3v.bonus_target = (long)a;
		break;
	/* (the bonus round's clock: its seconds set - and stopped there -, shown or not, counting down or not) */
	case _statement_bonus_timer_set:
		h3v.bonus_timer_ticks = (long)(a * 30.0f);
		h3v.bonus_timer_since = NONE;
		break;
	case _statement_bonus_timer_show:
		h3v.bonus_timer_shown = a != 0.0f;
		break;
	case _statement_bonus_timer_start:
		if (a != 0.0f && h3v.bonus_timer_since == NONE)
		{
			h3v.bonus_timer_since = (long)game_time_get();
			h3v.bonus_score_start = h3v.score;
		}
		else if (a == 0.0f && h3v.bonus_timer_since != NONE)
		{
			h3v.bonus_timer_ticks = h3_survival_bonus_ticks_left();
			h3v.bonus_timer_since = NONE;
		}
		break;
	case _statement_award:
		/* (its points are its last argument: a player first where there is one) */
		if (count > 0)
			h3_survival_award((long)arguments[count - 1]);
		break;
	default:
		/* (survival_mode_event_new's line: h3_campaign.c's statement step calls h3_survival_event with its name) */
		if (log_on() && strcmp(name, "survival_mode_event_new"))
			platform_log("h3 survival: %s (nothing here yet)", name);
		break;
	}
	return TRUE;
}

#else

boolean h3_survival_asked(void) { return FALSE; }
void h3_survival_pick(boolean on, long insertion) { (void)on; (void)insertion; }
long h3_insertion_asked(void) { return NONE; }
void h3_survival_level_insertion(long insertion) { (void)insertion; }
void h3_survival_begin(void) { }
boolean h3_survival_names(char const *name) { (void)name; return FALSE; }
boolean h3_survival_value(char const *name, float const *arguments, long count, float *value) { (void)name; (void)arguments; (void)count; (void)value; return FALSE; }
boolean h3_survival_statement(char const *name, float const *arguments, long count) { (void)name; (void)arguments; (void)count; return FALSE; }
struct h3_survival_state const *h3_survival_state(void) { static struct h3_survival_state none; return &none; }
short h3_survival_wave_kind(void) { return 0; }
void h3_survival_award(long points) { (void)points; }
void h3_survival_kills_update(void) { }
void h3_survival_event(char const *name) { (void)name; }
long h3_survival_event_count(void) { return 0; }
char const *h3_survival_event_name(long event) { (void)event; return NULL; }
long h3_survival_event_shown(long *ticks) { (void)ticks; return NONE; }
boolean h3_survival_death(void) { return FALSE; }
void h3_survival_over_update(void) { }
long h3_survival_bonus_ticks_left(void) { return 0; }

#endif
