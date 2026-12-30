/*
H3_VEHICLE_STALL.C

port: Halo 3's stalled vehicles (h3_vehicle_stall.h), on a Halo 3 level.

One rule for everything that stalls a vehicle: EMP that reaches a vehicle
takes its power away. Halo 3's damage effects carry it two ways: as their
side effect (the plasma pistol's overcharged bolt: no radius, it stalls
what it strikes) or as an EMP radius (the power drainer's field: 3 world
units, its field's: h3_equipment.c hands on each vehicle in it). Any
other damage effect with the EMP side effect stalls what it strikes too.

What Halo 3 does, measured in the game (a Warthog, Mongoose, Ghost, Chopper,
Prowler, Wraith, Scorpion, Banshee and Hornet driven at speed, the effect
set off on them):
- the vehicle has no power from the next tick, for 120 ticks: the time its
  tag gives (4 s on every vehicle a player drives; 0 on the Elephant, which
  never stalls). A hit while it is stalled begins the time again: a vehicle
  in a power drainer's field stays stalled until 4 s after the field ends;
- an empty vehicle stalls like a driven one;
- without power it is as a vehicle nobody drives, the stick and the boost
  do nothing: wheels and treads roll to a stop (the Warthog from 8.3 world
  units a second in two seconds, the Chopper from 6.4 in three), a hover
  vehicle drops onto the ground and stops there, an aircraft falls. Its
  weapons still fire, and so do its riders';
- power comes back at once when the time is up (the Warthog moves 5 ticks
  later);
- what shows it: an effect on the vehicle by its size ("emp_drain_small"
  on the Mongoose and Ghost, "_medium" on the Warthog, Chopper, Prowler,
  Banshee and Hornet, "_large" on the Wraith and Scorpion: blue arcs over
  the hull for 4.6 s, a flash of light for the first 0.3 s) and the looping
  sound "emp_damage" on it;
- the overcharged bolt stalls the vehicle it strikes, or whose rider it
  strikes (a bolt on a Warthog's driver stalled the Warthog; one on a
  Spartan standing 1.3 from a Warthog's middle did not); the drainer's field
  every vehicle whose hull is within its EMP radius (stalled 2.5 from the
  hull, not at 3.05), twice a tick from when the field begins until the
  drainer bursts; the drainer's burst itself stalls nothing.

Here the power is the engine's own driver seat power, held at 0 while the
vehicle is stalled (units.c): its antigravity, thrust, engine sounds and
lights follow it as when nobody drives. The driver's stick and boost are
not passed to the vehicle (units.c), and the speed over the ground comes
down at the vehicle's measured rate (the Halo 3 vehicle physics ask
h3_vehicle_stall_slowing).

In a network game the machine that deals damage stalls the vehicle, and a
client plays the same from the host's damage to it, so the driver's own
machine, which moves the vehicle, stalls it too.

HALO_H3_VEHICLE_STALL=0: no vehicle stalls. HALO_H3_VEHICLE_STALL_LOG=1:
each stall logged.
*/

#include "cseries.h"
#include "h3_vehicle_stall.h"
#include "h2_make_state.h"
#include "made_bind.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "h3_cache.h"
#include "h3_sound1.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/players.h"
#include "effects/effects.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "memory/data.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/unit_definitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);

/* ---------- constants */

enum
{
	H3VS_MAXIMUM_STALLED = 32,
	H3VS_SIZES = 3,                  /* (the effect's: small, medium, large) */
	/* this engine's damage side effect "emp" (Halo 3's is the same number) */
	H3VS_SIDE_EFFECT_EMP = 3,
	/* how long the effect on the hull and the sound on it last, in ticks */
	H3VS_EFFECT_TICKS = 138,
	H3VS_SOUND_TICKS = 243,
};

/* a vehicle's row: a part of its tag's name; the seconds it stalls (its
tag's; 0 never); its effect's size; and how its speed over the ground comes
down while it has no power - nothing more than its own physics take for the
first ticks, then so many world units a second each second taken from it on
top of those, set so the speeds below come out (0: its own physics alone,
an aircraft falling). The Prowler's own coasting slows it more than Halo 3's
does: whole TRUE, its speed comes down at its rate alone, its own coasting
given back */
struct h3vs_rule
{
	char const *name;
	float seconds;
	short size;
	short rolling_ticks;
	float deceleration;
	boolean whole;
};

