/*
H3_AI.C

Halo 3's own AI data at run time (see h3_ai.h).
*/

#include "cseries.h"
#include "h3_ai.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "physics/collisions.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/encounters.h"
#include "ai/props.h"
#include "ai/actor_definitions.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/actions.h"
#include "game/game_engine.h"
#include "game/game_allegiance.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
short ai_scripting_living_count(long ai_reference);
void ai_scripting_place(long ai_reference);
void ai_scripting_magically_see_unit(long ai_reference, long unit_index);
void unit_scripting_set_maximum_vitality(long unit_index, real body_vitality, real shield_vitality);
boolean h3_campaign_encounter_commanded(short encounter);
unsigned long long vita_host_time_us(void);

/* HALO_H3_AI_TIMING=1: every 900 ticks, the wall time per game tick, the span from the first to the
last actor's update in a tick (actors.c calls h3_ai_actor_orders in each actor's update: the actors' updates, firing-position
searches included, lie between) and h3_ai_update's own time */
static struct
{
	int on;
	long tick, ticks, actors;
	unsigned long long first, last, previous, span_us, tick_us, own_us;
} h3t = { .on = -1 };

H2_ALIGN static void h3t_actor_mark(void)
{
	unsigned long long now;
	long tick;

	if (h3t.on < 0)
		h3t.on = getenv("HALO_H3_AI_TIMING") && atoi(getenv("HALO_H3_AI_TIMING"));
	if (!h3t.on)
		return;
	now = vita_host_time_us();
	tick = (long)game_time_get();
	if (tick != h3t.tick || !h3t.first)
	{
		h3t.tick = tick;
		h3t.first = now;
	}
	h3t.last = now;
	h3t.actors++;
}
boolean h3_campaign_point_killed(real_point3d const *point);

enum
{
	H3A_MAXIMUM_SOURCES = 96,
};

struct h3a_source
{
	char name[96];
	short pattern_count;
	float patterns[2][H3_AI_PATTERN_FIELDS];
	float ramps[3][3];
};

static struct
{
	struct h3a_source sources[H3A_MAXIMUM_SOURCES];
	short source_count;
	struct
	{
		long actor_index;
		short source;
		boolean valid;
		real blend;
		float pattern[H3_AI_PATTERN_FIELDS];
		long shots, bursts;
	} actors[MAXIMUM_ACTORS];
	boolean actors_cleared;
	short log;       /* -1: not asked yet */
	short old;
} h3a = { .log = -1, .old = -1 };

/* Halo 3's berserking, from its characters'
charge properties (h3_characters.c h3_ai_berserk_add; the fields' meanings
from the public tag layout's descriptions, h3_ai.h). An actor goes berserk -
this engine's berserk, actor_berserk: its roar (a Halo 3 graph's go_berserk,
h2_animation.c) and its charge - when
- its shield goes down (a Brute's power armor) with a target: by the
  shield-down chance at its target's distance, the upper bound at the
  ranges' near end and under, the lower at the far end and over, a line
  between (an earlier version took the bounds as easy..legendary and refused any target
  outside the ranges: the census never saw one, the logs show the rolls
  refused at 0.3..2.5 units);
- it leads (the living actor of its encounter with the most body vitality,
  over others - a captain or chieftain over minors and grunts; a stand-in
  for Halo 3's squad leader) and its last follower dies: by the
  leader-abandoned chance, once (an earlier version rolled the followers when the leader
  died: the field says the leader's);
- (a follower whose leader dies: by its broken kamikaze chance, once - a
  Grunt's kamikaze run, here this engine's charge, STAND-IN: no grenades
  in hand)
- it charges, with "berserk whenever charge" set;
never with "don't use berserk mode", no more in an encounter (a clump) at
once than the difficulty's most (kamikazes their own most); it stops after
the cooldown with no target ("time I stay berserk after losing my target";
an earlier version took it as the time between two). HALO_H3_BERSERK=0: none of it (this
engine's own rules alone); HALO_H3_BERSERK_LOG=1: every roll logged */
enum { H3A_MAXIMUM_BERSERKS = 48 };

static struct
{
	struct h3a_berserk
	{
		char name[64];
		struct h3_ai_charge c;
	} records[H3A_MAXIMUM_BERSERKS];
	short count;
	struct
	{
		long actor_index;
		boolean shield_was_down, leader_seen, leader_rolled, followers_seen, followers_rolled, kamikaze;
		long no_target_since;
	} actors[MAXIMUM_ACTORS];
	unsigned long seed;
	long shield_rolls, shield_starts, leader_rolls, leader_starts, kamikaze_rolls, kamikaze_starts, charge_starts, ended, refused_most;
	short wanted;   /* -1 not asked */
	short log;
} h3b = { .wanted = -1, .log = -1, .seed = 0x1234567UL };

static boolean h3a_log(void)
{
	if (h3a.log < 0)
		h3a.log = getenv("HALO_H3_FIRE_LOG") || getenv("HALO_H3_AI_RANGE") ? 1 : 0;
	return h3a.log > 0;
}

static boolean h3b_log(void)
{
	if (h3b.log < 0)
		h3b.log = getenv("HALO_H3_BERSERK_LOG") && atoi(getenv("HALO_H3_BERSERK_LOG")) ? 1 : 0;
	return h3b.log > 0;
}

/* ---------- the sources */

H2_ALIGN long h3_ai_berserk_add(char const *name, struct h3_ai_charge const *charge)
{
	struct h3a_berserk *b;

	if (h3b.count >= H3A_MAXIMUM_BERSERKS)
		return NONE;
	b = &h3b.records[h3b.count];
	memset(b, 0, sizeof(*b));
	snprintf(b->name, sizeof(b->name), "%s", name ? name : "?");
	b->c = *charge;
	platform_log("h3 berserk: %d %s: flags %lx, leader abandoned %.2f, shield down %.2f (far) .. %.2f (near) over %.1f..%.1f wu, "
		"cooldown %.1f s, broken kamikaze %.2f, most berserking %d %d %d %d, kamikazing %d %d %d %d",
		(int)h3b.count, b->name, b->c.flags, b->c.leader_chance, b->c.shield_chance[0], b->c.shield_chance[1], b->c.shield_range[0],
		b->c.shield_range[1], b->c.cooldown, b->c.kamikaze_chance, (int)b->c.most_berserk[0], (int)b->c.most_berserk[1],
		(int)b->c.most_berserk[2], (int)b->c.most_berserk[3], (int)b->c.most_kamikaze[0], (int)b->c.most_kamikaze[1],
		(int)b->c.most_kamikaze[2], (int)b->c.most_kamikaze[3]);
	return h3b.count++;
}

/* the berserk record of an actor's variant (NULL none) */
H2_ALIGN static struct h3a_berserk const *h3a_berserk_of(struct actor_datum const *actor)
{
	struct actor_variant_definition const *variant;
	unsigned long mark;

	if (actor->meta.variant_definition_index == NONE)
		return NULL;
	variant = actor_variant_definition_get(actor->meta.variant_definition_index);
	mark = variant->unused[2];
	if ((mark & 0xFF000000UL) != H3_AI_BERSERK_MARK || (long)(mark & 0xFFFF) >= h3b.count)
		return NULL;
	return &h3b.records[mark & 0xFFFF];
}

H2_ALIGN static float h3a_random(void)
{
	h3b.seed = h3b.seed * 1103515245UL + 12345UL;
	return (float)((h3b.seed >> 8) & 0xFFFF) / 65536.0f;
}

/* a roll derived from the game's state - the tick, the actor and the roll's kind - not from a running
seed: a revert that replays a tick rolls as the first time did, and a run from a checkpoint rolls as a fresh one
(HALO_H3_BERSERK_SEEDED=1: the running seed, as before) */
H2_ALIGN static float h3a_roll(long tick, long actor_index, int kind)
{
	unsigned long h;

	if (HALO_ENV_TICK("HALO_H3_BERSERK_SEEDED") && atoi(HALO_ENV_TICK("HALO_H3_BERSERK_SEEDED")))
		return h3a_random();
	h = (unsigned long)tick * 2654435761UL ^ (unsigned long)actor_index * 2246822519UL ^ (unsigned long)(kind + 1) * 3266489917UL;
	h ^= h >> 15;
	h *= 2246822519UL;
	h ^= h >> 13;
	return (float)((h >> 8) & 0xFFFF) / 65536.0f;
}

