/*
H3_WATER.C

port: Halo 3's water volumes on a Halo 3 level (h3_water.h).

What the map has (the structure design tag, sddt, each structure BSP
reference's 0x10; Assembly's Halo 3 plugin, checked on the owner's
riverworld.map): water groups (0x28, a name each), water instances (0x34,
0x2C bytes: 0 group, 4 flow direction, 0x10 angle, 0x14 planes of 16 bytes,
0x20 debug triangles of 0x24) and a MOPP code over them (0x1C, Havok's: not
used here). Valhalla has 14 instances down its river: boxes of 6 planes (5
on the upper reach's one with two surface planes, its rapid, angle 0.355),
from z -3 to the surface at 0.758 upstream and -0.369 below the rapid.

How it acts here: a point is in a volume's footprint when it is inside
every plane that does not face up (its sides, its bottom); its depth is the
least vertical distance under the planes that face up (k > 0.3). That is
the engine's water depth (positive under, negative above), so Halo CE's
mass point water (physics.c: a vehicle's hull points' buoyancy, water
friction and powered water lift, by its physics tag's water values), the
projectiles' water gravity and the media hits (a grenade's or a bullet's
entry: its water material response, the splash), the sound's and the
effects' "underwater" and the actors' all follow it. Halo 3's own per
object flotation (the objects' water density, the globals' materials'
water drag and flotation ratios, the physics models' water boxes) are
Havok's and not read: the stand-in physics tags' water values stand.

Bipeds: Halo CE's bipeds have no water. Halo 3's walk on the bottom; here a
player-physics biped wading is slowed by its depth over its standing height
(at most HALO_H3_WATER_WADE, 0.35: a choice, not a value from the map).
*/

#include "cseries.h"
#include "h3_water.h"

#include "game/game.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "objects/object_types.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "objects/object_definitions.h"
#include "physics/physics_definitions.h"
#include "game/players.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "cache/cache_files.h"
#include "effects/material_effect_definitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
void h2_object_sleep_wake(long object_index);

/* ---------- constants */

/* (a plane facing up at least this much is a surface) */
#define H3_WATER_SURFACE_K 0.3f

/* ---------- structures */

struct h3_water_volume
{
	short plane_count;
	float planes[H3_WATER_MAXIMUM_PLANES][4];
	float lo[3], hi[3];          /* (its bounds, a little grown; lo > hi: none) */
	float flow[3];
	float angle;
};

/* ---------- globals */

static struct h3_water_volume h3_water_staged[H3_WATER_MAXIMUM_VOLUMES];
static long h3_water_staged_count;
static struct h3_water_volume h3_water_live[H3_WATER_MAXIMUM_VOLUMES];
static long h3_water_live_count;

/* ---------- private code */

static boolean h3_water_enabled(void)
{
	static int enabled = -1;

	if (enabled < 0)
	{
		char const *setting = getenv("HALO_H3_WATER");

		enabled = !(setting && setting[0] == '0');
	}
	return enabled && h3_water_live_count > 0 && halo3_mode_active();
}

static boolean h3_water_logging(void)
{
	static int logging = -1;

	if (logging < 0)
		logging = getenv("HALO_H3_WATER_LOG") && getenv("HALO_H3_WATER_LOG")[0] != '0';
	return logging;
}

static float h3_water_side_distance(struct h3_water_volume const *v, float const p[3])
{
	float worst = -1e30f;
	short i;

	for (i = 0; i < v->plane_count; i++)
	{
		float const *n = v->planes[i];

		if (n[2] <= H3_WATER_SURFACE_K)
		{
			float distance = n[0] * p[0] + n[1] * p[1] + n[2] * p[2] - n[3];

			if (distance > worst)
				worst = distance;
		}
	}
	return worst;
}

