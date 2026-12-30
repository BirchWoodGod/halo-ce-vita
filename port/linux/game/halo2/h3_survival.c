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
  the score;
- the game variant (MCC's odst_ff_*.bin, h3_survival_variant.inc): the
  lives, the waves a game plays, the time limit, the bonus round's length,
  the skulls of each round, set and the bonus round. Not yet: which squads
  its squad types name, the maximum lives. The Xbox 360's files have no
  variant: the stand-ins below are used there, each one a named constant
  here and nowhere else; HALO_H3_SURVIVAL_LIVES=n sets the starting lives
  for a test.

Picked from Halo 3: ODST's menu (FIREFIGHT, h3_menu_basic.c: h3_survival_pick)
or, for tests, HALO_H3_SURVIVAL=1 (ODST levels only); HALO_H3_SURVIVAL_LOG=1.
*/

#include "cseries.h"
#include "h3_survival.h"
#include "h3_level.h"
#include "mcc_skulls.h"
#include "h3_cache.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

void platform_log(const char *format, ...);
boolean h3_level_odst(void);

/* stand-ins where no game variant is read (the Xbox 360's files have none): not ODST's values */
enum
{
	H3_SURVIVAL_STAND_IN_LIVES = 7,
	H3_SURVIVAL_STAND_IN_MAXIMUM_LIVES = 10,
	H3_SURVIVAL_STAND_IN_WAVES_PER_ROUND = 5,
	H3_SURVIVAL_STAND_IN_ROUNDS_PER_SET = 3,
	H3_SURVIVAL_STAND_IN_BONUS_SECONDS = 60,
};

#include "../halo3/h3_survival_variant.inc"

static struct h3_survival_state h3v;
static boolean log_on(void);
#include "../halo3/h3_survival_waves.inc"
static unsigned short h3v_script_skulls;  /* (the primary skulls the scripts turned on: skull_primary_enable) */
static void h3v_profiles_log(void);
static unsigned long h3v_players_dead(void);
static unsigned long h3v_players_present(void);
static void h3v_spawn_equipment(unsigned long which, boolean respawn);
static boolean h3v_armed;   /* (the game's first spawn armed: h3v_spawn_equipment) */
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
	h3v_armed = FALSE;
	h3v.bonus_timer_since = NONE;
	h3v_event = NONE;
	h3v_watched_count = 0;
	h3v_script_skulls = 0;
	if (!h3_survival_asked())
		return;
	h3vv_begin();
	h3v_starting_lives = lives && lives[0] ? atoi(lives) : h3vv.read ? h3vv.lives : H3_SURVIVAL_STAND_IN_LIVES;
	h3v_maximum_lives = h3v_starting_lives > H3_SURVIVAL_STAND_IN_MAXIMUM_LIVES ? h3v_starting_lives : H3_SURVIVAL_STAND_IN_MAXIMUM_LIVES;
	h3v.on = TRUE;
	h3v.pregame = TRUE;
	h3v.set = h3v.round = h3v.wave = NONE;
	h3v.wave_squad = NONE;
	h3v.waves_per_round = H3_SURVIVAL_STAND_IN_WAVES_PER_ROUND;
	h3v.rounds_per_set = H3_SURVIVAL_STAND_IN_ROUNDS_PER_SET;
	h3v.lives = h3v_starting_lives;
	h3v.multiplier = 1.0f;
	platform_log("h3 survival: a new game: %ld lives%s", h3v.lives, lives && lives[0] ? " (HALO_H3_SURVIVAL_LIVES)" :
		h3vv.read ? " (the game variant's)" : " (a stand-in: no game variant)");
	if (log_on())
		h3v_profiles_log();
}

struct h3_survival_state const *h3_survival_state(void)
{
	return &h3v;
}

unsigned short h3_survival_skulls(void)
{
	unsigned short skulls;

	if (!h3v.on)
		return 0;
	if (!h3vv.read)
		return h3v_script_skulls;
	skulls = (unsigned short)(h3vv.skulls_always | h3vv.skulls_set[h3v.set < 0 ? 0 : h3v.set > 3 ? 3 : h3v.set]);
	if (h3v.bonus)
		skulls |= h3vv.skulls_bonus;
	else if (h3v.round >= 0)
		skulls |= h3vv.skulls_round[h3v.round > 2 ? 2 : h3v.round];
	return skulls;
}