/* the living actor's unit (NULL none or dead) */
H2_ALIGN static struct object_datum *h3a_living_unit(struct actor_datum const *actor)
{
	struct object_datum *unit;

	if (actor->meta.unit_index == NONE || !(unit = object_try_and_get(actor->meta.unit_index)) || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return NULL;
	return unit;
}

/* (a leader: the most body vitality of the living actors of its encounter, more than another's) */
H2_ALIGN static real h3a_vitality(struct actor_datum const *actor, struct object_datum const *unit)
{
	struct h3a_berserk const *b = h3a_berserk_of(actor);

	return b && b->c.body_vitality > 0.0f ? b->c.body_vitality : unit->object.maximum_body_vitality;
}

H2_ALIGN static void h3a_berserk_update(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long tick = (long)game_time_get();
	short difficulty = game_difficulty_level_get();
	static long last_tick = -1;
	static void const *scenario_seen;
	long player = local_player_get_player_index(0);
	long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct object_datum *player_object = player_unit != NONE ? object_try_and_get(player_unit) : NULL;

	if (h3b.wanted < 0)
		h3b.wanted = !(getenv("HALO_H3_BERSERK") && !atoi(getenv("HALO_H3_BERSERK")));
	if (!h3b.wanted || !h3b.count || !h3_level_direct_loaded())
		return;
	/* (the per-actor roll state let go when the game goes back - a revert - or another level comes: the
	restored actors roll as from a fresh start, the rolls themselves derived from the tick: h3a_roll) */
	if (tick < last_tick || scenario_seen != (void const *)global_scenario_get())
	{
		memset(h3b.actors, 0, sizeof(h3b.actors));
		scenario_seen = global_scenario_get();
	}
	last_tick = tick;
	if (difficulty < 0)
		difficulty = 0;
	if (difficulty > 3)
		difficulty = 3;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct h3a_berserk const *b = h3a_berserk_of(actor);
		struct object_datum *unit;
		struct data_iterator others;
		struct actor_datum *other;
		boolean shield_down, leader_alive = FALSE, follower_alive = FALSE, roll_leader = FALSE, roll_shield = FALSE, roll_kamikaze = FALSE,
			charge = FALSE, kamikaze = FALSE;
		long berserking = 0, kamikazing = 0;
		real vitality, distance = -1.0f;
		float chance = 0.0f;
		char const *why = NULL;

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS || !b || !(unit = h3a_living_unit(actor)))
			continue;
		/* (only the player's enemies - Halo 3's Brutes and Grunts; its marines and Elites have no
		berserk in their graphs here (STAND-IN: the graphs' modes are not read, the team decides). HALO_H3_BERSERK_ALLIES=1: as before) */
		if (player_object && !game_team_is_enemy(unit->object.owner_team_index, player_object->object.owner_team_index) &&
			!(HALO_ENV_TICK("HALO_H3_BERSERK_ALLIES") && atoi(HALO_ENV_TICK("HALO_H3_BERSERK_ALLIES"))))
		{
			continue;
		}
		if (h3b.actors[absolute].actor_index != iterator.datum_index)
		{
			memset(&h3b.actors[absolute], 0, sizeof(h3b.actors[absolute]));
			h3b.actors[absolute].actor_index = iterator.datum_index;
			h3b.actors[absolute].shield_was_down = TRUE;
			h3b.actors[absolute].no_target_since = NONE;
		}
		if (actor->target.target_prop_index != NONE)
			distance = prop_get(actor->target.target_prop_index)->distance;
		/* (berserking: it stops after the cooldown with no target) */
		if (actor->emotions.berserk)
		{
			if (distance >= 0.0f)
				h3b.actors[absolute].no_target_since = NONE;
			else if (h3b.actors[absolute].no_target_since == NONE)
				h3b.actors[absolute].no_target_since = tick;
			else if (b->c.cooldown > 0.0f && tick - h3b.actors[absolute].no_target_since > (long)(b->c.cooldown * TICKS_PER_SECOND))
			{
				actor_berserk(iterator.datum_index, FALSE);
				h3b.actors[absolute].kamikaze = FALSE;
				h3b.ended++;
				if (h3b_log())
					platform_log("h3 berserk: tick %ld: actor %08lx (%s) stops: no target for %.1f s", tick, (unsigned long)iterator.datum_index,
						b->name, b->c.cooldown);
			}
			continue;
		}
		/* its shield down now, up before (a unit with none never) */
		shield_down = unit->object.maximum_shield_vitality > 0.0f && TEST_FLAG(unit->object.damage_flags, _object_shield_depleted_bit);
		if (shield_down && !h3b.actors[absolute].shield_was_down && b->c.shield_chance[1] > 0.0f && distance >= 0.0f)
			roll_shield = TRUE;
		/* (only a shield break h3_spec_ai3.c owns rolls) */
		{
			boolean h3_ai3_owns_shield_berserk(void);

			if (roll_shield && h3_ai3_owns_shield_berserk())
				roll_shield = FALSE;
		}
		h3b.actors[absolute].shield_was_down = shield_down || unit->object.maximum_shield_vitality <= 0.0f;
		/* its encounter: a leader alive over it, followers under it, the berserking and kamikazing */
		vitality = h3a_vitality(actor, unit);
		if (actor->meta.encounter_index != NONE)
		{
			data_iterator_new(&others, actor_data);
			while ((other = (struct actor_datum *)data_iterator_next(&others)) != NULL)
			{
				struct object_datum *other_unit;
				long other_absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(others.datum_index);
				real other_vitality;

				if (other == actor || other->meta.encounter_index != actor->meta.encounter_index || !(other_unit = h3a_living_unit(other)))
					continue;
				if (other->emotions.berserk)
				{
					if (other_absolute >= 0 && other_absolute < MAXIMUM_ACTORS && h3b.actors[other_absolute].actor_index == others.datum_index &&
						h3b.actors[other_absolute].kamikaze)
					{
						kamikazing++;
					}
					else
						berserking++;
				}
				other_vitality = h3a_vitality(other, other_unit);
				if (other_vitality > vitality + 1.0f)
					leader_alive = TRUE;
				else if (other_vitality + 1.0f < vitality)
					follower_alive = TRUE;
			}
		}
		/* (a follower: its leader seen alive, now dead) */
		if (leader_alive)
			h3b.actors[absolute].leader_seen = TRUE;
		else if (h3b.actors[absolute].leader_seen && !h3b.actors[absolute].leader_rolled && b->c.kamikaze_chance > 0.0f &&
			!__extension__ ({ boolean h3_ai3_owns_kamikaze(void); /* (drawn once a pack in h3_spec_ai3.c) */ h3_ai3_owns_kamikaze(); }))
			roll_kamikaze = TRUE;
		/* (a leader: a follower seen alive, now none) */
		if (follower_alive)
			h3b.actors[absolute].followers_seen = TRUE;
		else if (h3b.actors[absolute].followers_seen && !h3b.actors[absolute].followers_rolled && b->c.leader_chance > 0.0f && !leader_alive)
			roll_leader = TRUE;
		if ((b->c.flags & 2) && actor->state.action == _actor_action_charge)
			charge = TRUE;
		if (!roll_shield && !roll_leader && !roll_kamikaze && !charge)
			continue;
		if (b->c.flags & 4)
			continue;
		if (charge)
		{
			chance = 1.0f;
			why = "it charges (berserk whenever charge)";
		}
		else if (roll_leader)
		{
			h3b.actors[absolute].followers_rolled = TRUE;
			h3b.leader_rolls++;
			chance = b->c.leader_chance;
			why = "its last follower died";
		}
		else if (roll_kamikaze)
		{
			h3b.actors[absolute].leader_rolled = TRUE;
			h3b.kamikaze_rolls++;
			chance = b->c.kamikaze_chance;
			kamikaze = TRUE;
			why = "its leader died (kamikaze)";
		}
		else
		{
			float near = b->c.shield_range[0] < b->c.shield_range[1] ? b->c.shield_range[0] : b->c.shield_range[1];
			float far = b->c.shield_range[0] < b->c.shield_range[1] ? b->c.shield_range[1] : b->c.shield_range[0];
			float t = far > near ? (distance - near) / (far - near) : 0.0f;

			if (t < 0.0f)
				t = 0.0f;
			if (t > 1.0f)
				t = 1.0f;
			h3b.shield_rolls++;
			chance = b->c.shield_chance[1] + (b->c.shield_chance[0] - b->c.shield_chance[1]) * t;
			why = "its shield went down";
		}
		/* (test) HALO_H3_BERSERK_CHANCE=<0..1>: every roll's chance (a clip's
		berserk made certain) */
		if (HALO_ENV_TICK("HALO_H3_BERSERK_CHANCE"))
			chance = (float)atof(HALO_ENV_TICK("HALO_H3_BERSERK_CHANCE"));
		if (h3a_roll(tick, iterator.datum_index, charge ? 0 : roll_leader ? 1 : kamikaze ? 2 : 3) >= chance)
		{
			if (h3b_log())
				platform_log("h3 berserk: tick %ld: actor %08lx (%s): %s, target at %.1f wu, not this time (chance %.2f)", tick,
					(unsigned long)iterator.datum_index, b->name, why, distance, chance);
			continue;
		}
		if (kamikaze ? kamikazing >= b->c.most_kamikaze[difficulty] : berserking >= b->c.most_berserk[difficulty])
		{
			h3b.refused_most++;
			if (h3b_log())
				platform_log("h3 berserk: tick %ld: actor %08lx (%s): %s: its encounter has its most (%ld)", tick,
					(unsigned long)iterator.datum_index, b->name, why, kamikaze ? kamikazing : berserking);
			continue;
		}
		actor_berserk(iterator.datum_index, TRUE);
		h3b.actors[absolute].kamikaze = kamikaze;
		h3b.actors[absolute].no_target_since = NONE;
		if (charge)
			h3b.charge_starts++;
		else if (roll_leader)
			h3b.leader_starts++;
		else if (kamikaze)
			h3b.kamikaze_starts++;
		else
			h3b.shield_starts++;
		platform_log("h3 berserk: tick %ld: actor %08lx (%s) goes berserk: %s, target at %.1f wu (chance %.2f); started: shield %ld of %ld, "
			"leader %ld of %ld, kamikaze %ld of %ld, charge %ld; refused (most) %ld, ended %ld", tick, (unsigned long)iterator.datum_index, b->name,
			why, distance, chance, h3b.shield_starts, h3b.shield_rolls, h3b.leader_starts, h3b.leader_rolls, h3b.kamikaze_starts, h3b.kamikaze_rolls,
			h3b.charge_starts, h3b.refused_most, h3b.ended);
	}
}

/* (for units.c) whether a unit's actor is berserking on a Halo 3 level:
its unit takes its graph's berserk seat. HALO_H3_BERSERK=0: never */
H2_ALIGN boolean h3_ai_unit_berserk_seat(long unit_index)
{
	struct unit_datum *unit;
	struct actor_datum *actor;

	if (!h3_level_direct_loaded())
		return FALSE;
	if (h3b.wanted < 0)
		h3b.wanted = !(getenv("HALO_H3_BERSERK") && !atoi(getenv("HALO_H3_BERSERK")));
	if (!h3b.wanted || !(unit = (struct unit_datum *)object_try_and_get(unit_index)) ||
		!TEST_FLAG(_object_mask_unit, unit->object.type) || unit->unit.actor_index == NONE ||
		!(actor = (struct actor_datum *)actor_try_and_get(unit->unit.actor_index)))
	{
		return FALSE;
	}
	return actor->emotions.berserk;
}

H2_ALIGN void h3_ai_sources_reset(void)
{
	long i;

	h3b.count = 0;
	for (i = 0; i < MAXIMUM_ACTORS; i++)
		h3b.actors[i].actor_index = NONE;

	h3a.source_count = 0;
	for (i = 0; i < MAXIMUM_ACTORS; i++)
		h3a.actors[i].actor_index = NONE;
	h3a.actors_cleared = TRUE;
}

H2_ALIGN long h3_ai_source_add(char const *name, float const *patterns, short pattern_count, float const *ramps)
{
	struct h3a_source *s;
	short i;

	if (h3a.source_count >= H3A_MAXIMUM_SOURCES || pattern_count < 1)
		return NONE;
	s = &h3a.sources[h3a.source_count];
	memset(s, 0, sizeof(*s));
	snprintf(s->name, sizeof(s->name), "%s", name ? name : "?");
	s->pattern_count = pattern_count > 2 ? 2 : pattern_count;
	for (i = 0; i < s->pattern_count; i++)
		memcpy(s->patterns[i], patterns + H3_AI_PATTERN_FIELDS * i, sizeof(s->patterns[i]));
	memcpy(s->ramps, ramps, sizeof(s->ramps));
	if (h3a_log())
	{
		platform_log("h3 fire: source %d: %s: %d patterns (rate %.1f / %.1f, burst %.2f..%.2f / %.2f..%.2f s, separation %.2f..%.2f / %.2f..%.2f s, "
			"error %.2f / %.2f deg, maximum error %.1f / %.1f deg), ramps normal %.2f..%.2f in %.1f s, heroic %.2f..%.2f in %.1f s, "
			"legendary %.2f..%.2f in %.1f s", (int)h3a.source_count, s->name, (int)s->pattern_count, s->patterns[0][0], s->patterns[1][0],
			s->patterns[0][8], s->patterns[0][9], s->patterns[1][8], s->patterns[1][9], s->patterns[0][10], s->patterns[0][11],
			s->patterns[1][10], s->patterns[1][11], s->patterns[0][13] * 57.29578f, s->patterns[1][13] * 57.29578f,
			s->patterns[0][15] * 57.29578f, s->patterns[1][15] * 57.29578f, s->ramps[0][0], s->ramps[0][1], s->ramps[0][2], s->ramps[1][0],
			s->ramps[1][1], s->ramps[1][2], s->ramps[2][0], s->ramps[2][1], s->ramps[2][2]);
	}
	return h3a.source_count++;
}

/* ---------- firing */

H2_ALIGN void h3_ai_fire_update(long actor_index, short state, boolean changed)
{
	struct actor_datum *actor;
	struct actor_variant_definition const *variant;
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index), i;
	struct h3a_source const *s;
	short source, difficulty;
	real start, end, seconds, blend;

	if (!h3a.source_count || absolute < 0 || absolute >= MAXIMUM_ACTORS || !h3_level_direct_loaded())
		return;
	if (h3a.old < 0)
		h3a.old = getenv("HALO_H3_FIRE_OLD") ? 1 : 0;
	h3a.actors[absolute].valid = FALSE;
	if (h3a.old)
		return;
	actor = actor_get(actor_index);
	if (actor->meta.variant_definition_index == NONE)
		return;
	variant = actor_variant_definition_get(actor->meta.variant_definition_index);
	if (variant->unused[0] != H3_AI_VARIANT_MARK)
		return;
	source = (short)variant->unused[1];
	if (source < 0 || source >= h3a.source_count)
		return;
	s = &h3a.sources[source];
	difficulty = game_difficulty_level_get();
	i = difficulty == _game_difficulty_level_hard ? 1 : difficulty == _game_difficulty_level_impossible ? 2 : 0;
	start = s->ramps[i][0];
	end = s->ramps[i][1];
	seconds = s->ramps[i][2];
	blend = h3a.actors[absolute].blend;
	if (h3a.actors[absolute].actor_index != actor_index || h3a.actors[absolute].source != source || changed ||
		state == _actor_fire_state_none || state == _actor_fire_state_holding || state == _actor_fire_state_wild)
	{
		blend = start;
	}
	else
		blend += seconds > 0.0f ? (end - start) / (TICKS_PER_SECOND * seconds) : end - start;
	/* (the accuracy by the time on this target, from the low bound again on a new one) */
	{
		boolean h3_ai2_accuracy(long actor_index, real *accuracy);
		real accuracy;

		if (h3_ai2_accuracy(actor_index, &accuracy))
		{
			blend = accuracy;
			end = 1.0f;
		}
	}
	if (blend < 0.0f)
		blend = 0.0f;
	else if (blend > end)
		blend = end;
	if (h3a.actors[absolute].actor_index != actor_index)
		h3a.actors[absolute].shots = h3a.actors[absolute].bursts = 0;
	h3a.actors[absolute].actor_index = actor_index;
	h3a.actors[absolute].source = source;
	h3a.actors[absolute].blend = blend;
	h3a.actors[absolute].valid = TRUE;
	for (i = 0; i < H3_AI_PATTERN_FIELDS; i++)
	{
		h3a.actors[absolute].pattern[i] = s->pattern_count < 2 ? s->patterns[0][i] :
			s->patterns[0][i] * (1.0f - blend) + s->patterns[1][i] * blend;
	}
}

