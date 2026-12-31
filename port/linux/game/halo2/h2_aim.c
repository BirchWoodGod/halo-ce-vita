/*
H2_AIM.C

port: Halo 2's aim assist on a Halo 2 level: whom it picks and how far a
shot bends toward him (aim_assist.c asks here first). Halo 2's rule, read
in Kirk's Halo 2 decompilation as a map only (our own code):

- the candidates: the objects in the clusters the aim's cone reaches, and
  every player's unit (or what it rides) wherever it is; a living biped or
  vehicle, not hidden, not fully camouflaged, of a hostile team (a vehicle
  without one: by its riders);
- each candidate's points: the biped's autoaim capsule (pelvis to head,
  the biped's autoaim width round it; none when the width is 0, as the
  Spartan's), and each of its model's targets (the hlmt's "targets": a
  marker, or the capsule between two markers of the name, of the target's
  size; seen only from within its cone; its relevance scales the
  magnetism). The point taken is the one nearest the aim's line;
- its three scores, each the angle's falloff times the distance's (full to
  half the limit, nothing at it): the weapon's autoaim (zoom narrows the
  angle and lengthens the range), the left hand weapon's autoaim
  (unzoomed), and the magnetism (the stronger of the two weapons');
- the best first: by the three scores, then the nearer, the nearer the
  aim, then the object's index; the first one seen from the eye wins;
- the shot: from the muzzle toward the view ray's hit, blended toward the
  candidate's point by its score (the left weapon's own score for a round
  of the left hand). On foot nothing holds it inside the weapon's
  deviation cone (Halo CE pins it there); seated it is.

On by default, as on the Xbox. The rule above is Kirk's
player_find_aim_target @0x1a4900 (the candidates and their order,
aim_assist_candidate_compare; the scores, aim_assist_candidate_score and
aim_assist_get_falloff @0x1a4870) and player_adjust_shot_direction
@0x1a4c00 (the bend; on foot no cone, seated the weapon's outer cone),
players/aim_assist.cpp. Not here yet: a friendly in the reticle as a
candidate of no score (it bends nothing, it only colors the reticle) and
the lock-on and homing weapons' order penalty. The 12-20 probe landed
fewer battle rifle rounds on a strafing Spartan with this rule than with
the old search; it is the original's rule, so it is the default.
HALO_H2_SPEC_AIM_SEARCH=0 and HALO_H2_SPEC_AIM_BEND=0 (or
HALO_H2_SPEC_PLAY=0, every rule) play the old way: Halo CE's search (the
autoaim pill, bipeds in the cone only) with Halo 2's tag angles, and the
shot pinned in the deviation cone.
Nothing here goes on the wire: each machine finds its own player's target
as before.
*/

#include "cseries.h"
#include "game/aim_assist.h"

#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "math/real_math.h"
#include "math/real_math_cones.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "structures/structure_bsp_definitions.h"
#include "structures/structures.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/dual_wield.h"
#include "h2_level_fast.h"
#include "h2_aim.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

enum
{
	H2_AIM_MAXIMUM_KINDS = 64,
	H2_AIM_MAXIMUM_CANDIDATES = 64,
	H2_AIM_MAXIMUM_CLUSTERS = 512,
	H2_AIM_MAXIMUM_OBJECTS = 2048
};

/* ---------- the model targets, by the made object's tag name */

static struct
{
	char tag_name[96];
	int count;
	struct h2_aim_target targets[H2_AIM_MAXIMUM_TARGETS];
} h2_aim_kinds[H2_AIM_MAXIMUM_KINDS];
static int h2_aim_kind_count;

/* (the answer kept for each object definition: -1 none, else a kind's index; reset with the map) */
static struct
{
	unsigned long generation;
	long definition_index;
	int kind;
} h2_aim_seen[256];

