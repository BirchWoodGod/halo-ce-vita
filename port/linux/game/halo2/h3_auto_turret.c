/*
H3_AUTO_TURRET.C

port: the turrets a Halo 3 multiplayer level's script arms, once each at the
level's start: (vehicle_auto_turret TURRET VOLUME A B C). They need no
gunner. Snowbound's nine defenders shoot plasma bolts at whoever leaves the
play area, Sandtrap's six plant jumping mines under them from the far side of
the desert, Sandbox's six Guardians fire a warning beam and then a killing
one at whoever leaves the play space, and The Pit's six security cameras
follow whoever passes.

The rules, each update (30 a second):
- a target is a living player whose body's centre is in the turret's volume:
  of either team (the turret has none), no camouflage, no line of sight, riding or not. Of several the
  farthest from the turret (a later player only if that squared distance is
  over 1.1 times the best so far). Chosen again every update, but not for a
  second after the target changed; one who left is let go then, one who died
  inside is aimed at 2 seconds more at most.
- it turns to where the target will be when its shot arrives, at its own
  speed, and fires only within 5 degrees of that. With no target it keeps the
  last direction.
- its first trigger from A units away, its second from B (0: never), or once
  the target has been past A for more than C seconds without a break (0:
  never). One trigger at a time, the second before the first.

Snowbound's and The Pit's turrets are vehicles of the level (h2_vehicles.c's
cov_defender and security_camera): their aim and trigger are set here, the
engine turns and fires them. Sandtrap's is never seen (75 units above the
sand, faded out 7 units off) and is this file's alone: a ray along its
direction finds the sand, and a mine springs up there. A mine is the level's
frag grenade, as Halo 3's looks, with a blast of its own.

Every machine runs this on its own copies of the players, which it has where
the host has them; the harm is the host's alone, as all damage is
(network_damage.c). A mine's scatter is drawn from the turret's count of
shots, so that the machines plant it in about the same place.

HALO_H3_AUTO_TURRETS=0: none; HALO_H3_AUTO_TURRET_LOG=1: what they do.
*/

#include "cseries.h"
#include "h3_auto_turret.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "h3_campaign.h"
#include "h3_cache.h"
#include "h3_grenades.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "cache/cache_files.h"
#include "effects/effects.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "h2_make_state.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

/* ---------- constants */

enum
{
	H3AT_MAXIMUM = 16,
	H3AT_MAXIMUM_MINES = 24,
	H3AT_SCNR_VEHICLES = 0xE4,
	H3AT_SCNR_VEHICLE_PALETTE = 0xF0,
	H3AT_VEHICLE_SIZE = 0xA8,
	H3AT_HOLD_TICKS = 31,            /* (no new choice after a change) */
	H3AT_BODY_TICKS = 61,            /* (a body in the volume still aimed at) */
	H3AT_MINE_TICKS = 22,            /* (0.75 s) */
	H3AT_FIRST_SHOT_TICKS = 91       /* (the first trigger's heat gone) */
};

/* (a frag falls by 0.9 of the level's gravity; a jump mine by 1.2) */
#define H3AT_MINE_EXTRA_GRAVITY 0.3f
/* (a shot in three makes no mine in Halo 3: measured, why is not known) */
#define H3AT_MINE_CHANCE 0.65f
#define H3AT_FIRE_COSINE 0.9961947f  /* 5 degrees */

enum
{
	_h3at_gun = 0,                   /* a vehicle of the level with a gun */
	_h3at_camera,                    /* ... with none */
	_h3at_minelayer                  /* this file's alone */
};

enum
{
	_h3at_effect_spawner = 0,        /* (a mine's burst out of the sand) */
	_h3at_effect_beam,
	_h3at_effect_detonation,
	NUMBER_OF_H3AT_EFFECTS
};

/* ---------- structures */

struct h3_auto_turret
{
	short kind;
	struct h3_trigger_box box;
	float distance, second_distance, second_seconds;
	real_point3d place;
	float bolt_speed;                /* (units a second; 0: at once) */
	/* (as played) */
	long unit_index;                 /* (NONE: a minelayer, or not found) */
	long target_player, target_unit; /* (NONE: nobody) */
	long changed_tick, body_tick, past_tick;
	real_vector3d wanted, direction; /* (direction: a minelayer's) */
	float turning;                   /* (radians a tick) */
	long next_shot, next_first_shot;
	long shots;                      /* (a minelayer's, for its scatter) */
	boolean fired;
};

struct h3at_mine
{
	long object_index;               /* (NONE: free) */
	long born_tick;
};

/* ---------- globals */

static struct
{
	long count;
	struct h3_auto_turret turrets[H3AT_MAXIMUM];
	long effects[NUMBER_OF_H3AT_EFFECTS];               /* (the cache's) */
	char effect_names[NUMBER_OF_H3AT_EFFECTS][160];
	long effect_tags[NUMBER_OF_H3AT_EFFECTS];
	struct h3g_damage blast;
	long mine_tag, blast_tag;        /* (the level's frag grenade, and its blast) */
	struct h3at_mine mines[H3AT_MAXIMUM_MINES];
	long last_tick;
	boolean started;
} h3at;
/* (gathered by the level's make, h3_campaign.c: a kept level brings it back, h2_make_state.h) */
H2_MAKE_STATE(h3at);

/* ---------- private code: the level's make */

static boolean h3at_log(void)
{
	static int setting = -1;

	if (setting < 0)
		setting = getenv("HALO_H3_AUTO_TURRET_LOG") && atoi(getenv("HALO_H3_AUTO_TURRET_LOG"));
	return setting != 0;
}

/* the cache's tag of a group whose name ends so (NONE: none) */
static long h3at_tag_ending(struct h3_cache *cache, unsigned long group, char const *ending)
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