/* (for h3_ai_round2.c) an actor's two disc patterns (its variant's source); FALSE none */
H2_ALIGN boolean h3_ai_fire_patterns_of(long actor_index, float const **pattern0, float const **pattern1)
{
	struct actor_datum *actor = actor_try_and_get(actor_index);
	struct actor_variant_definition const *variant;
	short source;

	if (!actor || !h3a.source_count || actor->meta.variant_definition_index == NONE)
		return FALSE;
	variant = actor_variant_definition_get(actor->meta.variant_definition_index);
	if (variant->unused[0] != H3_AI_VARIANT_MARK || (source = (short)variant->unused[1]) < 0 || source >= h3a.source_count)
		return FALSE;
	*pattern0 = h3a.sources[source].patterns[0];
	*pattern1 = h3a.sources[source].patterns[h3a.sources[source].pattern_count > 1 ? 1 : 0];
	return TRUE;
}

/* (for h3_ai_round2.c) an actor's ramps for its weapon (the character's, as read: normal, heroic, legendary - start,
end, seconds each); FALSE none */
H2_ALIGN boolean h3_ai_fire_ramps_of(long actor_index, float const **ramps)
{
	struct actor_datum *actor = actor_try_and_get(actor_index);
	struct actor_variant_definition const *variant;
	short source;

	if (!actor || !h3a.source_count || actor->meta.variant_definition_index == NONE)
		return FALSE;
	variant = actor_variant_definition_get(actor->meta.variant_definition_index);
	if (variant->unused[0] != H3_AI_VARIANT_MARK || (source = (short)variant->unused[1]) < 0 || source >= h3a.source_count)
		return FALSE;
	*ramps = &h3a.sources[source].ramps[0][0];
	return TRUE;
}

H2_ALIGN real const *h3_ai_fire_pattern(long actor_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (!h3a.source_count || absolute < 0 || absolute >= MAXIMUM_ACTORS || !h3a.actors[absolute].valid ||
		h3a.actors[absolute].actor_index != actor_index)
	{
		return NULL;
	}
	return h3a.actors[absolute].pattern;
}

H2_ALIGN void h3_ai_fire_log_burst(long actor_index, real distance, real origin_radius, real return_radius, real error, short ticks)
{
	struct actor_datum *actor;
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (!h3a_log() || absolute < 0 || absolute >= MAXIMUM_ACTORS || !h3_level_direct_loaded())
		return;
	actor = actor_get(actor_index);
	if (h3a.actors[absolute].actor_index == actor_index)
		h3a.actors[absolute].bursts++;
	platform_log("h3 fire: burst %ld actor %lx unit %lx %s distance %.1f blend %.2f%s radius %.2f return %.2f error %.2f deg ticks %d",
		(long)game_time_get(), (unsigned long)actor_index, (unsigned long)actor->meta.unit_index,
		actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "?", distance,
		h3a.actors[absolute].actor_index == actor_index ? h3a.actors[absolute].blend : -1.0f,
		h3_ai_fire_pattern(actor_index) ? "" : " (own)", origin_radius, return_radius, error * 57.29578f, (int)ticks);
}

H2_ALIGN void h3_ai_fire_log_shot(long actor_index)
{
	struct actor_datum *actor;
	void h3_ai1_metric_shot(long actor_index);

	h3_ai1_metric_shot(actor_index);
	if (!h3a_log() || !h3_level_direct_loaded())
		return;
	actor = actor_get(actor_index);
	platform_log("h3 fire: shot %ld actor %lx %s", (long)game_time_get(), (unsigned long)actor_index,
		actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "?");
}

H2_ALIGN void h3_ai_fire_log_hit(long object_index, long owner_object_index, long definition_index, real shield_before, real body_before)
{
	struct object_datum *object, *owner;
	real_point3d a, b;
	void h3_ai1_metric_hit(long object_index, long owner_object_index);

	h3_ai1_metric_hit(object_index, owner_object_index);
	if (!h3a_log() || !h3_level_direct_loaded() || !(object = object_try_and_get(object_index)) ||
		object->object.type != _object_type_biped)
	{
		return;
	}
	owner = owner_object_index != NONE ? object_try_and_get(owner_object_index) : NULL;
	object_get_origin(object_index, &a);
	b = a;
	if (owner)
		object_get_origin(owner_object_index, &b);
	platform_log("h3 fire: hit %ld victim %lx %s by %lx (actor %lx) %s with %s distance %.1f shield %.2f -> %.2f body %.2f -> %.2f%s",
		(long)game_time_get(), (unsigned long)object_index, tag_get_name(object->definition_index), (unsigned long)owner_object_index,
		(unsigned long)(owner && TEST_FLAG(_object_mask_unit, owner->object.type) ? ((struct unit_datum *)owner)->unit.actor_index : NONE),
		owner ? tag_get_name(owner->definition_index) : "-", definition_index != NONE ? tag_get_name(definition_index) : "-",
		(real)sqrt(distance_squared3d(&a, &b)), shield_before * object->object.maximum_shield_vitality,
		object->object.shield_vitality * object->object.maximum_shield_vitality, body_before * object->object.maximum_body_vitality,
		object->object.body_vitality * object->object.maximum_body_vitality,
		TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.body_vitality <= 0.0f ? " (dead)" : "");
}

/* ---------- the test range */

static struct
{
	short asked;       /* -1: not read; 0: none */
	char squad[64];
	float distance, see_seconds;
	boolean at_given;
	real_point3d at;
	long last_tick, stood_tick, placed_tick;
	short encounter;
	short stood_bsp;   /* (the structure BSP he was stood in) */
	boolean seen;
} h3r = { .asked = -1 };

static void h3r_point_resolve(real_point3d const *point, short *cluster_index, long *surface_index)
{
	struct location location;
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -1.5f };
	int pass;

	start.z += 0.5f;
	scenario_location_from_point(&location, point);
	*cluster_index = location.cluster_index;
	*surface_index = NONE;
	for (pass = 0; pass < 2; pass++)
	{
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &start, &down,
			NONE, &collision))
		{
			*surface_index = collision.surface_index;
			if (*cluster_index == NONE)
				*cluster_index = collision.location.cluster_index;
			return;
		}
		down.k = -4.0f;
	}
	/* (no surface of the level's under it: the navigation's added floor there, an instanced floor's) */
	{
		long h3_nav_actor_ground_surface(real_point3d const *origin, real_point3d *point);
		real_point3d ground;

		*surface_index = h3_nav_actor_ground_surface(point, &ground);
	}
}

/* (for h3_ai_round1.c: a firing position written from a task's area) */
H2_ALIGN void h3_ai1_point_resolve(real_point3d const *point, short *cluster_index, long *surface_index)
{
	h3r_point_resolve(point, cluster_index, surface_index);
}

/* (as h3_campaign.c's encounter_prepare) */
static void h3r_encounter_prepare(struct encounter_definition *encounter)
{
	long k;
	short q;

	encounter->runtime_structure_bsp_reference_index = global_structure_bsp_index;
	encounter->manual_structure_bsp_reference_index = global_structure_bsp_index;
	for (k = 0; k < encounter->firing_positions.count; k++)
	{
		struct firing_position_definition *f = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, k, struct firing_position_definition);

		h3r_point_resolve(&f->position, &f->cluster_index, &f->surface_index);
	}
	for (q = 0; q < encounter->squads.count; q++)
	{
		struct squad_definition *squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, q, struct squad_definition);

		for (k = 0; k < squad->starting_locations.count; k++)
		{
			struct actor_starting_location *l = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, k, struct actor_starting_location);
			long surface;

			h3r_point_resolve(&l->position, &l->cluster_index, &surface);
		}
	}
}

/* the player's place: `distance` from the squad's middle, on the ground, the
most of its starting locations in plain sight (the squad's own facing first) */
/* the squad placed once the level's opening cinematic is over and
the level is back in the structure BSP the player was stood in: placed while the cinematic's BSP was in (its part
published first, at a tick that varied with the machine's load) the squad never moved, even after the return.
HALO_H3_AI_RANGE_NO_WAIT=1: at the fixed tick, as before */
static boolean h3r_cinematic_wait(long tick)
{
	boolean h3_campaign_cinematic_playing(void);
	static long logged = -1;

	if (HALO_ENV_TICK("HALO_H3_AI_RANGE_NO_WAIT") && atoi(HALO_ENV_TICK("HALO_H3_AI_RANGE_NO_WAIT")))
		return TRUE;
	if (!h3_campaign_cinematic_playing() && global_structure_bsp_index == h3r.stood_bsp)
		return TRUE;
	if (logged < 0 || tick - logged >= 300)
	{
		logged = tick;
		platform_log("h3 range: tick %ld: the squad waits (%s, structure BSP %d, the player stood in %d)", tick,
			h3_campaign_cinematic_playing() ? "a cinematic plays" : "another BSP in", (int)global_structure_bsp_index, (int)h3r.stood_bsp);
	}
	return FALSE;
}

static boolean h3r_place_find(struct encounter_definition *encounter, real_point3d *place, real_point3d *middle)
{
	struct squad_definition *squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, 0, struct squad_definition);
	long count = squad->starting_locations.count, k, best_clear = -1;
	float facing = 0.0f;
	int step;

	if (count < 1)
		return FALSE;
	middle->x = middle->y = middle->z = 0.0f;
	for (k = 0; k < count; k++)
	{
		struct actor_starting_location *l = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, k, struct actor_starting_location);

		middle->x += l->position.x / count;
		middle->y += l->position.y / count;
		middle->z += l->position.z / count;
		if (k == 0)
			facing = l->facing;
	}
	for (step = 0; step < 24; step++)
	{
		/* (0, +15, -15, +30 ... degrees off the facing) */
		float angle = facing + (float)((step + 1) / 2) * ((step & 1) ? 0.2618f : -0.2618f);
		real_point3d top, ground, eye;
		real_vector3d down = { 0.0f, 0.0f, -8.0f };
		struct collision_result collision;
		long clear = 0;

		top.x = middle->x + h3r.distance * cosf(angle);
		top.y = middle->y + h3r.distance * sinf(angle);
		top.z = middle->z + 3.0f;
		if (!collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE,
			&collision))
		{
			continue;
		}
		ground = collision.point;
		if (fabsf(ground.z - middle->z) > 2.5f)
			continue;
		eye = ground;
		eye.z += 0.6f;
		for (k = 0; k < count; k++)
		{
			struct actor_starting_location *l = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, k, struct actor_starting_location);
			real_vector3d to;

			to.i = l->position.x - eye.x;
			to.j = l->position.y - eye.y;
			to.k = l->position.z + 0.5f - eye.z;
			if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit), &eye, &to, NONE, &collision))
				clear++;
		}
		if (clear > best_clear)
		{
			best_clear = clear;
			*place = ground;
			if (clear == count)
				break;
		}
	}
	if (best_clear < 0)
		return FALSE;
	platform_log("h3 range: %s: its middle %.2f %.2f %.2f; the player's place %.2f %.2f %.2f sees %ld of its %ld starting locations",
		encounter->name, middle->x, middle->y, middle->z, place->x, place->y, place->z, best_clear, count);
	return TRUE;
}


