/*
H3_SPEC_AI.C

port: Halo 3's AI rules from the written Halo 3 behaviour specs ("spec
h3/<file> <rule>": plain rules and numbers measured on the retail game; the
spec files are not in this repository), built in the clean-room builder
round 2. On a Halo 3 campaign level only; HALO_H3_SPEC_RULES=0 turns every
rule here off (as h3_spec_rules.c's), HALO_H3_SPEC_AI=0 these alone.

This engine's actors fight with their own firing states (holding, bursting,
pausing); the rules here set what Halo 3's characters do inside them:
- bursts per character and weapon: rounds a burst, ticks between rounds,
  the pause between bursts (spec h3/ai-model.md AM-7; ai-grunt.md G-5,
  ai-jackal.md J-2, ai-brute.md B-2, ai-allies.md AL-3), counted on the
  actor's own trigger pulls each tick (h3_spec_ai_update, after the
  actors' updates);
- accuracy (hits a round on the player, AM-8) by the variants' error angle;
- grenade rates (AM-11, G-7, B-4) by the variants' throw check delay;
- the Brute's close-range charge and melee every 37-60 ticks (B-5) by its
  variant's charge range and its character's melee delay;
- no panic when the leaders (Brutes) die (G-9, J-6);
- Halo 3's combat status 0..9 (AM-1..AM-5, G-8) as a reported value
  derived from this engine's perception, logged (HALO_H3_SPEC_AI_LOG=1).
*/

#include "cseries.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/props.h"
#include "ai/actor_definitions.h"
#include "memory/data.h"
#include "tag_files/tag_groups.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);

enum
{
	SA_MAXIMUM_QUANTILES = 5,
	SA_MAXIMUM_HISTOGRAM = 12,
};

/* one character with one weapon: its bursts as Halo 3 fires them */
struct sa_rule
{
	char const *character;      /* the character's name, or its start when it ends in '*' */
	char const *weapon;
	char const *cite;
	/* rounds a burst: a histogram (counts of 1, 2, ...) when given, else
	piecewise-linear quantiles p0/p10/p50/p90/p100 */
	short histogram[SA_MAXIMUM_HISTOGRAM];
	float rounds[SA_MAXIMUM_QUANTILES];
	/* ticks between rounds: a cycle (0 ends it) or weighted choices */
	short interval_cycle[6];
	short interval_values[3];
	float interval_weights[3];
	/* the pause, trigger off -> on: quantiles p0/p10/p50/p90/p100, ticks */
	float pause[SA_MAXIMUM_QUANTILES];
	/* the error angle (degrees) and the grenade check delay (seconds, 0 the
	variant's own) */
	float error_degrees;
	float grenade_delay;
	float grenade_chance;
};