static void h3at_effect_gather(struct h3_cache *cache, long which, long tag)
{
	h3at.effects[which] = tag;
	if (tag != NONE)
		snprintf(h3at.effect_names[which], sizeof(h3at.effect_names[which]), "h3\\%s", h3_cache_tag_name(cache, tag));
}

/* Sandtrap's mines: what they and their planting look like, and their blast */
static void h3at_mines_gather(struct h3_cache *cache)
{
	long mine = h3at_tag_ending(cache, 'proj', "\\jumpmine");
	struct h3_cache_tag t;

	h3at_effect_gather(cache, _h3at_effect_spawner, h3at_tag_ending(cache, 'effe', "jumpmine_spawner"));
	h3at_effect_gather(cache, _h3at_effect_beam, h3at_tag_ending(cache, 'effe', "killer_beam\\firing"));
	if (mine != NONE && h3_cache_tag_get(cache, mine, &t))
	{
		/* (its detonation in the air, else on the ground; its blast) */
		long detonation = h3_cache_reference(cache, t.address + 0x138);

		if (detonation == NONE)
			detonation = h3_cache_reference(cache, t.address + 0x148);
		h3at_effect_gather(cache, _h3at_effect_detonation, detonation);
		h3_grenades_damage_read(cache, h3_cache_reference(cache, t.address + 0x158), &h3at.blast);
	}
	platform_log("h3 level: auto turrets' mines: blast %.0f..%.0f over %.2f..%.2f, effects %ld %ld %ld", h3at.blast.upper, h3at.blast.lower,
		h3at.blast.radius[0], h3at.blast.radius[1], h3at.effects[0], h3at.effects[1], h3at.effects[2]);
}

/* ---------- public code: the level's make */

void h3_auto_turrets_clear(void)
{
	long i;

	memset(&h3at, 0, sizeof(h3at));
	for (i = 0; i < NUMBER_OF_H3AT_EFFECTS; i++)
		h3at.effects[i] = h3at.effect_tags[i] = NONE;
	for (i = 0; i < H3AT_MAXIMUM_MINES; i++)
		h3at.mines[i].object_index = NONE;
	h3at.mine_tag = h3at.blast_tag = NONE;
}

void h3_auto_turrets_gather(struct h3_cache *cache, unsigned long scenario)
{
	unsigned long calls[H3AT_MAXIMUM][H3_SCRIPT_CALL_ARGUMENTS], vehicles = 0, palette = 0;
	long call_count, vehicle_count = 0, palette_count = 0, i, k;

	if (getenv("HALO_H3_AUTO_TURRETS") && !atoi(getenv("HALO_H3_AUTO_TURRETS")))
		return;
	call_count = h3_script_calls_find(cache, scenario, "vehicle_auto_turret", 5, calls, H3AT_MAXIMUM);
	if (call_count < 1 ||
		!h3_cache_block(cache, scenario + H3AT_SCNR_VEHICLES, H3AT_VEHICLE_SIZE, &vehicle_count, &vehicles) ||
		!h3_cache_block(cache, scenario + H3AT_SCNR_VEHICLE_PALETTE, 0x10, &palette_count, &palette))
	{
		return;
	}
	for (i = 0; i < call_count; i++)
	{
		struct h3_auto_turret *t = &h3at.turrets[h3at.count];
		float numbers[3], yaw;
		char const *path;
		unsigned long at = 0;
		short kind;

		memset(t, 0, sizeof(*t));
		/* (the call names the turret by its scenario name's index) */
		for (k = 0; k < vehicle_count; k++)
		{
			at = vehicles + H3AT_VEHICLE_SIZE * (unsigned long)k;
			if (h3_cache_read16(cache, at + 2) == (short)(calls[i][0] & 0xFFFF))
				break;
		}
		if (k == vehicle_count || !h3_trigger_box_read(cache, scenario, (short)(calls[i][1] & 0xFFFF), &t->box))
			continue;
		kind = h3_cache_read16(cache, at);
		path = kind >= 0 && kind < palette_count ? h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * (unsigned long)kind)) : NULL;
		if (!path)
			continue;
		t->kind = strstr(path, "shrine_defender") ? _h3at_minelayer : strstr(path, "security_camera") ? _h3at_camera : _h3at_gun;
		for (k = 0; k < 3; k++)
		{
			unsigned int bits = (unsigned int)calls[i][2 + k];

			memcpy(&numbers[k], &bits, sizeof(numbers[k]));
		}
		t->distance = numbers[0];
		t->second_distance = numbers[1];
		t->second_seconds = numbers[2];
		t->place.x = h3_cache_readf(cache, at + 8);
		t->place.y = h3_cache_readf(cache, at + 0xC);
		t->place.z = h3_cache_readf(cache, at + 0x10);
		yaw = h3_cache_readf(cache, at + 0x14);
		t->direction.i = cosf(yaw), t->direction.j = sinf(yaw), t->direction.k = 0.0f;
		if (t->kind == _h3at_gun)
		{
			/* (Sandbox's Guardians: the killing beam's, the second trigger's) */
			long bolt = h3at_tag_ending(cache, 'proj', strstr(path, "sandbox_defender") ? "sandbox_defender_killer" : "cov_defender_bolt");
			struct h3_cache_tag b;

			if (bolt != NONE && h3_cache_tag_get(cache, bolt, &b))
				t->bolt_speed = h3_cache_readf(cache, b.address + 0x23C);
		}
		else if (t->kind == _h3at_minelayer && !h3at.blast.valid)
			h3at_mines_gather(cache);
		platform_log("h3 level: auto turret %s at %.1f %.1f %.1f watches %s (its middle %.1f %.1f %.1f): fires from %.1f, second trigger from %.1f or after %.1f s, bolt %.1f wu/s",
			path, t->place.x, t->place.y, t->place.z, t->box.name,
			t->box.corner[0] + 0.5f * (t->box.extents[0] * t->box.axis[0][0] + t->box.extents[1] * t->box.axis[1][0] + t->box.extents[2] * t->box.axis[2][0]),
			t->box.corner[1] + 0.5f * (t->box.extents[0] * t->box.axis[0][1] + t->box.extents[1] * t->box.axis[1][1] + t->box.extents[2] * t->box.axis[2][1]),
			t->box.corner[2] + 0.5f * (t->box.extents[0] * t->box.axis[0][2] + t->box.extents[1] * t->box.axis[1][2] + t->box.extents[2] * t->box.axis[2][2]),
			t->distance, t->second_distance, t->second_seconds, t->bolt_speed);
		h3at.count++;
	}
}

