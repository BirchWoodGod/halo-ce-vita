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

/* (h3pc6, rules again in h3-ai) Halo 3's berserking, from its characters'
charge properties (h3_characters.c h3_ai_berserk_add; the fields' meanings
from the public tag layout's descriptions, h3_ai.h). An actor goes berserk -
this engine's berserk, actor_berserk: its roar (a Halo 3 graph's go_berserk,
h2_animation.c) and its charge - when
- its shield goes down (a Brute's power armor) with a target: by the
  shield-down chance at its target's distance, the upper bound at the
  ranges' near end and under, the lower at the far end and over, a line
  between (h3pc6 took the bounds as easy..legendary and refused any target
  outside the ranges: the census never saw one, the logs show the rolls
  refused at 0.3..2.5 units);
- it leads (the living actor of its encounter with the most body vitality,
  over others - a captain or chieftain over minors and grunts; a stand-in
  for Halo 3's squad leader) and its last follower dies: by the
  leader-abandoned chance, once (h3pc6 rolled the followers when the leader
  died: the field says the leader's);
- (a follower whose leader dies: by its broken kamikaze chance, once - a
  Grunt's kamikaze run, here this engine's charge, STAND-IN: no grenades
  in hand)
- it charges, with "berserk whenever charge" set;
never with "don't use berserk mode", no more in an encounter (a clump) at
once than the difficulty's most (kamikazes their own most); it stops after
the cooldown with no target ("time I stay berserk after losing my target";
h3pc6 took it as the time between two). HALO_H3_BERSERK=0: none of it (this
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

	if (h3b.wanted < 0)
		h3b.wanted = !(getenv("HALO_H3_BERSERK") && !atoi(getenv("HALO_H3_BERSERK")));
	if (!h3b.wanted || !h3b.count || !h3_level_direct_loaded())
		return;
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
		else if (h3b.actors[absolute].leader_seen && !h3b.actors[absolute].leader_rolled && b->c.kamikaze_chance > 0.0f)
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
		if (getenv("HALO_H3_BERSERK_CHANCE"))
			chance = (float)atof(getenv("HALO_H3_BERSERK_CHANCE"));
		if (h3a_random() >= chance)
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

/* (units.c, h3pc7) whether a unit's actor is berserking on a Halo 3 level:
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


/* ---------- Halo 3's allies (h3/pc-acc8): Marines and the Arbiter keep
with the player and ride with him

Halo 3 moves its allies by its objectives' tasks - most of a mission's
ally squads sit in tasks that follow the player (their areas the ones near
him) - which this engine's actors do not run: placed, they stood at their
starting locations or the few firing positions near them while the player
walked on (the owner's playtest: "the marines and arbiter wasn't doing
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

static struct
{
	boolean following[H3A_ALLIES_MAXIMUM];
	long since[H3A_ALLIES_MAXIMUM];
	float best[H3A_ALLIES_MAXIMUM];         /* (its nearest to the player since it began to follow) */
	long best_time[H3A_ALLIES_MAXIMUM];     /* (when it came that near) */
	float ground_z[H3A_ALLIES_MAXIMUM];     /* (h3-ai: where it last stood) */
	long ground_tick[H3A_ALLIES_MAXIMUM];
	long follows, arrivals, teleports, boardings;
} h3a_allies;