void h2_aim_targets_note(char const *tag_name, int count, struct h2_aim_target const *targets)
{
	int k;

	if (!tag_name || !*tag_name)
		return;
	if (count > H2_AIM_MAXIMUM_TARGETS)
		count = H2_AIM_MAXIMUM_TARGETS;
	for (k = 0; k < h2_aim_kind_count; k++)
	{
		if (!strcmp(h2_aim_kinds[k].tag_name, tag_name))
			break;
	}
	if (k == h2_aim_kind_count)
	{
		if (h2_aim_kind_count >= H2_AIM_MAXIMUM_KINDS)
			return;
		h2_aim_kind_count++;
	}
	snprintf(h2_aim_kinds[k].tag_name, sizeof(h2_aim_kinds[k].tag_name), "%s", tag_name);
	h2_aim_kinds[k].count = count < 0 ? 0 : count;
	if (count > 0)
		memcpy(h2_aim_kinds[k].targets, targets, sizeof(targets[0]) * (size_t)count);
	memset(h2_aim_seen, 0, sizeof(h2_aim_seen));
	if (getenv("HALO_H2_DEBUG"))
	{
		int t;

		for (t = 0; t < count; t++)
			platform_log("h2 aim: %s target %d '%s' size %.3f cone %.1f deg relevance %.2f flags %lx lock %.1f", tag_name, t,
				targets[t].marker, targets[t].size, targets[t].cone * 57.29578f, targets[t].relevance, targets[t].flags,
				targets[t].lock_distance);
	}
}

static int h2_aim_kind(long definition_index)
{
	extern unsigned long halo_map_generation;
	unsigned long slot = (unsigned long)DATUM_INDEX_TO_ABSOLUTE_INDEX(definition_index) % NUMBEROF(h2_aim_seen);
	char const *name;
	int k, found = -1;

	if (h2_aim_seen[slot].generation == halo_map_generation + 1 && h2_aim_seen[slot].definition_index == definition_index)
		return h2_aim_seen[slot].kind;
	name = tag_get_name(definition_index);
	for (k = 0; name && k < h2_aim_kind_count; k++)
	{
		if (!strcmp(h2_aim_kinds[k].tag_name, name))
		{
			found = k;
			break;
		}
	}
	h2_aim_seen[slot].generation = halo_map_generation + 1;
	h2_aim_seen[slot].definition_index = definition_index;
	h2_aim_seen[slot].kind = found;
	return found;
}

/* ---------- the switches */

static int h2_aim_switch(char const *name, int fallback)
{
	char variable[64];
	char const *all = getenv("HALO_H2_SPEC_PLAY"), *own;

	snprintf(variable, sizeof(variable), "HALO_H2_SPEC_%s", name);
	own = getenv(variable);
	if (own && *own)
		return atoi(own) != 0;
	if (all && *all && !atoi(all))
		return 0;
	return fallback;
}

static struct
{
	int read, search, bend, log;
} h2_aim_sw;

static void h2_aim_switches(void)
{
	if (h2_aim_sw.read)
		return;
	h2_aim_sw.read = 1;
	h2_aim_sw.search = h2_aim_switch("AIM_SEARCH", 1);
	h2_aim_sw.bend = h2_aim_switch("AIM_BEND", 1);
	h2_aim_sw.log = getenv("HALO_H2_SPEC_PLAY_LOG") ? atoi(getenv("HALO_H2_SPEC_PLAY_LOG")) : 0;
}

/* ---------- the rule's arithmetic (no engine state: tools/test_h2_aim.py compiles these) */

/* full to half the limit, falling to nothing at it */
real h2_aim_falloff(real value, real limit)
{
	if (!(limit > 0.0f) || value >= limit)
		return 0.0f;
	if (value <= 0.5f * limit)
		return 1.0f;
	return (limit - value) / (0.5f * limit);
}

/* the point of the capsule from base along axis (a zero axis: a sphere), of radius, nearest the line from
origin along the unit direction */
void h2_aim_capsule_point(real const base[3], real const axis[3], real radius, real const origin[3], real const direction[3],
	real point[3])
{
	real n[3], m, along[3];
	int i;

	/* (the axis's point nearest the line: where the plane through the line and the axis's normal to both cuts it) */
	n[0] = axis[1] * direction[2] - axis[2] * direction[1];
	n[1] = axis[2] * direction[0] - axis[0] * direction[2];
	n[2] = axis[0] * direction[1] - axis[1] * direction[0];
	m = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
	if (m > 0.0f)
	{
		real d[3], e[3], t;

		for (i = 0; i < 3; i++)
			d[i] = origin[i] - base[i];
		e[0] = d[1] * direction[2] - d[2] * direction[1];
		e[1] = d[2] * direction[0] - d[0] * direction[2];
		e[2] = d[0] * direction[1] - d[1] * direction[0];
		t = (e[0] * n[0] + e[1] * n[1] + e[2] * n[2]) / m;
		t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
		for (i = 0; i < 3; i++)
			point[i] = base[i] + axis[i] * t;
	}
	else
	{
		for (i = 0; i < 3; i++)
			point[i] = base[i];
	}
	/* (then toward the line by at most the radius) */
	{
		real v[3], s, w2;

		for (i = 0; i < 3; i++)
			v[i] = point[i] - origin[i];
		s = v[0] * direction[0] + v[1] * direction[1] + v[2] * direction[2];
		for (i = 0; i < 3; i++)
			along[i] = v[i] - direction[i] * s;
		w2 = along[0] * along[0] + along[1] * along[1] + along[2] * along[2];
		if (w2 > radius * radius)
		{
			real k = radius / sqrtf(w2);

			for (i = 0; i < 3; i++)
				along[i] *= k;
		}
		for (i = 0; i < 3; i++)
			point[i] -= along[i];
	}
}