long h3_auto_turrets_effect(long k)
{
	long i;

	for (i = 0; i < NUMBER_OF_H3AT_EFFECTS; i++)
	{
		if (h3at.effects[i] != NONE && k-- == 0)
			return h3at.effects[i];
	}
	return NONE;
}

/* ---------- private code: the game */

static boolean h3at_holds(struct h3_trigger_box const *box, real_point3d const *point)
{
	float d[3];
	int k;

	d[0] = point->x - box->corner[0];
	d[1] = point->y - box->corner[1];
	d[2] = point->z - box->corner[2];
	for (k = 0; k < 3; k++)
	{
		float along = d[0] * box->axis[k][0] + d[1] * box->axis[k][1] + d[2] * box->axis[k][2];

		if (along <= 0.0f || along >= box->extents[k])
			return FALSE;
	}
	return TRUE;
}

static float h3at_distance(real_point3d const *a, real_point3d const *b)
{
	float x = b->x - a->x, y = b->y - a->y, z = b->z - a->z;

	return sqrtf(x * x + y * y + z * z);
}

/* the level as it starts: the turrets' objects and the made tags found */
static void h3at_start(void)
{
	long i;

	for (i = 0; i < h3at.count; i++)
	{
		struct h3_auto_turret *t = &h3at.turrets[i];

		t->unit_index = t->target_player = t->target_unit = NONE;
		t->body_tick = t->past_tick = NONE;
		t->changed_tick = -H3AT_HOLD_TICKS;
		t->next_shot = t->next_first_shot = 0;
		t->shots = 0;
		t->turning = 0.0f;
		t->wanted = t->direction;
		t->fired = FALSE;
	}
	for (i = 0; i < NUMBER_OF_H3AT_EFFECTS; i++)
		h3at.effect_tags[i] = h3at.effect_names[i][0] ? tag_loaded('effe', h3at.effect_names[i]) : NONE;
	h3at.mine_tag = h3at.blast.valid ? tag_loaded('proj', "weapons\\frag grenade\\frag grenade") : NONE;
	h3at.blast_tag = h3at.blast.valid ? tag_loaded('jpt!', "weapons\\frag grenade\\explosion") : NONE;
	if (h3at.blast.valid && (h3at.mine_tag == NONE || h3at.blast_tag == NONE))
		platform_log("h3 auto turrets: no frag grenade on the level: no mines");
	for (i = 0; i < H3AT_MAXIMUM_MINES; i++)
		h3at.mines[i].object_index = NONE;
	h3at.started = TRUE;
}

/* a turret's vehicle, where the level places it (NONE: not there yet); it
never sleeps */
static long h3at_unit(struct h3_auto_turret *t)
{
	struct object_iterator iterator;
	struct object_datum *object = t->unit_index != NONE ? object_try_and_get(t->unit_index) : NULL;

	if (t->kind == _h3at_minelayer)
		return NONE;
	if (object && object->object.type == _object_type_vehicle && h3at_distance(&object->object.position, &t->place) < 0.5f)
		return t->unit_index;
	t->unit_index = NONE;
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		char const *name = tag_get_name(object->definition_index);

		if (h3at_distance(&object->object.position, &t->place) >= 0.5f || !name ||
			!strstr(name, t->kind == _h3at_camera ? "security_camera" : strstr(name, "sandbox_defender") ? "sandbox_defender" : "cov_defender"))
		{
			continue;
		}
		t->unit_index = iterator.index;
		t->wanted = object->object.forward;
		object_set_automatic_deactivation(iterator.index, FALSE);
		if (h3at_log())
			platform_log("h3 auto turret %s: %s %08lx at %.2f %.2f %.2f", t->box.name, name, (unsigned long)iterator.index,
				object->object.position.x, object->object.position.y, object->object.position.z);
		break;
	}
	return t->unit_index;
}

static void h3at_target_set(struct h3_auto_turret *t, long player_index, long unit_index, long now)
{
	if (h3at_log() && unit_index != t->target_unit)
		platform_log("h3 auto turret %s: tick %ld: target %s %ld", t->box.name, now, unit_index == NONE ? "nobody" : "player",
			player_index == NONE ? NONE : (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index));
	t->target_player = player_index;
	t->target_unit = unit_index;
	t->changed_tick = now;
	t->body_tick = NONE;
	t->past_tick = NONE;
}