/* (the depth under v's surface planes at p: the least) */
static float h3_water_volume_depth(struct h3_water_volume const *v, float const p[3])
{
	float depth = 1e30f;
	short i;

	for (i = 0; i < v->plane_count; i++)
	{
		float const *n = v->planes[i];

		if (n[2] > H3_WATER_SURFACE_K)
		{
			float below = (n[3] - (n[0] * p[0] + n[1] * p[1] + n[2] * p[2])) / n[2];

			if (below < depth)
				depth = below;
		}
	}
	return depth;
}

static boolean h3_water_in_bounds(struct h3_water_volume const *v, float const p[3], float above)
{
	if (v->lo[0] > v->hi[0])
		return TRUE;
	return p[0] >= v->lo[0] && p[0] <= v->hi[0] && p[1] >= v->lo[1] && p[1] <= v->hi[1] && p[2] >= v->lo[2] &&
		p[2] <= v->hi[2] + above;
}

/* ---------- public code */

void h3_water_begin(
	void)
{
	h3_water_staged_count = 0;
}

boolean h3_water_add(
	float const (*planes)[4],
	long plane_count,
	float const *lo,
	float const *hi,
	float const flow[3],
	float angle)
{
	struct h3_water_volume *v;
	long i, surfaces = 0;

	if (h3_water_staged_count >= H3_WATER_MAXIMUM_VOLUMES || plane_count < 1 || plane_count > H3_WATER_MAXIMUM_PLANES)
		return FALSE;
	for (i = 0; i < plane_count; i++)
	{
		if (planes[i][2] > H3_WATER_SURFACE_K)
			surfaces++;
	}
	if (surfaces == 0)
		return FALSE;
	v = &h3_water_staged[h3_water_staged_count];
	memset(v, 0, sizeof(*v));
	v->plane_count = (short)plane_count;
	memcpy(v->planes, planes, sizeof(float) * 4 * (size_t)plane_count);
	for (i = 0; i < 3; i++)
	{
		/* (the bounds a little grown: a point on a side is in) */
		v->lo[i] = lo && hi ? lo[i] - 0.05f : 1.0f;
		v->hi[i] = lo && hi ? hi[i] + 0.05f : 0.0f;
		v->flow[i] = flow ? flow[i] : 0.0f;
	}
	v->angle = angle;
	h3_water_staged_count++;
	return TRUE;
}

void h3_water_commit(
	void)
{
	long i;

	memcpy(h3_water_live, h3_water_staged, sizeof(h3_water_live));
	h3_water_live_count = h3_water_staged_count;
	if (h3_water_live_count > 0)
		platform_log("h3 water: %ld volumes", h3_water_live_count);
	for (i = 0; i < h3_water_live_count && h3_water_logging(); i++)
	{
		struct h3_water_volume const *v = &h3_water_live[i];
		float centre[3] = { (v->lo[0] + v->hi[0]) / 2, (v->lo[1] + v->hi[1]) / 2, 0.0f };

		centre[2] = v->hi[2];
		platform_log("h3 water: volume %ld: %d planes, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f, surface at the centre %.3f, "
			"flow %.3f %.3f %.3f angle %.3f", i, (int)v->plane_count, v->lo[0], v->hi[0], v->lo[1], v->hi[1], v->lo[2], v->hi[2],
			v->hi[2] - h3_water_volume_depth(v, centre), v->flow[0], v->flow[1], v->flow[2], v->angle);
	}
}

long h3_water_volume_count(
	void)
{
	return h3_water_enabled() ? h3_water_live_count : 0;
}

static boolean h3_water_depth_raw(float const point[3], float *depth);

boolean h3_water_depth(
	float const point[3],
	float *depth)
{
	return h3_water_enabled() && h3_water_depth_raw(point, depth);
}