/* the order of two candidates (negative: the first is better) */
int h2_aim_order(real const first[5], long first_index, real const second[5], long second_index)
{
	/* (scores 0..2 higher first: autoaim, left weapon's autoaim, magnetism; then 3 the distance and 4 the angle,
	lower first) */
	int i;

	for (i = 0; i < 3; i++)
	{
		if (first[i] > second[i])
			return -1;
		if (first[i] < second[i])
			return 1;
	}
	for (i = 3; i < 5; i++)
	{
		if (first[i] < second[i])
			return -1;
		if (first[i] > second[i])
			return 1;
	}
	return (int)(first_index & 0xFFFF) - (int)(second_index & 0xFFFF);
}

/* ---------- the search */

struct h2_aim_limits
{
	real autoaim_angle, autoaim_distance;
	real left_angle, left_distance;
	real magnetism_angle, magnetism_distance;
};

struct h2_aim_candidate
{
	long object_index;
	real_point3d point;
	real scores[5];
};

static struct
{
	real_point3d const *origin;
	real_vector3d const *direction;
	struct h2_aim_limits limits;
	long ignore_object_index;
	short team;
	int count;
	struct h2_aim_candidate candidates[H2_AIM_MAXIMUM_CANDIDATES];
} h2_aim_search;

static int h2_aim_compare(void const *a, void const *b)
{
	struct h2_aim_candidate const *first = a, *second = b;

	return h2_aim_order(first->scores, first->object_index, second->scores, second->object_index);
}

static void h2_aim_add(long object_index, real_point3d const *base, real_vector3d const *axis, real radius, real magnetism_scale,
	real cone, real_vector3d const *facing)
{
	struct h2_aim_candidate *candidate;
	real_vector3d to;
	real distance, angle;

	if (h2_aim_search.count >= H2_AIM_MAXIMUM_CANDIDATES || magnetism_scale == 0.0f)
		return;
	candidate = &h2_aim_search.candidates[h2_aim_search.count];
	h2_aim_capsule_point(&base->x, &axis->i, radius, &h2_aim_search.origin->x, &h2_aim_search.direction->i, &candidate->point.x);
	vector_from_points3d(h2_aim_search.origin, &candidate->point, &to);
	distance = normalize3d(&to);
	angle = (real)acos(PIN(dot_product3d(&to, h2_aim_search.direction), -1.0f, 1.0f));
	/* (a target with a cone: seen only from within it) */
	if (cone > 0.0f && facing)
	{
		real c = -dot_product3d(facing, &to);

		if ((real)acos(PIN(c, -1.0f, 1.0f)) > cone)
			return;
	}
	if (h2_aim_sw.log >= 2)
		platform_log("h2 aim: %lx candidate at %.2f wu %.2f deg (limits %.2f deg %.1f wu): point %.3f %.3f %.3f from %.3f %.3f %.3f axis %.3f %.3f %.3f r %.3f; its origin %.3f %.3f %.3f center %.3f %.3f %.3f",
			(unsigned long)object_index, distance, angle * 57.29578f, h2_aim_search.limits.autoaim_angle * 57.29578f, h2_aim_search.limits.autoaim_distance,
			candidate->point.x, candidate->point.y, candidate->point.z, base->x, base->y, base->z, axis->i, axis->j, axis->k, radius,
			object_get(object_index)->object.position.x, object_get(object_index)->object.position.y, object_get(object_index)->object.position.z,
			object_get(object_index)->object.bounding_sphere_center.x, object_get(object_index)->object.bounding_sphere_center.y,
			object_get(object_index)->object.bounding_sphere_center.z);
	candidate->object_index = object_index;
	candidate->scores[0] = h2_aim_falloff(angle, h2_aim_search.limits.autoaim_angle) *
		h2_aim_falloff(distance, h2_aim_search.limits.autoaim_distance);
	candidate->scores[1] = h2_aim_falloff(angle, h2_aim_search.limits.left_angle) *
		h2_aim_falloff(distance, h2_aim_search.limits.left_distance);
	candidate->scores[2] = magnetism_scale * h2_aim_falloff(angle, h2_aim_search.limits.magnetism_angle) *
		h2_aim_falloff(distance, h2_aim_search.limits.magnetism_distance);
	candidate->scores[3] = distance;
	candidate->scores[4] = angle;
	if (candidate->scores[0] == 0.0f && candidate->scores[1] == 0.0f && candidate->scores[2] == 0.0f)
		return;
	h2_aim_search.count++;
}