/* whom the turret aims at this update */
static void h3at_target_update(struct h3_auto_turret *t, real_point3d const *from, long now)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct object_datum *held;
	long best_player = NONE, best_unit = NONE;
	float best = 0.0f;

	if (now - t->changed_tick < H3AT_HOLD_TICKS)
	{
		/* (he left the game, or his body went) */
		if (t->target_unit != NONE && !object_try_and_get(t->target_unit))
			h3at_target_set(t, NONE, NONE, now);
		return;
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		float distance;

		if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || !h3at_holds(&t->box, &unit->object.bounding_sphere_center))
			continue;
		distance = h3at_distance(from, &unit->object.bounding_sphere_center);
		if (best_unit == NONE || distance * distance > 1.1f * best)
		{
			best = distance * distance;
			best_player = iterator.datum_index;
			best_unit = player->unit_index;
		}
	}
	if (best_unit != NONE)
	{
		if (best_unit != t->target_unit)
			h3at_target_set(t, best_player, best_unit, now);
		return;
	}
	if (t->target_unit == NONE)
		return;
	/* (nobody: a body in the volume is still aimed at for a while) */
	held = object_try_and_get(t->target_unit);
	if (held && h3at_holds(&t->box, &held->object.bounding_sphere_center))
	{
		if (t->body_tick == NONE)
			t->body_tick = now;
		if (now - t->body_tick < H3AT_BODY_TICKS)
			return;
	}
	h3at_target_set(t, NONE, NONE, now);
}

/* the direction a turret has to point in: where the target will be */
static void h3at_wanted(struct h3_auto_turret *t, real_point3d const *from)
{
	struct object_datum *target = object_try_and_get(t->target_unit), *mover = target;
	real_point3d at;
	real_vector3d d;
	float length;

	if (!target)
		return;
	at = target->object.bounding_sphere_center;
	/* (a rider's velocity is his vehicle's) */
	while (mover->object.parent_object_index != NONE && object_try_and_get(mover->object.parent_object_index))
		mover = object_get(mover->object.parent_object_index);
	if (t->bolt_speed > 0.0f)
	{
		float ticks = h3at_distance(from, &at) / t->bolt_speed * (float)TICKS_PER_SECOND;

		at.x += mover->object.translational_velocity.i * ticks;
		at.y += mover->object.translational_velocity.j * ticks;
		at.z += mover->object.translational_velocity.k * ticks;
	}
	d.i = at.x - from->x, d.j = at.y - from->y, d.k = at.z - from->z;
	length = sqrtf(d.i * d.i + d.j * d.j + d.k * d.k);
	if (length > 0.01f)
		t->wanted.i = d.i / length, t->wanted.j = d.j / length, t->wanted.k = d.k / length;
}

/* a minelayer's direction turned to the wanted one: 180 degrees a second,
540 a second squared */
static void h3at_turn(struct h3_auto_turret *t)
{
	float const most = 180.0f * 0.01745329f / (float)TICKS_PER_SECOND, gain = 540.0f * 0.01745329f / (float)(TICKS_PER_SECOND * TICKS_PER_SECOND);
	float cosine = PIN(t->direction.i * t->wanted.i + t->direction.j * t->wanted.j + t->direction.k * t->wanted.k, -1.0f, 1.0f);
	float angle = acosf(cosine), sine, a, b, length;

	t->turning = MIN(t->turning + gain, most);
	if (angle <= t->turning || angle > 3.1f)
	{
		t->direction = t->wanted;
		if (angle < 0.001f)
			t->turning = 0.0f;
		return;
	}
	sine = sinf(angle);
	a = sinf(angle - t->turning) / sine;
	b = sinf(t->turning) / sine;
	t->direction.i = a * t->direction.i + b * t->wanted.i;
	t->direction.j = a * t->direction.j + b * t->wanted.j;
	t->direction.k = a * t->direction.k + b * t->wanted.k;
	length = sqrtf(t->direction.i * t->direction.i + t->direction.j * t->direction.j + t->direction.k * t->direction.k);
	t->direction.i /= length, t->direction.j /= length, t->direction.k /= length;
}

/* a number from 0 to 1, the same on every machine for the same turret,
shot and use (each machine's clock is its own; the shots are the same) */
static float h3at_draw(long turret, long shot, long use)
{
	unsigned int x = (unsigned int)(turret * 7919 + shot * 104729 + use * 15485863 + 1);

	x ^= x >> 16;
	x *= 0x45D9F3Bu;
	x ^= x >> 16;
	x *= 0x45D9F3Bu;
	x ^= x >> 16;
	return (float)(x & 0xFFFF) / 65536.0f;
}

/* a direction up to error (radians) off another */
static real_vector3d h3at_scattered(real_vector3d const *direction, float error, float turn, float share)
{
	real_vector3d side = { -direction->j, direction->i, 0.0f }, up, out;
	float length = sqrtf(side.i * side.i + side.j * side.j), angle = error * share, c, s;

	if (length < 0.001f)
		side.i = 1.0f, side.j = 0.0f, length = 1.0f;
	side.i /= length, side.j /= length;
	up.i = direction->j * side.k - direction->k * side.j;
	up.j = direction->k * side.i - direction->i * side.k;
	up.k = direction->i * side.j - direction->j * side.i;
	c = cosf(6.2831853f * turn) * sinf(angle);
	s = sinf(6.2831853f * turn) * sinf(angle);
	out.i = direction->i * cosf(angle) + side.i * c + up.i * s;
	out.j = direction->j * cosf(angle) + side.j * c + up.j * s;
	out.k = direction->k * cosf(angle) + side.k * c + up.k * s;
	return out;
}

static void h3at_effect(long which, real_point3d const *at, real_vector3d const *forward)
{
	char const *markers[1] = { "" };

	if (h3at.effect_tags[which] != NONE)
		effect_new_unattached_from_markers(h3at.effect_tags[which], NONE, NULL, 1, markers, at, forward, 1.0f, 1.0f, NULL, NULL, FALSE);
}