/* ---------- Halo 3's allies: Marines and the Arbiter keep
with the player and ride with him

Halo 3 moves its allies by its objectives' tasks - most of a mission's
ally squads sit in tasks that follow the player (their areas the ones near
him) - which this engine's actors do not run: placed, they stood at their
starting locations or the few firing positions near them while the player
walked on (a playtest: "the marines and arbiter wasn't doing
anything"). Now an actor of the player's side, on foot, with no vehicle to
see to:
- farther than H3A_FOLLOW_FAR from the player (H3A_FOLLOW_FAR_COMBAT while
  it fights) walks - runs past H3A_FOLLOW_RUN - to its place beside him: a
  ring of places H3A_FOLLOW_RING about him, behind first, its own by its
  actor index, until within H3A_FOLLOW_NEAR; nearer, the engine's own combat
  (cover, firing, its firing positions) has it;
- one left H3A_FOLLOW_LOST behind (another structure BSP's ground, a fall),
  or come no nearer for 8 s while following (no way there), is put behind
  the player, where he does not see it;
- with the player in a vehicle that stands, those within 12 units take its
  free seats (the engine's own entering, as Halo 2's allies do).
HALO_H3_ALLY_FOLLOW=0: none of it (as before); HALO_H3_ALLY_LOG=1: each
follow and boarding logged */
enum
{
	H3A_ALLIES_MAXIMUM = 1024
};
#define H3A_FOLLOW_FAR 7.0f
#define H3A_FOLLOW_FAR_COMBAT 14.0f
#define H3A_FOLLOW_NEAR 3.5f
#define H3A_FOLLOW_RUN 10.0f
#define H3A_FOLLOW_RING 2.6f
#define H3A_FOLLOW_LOST 45.0f
/* an ally joins the player - follows him, is put beside him when lost - once it has been this near him
since it was placed: a squad placed ahead or told to wait (010's dock marines and prisoners, 020's posted marines, Johnson's
squad 23-27 wu back in the original game's jungle walk under Xenia) stays where its scripts put it until he comes. STAND-IN for
Halo 3's objectives releasing a squad to follow (not run here). HALO_H3_ALLY_JOIN=0: every ally follows, as before */
#define H3A_JOIN 20.0f
/* encounters kept awake only within this of the player (let sleep again past H3A_AWAKE_FAR) */
#define H3A_AWAKE_NEAR 40.0f
#define H3A_AWAKE_FAR 50.0f

static struct
{
	boolean following[H3A_ALLIES_MAXIMUM];
	long since[H3A_ALLIES_MAXIMUM];
	float best[H3A_ALLIES_MAXIMUM];         /* (its nearest to the player since it began to follow) */
	long best_time[H3A_ALLIES_MAXIMUM];     /* (when it came that near) */
	float ground_z[H3A_ALLIES_MAXIMUM];     /* (where it last stood) */
	long ground_tick[H3A_ALLIES_MAXIMUM];
	long actor_index[H3A_ALLIES_MAXIMUM];   /* (whose the slot is) */
	boolean joined[H3A_ALLIES_MAXIMUM];     /* (it came within H3A_JOIN of the player) */
	long follows, arrivals, teleports, boardings, stuck_stops;
	long waiting, commanded;                /* (follow ticks refused - not joined, under a command script) */
	unsigned char forced[1024];             /* (encounters this file forced active) */
	unsigned char joined_encounter[1024];   /* (an actor of it joined the player: the squad goes with him) */
	long far_walks, far_stuck;              /* (joined allies left more than H3A_FOLLOW_LOST behind walked, not put beside him) */
	long retry[H3A_ALLIES_MAXIMUM];         /* (a far ally that came no nearer waits until this tick) */
	unsigned char forced_actor[H3A_ALLIES_MAXIMUM];
	long woken, let_sleep, awake_now;
	long last_tick;
	void const *scenario;
} h3a_allies;

H2_ALIGN static boolean h3a_allies_on(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_ALLY_FOLLOW");

	boolean h3_ai3_allies_follow_mission(void);

	/* (Halo 3's allies follow the mission, not the player:
	h3_spec_ai3.c's rule "allies" turns this ring off) */
	return h3_level_direct_loaded() && !game_engine_running() && !(setting && !atoi(setting)) && !h3_ai3_allies_follow_mission();
}

H2_ALIGN static boolean h3a_ally_log(void)
{
	static int known = -1;

	if (known < 0)
		known = getenv("HALO_H3_ALLY_LOG") && atoi(getenv("HALO_H3_ALLY_LOG"));
	return known > 0;
}

