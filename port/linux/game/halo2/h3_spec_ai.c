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
- Grunts flee with the chances of G-12 (0.25 a leader killed, 0.2 a friend);
  Jackals do not (J-6);
- Halo 3's combat status 0..9 (AM-1..AM-5, G-8) as a reported value
  derived from this engine's perception, logged (HALO_H3_SPEC_AI_LOG=1).
*/

#include "cseries.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_globals.h"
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

/* one character with one weapon: its bursts as Halo 3 fires them.
spec h3/ai-model.md section 8 (round 2, disc data): each AI weapon's pattern
has one value at accuracy 0 and one at accuracy 1 (interpolated): trigger
pulls a second, burst length and pause between bursts (seconds, drawn
between the bounds), aim error; section 8's accuracy rises from a low to a
high bound over a time while the actor keeps its target (by difficulty). The
measured round-1 bursts (AM-7: Grunt plasma pistol ~7 ticks between rounds,
Brute spike 5, Jackal 5-7) fit these; round 1's "pause median 20" was the
gap between pulls inside a burst. */
struct sa_rule
{
	char const *character;      /* the character's name, or its start when it ends in '*' ("*": any) */
	char const *weapon;
	char const *cite;
	float rate[2];              /* trigger pulls a second at accuracy 0 / 1 (0: the weapon's own, held) */
	float burst[2][2];          /* burst length (s): [accuracy 0][lower, upper], [accuracy 1][lower, upper] */
	float pause[2][2];          /* pause between bursts (s), the same */
	float error[2];             /* aim error (deg) at accuracy 0 / 1; 0: the variant's own or error_degrees */
	/* (round 1, kept: the hit rate on the player (AM-8) by a fixed error
	angle, and the grenade check delay (seconds, 0 the variant's own)) */
	float error_degrees;
	float grenade_delay;
	float grenade_chance;
	short held_interval;        /* ticks between rounds of a held automatic weapon (rate 0) */
};