boolean h3_survival_skull_on(short skull)
{
	return skull >= 0 && skull < 9 && (h3_survival_skulls() & (1u << skull)) != 0;
}

/* (actions.c, actor_perception.c) Tough Luck in a Firefight game: Halo 3's actors under it throw a grenade 4 seconds after
the last check (actor_grenade_get_throw_delay) and always evade a danger they could dive from (behavior.cpp) */
boolean h3_survival_tough_luck(void)
{
	return h3_survival_skull_on(_h3_skull_tough_luck);
}

/* the engine's skull hooks (mcc_skulls.c) for a Firefight game's skulls: the Halo 3 skulls with an effect there that is
Halo 3's too - Black Eye (shields back by melee alone), Catch (more grenades), Fog (no motion sensor), Famine (dropped
weapons half loaded), Thunderstorm (enemies of the higher rank), Mythic (enemies' vitality doubled). Iron and Tough Luck
are Halo 3's own here (h3_survival_death, h3_survival_tough_luck): the engine's Iron restarts the level. Not yet: Tilt */
boolean h3_survival_mcc_skull(short skull)
{
	unsigned short on = h3_survival_skulls();

	switch (skull)
	{
	case MCC_SKULL_BLACK_EYE: return (on & (1 << _h3_skull_black_eye)) != 0;
	case MCC_SKULL_CATCH: return (on & (1 << _h3_skull_catch)) != 0;
	case MCC_SKULL_FOG: return (on & (1 << _h3_skull_fog)) != 0;
	case MCC_SKULL_FAMINE: return (on & (1 << _h3_skull_famine)) != 0;
	case MCC_SKULL_THUNDERSTORM: return (on & (1 << _h3_skull_thunderstorm)) != 0;
	case MCC_SKULL_MYTHIC: return (on & (1 << _h3_skull_mythic)) != 0;
	default: return FALSE;
	}
}

short h3_survival_wave_kind(void)
{
	if (h3v.bonus)
		return _h3_survival_wave_bonus;
	if (h3v.wave <= 0)
		return _h3_survival_wave_initial;
	return h3v.wave >= h3v.waves_per_round - 1 ? _h3_survival_wave_boss : _h3_survival_wave_main;
}

/* the map's campaign metagame scale (its globals' campaign metagame block, matg 0x1E8, 0x98 each: the player count
multipliers at 0xC - indexed by the difficulty, as ODST's campaign_metagame_get_player_count_scale does -, the primary
skulls' at 0x18, the secondary's at 0x24), read as the HUD is (h3_hud.c) */
static struct
{
	boolean read;
	float count[8], primary[9];
	long count_count, primary_count;
} h3vm;

/* the campaign metagame block of a globals tag at address: one element whose player count and primary skull multipliers'
blocks hold 4 and 9 reals, and a secondary skulls' block after them (7 reals on the Xbox 360, 5 in MCC's files). At ODST's
0x1E8 on the Xbox 360; MCC's globals are laid out otherwise (0x4A4 there), so it is looked for in the tag's first 0x1000
bytes where it is not at 0x1E8 */
static boolean h3vm_block(struct h3_cache *cache, unsigned long address, long *count, unsigned long *elements)
{
	unsigned long field;

	for (field = 0x1E8; field < 0x1000; field = field == 0x1E8 ? 0 : field + 4 == 0x1E8 ? 0x1EC : field + 4)
	{
		long n4, n9, n7;
		unsigned long b;

		if (h3_cache_block(cache, address + field, 0x98, count, elements) && *count == 1 &&
			h3_cache_block(cache, *elements + 0xC, 4, &n4, &b) && n4 == 4 && h3_cache_block(cache, *elements + 0x18, 4, &n9, &b) && n9 == 9 &&
			h3_cache_block(cache, *elements + 0x24, 4, &n7, &b) && n7 >= 1 && n7 <= 16)
		{
			if (field != 0x1E8)
				platform_log("h3 survival: the globals' campaign metagame block at %lx", field);
			return TRUE;
		}
	}
	return FALSE;
}