/* (p0 and p100 are not in the spec: INFERRED ends for the quantile lines) */
static struct sa_rule const sa_rules[] =
{
	/* spec h3/ai-model.md AM-7, ai-grunt.md G-5: plasma pistol, median 4
	rounds (n=70: 5 x18, 4 x17, 1/2/3 x8 each, 6 x7, 4 of 7..10 - INFERRED
	split 7 x2, 8 x1, 10 x1), 7.2 ticks apart (p10 7, p90 8: a 7,7,8,7,7
	cycle), pause median 20 (p10 4, p90 106); G-7 grenades about one a Grunt
	per 20-30 s of fighting */
	{ "grunt*", "plasma_pistol", "AM-7 G-5", { 8, 8, 8, 17, 18, 7, 2, 1, 0, 1 }, { 0 }, { 7, 7, 8, 7, 7, 0 }, { 0 }, { 0 },
		{ 2.0f, 4.0f, 20.0f, 106.0f, 150.0f }, 1.75f, 5.0f, 0.0f },
	/* spec h3/ai-jackal.md J-2: median 6 rounds (p10 4, p90 9, max 10), 5-7
	ticks apart (median 5: INFERRED weights 0.6/0.25/0.15), pause median 68
	(p10 42, p90 215) */
	{ "jackal", "plasma_pistol", "AM-7 J-2", { 0 }, { 3.0f, 4.0f, 6.0f, 9.0f, 10.0f }, { 0 }, { 5, 6, 7 }, { 0.6f, 0.25f, 0.15f },
		{ 30.0f, 42.0f, 68.0f, 215.0f, 260.0f }, 1.75f, 0.0f, 0.0f },
	{ "jackal_major", "plasma_pistol", "AM-7 J-2", { 0 }, { 3.0f, 4.0f, 6.0f, 9.0f, 10.0f }, { 0 }, { 5, 6, 7 }, { 0.6f, 0.25f, 0.15f },
		{ 30.0f, 42.0f, 68.0f, 215.0f, 260.0f }, 1.75f, 0.0f, 0.0f },
	/* spec h3/ai-brute.md B-2: spike rifle, median 6 spikes (p10 2, p90 9, max
	11), 5 ticks apart (4-6: INFERRED weights 0.15/0.7/0.15), pause median 39
	(p10 7, p90 162); B-4 a spike grenade every ~12-20 s of close fighting */
	{ "brute*", "spike_rifle", "AM-7 B-2", { 0 }, { 1.0f, 2.0f, 6.0f, 9.0f, 11.0f }, { 0 }, { 4, 5, 6 }, { 0.15f, 0.7f, 0.15f },
		{ 4.0f, 7.0f, 39.0f, 162.0f, 200.0f }, 0.75f, 4.0f, 0.0f },
	/* spec h3/ai-allies.md AL-3: ODSTs' assault rifle, 9-10 rounds 3 ticks
	apart, pauses ~107 (n=4: INFERRED spread 95..120) */
	{ "marine_odst", "assault_rifle", "AL-3", { 0 }, { 9.0f, 9.0f, 9.5f, 10.0f, 10.0f }, { 3, 0 }, { 0 }, { 0 },
		{ 95.0f, 100.0f, 107.0f, 114.0f, 120.0f }, 0.0f, 0.0f, 0.0f },
};

#define SA_RULE_COUNT ((long)NUMBEROF(sa_rules))
#define SA_GAP_TICKS 11

/* per actor (by its absolute index) */
static struct
{
	long actor_index;
	short rule;                 /* NONE: none of the rules */
	short previous_fire_state;
	short previous_trigger_delay;
	short rounds_wanted, rounds_fired, interval_step;
	long burst_tick, last_round_tick;
	/* Halo 3's combat status, reported */
	short h3_status;
	long h3_status_tick;
	long target_unit;
	long target_lost_tick;
	long under_fire_until;
	long target_died_tick;
	long last_melee_time;
	real last_shield, last_body;
	long bursts, rounds;
} sa_actors[MAXIMUM_ACTORS];

static struct
{
	short on;                   /* -1: not asked yet */
	short log;
	unsigned long variants_generation;
	long variants_set;
} sa = { .on = -1, .variants_generation = ~0UL };

boolean h3_spec_ai(void)
{
	if (sa.on < 0)
	{
		sa.on = !(getenv("HALO_H3_SPEC_AI") && !atoi(getenv("HALO_H3_SPEC_AI")));
		sa.log = getenv("HALO_H3_SPEC_AI_LOG") && atoi(getenv("HALO_H3_SPEC_AI_LOG"));
	}
	return sa.on && h3_spec_rules() && !game_engine_running();
}

/* (tests, h3_characters.c) HALO_H3_SQUADS_ONLY=prefix,prefix..: a squad
whose name begins with one of them is made, no other */
boolean h3_spec_squad_wanted(char const *name)
{
	char const *list = getenv("HALO_H3_SQUADS_ONLY");
	char const *p;

	if (!list || !*list)
		return TRUE;
	for (p = list; *p; )
	{
		size_t length = strcspn(p, ",");

		if (length && !strncmp(name, p, length))
			return TRUE;
		p += length;
		if (*p == ',')
			p++;
	}
	return FALSE;
}

/* ---------- a deterministic draw (not the game's random seed: these rules
draw their own, so the game's sequence is the engine's) */

static real sa_draw(unsigned long a, unsigned long b, unsigned long c)
{
	unsigned long h = a * 0x9E3779B1UL ^ (b + 0x7F4A7C15UL) * 0x85EBCA6BUL ^ c * 0xC2B2AE35UL;

	h ^= h >> 15;
	h *= 0x2C1B3C6DUL;
	h ^= h >> 12;
	h *= 0x297A2D39UL;
	h ^= h >> 15;
	return (real)(h & 0xFFFFFFUL) / 16777216.0f;
}