/* the first soft ground along a ray, through everything else */
static boolean h3at_sand(real_point3d const *from, real_vector3d const *direction, real_point3d *out)
{
	real_point3d at = *from;
	float left = 500.0f;
	int hits;

	for (hits = 0; hits < 16 && left > 1.0f; hits++)
	{
		real_vector3d ray = { direction->i * left, direction->j * left, direction->k * left };
		struct collision_result hit;

		memset(&hit, 0, sizeof(hit));
		if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &at, &ray, NONE, &hit))
			return FALSE;
		if (hit.material_type == _material_sand || hit.material_type == _material_dirt)
		{
			*out = hit.point;
			return TRUE;
		}
		left -= h3at_distance(&at, &hit.point) + 0.1f;
		at.x = hit.point.x + direction->i * 0.1f;
		at.y = hit.point.y + direction->j * 0.1f;
		at.z = hit.point.z + direction->k * 0.1f;
	}
	return FALSE;
}

/* a minelayer's shot: a mine out of the sand where it points */
static void h3at_plant(long turret, struct h3_auto_turret *t, boolean second, long now)
{
	real_vector3d const up = { 0.0f, 0.0f, 1.0f };
	real_vector3d shot = h3at_scattered(&t->direction, (second ? 0.35f : 0.5f) * 0.01745329f, h3at_draw(turret, t->shots, 0), h3at_draw(turret, t->shots, 1));
	real_vector3d thrown = h3at_scattered(&up, 5.0f * 0.01745329f, h3at_draw(turret, t->shots, 2), h3at_draw(turret, t->shots, 3));
	struct object_placement_data placement;
	real_point3d at;
	float speed = (4.0f + 0.4f * h3at_draw(turret, t->shots, 4)) / (float)TICKS_PER_SECOND;
	long i;

	if (!h3at_sand(&t->place, &shot, &at))
	{
		if (h3at_log())
			platform_log("h3 auto turret %s: tick %ld: no sand along %.3f %.3f %.3f", t->box.name, now, shot.i, shot.j, shot.k);
		return;
	}
	if (second)
	{
		/* (a beam effect is 40 units at most: laid end to end) */
		float length = h3at_distance(&t->place, &at), along;

		for (along = 0.0f; along < length; along += 40.0f)
		{
			real_point3d piece = { t->place.x + shot.i * along, t->place.y + shot.j * along, t->place.z + shot.k * along };

			h3at_effect(_h3at_effect_beam, &piece, &shot);
		}
	}
	if (h3at_draw(turret, t->shots, 5) >= H3AT_MINE_CHANCE)
	{
		if (h3at_log())
			platform_log("h3 auto turret %s: tick %ld: %s trigger, no mine", t->box.name, now, second ? "second" : "first");
		return;
	}
	h3at_effect(_h3at_effect_spawner, &at, &up);
	if (h3at_log())
		platform_log("h3 auto turret %s: tick %ld: %s trigger, a mine at %.2f %.2f %.2f", t->box.name, now, second ? "second" : "first", at.x, at.y, at.z);
	for (i = 0; i < H3AT_MAXIMUM_MINES && h3at.mines[i].object_index != NONE; i++)
		;
	if (i == H3AT_MAXIMUM_MINES || h3at.mine_tag == NONE)
		return;
	object_placement_data_new(&placement, h3at.mine_tag, NONE);
	placement.position = at;
	placement.position.z += 0.02f;
	placement.translational_velocity.i = thrown.i * speed;
	placement.translational_velocity.j = thrown.j * speed;
	placement.translational_velocity.k = thrown.k * speed;
	h3at.mines[i].object_index = object_new(&placement);
	h3at.mines[i].born_tick = now;
}

/* the mines in the air: they go off 0.75 s after they sprang up, or on
touching somebody */
static void h3at_mines_update(long now)
{
	extern real global_gravity;
	long i;

	for (i = 0; i < H3AT_MAXIMUM_MINES; i++)
	{
		struct h3at_mine *m = &h3at.mines[i];
		struct object_datum *object = m->object_index != NONE ? object_try_and_get(m->object_index) : NULL;
		struct collision_result hit;
		real_point3d at;
		boolean touched;

		if (!object)
		{
			m->object_index = NONE;
			continue;
		}
		at = object->object.position;
		memset(&hit, 0, sizeof(hit));
		touched = collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_bipeds_bit) |
			FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &at, &object->object.translational_velocity,
			m->object_index, &hit);
		if (!touched && now - m->born_tick < H3AT_MINE_TICKS && now >= m->born_tick)
		{
			object->object.translational_velocity.k -= H3AT_MINE_EXTRA_GRAVITY * global_gravity;
			continue;
		}
		object_delete(m->object_index);
		m->object_index = NONE;
		{
			real_vector3d const up = { 0.0f, 0.0f, 1.0f };

			h3at_effect(_h3at_effect_detonation, &at, &up);
		}
		h3_grenades_blast(&h3at.blast, h3at.blast_tag, &at);
		if (h3at_log())
			platform_log("h3 auto turret: tick %ld: a mine goes off at %.2f %.2f %.2f%s", now, at.x, at.y, at.z, touched ? " (touched)" : "");
	}
}

/* (HALO_H3_AUTO_TURRET_LOG) the bolts fired this tick */
static void h3at_bolts_log(long now)
{
	struct object_iterator iterator;
	struct object_datum *object;
	static long seen[64], next;
	char const *name;
	long k;

	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		for (k = 0; k < NUMBEROF(seen) && seen[k] != iterator.index; k++)
			;
		if (k < NUMBEROF(seen) || (name = tag_get_name(object->definition_index)) == NULL || !strstr(name, "cov_defender"))
			continue;
		seen[next++ % NUMBEROF(seen)] = iterator.index;
		platform_log("h3 auto turret: tick %ld: bolt %08lx at %.2f %.2f %.2f, %.1f %.1f %.1f a second", now, (unsigned long)iterator.index,
			object->object.position.x, object->object.position.y, object->object.position.z,
			object->object.translational_velocity.i * TICKS_PER_SECOND, object->object.translational_velocity.j * TICKS_PER_SECOND,
			object->object.translational_velocity.k * TICKS_PER_SECOND);
	}
}