/* a unit's own team against the searcher's: a vehicle without a driver of a team goes by its riders */
static boolean h2_aim_hostile(long object_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_get(object_index);

	if (unit->object.type == _object_type_vehicle)
	{
		long rider;
		boolean hostile = FALSE;

		for (rider = unit->object.first_child_object_index; rider != NONE; rider = object_get(rider)->object.next_object_index)
		{
			struct object_datum *child = object_get(rider);

			if (TEST_FLAG(_object_mask_unit, child->object.type) && ((struct unit_datum *)child)->unit.parent_seat_index != NONE)
			{
				if (!game_team_is_enemy(h2_aim_search.team, child->object.owner_team_index))
					return FALSE;
				hostile = TRUE;
			}
		}
		return hostile;
	}
	return game_team_is_enemy(h2_aim_search.team, unit->object.owner_team_index);
}

static void h2_aim_object(long object_index)
{
	struct object_datum *object = object_get(object_index);
	struct unit_definition const *definition;
	real magnetism_scale = 1.0f;
	int kind;

	if (!TEST_FLAG(_object_mask_biped | _object_mask_vehicle, object->object.type) || TEST_FLAG(object->object.flags, _object_invisible_bit) ||
		((struct unit_datum *)object)->unit.active_camouflage >= 1.0f || object_index == h2_aim_search.ignore_object_index ||
		TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		return;
	}
	definition = unit_definition_get(object->definition_index);
	if (h2_aim_sw.log >= 2)
		platform_log("h2 aim: %lx kind %d ignored %d hostile %d (team %d against %d)", (unsigned long)object_index, h2_aim_kind(object->definition_index),
			TEST_FLAG(definition->unit.flags, _unit_ignored_by_autoaiming_bit) ? 1 : 0, h2_aim_hostile(object_index) ? 1 : 0,
			(int)object->object.owner_team_index, (int)h2_aim_search.team);
	if (TEST_FLAG(definition->unit.flags, _unit_ignored_by_autoaiming_bit) || !h2_aim_hostile(object_index))
		return;
	if (TEST_FLAG(definition->unit.flags, _unit_is_inconsequential_bit))
		magnetism_scale = TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->player_control, 0,
			struct game_globals_player_control)->magnetism_inconsequential_target_scale;
	kind = h2_aim_kind(object->definition_index);
	/* (the biped's autoaim capsule, when it has a width; a biped of no model targets known keeps it at any width,
	this engine's pill, so nothing goes without a target) */
	if (object->object.type == _object_type_biped)
	{
		real_point3d base;
		real_vector3d axis;
		real width;

		biped_get_autoaim_pill(object_index, &base, &axis, &width);
		if (width > 0.0001f || kind < 0 || h2_aim_kinds[kind].count < 1)
			h2_aim_add(object_index, &base, &axis, width, magnetism_scale, 0.0f, NULL);
	}
	/* (its model's targets) */
	if (kind >= 0)
	{
		int t;

		for (t = 0; t < h2_aim_kinds[kind].count; t++)
		{
			struct h2_aim_target const *target = &h2_aim_kinds[kind].targets[t];
			struct object_marker markers[2];
			short found = object_get_marker_by_name(object_index, target->marker, markers, 2);
			real_vector3d axis = { 0.0f, 0.0f, 0.0f };

			if (h2_aim_sw.log >= 2)
				platform_log("h2 aim: %lx target '%s' markers %d", (unsigned long)object_index, target->marker, (int)found);
			if (found < 1)
				continue;
			if (found == 2)
				vector_from_points3d(&markers[0].matrix.position, &markers[1].matrix.position, &axis);
			h2_aim_add(object_index, &markers[0].matrix.position, &axis, target->size, magnetism_scale * target->relevance, target->cone,
				&markers[0].matrix.forward);
		}
	}
}