static struct h3vs_rule const h3vs_rules[] =
{
	/* (the Warthog: 8.31 at the hit, 8.37 / 6.51 / 3.99 / 1.33 / 0.21 at 10 / 20 / 30 / 45 / 60 ticks) */
	{ "warthog", 4.0f, 1, 10, 4.6f },
	/* (the Mongoose: 7.78; 5.07 / 2.23 / 0.81 at 30 / 45 / 60) */
	{ "mongoose", 4.0f, 0, 19, 7.5f },
	/* (the Ghost: 5.0; down on the ground by tick 10 at 4.73, 1.55 at 20, stopped at 30) */
	{ "ghost", 4.0f, 0, 10, 11.0f },
	/* (the Chopper: 6.41; 5.65 / 4.93 / 3.83 / 2.70 at 20 / 30 / 45 / 60, stopped at 90) */
	{ "chopper", 4.0f, 1, 10, 2.3f },
	/* (the Prowler: 6.90; 6.13 / 5.15 / 4.09 / 2.70 / 1.32 at 10 / 20 / 30 / 45 / 60, stopped at 78: 2.8 a second throughout) */
	{ "mauler", 4.0f, 1, 0, 2.8f, TRUE },
	/* (the Scorpion: 4.66; 3.98 / 3.17 / 1.20 / 0.22 at 5 / 10 / 20 / 30) */
	{ "scorpion", 4.0f, 2, 0, 5.2f },
	/* (the Wraith: 4.0 until it is down, tick 5; stopped by tick 10) */
	{ "wraith", 4.0f, 2, 3, 40.0f },
	{ "behemoth", 0.0f, 2, 0, 0.0f },
	{ "banshee", 4.0f, 1, 0, 0.0f },
	{ "hornet", 4.0f, 1, 0, 0.0f },
};

struct h3vs_stalled
{
	long vehicle_index;              /* (NONE: free) */
	long begun_tick;                 /* (the first hit's: its speed comes down from then) */
	long hit_tick;                   /* (the last hit's: its time runs from then) */
	long ticks;                      /* (its time) */
	long effect_tick;                /* (when its effect was last begun; NONE: not yet) */
	long sound;                      /* (its looping sound; NONE) */
	long sound_tick;
};

static struct
{
	boolean gathered;
	long effects[H3VS_SIZES];                    /* (the cache's) */
	char effect_names[H3VS_SIZES][160];
	long effect_tags[H3VS_SIZES];
	boolean resolved;
	long resolved_scenario;
	struct h3vs_stalled stalled[H3VS_MAXIMUM_STALLED];
} h3vs;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3vs);

/* ---------- private code */

static boolean h3vs_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_VEHICLE_STALL");

		on = !(setting && !atoi(setting));
	}
	return on && halo3_mode_active();
}

static boolean h3vs_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_VEHICLE_STALL_LOG") != NULL;
	return log;
}

static long h3vs_tag_ending(struct h3_cache *cache, unsigned long group, char const *ending)
{
	long count = h3_cache_tag_count(cache), i;
	size_t length = strlen(ending);

	for (i = 0; i < count; i++)
	{
		struct h3_cache_tag t;
		char const *name;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != group || !(name = h3_cache_tag_name(cache, i)))
			continue;
		if (strlen(name) >= length && !strcmp(name + strlen(name) - length, ending))
			return i;
	}
	return NONE;
}

static struct h3vs_rule const *h3vs_rule_of(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	long i;

	if (!name)
		return NULL;
	for (i = 0; i < (long)NUMBEROF(h3vs_rules); i++)
	{
		if (strstr(name, h3vs_rules[i].name))
			return &h3vs_rules[i];
	}
	return NULL;
}

static struct h3vs_stalled *h3vs_find(long vehicle_index)
{
	long i;

	for (i = 0; i < H3VS_MAXIMUM_STALLED; i++)
	{
		if (h3vs.stalled[i].vehicle_index == vehicle_index)
			return &h3vs.stalled[i];
	}
	return NULL;
}

/* the level's made effects, by name (made as the level is: found once it plays) */
static void h3vs_resolve(void)
{
	long i;

	if (h3vs.resolved && h3vs.resolved_scenario == global_scenario_index)
		return;
	h3vs.resolved = TRUE;
	h3vs.resolved_scenario = global_scenario_index;
	for (i = 0; i < H3VS_SIZES; i++)
		h3vs.effect_tags[i] = h3vs.effect_names[i][0] ? tag_loaded('effe', h3vs.effect_names[i]) : NONE;
}