/* (actors.c, each actor's update beside Halo 2's orders) */
H2_ALIGN void h3_ai_actor_orders(long actor_index)
{
	struct actor_datum *actor;
	long player, player_unit, absolute;
	real_point3d at, origin, place;
	float dx, dy, distance, angle, facing;
	boolean fighting;
	short cluster;
	long surface;
	struct object_datum *unit, *player_object;

	h3t_actor_mark();
	/* (a command script's hold on its actor - h3_ai_round2.c) */
	{
		void h3_ai2_actor_orders(long actor_index);

		h3_ai2_actor_orders(actor_index);
	}
	if (!h3a_allies_on())
		return;
	/* (an ally held by a task with areas moves by its task - never this
	ring, never put beside the player) */
	{
		boolean h3_ai1_actor_tasked(long actor_index);

		if (h3_ai1_actor_tasked(actor_index))
			return;
	}
	actor = actor_get(actor_index);
	absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	if (absolute < 0 || absolute >= H3A_ALLIES_MAXIMUM)
		return;
	player = local_player_get_player_index(0);
	player_unit = player != NONE ? player_get(player)->unit_index : NONE;
	/* (a new actor in the slot, or the game gone back - a revert -: its follow clocks begin again) */
	if (h3a_allies.actor_index[absolute] != actor_index)
	{
		h3a_allies.actor_index[absolute] = actor_index;
		h3a_allies.joined[absolute] = FALSE;
		h3a_allies.following[absolute] = FALSE;
		h3a_allies.since[absolute] = game_time_get();
		h3a_allies.ground_tick[absolute] = 0;
	}
	else if (h3a_allies.since[absolute] > game_time_get() || h3a_allies.best_time[absolute] > game_time_get())
	{
		h3a_allies.following[absolute] = FALSE;
		h3a_allies.since[absolute] = h3a_allies.best_time[absolute] = game_time_get();
		h3a_allies.ground_tick[absolute] = 0;
	}
	if (player_unit == NONE || actor->meta.swarm || actor->meta.unit_index == NONE || actor->meta.unit_index == player_unit ||
		!(unit = object_try_and_get(actor->meta.unit_index)) || !(player_object = object_try_and_get(player_unit)))
	{
		h3a_allies.following[absolute] = FALSE;
		return;
	}
	if (unit->object.parent_object_index != NONE || actor->state.action == _actor_action_vehicle ||
		game_team_is_enemy(unit->object.owner_team_index, player_object->object.owner_team_index) ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		h3a_allies.following[absolute] = FALSE;
		return;
	}
	object_get_origin(player_unit, &at);
	object_get_origin(actor->meta.unit_index, &origin);
	/* (the player in a vehicle: its middle) */
	if (player_object->object.parent_object_index != NONE)
		object_get_origin(player_object->object.parent_object_index, &at);
	dx = origin.x - at.x;
	dy = origin.y - at.y;
	distance = sqrtf(dx * dx + dy * dy + (origin.z - at.z) * (origin.z - at.z));
	fighting = actor->state.action == _actor_action_fight || actor->state.action == _actor_action_charge;
	/* (a squad a command script runs is the script's; one that has not met the player waits where its
	scripts put it - neither follows nor is put beside him) */
	if (actor->meta.encounter_index != NONE && h3_campaign_encounter_commanded((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index)))
	{
		h3a_allies.following[absolute] = FALSE;
		h3a_allies.commanded++;
		return;
	}
	if (distance < H3A_JOIN || (HALO_ENV_TICK("HALO_H3_ALLY_JOIN") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_JOIN"))))
	{
		if (!h3a_allies.joined[absolute] && h3a_ally_log())
			platform_log("h3 allies: actor %lx (%s) %.1f from the player: joins him", (unsigned long)actor_index, tag_get_name(unit->definition_index), distance);
		h3a_allies.joined[absolute] = TRUE;
	}
	/* (a squad goes with the player once one of it has met him - its encounter marked; one of a joined
	encounter joins too. HALO_H3_ALLY_SQUAD_JOIN=0: each actor by itself, as before) */
	if (actor->meta.encounter_index != NONE && !(HALO_ENV_TICK("HALO_H3_ALLY_SQUAD_JOIN") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_SQUAD_JOIN"))))
	{
		long e = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index);

		if (e >= 0 && e < 1024)
		{
			if (h3a_allies.joined[absolute])
				h3a_allies.joined_encounter[e] = 1;
			else if (h3a_allies.joined_encounter[e])
			{
				h3a_allies.joined[absolute] = TRUE;
				if (h3a_ally_log())
					platform_log("h3 allies: actor %lx (%s) %.1f from the player: joins him with its squad", (unsigned long)actor_index,
						tag_get_name(unit->definition_index), distance);
			}
		}
	}
	if (!h3a_allies.joined[absolute])
	{
		h3a_allies.following[absolute] = FALSE;
		h3a_allies.waiting++;
		return;
	}
	/* (HALO_H3_ALLY_TELEPORT=0: never put beside the player - the matched fight's setting) */
	/* (left far behind - another BSP's ground, a fall -: beside the player,
	behind him) */
	facing = atan2f(player_object->object.forward.j, player_object->object.forward.i);
	angle = facing + 3.14159265f + 0.9f * (float)((absolute % 5) - 2);
	place.x = at.x + H3A_FOLLOW_RING * cosf(angle);
	place.y = at.y + H3A_FOLLOW_RING * sinf(angle);
	place.z = at.z;
	/* (following and come no nearer for 8 s - no way there from where it
	stands: a ledge, a gap, another BSP's ground -: put behind him too) */
	if (h3a_allies.following[absolute] && distance < h3a_allies.best[absolute] - 1.0f)
	{
		h3a_allies.best[absolute] = distance;
		h3a_allies.best_time[absolute] = game_time_get();
	}
	/* (falling - its ground gone with a structure BSP part left behind, the allies kept awake below - 3 units
	under the last ground it stood on: put behind the player at once) */
	if (!actor->input.in_midair || h3a_allies.ground_tick[absolute] == 0)
	{
		h3a_allies.ground_z[absolute] = origin.z;
		h3a_allies.ground_tick[absolute] = game_time_get() + 1;
	}
	/* (one stuck while following - no nearer for 8 s - within 25 units of the player stops following where it is
	instead of being put beside him: on 020 the stuck rule put allies 6-16 units behind him beside him 169 times in 900 s
	(measured). HALO_H3_ALLY_STUCK_TELEPORT=1: as before) */
	if (h3a_allies.following[absolute] && game_time_get() - h3a_allies.best_time[absolute] > 240 && distance <= 25.0f &&
		!(actor->input.in_midair && origin.z < h3a_allies.ground_z[absolute] - 3.0f) &&
		!(HALO_ENV_TICK("HALO_H3_ALLY_STUCK_TELEPORT") && atoi(HALO_ENV_TICK("HALO_H3_ALLY_STUCK_TELEPORT"))))
	{
		h3a_allies.following[absolute] = FALSE;
		h3a_allies.since[absolute] = game_time_get();
		h3a_allies.stuck_stops++;
		actor_move_halt(actor_index);
		return;
	}
	/* (one left more than H3A_FOLLOW_LOST behind walks to him (it is kept awake: h3a_awake_update) - the
	teleport stays only for a fall; one that comes no nearer for 8 s that far stops and tries again 10 s on.
	HALO_H3_ALLY_FAR_WALK=0: put beside him, as before) */
	if (distance > 25.0f && !(actor->input.in_midair && origin.z < h3a_allies.ground_z[absolute] - 3.0f) &&
		!(HALO_ENV_TICK("HALO_H3_ALLY_FAR_WALK") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_FAR_WALK"))))
	{
		if (h3a_allies.following[absolute] && game_time_get() - h3a_allies.best_time[absolute] > 240)
		{
			h3a_allies.following[absolute] = FALSE;
			h3a_allies.retry[absolute] = game_time_get() + 300;
			h3a_allies.far_stuck++;
			actor_move_halt(actor_index);
			if (h3a_ally_log())
				platform_log("h3 allies: actor %lx (%s) %.1f behind the player came no nearer for 8 s: stops, tries again in 10 s",
					(unsigned long)actor_index, tag_get_name(unit->definition_index), distance);
			return;
		}
		if (h3a_allies.retry[absolute] - game_time_get() > 300)
			h3a_allies.retry[absolute] = 0;
		if (!h3a_allies.following[absolute] && game_time_get() < h3a_allies.retry[absolute])
			return;
		if (!h3a_allies.following[absolute])
			h3a_allies.far_walks++;
	}
	else if (!(HALO_ENV_TICK("HALO_H3_ALLY_TELEPORT") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_TELEPORT"))) &&
		(distance > H3A_FOLLOW_LOST || (h3a_allies.following[absolute] && game_time_get() - h3a_allies.best_time[absolute] > 240) ||
		(actor->input.in_midair && origin.z < h3a_allies.ground_z[absolute] - 3.0f)) &&
		(game_time_get() - h3a_allies.since[absolute] > 150 || origin.z < h3a_allies.ground_z[absolute] - 3.0f))
	{
		real_point3d put = place;

		h3r_point_resolve(&put, &cluster, &surface);
		if (cluster != NONE)
		{
			put.z += 0.2f;
			object_set_position(actor->meta.unit_index, &put, NULL, NULL);
			h3a_allies.ground_z[absolute] = put.z;
			h3a_allies.teleports++;
			h3a_allies.since[absolute] = game_time_get();
			h3a_allies.following[absolute] = FALSE;
			actor_move_halt(actor_index);
			/* (every one logged - the number to bring to 0) */
			platform_log("h3 allies: actor %lx (%s) %.1f behind the player: put beside him at %.1f %.1f %.1f (%ld so far)", (unsigned long)actor_index,
				tag_get_name(unit->definition_index), distance, put.x, put.y, put.z, h3a_allies.teleports);
			return;
		}
	}
	if (h3a_ally_log() && (game_time_get() % 300) == (absolute % 300))
		platform_log("h3 allies: actor %lx (%s) %.1f from the player, action %d, %s", (unsigned long)actor_index,
			tag_get_name(unit->definition_index), distance, (int)actor->state.action, h3a_allies.following[absolute] ? "following" : "with him");
	if (!h3a_allies.following[absolute] && distance > (fighting ? H3A_FOLLOW_FAR_COMBAT : H3A_FOLLOW_FAR))
	{
		h3a_allies.following[absolute] = TRUE;
		h3a_allies.follows++;
		h3a_allies.since[absolute] = game_time_get();
		h3a_allies.best[absolute] = distance;
		h3a_allies.best_time[absolute] = game_time_get();
		if (h3a_ally_log())
			platform_log("h3 allies: actor %lx (%s) %.1f from the player: follows", (unsigned long)actor_index,
				tag_get_name(unit->definition_index), distance);
	}
	if (!h3a_allies.following[absolute])
		return;
	if (distance < H3A_FOLLOW_NEAR)
	{
		h3a_allies.following[absolute] = FALSE;
		h3a_allies.arrivals++;
		actor_move_halt(actor_index);
		return;
	}
	h3r_point_resolve(&place, &cluster, &surface);
	if (cluster == NONE || surface == NONE)
	{
		place = at;
		h3r_point_resolve(&place, &cluster, &surface);
	}
	actor_move_to_point(actor_index, &place, surface, NONE);
	actor->orders.move.override_movement_type = distance > H3A_FOLLOW_RUN || fighting ? _actor_movement_type_combat :
		_actor_movement_type_alert;
}

/* the ledge drop - a STAND-IN for Halo 3's pathfinding jump
hints: Halo 3's actors step and jump down ledges along its navigation
data's hints, which this engine's path search (the BSP's surfaces, no
links down a ledge) does not have, so an actor on a rock or a walkway over
its target stood there for good (Sierra 117's jungle walk: the original game's
Brute captain dropped 2 units from its rock to the player's level within
4 s of seeing him and fired from 9 units, under Xenia; this port's stood on the
rock uncovering for 2 minutes and never fired). An actor that has a
target, has not seen it for 3 s, has moved less than half a unit in 2 s and
is over it (1 unit or more higher, 3..25 units away across) is pushed off
the edge toward it when the ground 1..3 units ahead is 0.8..3.5 units below
its feet with nothing in the way: 3.6 units a second for up to a second,
gravity doing the rest. HALO_H3_LEDGE_DROP=0: none (as before);
HALO_H3_LEDGE_LOG=1: each drop logged */
static struct
{
	long actor_index[MAXIMUM_ACTORS];
	real_point3d was[MAXIMUM_ACTORS];
	long was_tick[MAXIMUM_ACTORS];
	long pushing_until[MAXIMUM_ACTORS];
	real_vector3d push[MAXIMUM_ACTORS];
	real start_z[MAXIMUM_ACTORS];
	long provoked[MAXIMUM_ACTORS];          /* (the tick it was shot or lost a squadmate, NONE not yet) */
	float last_shield[MAXIMUM_ACTORS], last_body[MAXIMUM_ACTORS];   /* (as last seen - a new hit re-arms) */
	short last_living[MAXIMUM_ACTORS];
	short count_seen[1024];                 /* (its encounter's most living actors seen) */
	long drops, refused;
	long last_tick;
	void const *scenario;
	short bsp;
	short wanted, log;
} h3l = { .wanted = -1, .log = -1 };

/* whether the ledge drop may push this actor: an enemy of the player's, on foot, not a sniper (its variant
or weapon named so), not under a command script */
H2_ALIGN static boolean h3l_may_push(struct actor_datum const *actor, struct object_datum const *unit)
{
	long player = local_player_get_player_index(0);
	long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct object_datum *player_object = player_unit != NONE ? object_try_and_get(player_unit) : NULL;
	struct unit_datum const *u = (struct unit_datum const *)unit;
	long weapon;
	char const *name;

	if (!player_object || !game_team_is_enemy(unit->object.owner_team_index, player_object->object.owner_team_index))
		return FALSE;
	name = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : NULL;
	if (name && strstr(name, "sniper"))
		return FALSE;
	weapon = u->unit.current_weapon_index >= 0 ? u->unit.weapon_object_indices[u->unit.current_weapon_index] : NONE;
	if (weapon != NONE && object_try_and_get(weapon) && (name = tag_get_name(object_get(weapon)->definition_index)) != NULL &&
		(strstr(name, "sniper") || strstr(name, "beam_rifle") || strstr(name, "turret")))
	{
		return FALSE;
	}
	if (actor->meta.encounter_index != NONE && h3_campaign_encounter_commanded((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index)))
		return FALSE;
	return TRUE;
}

H2_ALIGN static void h3a_ledge_update(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long tick = (long)game_time_get();

	if (h3l.wanted < 0)
	{
		h3l.wanted = !(getenv("HALO_H3_LEDGE_DROP") && !atoi(getenv("HALO_H3_LEDGE_DROP")));
		h3l.log = getenv("HALO_H3_LEDGE_LOG") && atoi(getenv("HALO_H3_LEDGE_LOG"));
	}
	if (!h3l.wanted || !h3_level_direct_loaded() || game_engine_running())
		return;
	/* (every push state let go when the game goes back - a revert - or the level or structure BSP changes:
	a stale pushing_until kept pushing that actor slot until the old tick came round) */
	if (tick < h3l.last_tick || h3l.scenario != (void const *)global_scenario_get() || h3l.bsp != global_structure_bsp_index)
	{
		long k;

		for (k = 0; k < MAXIMUM_ACTORS; k++)
		{
			h3l.actor_index[k] = NONE;
			h3l.pushing_until[k] = NONE;
			h3l.was_tick[k] = NONE;
			h3l.provoked[k] = NONE;
			h3l.last_living[k] = -1;
		}
		memset(h3l.count_seen, 0, sizeof(h3l.count_seen));
		h3l.scenario = global_scenario_get();
		h3l.bsp = global_structure_bsp_index;
	}
	h3l.last_tick = tick;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct object_datum *unit, *target;
		struct prop_datum *prop;
		real_point3d here, there, probe, top;
		real_vector3d direction, down, across;
		struct collision_result collision;
		real distance, dz;
		int step;

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS || actor->meta.swarm || !(unit = h3a_living_unit(actor)) ||
			unit->object.parent_object_index != NONE)
		{
			continue;
		}
		if (h3l.actor_index[absolute] != iterator.datum_index)
		{
			h3l.actor_index[absolute] = iterator.datum_index;
			h3l.was_tick[absolute] = NONE;
			h3l.pushing_until[absolute] = NONE;
			h3l.provoked[absolute] = NONE;
			h3l.last_living[absolute] = -1;
		}
		/* (provoked - shot (its shield or body under full) or a squadmate gone. The original game's Brute captain on
		its rock (under Xenia, the actors table's raw combat value h3_284 and behaviour h3_98/9a) stayed idle (2, 4/-1) on the rock for 82 s
		while the player shot its Grunts (one recording, ticks 17874..20323), engaged (3, 13/21) at 20341 just after its second Grunt
		died (20321), left the rock at 20416 and landed at 20508; in another it engaged when first hit (shield 0.94 at 6058),
		its shield went to 0 at 6321, two Grunts died (6217, 6334), it left the rock at 6403 and landed at 6485. Both: 2.5-3 s
		after the last provocation. HALO_H3_LEDGE_PROVOKED=0: unseen alone, as before) */
		{
			long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
			short living = 0;

			if (e >= 0 && e < 1024 && encounter_data && (living = encounter_get(e)->current_count) > h3l.count_seen[e])
				h3l.count_seen[e] = living;
			/* (the earlier rule was a latch - once shot, the 2.5 s gate stayed open for good. Now the LATEST
			provocation: a new hit (shield or body lower than last seen) or a squadmate lost since, the gate open from 2.5 s to
			7.5 s after it. HALO_H3_LEDGE_LATCH=1: the latch) */
			if (HALO_ENV_TICK("HALO_H3_LEDGE_LATCH") && atoi(HALO_ENV_TICK("HALO_H3_LEDGE_LATCH")))
			{
				if (h3l.provoked[absolute] == NONE &&
					((unit->object.maximum_shield_vitality > 0.0f && unit->object.shield_vitality < 0.999f) || unit->object.body_vitality < 0.999f ||
					(e >= 0 && e < 1024 && living < h3l.count_seen[e])))
				{
					h3l.provoked[absolute] = tick;
				}
			}
			else
			{
				if (h3l.provoked[absolute] == NONE && h3l.last_living[absolute] < 0)
				{
					/* (first seen: full is the reference; one met already hurt counts as provoked now) */
					h3l.last_shield[absolute] = unit->object.maximum_shield_vitality > 0.0f ? 1.0f : 0.0f;
					h3l.last_body[absolute] = 1.0f;
					h3l.last_living[absolute] = e >= 0 && e < 1024 ? h3l.count_seen[e] : 0;
				}
				if ((unit->object.maximum_shield_vitality > 0.0f && unit->object.shield_vitality < h3l.last_shield[absolute] - 0.001f) ||
					unit->object.body_vitality < h3l.last_body[absolute] - 0.001f ||
					(e >= 0 && e < 1024 && living < h3l.last_living[absolute]))
				{
					h3l.provoked[absolute] = tick;
				}
				h3l.last_shield[absolute] = unit->object.shield_vitality;
				h3l.last_body[absolute] = unit->object.body_vitality;
				if (e >= 0 && e < 1024)
					h3l.last_living[absolute] = living;
			}
		}
		object_get_origin(actor->meta.unit_index, &here);
		/* (being pushed: on until a second has gone or it has dropped) */
		if (h3l.pushing_until[absolute] != NONE)
		{
			if (tick < h3l.pushing_until[absolute] && here.z > h3l.start_z[absolute] - 0.7f)
			{
				unit->object.translational_velocity.i = h3l.push[absolute].i;
				unit->object.translational_velocity.j = h3l.push[absolute].j;
				if (unit->object.translational_velocity.k > 0.0f)
					unit->object.translational_velocity.k = 0.0f;
				continue;
			}
			h3l.pushing_until[absolute] = NONE;
			h3l.was_tick[absolute] = NONE;
			if (h3l.log)
				platform_log("h3 ledge: tick %ld: actor %08lx at %.2f %.2f %.2f, %.2f under where it began", tick, (unsigned long)iterator.datum_index,
					here.x, here.y, here.z, h3l.start_z[absolute] - here.z);
		}
		/* (where it stood 2 s ago) */
		if (h3l.was_tick[absolute] == NONE || tick - h3l.was_tick[absolute] > 60 || tick < h3l.was_tick[absolute])
		{
			if (h3l.was_tick[absolute] != NONE && tick - h3l.was_tick[absolute] <= 90 && tick >= h3l.was_tick[absolute] &&
				distance_squared3d(&here, &h3l.was[absolute]) < 0.25f)
			{
				goto stuck;
			}
			h3l.was[absolute] = here;
			h3l.was_tick[absolute] = tick;
		}
		continue;
	stuck:
		h3l.was[absolute] = here;
		h3l.was_tick[absolute] = tick;
		if (actor->target.target_prop_index == NONE || actor->state.combat_status < 2 || actor->input.in_midair ||
			actor->state.action == _actor_action_flee || actor->state.action == _actor_action_vehicle ||
			(actor->target.target_last_visible_time != NONE && tick - actor->target.target_last_visible_time < 90) ||
			!h3l_may_push(actor, unit))
		{
			continue;
		}
		if (!(HALO_ENV_TICK("HALO_H3_LEDGE_PROVOKED") && !atoi(HALO_ENV_TICK("HALO_H3_LEDGE_PROVOKED"))) &&
			(h3l.provoked[absolute] == NONE || tick - h3l.provoked[absolute] < 75 ||
			(tick - h3l.provoked[absolute] > 225 && !(HALO_ENV_TICK("HALO_H3_LEDGE_LATCH") && atoi(HALO_ENV_TICK("HALO_H3_LEDGE_LATCH"))))))
		{
			continue;
		}
		prop = prop_get(actor->target.target_prop_index);
		if (prop->unit_index == NONE || !(target = object_try_and_get(prop->unit_index)))
			continue;
		object_get_origin(prop->unit_index, &there);
		direction.i = there.x - here.x;
		direction.j = there.y - here.y;
		direction.k = 0.0f;
		distance = sqrtf(direction.i * direction.i + direction.j * direction.j);
		dz = there.z - here.z;
		if (dz > -1.0f || distance < 3.0f || distance > 25.0f)
			continue;
		direction.i /= distance;
		direction.j /= distance;
		for (step = 0; step < 4; step++)
		{
			real ahead = 1.0f + 0.6f * (real)step;
			real drop;

			top = here;
			top.z += 0.5f;
			across.i = direction.i * ahead;
			across.j = direction.j * ahead;
			across.k = 0.0f;
			/* (nothing in the way at its middle) */
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &top, &across, NONE,
				&collision))
			{
				break;
			}
			probe.x = top.x + across.i;
			probe.y = top.y + across.j;
			probe.z = top.z;
			down.i = down.j = 0.0f;
			down.k = -4.5f;
			if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &probe, &down, NONE,
				&collision))
			{
				continue;
			}
			drop = here.z - collision.point.z;
			if (drop < 0.8f)
				continue;
			if (drop > 3.5f)
				break;
			/* (the whole push - 3.6 units -, not only to the landing: nothing in the way (structure or
			objects), and every place on it with ground under it within 3.5 units of its feet, inside a cluster and outside
			the campaign's kill volumes) */
			{
				real_vector3d whole;
				real k;
				boolean clear = TRUE;
				struct location location;

				whole.i = direction.i * 3.6f;
				whole.j = direction.j * 3.6f;
				whole.k = 0.0f;
				if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
					FLAG(_collision_test_objects_vehicles_bit), &top, &whole, actor->meta.unit_index, &collision) &&
					collision.t * 3.6f < ahead + 0.5f)
				{
					clear = FALSE;
				}
				for (k = ahead; clear && k <= 3.61f; k += 0.6f)
				{
					real_point3d at = top, ground;

					at.x += direction.i * k;
					at.y += direction.j * k;
					down.i = down.j = 0.0f;
					down.k = -4.5f;
					if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &at, &down, NONE,
						&collision) || here.z - collision.point.z > 3.5f)
					{
						clear = FALSE;
						break;
					}
					ground = collision.point;
					ground.z += 0.3f;
					scenario_location_from_point(&location, &ground);
					if (location.cluster_index == NONE || h3_campaign_point_killed(&ground))
						clear = FALSE;
				}
				if (!clear)
				{
					h3l.refused++;
					if (h3l.log)
						platform_log("h3 ledge: tick %ld: actor %08lx at %.2f %.2f %.2f: not pushed (the way past the edge is blocked, has no "
							"ground, leaves the level or is a kill volume); %ld refused", tick, (unsigned long)iterator.datum_index, here.x, here.y,
							here.z, h3l.refused);
					break;
				}
			}
			h3l.push[absolute].i = direction.i * 3.6f / TICKS_PER_SECOND;
			h3l.push[absolute].j = direction.j * 3.6f / TICKS_PER_SECOND;
			h3l.push[absolute].k = 0.0f;
			h3l.start_z[absolute] = here.z;
			h3l.pushing_until[absolute] = tick + TICKS_PER_SECOND;
			h3l.drops++;
			/* (every drop logged) */
				platform_log("h3 ledge: tick %ld: actor %08lx (%s) at %.2f %.2f %.2f, its target %.1f across and %.1f under, unseen %.1f s: "
					"pushed off toward it (the ground %.1f ahead, %.2f down; provoked %.1f s ago); %ld drops", tick, (unsigned long)iterator.datum_index,
					tag_get_name(unit->definition_index), here.x, here.y, here.z, distance, -dz,
					actor->target.target_last_visible_time != NONE ? (real)(tick - actor->target.target_last_visible_time) / TICKS_PER_SECOND : -1.0f,
					ahead, drop, h3l.provoked[absolute] != NONE ? (real)(tick - h3l.provoked[absolute]) / TICKS_PER_SECOND : -1.0f, h3l.drops);
			break;
		}
	}
}