/* a value from five quantiles (p0, p10, p50, p90, p100), a line between */
static real sa_quantile(float const *q, real u)
{
	static real const at[SA_MAXIMUM_QUANTILES] = { 0.0f, 0.1f, 0.5f, 0.9f, 1.0f };
	short k;

	for (k = 1; k < SA_MAXIMUM_QUANTILES; k++)
	{
		if (u <= at[k])
			return q[k - 1] + (q[k] - q[k - 1]) * (u - at[k - 1]) / (at[k] - at[k - 1]);
	}
	return q[SA_MAXIMUM_QUANTILES - 1];
}

static short sa_rounds_draw(struct sa_rule const *rule, real u)
{
	long total = 0, k, sum = 0;

	for (k = 0; k < SA_MAXIMUM_HISTOGRAM; k++)
		total += rule->histogram[k];
	if (total > 0)
	{
		for (k = 0; k < SA_MAXIMUM_HISTOGRAM; k++)
		{
			sum += rule->histogram[k];
			if (u * total < sum)
				return (short)(k + 1);
		}
		return SA_MAXIMUM_HISTOGRAM;
	}
	return (short)MAX(1, (long)floorf(sa_quantile(rule->rounds, u) + 0.5f));
}

static short sa_interval_draw(struct sa_rule const *rule, short step, real u)
{
	short cycle = 0;

	while (cycle < 6 && rule->interval_cycle[cycle] > 0)
		cycle++;
	if (cycle > 0)
		return rule->interval_cycle[step % cycle];
	if (u < rule->interval_weights[0])
		return rule->interval_values[0];
	if (u < rule->interval_weights[0] + rule->interval_weights[1])
		return rule->interval_values[1];
	return rule->interval_values[2];
}

/* ---------- the variants and characters, once a level */

static boolean sa_name_matches(char const *pattern, char const *name, size_t length)
{
	size_t p = strlen(pattern);

	if (p && pattern[p - 1] == '*')
		return length >= p - 1 && !strncmp(pattern, name, p - 1);
	return length == p && !strncmp(pattern, name, p);
}

/* "h3\ai\<character> <weapon> <n>" (h3_characters.c's variant names) */
static short sa_rule_of_name(char const *tag_name)
{
	char const *name, *space, *weapon_end;
	long r;

	if (!tag_name || strncmp(tag_name, "h3\\ai\\", 6))
		return NONE;
	name = tag_name + 6;
	space = strchr(name, ' ');
	if (!space)
		return NONE;
	weapon_end = strchr(space + 1, ' ');
	if (!weapon_end)
		weapon_end = space + 1 + strlen(space + 1);
	for (r = 0; r < SA_RULE_COUNT; r++)
	{
		if (sa_name_matches(sa_rules[r].character, name, (size_t)(space - name)) &&
			strlen(sa_rules[r].weapon) == (size_t)(weapon_end - space - 1) &&
			!strncmp(sa_rules[r].weapon, space + 1, (size_t)(weapon_end - space - 1)))
		{
			return (short)r;
		}
	}
	return NONE;
}

/* (tests) HALO_H3_SPEC_AI_ERROR=r:deg,r:deg.. the error angle of rule r */
static float sa_error_degrees(short r)
{
	char const *setting = getenv("HALO_H3_SPEC_AI_ERROR");
	char const *p;

	for (p = setting; p && *p; )
	{
		int rule;
		float degrees;

		if (sscanf(p, "%d:%f", &rule, &degrees) == 2 && rule == r)
			return degrees;
		p = strchr(p, ',');
		if (p)
			p++;
	}
	return sa_rules[r].error_degrees;
}

/* spec h3/ai-brute.md B-5: the nearer Brute (3.1 wu) charged and meleed,
the other (4.0 wu) backed away: a charge range between (INFERRED 3.5); its
melees 37-60 ticks apart (median 43, min 37): the melee delay 37 ticks (the
engine's own charge adds the rest - measured) */
#define SA_BRUTE_CHARGE_RANGE 3.5f
#define SA_BRUTE_MELEE_DELAY (37.0f / 30.0f)