static void h3vs_sound_stop(struct h3vs_stalled *s)
{
	if (s->sound != NONE)
		h3_sound1_object_loop_stop(s->sound, s->vehicle_index);
	s->sound = NONE;
}

/* ---------- public code */

void h3_vehicle_stall_clear(void)
{
	long i;

	for (i = 0; i < H3VS_MAXIMUM_STALLED; i++)
	{
		if (h3vs.stalled[i].vehicle_index != NONE && h3vs.gathered)
			h3vs_sound_stop(&h3vs.stalled[i]);
	}
	memset(&h3vs, 0, sizeof(h3vs));
	for (i = 0; i < H3VS_SIZES; i++)
		h3vs.effects[i] = h3vs.effect_tags[i] = NONE;
	for (i = 0; i < H3VS_MAXIMUM_STALLED; i++)
		h3vs.stalled[i].vehicle_index = h3vs.stalled[i].sound = NONE;
}

void h3_vehicle_stall_gather(struct h3_cache *cache)
{
	static char const *const endings[H3VS_SIZES] = { "emp_drain_small", "emp_drain_medium", "emp_drain_large" };
	long i;

	h3_vehicle_stall_clear();
	h3vs.gathered = TRUE;
	if (!cache)
		return;
	for (i = 0; i < H3VS_SIZES; i++)
	{
		h3vs.effects[i] = h3vs_tag_ending(cache, 'effe', endings[i]);
		if (h3vs.effects[i] != NONE)
			snprintf(h3vs.effect_names[i], sizeof(h3vs.effect_names[i]), "h3\\%s", h3_cache_tag_name(cache, h3vs.effects[i]));
	}
	platform_log("h3 level: stalled vehicles' effects: %s, %s, %s", h3vs.effect_names[0][0] ? h3vs.effect_names[0] : "none",
		h3vs.effect_names[1][0] ? h3vs.effect_names[1] : "none", h3vs.effect_names[2][0] ? h3vs.effect_names[2] : "none");
}

long h3_vehicle_stall_effect(long k)
{
	long i;

	for (i = 0; i < H3VS_SIZES; i++)
	{
		if (h3vs.gathered && h3vs.effects[i] != NONE && k-- == 0)
			return h3vs.effects[i];
	}
	return NONE;
}

/* (the bind, made_bind.h: a level loaded with no make) the effects the make gathered, by the cache's number and by
name; the stalled vehicles (runtime) and the effects' loaded tags not kept, begun again as the make's clear leaves
them, so the effects are found by name once the level plays */
typedef __typeof__(h3vs) vehicle_stall_bind_type;
static struct made_bind_field const vehicle_stall_bind_fields[] = {
	MADE_BIND_RUN(vehicle_stall_bind_type, gathered, effect_names),
	MADE_BIND_SKIPPED(vehicle_stall_bind_type, effect_tags, stalled),
};
static struct made_bind_layout const vehicle_stall_bind = MADE_BIND_LAYOUT(vehicle_stall_bind_type, vehicle_stall_bind_fields);

void h3_vehicle_stall_bind(struct made_bind *bind)
{
	if (!made_bind_writing(bind))
		h3_vehicle_stall_clear();
	made_bind_table(bind, "h3vs", &h3vs, &vehicle_stall_bind, 1);
	/* (the other tables the kill triggers' gather and the effects' make fill, bound here, after this unit's: h3_level.c's
	level_bind calls this unit last of the units) */
	h3_kill_volumes_bind(bind);
	h3_auto_turrets_bind(bind);
	h3_particle_accelerations_bind(bind);
	h3_impact_effects_bind(bind);
}