static struct sa_rule const sa_rules[] =
{
	/* ai-model.md 8: plasma pistol 4 -> 9 pulls/s, bursts 0.8-1.6 s, pauses
	2-3.6 -> 1.6-3.2 s; G-7 a grenade per Grunt per 20-30 s (delay 5 s) */
	{ "grunt*", "plasma_pistol", "AM 8 / G-5", { 4.0f, 9.0f }, { { 0.8f, 1.6f }, { 0.8f, 1.6f } }, { { 2.0f, 3.6f }, { 1.6f, 3.2f } },
		{ 0.0f, 0.0f }, 1.75f, 5.0f, 0.0f, 0 },
	{ "jackal*", "plasma_pistol", "AM 8 / J-2", { 4.0f, 9.0f }, { { 0.8f, 1.6f }, { 0.8f, 1.6f } }, { { 2.0f, 3.6f }, { 1.6f, 3.2f } },
		{ 0.0f, 0.0f }, 1.75f, 0.0f, 0.0f, 0 },
	/* spike rifle 6 -> 10 pulls/s, bursts 0.6-1.6 s, pauses 1.4-2.8 s; B-4
	a spike grenade every ~12-20 s close (delay 4 s) */
	{ "brute*", "spike_rifle", "AM 8 / B-2", { 6.0f, 10.0f }, { { 0.6f, 1.6f }, { 0.6f, 1.6f } }, { { 1.4f, 2.8f }, { 1.4f, 2.8f } },
		{ 0.0f, 0.0f }, 0.75f, 4.0f, 0.0f, 0 },
	{ "*", "plasma_pistol", "AM 8", { 4.0f, 9.0f }, { { 0.8f, 1.6f }, { 0.8f, 1.6f } }, { { 2.0f, 3.6f }, { 1.6f, 3.2f } },
		{ 0.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 0 },
	{ "*", "spike_rifle", "AM 8", { 6.0f, 10.0f }, { { 0.6f, 1.6f }, { 0.6f, 1.6f } }, { { 1.4f, 2.8f }, { 1.4f, 2.8f } },
		{ 0.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 0 },
	/* battle rifle and carbine 3 -> 5.5 pulls/s (a pull = the weapon's own
	burst), bursts 0.25-0.45 -> 0.4-0.6 s, pauses 1.2-1.4 -> 0.9-1.2 s,
	error 0.5 -> 0.2 deg */
	{ "*", "battle_rifle", "AM 8", { 3.0f, 5.5f }, { { 0.25f, 0.45f }, { 0.4f, 0.6f } }, { { 1.2f, 1.4f }, { 0.9f, 1.2f } },
		{ 0.5f, 0.2f }, 0.0f, 0.0f, 0.0f, 0 },
	{ "*", "covenant_carbine", "AM 8", { 3.0f, 5.5f }, { { 0.25f, 0.45f }, { 0.4f, 0.6f } }, { { 1.2f, 1.4f }, { 0.9f, 1.2f } },
		{ 0.5f, 0.2f }, 0.0f, 0.0f, 0.0f, 0 },
	/* sniper 1 -> 2, bursts 0.5-1.5 -> 1.5, pauses 5-7 -> 4-6; beam rifle the
	same, pauses 5-7 -> 3-4.5 */
	{ "*", "sniper_rifle", "AM 8", { 1.0f, 2.0f }, { { 0.5f, 1.5f }, { 1.5f, 1.5f } }, { { 5.0f, 7.0f }, { 4.0f, 6.0f } },
		{ 0.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 0 },
	{ "*", "beam_rifle", "AM 8", { 1.0f, 2.0f }, { { 0.5f, 1.5f }, { 1.5f, 1.5f } }, { { 5.0f, 7.0f }, { 3.0f, 4.5f } },
		{ 0.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 0 },
	/* brute shot 1 -> 3, bursts 0.1-1.2 -> 0.9-2, pauses 3-4 -> 2-3, error 3 -> 0 */
	{ "*", "brute_shot", "AM 8", { 1.0f, 3.0f }, { { 0.1f, 1.2f }, { 0.9f, 2.0f } }, { { 3.0f, 4.0f }, { 2.0f, 3.0f } },
		{ 3.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 0 },
	/* assault rifle held (full auto, 3 ticks: weapons.md), bursts 0.6-1.6 ->
	0.5-0.7 s, pauses 1.4-2.8 -> 0.3-0.6 s (ODSTs: ai-allies.md AL-3) */
	{ "*", "assault_rifle", "AM 8 / AL-3", { 0.0f, 0.0f }, { { 0.6f, 1.6f }, { 0.5f, 0.7f } }, { { 1.4f, 2.8f }, { 0.3f, 0.6f } },
		{ 0.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 3 },
	/* magnum 1.5 -> 2.5 pulls/s (no burst values: one pull a burst) */
	{ "*", "magnum", "AM 8", { 1.5f, 2.5f }, { { 0.0f, 0.0f }, { 0.0f, 0.0f } }, { { 0.0f, 0.0f }, { 0.0f, 0.0f } },
		{ 0.0f, 0.0f }, 0.0f, 0.0f, 0.0f, 0 },
};

/* section 8's accuracy bounds and the time over which they are crossed, by
difficulty (easy's not given: Normal's); ODSTs their own */
static float const sa_accuracy[4][3] = { { 0.0f, 0.5f, 9.0f }, { 0.0f, 0.5f, 9.0f }, { 0.25f, 0.75f, 6.0f }, { 0.5f, 1.0f, 3.0f } };
static float const sa_accuracy_odst[4][3] = { { 0.25f, 0.75f, 6.0f }, { 0.25f, 0.75f, 6.0f }, { 0.5f, 1.0f, 3.0f }, { 0.75f, 1.0f, 3.0f } };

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
	long accuracy_target, accuracy_tick;    /* (section 8: the target kept since this tick) */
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

/* (combined build, the Fable h3-build2 audit's F3) the AI firing patterns - the variants' rate of fire, burst
length and error by the variant's name, and the bursts ended here - OFF by default: keyed on the variant name they
also drove turret and vehicle weapons, and the Grunt plasma pistol moved away from the measured pattern. The other AI
rules (status, Brute charge and melee delay, panic chances) stay. Build round 3: ON again by default - the audit's
B7/B8 done (the measured weapons alone, the held weapon alone, the variant's own rate left, accuracy at its low bound;
the Grunt's plasma pistol 4 rounds a burst, 7.6 ticks between them, against the disc's 4 and 7.2). HALO_H3_SPEC_AI_FIRE=0:
off */
static boolean sa_fire_patterns(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_SPEC_AI_FIRE") && !atoi(getenv("HALO_H3_SPEC_AI_FIRE")));
	return on;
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

/* ---------- section 8's pattern at an accuracy */

static real sa_lerp(real a, real b, real t)
{
	return a + (b - a) * t;
}

/* the actor's accuracy now: from the low bound when it took its target to
the high bound over the difficulty's time */
static real sa_accuracy_now(long absolute, struct actor_datum *actor, long tick)
{
	short d = PIN(game_difficulty_level_get(), 0, 3);
	char const *variant = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : NULL;
	float const *bounds = variant && strstr(variant, "odst") ? sa_accuracy_odst[d] : sa_accuracy[d];
	long target = actor->target.target_prop_index;
	real t;

	if (target != sa_actors[absolute].accuracy_target)
	{
		sa_actors[absolute].accuracy_target = target;
		sa_actors[absolute].accuracy_tick = tick;
	}
	t = PIN((real)(tick - sa_actors[absolute].accuracy_tick) / (bounds[2] * TICKS_PER_SECOND), 0.0f, 1.0f);
	/* (build round 3, the audit's B7: the measured Grunt held 7.2 ticks between rounds (p10 7, p90 8) for a whole
	fight - the low bound's rate; when the accuracy rises in play is the spec's open S3: held at the low bound until
	then. HALO_H3_SPEC_AI_ACCURACY_RAMP=1: the disc's rise over the difficulty's time, as round 2) */
	if (!(getenv("HALO_H3_SPEC_AI_ACCURACY_RAMP") && atoi(getenv("HALO_H3_SPEC_AI_ACCURACY_RAMP"))))
		t = 0.0f;
	/* (h3-ai2 step 4, spec h3/ai-accuracy.md ACC-2: the rise from the low bound over the difficulty's time, again on every
	new target - h3_ai_round2.c's accuracy) */
	{
		boolean h3_ai2_accuracy(long actor_index, real *accuracy);
		real accuracy;

		if (sa_actors[absolute].actor_index != NONE && h3_ai2_accuracy(sa_actors[absolute].actor_index, &accuracy))
			return accuracy;
	}
	return sa_lerp(bounds[0], bounds[1], t);
}

static unsigned long sa_draw_seed;

static short sa_interval_now(struct sa_rule const *rule, real accuracy)
{
	real rate, ticks, fraction;

	if (rule->rate[0] <= 0.0f)
		return rule->held_interval;
	rate = sa_lerp(rule->rate[0], rule->rate[1], accuracy);
	/* (build round 3: 30 / rate ticks on average - 4 pulls a second is 7.5, drawn 7 or 8 -, not rounded to one
	whole number of ticks) */
	ticks = (real)TICKS_PER_SECOND / rate;
	fraction = ticks - floorf(ticks);
	sa_draw_seed = sa_draw_seed * 1103515245UL + 12345UL;
	return (short)MAX(1.0f, floorf(ticks) + (((sa_draw_seed >> 16) & 0x7FFF) / 32768.0f < fraction ? 1.0f : 0.0f));
}

/* a length (ticks) drawn between the bounds at this accuracy */
static short sa_span_draw(float const bounds[2][2], real accuracy, real u)
{
	real lower = sa_lerp(bounds[0][0], bounds[1][0], accuracy), upper = sa_lerp(bounds[0][1], bounds[1][1], accuracy);

	return (short)floorf(sa_lerp(lower, upper, u) * TICKS_PER_SECOND + 0.5f);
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
	static int rows = -1;

	/* (build round 4, the Fable h3-build3 audit's M4/F5: the Grunt's plasma pistol alone by default - the one row with a
	valid measured run; the Jackal and Brute rows (and the spike rifle's "Brute in reach never pulls") had none and the
	animation round owns Brute close range. HALO_H3_SPEC_AI_FIRE_ROWS=measured: round 3's (plasma pistol and spike rifle
	rows), =all (or HALO_H3_SPEC_AI_FIRE_ALL=1): every row, as round 2) */
	if (rows < 0)
	{
		char const *setting = getenv("HALO_H3_SPEC_AI_FIRE_ROWS");

		rows = (getenv("HALO_H3_SPEC_AI_FIRE_ALL") && atoi(getenv("HALO_H3_SPEC_AI_FIRE_ALL"))) || (setting && !strcmp(setting, "all")) ? 2 :
			setting && !strcmp(setting, "measured") ? 1 : 0;
	}
	for (r = 0; r < SA_RULE_COUNT; r++)
	{
		if (rows == 0 && (strcmp(sa_rules[r].character, "grunt*") || strcmp(sa_rules[r].weapon, "plasma_pistol")))
			continue;
		if (rows == 1 && strcmp(sa_rules[r].weapon, "plasma_pistol") && strcmp(sa_rules[r].weapon, "spike_rifle"))
			continue;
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
		if (r == NONE || !sa_fire_patterns())
			continue;
		{
			struct sa_rule const *rule = &sa_rules[r];
			short first = sa_interval_now(rule, 0.0f);
			float error = sa_error_degrees(r);

			if (rule->error[0] > 0.0f || rule->error[1] > 0.0f)
			{
				/* (section 8's error at the difficulty's settled accuracy: the
				variant's angle is shared by its actors) */
				short d = PIN(game_difficulty_level_get(), 0, 3);

				error = sa_lerp(rule->error[0], rule->error[1], sa_accuracy[d][1]);
				if (error <= 0.0f)
					error = 0.01f;
			}

			/* (the engine's own pull spacing the rule's first interval; the
			rules here end each burst and set each pull's next) */
			/* (build round 3, the audit's F3: the variant's rate and burst lengths left as they are - they were the
			whole variant's, a turret's or a vehicle's gun too; each burst is held open and ended per actor in
			sa_bursts, on the held weapon alone. HALO_H3_SPEC_AI_VARIANT_RATE=1: overwritten, as round 2) */
			if (getenv("HALO_H3_SPEC_AI_VARIANT_RATE") && atoi(getenv("HALO_H3_SPEC_AI_VARIANT_RATE")))
			{
				variant->ranged_combat.rate_of_fire = first > 0 ? (real)TICKS_PER_SECOND / first : variant->ranged_combat.rate_of_fire;
				variant->ranged_combat.burst_geometry.burst_duration_lower_bound = 10.0f;
				variant->ranged_combat.burst_geometry.burst_duration_upper_bound = 10.0f;
			}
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
		/* spec h3/ai-grunt.md G-12 (round 2, character data): a Grunt retreats
		when its leader dies with chance 0.25, when a second squadmate dies 0.2
		(round 1's G-9, no flee in one run, consistent); ai-jackal.md J-6:
		Jackals did not flee (no chance given: none) */
		if (!strncmp(name + 6, "grunt", 5))
		{
			boolean h3_ai3_grunts_never_flee(void);

			definition->panic.panic_chance_leader_type_killed = 0.25f;
			definition->panic.panic_chance_friend_killed = 0.2f;
			/* (round 3, spec h3/ai-grunt.md G-13, G-15: no flee when the pack's Brute dies - they back off, h3_spec_ai3.c) */
			if (h3_ai3_grunts_never_flee())
				definition->panic.panic_chance_leader_type_killed = definition->panic.panic_chance_friend_killed = 0.0f;
		}
		else if (!strncmp(name + 6, "jackal", 6))
		{
			definition->panic.panic_chance_leader_type_killed = 0.0f;
			definition->panic.panic_chance_friend_killed = 0.0f;
		}
		/* spec h3/ai-brute.md B-5, B-15, B-19: swings 37 ticks apart at the
		least on every difficulty (the disc's melee delay scale does not change
		it): the engine's delay x scale + base made 37 ticks */
		if (!strncmp(name + 6, "brute", 5))
		{
			real scale = game_difficulty_get_value(_game_difficulty_value_melee_delay_scale);
			real base = game_difficulty_get_value(_game_difficulty_value_melee_delay_base);

			definition->berserk.melee_attack_delay_timer = scale > 0.01f ? MAX(0.0f, (SA_BRUTE_MELEE_DELAY - base) / scale) : SA_BRUTE_MELEE_DELAY;
		}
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
	/* (build round 3, the audit's B8/F3: the pattern is the held weapon's - an actor in a vehicle or on a turret, or
	holding another weapon than its variant's, fires as the engine has it) */
	{
		struct unit_datum *unit = actor->meta.unit_index != NONE ? (struct unit_datum *)object_try_and_get(actor->meta.unit_index) : NULL;
		short slot = unit ? unit->unit.current_weapon_index : NONE;
		long weapon = unit && slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot] : NONE;
		char const *weapon_name = weapon != NONE && object_try_and_get(weapon) ? tag_get_name(object_get(weapon)->definition_index) : NULL;

		if (!unit || unit->object.parent_object_index != NONE || !weapon_name || !strstr(weapon_name, rule->weapon))
		{
			sa_actors[absolute].previous_fire_state = actor->control.fire_state;
			sa_actors[absolute].previous_trigger_delay = actor->control.trigger_delay_timer;
			return;
		}
	}
	/* spec h3/ai-brute.md B-5: a Brute with its target in reach never went
	back to shooting: no burst while in the charge range (the engine's charge
	check waits for the trigger to be off), the pause held there */
	if (!strcmp(rule->character, "brute*") && actor->state.action != _actor_action_charge && actor->target.target_prop_index != NONE &&
		prop_get(actor->target.target_prop_index)->distance <= SA_BRUTE_CHARGE_RANGE)
	{
		if (state == _actor_fire_state_bursting)
			actor->control.fire_state_timer = 0;
		else if (state == _actor_fire_state_pausing && actor->control.fire_state_timer < 2)
			actor->control.fire_state_timer = 2;
		/* (and no pull meanwhile) */
		if (actor->control.trigger_delay_timer < 2)
			actor->control.trigger_delay_timer = 2;
		sa_actors[absolute].previous_fire_state = actor->control.fire_state;
		sa_actors[absolute].previous_trigger_delay = actor->control.trigger_delay_timer;
		return;
	}
	/* (the engine pulls when its delay ran out, and sets it again: it rose) */
	pulled = state == _actor_fire_state_bursting && timer > MAX(sa_actors[absolute].previous_trigger_delay - 1, 0);
	if (state == _actor_fire_state_bursting && previous != _actor_fire_state_bursting)
	{
		/* a burst begins: its rounds drawn (AM-7) */
		{
			/* (section 8: the burst's length drawn at the accuracy now; the
			rounds in it at the pull spacing now - at least one) */
			real accuracy = sa_accuracy_now(absolute, actor, tick);
			short length = sa_span_draw(rule->burst, accuracy, sa_draw((unsigned long)actor_index, (unsigned long)tick, 1));
			short interval = sa_interval_now(rule, accuracy);

			/* (build round 3: the rounds that fit in the burst's length at the pull spacing - 0.8-1.6 s at 7.5 ticks:
			3-6, median 4, AM-7's median 4; round 2's one more made the median 6) */
			sa_actors[absolute].rounds_wanted = (short)MAX(1, interval > 0 ? (length * 2 + interval) / (2 * interval) : 1);
			sa_draw_seed = (unsigned long)actor_index * 2654435761UL + (unsigned long)tick;
		}
		sa_actors[absolute].rounds_fired = 0;
		sa_actors[absolute].burst_tick = tick;
		sa_actors[absolute].bursts++;
		actor->control.fire_state_timer = 300;
	}
	if (pulled)
	{
		short interval = sa_interval_now(rule, sa_accuracy_now(absolute, actor, tick));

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
		short pause = (short)MAX(1, sa_span_draw(rule->pause, sa_accuracy_now(absolute, actor, tick),
			sa_draw((unsigned long)actor_index, (unsigned long)tick, 3)));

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
	/* (combined build, the Fable h3-build2 audit's F4: a new level or a revert - time going back - starts every
	actor's state again; its accuracy's clock otherwise lay in the checkpoint's future) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = ~0UL;
		static long last_tick = -1;
		long k;

		if (generation != halo_map_generation || tick < last_tick)
		{
			for (k = 0; k < MAXIMUM_ACTORS; k++)
				sa_actors[k].actor_index = NONE;
		}
		generation = halo_map_generation;
		last_tick = tick;
	}
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
			continue;
		if (sa_actors[absolute].actor_index != iterator.datum_index)
			sa_actor_new(absolute, iterator.datum_index, actor);
		if (sa_fire_patterns())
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