H2_ALIGN static boolean h3a_allies_on(void)
{
	char const *setting = getenv("HALO_H3_ALLY_FOLLOW");

	return h3_level_direct_loaded() && !game_engine_running() && !(setting && !atoi(setting));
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

	if (!h3a_allies_on())
		return;
	actor = actor_get(actor_index);
	absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	if (absolute < 0 || absolute >= H3A_ALLIES_MAXIMUM)
		return;
	player = local_player_get_player_index(0);
	player_unit = player != NONE ? player_get(player)->unit_index : NONE;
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
	/* (h3-ai: falling - its ground gone with a structure BSP part left behind, the allies kept awake below - 3 units
	under the last ground it stood on: put behind the player at once) */
	if (!actor->input.in_midair || h3a_allies.ground_tick[absolute] == 0)
	{
		h3a_allies.ground_z[absolute] = origin.z;
		h3a_allies.ground_tick[absolute] = game_time_get() + 1;
	}
	if ((distance > H3A_FOLLOW_LOST || (h3a_allies.following[absolute] && game_time_get() - h3a_allies.best_time[absolute] > 240) ||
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
			if (h3a_ally_log())
				platform_log("h3 allies: actor %lx %.1f behind the player: put beside him at %.1f %.1f %.1f", (unsigned long)actor_index,
					distance, put.x, put.y, put.z);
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

/* (h3-ai) the ledge drop - a STAND-IN for Halo 3's pathfinding jump
hints: Halo 3's actors step and jump down ledges along its navigation
data's hints, which this engine's path search (the BSP's surfaces, no
links down a ledge) does not have, so an actor on a rock or a walkway over
its target stood there for good (Sierra 117's jungle walk: the disc's
Brute captain dropped 2 units from its rock to the player's level within
4 s of seeing him and fired from 9 units, xenia x010-c; ours stood on the
rock uncovering for 2 minutes and never fired, r1). An actor that has a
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
	long drops;
	short wanted, log;
} h3l = { .wanted = -1, .log = -1 };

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
	if (!h3l.wanted || !h3_level_direct_loaded())
		return;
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
			(actor->target.target_last_visible_time != NONE && tick - actor->target.target_last_visible_time < 90))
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
			h3l.push[absolute].i = direction.i * 3.6f / TICKS_PER_SECOND;
			h3l.push[absolute].j = direction.j * 3.6f / TICKS_PER_SECOND;
			h3l.push[absolute].k = 0.0f;
			h3l.start_z[absolute] = here.z;
			h3l.pushing_until[absolute] = tick + TICKS_PER_SECOND;
			h3l.drops++;
			if (h3l.log)
				platform_log("h3 ledge: tick %ld: actor %08lx (%s) at %.2f %.2f %.2f, its target %.1f across and %.1f under, unseen %.1f s: "
					"pushed off toward it (the ground %.1f ahead, %.2f down); %ld drops", tick, (unsigned long)iterator.datum_index,
					tag_get_name(unit->definition_index), here.x, here.y, here.z, distance, -dz,
					actor->target.target_last_visible_time != NONE ? (real)(tick - actor->target.target_last_visible_time) / TICKS_PER_SECOND : -1.0f,
					ahead, drop, h3l.drops);
			break;
		}
	}
}

/* (h3-ai) the player's allies kept awake: this engine lets an encounter
whose actors no player can see go dormant (encounters.c: no update, no
orders), so the follow above never ran for allies left out of sight - a
mission's allies placed where the player is not yet (matched fight r5: all 9
stood 25..35 units away, action none, for the whole fight, while the disc's
sq_marines came to the player and fired 100 rounds, xenia x010-e) or left
behind by a revert or a teleport (r2: 6 of 9 never moved again). Halo 3's
allies follow the player's progress through their tasks wherever he is; an
encounter not of an enemy team with living actors is forced active, once a
half second. HALO_H3_ALLY_ACTIVE=0: as before */
H2_ALIGN static void h3a_allies_awake_update(void)
{
	struct scenario *scenario = global_scenario_get();
	static short wanted = -1;
	long player = local_player_get_player_index(0), unit;
	struct object_datum *player_object;
	short i;

	if (wanted < 0)
		wanted = !(getenv("HALO_H3_ALLY_ACTIVE") && !atoi(getenv("HALO_H3_ALLY_ACTIVE")));
	if (!wanted || !h3a_allies_on() || (game_time_get() % 15) != 0 || !scenario || !encounter_data || player == NONE ||
		(unit = player_get(player)->unit_index) == NONE || !(player_object = object_try_and_get(unit)))
	{
		return;
	}
	for (i = 0; i < scenario->ai_encounters.count; i++)
	{
		struct encounter_datum *encounter = encounter_get(i);

		if (encounter->current_count > 0 && !encounter->force_active &&
			!game_team_is_enemy(encounter->team_index, player_object->object.owner_team_index))
		{
			encounter->force_active = TRUE;
		}
	}
	/* (an ally the structure BSP switch took out of its encounter - this engine's encounterless actors, as the
	parts' switches leave them - is woken by its own flag: encounters.c's encounterless activation) */
	{
		struct data_iterator iterator;
		struct actor_datum *actor;

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (actor->meta.encounterless && !actor->meta.force_active && !actor->meta.swarm &&
				!game_team_is_enemy(actor->meta.team_index, player_object->object.owner_team_index))
			{
				actor->meta.force_active = TRUE;
			}
		}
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

H2_ALIGN void h3_ai_update(void)
{
	struct scenario *scenario;
	struct encounter_definition *encounter;
	long player, unit, tick;
	struct object_datum *object;
	static real last_shield = -1.0f, last_body = -1.0f;

	h3a_berserk_update();
	h3a_ledge_update();
	h3a_allies_awake_update();
	h3a_boarding_update();
	if (h3a_ally_log() && h3a_allies_on() && game_time_get() > 0 && (game_time_get() % 900) == 0)
		platform_log("h3 allies: %ld follows, %ld arrivals, %ld put beside the player, %ld boardings", h3a_allies.follows, h3a_allies.arrivals,
			h3a_allies.teleports, h3a_allies.boardings);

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
		for (i = 0; i < scenario->ai_encounters.count; i++)
		{
			encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition);
			if (!strcmp(encounter->name, h3r.squad))
				break;
		}
		if (i >= scenario->ai_encounters.count)
		{
			platform_log("h3 range: no squad %s in this structure BSP (of %ld)", h3r.squad, (long)scenario->ai_encounters.count);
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
		unit_scripting_set_maximum_vitality(unit, 10000.0f, 10000.0f);
		platform_log("h3 range: tick %ld: the player at %.2f %.2f %.2f facing %.1f deg, %.2f from the squad's middle; vitality 10000 / 10000", tick,
			place.x, place.y, place.z, atan2f(forward.j, forward.i) * 57.29578f, d);
		return;
	}
	if (h3r.encounter == NONE)
		return;
	if (!h3r.placed_tick && tick >= h3r.stood_tick + 60)
	{
		encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, h3r.encounter, struct encounter_definition);
		h3r_encounter_prepare(encounter);
		ai_scripting_place((long)h3r.encounter);
		h3r.placed_tick = tick;
		platform_log("h3 range: tick %ld: %s placed: %d of them", tick, h3r.squad, (int)ai_scripting_living_count((long)h3r.encounter));
		/* (HALO_H3_AI_RANGE_ALSO=squad,squad..: those placed too, where they start - the allies of a matched fight, whom
		the follow brings to the player) */
		if (getenv("HALO_H3_AI_RANGE_ALSO"))
		{
			char list[256], *name, *save = NULL;
			short i;

			snprintf(list, sizeof(list), "%s", getenv("HALO_H3_AI_RANGE_ALSO"));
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

/* (round 16) mpbots.c's path learning on a Halo 3 level (h3_ai.h) */
static boolean h3_ai_nav_learn_on(void)
{
	char const *setting = getenv("HALO_H3_NAV_LEARN");

	return !(setting && !atoi(setting));
}

boolean h3_ai_nav_object_tested(long definition_index)
{
	char const *setting = getenv("HALO_H3_NAV_OBJECTS");
	char const *name;

	if (!h3_ai_nav_learn_on() || (setting && atof(setting) == 0.0) || definition_index == NONE)
		return FALSE;
	name = tag_get_name(definition_index);
	return name && !strncmp(name, "h3\\instances\\", 13);
}

boolean h3_ai_nav_learn_full_stops(void)
{
	return h3_ai_nav_learn_on();
}

#else

boolean h3_ai_nav_object_tested(long definition_index)
{
	(void)definition_index;
	return FALSE;
}

boolean h3_ai_nav_learn_full_stops(void)
{
	return FALSE;
}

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