/* the player's allies kept awake: this engine lets an encounter
whose actors no player can see go dormant (encounters.c: no update, no
orders), so the follow above never ran for allies left out of sight - a
mission's allies placed where the player is not yet (in a matched fight all 9
stood 25..35 units away, action none, for the whole fight, while the original game's
sq_marines came to the player and fired 100 rounds, under Xenia) or left
behind by a revert or a teleport (in one run 6 of 9 never moved again). Halo 3's
allies follow the player's progress through their tasks wherever he is; an
encounter not of an enemy team with living actors is forced active, once a
half second. HALO_H3_ALLY_ACTIVE=0: as before */
H2_ALIGN static void h3a_allies_awake_update(void)
{
	struct scenario *scenario = global_scenario_get();
	static short wanted = -1;
	long player = local_player_get_player_index(0), unit;
	struct object_datum *player_object;
	struct data_iterator iterator;
	struct actor_datum *actor;
	real_point3d at;
	static float nearest[1024];
	short i;

	if (wanted < 0)
		wanted = !(getenv("HALO_H3_ALLY_ACTIVE") && !atoi(getenv("HALO_H3_ALLY_ACTIVE")));
	/* (h3_ai_round1.c keeps the squads active - level-wide for allies) */
	{
		boolean h3_ai1_keeps_awake(void);

		if (h3_ai1_keeps_awake())
			return;
	}
	/* (another level - its encounters are not the ones this file forced) */
	if (h3a_allies.scenario != (void const *)scenario)
	{
		h3a_allies.scenario = scenario;
		memset(h3a_allies.forced, 0, sizeof(h3a_allies.forced));
		memset(h3a_allies.forced_actor, 0, sizeof(h3a_allies.forced_actor));
		memset(h3a_allies.joined_encounter, 0, sizeof(h3a_allies.joined_encounter));
	}
	if (!wanted || !h3a_allies_on() || (game_time_get() % 15) != 0 || !scenario || !encounter_data || player == NONE ||
		(unit = player_get(player)->unit_index) == NONE || !(player_object = object_try_and_get(unit)))
	{
		return;
	}
	/* (only near the player - an ally encounter with a living actor within H3A_AWAKE_NEAR of him is forced
	active, let sleep again (the flag this file set cleared) once all are past H3A_AWAKE_FAR: allies far ahead or behind, other
	teams made allies by ai_allegiance level-wide, no longer kept awake for good. HALO_H3_ALLY_AWAKE_RANGE=0: level-wide as before) */
	object_get_origin(player_object->object.parent_object_index != NONE ? player_object->object.parent_object_index : unit, &at);
	for (i = 0; i < 1024; i++)
		nearest[i] = 1e9f;
	h3a_allies.awake_now = 0;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
		long a = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		real_point3d origin;
		float d;

		if (actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) || actor->meta.swarm)
			continue;
		object_get_origin(actor->meta.unit_index, &origin);
		d = sqrtf(distance_squared3d(&origin, &at));
		if (HALO_ENV_TICK("HALO_H3_ALLY_AWAKE_RANGE") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_AWAKE_RANGE")))
			d = 0.0f;
		if (e >= 0 && e < 1024 && d < nearest[e])
			nearest[e] = d;
		/* (an ally the structure BSP switch took out of its encounter - this engine's encounterless actors, as the
		parts' switches leave them - is woken by its own flag: encounters.c's encounterless activation) */
		if (actor->meta.encounterless && a >= 0 && a < H3A_ALLIES_MAXIMUM &&
			!game_team_is_enemy(actor->meta.team_index, player_object->object.owner_team_index))
		{
			boolean keep = h3a_allies.joined[a] && !(HALO_ENV_TICK("HALO_H3_ALLY_FAR_WALK") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_FAR_WALK")));

			if ((d < H3A_AWAKE_NEAR || keep) && !actor->meta.force_active)
			{
				actor->meta.force_active = TRUE;
				h3a_allies.forced_actor[a] = 1;
				h3a_allies.woken++;
			}
			else if (d > H3A_AWAKE_FAR && !keep && h3a_allies.forced_actor[a] && actor->meta.force_active)
			{
				actor->meta.force_active = FALSE;
				h3a_allies.forced_actor[a] = 0;
				h3a_allies.let_sleep++;
			}
		}
	}
	for (i = 0; i < scenario->ai_encounters.count && i < 1024; i++)
	{
		struct encounter_datum *encounter = encounter_get(i);

		/* (a squad that joined the player and no command script runs stays awake however far behind -
		before, it slept past 50 wu, and nothing brought it on: 040 and 100 ran 900 s with no ally near him) */
		boolean keep = h3a_allies.joined_encounter[i] && !h3_campaign_encounter_commanded((short)i) &&
			!(HALO_ENV_TICK("HALO_H3_ALLY_FAR_WALK") && !atoi(HALO_ENV_TICK("HALO_H3_ALLY_FAR_WALK")));

		if (game_team_is_enemy(encounter->team_index, player_object->object.owner_team_index))
			continue;
		if (encounter->current_count > 0 && !encounter->force_active && (nearest[i] < H3A_AWAKE_NEAR || keep))
		{
			encounter->force_active = TRUE;
			h3a_allies.forced[i] = 1;
			h3a_allies.woken++;
		}
		else if (h3a_allies.forced[i] && encounter->force_active && (encounter->current_count <= 0 || (nearest[i] > H3A_AWAKE_FAR && !keep)))
		{
			encounter->force_active = FALSE;
			h3a_allies.forced[i] = 0;
			h3a_allies.let_sleep++;
		}
		h3a_allies.awake_now += h3a_allies.forced[i];
	}
}