static void sa_variants_update(void)
{
	extern unsigned long halo_map_generation;
	struct tag_iterator tags;
	long tag_index;

	if (sa.variants_generation == halo_map_generation)
		return;
	sa.variants_generation = halo_map_generation;
	sa.variants_set = 0;
	tag_iterator_new(&tags, 'actv');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		struct actor_variant_definition *variant = (struct actor_variant_definition *)tag_get('actv', tag_index);
		short r = sa_rule_of_name(name);
		size_t length = name ? strlen(name) : 0;

		/* spec h3/ai-brute.md B-5: every Brute charges inside 3.5 wu */
		if (name && !strncmp(name, "h3\\ai\\brute", 11) && length)
		{
			variant->ranged_combat.melee_range = SA_BRUTE_CHARGE_RANGE;
			variant->ranged_combat.melee_abort_range = MAX(variant->ranged_combat.melee_abort_range, SA_BRUTE_CHARGE_RANGE + 1.0f);
		}
		if (r == NONE)
			continue;
		{
			struct sa_rule const *rule = &sa_rules[r];
			short first = rule->interval_cycle[0] > 0 ? rule->interval_cycle[0] : rule->interval_values[0];
			float error = sa_error_degrees(r);

			/* (the engine's own pull spacing the rule's first interval; the
			rules here end each burst and set each pull's next) */
			variant->ranged_combat.rate_of_fire = first > 0 ? (real)TICKS_PER_SECOND / first : variant->ranged_combat.rate_of_fire;
			variant->ranged_combat.burst_geometry.burst_duration_lower_bound = 10.0f;
			variant->ranged_combat.burst_geometry.burst_duration_upper_bound = 10.0f;
			if (error > 0.0f)
				variant->ranged_combat.projectile_error_angle = error * 0.017453292f;
			if (rule->grenade_delay > 0.0f)
				variant->grenade_combat.throw_grenade_delay = rule->grenade_delay;
			if (rule->grenade_chance > 0.0f)
				variant->grenade_combat.throw_grenade_chance = rule->grenade_chance;
			if (getenv("HALO_H3_SPEC_AI_GRENADE_DELAY"))
				variant->grenade_combat.throw_grenade_delay = (real)atof(getenv("HALO_H3_SPEC_AI_GRENADE_DELAY"));
			sa.variants_set++;
			if (sa.log)
				platform_log("h3 spec ai: %s: rule %d (%s): rate %.2f, error %.2f deg, grenades every %.1f s at %.2f, melee range %.1f",
					name, (int)r, rule->cite, variant->ranged_combat.rate_of_fire, variant->ranged_combat.projectile_error_angle * 57.29578f,
					variant->grenade_combat.throw_grenade_delay, variant->grenade_combat.throw_grenade_chance, variant->ranged_combat.melee_range);
		}
	}
	tag_iterator_new(&tags, 'actr');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		struct actor_definition *definition = (struct actor_definition *)tag_get('actr', tag_index);

		if (!name || strncmp(name, "h3\\ai\\", 6))
			continue;
		/* spec h3/ai-grunt.md G-9, ai-jackal.md J-6: no flee when both Brutes
		die (Normal): neither the leader's death nor a friend's panics them */
		if (!strncmp(name + 6, "grunt", 5) || !strncmp(name + 6, "jackal", 6))
		{
			definition->panic.panic_chance_leader_type_killed = 0.0f;
			definition->panic.panic_chance_friend_killed = 0.0f;
		}
		/* spec h3/ai-brute.md B-5: melees 37 ticks apart at the least */
		if (!strncmp(name + 6, "brute", 5))
			definition->berserk.melee_attack_delay_timer = SA_BRUTE_MELEE_DELAY;
	}
	if (sa.log)
		platform_log("h3 spec ai: %ld variants on the spec's bursts", sa.variants_set);
}