static void h3at_update(long index, long now)
{
	struct h3_auto_turret *t = &h3at.turrets[index];
	long unit_index = h3at_unit(t);
	struct unit_datum *unit = unit_index != NONE ? unit_get(unit_index) : NULL;
	real_point3d from = unit ? unit->object.bounding_sphere_center : t->place;
	real_vector3d const *facing = unit ? &unit->unit.aiming_vector : &t->direction;
	short trigger = 0;

	if (!unit && t->kind != _h3at_minelayer)
		return;
	h3at_target_update(t, &from, now);
	if (t->target_unit != NONE)
	{
		struct object_datum *target = object_get(t->target_unit);
		float distance = h3at_distance(&from, &target->object.bounding_sphere_center);

		h3at_wanted(t, &from);
		if (distance < t->distance)
			t->past_tick = NONE;
		else
		{
			if (t->past_tick == NONE)
				t->past_tick = now;
			trigger = 1;
			if ((t->second_distance > 0.0f && distance >= t->second_distance) ||
				(t->second_seconds > 0.0f && (float)(now - t->past_tick) > t->second_seconds * (float)TICKS_PER_SECOND))
			{
				trigger = 2;
			}
		}
		if (facing->i * t->wanted.i + facing->j * t->wanted.j + facing->k * t->wanted.k < H3AT_FIRE_COSINE)
			trigger = 0;
	}
	if (!unit)
	{
		h3at_turn(t);
		/* (a shot a second; the first trigger's heats it for three) */
		if (trigger && now >= t->next_shot && (trigger == 2 || now >= t->next_first_shot))
		{
			h3at_plant(index, t, trigger == 2, now);
			t->shots++;
			t->next_shot = now + TICKS_PER_SECOND;
			if (trigger == 1)
				t->next_first_shot = now + H3AT_FIRST_SHOT_TICKS;
		}
		return;
	}
	/* (no team: its placed one - Snowbound's are red - would make its bolts a
	team's own, which a team game's players shrug off) */
	unit->object.owner_team_index = NONE;
	unit_set_actively_controlled(unit_index, TRUE);
	unit->unit.desired_aiming_vector = unit->unit.desired_looking_vector = t->wanted;
	unit->unit.control_flags = 0;
	unit->unit.primary_trigger = 0.0f;
	if (trigger && t->kind == _h3at_gun)
	{
		unit->unit.control_flags = FLAG(trigger == 2 ? _unit_control_weapon_secondary_trigger_bit : _unit_control_weapon_primary_trigger_bit);
		unit->unit.primary_trigger = 1.0f;
	}
	if (h3at_log() && (trigger != 0) != t->fired)
		platform_log("h3 auto turret %s: tick %ld: %s", t->box.name, now, trigger ? "fires" : "holds its fire");
	t->fired = trigger != 0;
}

/* ---------- public code: the game */

/* ---------- the mounted turrets torn off their stands

Halo 3's machine gun turret and plasma cannon: their gunner presses melee
("Press [melee] to detach turret") and carries the gun away as a weapon of
its own - the vehicle's detached weapon, with its own rounds -, in third
person as the missile pod, a support weapon on top of the two weapons
(h3at_support_update). The host's alone, as a pickup is. The stand goes
with the gun: here gun and stand are one vehicle model.
HALO_H3_TURRET_DETACH=0: not, as before */
static struct
{
	long unit_index[16];
	boolean melee_down[16];
} h3at_detach;

static long h3at_detached_weapon(char const *vehicle_name)
{
	if (strstr(vehicle_name, "machinegun_turret"))
		return tag_loaded('weap', "h2\\weapons\\h3_machinegun_turret");
	if (strstr(vehicle_name, "plasma_cannon"))
		return tag_loaded('weap', "h2\\weapons\\h3_plasma_cannon");
	return NONE;
}

/* whether a kind of weapon is a Halo 3 support weapon (h3_weapons.c: carried on top of the two weapons, this engine's
"doesn't count toward maximum") on a Halo 3 level. The game's objectives - the flag, the ball, Assault's bomb - are
"doesn't count toward maximum" too, and taken by walking over them: not those */
boolean h3_support_weapon_definition(long definition_index)
{
	long h2_assault_bomb_definition(void);
	struct game_globals *globals;

	if (definition_index == NONE || !h3_level_direct_loaded() ||
		!TEST_FLAG(weapon_definition_get(definition_index)->weapon.flags, _weapon_doesnt_count_toward_maximum_bit) ||
		definition_index == h2_assault_bomb_definition())
	{
		return FALSE;
	}
	globals = scenario_get_game_globals();
	if (globals && globals->multiplayer_information.count > 0)
	{
		struct game_globals_multiplayer_information const *information =
			TAG_BLOCK_GET_ELEMENT(&globals->multiplayer_information, 0, struct game_globals_multiplayer_information);

		if (definition_index == information->flag.index || definition_index == information->ball.index)
			return FALSE;
	}
	return TRUE;
}

/* whether a weapon is a Halo 3 support weapon (above) */
static boolean h3at_support_weapon(long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	return weapon && h3_support_weapon_definition(weapon->definition_index);
}

/* (a player holding a support weapon) Halo 3 holds it alone - it is never put away on the back -, and a switch of
weapons drops it where he stands and brings out his weapon; HALO_H3_SUPPORT_WEAPONS=0: put away as any weapon */
static void h3at_support_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	char const *setting = HALO_ENV_TICK("HALO_H3_SUPPORT_WEAPONS");

	if (game_connection() == _game_connection_network_client || (setting && !atoi(setting)))
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = player->unit_index != NONE ? (struct unit_datum *)object_try_and_get(player->unit_index) : NULL;
		short current;

		if (!unit || unit->object.parent_object_index != NONE || (current = unit->unit.current_weapon_index) == NONE ||
			unit->unit.desired_weapon_index == current || unit->unit.desired_weapon_index == NONE ||
			!h3at_support_weapon(unit->unit.weapon_object_indices[current]))
		{
			continue;
		}
		if (h3at_log())
			platform_log("h3 turret: player %ld switches: %s dropped", (long)(iterator.absolute_index % 16),
				tag_get_name(object_get(unit->unit.weapon_object_indices[current])->definition_index));
		unit_drop_current_weapon(player->unit_index, TRUE);
	}
}