/* (each tick) the player's vehicle standing: the allies near it take its seats */
H2_ALIGN static void h3a_boarding_update(void)
{
	long player = local_player_get_player_index(0), unit, vehicle, parent;
	struct data_iterator iterator;
	struct actor_datum *actor;
	struct object_datum *object;
	real_point3d at;
	real_vector3d const *v;

	if (!h3a_allies_on() || (game_time_get() % 15) != 0 || player == NONE || (unit = player_get(player)->unit_index) == NONE ||
		!object_try_and_get(unit) || (vehicle = object_get(unit)->object.parent_object_index) == NONE)
	{
		return;
	}
	while ((parent = object_get(vehicle)->object.parent_object_index) != NONE)
		vehicle = parent;
	object = object_get(vehicle);
	if (object->object.type != _object_type_vehicle || object->object.body_vitality < 0.5f)
		return;
	v = &object->object.translational_velocity;
	if (v->i * v->i + v->j * v->j + v->k * v->k > 0.25f)
		return;
	object_get_origin(vehicle, &at);
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		real_point3d origin;

		if (actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) || actor->meta.swarm ||
			object_get(actor->meta.unit_index)->object.parent_object_index != NONE || actor->state.action == _actor_action_vehicle ||
			game_team_is_enemy(object_get(actor->meta.unit_index)->object.owner_team_index, object_get(unit)->object.owner_team_index))
		{
			continue;
		}
		object_get_origin(actor->meta.unit_index, &origin);
		if (distance_squared3d(&origin, &at) >= 12.0f * 12.0f)
			continue;
		if (actor_action_try_to_enter_vehicle(iterator.datum_index, vehicle, "", NONE, 0, NULL))
		{
			h3a_allies.boardings++;
			if (h3a_ally_log())
				platform_log("h3 allies: actor %lx boards the player's %s", (unsigned long)iterator.datum_index, tag_get_name(object->definition_index));
		}
	}
}

H2_ALIGN static void h3_ai_update_body(void);

H2_ALIGN void h3_ai_update(void)
{

	unsigned long long began = 0;

	if (h3t.on < 0)
		h3t.on = getenv("HALO_H3_AI_TIMING") && atoi(getenv("HALO_H3_AI_TIMING"));
	if (h3t.on)
	{
		began = vita_host_time_us();
		if (h3t.first && h3t.last >= h3t.first)
			h3t.span_us += h3t.last - h3t.first;
		h3t.first = h3t.last = 0;
		if (h3t.previous)
			h3t.tick_us += began - h3t.previous;
		h3t.previous = began;
		if (++h3t.ticks >= 900)
		{
			platform_log("h3 ai: timing over %ld ticks: %.3f ms a tick (wall), actors' updates %.3f ms a tick (%.1f actor updates a tick), "
				"h3_ai_update %.3f ms", h3t.ticks, h3t.tick_us / 1000.0 / h3t.ticks, h3t.span_us / 1000.0 / h3t.ticks, (double)h3t.actors / h3t.ticks,
				h3t.own_us / 1000.0 / h3t.ticks);
			h3t.ticks = h3t.actors = 0;
			h3t.span_us = h3t.tick_us = h3t.own_us = 0;
		}
	}
	h3_ai_update_body();
	if (h3t.on)
		h3t.own_us += vita_host_time_us() - began;
}

H2_ALIGN static void h3_ai_update_body(void)
{
	struct scenario *scenario;
	struct encounter_definition *encounter;
	long player, unit, tick;
	struct object_datum *object;
	static real last_shield = -1.0f, last_body = -1.0f;

	/* (the AI switches of the run, once per level) */
	{
		static void const *logged;
		extern char **environ;

		if (h3_level_direct_loaded() && logged != (void const *)global_scenario_get())
		{
			char text[700];
			size_t used = 0;
			char **e;

			logged = global_scenario_get();
			text[0] = 0;
			for (e = environ; e && *e; e++)
				if ((!strncmp(*e, "HALO_H3_AI", 10) || !strncmp(*e, "HALO_H3_ALLY", 12) || !strncmp(*e, "HALO_H3_LEDGE", 13) ||
					!strncmp(*e, "HALO_H3_BERSERK", 15)) && used + strlen(*e) + 2 < sizeof(text))
				{
					used += (size_t)snprintf(text + used, sizeof(text) - used, "%s%s", used ? " " : "", *e);
				}
			platform_log("h3 ai: switches: %s (defaults: allies awake within %.0f wu, join %.0f, ledge drop provoked, berserk enemies only, "
				"rolls by tick)", text[0] ? text : "none set", H3A_AWAKE_NEAR, H3A_JOIN);
		}
	}
	{
		void h3_ai1_update(void);

		h3_ai1_update();
	}
	{
		void h3_ai2_update(void);

		h3_ai2_update();
	}
	h3a_berserk_update();
	h3a_ledge_update();
	h3a_allies_awake_update();
	h3a_boarding_update();
	/* (the counts once a minute in every campaign run - teleports per mission are the number to bring to 0) */
	if (h3a_allies_on() && game_time_get() > 0 && (game_time_get() % 1800) == 0)
		platform_log("h3 allies: %ld follows, %ld arrivals, %ld put beside the player, %ld boardings; %ld encounters kept awake now "
			"(%ld woken, %ld let sleep); follow ticks refused: %ld not joined, %ld under a command script; ledge drops %ld (%ld refused); "
			"stopped following when stuck near him %ld; far behind walked %ld, stopped there %ld",
			h3a_allies.follows, h3a_allies.arrivals, h3a_allies.teleports, h3a_allies.boardings, h3a_allies.awake_now, h3a_allies.woken,
			h3a_allies.let_sleep, h3a_allies.waiting, h3a_allies.commanded, h3l.drops, h3l.refused, h3a_allies.stuck_stops,
			h3a_allies.far_walks, h3a_allies.far_stuck);

	if (h3r.asked < 0)
	{
		char const *setting = getenv("HALO_H3_AI_RANGE");
		char const *at = getenv("HALO_H3_AI_RANGE_AT");

		h3r.asked = 0;
		if (setting && *setting)
		{
			char const *colon = strchr(setting, ':');

			h3r.asked = 1;
			h3r.distance = 8.0f;
			h3r.see_seconds = 3.0f;
			snprintf(h3r.squad, sizeof(h3r.squad), "%.*s", colon ? (int)(colon - setting) : (int)strlen(setting), setting);
			if (colon)
				sscanf(colon + 1, "%f:%f", &h3r.distance, &h3r.see_seconds);
			if (at && sscanf(at, "%f,%f,%f", &h3r.at.x, &h3r.at.y, &h3r.at.z) == 3)
				h3r.at_given = TRUE;
		}
	}
	if (!h3r.asked || !h3_level_direct_loaded())
		return;
	tick = (long)game_time_get();
	if (tick < h3r.last_tick || h3r.last_tick == 0)
	{
		h3r.stood_tick = h3r.placed_tick = 0;
		h3r.encounter = NONE;
		h3r.seen = FALSE;
		last_shield = last_body = -1.0f;
	}
	h3r.last_tick = tick;
	player = local_player_get_player_index(0);
	unit = player != NONE ? player_get(player)->unit_index : NONE;
	scenario = global_scenario_get();
	if (unit == NONE || !(object = object_try_and_get(unit)) || !scenario)
		return;
	if (!h3r.stood_tick && tick >= 5)
	{
		real_point3d place, middle;
		real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
		short i;
		float d;

		h3r.stood_tick = tick;
		h3r.stood_bsp = global_structure_bsp_index;
		for (i = 0; i < scenario->ai_encounters.count; i++)
		{
			encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition);
			if (!strcmp(encounter->name, h3r.squad))
				break;
		}
		if (i >= scenario->ai_encounters.count)
		{
			platform_log("h3 range: no squad %s in this structure BSP (of %ld)", h3r.squad, (long)scenario->ai_encounters.count);
			/* (the names there, for a probe) */
			for (i = 0; i < scenario->ai_encounters.count; i++)
				platform_log("h3 range: squad %d %s", (int)i, TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition)->name);
			h3r.asked = 0;
			return;
		}
		encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition);
		/* (HALO_H3_AI_RANGE_AT: the player's place given - the squad's middle
		still faced; no place of its own needed) */
		if (encounter->squads.count >= 1 && h3r.at_given && !h3r_place_find(encounter, &place, &middle))
		{
			struct squad_definition *squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, 0, struct squad_definition);
			long k;

			middle.x = middle.y = middle.z = 0.0f;
			for (k = 0; k < squad->starting_locations.count; k++)
			{
				struct actor_starting_location *l = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, k, struct actor_starting_location);

				middle.x += l->position.x / squad->starting_locations.count;
				middle.y += l->position.y / squad->starting_locations.count;
				middle.z += l->position.z / squad->starting_locations.count;
			}
			place = h3r.at;
		}
		else if (encounter->squads.count < 1 || !h3r_place_find(encounter, &place, &middle))
		{
			platform_log("h3 range: no place for the player near %s", h3r.squad);
			/* (its squads' starting places, for HALO_H3_AI_RANGE_AT and a structure BSP switch) */
			{
				long q, k;

				for (q = 0; q < encounter->squads.count; q++)
				{
					struct squad_definition *squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, q, struct squad_definition);

					for (k = 0; k < squad->starting_locations.count && k < 4; k++)
					{
						struct actor_starting_location *l = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, k, struct actor_starting_location);

						platform_log("h3 range: %s squad %ld place %ld at %.2f %.2f %.2f (structure BSP now %d)", h3r.squad, q, k,
							l->position.x, l->position.y, l->position.z, (int)global_structure_bsp_index);
					}
				}
			}
			h3r.asked = 0;
			return;
		}
		h3r.encounter = i;
		if (h3r.at_given)
			place = h3r.at;
		place.z += 0.1f;
		forward.i = middle.x - place.x;
		forward.j = middle.y - place.y;
		forward.k = 0.0f;
		d = sqrtf(forward.i * forward.i + forward.j * forward.j);
		if (d < 0.01f)
			forward.i = 1.0f, d = 1.0f;
		forward.i /= d;
		forward.j /= d;
		object_set_position(unit, &place, &forward, &up);
		/* (HALO_H3_AI_RANGE_VITALITY=0 keeps the player's own vitality - a hit's points as the game deals them) */
		if (!HALO_ENV_TICK("HALO_H3_AI_RANGE_VITALITY") || atof(HALO_ENV_TICK("HALO_H3_AI_RANGE_VITALITY")) > 0.0)
			unit_scripting_set_maximum_vitality(unit, HALO_ENV_TICK("HALO_H3_AI_RANGE_VITALITY") ? (real)atof(HALO_ENV_TICK("HALO_H3_AI_RANGE_VITALITY")) : 10000.0f,
				HALO_ENV_TICK("HALO_H3_AI_RANGE_VITALITY") ? (real)atof(HALO_ENV_TICK("HALO_H3_AI_RANGE_VITALITY")) : 10000.0f);
		platform_log("h3 range: tick %ld: the player at %.2f %.2f %.2f facing %.1f deg, %.2f from the squad's middle; vitality 10000 / 10000", tick,
			place.x, place.y, place.z, atan2f(forward.j, forward.i) * 57.29578f, d);
		return;
	}
	if (h3r.encounter == NONE)
		return;
	if (!h3r.placed_tick && tick >= h3r.stood_tick + 60 && h3r_cinematic_wait(tick))
	{
		encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, h3r.encounter, struct encounter_definition);
		h3r_encounter_prepare(encounter);
		ai_scripting_place((long)h3r.encounter);
		h3r.placed_tick = tick;
		platform_log("h3 range: tick %ld: %s placed: %d of them", tick, h3r.squad, (int)ai_scripting_living_count((long)h3r.encounter));
		/* (HALO_H3_AI_RANGE_ALSO=squad,squad..: those placed too, where they start - the allies of a matched fight, whom
		the follow brings to the player) */
		if (HALO_ENV_TICK("HALO_H3_AI_RANGE_ALSO"))
		{
			char list[256], *name, *save = NULL;
			short i;

			snprintf(list, sizeof(list), "%s", HALO_ENV_TICK("HALO_H3_AI_RANGE_ALSO"));
			for (name = strtok_r(list, ",", &save); name; name = strtok_r(NULL, ",", &save))
			{
				for (i = 0; i < scenario->ai_encounters.count; i++)
				{
					struct encounter_definition *also = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition);

					if (strcmp(also->name, name))
						continue;
					h3r_encounter_prepare(also);
					ai_scripting_place((long)i);
					platform_log("h3 range: tick %ld: %s placed too: %d of them", tick, name, (int)ai_scripting_living_count((long)i));
					/* (HALO_H3_AI_RANGE_ALSO_AT=squad@x,y,z@x,y,z;squad@..: its actors put at those places in
					turn - where the original game had them when the fight began -, not left at their mission start for the follow to fetch) */
					if (HALO_ENV_TICK("HALO_H3_AI_RANGE_ALSO_AT"))
					{
						char const *spec = strstr(HALO_ENV_TICK("HALO_H3_AI_RANGE_ALSO_AT"), name);
						struct data_iterator actors;
						struct actor_datum *actor;

						if (spec && spec[strlen(name)] == '@')
						{
							spec += strlen(name);
							data_iterator_new(&actors, actor_data);
							while (spec && *spec == '@' && (actor = (struct actor_datum *)data_iterator_next(&actors)) != NULL)
							{
								real_point3d put;

								if (actor->meta.encounter_index == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != i ||
									actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index))
								{
									continue;
								}
								if (sscanf(spec + 1, "%f,%f,%f", &put.x, &put.y, &put.z) != 3)
									break;
								put.z += 0.1f;
								object_set_position(actor->meta.unit_index, &put, NULL, NULL);
								platform_log("h3 range: tick %ld: %s's actor %08lx (%s) put at %.2f %.2f %.2f", tick, name, (unsigned long)actors.datum_index,
									tag_get_name(object_get(actor->meta.unit_index)->definition_index), put.x, put.y, put.z);
								spec = strpbrk(spec + 1, "@;");
							}
						}
					}
					break;
				}
			}
		}
	}
	if (h3r.placed_tick && !h3r.seen && tick >= h3r.placed_tick + (long)(h3r.see_seconds * TICKS_PER_SECOND))
	{
		h3r.seen = TRUE;
		ai_scripting_magically_see_unit((long)h3r.encounter, unit);
		platform_log("h3 range: tick %ld: %s sees the player", tick, h3r.squad);
	}
	/* the player's vitality as it drops; the squad every half second */
	if (last_shield >= 0.0f && (object->object.shield_vitality < last_shield - 1e-7f || object->object.body_vitality < last_body - 1e-7f))
	{
		platform_log("h3 range: tick %ld: player hit: shield %.6f -> %.6f (%.2f), body %.6f -> %.6f (%.2f)", tick, last_shield,
			object->object.shield_vitality, (last_shield - object->object.shield_vitality) * object->object.maximum_shield_vitality, last_body,
			object->object.body_vitality, (last_body - object->object.body_vitality) * object->object.maximum_body_vitality);
	}
	last_shield = object->object.shield_vitality;
	last_body = object->object.body_vitality;
	if (h3r.placed_tick && (tick - h3r.placed_tick) % 15 == 0)
	{
		struct object_iterator iterator;
		struct object_datum *other;
		real_point3d here;

		object_get_origin(unit, &here);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((other = object_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *u = (struct unit_datum *)other;
			struct actor_datum *actor;

			if (iterator.index == unit || u->unit.actor_index == NONE)
				continue;
			actor = actor_get(u->unit.actor_index);
			platform_log("h3 range: tick %ld: actor %lx %s at %.2f %.2f %.2f distance %.3f action %d fire %d body %.2f shield %.2f%s"
				" (combat %d, target prop %lx, weapon %lx)", tick,
				(unsigned long)u->unit.actor_index,
				actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "?",
				other->object.position.x, other->object.position.y, other->object.position.z,
				(real)sqrt(distance_squared3d(&here, &other->object.position)), (int)actor->state.action, (int)actor->control.fire_state,
				other->object.body_vitality, other->object.shield_vitality,
				TEST_FLAG(other->object.damage_flags, _object_dead_bit) ? " dead" : "", (int)actor->state.combat_status,
				(unsigned long)actor->target.target_prop_index, (unsigned long)u->unit.weapon_object_indices[u->unit.current_weapon_index < 0 ? 0 : u->unit.current_weapon_index]);
		}
	}
}