/* ---------- Halo 3's combat status (spec h3/ai-model.md section 1), reported

From this engine's: asleep 0; none 1 (2 after a fight); wary 3; investigate
and definite 4; certain 6 (had the target, out of sight); clear line 8;
visible 8; dangerous 9; and the timed rules: under fire (shot or a hit) 9
for 15-30 ticks then 8 (AM-3); the target dies: 3 the next tick, 2 the tick
after (AM-4); the target lost: 7 for a tick, 8, then 6 after 11 ticks, 4
after 29, 2 after 334 (G-8). */

enum
{
	SA_ENGINE_NONE = 0,
	SA_ENGINE_WARY,
	SA_ENGINE_INVESTIGATE,
	SA_ENGINE_DEFINITE,
	SA_ENGINE_CERTAIN,
	SA_ENGINE_CLEAR_LOS,
	SA_ENGINE_DANGEROUS,
	SA_ENGINE_VISIBLE,
	SA_MODE_ASLEEP = 1,
};

static short sa_status_of(long absolute, struct actor_datum *actor, struct unit_datum *unit, long tick)
{
	short engine = actor->state.combat_status;
	long lost;

	if (actor->state.mode == SA_MODE_ASLEEP)
		return 0;
	if (sa_actors[absolute].target_died_tick != NONE)
	{
		long since = tick - sa_actors[absolute].target_died_tick;

		if (since <= 1)
			return 3;
		if (engine < SA_ENGINE_CERTAIN)
			return 2;
	}
	if (unit && sa_actors[absolute].under_fire_until >= tick && engine >= SA_ENGINE_CERTAIN)
		return 9;
	lost = sa_actors[absolute].target_lost_tick;
	if (lost != NONE && engine >= SA_ENGINE_DEFINITE)
	{
		long since = tick - lost;

		if (since == 0)
			return 7;
		if (since < 11)
			return 8;
		if (since < 29)
			return 6;
		if (since < 334)
			return 4;
		return 2;
	}
	switch (engine)
	{
	case SA_ENGINE_NONE:
		return actor->state.been_in_combat ? 2 : 1;
	case SA_ENGINE_WARY:
		return 3;
	case SA_ENGINE_INVESTIGATE:
	case SA_ENGINE_DEFINITE:
		return 4;
	case SA_ENGINE_CERTAIN:
		return 6;
	case SA_ENGINE_DANGEROUS:
		return 9;
	default:
		return 8;
	}
}

/* (tests) the reported status of an actor, -1 none */
short h3_spec_ai_status(long actor_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (absolute < 0 || absolute >= MAXIMUM_ACTORS || sa_actors[absolute].actor_index != actor_index)
		return -1;
	return sa_actors[absolute].h3_status;
}

/* ---------- each tick, after the actors' updates (hs_update's time) */

static void sa_actor_new(long absolute, long actor_index, struct actor_datum *actor)
{
	memset(&sa_actors[absolute], 0, sizeof(sa_actors[absolute]));
	sa_actors[absolute].actor_index = actor_index;
	sa_actors[absolute].rule = actor->meta.variant_definition_index != NONE ?
		sa_rule_of_name(tag_get_name(actor->meta.variant_definition_index)) : NONE;
	sa_actors[absolute].previous_fire_state = actor->control.fire_state;
	sa_actors[absolute].previous_trigger_delay = actor->control.trigger_delay_timer;
	sa_actors[absolute].h3_status = -1;
	sa_actors[absolute].target_unit = NONE;
	sa_actors[absolute].target_lost_tick = NONE;
	sa_actors[absolute].target_died_tick = NONE;
	sa_actors[absolute].under_fire_until = NONE;
	sa_actors[absolute].last_melee_time = actor->emotions.last_melee_attack_time;
	sa_actors[absolute].last_shield = sa_actors[absolute].last_body = -1.0f;
	if (sa.log)
		platform_log("h3 spec ai: actor %lx variant %lx (%s): rule %d", (unsigned long)actor_index,
			(unsigned long)actor->meta.variant_definition_index, actor->meta.variant_definition_index != NONE ?
			tag_get_name(actor->meta.variant_definition_index) : "-", (int)sa_actors[absolute].rule);
}