/* (the volumes' depth, HALO_H3_WATER=0 or not: the log's) */
static boolean h3_water_depth_raw(
	float const point[3],
	float *depth)
{
	boolean found = FALSE;
	float best = -1e30f;
	long i;

	if (h3_water_live_count == 0 || !halo3_mode_active())
		return FALSE;
	for (i = 0; i < h3_water_live_count; i++)
	{
		struct h3_water_volume const *v = &h3_water_live[i];

		/* (over its footprint, up to 50 units above it) */
		if (h3_water_in_bounds(v, point, 50.0f) && h3_water_side_distance(v, point) <= 0.0f)
		{
			float d = h3_water_volume_depth(v, point);

			if (!found || d > best)
				best = d;
			found = TRUE;
		}
	}
	if (found)
		*depth = best;
	return found;
}

real h3_water_depth_override(
	void const *point,
	real ce_depth)
{
	real_point3d const *p = (real_point3d const *)point;
	float at[3], depth;

	if (!p || !h3_water_enabled())
		return ce_depth;
	at[0] = p->x;
	at[1] = p->y;
	at[2] = p->z;
	return h3_water_depth(at, &depth) ? depth : ce_depth;
}

boolean h3_water_underwater_override(
	void const *point,
	boolean ce_underwater)
{
	real_point3d const *p = (real_point3d const *)point;
	float at[3], depth;

	if (!p || !h3_water_enabled())
		return ce_underwater;
	at[0] = p->x;
	at[1] = p->y;
	at[2] = p->z;
	return h3_water_depth(at, &depth) ? depth > 0.0f : ce_underwater;
}

boolean h3_water_surface_crossing(
	void const *point,
	void const *vector,
	real *t,
	void *plane)
{
	real_point3d const *p = (real_point3d const *)point;
	real_vector3d const *d = (real_vector3d const *)vector;
	real_plane3d *out = (real_plane3d *)plane;
	boolean hit = FALSE;
	long i;

	if (!p || !d || !h3_water_enabled())
		return FALSE;
	for (i = 0; i < h3_water_live_count; i++)
	{
		struct h3_water_volume const *v = &h3_water_live[i];
		short k;

		/* (the vector's box against the volume's) */
		if (v->lo[0] <= v->hi[0] &&
			(MAX(p->x, p->x + d->i) < v->lo[0] || MIN(p->x, p->x + d->i) > v->hi[0] ||
			MAX(p->y, p->y + d->j) < v->lo[1] || MIN(p->y, p->y + d->j) > v->hi[1] ||
			MAX(p->z, p->z + d->k) < v->lo[2] || MIN(p->z, p->z + d->k) > v->hi[2]))
		{
			continue;
		}
		for (k = 0; k < v->plane_count; k++)
		{
			float const *n = v->planes[k];
			float start, along, s, at[3];

			if (n[2] <= H3_WATER_SURFACE_K)
				continue;
			start = n[0] * p->x + n[1] * p->y + n[2] * p->z - n[3];
			along = n[0] * d->i + n[1] * d->j + n[2] * d->k;
			if ((start > 0.0f) == (start + along > 0.0f) || fabsf(along) < 1e-6f)
				continue;
			s = -start / along;
			if (s < 0.0f || s > 1.0f || s >= *t)
				continue;
			at[0] = p->x + d->i * s;
			at[1] = p->y + d->j * s;
			at[2] = p->z + d->k * s;
			/* (the crossing on the volume's surface: inside its sides, not
			above another of its surface planes) */
			if (h3_water_side_distance(v, at) > 0.0f || h3_water_volume_depth(v, at) < -0.001f)
				continue;
			*t = s;
			if (out)
			{
				out->n.i = start > 0.0f ? n[0] : -n[0];
				out->n.j = start > 0.0f ? n[1] : -n[1];
				out->n.k = start > 0.0f ? n[2] : -n[2];
				out->d = start > 0.0f ? n[3] : -n[3];
			}
			hit = TRUE;
		}
	}
	return hit;
}