static void h2_aim_tree(long object_index, real distance, real sine, real cosine)
{
	/* (an object, its siblings and, of each in the cone, its children: a vehicle's riders) */
	while (object_index != NONE && h2_aim_search.count < H2_AIM_MAXIMUM_CANDIDATES)
	{
		struct object_datum *object = object_get(object_index);

		if (TEST_FLAG(_object_mask_unit, object->object.type) && sphere_intersects_cone3d(&object->object.bounding_sphere_center,
			object->object.bounding_sphere_radius, h2_aim_search.origin, h2_aim_search.direction, distance, sine, cosine))
		{
			h2_aim_object(object_index);
			if (object->object.first_child_object_index != NONE)
				h2_aim_tree(object->object.first_child_object_index, distance, sine, cosine);
		}
		object_index = object->object.next_object_index;
	}
}

static void h2_aim_limits_of(struct aim_assist_parameters const *parameters, long ignore_object_index, struct h2_aim_limits *limits)
{
	long unit_index = ignore_object_index != NONE ? unit_get_aiming_unit_index(ignore_object_index) : NONE;
	long left = unit_index != NONE ? dual_wield_left_weapon(unit_index) : NONE;

	limits->autoaim_angle = parameters->autoaim_angle;
	limits->autoaim_distance = parameters->autoaim_distance;
	limits->magnetism_angle = parameters->magnetism_angle;
	limits->magnetism_distance = parameters->magnetism_distance;
	limits->left_angle = 0.0f;
	limits->left_distance = 0.0f;
	if (left != NONE && weapon_try_and_get(left))
	{
		struct weapon_definition const *definition = weapon_definition_get(weapon_get(left)->definition_index);

		limits->left_angle = definition->weapon.aim_assist_parameters.autoaim_angle;
		limits->left_distance = definition->weapon.aim_assist_parameters.autoaim_distance;
		limits->magnetism_angle = MAX(limits->magnetism_angle, definition->weapon.aim_assist_parameters.magnetism_angle);
		limits->magnetism_distance = MAX(limits->magnetism_distance, definition->weapon.aim_assist_parameters.magnetism_distance);
	}
}

static boolean h2_aim_on(void)
{
	h2_aim_switches();
	return h2_aim_sw.search && h2_player_physics_level_fast();
}

/* (the left hand's score of the last target found, for its round's bend) */
static struct { long object_index; real left_score; } h2_aim_last;

int h2_aim_find(struct aim_assist_parameters const *parameters, real_point3d const *position, real_vector3d const *direction,
	long ignore_object_index, short ignore_team_index, long *object_index, real_point3d *point, real *autoaim_level, real *magnetism_level)
{
	long leaf;
	short cluster_index;
	real distance, angle, sine, cosine;
	short clusters[H2_AIM_MAXIMUM_CLUSTERS];
	long objects[H2_AIM_MAXIMUM_OBJECTS];
	short cluster_count, object_count, i;

	if (!h2_aim_on())
		return -1;
	h2_aim_last.object_index = NONE;
	leaf = scenario_leaf_index_from_point(position);
	if (leaf == NONE)
		return 0;
	cluster_index = TAG_BLOCK_GET_ELEMENT(&global_structure_bsp_get()->leaves, leaf & LONG_MAX, struct structure_leaf)->cluster_index;
	if (cluster_index == NONE)
		return 0;
	h2_aim_search.origin = position;
	h2_aim_search.direction = direction;
	h2_aim_search.ignore_object_index = ignore_object_index;
	h2_aim_search.team = ignore_team_index;
	h2_aim_search.count = 0;
	h2_aim_limits_of(parameters, ignore_object_index, &h2_aim_search.limits);
	distance = MAX(h2_aim_search.limits.autoaim_distance, MAX(h2_aim_search.limits.left_distance, h2_aim_search.limits.magnetism_distance));
	angle = MAX(h2_aim_search.limits.autoaim_angle, MAX(h2_aim_search.limits.left_angle, h2_aim_search.limits.magnetism_angle));
	if (!(distance > 0.0f && angle > 0.0f))
		return 0;
	sine = (real)sin(angle);
	cosine = (real)cos(angle);
	cluster_count = structure_clusters_in_cone(cluster_index, position, direction, distance, sine, cosine, NUMBEROF(clusters), clusters);
	object_count = objects_in_clusters_by_indices(FLAG(0), cluster_count, clusters, NUMBEROF(objects) - 64, objects);
	/* (and every player's unit, or the root of what it rides, wherever it is) */
	{
		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = data_iterator_next(&iterator)) != NULL && object_count < NUMBEROF(objects))
		{
			long root;
			short k;

			if (player->unit_index == NONE || !object_try_and_get(player->unit_index))
				continue;
			root = object_get_ultimate_parent(player->unit_index);
			for (k = 0; k < object_count && objects[k] != root; k++)
				;
			if (k == object_count)
				objects[object_count++] = root;
		}
	}
	for (i = 0; i < object_count && h2_aim_search.count < H2_AIM_MAXIMUM_CANDIDATES; i++)
	{
		h2_aim_tree(objects[i], distance, sine, cosine);
	}
	if (h2_aim_search.count < 1)
		return 0;
	qsort(h2_aim_search.candidates, (size_t)h2_aim_search.count, sizeof(h2_aim_search.candidates[0]), h2_aim_compare);
	for (i = 0; i < h2_aim_search.count; i++)
	{
		struct h2_aim_candidate const *candidate = &h2_aim_search.candidates[i];

		if (aim_assist_clear_line_of_sight(position, &candidate->point, ignore_object_index, candidate->object_index))
		{
			*object_index = candidate->object_index;
			*point = candidate->point;
			*autoaim_level = candidate->scores[0];
			*magnetism_level = candidate->scores[2];
			h2_aim_last.object_index = candidate->object_index;
			h2_aim_last.left_score = candidate->scores[1];
			return 1;
		}
	}
	return 0;
}