static boolean h3at_test_detach;

static void h3at_detach_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (game_connection() == _game_connection_network_client || (HALO_ENV_TICK("HALO_H3_TURRET_DETACH") && !atoi(HALO_ENV_TICK("HALO_H3_TURRET_DETACH"))))
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long p = iterator.absolute_index % 16;
		long unit_index = player->unit_index, vehicle_index, weapon_tag, weapon_index;
		struct unit_datum *unit = unit_index != NONE ? (struct unit_datum *)object_try_and_get(unit_index) : NULL;
		struct object_datum *vehicle;
		struct object_placement_data placement;
		boolean down, pressed;
		char const *name;

		down = unit && (TEST_FLAG(unit->unit.control_flags, _unit_control_use_equipment_bit) || h3at_test_detach);
		pressed = down && !(h3at_detach.unit_index[p] == unit_index && h3at_detach.melee_down[p]);
		h3at_detach.unit_index[p] = unit_index;
		h3at_detach.melee_down[p] = down;
		if (!pressed || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || (vehicle_index = unit->object.parent_object_index) == NONE ||
			!(vehicle = object_try_and_get(vehicle_index)) || vehicle->object.type != _object_type_vehicle ||
			/* (a broken one has dropped its gun already) */
			TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
			((struct unit_datum *)vehicle)->unit.gunner_object_index != unit_index || !(name = tag_get_name(vehicle->definition_index)) ||
			(weapon_tag = h3at_detached_weapon(name)) == NONE)
		{
			continue;
		}
		unit_exit_seat_end(unit_index);
		object_placement_data_new(&placement, weapon_tag, NONE);
		placement.position = unit->object.position;
		placement.position.z += 0.5f;
		if ((weapon_index = object_new(&placement)) == NONE)
		{
			platform_log("h3 turret: player %ld: %s not made", p, tag_get_name(weapon_tag));
			continue;
		}
		/* (both hands full: the one in hand left where he stands, as a pickup swaps it - but a support weapon is
		carried on top of the two) */
		if (unit->unit.weapon_object_indices[0] != NONE && unit->unit.weapon_object_indices[1] != NONE && !h3at_support_weapon(weapon_index))
			unit_drop_current_weapon(unit_index, TRUE);
		if (!unit_add_weapon_to_inventory(unit_index, weapon_index, _unit_add_weapon_starting))
		{
			platform_log("h3 turret: player %ld: %s not taken (label '%s', usable %d)", p, tag_get_name(weapon_tag),
				weapon_get_label(weapon_index) ? weapon_get_label(weapon_index) : "", (int)unit_can_use_weapon(unit_index, weapon_index));
			object_delete(weapon_index);
			continue;
		}
		object_delete(vehicle_index);
		platform_log("h3 turret: player %ld tore %s off its stand at tick %ld", p, name, (long)game_time_get());
	}
}