boolean h3_vehicle_stall_begin(long vehicle_index)
{
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
	struct h3vs_rule const *rule;
	struct h3vs_stalled *s;
	long tick, i;

	if (!h3vs_on() || !vehicle || vehicle->object.type != _object_type_vehicle || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
		return FALSE;
	rule = h3vs_rule_of(vehicle->definition_index);
	if (!rule || !(rule->seconds > 0.0f))
		return FALSE;
	if (!h3vs.gathered)
		h3_vehicle_stall_clear(), h3vs.gathered = TRUE;
	tick = (long)game_time_get();
	s = h3vs_find(vehicle_index);
	if (!s)
	{
		for (i = 0; i < H3VS_MAXIMUM_STALLED && !s; i++)
		{
			if (h3vs.stalled[i].vehicle_index == NONE)
				s = &h3vs.stalled[i];
		}
		if (!s)
			return FALSE;
		s->vehicle_index = vehicle_index;
		s->begun_tick = tick;
		s->effect_tick = NONE;
		s->sound = NONE;
		s->sound_tick = NONE;
		if (h3vs_log())
			platform_log("h3 vehicle stall %ld: %s %08lx stalled for %.1f s", tick, tag_get_name(vehicle->definition_index),
				(unsigned long)vehicle_index, rule->seconds);
	}
	/* (its time over and only its sound still playing: it stalls anew) */
	else if (tick > s->hit_tick + s->ticks)
		s->begun_tick = tick;
	s->hit_tick = tick;
	s->ticks = (long)(rule->seconds * TICKS_PER_SECOND + 0.5f);
	/* what shows it: begun with the stall, and again once the last has played out */
	h3vs_resolve();
	if (s->effect_tick == NONE || tick >= s->effect_tick + H3VS_EFFECT_TICKS)
	{
		long effect = h3vs.effect_tags[rule->size];

		if (effect != NONE)
		{
			char const *names[1] = { "" };
			real_point3d point = vehicle->object.position;
			real_vector3d forward = { 0.0f, 0.0f, 1.0f };

			effect_new_attached_from_markers(effect, vehicle_index, vehicle_index, 0, 1, names, &point, &forward, 1.0f, 1.0f, NULL, NULL);
		}
		s->effect_tick = tick;
	}
	if (s->sound == NONE)
		s->sound = h3_sound1_object_loop_start("emp_damage\\emp_damage", vehicle_index);
	s->sound_tick = tick;
	return TRUE;
}

void h3_vehicle_stall_damage(long object_index, struct damage_data const *damage)
{
	struct object_datum *object;
	struct damage_effect_definition const *definition;

	if (!h3vs_on() || !damage || damage->definition_index == NONE || object_index == NONE)
		return;
	definition = (struct damage_effect_definition const *)tag_get('jpt!', damage->definition_index);
	if (!definition || definition->damage.side_effect != H3VS_SIDE_EFFECT_EMP)
		return;
	object = object_try_and_get(object_index);
	if (object && (object->object.type == _object_type_vehicle || object->object.type == _object_type_biped))
	{
		/* (a vehicle's part - a turret on its hull - is its vehicle; and so is its rider: an overcharged bolt that
		struck a Warthog's driver stalled the Warthog) */
		long root = object_get_ultimate_parent(object_index);
		struct object_datum *parent = root != NONE ? object_try_and_get(root) : NULL;

		if (parent && parent->object.type == _object_type_vehicle)
			h3_vehicle_stall_begin(root);
	}
}

boolean h3_vehicle_stalled(long vehicle_index)
{
	struct h3vs_stalled const *s;

	if (!h3vs.gathered || vehicle_index == NONE)
		return FALSE;
	s = h3vs_find(vehicle_index);
	return s && (long)game_time_get() <= s->hit_tick + s->ticks && h3vs_on();
}

boolean h3_vehicle_stall_slowing(long vehicle_index, real *deceleration)
{
	struct h3vs_stalled const *s;
	struct object_datum *vehicle;
	struct h3vs_rule const *rule;

	if (deceleration)
		*deceleration = 0.0f;
	if (!h3_vehicle_stalled(vehicle_index))
		return FALSE;
	s = h3vs_find(vehicle_index);
	vehicle = object_try_and_get(vehicle_index);
	rule = vehicle ? h3vs_rule_of(vehicle->definition_index) : NULL;
	if (deceleration && rule && (long)game_time_get() - s->begun_tick > rule->rolling_ticks)
		*deceleration = rule->deceleration;
	return TRUE;
}

boolean h3_vehicle_stall_slowing_whole(long vehicle_index)
{
	struct object_datum *vehicle = h3_vehicle_stalled(vehicle_index) ? object_try_and_get(vehicle_index) : NULL;
	struct h3vs_rule const *rule = vehicle ? h3vs_rule_of(vehicle->definition_index) : NULL;

	return rule && rule->whole;
}

void h3_vehicle_stall_update(void)
{
	long tick, i;

	if (!h3vs.gathered)
		return;
	tick = (long)game_time_get();
	for (i = 0; i < H3VS_MAXIMUM_STALLED; i++)
	{
		struct h3vs_stalled *s = &h3vs.stalled[i];
		struct object_datum *vehicle;

		if (s->vehicle_index == NONE)
			continue;
		vehicle = object_try_and_get(s->vehicle_index);
		/* (gone, destroyed, or a game begun again: over) */
		if (!vehicle || vehicle->object.type != _object_type_vehicle || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
			tick < s->begun_tick)
		{
			h3vs_sound_stop(s);
			s->vehicle_index = NONE;
			continue;
		}
		if (tick < s->sound_tick + H3VS_SOUND_TICKS)
			continue;
		if (h3vs_log())
			platform_log("h3 vehicle stall %ld: %s %08lx over", tick, tag_get_name(vehicle->definition_index), (unsigned long)s->vehicle_index);
		h3vs_sound_stop(s);
		s->vehicle_index = NONE;
	}
}

boolean h3_vehicle_stall_test_command(char const *command)
{
	char name[96];
	float up = 0.3f, aside = 0.0f;
	long player_index, vehicle_index = NONE, i;
	struct player_datum *player;
	struct unit_datum *unit;

	if (!command || strncmp(command, "@equip stall", 12))
		return FALSE;
	player_index = local_player_get_player_index(0);
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	if (unit && unit->object.parent_object_index != NONE)
		vehicle_index = object_get_ultimate_parent(player->unit_index);
	/* (a name's '+' is a space: "h3_plasma_pistol+bullet+2") */
	if (sscanf(command, "@equip stall %*s %95s", name) == 1)
	{
		static char spaced[160];
		char *c;

		snprintf(spaced, sizeof(spaced), "%s", command);
		for (c = spaced; *c; c++)
		{
			if (*c == '+')
				*c = ' ';
		}
		command = spaced;
	}
	/* "@equip stall hit NAME": the damage effect so named dealt to the vehicle the first local player rides, as a round
	that strikes it does */
	if (strncmp(command, "@equip stall hitall", 19) && sscanf(command, "@equip stall hit %95[^\n]", name) == 1)
	{
		struct tag_iterator tags;
		long tag_index, found = NONE;
		struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;

		tag_iterator_new(&tags, 'jpt!');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			if (strstr(tag_get_name(tag_index), name))
				found = tag_index;
		}
		if (found == NONE || !vehicle)
			platform_log("test command: stall hit: %s", found == NONE ? "no damage effect of that name" : "the player rides no vehicle");
		else
		{
			struct damage_data data;

			damage_data_new(&data, found);
			data.origin = data.epicenter = vehicle->object.position;
			data.location = vehicle->object.location;
			data.direction.i = data.direction.j = 0.0f;
			data.direction.k = -1.0f;
			object_cause_damage(&data, vehicle_index, NONE, NONE, NONE, NULL);
			platform_log("test command: stall hit %ld: %s (side effect %d) on %s %08lx: %s", (long)game_time_get(), tag_get_name(found),
				(int)((struct damage_effect_definition const *)tag_get('jpt!', found))->damage.side_effect,
				tag_get_name(vehicle->definition_index), (unsigned long)vehicle_index, h3_vehicle_stalled(vehicle_index) ? "stalled" : "not stalled");
		}
	}
	/* "@equip stall blast NAME[:UP[:ASIDE]]": the damage effect so named set off UP over the middle of the vehicle the
	first local player rides (ASIDE to its left); on foot, over his own feet */
	else if (sscanf(command, "@equip stall blast %95[^:\n]:%f:%f", name, &up, &aside) >= 1)
	{
		struct tag_iterator tags;
		long tag_index, found = NONE;
		struct object_datum *at_object = vehicle_index != NONE ? object_try_and_get(vehicle_index) : unit ? (struct object_datum *)unit : NULL;

		tag_iterator_new(&tags, 'jpt!');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			if (strstr(tag_get_name(tag_index), name))
				found = tag_index;
		}
		if (found == NONE || !at_object)
			platform_log("test command: stall blast: %s", found == NONE ? "no damage effect of that name" : "no player");
		else
		{
			struct damage_data data;
			real_point3d at = at_object->object.position;
			real_vector3d left;

			cross_product3d(&at_object->object.up, &at_object->object.forward, &left);
			at.x += left.i * aside;
			at.y += left.j * aside;
			at.z += left.k * aside + up;
			damage_data_new(&data, found);
			data.origin = data.epicenter = at;
			data.location = at_object->object.location;
			data.direction.i = data.direction.j = 0.0f;
			data.direction.k = -1.0f;
			area_of_effect_cause_damage(&data, NONE);
			platform_log("test command: stall blast %ld: %s (side effect %d, radius %.2f..%.2f) at %.2f %.2f %.2f: vehicle %08lx %s",
				(long)game_time_get(), tag_get_name(found), (int)((struct damage_effect_definition const *)tag_get('jpt!', found))->damage.side_effect,
				((struct damage_effect_definition const *)tag_get('jpt!', found))->falloff_radius,
				((struct damage_effect_definition const *)tag_get('jpt!', found))->cutoff_radius, at.x, at.y, at.z, (unsigned long)vehicle_index,
				h3_vehicle_stalled(vehicle_index) ? "stalled" : "not stalled");
		}
	}
	/* "@equip stall seat": on the machine that hosts, every player on foot put in the driver's seat of the nearest
	vehicle that has none (a network test's: the players then drive) */
	else if (!strcmp(command, "@equip stall seat"))
	{
		struct data_iterator iterator;
		struct player_datum *p;

		data_iterator_new(&iterator, player_data);
		while ((p = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *rider = p->unit_index != NONE ? unit_try_and_get(p->unit_index) : NULL;
			struct object_iterator vehicles;
			struct object_datum *object;
			long best = NONE;
			short best_seat = NONE;
			real best_distance = 0.0f;

			if (!rider || rider->object.parent_object_index != NONE)
				continue;
			object_iterator_new(&vehicles, _object_mask_vehicle, 0);
			while ((object = object_iterator_next(&vehicles)) != NULL)
			{
				struct unit_datum *vehicle = (struct unit_datum *)object;
				struct unit_definition *definition = unit_definition_get(vehicle->definition_index);
				real distance = distance3d(&rider->object.position, &vehicle->object.position);
				short k, seat = NONE;

				if (vehicle->object.parent_object_index != NONE || vehicle->unit.driver_object_index != NONE ||
					!h3vs_rule_of(vehicle->definition_index) || !(h3vs_rule_of(vehicle->definition_index)->seconds > 0.0f))
				{
					continue;
				}
				for (k = 0; k < definition->unit.seats.count && seat == NONE; k++)
				{
					if (TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->flags, _unit_seat_driver_bit))
						seat = k;
				}
				if (seat != NONE && (best == NONE || distance < best_distance))
					best = vehicles.index, best_seat = seat, best_distance = distance;
			}
			if (best != NONE)
				platform_log("test command: stall seat %ld: player %ld in %s %08lx seat %d (%.1f away): %s", (long)game_time_get(),
					(long)(iterator.datum_index & 0xFFFF), tag_get_name(object_get(best)->definition_index), (unsigned long)best, (int)best_seat,
					best_distance, unit_enter_seat(p->unit_index, best, best_seat) ? "in" : "not in");
		}
	}
	/* "@equip stall hitall NAME": the damage effect so named dealt to every vehicle a player rides */
	else if (sscanf(command, "@equip stall hitall %95[^\n]", name) == 1)
	{
		struct tag_iterator tags;
		long tag_index, found = NONE;
		struct data_iterator iterator;
		struct player_datum *p;

		tag_iterator_new(&tags, 'jpt!');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			if (strstr(tag_get_name(tag_index), name))
				found = tag_index;
		}
		data_iterator_new(&iterator, player_data);
		while (found != NONE && (p = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *rider = p->unit_index != NONE ? unit_try_and_get(p->unit_index) : NULL;
			long ridden = rider && rider->object.parent_object_index != NONE ? object_get_ultimate_parent(p->unit_index) : NONE;
			struct object_datum *vehicle = ridden != NONE ? object_try_and_get(ridden) : NULL;

			if (vehicle && vehicle->object.type == _object_type_vehicle)
			{
				struct damage_data data;

				damage_data_new(&data, found);
				data.origin = data.epicenter = vehicle->object.position;
				data.location = vehicle->object.location;
				data.direction.i = data.direction.j = 0.0f;
				data.direction.k = -1.0f;
				object_cause_damage(&data, ridden, NONE, NONE, NONE, NULL);
				platform_log("test command: stall hitall %ld: %s on player %ld's %s %08lx: %s", (long)game_time_get(), tag_get_name(found),
					(long)(iterator.datum_index & 0xFFFF), tag_get_name(vehicle->definition_index), (unsigned long)ridden,
					h3_vehicle_stalled(ridden) ? "stalled" : "not stalled");
			}
		}
		if (found == NONE)
			platform_log("test command: stall hitall: no damage effect of that name");
	}
	/* "@equip stall state": every stalled vehicle, its time left and its speed; every player's vehicle */
	else
	{
		long tick = (long)game_time_get();
		struct data_iterator iterator;
		struct player_datum *p;

		data_iterator_new(&iterator, player_data);
		while ((p = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *rider = p->unit_index != NONE ? unit_try_and_get(p->unit_index) : NULL;
			long ridden = rider && rider->object.parent_object_index != NONE ? object_get_ultimate_parent(p->unit_index) : NONE;
			struct unit_datum *vehicle = ridden != NONE ? (struct unit_datum *)object_try_and_get(ridden) : NULL;

			if (vehicle)
				platform_log("stall state %ld: player %ld rides %s %08lx: %s, power %.2f, speed %.2f, stick %.2f, at %.2f %.2f %.2f", tick,
					(long)(iterator.datum_index & 0xFFFF), tag_get_name(vehicle->definition_index), (unsigned long)ridden,
					h3_vehicle_stalled(ridden) ? "stalled" : "not stalled", vehicle->unit.seat_power[0],
					magnitude3d(&vehicle->object.translational_velocity) * TICKS_PER_SECOND, rider->unit.throttle.i, vehicle->object.position.x,
					vehicle->object.position.y, vehicle->object.position.z);
		}

		for (i = 0; i < H3VS_MAXIMUM_STALLED; i++)
		{
			struct h3vs_stalled const *s = &h3vs.stalled[i];
			struct unit_datum *vehicle = s->vehicle_index != NONE ? (struct unit_datum *)object_try_and_get(s->vehicle_index) : NULL;

			if (vehicle)
				platform_log("stall state %ld: %s %08lx: %ld ticks left, power %.2f, speed %.2f, at %.2f %.2f %.2f", tick,
					tag_get_name(vehicle->definition_index), (unsigned long)s->vehicle_index, MAX(s->hit_tick + s->ticks - tick, 0L),
					vehicle->unit.seat_power[0], magnitude3d(&vehicle->object.translational_velocity) * TICKS_PER_SECOND,
					vehicle->object.position.x, vehicle->object.position.y, vehicle->object.position.z);
		}
		platform_log("stall state %ld: the player's vehicle %08lx %s", tick, (unsigned long)vehicle_index,
			h3_vehicle_stalled(vehicle_index) ? "stalled" : "not stalled");
	}
	return TRUE;
}