static void sa_bursts(long absolute, long actor_index, struct actor_datum *actor, long tick)
{
	struct sa_rule const *rule;
	short state = actor->control.fire_state;
	short timer = actor->control.trigger_delay_timer;
	short previous = sa_actors[absolute].previous_fire_state;
	boolean pulled;

	if (sa_actors[absolute].rule == NONE)
		return;
	rule = &sa_rules[sa_actors[absolute].rule];
	/* spec h3/ai-brute.md B-5: a Brute with its target in reach never went
	back to shooting: no burst while in the charge range (the engine's charge
	check waits for the trigger to be off), the pause held there */
	if (rule->character[0] == 'b' && actor->state.action != _actor_action_charge && actor->target.target_prop_index != NONE &&
		prop_get(actor->target.target_prop_index)->distance <= SA_BRUTE_CHARGE_RANGE)
	{
		if (state == _actor_fire_state_bursting)
			actor->control.fire_state_timer = 0;
		else if (state == _actor_fire_state_pausing && actor->control.fire_state_timer < 2)
			actor->control.fire_state_timer = 2;
	}
	/* (the engine pulls when its delay ran out, and sets it again: it rose) */
	pulled = state == _actor_fire_state_bursting && timer > MAX(sa_actors[absolute].previous_trigger_delay - 1, 0);
	if (state == _actor_fire_state_bursting && previous != _actor_fire_state_bursting)
	{
		/* a burst begins: its rounds drawn (AM-7) */
		sa_actors[absolute].rounds_wanted = sa_rounds_draw(rule, sa_draw((unsigned long)actor_index, (unsigned long)tick, 1));
		sa_actors[absolute].rounds_fired = 0;
		sa_actors[absolute].burst_tick = tick;
		sa_actors[absolute].bursts++;
		actor->control.fire_state_timer = 300;
	}
	if (pulled)
	{
		short interval = sa_interval_draw(rule, sa_actors[absolute].interval_step++, sa_draw((unsigned long)actor_index, (unsigned long)tick, 2));

		sa_actors[absolute].rounds_fired++;
		sa_actors[absolute].rounds++;
		sa_actors[absolute].last_round_tick = tick;
		actor->control.trigger_delay_timer = interval;
		if (sa_actors[absolute].rounds_fired >= sa_actors[absolute].rounds_wanted)
		{
			/* its last round: the burst ends (the engine pauses next tick) */
			actor->control.fire_state_timer = 0;
			if (sa.log)
				platform_log("h3 spec ai: burst %ld actor %lx rule %d: %d rounds in %ld ticks", tick, (unsigned long)actor_index,
					(int)sa_actors[absolute].rule, (int)sa_actors[absolute].rounds_fired, tick - sa_actors[absolute].burst_tick);
		}
		else if (actor->control.fire_state_timer < interval + 2)
			actor->control.fire_state_timer = (short)(interval + 2);
	}
	/* (a burst is the trigger's: when the actor stopped pulling - its aim
	not on, its line blocked - for more than a round's gap and 3 ticks, its
	burst ends there, as the counted bursts of AM-7 end at the trigger) */
	if (!pulled && state == _actor_fire_state_bursting && sa_actors[absolute].rounds_fired > 0 &&
		tick - sa_actors[absolute].last_round_tick > SA_GAP_TICKS)
	{
		actor->control.fire_state_timer = 0;
		if (sa.log)
			platform_log("h3 spec ai: burst %ld actor %lx rule %d: cut at %d rounds of %d (no pull for %ld ticks)", tick,
				(unsigned long)actor_index, (int)sa_actors[absolute].rule, (int)sa_actors[absolute].rounds_fired,
				(int)sa_actors[absolute].rounds_wanted, tick - sa_actors[absolute].last_round_tick);
	}
	if (state == _actor_fire_state_pausing && previous == _actor_fire_state_bursting)
	{
		/* the pause, trigger off -> on (AM-7) */
		short pause = (short)MAX(1.0f, floorf(sa_quantile(rule->pause, sa_draw((unsigned long)actor_index, (unsigned long)tick, 3)) + 0.5f));

		actor->control.fire_state_timer = pause;
		if (sa.log)
			platform_log("h3 spec ai: pause %ld actor %lx rule %d: %d ticks", tick, (unsigned long)actor_index,
				(int)sa_actors[absolute].rule, (int)pause);
	}
	sa_actors[absolute].previous_fire_state = actor->control.fire_state;
	sa_actors[absolute].previous_trigger_delay = actor->control.trigger_delay_timer;
}