/* ---------- the shot */

static long h2_aim_weapon_firing = NONE;

void h2_aim_shot_weapon(long weapon_index)
{
	h2_aim_weapon_firing = weapon_index;
}

/* player_aim_projectile: the shot from the view ray's hit (from) toward the target (to) by its level; TRUE: done
here (Halo 2's: on foot no deviation cone), FALSE: the engine's own blend and cone */
boolean h2_aim_bend(long player_index, long target_object_index, real_vector3d const *from, real_vector3d const *to, real level,
	real deviation_angle, real_vector3d *direction)
{
	struct player_datum *player = player_get(player_index);
	struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	long weapon_index = h2_aim_weapon_firing;
	real_vector3d bent, reticle = *direction;
	boolean left;

	h2_aim_weapon_firing = NONE;
	h2_aim_switches();
	if (!h2_player_physics_level_fast() || !unit)
		return FALSE;
	if (!h2_aim_sw.bend)
	{
		/* (the engine's own blend and cone follow; logged as it will be) */
		if (h2_aim_sw.log)
		{
			fast_normals_interpolate(from, to, level, &bent);
			pin_normal_to_cone3d(&bent, &reticle, (real)sin(deviation_angle), (real)cos(deviation_angle), &bent);
			platform_log("h2 aim: shot tick %ld target %lx level %.3f off muzzle %.3f deg off reticle ray %.3f deg (deviation cone %.2f deg)",
				(long)game_time_get(), (unsigned long)target_object_index, level,
				(real)acos(PIN(dot_product3d(&reticle, &bent), -1.0f, 1.0f)) * 57.29578f,
				(real)acos(PIN(dot_product3d(from, &bent), -1.0f, 1.0f)) * 57.29578f, deviation_angle * 57.29578f);
		}
		return FALSE;
	}
	/* (a round of the left hand: the left weapon's own score) */
	left = weapon_index != NONE && dual_wield_left_weapon(player->unit_index) == weapon_index;
	if (left && h2_aim_sw.search)
		level = target_object_index != NONE && target_object_index == h2_aim_last.object_index ? h2_aim_last.left_score : 0.0f;
	fast_normals_interpolate(from, to, level, &bent);
	if (unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE)
		pin_normal_to_cone3d(&bent, direction, (real)sin(deviation_angle), (real)cos(deviation_angle), direction);
	else
		*direction = bent;
	if (h2_aim_sw.log)
	{
		real off = (real)acos(PIN(dot_product3d(&reticle, direction), -1.0f, 1.0f)) * 57.29578f;
		real off_ray = (real)acos(PIN(dot_product3d(from, direction), -1.0f, 1.0f)) * 57.29578f;

		platform_log("h2 aim: shot tick %ld target %lx level %.3f%s off muzzle %.3f deg off reticle ray %.3f deg, %.3f deg short of the target",
			(long)game_time_get(), (unsigned long)target_object_index, level, left ? " (left)" : "", off, off_ray,
			(real)acos(PIN(dot_product3d(to, direction), -1.0f, 1.0f)) * 57.29578f);
	}
	return TRUE;
}