#else

void h3_vehicle_stall_bind(struct made_bind *bind)
{
	h3_kill_volumes_bind(bind);
	h3_auto_turrets_bind(bind);
	h3_particle_accelerations_bind(bind);
	h3_impact_effects_bind(bind);
}

void h3_vehicle_stall_clear(void)
{
}

void h3_vehicle_stall_gather(struct h3_cache *cache)
{
	(void)cache;
}

long h3_vehicle_stall_effect(long k)
{
	(void)k;
	return NONE;
}

void h3_vehicle_stall_damage(long object_index, struct damage_data const *damage)
{
	(void)object_index;
	(void)damage;
}

boolean h3_vehicle_stall_begin(long vehicle_index)
{
	(void)vehicle_index;
	return FALSE;
}

boolean h3_vehicle_stalled(long vehicle_index)
{
	(void)vehicle_index;
	return FALSE;
}

boolean h3_vehicle_stall_slowing(long vehicle_index, real *deceleration)
{
	(void)vehicle_index;
	if (deceleration)
		*deceleration = 0.0f;
	return FALSE;
}

boolean h3_vehicle_stall_slowing_whole(long vehicle_index)
{
	(void)vehicle_index;
	return FALSE;
}

void h3_vehicle_stall_update(void)
{
}

boolean h3_vehicle_stall_test_command(char const *command)
{
	(void)command;
	return FALSE;
}

#endif