void h3_survival_metagame_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'matg', "globals\\globals"), count, n, k;
	unsigned long elements, list;
	struct h3_cache_tag t;

	memset(&h3vm, 0, sizeof(h3vm));
	h3vw_read(cache);
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address || !h3vm_block(cache, t.address, &count, &elements))
	{
		platform_log("h3 survival: no campaign metagame scale in the map's globals (tag %ld): kills score their points times the set's "
			"multiplier", tag);
		return;
	}
	if (h3_cache_block(cache, elements + 0xC, 4, &n, &list))
		for (k = 0; k < n && k < (long)NUMBEROF(h3vm.count); k++)
			h3vm.count[h3vm.count_count++] = h3_cache_readf(cache, list + 4 * (unsigned long)k);
	if (h3_cache_block(cache, elements + 0x18, 4, &n, &list))
		for (k = 0; k < n && k < (long)NUMBEROF(h3vm.primary); k++)
			h3vm.primary[h3vm.primary_count++] = h3_cache_readf(cache, list + 4 * (unsigned long)k);
	h3vm.read = TRUE;
	platform_log("h3 survival: metagame scale: %ld player count multipliers (%.2f %.2f %.2f %.2f), %ld primary skulls' (%.2f .. %.2f)",
		h3vm.count_count, h3vm.count[0], h3vm.count[1], h3vm.count[2], h3vm.count[3], h3vm.primary_count, h3vm.primary[0],
		h3vm.primary_count > 0 ? h3vm.primary[h3vm.primary_count - 1] : 0.0f);
}

/* the skulls on's bonus (the HUD's skull multiplier): the larger of 1 and the sum of their multipliers */
float h3_survival_skull_bonus(void)
{
	unsigned short skulls = h3_survival_skulls();
	float bonus = 0.0f;
	long k;

	for (k = 0; k < h3vm.primary_count; k++)
		if (skulls & (1u << k))
			bonus += h3vm.primary[k];
	return bonus < 1.0f ? 1.0f : bonus;
}

/* what a kill's points are multiplied by: ODST's campaign_metagame_get_score_scale for one player - the larger of 1 and the
skulls' bonus (the sum of the skulls on's multipliers), times the difficulty's multiplier, plus the set's and the bonus
round's multipliers the scripts set - kept to 10 bits over 0..256 as ODST keeps it. Without the map's scale: the set's
multiplier alone, as before */
static float h3v_score_scale(void)
{
	short game_difficulty_level_get(void);
	float scale;
	long difficulty = game_difficulty_level_get();

	if (!h3vm.read)
		return h3v.multiplier;
	scale = h3_survival_skull_bonus() * (difficulty >= 0 && difficulty < h3vm.count_count ? h3vm.count[difficulty] : 1.0f) +
		h3v.multiplier + h3v.bonus_multiplier;
	scale = scale < 0.0f ? 0.0f : scale > 256.0f ? 256.0f : scale;
	return (float)floor(scale / 256.0f * 1023.0f + 0.5f) * 256.0f / 1023.0f;
}

void h3_survival_award(long points)
{
	if (h3v.on && !h3v.over && points > 0)
		h3v.score += (long)((double)h3v_score_scale() * points + 0.5);
}

float h3_survival_score_scale(void)
{
	return h3v.on ? h3v_score_scale() : 1.0f;
}