void h3_water_biped_movement(
	long biped_index,
	void *movement)
{
	real_vector3d *m = (real_vector3d *)movement;
	struct biped_datum *biped;
	struct biped_definition *definition;
	static float wade = -1.0f;
	float at[3], depth, height, fraction, scale;

	if (!m || !h3_water_enabled())
		return;
	if (wade < 0.0f)
	{
		char const *setting = getenv("HALO_H3_WATER_WADE");

		wade = setting && setting[0] ? (float)atof(setting) : 0.35f;
		if (wade < 0.0f || wade > 1.0f)
			wade = 0.35f;
	}
	biped = biped_get(biped_index);
	definition = biped_definition_get(biped->definition_index);
	at[0] = biped->object.position.x;
	at[1] = biped->object.position.y;
	at[2] = biped->object.position.z;
	if (!h3_water_depth(at, &depth) || depth <= 0.0f)
		return;
	height = definition->biped.collision_height_standing > 0.1f ? definition->biped.collision_height_standing : 0.7f;
	fraction = depth / height;
	if (fraction > 1.0f)
		fraction = 1.0f;
	scale = 1.0f - wade * fraction;
	m->i *= scale;
	m->j *= scale;
	if (h3_water_logging() && game_time_get() % 30 == 0)
		platform_log("h3 water: biped %lx at %.2f %.2f %.2f depth %.3f (%.0f%% of %.2f) speed x%.3f", (unsigned long)biped_index,
			at[0], at[1], at[2], depth, 100.0f * fraction, height, scale);
}