static void sa_status(long absolute, long actor_index, struct actor_datum *actor, long tick)
{
	struct unit_datum *unit = actor->meta.unit_index != NONE ? (struct unit_datum *)object_try_and_get(actor->meta.unit_index) : NULL;
	long target = NONE;
	short status;

	if (actor->target.target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_get(actor->target.target_prop_index);

		target = prop->unit_index;
		if (prop->enemy && sa_actors[absolute].target_unit == target && prop->last_visible_time != tick &&
			prop->last_visible_time != tick - 1 && sa_actors[absolute].target_lost_tick == NONE)
		{
			sa_actors[absolute].target_lost_tick = tick;
		}
		if (prop->last_visible_time >= tick - 1)
			sa_actors[absolute].target_lost_tick = NONE;
	}
	/* the target dies (AM-4) */
	if (sa_actors[absolute].target_unit != NONE && sa_actors[absolute].target_died_tick == NONE)
	{
		struct object_datum *was = object_try_and_get(sa_actors[absolute].target_unit);

		if (!was || TEST_FLAG(was->object.damage_flags, _object_dead_bit))
			sa_actors[absolute].target_died_tick = tick;
	}
	if (target != NONE && target != sa_actors[absolute].target_unit)
	{
		sa_actors[absolute].target_unit = target;
		sa_actors[absolute].target_died_tick = NONE;
		sa_actors[absolute].target_lost_tick = NONE;
	}
	/* under fire: hit (AM-3: 9, back to 8 in 15-30 ticks - INFERRED 22) */
	if (unit)
	{
		if (sa_actors[absolute].last_shield >= 0.0f && (unit->object.shield_vitality < sa_actors[absolute].last_shield - 1e-6f ||
			unit->object.body_vitality < sa_actors[absolute].last_body - 1e-6f))
		{
			sa_actors[absolute].under_fire_until = tick + 22;
		}
		sa_actors[absolute].last_shield = unit->object.shield_vitality;
		sa_actors[absolute].last_body = unit->object.body_vitality;
	}
	status = sa_status_of(absolute, actor, unit, tick);
	if (status != sa_actors[absolute].h3_status)
	{
		if (sa.log)
			platform_log("h3 spec ai: status %ld actor %lx %d -> %d (engine %d, mode %d, action %d) after %ld", tick, (unsigned long)actor_index,
				(int)sa_actors[absolute].h3_status, (int)status, (int)actor->state.combat_status, (int)actor->state.mode,
				(int)actor->state.action, sa_actors[absolute].h3_status_tick ? tick - sa_actors[absolute].h3_status_tick : 0L);
		sa_actors[absolute].h3_status = status;
		sa_actors[absolute].h3_status_tick = tick;
	}
	/* (the melees, for the B-5 cadence) */
	if (actor->emotions.last_melee_attack_time != sa_actors[absolute].last_melee_time &&
		actor->emotions.last_melee_attack_time != sa_actors[absolute].last_melee_time + 1)
	{
		if (sa.log)
			platform_log("h3 spec ai: melee %ld actor %lx (%ld after the last)", tick, (unsigned long)actor_index,
				sa_actors[absolute].last_melee_time != NONE ? actor->emotions.last_melee_attack_time - sa_actors[absolute].last_melee_time : -1L);
		sa_actors[absolute].last_melee_time = actor->emotions.last_melee_attack_time;
	}
}

H2_ALIGN void h3_spec_ai_update(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long tick;

	if (!h3_spec_ai() || !actor_data)
		return;
	sa_variants_update();
	tick = (long)game_time_get();
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
			continue;
		if (sa_actors[absolute].actor_index != iterator.datum_index)
			sa_actor_new(absolute, iterator.datum_index, actor);
		sa_bursts(absolute, iterator.datum_index, actor, tick);
		sa_status(absolute, iterator.datum_index, actor, tick);
	}
}

#else

void h3_spec_ai_update(void)
{
}

boolean h3_spec_squad_wanted(char const *name)
{
	(void)name;
	return TRUE;
}

#endif