boolean h3_survival_death(void)
{
	void players_respawn_at_checkpoint(void);

	if (!h3v.on)
		return FALSE;
	if (h3v.lives == 0)
	{
		/* (no life left: he stays dead. The level's scripts go on (h3_campaign.c) and end the game their own way: their
		survival_end_game waits for survival_players_dead, plays its lines and calls game_won) */
		if (!h3v.over)
			platform_log("h3 survival: no lives left: the game is over (set %d, round %d, wave %d, score %ld)", (int)h3v.set + 1,
				(int)h3v.round + 1, (int)h3v.wave + 1, h3v.score);
		h3v.over = TRUE;
		return TRUE;
	}
	/* (Iron: a dead player is not made again by the engine, and spends no life: the player stays dead until the scripts bring the dead
back - survival_mode_respawn_dead_players, as a wave or the bonus round ends -, as ODST's Firefight respawn waits
(the ODST decomp's campaign_metagame.cpp, survival_update_respawn)) */
	if (h3_survival_skull_on(_h3_skull_iron))
	{
		h3v.deaths++;
		platform_log("h3 survival: the player died under Iron: dead until the scripts bring the dead back (%ld lives)", h3v.lives);
		return TRUE;
	}
	if (h3v.lives > 0)
		h3v.lives--;
	h3v.deaths++;
	/* (made again without a revert: the engine's own respawn of dead players, the co-op game's; then armed as ODST arms a
	Firefight respawn) */
	{
		unsigned long dead = h3v_players_dead();

		players_respawn_at_checkpoint();
		h3v_spawn_equipment(dead, TRUE);
	}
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

#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"

long h3_characters_kill_points(char const *variant_tag_name);

/* a Firefight spawn's weapons: ODST's player_spawn gives a campaign game's player the starting profile of his campaign
slot (0..3), 4 on in Firefight and 8 on for a spawn that is not the map's first (the ODST decomp's players.cpp, player_spawn:
slot + 4 + 8 here), the first profile where the level has no such one. The engine's own respawn gave the first, which on
ODST's levels is the campaign's start */
static unsigned long h3v_players_dead(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long dead = 0;
	long slot = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && slot < 4)
	{
		if (player->unit_index == NONE)
			dead |= 1UL << slot;
		slot++;
	}
	return dead;
}

/* the players in the game, bit n the nth */
static unsigned long h3v_players_present(void)
{
	struct data_iterator iterator;
	unsigned long present = 0;
	long slot = 0;

	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator) != NULL && slot < 4)
		present |= 1UL << slot++;
	return present;
}

/* (which: the players armed, bit n the nth - those dead before a respawn, or those there at the game's first spawn (respawn
FALSE)) */
static void h3v_spawn_equipment(unsigned long which, boolean respawn)
{
	void player_add_equipment(long unit_index, short starting_profile_index, boolean reset_equipment);
	struct scenario *scenario = global_scenario_get();
	struct data_iterator iterator;
	struct player_datum *player;
	long slot = 0;

	if (!scenario)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && slot < 4)
	{
		short profile = (short)(slot + 4 + (respawn ? 8 : 0));

		if (profile >= scenario->starting_profiles.count)
			profile = 0;
		if ((which & (1UL << slot)) && player->unit_index != NONE && object_try_and_get(player->unit_index))
		{
			player_add_equipment(player->unit_index, profile, TRUE);
			if (log_on())
				platform_log("h3 survival: player %ld %s with starting profile %d", slot, respawn ? "respawned" : "begins", (int)profile);
		}
		slot++;
	}
}