/* (halo2_mode.c, a tick) HALO_H3_WATER_LOG=1: every object in a volume's
footprint, every 10 ticks: its kind, tag, position, velocity, depth and
whether it is in the water (physics.c's media flags) */
void h3_water_update(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	static float sink = -1.0f;

	/* (a test's: HALO_H3_WATER_PLACE="tick:x:y:z:yaw[:vehicle[:speed]];..."
	- at that tick the first local player's unit, or the vehicle it is in,
	put there facing yaw degrees, at rest (or sent off forward at speed
	world units a second); with a vehicle's name, the player first put in
	the nearest such vehicle's driver's seat; HALO_H3_WATER=0 too, for a run
	without water) */
	{
		char const *place = getenv("HALO_H3_WATER_PLACE");
		long tick;
		float x, y, z, yaw;

		/* (several: "tick:x:y:z:yaw;tick:...") */
		for (; place && halo3_mode_active(); place = strchr(place, ';') ? strchr(place, ';') + 1 : NULL)
		{
		char vehicle_name[32];
		float speed = 0.0f;
		int fields = sscanf(place, "%ld:%f:%f:%f:%f:%31[a-z_]:%f", &tick, &x, &y, &z, &yaw, vehicle_name, &speed);

		if (fields >= 5 && game_time_get() == tick)
		{
			long unit = player_control_get_unit_index(0);
			int depth = 0;

			/* (a sixth field: the vehicle nearest the player whose tag's name
			has it, the player put in its driver's seat, it placed) */
			if (fields >= 6 && unit != NONE && object_get(unit)->object.parent_object_index == NONE)
			{
				struct object_iterator vehicles;
				long nearest = NONE;
				real nearest_distance = 0.0f;
				short seat;

				object_iterator_new(&vehicles, _object_mask_vehicle, 0);
				while (object_iterator_next(&vehicles))
				{
					real distance = distance_squared3d(&object_get(unit)->object.position, &object_get(vehicles.index)->object.position);

					if (!strstr(tag_get_name(object_get(vehicles.index)->definition_index), vehicle_name))
						continue;
					if (nearest == NONE || distance < nearest_distance)
						nearest = vehicles.index, nearest_distance = distance;
				}
				for (seat = 0; nearest != NONE && seat < unit_definition_get(object_get(nearest)->definition_index)->unit.seats.count; seat++)
				{
					if (unit_seat_is_driver(nearest, seat) && unit_enter_seat(unit, nearest, seat))
					{
						platform_log("h3 water: the player drives %s", tag_get_name(object_get(nearest)->definition_index));
						break;
					}
				}
			}

			while (unit != NONE && depth++ < 4 && object_get(unit)->object.parent_object_index != NONE)
				unit = object_get(unit)->object.parent_object_index;
			if (unit != NONE)
			{
				struct object_datum *placed = object_get(unit);
				real_point3d at;
				real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

				at.x = x, at.y = y, at.z = z;
				forward.i = (real)cos(yaw * 3.14159265f / 180.0f), forward.j = (real)sin(yaw * 3.14159265f / 180.0f), forward.k = 0.0f;
				object_set_position(unit, &at, &forward, &up);
				placed->object.translational_velocity.i = placed->object.translational_velocity.j =
					placed->object.translational_velocity.k = 0.0f;
				placed->object.angular_velocity.i = placed->object.angular_velocity.j = placed->object.angular_velocity.k = 0.0f;
				/* (a seventh: sent off forward at that many world units a second) */
				if (fields == 7)
				{
					placed->object.translational_velocity.i = forward.i * speed / 30.0f;
					placed->object.translational_velocity.j = forward.j * speed / 30.0f;
				}
				/* (awake: it falls and floats at once, no input needed) */
				SET_FLAG(placed->object.flags, _object_at_rest_bit, FALSE);
				h2_object_sleep_wake(unit);
				platform_log("h3 water: placed %s at %.2f %.2f %.2f yaw %.0f speed %.1f", tag_get_name(placed->definition_index), x, y, z, yaw, speed);
			}
		}
		}
	}
	if (!h3_water_enabled() && !h3_water_logging())
		return;
	if (sink < 0.0f)
	{
		char const *setting = getenv("HALO_H3_WATER_SINK");

		sink = setting && setting[0] ? (float)atof(setting) : 1.0f;
		if (sink < 0.0f)
			sink = 1.0f;
	}
	/* (a biped under the water - deeper than half its height - sinks at
	most HALO_H3_WATER_SINK world units a second: not a fall at full
	gravity; 0 none) */
	if (sink > 0.0f && h3_water_enabled())
	{
		struct biped_datum *biped;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((biped = object_iterator_next(&iterator)) != NULL)
		{
			struct biped_definition const *definition;
			float at[3], depth, height;

			if (biped->object.parent_object_index != NONE || biped->object.translational_velocity.k >= -sink / 30.0f)
				continue;
			at[0] = biped->object.position.x;
			at[1] = biped->object.position.y;
			at[2] = biped->object.position.z;
			definition = biped_definition_get(biped->definition_index);
			height = definition->biped.collision_height_standing > 0.1f ? definition->biped.collision_height_standing : 0.7f;
			if (h3_water_depth(at, &depth) && depth > 0.5f * height)
				biped->object.translational_velocity.k = -sink / 30.0f;
		}
	}
	/* (every 10 ticks; a projectile every 2) */
	/* (a projectile's "under the water" is the water's depth where it is:
	the media hits only toggle it, and a grenade that skips off the surface
	and comes down again had it backwards - air gravity under the water) */
	if (h3_water_enabled())
	{
		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			float at[3], depth;

			at[0] = object->object.position.x;
			at[1] = object->object.position.y;
			at[2] = object->object.position.z;
			if (object->object.parent_object_index == NONE && h3_water_depth(at, &depth))
				SET_FLAG(object->object.flags, _object_wholly_under_media_bit, depth > 0.0f);
		}
	}
	if (!h3_water_logging() || game_time_get() % 2 != 0)
		return;
	/* (once: the level's material effects' water slot - material 28,
	_material_water, the slot material_effects.c gives a contact under the
	water - its effect and sound, event by event) */
	if (game_time_get() == 30)
	{
		struct tag_iterator tags;
		long tag_index;

		tag_iterator_new(&tags, MATERIAL_EFFECTS_TAG);
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			struct material_effects_definition const *definition = material_effects_definition_get(tag_index);
			short e;

			for (e = 0; e < definition->effects.count; e++)
			{
				struct material_effect const *effect = TAG_BLOCK_GET_ELEMENT(&definition->effects, e, struct material_effect);
				struct material_effect_material const *water = effect->materials.count > 28 ?
					TAG_BLOCK_GET_ELEMENT(&effect->materials, 28, struct material_effect_material) : NULL;

				platform_log("h3 water: material effects %s event %d: %ld materials, water effect %s sound %s", tag_get_name(tag_index), (int)e,
					(long)effect->materials.count, water && water->effect.index != NONE ? tag_get_name(water->effect.index) : "none",
					water && water->sound.index != NONE ? tag_get_name(water->sound.index) : "none");
			}
		}
	}
	object_iterator_new(&iterator, _object_mask_vehicle | _object_mask_biped | _object_mask_projectile | _object_mask_item, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float at[3], depth;
		char const *name;

		if (object->object.parent_object_index != NONE ||
			(object->object.type != _object_type_projectile && game_time_get() % 10 != 0))
		{
			continue;
		}
		at[0] = object->object.position.x;
		at[1] = object->object.position.y;
		at[2] = object->object.position.z;
		/* (not a held or hidden object's place, the world's origin) */
		if ((at[0] == 0.0f && at[1] == 0.0f && at[2] == 0.0f) || !h3_water_depth_raw(at, &depth) || depth < -2.0f)
			continue;
		name = tag_get_name(object->definition_index);
		/* (a vehicle's physics tag's water values, once each) */
		if (object->object.type == _object_type_vehicle)
		{
			static long seen[16];
			static int seen_count;
			struct object_definition const *definition = object_definition_get(object->definition_index);
			int k;

			for (k = 0; k < seen_count && seen[k] != object->definition_index; k++)
				;
			if (k == seen_count && seen_count < 16 && definition && definition->object.physics.index != NONE)
			{
				struct physics_definition const *physics = physics_definition_get(definition->object.physics.index);
				real volume = 0.0f;
				short m;

				seen[seen_count++] = object->definition_index;
				for (m = 0; m < physics->mass_points.count; m++)
				{
					struct mass_point_definition const *point = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, m, struct mass_point_definition);

					if (point->density > 0.0f)
						volume += point->mass / point->density;
				}
				platform_log("h3 water: %s physics %s: mass %.2f density %.3f, water friction %.3f depth %.3f density %.3f, "
					"%ld mass points (sum mass/density %.3f: floats when x water density > mass), air friction %.4f, gravity scale %.2f",
					name ? name : "?", tag_get_name(definition->object.physics.index), physics->mass, physics->density, physics->water_friction,
					physics->water_depth, physics->water_density, (long)physics->mass_points.count, volume, physics->air_friction,
					physics->gravity_scale);
			}
		}
		platform_log("h3 water: t %ld %s %lx %s at %.3f %.3f %.3f v %.3f %.3f %.3f (%.2f wu/s) depth %.3f flags%s%s%s",
			game_time_get(), object->object.type == _object_type_vehicle ? "vehicle" : object->object.type == _object_type_biped ? "biped" :
			object->object.type == _object_type_projectile ? "projectile" : "item", (unsigned long)iterator.index,
			name ? name : "?", at[0], at[1], at[2], object->object.translational_velocity.i * 30.0f,
			object->object.translational_velocity.j * 30.0f, object->object.translational_velocity.k * 30.0f,
			magnitude3d(&object->object.translational_velocity) * 30.0f, depth,
			TEST_FLAG(object->object.flags, _object_on_media_bit) ? " on" : "",
			TEST_FLAG(object->object.flags, _object_partially_under_media_bit) ? " partly" : "",
			TEST_FLAG(object->object.flags, _object_wholly_under_media_bit) ? " wholly" : "");
	}
}