#else

void h3_ai_sources_reset(void)
{
}

long h3_ai_source_add(char const *name, float const *patterns, short pattern_count, float const *ramps)
{
	(void)name;
	(void)patterns;
	(void)pattern_count;
	(void)ramps;
	return NONE;
}

void h3_ai_fire_update(long actor_index, short state, boolean changed)
{
	(void)actor_index;
	(void)state;
	(void)changed;
}

boolean h3_ai_fire_ramps_of(long actor_index, float const **ramps) { (void)actor_index; (void)ramps; return FALSE; }
boolean h3_ai_fire_patterns_of(long actor_index, float const **pattern0, float const **pattern1) { (void)actor_index; (void)pattern0; (void)pattern1; return FALSE; }
real const *h3_ai_fire_pattern(long actor_index)
{
	(void)actor_index;
	return NULL;
}

void h3_ai_fire_log_burst(long actor_index, real distance, real origin_radius, real return_radius, real error, short ticks)
{
	(void)actor_index;
	(void)distance;
	(void)origin_radius;
	(void)return_radius;
	(void)error;
	(void)ticks;
}

void h3_ai_fire_log_shot(long actor_index)
{
	(void)actor_index;
}

void h3_ai_fire_log_hit(long object_index, long owner_object_index, long definition_index, real shield_before, real body_before)
{
	(void)object_index;
	(void)owner_object_index;
	(void)definition_index;
	(void)shield_before;
	(void)body_before;
}

long h3_ai_berserk_add(char const *name, struct h3_ai_charge const *charge)
{
	(void)name;
	(void)charge;
	return NONE;
}

void h3_ai_update(void)
{
}

void h3_ai_actor_orders(long actor_index)
{
	(void)actor_index;
}

boolean h3_ai_unit_berserk_seat(long unit_index)
{
	(void)unit_index;
	return FALSE;
}

#endif

/* mpbots.c's path learning on a Halo 3 level (h3_ai.h): in every build with the bots, the handhelds'
too - without it each failed avoidance beside a level's instanced geometry learnt an object the full
list never kept, the search was asked again, and the bots walked with no path */
#include <stdlib.h>
#include <string.h>
char *tag_get_name(long tag_index);

static boolean h3_ai_nav_learn_on(void)
{
	static signed char on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_NAV_LEARN");

		on = !(setting && !atoi(setting));
	}
	return on;
}

boolean h3_ai_instance_object(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;

	return name && !strncmp(name, "h3\\instances\\", 13);
}

boolean h3_ai_instance_machine_no_door(long definition_index)
{
#ifdef HALO_VITA
	return h3_ai_instance_object(definition_index);
#else
	(void)definition_index;
	return FALSE;
#endif
}

boolean h3_ai_nav_object_tested(long definition_index)
{
	static signed char tested = -1;

	if (tested < 0)
	{
		char const *setting = getenv("HALO_H3_NAV_OBJECTS");

		tested = !(setting && atof(setting) == 0.0);
	}
	if (!h3_ai_nav_learn_on() || !tested)
		return FALSE;
	return h3_ai_instance_object(definition_index);
}

boolean h3_ai_nav_learn_full_stops(void)
{
	return h3_ai_nav_learn_on();
}

/* The engine's own path searches on a Halo 3 level with added floors (ai_nav.h): path.c's and bipeds.c's
calls, here so that a build without the navigation module still links. */
#include "halo_port_features.h"
#if HALO_AI_NAV
#if !(defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL))
/* (a build this file's game headers are not read in: the point type first) */
#include "math/real_math.h"
#endif
#include "ai_nav.h"
#endif
struct path_state;

#if !(defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL))
/* (a build this file's game headers are not read in: no count) */
#include "math/real_math.h"
static void h3_nav_actor_moves(void)
{
}
#else
/* (debug: HALO_H3_ACTOR_MOVES=1) how far the living actors' bipeds moved in the last five seconds, by team:
tells a level whose actors stand still (no way found on its floors) from one whose actors walk */
static void h3_nav_actor_moves(void)
{
	static signed char wanted = -1;
	static long last_tick = -1;
	static real_point3d last_place[256];
	static long last_unit[256];
	long now = (long)game_time_get();

	if (wanted < 0)
		wanted = getenv("HALO_H3_ACTOR_MOVES") && atoi(getenv("HALO_H3_ACTOR_MOVES")) > 0;
	if (!wanted || (last_tick >= 0 && now >= last_tick && now < last_tick + 150))
		return;
	{
		struct data_iterator iterator;
		struct actor_datum *actor;
		long count[4] = { 0, 0, 0, 0 }, moved[4] = { 0, 0, 0, 0 };
		real total[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct object_datum *object;
			long slot = iterator.absolute_index % 256, team;

			if (actor->meta.unit_index == NONE || !(object = object_try_and_get(actor->meta.unit_index)) ||
				TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.type != _object_type_biped)
			{
				continue;
			}
			team = object->object.owner_team_index;
			team = team < 0 ? 0 : team > 3 ? 3 : team;
			count[team]++;
			if (last_tick >= 0 && now >= last_tick && last_unit[slot] == actor->meta.unit_index)
			{
				real distance = (real)sqrt(distance_squared3d(&object->object.position, &last_place[slot]));

				total[team] += distance;
				moved[team] += distance > 0.5f;
			}
			last_unit[slot] = actor->meta.unit_index;
			last_place[slot] = object->object.position;
		}
		platform_log("h3 ai: actors moved by tick %ld: team 0: %ld of %ld, %.1f units; team 1: %ld of %ld, %.1f; team 2: %ld of %ld, %.1f; "
			"team 3 and over: %ld of %ld, %.1f", now, moved[0], count[0], total[0], moved[1], count[1], total[1], moved[2], count[2], total[2],
			moved[3], count[3], total[3]);
	}
	last_tick = now;
}
#endif

void h3_nav_actor_path(struct path_state *state, boolean begin)
{
	h3_nav_actor_moves();
#if HALO_AI_NAV
	ai_nav_actor_path(state, begin);
#else
	(void)state;
	(void)begin;
#endif
}

long h3_nav_actor_path_end(struct path_state const *state, real_point3d const *point, long surface_index)
{
#if HALO_AI_NAV
	return ai_nav_actor_path_end(state, point, surface_index);
#else
	(void)state;
	(void)point;
	return surface_index;
#endif
}

long h3_nav_actor_ground_surface(real_point3d const *origin, real_point3d *point)
{
	h3_nav_actor_moves();
#if HALO_AI_NAV
	return ai_nav_actor_ground_surface(origin, point);
#else
	(void)origin;
	(void)point;
	return NONE;
#endif
}