/* (tests only) HALO_H3_TURRET_TEST=<s>[@<x>,<y>]: at that game second the
first local player is seated on the mounted machine gun turret nearest him
(or nearest that point; HALO_H3_TURRET_TEST_KIND=<name>: the nearest vehicle
whose tag name has that in it, on its gunner's seat), and once a second
after it the log has his look, the turret's aim and each of the turret's
nodes' forward, as yaw and pitch from the turret's own facing, in degrees;
HALO_H3_TURRET_TEST_DETACH=<s>: at that game second he tears it off its stand
(as the equipment button does), and once a second after it the log has his
look and the carried gun's barrel */
static void h3at_turret_test(void)
{
	static long turret_index = NONE;
	static long seated_tick = NONE;
	char const *setting = getenv("HALO_H3_TURRET_TEST");
	long now = game_time_get(), player_index, unit_index, n;
	short seat;
	struct unit_datum *unit, *turret;
	struct real_matrix4x3 *nodes;
	real_vector3d forward;
	char text[400];
	size_t used;

	h3at_test_detach = FALSE;
	if (!setting || (player_index = local_player_get_player_index(0)) == NONE ||
		(unit_index = player_get(player_index)->unit_index) == NONE || !(unit = (struct unit_datum *)object_try_and_get(unit_index)))
	{
		return;
	}
	if (seated_tick != NONE && now < seated_tick)
		seated_tick = NONE, turret_index = NONE;
	if (seated_tick == NONE && now >= atol(setting) * TICKS_PER_SECOND)
	{
		struct object_iterator vehicles;
		real nearest = 0.0f;
		real_point3d from = unit->object.position;
		char const *at = strchr(setting, '@');

		if (at && sscanf(at + 1, "%f,%f", &from.x, &from.y) == 2)
			from.z = 0.0f;
		turret_index = NONE;
		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (object_iterator_next(&vehicles))
		{
			char const *name = tag_get_name(object_get(vehicles.index)->definition_index);
			real_point3d place = object_get(vehicles.index)->object.position;
			real d;

			if (at)
				place.z = 0.0f;
			d = distance_squared3d(&from, &place);

			if (name && strstr(name, getenv("HALO_H3_TURRET_TEST_KIND") ? getenv("HALO_H3_TURRET_TEST_KIND") : "machinegun_turret") &&
				(turret_index == NONE || d < nearest))
				turret_index = vehicles.index, nearest = d;
		}
		seated_tick = now;
		/* (its gunner's seat, the first if none) */
		seat = 0;
		while (turret_index != NONE && seat < unit_definition_get(object_get(turret_index)->definition_index)->unit.seats.count &&
			!unit_seat_is_gunner(turret_index, seat))
		{
			seat++;
		}
		if (turret_index == NONE || seat >= unit_definition_get(object_get(turret_index)->definition_index)->unit.seats.count)
			seat = 0;
		platform_log("h3 turret test: %s seat %d of the nearest %s (%ld)", turret_index != NONE &&
			unit_enter_seat(unit_index, turret_index, seat) ? "seated on" : "not seated on", (int)seat,
			turret_index != NONE ? tag_get_name(object_get(turret_index)->definition_index) : "turret", turret_index);
		return;
	}
	if (seated_tick != NONE && getenv("HALO_H3_TURRET_TEST_DETACH") && now >= atol(getenv("HALO_H3_TURRET_TEST_DETACH")) * TICKS_PER_SECOND)
	{
		long weapon_index = unit->unit.current_weapon_index >= 0 ? unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;

		if (unit->object.parent_object_index == turret_index && object_try_and_get(turret_index))
		{
			h3at_test_detach = TRUE;
			return;
		}
		if (weapon_index == NONE || (now - seated_tick) % TICKS_PER_SECOND)
			return;
		object_get_orientation(unit_index, &forward, NULL);
		nodes = object_get_node_matrices(weapon_index);
		platform_log("h3 turret test: tick %ld, carrying %s: look %.1f %.1f, its barrel %.1f %.1f (from his facing)", now,
			tag_get_name(object_get(weapon_index)->definition_index) ? tag_get_name(object_get(weapon_index)->definition_index) : "?",
			(real)remainder(atan2(unit->unit.aiming_vector.j, unit->unit.aiming_vector.i) - atan2(forward.j, forward.i), 2.0 * M_PI) * 57.29578f,
			(real)asin(PIN(unit->unit.aiming_vector.k, -1.0f, 1.0f)) * 57.29578f,
			nodes ? (real)remainder(atan2(nodes[0].forward.j, nodes[0].forward.i) - atan2(forward.j, forward.i), 2.0 * M_PI) * 57.29578f : 0.0f,
			nodes ? (real)asin(PIN(nodes[0].forward.k, -1.0f, 1.0f)) * 57.29578f : 0.0f);
		return;
	}
	if (seated_tick == NONE || turret_index == NONE || (now - seated_tick) % TICKS_PER_SECOND ||
		!(turret = (struct unit_datum *)object_try_and_get(turret_index)))
	{
		return;
	}
	object_get_orientation(turret_index, &forward, NULL);
#define H3AT_YAW(v) ((real)remainder(atan2((v)->j, (v)->i) - atan2(forward.j, forward.i), 2.0 * M_PI) * 57.29578f)
#define H3AT_PITCH(v) ((real)asin(PIN((v)->k, -1.0f, 1.0f)) * 57.29578f)
	used = (size_t)snprintf(text, sizeof(text), "h3 turret test: tick %ld, %s: look %.1f %.1f, turret aim %.1f %.1f, nodes", now,
		unit->object.parent_object_index == turret_index ? "seated" : "not seated", H3AT_YAW(&unit->unit.aiming_vector),
		H3AT_PITCH(&unit->unit.aiming_vector), H3AT_YAW(&turret->unit.aiming_vector), H3AT_PITCH(&turret->unit.aiming_vector));
	nodes = object_get_node_matrices(turret_index);
	for (n = 0; nodes && object_has_node(turret_index, (short)n) && n < 8 && used < sizeof(text); n++)
		used += (size_t)snprintf(text + used, sizeof(text) - used, " %ld:%.1f/%.1f", n, H3AT_YAW(&nodes[n].forward), H3AT_PITCH(&nodes[n].forward));
#undef H3AT_YAW
#undef H3AT_PITCH
	platform_log("%s", text);
}

void h3_auto_turrets_update(void)
{
	long now, i;

	if (h3_level_direct_loaded())
	{
		h3at_turret_test();
		h3at_detach_update();
		h3at_support_update();
	}
	if (!h3at.count || !h3_level_direct_loaded())
		return;
	now = game_time_get();
	/* (a new game on the level: its time from 0 again) */
	if (h3at.started && now < h3at.last_tick)
		h3at.started = FALSE;
	h3at.last_tick = now;
	if (now < 2)
		return;
	if (!h3at.started)
		h3at_start();
	for (i = 0; i < h3at.count; i++)
		h3at_update(i, now);
	if (h3at.blast.valid)
		h3at_mines_update(now);
	else if (h3at_log())
		h3at_bolts_log(now);
}

#else

void h3_auto_turrets_clear(void)
{
}

void h3_auto_turrets_gather(struct h3_cache *cache, unsigned long scenario)
{
	(void)cache;
	(void)scenario;
}

long h3_auto_turrets_effect(long k)
{
	(void)k;
	return NONE;
}

void h3_auto_turrets_update(void)
{
}

boolean h3_support_weapon_definition(long definition_index)
{
	(void)definition_index;
	return FALSE;
}

#endif

/* ---------- the Vita layer (warthog-vita): the bind (made_bind.h) - a level loaded with no make, the Vita's from a
PC-made level - kept at the file's end, apart from main's code */

#include "made_bind.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)
/* the turrets and the mines' effects as the make gathered them; what plays is as the make's clear left it */
void h3_auto_turrets_bind(struct made_bind *bind)
{
	MADE_BIND_PLAIN(bind, h3at);
}
#else
void h3_auto_turrets_bind(struct made_bind *bind)
{
	(void)bind;
}
#endif