/* (HALO_H3_SURVIVAL_LOG) the level's starting profiles, by number: their names and weapons */
static void h3v_profiles_log(void)
{
	struct scenario *scenario = global_scenario_get();
	long k;

	if (!scenario)
		return;
	for (k = 0; k < scenario->starting_profiles.count; k++)
	{
		struct scenario_starting_profile const *profile = TAG_BLOCK_GET_ELEMENT(&scenario->starting_profiles, k, struct scenario_starting_profile);

		platform_log("h3 survival: starting profile %ld '%.31s': %s, %s", k, profile->name,
			profile->primary_weapon.weapon.index != NONE ? tag_get_name(profile->primary_weapon.weapon.index) : "no weapon",
			profile->secondary_weapon.weapon.index != NONE ? tag_get_name(profile->secondary_weapon.weapon.index) : "no second");
	}
}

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
	/* (the game's first spawn: armed as ODST arms it, the first tick the player has a body) */
	if (!h3v_armed)
	{
		unsigned long present = h3v_players_present(), dead = h3v_players_dead();

		if (present & ~dead)
		{
			h3v_armed = TRUE;
			h3v_spawn_equipment(present & ~dead, FALSE);
		}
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
			h3_survival_award(h3v_watched[k].points);
			if (log_on())
				platform_log("h3 survival: a kill: %s, %d points (x%.2f): score %ld", tag_get_name(unit->definition_index),
					(int)h3v_watched[k].points, h3_survival_score_scale(), h3v.score);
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
	_value_zero,            /* (no debug round, no extras, no boons, no Flood wave, no dropship: 0) */
	_value_is_pregame,
	_value_can_start,
	_value_is_initial,
	_value_is_boss,
	_value_is_bonus,
	_value_wave_time_limit,
	_value_score,
	_value_set_count,
	_value_time_limit,
	_value_wave_squad,
	_value_wave_dropship,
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
	_statement_bonus_multiplier,
	_statement_respawn_dead,
	_statement_skull_primary,
	_statement_skull_secondary,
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
	{ "survival_mode_get_set_count", _value_set_count }, { "survival_mode_get_time_limit", _value_time_limit },
	{ "survival_mode_get_current_wave_time_limit", _value_wave_time_limit },
	{ "survival_mode_get_wave_squad", _value_wave_squad },
	{ "survival_mode_get_debug_bonus_round", _value_zero }, { "survival_mode_scenario_extras_enable", _value_zero },
	{ "survival_mode_scenario_boons_enable", _value_zero }, { "survival_mode_current_wave_is_flood", _value_zero },
	{ "survival_mode_current_wave_uses_dropship", _value_wave_dropship },
	{ "survival_mode_is_pregame", _value_is_pregame }, { "survival_mode_meets_set_start_requirements", _value_can_start },
	{ "survival_mode_current_wave_is_initial", _value_is_initial }, { "survival_mode_current_wave_is_boss", _value_is_boss },
	{ "survival_mode_current_wave_is_bonus", _value_is_bonus },
	{ "campaign_metagame_get_player_score", _value_score },
	{ "survival_mode_set_waves_per_round", _statement_waves_per_round }, { "survival_mode_set_rounds_per_set", _statement_rounds_per_set },
	{ "survival_mode_lives_set", _statement_lives }, { "survival_mode_set_multiplier_set", _statement_multiplier },
	{ "survival_mode_bonus_multiplier_set", _statement_bonus_multiplier },
	{ "survival_mode_set_pregame", _statement_pregame }, { "survival_mode_begin_new_set", _statement_new_set },
	{ "survival_mode_begin_new_wave", _statement_new_wave }, { "survival_mode_end_wave", _statement_end_wave },
	{ "survival_mode_end_set", _statement_end_set }, { "campaign_metagame_award_points", _statement_award },
	{ "chud_bonus_round_set_target_score", _statement_bonus_target },
	{ "chud_bonus_round_set_timer", _statement_bonus_timer_set }, { "chud_bonus_round_show_timer", _statement_bonus_timer_show },
	{ "chud_bonus_round_start_timer", _statement_bonus_timer_start },
	{ "skull_primary_enable", _statement_skull_primary }, { "skull_secondary_enable", _statement_skull_secondary },
	{ "survival_mode_event_new", _statement_nothing }, { "survival_mode_award_hero_medal", _statement_nothing },
	{ "survival_mode_respawn_dead_players", _statement_respawn_dead }, { "survival_mode_set_resurrection_squad_index", _statement_nothing },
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
	/* (seconds: the bonus round's - the game variant's, else the scripts' own k_survival_bonus_timer, 1800 ticks -; the other
	waves have none) */
	case _value_wave_time_limit:
		*value = !h3v.bonus ? 0.0f : h3vv.read && h3vv.bonus_seconds > 0 ? (float)h3vv.bonus_seconds : (float)H3_SURVIVAL_STAND_IN_BONUS_SECONDS;
		break;
	/* (the waves a game plays, 0 no limit - MCC's scripts count each wave and a set's bonus round against it, and end the game
	at it (survival_mode_end_cond_complete); a set is its rounds' waves and its bonus round -: the game variant's wave limit, else
	its set limit's waves) */
	case _value_set_count:
		*value = !h3vv.read ? 0.0f : h3vv.wave_limit > 0 ? (float)h3vv.wave_limit :
			(float)(h3vv.set_limit * (h3v.rounds_per_set * h3v.waves_per_round + 1));
		break;
	/* (minutes, 0 none: the scripts end the game when their round timer's seconds reach it - the game variant's) */
	case _value_time_limit: *value = h3vv.read ? (float)h3vv.time_limit_minutes : 0.0f; break;
	/* (the wave's squad type, h3_survival_waves.inc; 0 with no variant) */
	case _value_wave_squad: *value = h3v.wave_squad != NONE ? (float)h3v.wave_squad : 0.0f; break;
	/* (whether the wave comes by dropship: the high bit of the variant's 2-bit wave kind, read so - a STAND-IN reading: every wave of
	MCC's classic variant has kind 2. Off unless HALO_H3_SURVIVAL_DROPSHIPS=1: with it the scripts place the wave in limbo and load it
	into a Phantom, which this engine does not fly to ODST's drop points yet - 0, the wave placed where it stands) */
	case _value_wave_dropship: *value = h3vw_wave_dropship() ? 1.0f : 0.0f; break;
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
	case _statement_bonus_multiplier:
		h3v.bonus_multiplier = a;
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
			platform_log("h3 survival: set %d's bonus round begins (skulls %03x)", (int)h3v.set + 1, h3_survival_skulls());
		else
			platform_log("h3 survival: set %d, round %d, wave %d begins (%s; skulls %03x)", (int)h3v.set + 1, (int)h3v.round + 1, (int)h3v.wave + 1,
				h3v.wave == 0 ? "initial" : h3v.wave == h3v.waves_per_round - 1 ? "boss" : "main", h3_survival_skulls());
		h3v.wave_squad = h3vw_wave_type();
		h3vw_wave_log(h3v.wave_squad);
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
	/* (the scripts' skulls - the Xbox 360's files' way; MCC's take the game variant's, h3_survival_skulls -: a primary skull
	on or off) */
	case _statement_skull_primary:
		if (count > 1 && a >= 0.0f && a < 9.0f)
		{
			unsigned short bit = (unsigned short)(1u << (int)a);

			h3v_script_skulls = arguments[1] != 0.0f ? (unsigned short)(h3v_script_skulls | bit) : (unsigned short)(h3v_script_skulls & ~bit);
		}
		break;
	case _statement_skull_secondary:
		break;
	/* (the players who died with no life left while another lives - co-op - back in, as a wave ends or lives are given:
	the scripts' survival_add_lives, survival_announcements) */
	case _statement_respawn_dead:
	{
		void players_respawn_at_checkpoint(void);
		unsigned long present = h3v_players_present(), dead = h3v_players_dead() & present;

		/* (and the solo player dead under Iron, the game not over) */
		if (dead && ((present & ~dead) || (h3_survival_skull_on(_h3_skull_iron) && !h3v.over)))
		{
			players_respawn_at_checkpoint();
			h3v_spawn_equipment(dead, TRUE);
			platform_log("h3 survival: the dead players back in (%lx)", dead);
		}
		break;
	}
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
unsigned short h3_survival_skulls(void) { return 0; }
boolean h3_survival_mcc_skull(short skull) { (void)skull; return FALSE; }
boolean h3_survival_skull_on(short skull) { (void)skull; return FALSE; }
boolean h3_survival_tough_luck(void) { return FALSE; }
void h3_survival_metagame_read(struct h3_cache *cache) { (void)cache; }
float h3_survival_score_scale(void) { return 1.0f; }
float h3_survival_skull_bonus(void) { return 1.0f; }
void h3_survival_award(long points) { (void)points; }
void h3_survival_kills_update(void) { }
void h3_survival_event(char const *name) { (void)name; }
long h3_survival_event_count(void) { return 0; }
char const *h3_survival_event_name(long event) { (void)event; return NULL; }
long h3_survival_event_shown(long *ticks) { (void)ticks; return NONE; }
boolean h3_survival_type_lists_template(short type, long template_tag) { (void)type; (void)template_tag; return FALSE; }
char const *h3_survival_type_name(short type) { (void)type; return NULL; }
long h3_survival_type_templates(short type) { (void)type; return 0; }
long h3_survival_type_template(short type, long j, short *most, short *fewest) { (void)type; (void)j; *most = *fewest = 0; return NONE; }
boolean h3_survival_death(void) { return FALSE; }
long h3_survival_bonus_ticks_left(void) { return 0; }

#endif
