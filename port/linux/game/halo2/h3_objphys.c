/*
H3_OBJPHYS.C

port: Halo 3's loose objects as rigid bodies - the object physics
(h3_objphys.h), built from written rules measured in the Xbox 360 game under
Xenia for loose objects and for blast pushes only.

What it does on a Halo 3 level (HALO_H3_OBJPHYS=0: nothing - crates stay fixed):
- Crates (the level's 'bloc' objects whose physics model has a dynamic
  body; the maker makes each kind a scenery tag and reads its body here,
  h3_objphys_make.inc) are rigid bodies: one shape each (a box, a sphere or a
  capsule; a polyhedron as its bounding box), the tag's mass, centre of mass,
  principal inertia, friction and angular damping, no rebound, gravity
  4.1712594. The engine's scenery object stays the crate (its place,
  its collision, its drawing): an awake crate's object is moved each tick.
- Sleep: a crate is simulated only while awake. The level's crates
  start asleep (nothing to keep for them); one wakes when pushed (damage,
  a walker, a vehicle, another crate) and falls asleep after 10 updates at
  rest (speed < 0.05 wu/s, spin < 0.1 rad/s). A sleeping crate does not wake
  when what holds it up goes.
- Damage pushes: the crate's velocity changes by the damage
  effect's instantaneous acceleration x the crate's acceleration scale,
  mass playing no part; an area effect pushes every crate whose body lies
  within its outer radius (measured from the body's surface, no falloff) and
  is not shut off from the blast by the level, toward a point 0.25 wu above
  the crate's bounding centre, at the body (it spins by the tag's inertia);
  a round or a melee blow pushes along its direction, at the point hit.
- Contacts: the crate meets the level (the structure BSP's
  collision, the engine's collision_test_vector), fixed scenery, machines,
  vehicles and other crates (the other crate takes the opposite impulse);
  a walker shoves a crate it walks into at up to its own speed, less as the
  crate's mass rises (~250 shoved along, ~800 or more a wall); a vehicle
  throws a light crate ahead at about its own speed.
- Corpses: a blast on a dead Halo 3 biped pushes it by the full rule
  (acceleration x the biped's acceleration scale, not a living unit's half);
  the killing blast throws it by the living rule plus a lift.
- Ground items: weapons and equipment land dead (no rebound) and a
  blast pushes them along the ground (no lift) by the full rule.

Determinism: the simulation runs in the game's tick (game.c, before the
objects' update), in a fixed order (the order bodies woke), at a fixed step,
with no clock, no random numbers and no unordered table; a revert (game time
going back) or a new map forgets every awake body (they stay where the
restored game has them, asleep).

Not done yet: plants, explosive props,
wrecks' own rule (a dead vehicle keeps the engine's vehicle push),
collision damage on hard landings, multi-body crates, water.

The network: the crates are the host's, as Halo 3's physics objects were: the
original's host is the authority for each object's simulation entity and
sends its position, forward and up, then its velocities
(c_simulation_object_entity_definition::object_update_encode, Aaron Summers'
Halo 3 decomp, tu/networkinglibxbox/simulation_game_objects.cpp). Ours sends
the place and the axes, no velocities yet: a client shows the host's steps.
Only the host (or a game played alone) steps them. It tells its clients each
awake crate's place every tick (every other tick past OP_NET_EVERY_TICK
awake), each one come to rest three times, and every crate ever moved again
every two seconds (a joiner, a lost message), in the props' message Halo 2's
crates go in (ragdolls_props.c: the scenery's index and definition, its
place and axes). A client puts its copy there and steps none itself: its own
blows and pushes are the host's to deal.

Tests only: "@equip gp op ..." (h3_objphys_test_command, below).
*/

#include "cseries.h"

#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/items.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "cache/cache_files.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "units/vehicles.h"
#include "scenario/scenario.h"
#include "structures/structure_bsp_definitions.h"
#include "mcc_skulls.h"
#include "h3_objphys.h"
#include "made_bind.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "h2_make_state.h"

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
boolean halo3_mode_active(void);
boolean network_game_distributed_client(void);
int mpbots_machine_is_bot(long machine_index);
void h3_objphys_tick_compact(void);
void ragdolls_props_network_send_scenery(long const *object_indices, unsigned char const *at_rest, short count);

/* ---------- constants */

enum
{
	OP_KINDS_MOST = 256,
	OP_AWAKE_MOST = 96,
	OP_POINTS_MOST = 32,
	OP_CONTACTS_MOST = 32,
	OP_ITERATIONS = 10,
	OP_STILL_TICKS = 10,          /* at rest ~10 updates -> asleep */
	OP_AWAKE_TICKS_MOST = 30 * 30, /* (a safety: asleep after 30 s awake) */
	OP_OBJECTS_NEAR_MOST = 128,
	/* the network: the crates ever moved the host keeps telling of; awake crates past this many are told every other
	tick; one come to rest told this many times, this far apart; every moved one again this often */
	OP_NET_MOVED_MOST = 256,
	OP_NET_EVERY_TICK = 24,
	OP_NET_REST_REPEATS = 3,
	OP_NET_REST_REPEAT_TICKS = 10,
	OP_NET_REFRESH_TICKS = 2 * 30,
};

#define OP_GRAVITY 4.1712594f      /* the units' gravity */
#define OP_DT (1.0f / 30.0f)
#define OP_SKIN 0.01f             /* (a contact point's look-back along its move, wu) */
#define OP_REST_SPEED 0.05f        /* at rest below these */
#define OP_REST_SPIN 0.1f
#define OP_AIM_ABOVE 0.25f         /* aimed 0.25 wu above the bounding centre */
#define OP_SPIN_CAP_MASS 150.0f    /* (op_push_at: heavier bodies' spin capped; inferred threshold) */
#define OP_SPIN_PER_PUSH 2.0f      /* (rad/s per wu/s of push) */
#define OP_SPIN_PER_PUSH_LIGHT 7.7f /* (the same at or under OP_SPIN_CAP_MASS: crate_packing's 20.7 / 2.7; inferred) */
        /* (op_push_at: the share of a push's turning given; inferred) */

/* ---------- switches */

static int op_log_level = -1;

static int op_log(void)
{
	if (op_log_level < 0)
		op_log_level = getenv("HALO_H3_OBJPHYS_LOG") ? atoi(getenv("HALO_H3_OBJPHYS_LOG")) : 0;
	return op_log_level;
}

/* (the maker too) HALO_H3_OBJPHYS=0: none of this */
int h3_objphys_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		wanted = !(getenv("HALO_H3_OBJPHYS") && !atoi(getenv("HALO_H3_OBJPHYS")));
		platform_log("h3 objphys: %s%s", wanted ? "on" : "off", getenv("HALO_H3_OBJPHYS") ? " (set)" : "");
	}
	return wanted;
}

static boolean op_on(void)
{
	/* (a Halo 3 level first - the switch's log line only there) */
	return halo3_mode_active() && h3_level_direct_loaded() && h3_objphys_wanted();
}

/* (per part: HALO_H3_OBJPHYS_<PART>=0 off; tests. Read once each) */
enum { OP_PART_DAMAGE, OP_PART_CONTACTS, OP_PART_CORPSES, OP_PART_ITEMS, OP_PART_RAGDOLLS, NUMBER_OF_OP_PARTS };

static boolean op_part_on(int part)
{
	static char const *const variables[NUMBER_OF_OP_PARTS] = { "HALO_H3_OBJPHYS_DAMAGE", "HALO_H3_OBJPHYS_CONTACTS",
		"HALO_H3_OBJPHYS_CORPSES", "HALO_H3_OBJPHYS_ITEMS", "HALO_H3_OBJPHYS_RAGDOLLS" };
	static signed char state[NUMBER_OF_OP_PARTS] = { -1, -1, -1, -1, -1 };

	if (state[part] < 0)
	{
		char const *value = getenv(variables[part]);

		state[part] = !(value && !atoi(value));
	}
	return state[part];
}
#define op_part(variable) op_part_on(OP_PART_##variable)

/* whether this machine follows a host's crates: a network game's client. It steps none; the host's messages place them
(h3_objphys_network_host_tick) */
static boolean op_networked(void)
{
	return network_game_distributed_client() || game_connection() == _game_connection_network_client;
}

/* the crates' parts on: a Halo 3 level, on the machine that runs the game */
static boolean op_crates_on(void)
{
	return op_on() && !op_networked();
}

/* a level surface's friction is its global material's: beach 0.85, sand 0.80, concrete 0.85, stone 0.85, thick
metal 0.80, thin metal 0.85, glass and electronics 0.60, snow 0.75, ice 0.05; any other 0.85 (inferred: the common value) */
float h3_objphys_material_friction(char const *material)
{
	static struct { char const *name; float friction; } const materials[] =
	{
		{ "ice", 0.05f }, { "glass", 0.60f }, { "elec", 0.60f }, { "snow", 0.75f }, { "beach", 0.85f }, { "sand", 0.80f },
		{ "concrete", 0.85f }, { "stone", 0.85f }, { "thick", 0.80f }, { "thin", 0.85f },
	};
	size_t k;

	for (k = 0; material && k < sizeof(materials) / sizeof(materials[0]); k++)
	{
		if (strstr(material, materials[k].name))
			return materials[k].friction;
	}
	return 0.85f;
}

/* the friction of a contact's surface: the level's material (the maker's mark on the structure's collision material),
another crate's own, any other object 0.85 (inferred) */
static real op_surface_friction(struct collision_result const *hit)
{
	if (hit->type == _collision_result_structure && hit->material_index >= 0)
	{
		struct structure_bsp *bsp = global_structure_bsp_get();

		if (bsp && hit->material_index < bsp->collision_materials.count)
		{
			word mark = TAG_BLOCK_GET_ELEMENT(&bsp->collision_materials, hit->material_index, struct structure_collision_material)->pad;

			if (mark & 0x8000)
				return (real)(mark & 0x7FFF) / 1000.0f;
		}
	}
	return 0.85f;
}

/* ---------- kinds (the maker's) */

static struct h3_objphys_kind_data op_kinds[OP_KINDS_MOST];
static long op_kind_count;

static char op_kinds_level[64];
/* (a dedicated server's kept level brings its kinds back: h2_make_state.h) */
H2_MAKE_STATE(op_kinds);
H2_MAKE_STATE(op_kind_count);
H2_MAKE_STATE(op_kinds_level);

/* (a level's parts are made one after another, each its own tags: the kinds are kept for the whole level - one kind of
each Halo 3 object - and let go only when another level is made) */
void h3_objphys_kinds_clear(char const *level)
{
	if (!level || strcmp(level, op_kinds_level))
	{
		snprintf(op_kinds_level, sizeof(op_kinds_level), "%s", level ? level : "");
		__atomic_store_n(&op_kind_count, 0, __ATOMIC_RELEASE);
	}
}

int h3_objphys_kind_add(struct h3_objphys_kind_data const *kind)
{
	long k;
	struct h3_objphys_kind_data *made;

	for (k = 0; k < op_kind_count && (op_kinds[k].object_tag != kind->object_tag || strcmp(op_kinds[k].source, kind->source)); k++)
		;
	if (k >= OP_KINDS_MOST)
		return -1;
	if (k < op_kind_count)
		return (int)k;
	made = &op_kinds[k];
	*made = *kind;
	/* (inertia from the shape where the tag's is not usable) */
	{
		int c;
		real m = made->mass, x, y, z;

		if (made->shape != H3_OBJPHYS_SHAPE_SPHERE && made->shape != H3_OBJPHYS_SHAPE_CAPSULE)
			x = 2.0f * made->half[0], y = 2.0f * made->half[1], z = 2.0f * made->half[2];
		else
		{
			real r = made->radius, l = sqrtf((made->b[0] - made->a[0]) * (made->b[0] - made->a[0]) +
				(made->b[1] - made->a[1]) * (made->b[1] - made->a[1]) + (made->b[2] - made->a[2]) * (made->b[2] - made->a[2]));

			x = y = z = 2.0f * r;
			x += l; /* (about right for a pill along any axis) */
		}
		for (c = 0; c < 3; c++)
		{
			real shape = c == 0 ? m * (y * y + z * z) / 12.0f : c == 1 ? m * (x * x + z * z) / 12.0f : m * (x * x + y * y) / 12.0f;

			if (!(made->inertia[c] > 1e-6f && made->inertia[c] < 1e7f))
				made->inertia[c] = shape > 1e-6f ? shape : 1.0f;
		}
	}
	if (!(made->friction > 0.0f && made->friction <= 2.0f))
		made->friction = 0.8f;
	if (!(made->angular_damping >= 0.0f && made->angular_damping < 20.0f))
		made->angular_damping = 0.05f;
	if (!(made->linear_damping >= 0.0f && made->linear_damping < 20.0f))
		made->linear_damping = 0.0f;
	/* (published last: a game reading the table while a part is made sees the kind whole or not at all) */
	__atomic_store_n(&op_kind_count, k + 1, __ATOMIC_RELEASE);
	return (int)k;
}

/* ---------- awake bodies */

struct op_body
{
	long object_index;
	short kind;
	short still_ticks;
	long awake_ticks;
	real v[3];     /* the centre of mass's velocity, wu/s */
	real w[3];     /* spin, rad/s, about the world's axes */
	boolean supported;
	boolean touched;  /* (any contact the last update; a new body counts as touching) */
};

static struct
{
	unsigned long generation, scenario_generation;
	long last_tick;
	short count;
	/* (bodies being stepped - a wake past the table's room refused, not made by evicting one) */
	boolean stepping;
	struct op_body bodies[OP_AWAKE_MOST];
	/* (tests: the traced object, NONE none; all: every awake one) */
	long trace;
	boolean trace_all;
	long selected;
	/* (counts for the logs) */
	long woken, slept, steps;
	/* (the network, the host's: every crate ever moved - its object, and the ticks since it came to rest, NONE awake) */
	short moved_count;
	struct { long object_index; long rest_ticks; } moved[OP_NET_MOVED_MOST];
	long sent;
} op = { .generation = ~0UL, .scenario_generation = ~0UL, .last_tick = -1, .count = 0, .trace = NONE, .selected = NONE };

static void op_forget(void)
{
	op.count = 0;
	op.moved_count = 0;
}

/* (the network) a crate moved or come to rest: noted for the host's messages */
static void op_net_note(long object_index, boolean at_rest)
{
	short k;

	for (k = 0; k < op.moved_count && op.moved[k].object_index != object_index; k++)
		;
	if (k == op.moved_count)
	{
		if (op.moved_count >= OP_NET_MOVED_MOST)
			return;
		op.moved[op.moved_count++].object_index = object_index;
	}
	op.moved[k].rest_ticks = at_rest ? 0 : NONE;
}

static short op_kind_of(long definition_index);
static struct op_body *op_wake(long object_index, short kind, char const *why);

/* a revert, a structure BSP put in (a level made in parts bumps the map's generation) or a new map: the awake table
forgotten, then every crate whose object still carries a velocity - an awake one's, written each update and zeroed
when it sleeps; a revert restores it with the object - woken again from it, in the objects' order */
static void op_check(void)
{
	extern unsigned long halo_map_generation, halo_scenario_generation;
	long tick = (long)game_time_get();

	if (op.generation != halo_map_generation || op.scenario_generation != halo_scenario_generation || tick < op.last_tick)
	{
		struct object_iterator iterator;
		struct object_datum *object;
		long woken = 0, before = op.count;
		char const *why = op.scenario_generation != halo_scenario_generation ? "a new level" :
			op.generation != halo_map_generation ? "a structure BSP put in" : "time went back";

		op_forget();
		op.generation = halo_map_generation;
		op.scenario_generation = halo_scenario_generation;
		op.last_tick = tick;
		object_iterator_new(&iterator, _object_mask_scenery, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			short kind;
			struct op_body *body;

			if ((object->object.translational_velocity.i == 0.0f && object->object.translational_velocity.j == 0.0f &&
				object->object.translational_velocity.k == 0.0f && object->object.angular_velocity.i == 0.0f &&
				object->object.angular_velocity.j == 0.0f && object->object.angular_velocity.k == 0.0f) ||
				object->object.parent_object_index != NONE || (kind = op_kind_of(object->definition_index)) == NONE)
			{
				continue;
			}
			body = op_wake(iterator.index, kind, why);
			if (!body)
				continue;
			body->v[0] = object->object.translational_velocity.i * TICKS_PER_SECOND;
			body->v[1] = object->object.translational_velocity.j * TICKS_PER_SECOND;
			body->v[2] = object->object.translational_velocity.k * TICKS_PER_SECOND;
			body->w[0] = object->object.angular_velocity.i * TICKS_PER_SECOND;
			body->w[1] = object->object.angular_velocity.j * TICKS_PER_SECOND;
			body->w[2] = object->object.angular_velocity.k * TICKS_PER_SECOND;
			woken++;
		}
		if ((before || woken) && op_log())
			platform_log("h3 objphys %ld: %ld awake bodies forgotten (%s), %ld woken again from their objects' velocities", tick, before,
				why, woken);
	}
	op.last_tick = tick;
}

typedef char op_mark_offset_assert[offsetof(struct object_definition, object.unused1) == H3_OBJPHYS_TAG_MARK_OFFSET ? 1 : -1];

/* the crate kind of a definition, NONE none: the maker marks each crate kind's scenery tag (h3_objphys_make.inc, its
object definition's unused words at 0xB0: H3_OBJPHYS_TAG_MAGIC, then the kind) */
static short op_kind_of(long definition_index)
{
	struct object_definition const *definition;
	unsigned long const *words;

	if (definition_index == NONE)
		return NONE;
	definition = object_definition_get(definition_index);
	words = (unsigned long const *)definition->object.unused1;
	if (words[0] != H3_OBJPHYS_TAG_MAGIC || words[1] >= (unsigned long)__atomic_load_n(&op_kind_count, __ATOMIC_ACQUIRE))
		return NONE;
	return (short)words[1];
}

/* an object's crate kind (a scenery object of a crate kind, not attached), NONE none */
static short op_object_kind(long object_index, struct object_datum **out)
{
	struct object_datum *object = object_try_and_get(object_index);

	if (out)
		*out = object;
	if (!object || object->object.type != _object_type_scenery || object->object.parent_object_index != NONE)
		return NONE;
	return op_kind_of(object->definition_index);
}

static struct op_body *op_body_find(long object_index)
{
	short k;

	for (k = 0; k < op.count; k++)
	{
		if (op.bodies[k].object_index == object_index)
			return &op.bodies[k];
	}
	return NULL;
}

/* ---------- small maths (floats; sqrt/sin/cos of the C library, as the engine's units use) */

static void v_cross(real const a[3], real const b[3], real out[3])
{
	real x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];

	out[0] = x, out[1] = y, out[2] = z;
}

static real v_dot(real const a[3], real const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static real v_length(real const a[3])
{
	return sqrtf(v_dot(a, a));
}

/* the object's frame: rows forward, left, up (object space -> world: x f + y l + z u) */
static void op_frame(struct object_datum const *object, real r[9])
{
	real f[3] = { object->object.forward.i, object->object.forward.j, object->object.forward.k };
	real u[3] = { object->object.up.i, object->object.up.j, object->object.up.k };
	real l[3];

	v_cross(u, f, l);
	r[0] = f[0], r[1] = f[1], r[2] = f[2];
	r[3] = l[0], r[4] = l[1], r[5] = l[2];
	r[6] = u[0], r[7] = u[1], r[8] = u[2];
}

static void op_to_world(real const r[9], real const o[3], real out[3])
{
	real x = r[0] * o[0] + r[3] * o[1] + r[6] * o[2];
	real y = r[1] * o[0] + r[4] * o[1] + r[7] * o[2];
	real z = r[2] * o[0] + r[5] * o[1] + r[8] * o[2];

	out[0] = x, out[1] = y, out[2] = z;
}

static void op_to_object(real const r[9], real const w[3], real out[3])
{
	real x = r[0] * w[0] + r[1] * w[1] + r[2] * w[2];
	real y = r[3] * w[0] + r[4] * w[1] + r[5] * w[2];
	real z = r[6] * w[0] + r[7] * w[1] + r[8] * w[2];

	out[0] = x, out[1] = y, out[2] = z;
}

/* the world inverse inertia times a vector: R diag(1/I) R^T */
static void op_inverse_inertia(struct h3_objphys_kind_data const *kind, real const r[9], real const in[3], real out[3])
{
	real o[3];

	op_to_object(r, in, o);
	o[0] /= kind->inertia[0], o[1] /= kind->inertia[1], o[2] /= kind->inertia[2];
	op_to_world(r, o, out);
}

/* the centre of mass in the world */
static void op_centre(struct object_datum const *object, struct h3_objphys_kind_data const *kind, real const r[9], real c[3])
{
	real s = object->object.scale > 0.0f ? object->object.scale : 1.0f, o[3] = { kind->centre[0] * s, kind->centre[1] * s, kind->centre[2] * s };

	op_to_world(r, o, c);
	c[0] += object->object.position.x, c[1] += object->object.position.y, c[2] += object->object.position.z;
}

/* the body's contact points in the world (a box's corners; a sphere's or a capsule's ends' points along the world's axes and
diagonals: the point that meets a floor or a wall is where it should be whatever the turn) */
static int op_points(struct object_datum const *object, struct h3_objphys_kind_data const *kind, real const r[9], real points[][3])
{
	real s = object->object.scale > 0.0f ? object->object.scale : 1.0f;
	real origin[3] = { object->object.position.x, object->object.position.y, object->object.position.z };
	int n = 0, k, c;

	if (kind->shape == H3_OBJPHYS_SHAPE_MULTIBOX)
	{
		int b;

		for (b = 0; b < kind->box_count && b < H3_OBJPHYS_BOXES_MOST; b++)
		{
			for (k = 0; k < 8 && n < OP_POINTS_MOST; k++)
			{
				real o[3], x = k & 1 ? kind->boxes_half[b][0] : -kind->boxes_half[b][0], y = k & 2 ? kind->boxes_half[b][1] : -kind->boxes_half[b][1];
				real z = k & 4 ? kind->boxes_half[b][2] : -kind->boxes_half[b][2];

				for (c = 0; c < 3; c++)
					o[c] = s * (kind->boxes_centre[b][c] + kind->boxes_axes[b][c] * x + kind->boxes_axes[b][3 + c] * y + kind->boxes_axes[b][6 + c] * z);
				op_to_world(r, o, points[n]);
				for (c = 0; c < 3; c++)
					points[n][c] += origin[c];
				n++;
			}
		}
	}
	else if (kind->shape == H3_OBJPHYS_SHAPE_CYLINDER)
	{
		/* (two rings of 8 about the axis: it rolls on them) */
		int ax = kind->cylinder_axis, u = (ax + 1) % 3, w = (ax + 2) % 3;

		for (k = 0; k < 16; k++)
		{
			real local[3], o[3], angle = (real)(k % 8) * (6.2831853f / 8.0f), rr = k < 8 ? kind->r0 : kind->r1;

			local[ax] = k < 8 ? -kind->half[ax] : kind->half[ax];
			local[u] = rr * cosf(angle);
			local[w] = rr * sinf(angle);
			for (c = 0; c < 3; c++)
				o[c] = s * (kind->box_centre[c] + local[c]);
			op_to_world(r, o, points[n]);
			for (c = 0; c < 3; c++)
				points[n][c] += origin[c];
			n++;
		}
	}
	else if (kind->shape == H3_OBJPHYS_SHAPE_BOX)
	{
		for (k = 0; k < 8; k++)
		{
			real o[3], x = k & 1 ? kind->half[0] : -kind->half[0], y = k & 2 ? kind->half[1] : -kind->half[1], z = k & 4 ? kind->half[2] : -kind->half[2];

			for (c = 0; c < 3; c++)
				o[c] = s * (kind->box_centre[c] + kind->box_axes[c] * x + kind->box_axes[3 + c] * y + kind->box_axes[6 + c] * z);
			op_to_world(r, o, points[n]);
			for (c = 0; c < 3; c++)
				points[n][c] += origin[c];
			n++;
		}
	}
	else
	{
		static real const ways[14][3] =
		{
			{ 0, 0, -1 }, { 0, 0, 1 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 },
			{ 0.577f, 0.577f, -0.577f }, { -0.577f, 0.577f, -0.577f }, { 0.577f, -0.577f, -0.577f }, { -0.577f, -0.577f, -0.577f },
			{ 0.577f, 0.577f, 0.577f }, { -0.577f, 0.577f, 0.577f }, { 0.577f, -0.577f, 0.577f }, { -0.577f, -0.577f, 0.577f },
		};
		int ends = kind->shape == H3_OBJPHYS_SHAPE_CAPSULE ? 2 : 1, e;

		for (e = 0; e < ends; e++)
		{
			real centre[3], o[3];

			for (c = 0; c < 3; c++)
				o[c] = s * (e ? kind->b[c] : kind->a[c]);
			op_to_world(r, o, centre);
			for (k = 0; k < 14 && n < OP_POINTS_MOST; k++, n++)
			{
				for (c = 0; c < 3; c++)
					points[n][c] = origin[c] + centre[c] + ways[k][c] * kind->radius * s;
			}
		}
	}
	return n;
}

/* ---------- waking, pushing */

static struct op_body *op_wake(long object_index, short kind, char const *why)
{
	struct op_body *body = op_body_find(object_index);
	short k;

	if (body)
	{
		body->still_ticks = 0;
		return body;
	}
	/* (a crate with no level under it - one of a structure BSP not loaded, a level made in parts - stays where it is: woken
	it would fall out of the world) */
	{
		struct object_datum *object = object_try_and_get(object_index);
		real_vector3d down = { 0.0f, 0.0f, -20.0f };
		struct collision_result hit;

		if (!object || !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
			&object->object.bounding_sphere_center, &down, object_index, &hit))
		{
			if (op_log() || op.trace == object_index || op.trace_all)
				platform_log("h3 objphys %ld: %08lx %s not woken (%s): no level under it", (long)game_time_get(), (unsigned long)object_index,
					op_kinds[kind].source, why);
			return NULL;
		}
	}
	if (op.count >= OP_AWAKE_MOST && op.stepping)
	{
		static boolean logged;

		if (!logged)
			platform_log("h3 objphys %ld: %d bodies awake: a crate met during a step not woken (the table is full)", (long)game_time_get(),
				(int)op.count);
		logged = TRUE;
		return NULL;
	}
	if (op.count >= OP_AWAKE_MOST)
	{
		/* (full: the stillest put to sleep for it) */
		short best = NONE;

		for (k = 0; k < op.count; k++)
		{
			if (best == NONE || op.bodies[k].still_ticks > op.bodies[best].still_ticks)
				best = k;
		}
		if (best == NONE)
			return NULL;
		{
			struct object_datum *other = object_try_and_get(op.bodies[best].object_index);

			if (other)
			{
				other->object.translational_velocity.i = other->object.translational_velocity.j = other->object.translational_velocity.k = 0.0f;
				other->object.angular_velocity.i = other->object.angular_velocity.j = other->object.angular_velocity.k = 0.0f;
			}
		}
		op_net_note(op.bodies[best].object_index, TRUE);
		for (k = best; k + 1 < op.count; k++)
			op.bodies[k] = op.bodies[k + 1];
		op.count--;
	}
	body = &op.bodies[op.count++];
	memset(body, 0, sizeof(*body));
	body->object_index = object_index;
	body->kind = kind;
	body->touched = TRUE;
	op.woken++;
	op_net_note(object_index, FALSE);
	if (op_log() || op.trace == object_index || op.trace_all)
		platform_log("h3 objphys %ld: %08lx %s woken (%s)", (long)game_time_get(), (unsigned long)object_index, op_kinds[kind].source, why);
	return body;
}

/* an impulse of mass x dv (dv wu/s, world) at a world point: the body woken */
static void op_push_at(long object_index, short kind, real const dv[3], real const at[3], char const *why)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct h3_objphys_kind_data const *d = &op_kinds[kind];
	struct op_body *body;
	real r9[9], c[3], arm[3], torque[3], dw[3];
	int k;

	if (!object || !(body = op_wake(object_index, kind, why)))
		return;
	op_frame(object, r9);
	op_centre(object, d, r9, c);
	for (k = 0; k < 3; k++)
	{
		body->v[k] += dv[k];
		arm[k] = at ? at[k] - c[k] : 0.0f;
	}
	/* (the push at the aim point with the tag's inertia - L = r x (m dv), dw = I^-1 L - crate_packing tumbles and
	hops at ~21 rad/s as retail's; for heavier bodies the spin capped at 2 rad/s per wu/s of push (the written
	recommendation, inferred; "over 100 mass" read as over OP_SPIN_CAP_MASS so crate_packing's 104-mass body, measured
	uncapped, keeps its tumble)) */
	v_cross(arm, dv, torque);
	for (k = 0; k < 3; k++)
		torque[k] *= d->mass;
	op_inverse_inertia(d, r9, torque, dw);
	{
		/* (lighter bodies capped too, at crate_packing's measured 20.7 rad/s for 2.7 wu/s - 7.7 per wu/s: the lever rule spun a
		50-mass cone at 1200 rad/s, and its ground contact turned that into twice its push; inferred) */
		real most = (d->mass > OP_SPIN_CAP_MASS ? OP_SPIN_PER_PUSH : OP_SPIN_PER_PUSH_LIGHT) * v_length(dv), spin = v_length(dw);

		if (spin > most && spin > 0.0f)
		{
			for (k = 0; k < 3; k++)
				dw[k] *= most / spin;
		}
	}
	for (k = 0; k < 3; k++)
		body->w[k] += dw[k];
	body->still_ticks = 0;
	if (op_log() || op.trace == object_index || op.trace_all)
		platform_log("h3 objphys %ld: %08lx %s pushed (%s): dv %.3f %.3f %.3f (%.3f wu/s) dw %.2f %.2f %.2f -> v %.3f %.3f %.3f w %.2f %.2f %.2f",
			(long)game_time_get(), (unsigned long)object_index, d->source, why, dv[0], dv[1], dv[2], v_length(dv), dw[0], dw[1], dw[2],
			body->v[0], body->v[1], body->v[2], body->w[0], body->w[1], body->w[2]);
}

/* where the line from p along dir (unit) first meets the body: TRUE and the point; FALSE: it misses */
static boolean op_line_hits(struct object_datum const *object, struct h3_objphys_kind_data const *d, real const p[3], real const dir[3],
	real at[3], real *distance)
{
	real r9[9], s = object->object.scale > 0.0f ? object->object.scale : 1.0f;
	real origin[3] = { object->object.position.x, object->object.position.y, object->object.position.z };
	int c;

	op_frame(object, r9);
	if (d->shape == H3_OBJPHYS_SHAPE_BOX || d->shape == H3_OBJPHYS_SHAPE_CYLINDER || d->shape == H3_OBJPHYS_SHAPE_MULTIBOX)
	{
		/* (slabs, in the box's frame) */
		real po[3], dob[3], pb[3], db[3], lo = -1e9f, hi = 1e9f, rel[3];

		for (c = 0; c < 3; c++)
			rel[c] = p[c] - origin[c];
		op_to_object(r9, rel, po);
		op_to_object(r9, dir, dob);
		for (c = 0; c < 3; c++)
			po[c] = po[c] / s - d->box_centre[c];
		for (c = 0; c < 3; c++)
		{
			pb[c] = d->box_axes[3 * c] * po[0] + d->box_axes[3 * c + 1] * po[1] + d->box_axes[3 * c + 2] * po[2];
			db[c] = d->box_axes[3 * c] * dob[0] + d->box_axes[3 * c + 1] * dob[1] + d->box_axes[3 * c + 2] * dob[2];
		}
		for (c = 0; c < 3; c++)
		{
			if (fabsf(db[c]) < 1e-7f)
			{
				if (pb[c] < -d->half[c] || pb[c] > d->half[c])
					return FALSE;
			}
			else
			{
				real t1 = (-d->half[c] - pb[c]) / db[c], t2 = (d->half[c] - pb[c]) / db[c];

				if (t1 > t2)
				{
					real t = t1;

					t1 = t2, t2 = t;
				}
				lo = MAX(lo, t1), hi = MIN(hi, t2);
			}
		}
		if (lo > hi || hi < 0.0f)
			return FALSE;
		lo = MAX(lo, 0.0f) * s;
		for (c = 0; c < 3; c++)
			at[c] = p[c] + dir[c] * lo;
		*distance = lo;
		return TRUE;
	}
	else
	{
		/* (the nearest point of the segment to the line, then the sphere there) */
		real a[3], b[3], o[3], best = 1e9f, t;
		int k;
		boolean found = FALSE;

		for (c = 0; c < 3; c++)
			o[c] = s * d->a[c];
		op_to_world(r9, o, a);
		for (c = 0; c < 3; c++)
			o[c] = s * d->b[c];
		op_to_world(r9, o, b);
		for (k = 0; k <= 8; k++)
		{
			real centre[3], m[3], along, closest, rr = d->radius * s;

			for (c = 0; c < 3; c++)
				centre[c] = origin[c] + a[c] + (b[c] - a[c]) * (real)k / 8.0f, m[c] = centre[c] - p[c];
			along = v_dot(m, dir);
			closest = v_dot(m, m) - along * along;
			if (closest > rr * rr)
				continue;
			t = along - sqrtf(MAX(0.0f, rr * rr - closest));
			if (t < best)
				best = t, found = TRUE;
			if (d->shape == H3_OBJPHYS_SHAPE_SPHERE)
				break;
		}
		if (!found || best < -2.0f * d->radius * s)
			return FALSE;
		best = MAX(best, 0.0f);
		for (c = 0; c < 3; c++)
			at[c] = p[c] + dir[c] * best;
		*distance = best;
		return TRUE;
	}
}

/* the distance from a point to the body's surface (0 inside) */
static real op_surface_distance(struct object_datum const *object, struct h3_objphys_kind_data const *d, real const p[3])
{
	real r9[9], s = object->object.scale > 0.0f ? object->object.scale : 1.0f;
	real origin[3] = { object->object.position.x, object->object.position.y, object->object.position.z };
	real rel[3], po[3];
	int c;

	op_frame(object, r9);
	for (c = 0; c < 3; c++)
		rel[c] = p[c] - origin[c];
	op_to_object(r9, rel, po);
	for (c = 0; c < 3; c++)
		po[c] /= s;
	if (d->shape == H3_OBJPHYS_SHAPE_BOX || d->shape == H3_OBJPHYS_SHAPE_CYLINDER || d->shape == H3_OBJPHYS_SHAPE_MULTIBOX)
	{
		real pb[3], out = 0.0f;

		for (c = 0; c < 3; c++)
			po[c] -= d->box_centre[c];
		for (c = 0; c < 3; c++)
		{
			real e;

			pb[c] = d->box_axes[3 * c] * po[0] + d->box_axes[3 * c + 1] * po[1] + d->box_axes[3 * c + 2] * po[2];
			e = fabsf(pb[c]) - d->half[c];
			if (e > 0.0f)
				out += e * e;
		}
		return sqrtf(out) * s;
	}
	else
	{
		real ab[3], ap[3], t, l2, q[3];

		for (c = 0; c < 3; c++)
			ab[c] = d->b[c] - d->a[c], ap[c] = po[c] - d->a[c];
		l2 = v_dot(ab, ab);
		t = l2 > 1e-8f ? PIN(v_dot(ap, ab) / l2, 0.0f, 1.0f) : 0.0f;
		for (c = 0; c < 3; c++)
			q[c] = ap[c] - ab[c] * t;
		return MAX(0.0f, v_length(q) - d->radius) * s;
	}
}

/* the point of the body nearest p (p itself inside) */
static void op_nearest_point(struct object_datum const *object, struct h3_objphys_kind_data const *d, real const p[3], real out[3])
{
	real r9[9], s = object->object.scale > 0.0f ? object->object.scale : 1.0f;
	real origin[3] = { object->object.position.x, object->object.position.y, object->object.position.z };
	real rel[3], po[3], q[3];
	int c;

	op_frame(object, r9);
	for (c = 0; c < 3; c++)
		rel[c] = p[c] - origin[c];
	op_to_object(r9, rel, po);
	for (c = 0; c < 3; c++)
		po[c] /= s;
	if (d->shape == H3_OBJPHYS_SHAPE_BOX || d->shape == H3_OBJPHYS_SHAPE_CYLINDER || d->shape == H3_OBJPHYS_SHAPE_MULTIBOX)
	{
		real pb[3];

		for (c = 0; c < 3; c++)
			po[c] -= d->box_centre[c];
		for (c = 0; c < 3; c++)
			pb[c] = PIN(d->box_axes[3 * c] * po[0] + d->box_axes[3 * c + 1] * po[1] + d->box_axes[3 * c + 2] * po[2], -d->half[c], d->half[c]);
		for (c = 0; c < 3; c++)
			q[c] = d->box_centre[c] + d->box_axes[c] * pb[0] + d->box_axes[3 + c] * pb[1] + d->box_axes[6 + c] * pb[2];
	}
	else
	{
		real ab[3], ap[3], t, l2, m[3], ml;

		for (c = 0; c < 3; c++)
			ab[c] = d->b[c] - d->a[c], ap[c] = po[c] - d->a[c];
		l2 = v_dot(ab, ab);
		t = l2 > 1e-8f ? PIN(v_dot(ap, ab) / l2, 0.0f, 1.0f) : 0.0f;
		for (c = 0; c < 3; c++)
			m[c] = po[c] - (d->a[c] + ab[c] * t);
		ml = v_length(m);
		for (c = 0; c < 3; c++)
			q[c] = d->a[c] + ab[c] * t + (ml > d->radius ? m[c] * d->radius / ml : m[c]);
	}
	for (c = 0; c < 3; c++)
		q[c] *= s;
	op_to_world(r9, q, out);
	for (c = 0; c < 3; c++)
		out[c] += origin[c];
}

/* an object query come back full - instanced geometry and plants are scenery too: logged once */
static void op_list_full(short count, int most, char const *what)
{
	static boolean logged;

	if (count >= most && !logged)
	{
		platform_log("h3 objphys %ld: %s's object list full (%d): a crate past them not reached", (long)game_time_get(), what, most);
		logged = TRUE;
	}
}

/* a blast's aim: the Halo 3 object's bounding centre (its bounding offset, turned and scaled with it), 0.25 wu above */
static void op_aim(struct object_datum const *object, struct h3_objphys_kind_data const *d, real aim[3])
{
	real r9[9], s = object->object.scale > 0.0f ? object->object.scale : 1.0f, o[3];

	op_frame(object, r9);
	o[0] = d->bounding_offset[0] * s, o[1] = d->bounding_offset[1] * s, o[2] = d->bounding_offset[2] * s;
	op_to_world(r9, o, aim);
	aim[0] += object->object.position.x;
	aim[1] += object->object.position.y;
	aim[2] += object->object.position.z + OP_AIM_ABOVE;
}

/* whether the level stops a blast along line: the structure, and scenery that is the level's (its instanced
geometry, fixed scenery); a crate, a Forge block or other crate-block object, a machine, a vehicle are passed through (the
line is tested again past them, at most 4 times) */
static boolean op_level_between(real_point3d const *from, real_vector3d const *line, long ignore, struct collision_result *hit)
{
	real_point3d start = *from;
	real_vector3d rest = *line;
	long skip = ignore;
	int tries;

	for (tries = 0; tries < 4; tries++)
	{
		struct object_datum *object;
		unsigned long const *words;

		if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit),
			&start, &rest, skip, hit) || hit->t >= 0.98f)
		{
			return FALSE;
		}
		if (hit->type != _collision_result_object || !(object = object_try_and_get(hit->object_index)))
			return TRUE;
		words = (unsigned long const *)object_definition_get(object->definition_index)->object.unused1;
		if (words[0] != H3_OBJPHYS_TAG_MAGIC && words[0] != H3_OBJPHYS_TAG_FIXED_MAGIC)
			return TRUE;
		/* (past it) */
		start = hit->point;
		start.x += rest.i * 0.01f, start.y += rest.j * 0.01f, start.z += rest.k * 0.01f;
		scale_vector3d(&rest, MAX(0.0f, 1.0f - hit->t - 0.01f), &rest);
		skip = hit->object_index;
	}
	return FALSE;
}

/* ---------- the area of effect (damage.c, after it has damaged what is in reach) */

void h3_objphys_area(struct damage_data const *damage)
{
	struct damage_effect_definition const *effect;
	long objects[OP_OBJECTS_NEAR_MOST];
	short count, k;
	real cutoff, acceleration;

	if (!op_crates_on() || damage->definition_index == NONE || !op_part(DAMAGE))
		return;
	op_check();
	if (!op_kind_count)
		return;
	effect = damage_effect_definition_get(damage->definition_index);
	/* (the Boom skull's doubled radius, as the engine's own area of effect) */
	cutoff = effect->cutoff_radius * mcc_skulls_blast_scale();
	acceleration = effect->damage.instantaneous_acceleration;
	if (cutoff <= 0.0f || acceleration <= 0.0f)
		return;
	/* (the crates in reach of the outer radius, measured from their bodies: 2 wu more for the bounding spheres) */
	count = objects_in_sphere(0, _object_mask_scenery, &damage->location, &damage->epicenter, cutoff + 2.0f, objects, NUMBEROF(objects));
	op_list_full(count, NUMBEROF(objects), "a blast");
	if (op_log() >= 2)
		platform_log("h3 objphys %ld: %s at %.2f %.2f %.2f (cluster %d): %d scenery objects in reach", (long)game_time_get(),
			tag_get_name(damage->definition_index), damage->epicenter.x, damage->epicenter.y, damage->epicenter.z,
			(int)damage->location.cluster_index, (int)count);
	for (k = 0; k < count; k++)
	{
		struct object_datum *object;
		short kind = op_object_kind(objects[k], &object);
		struct h3_objphys_kind_data const *d;
		real e[3] = { damage->epicenter.x, damage->epicenter.y, damage->epicenter.z }, aim[3], dir[3], at[3], dv[3], gap, length, along;
		struct collision_result hit;
		real_vector3d line;
		int c;

		if (kind == NONE)
			continue;
		d = &op_kinds[kind];
		if (d->acceleration_scale <= 0.0f)
			continue;
		gap = op_surface_distance(object, d, e);
		if (gap > cutoff)
			continue;
		/* (toward a point 0.25 wu above the bounding centre - the Halo 3 object's own) */
		op_aim(object, d, aim);
		for (c = 0; c < 3; c++)
			dir[c] = aim[c] - e[c];
		length = v_length(dir);
		if (length < 1e-4f)
			dir[0] = dir[1] = 0.0f, dir[2] = 1.0f, length = 1.0f;
		else
			dir[0] /= length, dir[1] /= length, dir[2] /= length;
		/* (where the line meets the body; from inside, the aim point itself) */
		if (gap <= 0.0f || !op_line_hits(object, d, e, dir, at, &along))
		{
			for (c = 0; c < 3; c++)
				at[c] = aim[c];
			along = 0.0f;
		}
		/* (obstruction: only the level between the blast and the body's nearest point (its centre from inside) shuts it
		off - not Forge pieces, not other crates (scenery and machines treated alike); a blast centred in the
		ground pushes nothing (the line from it meets the ground's back face). The nearest-point line is a
		stand-in) */
		{
			real nearest[3];

			if (gap <= 0.0f)
				nearest[0] = object->object.bounding_sphere_center.x, nearest[1] = object->object.bounding_sphere_center.y,
					nearest[2] = object->object.bounding_sphere_center.z;
			else
				op_nearest_point(object, d, e, nearest);
			line.i = nearest[0] - e[0], line.j = nearest[1] - e[1], line.k = nearest[2] - e[2];
		}
		if (gap > 0.02f && op_level_between(&damage->epicenter, &line, objects[k], &hit))
		{
			if (op_log() || op.trace == objects[k] || op.trace_all)
				platform_log("h3 objphys %ld: %08lx %s: %s shut off by %s (%.2f of the way to %.3f %.3f %.3f)", (long)game_time_get(),
					(unsigned long)objects[k], d->source, tag_get_name(damage->definition_index),
					hit.type == _collision_result_object && object_try_and_get(hit.object_index) ?
					tag_get_name(object_get(hit.object_index)->definition_index) : "the level", hit.t,
					damage->epicenter.x + line.i, damage->epicenter.y + line.j, damage->epicenter.z + line.k);
			continue;
		}
		for (c = 0; c < 3; c++)
			dv[c] = dir[c] * acceleration * d->acceleration_scale;
		op_push_at(objects[k], kind, dv, at, tag_get_name(damage->definition_index));
	}
}

/* measured: the objective items - the flag and the bomb land dead and take no push; the oddball bounces and rolls
(the engine's own landing) and takes the full push. 0 neither, 1 flag/bomb, 2 oddball */
static int op_objective(long definition_index)
{
	char const *name = tag_get_name(definition_index);

	if (!name)
		return 0;
	if (strstr(name, "ball"))
		return 2;
	if (strstr(name, "flag") || strstr(name, "bomb"))
		return 1;
	return 0;
}

/* an item's own friction (its physics model's shapes': equipment 0.95, the energy sword 0.20, the SMG 0.85; other
weapons 0.80 - by name, inferred for the unlisted) */
static real op_item_friction(struct object_datum const *item)
{
	char const *name = tag_get_name(item->definition_index);

	if (item->object.type == _object_type_equipment)
		return 0.95f;
	if (name && strstr(name, "sword"))
		return 0.20f;
	if (name && strstr(name, "smg"))
		return 0.85f;
	return 0.80f;
}

/* item acceleration scales (the Halo 3 tags', by the made weapon's or equipment's name: the made tags carry the
kit stand-in's 2.0); NONE of these: the tag's own */
static real op_item_scale(long definition_index, real fallback)
{
	static struct { char const *name; real scale; } const items[] =
	{
		{ "assault_rifle", 1.0f }, { "battle_rifle", 1.0f }, { "carbine", 1.0f }, { "plasma_rifle", 1.0f }, { "energy_sword", 1.0f },
		{ "\\sword", 1.0f }, { "magnum", 1.25f }, { "needler", 1.25f }, { "plasma_pistol", 1.25f }, { "mauler", 1.25f },
		{ "smg", 1.9f }, { "sniper_rifle", 1.0f }, { "beam_rifle", 0.9f }, { "rocket_launcher", 0.8f }, { "missile_pod", 0.8f },
		{ "flamethrower", 0.8f }, { "plasma_cannon", 0.8f }, { "brute_shot", 0.8f }, { "fuel_rod", 0.8f }, { "gravity_hammer", 0.0f },
		{ "skull", 2.0f }, { "frag_grenade", 2.0f }, { "plasma_grenade", 2.0f }, { "spike_grenade", 2.0f }, { "claymore_grenade", 2.0f },
		{ "firebomb", 2.0f }, { "bubble_shield", 0.5f }, { "powerup", 0.5f }, { "rocket_ammo", 0.9f },
		{ "regenerator", 0.0f }, { "power_drain", 0.0f }, { "trip_mine", 0.0f }, { "gravity_lift", 0.0f }, { "radar_jammer", 0.0f },
		{ "flare", 0.0f }, { "deployable_cover", 0.0f }, { "invincibility", 0.0f }, { "invisibility", 0.0f },
	};
	char const *name = tag_get_name(definition_index);
	size_t k;

	for (k = 0; name && k < NUMBEROF(items); k++)
	{
		if (strstr(name, items[k].name))
			return items[k].scale;
	}
	return fallback;
}

/* ---------- damage on one object (damage.c's object_damage_aftermath, before the engine's push)

TRUE: the push is this file's (the engine's is not made); acceleration may be set (wu a tick) for the engine to add. */

boolean h3_objphys_damage(long object_index, struct damage_data const *damage, unsigned long being_damaged_flags,
	real_vector3d *acceleration)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct damage_effect_definition const *effect;
	boolean area;
	short kind;

	if (!object || !op_on() || damage->definition_index == NONE || !op_part(DAMAGE))
		return FALSE;
	op_check();
	effect = damage_effect_definition_get(damage->definition_index);
	area = TEST_FLAG(damage->flags, _damage_area_of_effect_bit) != 0;
	kind = op_object_kind(object_index, NULL);
	if (kind != NONE && op_networked())
		return FALSE;
	if (kind != NONE)
	{
		/* (a crate: an area effect's push is h3_objphys_area's; a round or a blow pushes along its direction at the point
		hit - the damage's origin where it lies at the body, else the centre ) */
		real dv[3], at[3], dir[3] = { damage->direction.i, damage->direction.j, damage->direction.k }, l;
		struct h3_objphys_kind_data const *d = &op_kinds[kind];
		int c;

		if (area || effect->damage.instantaneous_acceleration <= 0.0f || d->acceleration_scale <= 0.0f)
			return TRUE;
		/* (a melee swing misses props 0.5 wu tall or less - a melee effect by its name; inferred) */
		if (tag_get_name(damage->definition_index) && strstr(tag_get_name(damage->definition_index), "melee"))
		{
			real r9[9], points[OP_POINTS_MOST][3], low = 1e9f, high = -1e9f;
			int n2, q;

			op_frame(object, r9);
			n2 = op_points(object, d, r9, points);
			for (q = 0; q < n2; q++)
				low = MIN(low, points[q][2]), high = MAX(high, points[q][2]);
			if (high - low < 0.6f)
				return TRUE;
		}
		l = v_length(dir);
		if (l < 1e-4f)
			return TRUE;
		at[0] = damage->origin.x, at[1] = damage->origin.y, at[2] = damage->origin.z;
		if (op_surface_distance(object, d, at) > 0.3f)
		{
			at[0] = object->object.bounding_sphere_center.x, at[1] = object->object.bounding_sphere_center.y;
			at[2] = object->object.bounding_sphere_center.z;
		}
		for (c = 0; c < 3; c++)
			dv[c] = dir[c] / l * effect->damage.instantaneous_acceleration * d->acceleration_scale;
		op_push_at(object_index, kind, dv, at, tag_get_name(damage->definition_index));
		return TRUE;
	}
	if (object->object.type == _object_type_biped && TEST_FLAG(object->object.damage_flags, _object_dead_bit) && area &&
		op_part(CORPSES))
	{
		/* a blast on a corpse - the full rule (acceleration x the biped's scale, not the living half), aimed as a
		crate's (0.25 above the bounding centre: inferred, no corpse aim was measured); the killing blast - the living
		rule (h3_phys_blast_push's direction) plus a lift. biped_accelerate adds a dead body's whole push */
		real scale = object_definition_get(object->definition_index)->object.acceleration_scale;
		real a = effect->damage.instantaneous_acceleration;
		real_vector3d dir;
		real h;
		real h3_phys_biped_scale(long definition_index, real fallback);

		scale = h3_phys_biped_scale(object->definition_index, scale);
		dir.i = object->object.bounding_sphere_center.x - damage->epicenter.x;
		dir.j = object->object.bounding_sphere_center.y - damage->epicenter.y;
		dir.k = object->object.bounding_sphere_center.z + OP_AIM_ABOVE - damage->epicenter.z;
		if (TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit))
		{
			/* (the killing blast, thirteen of them in retail: the push a living unit gets, along the line from the blast to
			1.07 above the origin - 1.4 from a blast 1.5 away or more -: a frag half a unit off throws the body 1.2 wu/s up
			and 0.6 along, one 1.3 off 0.9 and 1.0. The disc's body falls from its middle, about 0.19 above where this
			engine's single point starts: the lift is raised to keep it up as long - 21 updates and 18 in those two.
			HALO_H3_BODY_THROW=0: 1.15 up whatever the blast, all of the push along the ground, down again in 16) */
			static int thrown = -1;
			real along = sqrtf(dir.i * dir.i + dir.j * dir.j), speed = 0.5f * scale * a, up = 1.15f;

			if (thrown < 0)
				thrown = !(getenv("HALO_H3_BODY_THROW") && !atoi(getenv("HALO_H3_BODY_THROW")));
			h = along;
			if (h > 1e-4f)
				dir.i /= h, dir.j /= h;
			else
				dir.i = 1.0f, dir.j = 0.0f;
			if (thrown)
			{
				real x = object->object.position.x - damage->epicenter.x, y = object->object.position.y - damage->epicenter.y;
				real across = sqrtf(x * x + y * y);
				real height = object->object.position.z + (across >= 1.5f ? 1.4f : across <= 0.75f ? 1.07f :
					1.07f + 0.33f * (across - 0.75f) / 0.75f) - damage->epicenter.z;
				real length = sqrtf(across * across + height * height);

				up = length > 1e-4f ? speed * height / length : speed;
				speed = length > 1e-4f ? speed * across / length : 0.0f;
				/* (4.2 wu/s2: a body's fall) */
				up = 0.5f * (up + sqrtf(up * up + 2.0f * 4.2f * 0.19f));
			}
			acceleration->i = dir.i * speed / TICKS_PER_SECOND;
			acceleration->j = dir.j * speed / TICKS_PER_SECOND;
			acceleration->k = up / TICKS_PER_SECOND;
		}
		else
		{
			/* (measured: a corpse's origin can lift - the full push along the line from the blast to its aim point,
			its upward part kept) */
			if (normalize3d(&dir) <= 0.0f)
				dir.i = dir.j = 0.0f, dir.k = 1.0f;
			scale_vector3d(&dir, scale * a / TICKS_PER_SECOND, acceleration);
		}
		if (op_log() || op.trace == object_index || op.trace_all)
			platform_log("h3 objphys %ld: %08lx corpse %s %s by %s: %.3f %.3f %.3f wu/s", (long)game_time_get(), (unsigned long)object_index,
				tag_get_name(object->definition_index),
				TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit) ? "killed and thrown" : "pushed",
				tag_get_name(damage->definition_index), acceleration->i * TICKS_PER_SECOND, acceleration->j * TICKS_PER_SECOND,
				acceleration->k * TICKS_PER_SECOND);
		return FALSE;
	}
	if ((object->object.type == _object_type_weapon || object->object.type == _object_type_equipment) && area &&
		object->object.parent_object_index == NONE && op_part(ITEMS))
	{
		/* a blast pushes an item on the ground by the full rule, along the ground - no lift; the flag and the bomb not
		at all (scale 0) */
		real scale = op_objective(object->definition_index) == 1 ? 0.0f :
			op_item_scale(object->definition_index, object_definition_get(object->definition_index)->object.acceleration_scale);
		real_vector3d dir;
		real h;

		dir.i = object->object.bounding_sphere_center.x - damage->epicenter.x;
		dir.j = object->object.bounding_sphere_center.y - damage->epicenter.y;
		h = sqrtf(dir.i * dir.i + dir.j * dir.j);
		if (h < 1e-4f)
			dir.i = 1.0f, dir.j = 0.0f, h = 1.0f;
		acceleration->i = dir.i / h * scale * effect->damage.instantaneous_acceleration / TICKS_PER_SECOND;
		acceleration->j = dir.j / h * scale * effect->damage.instantaneous_acceleration / TICKS_PER_SECOND;
		acceleration->k = 0.0f;
		if (op_log() || op.trace == object_index || op.trace_all)
			platform_log("h3 objphys %ld: %08lx item %s pushed by %s: %.3f wu/s along the ground", (long)game_time_get(),
				(unsigned long)object_index, tag_get_name(object->definition_index), tag_get_name(damage->definition_index),
				scale * effect->damage.instantaneous_acceleration);
		return FALSE;
	}
	return FALSE;
}

/* (damage.c, the dead-body / item cases: whether this file set the acceleration) */
boolean h3_objphys_owns_push(long object_index, unsigned long damage_flags)
{
	struct object_datum *object = object_try_and_get(object_index);

	if (!object || !op_on() || !TEST_FLAG(damage_flags, _damage_area_of_effect_bit))
		return FALSE;
	if (object->object.type == _object_type_biped)
		return TEST_FLAG(object->object.damage_flags, _object_dead_bit) && op_part(CORPSES) && op_part(DAMAGE);
	if (object->object.type == _object_type_weapon || object->object.type == _object_type_equipment)
		return object->object.parent_object_index == NONE && op_part(ITEMS) && op_part(DAMAGE);
	return FALSE;
}

/* ---------- contacts: walkers and vehicles */

/* the share of the walker's speed a crate of this mass is shoved at (measured: 54 -> 0.83 (a drum, rolling), 190 ->
0.96-1.16, 250 -> 0.67, 800 -> 0.10, 978 -> 0.045 of 2.25 - piecewise linear between them, a little ahead of the walker up
to 190 so he keeps walking; inferred) */
static real op_shove_share(real mass)
{
	static real const table[][2] = { { 0.0f, 1.05f }, { 190.0f, 1.1f }, { 250.0f, 0.67f }, { 800.0f, 0.10f }, { 978.0f, 0.045f } };
	int k;

	if (mass >= 978.0f)
		return 0.045f * 978.0f / mass;
	for (k = 1; k < (int)NUMBEROF(table); k++)
	{
		if (mass <= table[k][0])
			return table[k - 1][1] + (table[k][1] - table[k - 1][1]) * (mass - table[k - 1][0]) / (table[k][0] - table[k - 1][0]);
	}
	return 0.045f;
}

/* a walker or a vehicle at a crate: the crate given at least speed along way (a unit horizontal), at the point at */
static void op_shove(long object_index, short kind, real const way[3], real speed, real lift, real const at[3], char const *why)
{
	struct op_body *body = op_body_find(object_index);
	real now = body ? v_dot(body->v, way) : 0.0f, dv[3];
	int c;

	if (speed - now <= 0.02f)
		return;
	for (c = 0; c < 3; c++)
		dv[c] = way[c] * (speed - now);
	if (lift > 0.0f && (!body || body->v[2] < lift))
		dv[2] += lift - (body ? MAX(0.0f, body->v[2]) : 0.0f);
	op_push_at(object_index, kind, dv, at, why);
}

static void op_walkers(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)object;
		struct biped_datum *biped = (struct biped_datum *)object;
		long near_objects[OP_OBJECTS_NEAR_MOST];
		short count, k;
		real throttle, want[3], speed, walker[3], radius = 0.25f, height = 1.6f;

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.parent_object_index != NONE ||
			TEST_FLAG(biped->biped.flags, _biped_airborne_bit))
		{
			continue;
		}
		throttle = sqrtf(unit->unit.throttle.i * unit->unit.throttle.i + unit->unit.throttle.j * unit->unit.throttle.j);
		if (throttle < 0.1f)
			continue;
		{
			/* (the throttle is the unit's own: forward along its facing, then left) */
			real fi = unit->unit.desired_facing_vector.i, fj = unit->unit.desired_facing_vector.j, fl = sqrtf(fi * fi + fj * fj);

			if (fl < 1e-3f)
				fi = object->object.forward.i, fj = object->object.forward.j, fl = sqrtf(fi * fi + fj * fj);
			if (fl < 1e-3f)
				continue;
			fi /= fl, fj /= fl;
			want[0] = (fi * unit->unit.throttle.i - fj * unit->unit.throttle.j) / throttle;
			want[1] = (fj * unit->unit.throttle.i + fi * unit->unit.throttle.j) / throttle;
			want[2] = 0.0f;
		}
		/* (the walker's speed: its own, else the Halo 3 player's walk 2.25 x the stick; crouched the crouch's share - inferred) */
		speed = sqrtf(object->object.translational_velocity.i * object->object.translational_velocity.i +
			object->object.translational_velocity.j * object->object.translational_velocity.j) * TICKS_PER_SECOND;
		{
			real stick = 2.25f * MIN(throttle, 1.0f);

			if (biped->biped.crouch > 0.5f)
				stick *= 0.3f;
			speed = MAX(speed, stick);
		}
		walker[0] = object->object.position.x, walker[1] = object->object.position.y, walker[2] = object->object.position.z;
		count = objects_in_sphere(0, _object_mask_scenery, &object->object.location, &object->object.position, 1.5f, near_objects, NUMBEROF(near_objects));
		op_list_full(count, NUMBEROF(near_objects), "a walker");
		for (k = 0; k < count; k++)
		{
			struct object_datum *crate;
			short kind = op_object_kind(near_objects[k], &crate);
			real probe[3], gap, best = 1e9f, at[3], toward[3], l;
			int h, c;

			if (kind == NONE)
				continue;
			/* (a walker standing on the crate - feet at its top or above - does not shove it from under himself) */
			{
				real r9[9], points[OP_POINTS_MOST][3], top = -1e9f;
				int n2, q;

				op_frame(crate, r9);
				n2 = op_points(crate, &op_kinds[kind], r9, points);
				for (q = 0; q < n2; q++)
					top = MAX(top, points[q][2]);
				if (walker[2] >= top - 0.05f)
					continue;
			}
			/* (the walker's body as three points up its axis: the nearest one's gap to the crate) */
			for (h = 0; h < 3; h++)
			{
				probe[0] = walker[0], probe[1] = walker[1], probe[2] = walker[2] + 0.2f + (height - 0.4f) * 0.5f * (real)h;
				gap = op_surface_distance(crate, &op_kinds[kind], probe);
				if (gap < best)
					best = gap, at[0] = probe[0], at[1] = probe[1], at[2] = probe[2];
			}
			if (best > radius + 0.12f)
				continue;
			/* (only walking into it: the way to its centre within 70 deg of the walk) */
			toward[0] = crate->object.bounding_sphere_center.x - walker[0];
			toward[1] = crate->object.bounding_sphere_center.y - walker[1];
			toward[2] = 0.0f;
			l = v_length(toward);
			if (l < 1e-3f || v_dot(toward, want) / l < 0.34f)
				continue;
			/* (shoved low, at its lowest point's height and a little: a walker's push at his height, or through the centre of
			mass against the ground's friction, tipped crate_packing over where the measured crates slide along; inferred) */
			{
				real r9[9], points[OP_POINTS_MOST][3], c3[3];
				int n2, q;

				op_frame(crate, r9);
				n2 = op_points(crate, &op_kinds[kind], r9, points);
				op_centre(crate, &op_kinds[kind], r9, c3);
				at[0] = c3[0], at[1] = c3[1], at[2] = c3[2];
				for (q = 0; q < n2; q++)
					at[2] = MIN(at[2], points[q][2] + 0.03f);
			}
			op_shove(near_objects[k], kind, want, speed * v_dot(toward, want) / l * op_shove_share(op_kinds[kind].mass), 0.0f, at, "walked into");
		}
	}
}

static void op_vehicles(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long near_objects[OP_OBJECTS_NEAR_MOST];
		short count, k;
		real v[3] = { object->object.translational_velocity.i * TICKS_PER_SECOND, object->object.translational_velocity.j * TICKS_PER_SECOND,
			object->object.translational_velocity.k * TICKS_PER_SECOND };
		real speed = v_length(v), way[3];

		if (speed < 1.0f || object->object.parent_object_index != NONE)
			continue;
		way[0] = v[0] / speed, way[1] = v[1] / speed, way[2] = v[2] / speed;
		count = objects_in_sphere(0, _object_mask_scenery, &object->object.location, &object->object.bounding_sphere_center,
			object->object.bounding_sphere_radius + 0.5f, near_objects, NUMBEROF(near_objects));
		op_list_full(count, NUMBEROF(near_objects), "a vehicle");
		for (k = 0; k < count; k++)
		{
			struct object_datum *crate;
			short kind = op_object_kind(near_objects[k], &crate);
			struct collision_result hit;
			real_vector3d back;
			real reach, share, mass, flat[3], fl;

			if (kind == NONE)
				continue;
			/* (the vehicle meets it: a line from the crate's centre back along the vehicle's travel meets the vehicle within the
			crate's size and a tick and a half of the travel) */
			reach = crate->object.bounding_sphere_radius + speed * OP_DT * 1.5f + 0.05f;
			back.i = -way[0] * reach, back.j = -way[1] * reach, back.k = -way[2] * reach;
			if (!collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_vehicles_bit) |
				FLAG(_collision_test_front_facing_surfaces_bit), &crate->object.bounding_sphere_center, &back, near_objects[k], &hit) ||
				hit.type != _collision_result_object || object_get_ultimate_parent(hit.object_index) != iterator.index)
			{
				continue;
			}
			/* (light props thrown ahead at 0.3-1.3 x the vehicle's speed - about its speed up to ~250 mass, a third of it
			from ~800 - and up (the crate at 7.5 rose 1.7 wu: ~0.35 x the speed); inferred shares) */
			mass = op_kinds[kind].mass;
			share = mass <= 250.0f ? 1.1f : mass >= 800.0f ? 0.3f : 1.1f - 0.8f * (mass - 250.0f) / 550.0f;
			flat[0] = way[0], flat[1] = way[1], flat[2] = 0.0f;
			fl = v_length(flat);
			if (fl < 1e-3f)
				continue;
			flat[0] /= fl, flat[1] /= fl;
			{
				real at[3] = { hit.point.x, hit.point.y, hit.point.z };

				op_shove(near_objects[k], kind, flat, speed * fl * share, speed * 0.35f * share, at, "rammed");
			}
		}
	}
}

/* ---------- the step */

struct op_contact
{
	real r[3];      /* from the centre of mass */
	real n[3];      /* the surface's normal (out of it) */
	real gap;       /* the point's distance to the surface (negative: into it) */
	real normal_impulse, tangent_impulse[3];
	real friction, friction_most;  /* (its friction coefficient, and the most normal impulse friction may use) */
	real surface_friction;          /* (the surface's own: the level's material, else 0.85) */
	long other;     /* another crate met, NONE none */
	short other_kind;
};

static void op_body_sleep(struct op_body *body, struct object_datum *object)
{
	if (object)
	{
		object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
		object->object.angular_velocity.i = object->object.angular_velocity.j = object->object.angular_velocity.k = 0.0f;
	}
	op_net_note(body->object_index, TRUE);
	body->object_index = NONE;
	op.slept++;
}

static void op_step(struct op_body *body)
{
	struct object_datum *object = object_try_and_get(body->object_index);
	struct h3_objphys_kind_data const *d = &op_kinds[body->kind];
	real r9[9], c[3], points[OP_POINTS_MOST][3];
	struct op_contact contacts[OP_CONTACTS_MOST];
	int n, k, contact_count = 0, it, i;
	real inverse_mass = 1.0f / d->mass;
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
		FLAG(_collision_test_objects_vehicles_bit);

	if (!object || object->object.type != _object_type_scenery || op_kind_of(object->definition_index) != body->kind ||
		object->object.parent_object_index != NONE)
	{
		body->object_index = NONE;
		return;
	}
	op_frame(object, r9);
	op_centre(object, d, r9, c);
	/* (gravity first, so a body at rest presses on what holds it every update) */
	body->v[2] -= OP_GRAVITY * OP_DT;
	n = op_points(object, d, r9, points);
	for (k = 0; k < n && contact_count < OP_CONTACTS_MOST; k++)
	{
		real r[3], vp[3], move[3], length, dir[3];
		real_point3d start;
		real_vector3d line;
		struct collision_result hit;
		int c2;

		for (c2 = 0; c2 < 3; c2++)
			r[c2] = points[k][c2] - c[c2];
		v_cross(body->w, r, vp);
		for (c2 = 0; c2 < 3; c2++)
			vp[c2] += body->v[c2], move[c2] = vp[c2] * OP_DT;
		length = v_length(move);
		if (length > 1e-6f)
			dir[0] = move[0] / length, dir[1] = move[1] / length, dir[2] = move[2] / length;
		else
			dir[0] = dir[1] = 0.0f, dir[2] = -1.0f, length = 0.0f;
		{
			/* (a body that touched something last update (a new one counts): a point already in a surface - what the line from
			the centre of mass out to it, a skin further, meets - its depth; else what the point's own move this update meets,
			a skin either side. A body in free flight tests only its points' moves (the cost of a grenade fight)) */
			real rl = v_length(r), gap = 0.0f;
			real_point3d middle;
			boolean found = FALSE;

			if (body->touched && rl > 1e-4f)
			{
				middle.x = c[0], middle.y = c[1], middle.z = c[2];
				line.i = r[0] / rl * (rl + OP_SKIN), line.j = r[1] / rl * (rl + OP_SKIN), line.k = r[2] / rl * (rl + OP_SKIN);
				if (collision_test_vector(flags, &middle, &line, body->object_index, &hit) &&
					hit.plane.n.i * line.i + hit.plane.n.j * line.j + hit.plane.n.k * line.k < 0.0f)
				{
					found = TRUE;
					gap = (points[k][0] - hit.point.x) * hit.plane.n.i + (points[k][1] - hit.point.y) * hit.plane.n.j +
						(points[k][2] - hit.point.z) * hit.plane.n.k;
				}
			}
			if (!found)
			{
				start.x = points[k][0] - dir[0] * OP_SKIN, start.y = points[k][1] - dir[1] * OP_SKIN, start.z = points[k][2] - dir[2] * OP_SKIN;
				line.i = dir[0] * (length + 2.0f * OP_SKIN), line.j = dir[1] * (length + 2.0f * OP_SKIN), line.k = dir[2] * (length + 2.0f * OP_SKIN);
				if (collision_test_vector(flags, &start, &line, body->object_index, &hit) &&
					hit.plane.n.i * dir[0] + hit.plane.n.j * dir[1] + hit.plane.n.k * dir[2] < -1e-4f)
				{
					found = TRUE;
					gap = (hit.t * (length + 2.0f * OP_SKIN) - OP_SKIN) * -(hit.plane.n.i * dir[0] + hit.plane.n.j * dir[1] + hit.plane.n.k * dir[2]);
				}
			}
			if (!found)
				continue;
		{
			struct op_contact *contact = &contacts[contact_count];
			real nn[3] = { hit.plane.n.i, hit.plane.n.j, hit.plane.n.k };

			memcpy(contact->r, r, sizeof(r));
			memcpy(contact->n, nn, sizeof(nn));
			contact->gap = gap;
			contact->normal_impulse = 0.0f;
			contact->tangent_impulse[0] = contact->tangent_impulse[1] = contact->tangent_impulse[2] = 0.0f;
			contact->other = NONE;
			contact->other_kind = NONE;
			contact->surface_friction = op_surface_friction(&hit);
			if (hit.type == _collision_result_object)
			{
				short other_kind = op_object_kind(hit.object_index, NULL);

				if (other_kind != NONE)
					contact->other = hit.object_index, contact->other_kind = other_kind;
			}
			contact_count++;
		}}
	}
	/* (no contact this update - a crate in the air - and no level under it: a structure BSP not loaded, or
	gone across a seam into one with no collision: stopped where it is, asleep, not let fall out of the world) */
	if (!contact_count)
	{
		real_point3d middle;
		real_vector3d down = { 0.0f, 0.0f, -20.0f };
		struct collision_result hit;

		middle.x = c[0], middle.y = c[1], middle.z = c[2];
		if (!collision_test_vector(flags, &middle, &down, body->object_index, &hit))
		{
			if (op_log() || op.trace == body->object_index || op.trace_all)
				platform_log("h3 objphys %ld: %08lx %s: no level under it: stopped where it is", (long)game_time_get(),
					(unsigned long)body->object_index, d->source);
			op_body_sleep(body, object);
			return;
		}
	}
	/* (each contact's friction: the geometric mean of the crate's and the surface's - the level's material, another
	crate's own - against the contact's whole normal impulse: a landing brakes the slide too) */
	{
		int floors = 0;

		for (i = 0; i < contact_count; i++)
			floors += contacts[i].n[2] > 0.5f;
		for (i = 0; i < contact_count; i++)
		{
			real other = contacts[i].other != NONE ? op_kinds[contacts[i].other_kind].friction : contacts[i].surface_friction;

			contacts[i].friction = sqrtf(MAX(0.0f, d->friction * other));
			contacts[i].friction_most = 1e30f;
		}
	}
	/* (sequential impulses: no rebound, Coulomb friction with the crate's own friction; a contact ahead of the
	point lets it come that far this update (no hovering), one behind pushes it out a fifth of the way an update) */
	for (it = 0; it < OP_ITERATIONS; it++)
	{
		for (i = 0; i < contact_count; i++)
		{
			struct op_contact *contact = &contacts[i];
			real vr[3], vn, target, rn[3], t1[3], t2[3], effective, lambda, old, vt[3], vtl;
			int c2;

			v_cross(body->w, contact->r, vr);
			for (c2 = 0; c2 < 3; c2++)
				vr[c2] += body->v[c2];
			vn = v_dot(vr, contact->n);
			target = contact->gap >= 0.0f ? -contact->gap / OP_DT : MIN(-contact->gap * 0.2f / OP_DT, 0.5f);
			v_cross(contact->r, contact->n, rn);
			op_inverse_inertia(d, r9, rn, t1);
			v_cross(t1, contact->r, t2);
			effective = inverse_mass + v_dot(contact->n, t2);
			lambda = (target - vn) / effective;
			old = contact->normal_impulse;
			contact->normal_impulse = MAX(0.0f, old + lambda);
			lambda = contact->normal_impulse - old;
			for (c2 = 0; c2 < 3; c2++)
				body->v[c2] += contact->n[c2] * lambda * inverse_mass;
			for (c2 = 0; c2 < 3; c2++)
				rn[c2] *= lambda;
			op_inverse_inertia(d, r9, rn, t1);
			for (c2 = 0; c2 < 3; c2++)
				body->w[c2] += t1[c2];
			/* (friction) */
			if (contact->normal_impulse <= 0.0f)
				continue;
			v_cross(body->w, contact->r, vr);
			for (c2 = 0; c2 < 3; c2++)
				vr[c2] += body->v[c2];
			vn = v_dot(vr, contact->n);
			for (c2 = 0; c2 < 3; c2++)
				vt[c2] = vr[c2] - contact->n[c2] * vn;
			vtl = v_length(vt);
			if (vtl > 1e-6f)
			{
				real tdir[3] = { vt[0] / vtl, vt[1] / vtl, vt[2] / vtl }, want[3], most = contact->friction * MIN(contact->normal_impulse, contact->friction_most), wl, apply[3];

				v_cross(contact->r, tdir, rn);
				op_inverse_inertia(d, r9, rn, t1);
				v_cross(t1, contact->r, t2);
				effective = inverse_mass + v_dot(tdir, t2);
				for (c2 = 0; c2 < 3; c2++)
					want[c2] = contact->tangent_impulse[c2] - tdir[c2] * vtl / effective;
				wl = v_length(want);
				if (wl > most)
				{
					for (c2 = 0; c2 < 3; c2++)
						want[c2] *= most / wl;
				}
				for (c2 = 0; c2 < 3; c2++)
				{
					apply[c2] = want[c2] - contact->tangent_impulse[c2];
					contact->tangent_impulse[c2] = want[c2];
					body->v[c2] += apply[c2] * inverse_mass;
				}
				v_cross(contact->r, apply, rn);
				op_inverse_inertia(d, r9, rn, t1);
				for (c2 = 0; c2 < 3; c2++)
					body->w[c2] += t1[c2];
			}
		}
	}
	/* (another crate met takes the opposite impulse, at its point: woken if it moves it by more than 0.1 wu/s) */
	body->supported = FALSE;
	body->touched = contact_count > 0;
	for (i = 0; i < contact_count; i++)
	{
		struct op_contact *contact = &contacts[i];

		if (contact->normal_impulse > 0.0f && contact->n[2] > 0.5f)
			body->supported = TRUE;
		if (contact->other != NONE && contact->normal_impulse > 0.0f)
		{
			real j[3], dv[3], at[3];
			int c2;

			for (c2 = 0; c2 < 3; c2++)
			{
				j[c2] = contact->n[c2] * contact->normal_impulse + contact->tangent_impulse[c2];
				/* (the other never gains more than this one lost - a heavy crate on a light one does not launch it) */
				dv[c2] = -j[c2] / MAX(op_kinds[contact->other_kind].mass, d->mass);
				at[c2] = c[c2] + contact->r[c2];
			}
			if (v_length(dv) > 0.1f || op_body_find(contact->other))
				op_push_at(contact->other, contact->other_kind, dv, at, "a crate met");
		}
	}
	/* (damping, the tag's: v / (1 + dt x damping)) */
	for (i = 0; i < 3; i++)
	{
		body->v[i] /= 1.0f + OP_DT * d->linear_damping;
		body->w[i] /= 1.0f + OP_DT * d->angular_damping;
	}
	/* (the move: the centre along v, the frame turned by w dt about it) */
	{
		real f[3] = { r9[0], r9[1], r9[2] }, u[3] = { r9[6], r9[7], r9[8] }, spin = v_length(body->w), angle = spin * OP_DT, axis[3], com[3];
		real s = object->object.scale > 0.0f ? object->object.scale : 1.0f, newr[9], o[3], fl;
		real_point3d position;
		real_vector3d forward, up;

		if (angle > 1e-7f)
		{
			real cs = cosf(angle), sn = sinf(angle), *vectors[2] = { f, u };
			int q;

			axis[0] = body->w[0] / spin, axis[1] = body->w[1] / spin, axis[2] = body->w[2] / spin;
			for (q = 0; q < 2; q++)
			{
				real *x = vectors[q], kx[3], kd = v_dot(axis, x);
				int c2;

				v_cross(axis, x, kx);
				for (c2 = 0; c2 < 3; c2++)
					x[c2] = x[c2] * cs + kx[c2] * sn + axis[c2] * kd * (1.0f - cs);
			}
		}
		fl = v_length(f);
		for (i = 0; i < 3; i++)
			f[i] /= fl;
		fl = v_dot(u, f);
		for (i = 0; i < 3; i++)
			u[i] -= f[i] * fl;
		fl = v_length(u);
		for (i = 0; i < 3; i++)
			u[i] /= fl;
		for (i = 0; i < 3; i++)
			com[i] = c[i] + body->v[i] * OP_DT;
		/* (the origin from the new centre and frame) */
		newr[0] = f[0], newr[1] = f[1], newr[2] = f[2];
		v_cross(u, f, newr + 3);
		newr[6] = u[0], newr[7] = u[1], newr[8] = u[2];
		o[0] = d->centre[0] * s, o[1] = d->centre[1] * s, o[2] = d->centre[2] * s;
		op_to_world(newr, o, o);
		position.x = com[0] - o[0], position.y = com[1] - o[1], position.z = com[2] - o[2];
		forward.i = f[0], forward.j = f[1], forward.k = f[2];
		up.i = u[0], up.j = u[1], up.k = u[2];
		object_set_position(body->object_index, &position, &forward, &up);
		object->object.translational_velocity.i = body->v[0] * OP_DT;
		object->object.translational_velocity.j = body->v[1] * OP_DT;
		object->object.translational_velocity.k = body->v[2] * OP_DT;
		object->object.angular_velocity.i = body->w[0] * OP_DT;
		object->object.angular_velocity.j = body->w[1] * OP_DT;
		object->object.angular_velocity.k = body->w[2] * OP_DT;
	}
	op.steps++;
	body->awake_ticks++;
	if (op.trace == body->object_index || op.trace_all)
		platform_log("op %ld trace %08lx %s: pos %.3f %.3f %.3f vel %.3f %.3f %.3f (%.3f) spin %.2f up %.3f contacts %d%s",
			(long)game_time_get(), (unsigned long)body->object_index, d->source, object->object.position.x, object->object.position.y,
			object->object.position.z, body->v[0], body->v[1], body->v[2], v_length(body->v), v_length(body->w), object->object.up.k,
			contact_count, body->supported ? " supported" : "");
	/* (asleep after OP_STILL_TICKS updates at rest; falling out of the level: asleep where it is) */
	if (v_length(body->v) < OP_REST_SPEED && v_length(body->w) < OP_REST_SPIN && body->supported)
		body->still_ticks++;
	else
		body->still_ticks = 0;
	if (body->still_ticks >= OP_STILL_TICKS || body->awake_ticks >= OP_AWAKE_TICKS_MOST ||
		TEST_FLAG(object->object.flags, _object_outside_of_map_bit) || object->object.position.z < -2000.0f)
	{
		if (op_log() || op.trace == body->object_index || op.trace_all)
			platform_log("h3 objphys %ld: %08lx %s asleep at %.3f %.3f %.3f after %ld updates%s", (long)game_time_get(),
				(unsigned long)body->object_index, d->source, object->object.position.x, object->object.position.y, object->object.position.z,
				body->awake_ticks, body->still_ticks >= OP_STILL_TICKS ? "" : " (not at rest)");
		op_body_sleep(body, object);
	}
}

/* (HALO_H3_OBJPHYS_PERF=1: the tick's cost logged every 300 ticks - the host's clock, for the log only: nothing of the game
reads it) */
static struct { long ticks; double total_us, most_us; long awake_sum; } op_perf;

unsigned int physics_jolt_clock_us(void);

static double op_now_us(void)
{
	return (double)physics_jolt_clock_us();
}

static void op_tick(void);

/* (game.c, each tick before the objects' update) */
void h3_objphys_tick(void)
{
	static int perf = -1;
	double start;

	if (perf < 0)
		perf = getenv("HALO_H3_OBJPHYS_PERF") ? atoi(getenv("HALO_H3_OBJPHYS_PERF")) : 0;
	if (!perf)
	{
		op_tick();
		return;
	}
	start = op_now_us();
	op_tick();
	start = op_now_us() - start;
	op_perf.ticks++;
	op_perf.total_us += start;
	op_perf.awake_sum += op.count;
	if (start > op_perf.most_us)
		op_perf.most_us = start;
	if (op_perf.ticks >= 300)
	{
		platform_log("h3 objphys perf %ld: %.1f us a tick (most %.1f), %.1f awake, %ld kinds", (long)game_time_get(),
			op_perf.total_us / op_perf.ticks, op_perf.most_us, (double)op_perf.awake_sum / op_perf.ticks, op_kind_count);
		memset(&op_perf, 0, sizeof(op_perf));
	}
}

static void op_tick(void)
{
	short k, kept;

	if (!op_on())
		return;
	op_check();
	/* (tests: a traced item or body, each tick) */
	if (op.trace != NONE)
	{
		struct object_datum *traced = object_try_and_get(op.trace);

		if (traced && traced->object.type != _object_type_scenery)
			platform_log("op %ld otrace %08lx %s: pos %.3f %.3f %.3f vel %.3f %.3f %.3f rest %d", (long)game_time_get(), (unsigned long)op.trace,
				tag_get_name(traced->definition_index), traced->object.position.x, traced->object.position.y, traced->object.position.z,
				traced->object.translational_velocity.i * TICKS_PER_SECOND, traced->object.translational_velocity.j * TICKS_PER_SECOND,
				traced->object.translational_velocity.k * TICKS_PER_SECOND, TEST_FLAG(traced->object.flags, _object_at_rest_bit) ? 1 : 0);
	}
	if (!op_kind_count || op_networked())
		return;
	if (op_part(CONTACTS))
	{
		op_walkers();
		op_vehicles();
	}
	/* (in the order they woke; a body woken during the step is stepped from the next tick) */
	op.stepping = TRUE;
	for (k = 0, kept = op.count; k < kept; k++)
	{
		if (op.bodies[k].object_index != NONE)
			op_step(&op.bodies[k]);
	}
	op.stepping = FALSE;
	/* (the asleep let go, the order kept) */
	for (k = 0, kept = 0; k < op.count; k++)
	{
		if (op.bodies[k].object_index != NONE)
			op.bodies[kept++] = op.bodies[k];
	}
	op.count = kept;
}

/* (items.c) the marker a weapon on the ground rests on. In Halo 3 an item is a rigid body of its physics model and
rests as that body lands (item_update, Aaron Summers' Halo 3 decomp, tu/objectslibxbox/items.cpp: only its damping near
a floor is the item's own), a gun on its flat side; where it must be placed anew, item_update_position tries it as it
is, upright, then with its left up, then its forward up. A STAND-IN for that body until the weapons' physics models are
read (a level make change): this engine lays an item on its model's "ground point" marker, which many Halo 3 models keep upright (the battle
rifle, the SMG, the plasma pistol stood on end) or lack. Where the marker would stand the weapon up, or there is none,
the weapon is laid on its right side instead: a marker at the same point, its up the weapon's left, set out from the
middle by half the weapon's width (inferred: 0.012 wu for a gun, 0.035 for the launchers and the detached turrets).
Not the flag, the ball or the bomb, nor the energy sword, whose blades lie flat as modelled.
HALO_H3_OBJPHYS_ITEMS=0: the model's marker as before. count: the model's markers found (0 or 1); returns the same */
short h3_objphys_item_ground_point(long item_index, struct object_marker *marker, short count)
{
	struct object_datum *item;
	real_matrix4x3 world, inverse, local;
	real_vector3d forward = { 1.0f, 0.0f, 0.0f }, up = { 0.0f, 1.0f, 0.0f };
	char const *name;
	real half_width = 0.012f;

	if (!op_on() || !op_part(ITEMS) || !(item = object_try_and_get(item_index)) || item->object.type != _object_type_weapon ||
		op_objective(item->definition_index) || !(name = tag_get_name(item->definition_index)) || strstr(name, "energy_"))
	{
		return count;
	}
	matrix4x3_from_point_and_vectors(&world, &item->object.position, &item->object.forward, &item->object.up);
	if (count > 0)
	{
		matrix4x3_inverse(&world, &inverse);
		matrix4x3_multiply(&inverse, &marker->matrix, &local);
		/* (a marker that lays the weapon down already - the spike rifle's, the Brute Shot's - is the model's own) */
		if (fabsf(local.up.k) < 0.7f)
			return count;
	}
	else
	{
		memset(&local, 0, sizeof(local));
		local.scale = 1.0f;
	}
	if (strstr(name, "rocket_launcher") || strstr(name, "missile_pod") || strstr(name, "flak_cannon") || strstr(name, "spartan_laser") ||
		strstr(name, "turret") || strstr(name, "plasma_cannon") || strstr(name, "flamethrower"))
	{
		half_width = 0.035f;
	}
	/* (said once a weapon kind) */
	{
		static long said[64];
		static short said_count;
		short k;

		for (k = 0; k < said_count && said[k] != item->definition_index; k++)
			;
		if (k == said_count && said_count < (short)NUMBEROF(said))
		{
			said[said_count++] = item->definition_index;
			platform_log("h3 objphys: %s rests on its side (%s)", name, count > 0 ? "its ground point marker stands it up" : "it has no ground point marker");
		}
	}
	local.position.y -= half_width;
	matrix4x3_from_point_and_vectors(&local, &local.position, &forward, &up);
	matrix4x3_multiply(&world, &local, &marker->matrix);
	if (count <= 0)
	{
		marker->node_index = 0;
		marker->node_matrix = world;
	}
	return 1;
}

/* (network_distributed.c, the host's tick) the crates' places for the clients: see "The network" above */
void h3_objphys_network_host_tick(void)
{
	long due[OP_NET_MOVED_MOST];
	unsigned char at_rest[OP_NET_MOVED_MOST];
	long tick = (long)game_time_get();
	short k, kept = 0, count = 0;
	boolean halve;

	if (!op.moved_count || game_connection() != _game_connection_network_server || !op_on())
		return;
	halve = op.count > OP_NET_EVERY_TICK;
	for (k = 0; k < op.moved_count; k++)
	{
		long object_index = op.moved[k].object_index;
		long rest = op.moved[k].rest_ticks;
		boolean send;

		/* (a crate gone - deleted, a new round's - is forgotten) */
		if (!object_try_and_get_and_verify_type(object_index, _object_mask_scenery))
			continue;
		if (rest == NONE)
			send = !halve || ((tick + k) & 1) == 0;
		else
		{
			send = (rest <= (OP_NET_REST_REPEATS - 1) * OP_NET_REST_REPEAT_TICKS && rest % OP_NET_REST_REPEAT_TICKS == 0) ||
				(tick + k) % OP_NET_REFRESH_TICKS == 0;
			if (rest < 0x7FFFFFF)
				op.moved[k].rest_ticks = rest + 1;
		}
		if (send)
		{
			due[count] = object_index;
			at_rest[count++] = rest != NONE;
		}
		op.moved[kept++] = op.moved[k];
	}
	op.moved_count = kept;
	if (count)
	{
		ragdolls_props_network_send_scenery(due, at_rest, count);
		op.sent += count;
	}
}

/* (items.c, an item's move meeting something: velocity and position wu a tick) a Halo 3 weapon or equipment meeting
a floor (the level, scenery, a machine; under 45 deg) loses its speed into it - no rebound - and slides along it, losing
5.8 wu/s a second (fitted to the AR's 2.04 -> 0.37 wu and the SMG's 3.89 -> 1.27 wu: 5.6 and 6.0; inferred as one rate for
every item). Slow enough, it is left to the engine's own rest (its speed into the floor
taken away first: a drop lands dead). TRUE: it slides on (position and velocity set) */
boolean h3_objphys_item_slide(long item_index, struct collision_result const *collision, real_vector3d *velocity, real_point3d *position)
{
	struct object_datum *item = object_try_and_get(item_index);
	real into, tangent[3], speed, loss, rest;
	int c, objective;

	if (!item || (item->object.type != _object_type_weapon && item->object.type != _object_type_equipment) ||
		collision->plane.n.k <= 0.7071f || !op_on() || !op_part(ITEMS) || (objective = op_objective(item->definition_index)) == 2)
	{
		return FALSE;
	}
	if (collision->type != _collision_result_structure &&
		!(collision->type == _collision_result_object && TEST_FLAG(_object_mask_scenery | _object_mask_device, object_get_type(collision->object_index))))
	{
		return FALSE;
	}
	into = velocity->i * collision->plane.n.i + velocity->j * collision->plane.n.j + velocity->k * collision->plane.n.k;
	tangent[0] = velocity->i - collision->plane.n.i * into;
	tangent[1] = velocity->j - collision->plane.n.j * into;
	tangent[2] = velocity->k - collision->plane.n.k * into;
	speed = v_length(tangent);
	/* (an update's loss 0.75 x sqrt(item x surface friction) x g, plus 8.5 % of the speed; the flag and bomb stop) */
	loss = 0.75f * sqrtf(op_item_friction(item) * op_surface_friction(collision)) * OP_GRAVITY / (TICKS_PER_SECOND * TICKS_PER_SECOND) +
		0.085f * speed;
	if (objective == 1 || speed <= loss * 1.5f)
	{
		/* (at rest: the engine's own rest, nothing into the floor) */
		velocity->i = tangent[0], velocity->j = tangent[1], velocity->k = tangent[2];
		if (op.trace == item_index || op.trace_all)
			platform_log("op %ld item %08lx at rest at %.3f %.3f %.3f", (long)game_time_get(), (unsigned long)item_index,
				collision->point.x, collision->point.y, collision->point.z);
		return FALSE;
	}
	for (c = 0; c < 3; c++)
		tangent[c] *= (speed - loss) / speed;
	velocity->i = tangent[0], velocity->j = tangent[1], velocity->k = tangent[2];
	/* (the rest of the update's move carried on along the floor - put at the meeting point, an item went about
	43 % of its speed an update) */
	rest = 1.0f - PIN(collision->t, 0.0f, 1.0f);
	position->x = collision->point.x + collision->plane.n.i * 0.002f + tangent[0] * rest;
	position->y = collision->point.y + collision->plane.n.j * 0.002f + tangent[1] * rest;
	position->z = collision->point.z + collision->plane.n.k * 0.002f + tangent[2] * rest;
	if (op.trace == item_index || op.trace_all)
		platform_log("op %ld item %08lx slides at %.3f %.3f %.3f: %.3f wu/s", (long)game_time_get(), (unsigned long)item_index,
			position->x, position->y, position->z, (speed - loss) * TICKS_PER_SECOND);
	return TRUE;
}

/* (ragdolls.c, a body playing its death animation, its ragdoll not yet due) measured: a Halo 3
Spartan's bullet death hands over to the ragdoll 21 (front, chest or head), 46 (front, gut or legs), 16 (left), 14 (back),
6 (right) updates after the death; NONE: not one (the ragdolls' own rules - AI bodies hold their animation's last pose in
retail, AN-30, which this build's ragdolls do not follow) */
#define OP_LYING 32
static long op_lying[OP_LYING];
static unsigned long op_lying_next;

/* (ragdolls.c) whether a body that died keeps to its death animation: no ragdoll takes over */
boolean h3_objphys_no_ragdoll(long object_index)
{
	long i;

	for (i = 0; op_on() && op_part(RAGDOLLS) && i < OP_LYING; i++)
	{
		if (op_lying[i] == object_index && object_index != 0)
			return TRUE;
	}
	return FALSE;
}

short h3_objphys_ragdoll_due(long object_index, char const *animation_name)
{
	struct object_datum *object = object_try_and_get(object_index);
	char const *name, *kill;
	short due = NONE;

	if (!object || !animation_name || !op_on() || !op_part(RAGDOLLS))
		return NONE;
	name = tag_get_name(object->definition_index);
	/* (AN-46: the multiplayer Elite killed by a round has no ragdoll: he lies as his death leaves him) */
	if (name && strstr(name, "mp_elite") && (strstr(animation_name, "s_kill") || strstr(animation_name, "s-kill")))
	{
		if (!h3_objphys_no_ragdoll(object_index))
			op_lying[op_lying_next++ % OP_LYING] = object_index;
		return NONE;
	}
	if (!name || !(strstr(name, "cyborg") || strstr(name, "masterchief") || strstr(name, "spartan")))
		return NONE;
	kill = strstr(animation_name, "s_kill");
	if (!kill)
		kill = strstr(animation_name, "s-kill");
	if (!kill)
		return NONE;
	if (strstr(kill, "front"))
		due = strstr(kill, "gut") || strstr(kill, "leg") ? 46 : 21;
	else if (strstr(kill, "left"))
		due = 16;
	else if (strstr(kill, "back"))
		due = 14;
	else if (strstr(kill, "right"))
		due = 6;
	if (due != NONE && (op_log() || op.trace_all))
	{
		static long logged = NONE;

		if (logged != object_index)
			platform_log("h3 objphys %ld: %08lx %s dies by %s: its ragdoll due %d updates after the death", (long)game_time_get(),
				(unsigned long)object_index, name, animation_name, (int)due);
		logged = object_index;
	}
	return due;
}

/* (render / others) whether the object is an awake crate */
boolean h3_objphys_awake(long object_index)
{
	return op_on() && op_body_find(object_index) != NULL;
}

/* ---------- tests: "@equip gp op ..." (h3_gameplay.c) */

static long op_nearest_crate(real_point3d const *point, char const *name)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long best = NONE;
	real best_distance = 1e9f;

	object_iterator_new(&iterator, _object_mask_scenery, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		short kind = op_object_kind(iterator.index, NULL);
		real dd;

		if (kind == NONE || (name && name[0] && !strstr(op_kinds[kind].source, name)))
			continue;
		dd = point ? distance3d(&object->object.position, point) : 0.0f;
		if (dd < best_distance)
			best_distance = dd, best = iterator.index;
	}
	return best;
}

static long op_effect_named(char *name)
{
	struct tag_iterator tags;
	long tag_index;
	char *c;

	for (c = name; *c; c++)
	{
		if (*c == '+')
			*c = ' ';
	}
	tag_iterator_new(&tags, 'jpt!');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		if (strstr(tag_get_name(tag_index), name))
			return tag_index;
	}
	return NONE;
}

boolean h3_objphys_test_command(char const *command, long unit_index, struct unit_datum *unit)
{
	char name[96] = "";
	float a = 0.0f, b = 0.0f, c = 0.0f, e = 0.0f;
	struct object_datum *selected;

	if (strncmp(command, "op ", 3))
		return FALSE;
	command += 3;
	if (op_on())
		op_check();
	selected = op.selected != NONE ? object_try_and_get(op.selected) : NULL;
	if (!strncmp(command, "list", 4))
	{
		/* ("op list [NAME]": the level's crates (of kind NAME): index, kind, place) */
		struct object_iterator iterator;
		struct object_datum *object;
		long n = 0;

		sscanf(command + 4, "%95s", name);
		object_iterator_new(&iterator, _object_mask_scenery, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			short kind = op_object_kind(iterator.index, NULL);

			if (kind == NONE || (name[0] && !strstr(op_kinds[kind].source, name)))
				continue;
			n++;
			if (n <= 400)
				platform_log("op list: %08lx %s mass %.1f scale %.2f at %.3f %.3f %.3f up %.2f %.2f %.2f cluster %d%s", (unsigned long)iterator.index,
					op_kinds[kind].source, op_kinds[kind].mass, op_kinds[kind].acceleration_scale, object->object.position.x,
					object->object.position.y, object->object.position.z, object->object.up.i, object->object.up.j, object->object.up.k,
					(int)object->object.location.cluster_index, op_body_find(iterator.index) ? " awake" : "");
		}
		platform_log("op list: %ld crates; %d awake; woken %ld slept %ld steps %ld", n, (int)op.count, op.woken, op.slept, op.steps);
	}
	else if (!strncmp(command, "select ", 7))
	{
		/* ("op select NAME [X Y Z]": the crate of kind NAME nearest the player (or X Y Z) selected and traced) */
		real_point3d near_point;
		int given = sscanf(command + 7, "%95s %f %f %f", name, &a, &b, &c);

		if (given == 4)
			near_point.x = a, near_point.y = b, near_point.z = c;
		else if (unit)
			near_point = unit->object.position;
		else
			near_point.x = near_point.y = near_point.z = 0.0f;
		op.selected = op.trace = op_nearest_crate(&near_point, name);
		selected = op.selected != NONE ? object_try_and_get(op.selected) : NULL;
		platform_log("op %ld: selected %08lx %s at %.3f %.3f %.3f", (long)game_time_get(), (unsigned long)op.selected,
			selected ? op_kinds[op_object_kind(op.selected, NULL)].source : "none", selected ? selected->object.position.x : 0.0f,
			selected ? selected->object.position.y : 0.0f, selected ? selected->object.position.z : 0.0f);
	}
	else if (sscanf(command, "place %f %f %f %f", &a, &b, &c, &e) == 4 && selected)
	{
		/* ("op place X Y Z YAW": the selected crate put there, upright, still and asleep) */
		real_point3d at;
		real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
		struct op_body *body = op_body_find(op.selected);

		at.x = a, at.y = b, at.z = c;
		forward.i = cosf(e * 0.017453292f), forward.j = sinf(e * 0.017453292f), forward.k = 0.0f;
		if (body)
			op_body_sleep(body, selected);
		h3_objphys_tick_compact();
		object_set_position(op.selected, &at, &forward, &up);
		platform_log("op %ld: placed %08lx at %.3f %.3f %.3f yaw %.0f", (long)game_time_get(), (unsigned long)op.selected, a, b, c, e);
	}
	else if (sscanf(command, "ground %f", &a) == 1 && selected)
	{
		/* ("op ground H": the selected crate set down so its lowest point is H above the ground under it, and woken) */
		short kind = op_object_kind(op.selected, NULL);
		real r9[9], points[OP_POINTS_MOST][3], lowest = 1e9f;
		real_point3d top = selected->object.position, at;
		real_vector3d down = { 0.0f, 0.0f, -30.0f };
		struct collision_result hit;
		int n, k;

		op_frame(selected, r9);
		n = op_points(selected, &op_kinds[kind], r9, points);
		for (k = 0; k < n; k++)
			lowest = MIN(lowest, points[k][2]);
		top.z += 3.0f;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &top, &down, op.selected, &hit))
		{
			at = selected->object.position;
			at.z += hit.point.z + a - lowest;
			object_set_position(op.selected, &at, NULL, NULL);
			op_wake(op.selected, kind, "set down");
			platform_log("op %ld: %08lx set %.2f above the ground (%.3f), origin z %.3f", (long)game_time_get(), (unsigned long)op.selected, a,
				hit.point.z, at.z);
		}
	}
	else if (sscanf(command, "sblast %95s %f %f %f", name, &a, &b, &e) >= 3 && selected)
	{
		/* ("op sblast EFFECT D UP [YAW]": the effect exploding D wu from the selected crate's origin (from the player's side,
		or from YAW degrees), UP above its origin) */
		long found = op_effect_named(name);
		real fi, fj, f;

		if (found == NONE)
			platform_log("op: sblast: no effect %s", name);
		else
		{
			struct damage_data data;
			real_point3d at = selected->object.position;

			if (sscanf(command, "sblast %*s %*f %*f %f", &e) == 1)
				fi = -cosf(e * 0.017453292f), fj = -sinf(e * 0.017453292f);
			else
				fi = selected->object.position.x - unit->object.position.x, fj = selected->object.position.y - unit->object.position.y;
			f = sqrtf(fi * fi + fj * fj);
			if (f < 0.01f)
				fi = 1.0f, fj = 0.0f, f = 1.0f;
			at.x -= fi / f * a;
			at.y -= fj / f * a;
			at.z += b;
			damage_data_new(&data, found);
			data.origin = data.epicenter = at;
			scenario_location_from_point(&data.location, &at);
			data.direction.i = data.direction.j = 0.0f;
			data.direction.k = -1.0f;
			platform_log("op %ld: sblast %s %.2f from %08lx, %.2f up (at %.3f %.3f %.3f)", (long)game_time_get(), tag_get_name(found), a,
				(unsigned long)op.selected, b, at.x, at.y, at.z);
			area_of_effect_cause_damage(&data, NONE);
		}
	}
	else if (sscanf(command, "blastat %95s %f %f %f", name, &a, &b, &c) == 4)
	{
		/* ("op blastat EFFECT X Y Z") */
		long found = op_effect_named(name);

		if (found != NONE)
		{
			struct damage_data data;

			damage_data_new(&data, found);
			data.origin.x = data.epicenter.x = a, data.origin.y = data.epicenter.y = b, data.origin.z = data.epicenter.z = c;
			scenario_location_from_point(&data.location, &data.origin);
			data.direction.i = data.direction.j = 0.0f;
			data.direction.k = -1.0f;
			platform_log("op %ld: blastat %s %.3f %.3f %.3f", (long)game_time_get(), tag_get_name(found), a, b, c);
			area_of_effect_cause_damage(&data, NONE);
		}
	}
	else if (sscanf(command, "shoot %95s %f", name, &a) >= 1 && selected)
	{
		/* ("op shoot EFFECT [N]": N rounds of the effect on the selected crate's centre, from the player) */
		long found = op_effect_named(name), k, count = a >= 1.0f ? (long)a : 1;

		for (k = 0; found != NONE && k < count; k++)
		{
			struct damage_data data;
			real_vector3d dir;

			damage_data_new(&data, found);
			data.origin = selected->object.bounding_sphere_center;
			data.epicenter = unit->object.position;
			data.location = selected->object.location;
			vector_from_points3d(&unit->object.position, &selected->object.bounding_sphere_center, &dir);
			normalize3d(&dir);
			data.direction = dir;
			object_cause_damage(&data, op.selected, NONE, NONE, NONE, NULL);
		}
		platform_log("op %ld: shoot %s x%ld at %08lx", (long)game_time_get(), found != NONE ? tag_get_name(found) : name, count,
			(unsigned long)op.selected);
	}
	else if (sscanf(command, "item %95s %f %f %f", name, &a, &b, &c) == 4)
	{
		/* ("op item NAME X Y Z": the weapon or equipment whose tag name ends in NAME made there, still, and traced) */
		struct tag_iterator tags;
		long tag_index, found = NONE;
		unsigned long groups[2] = { 'weap', 'eqip' };
		int g;

		for (g = 0; g < 2 && found == NONE; g++)
		{
			tag_iterator_new(&tags, groups[g]);
			while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
			{
				char const *tag = tag_get_name(tag_index), *slash = tag ? strrchr(tag, '\\') : NULL;

				if (slash && (!strcmp(slash + 1, name) || (name[0] == '~' && strstr(tag, name + 1))))
					found = tag_index;
			}
		}
		if (found != NONE)
		{
			struct object_placement_data data;

			object_placement_data_new(&data, found, NONE);
			data.position.x = a, data.position.y = b, data.position.z = c;
			op.trace = object_new(&data);
		}
		platform_log("op %ld: item %s: %08lx at %.3f %.3f %.3f", (long)game_time_get(), name, (unsigned long)op.trace, a, b, c);
	}
	else if (sscanf(command, "shootb %95s %f %f", name, &a, &b) >= 2)
	{
		/* ("op shootb EFFECT SIDE [HEIGHT]": one round of the effect on the nearest living biped but the player, coming from
		SIDE degrees off its facing (0 the front, 90 its left, 180 behind, 270 its right), HEIGHT above its feet (1.2)) */
		struct object_iterator iterator;
		struct object_datum *object, *best = NULL;
		long best_index = NONE, found = op_effect_named(name);
		real best_d = 1e9f;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while (unit && (object = object_iterator_next(&iterator)) != NULL)
		{
			real dd = distance3d(&object->object.position, &unit->object.position);

			if (iterator.index != unit_index && !TEST_FLAG(object->object.damage_flags, _object_dead_bit) && dd < best_d)
				best_d = dd, best = object, best_index = iterator.index;
		}
		if (best && found != NONE)
		{
			struct damage_data data;
			real yaw = atan2f(best->object.forward.j, best->object.forward.i) + a * 0.017453292f, h = b > 0.0f ? b : 1.2f;

			damage_data_new(&data, found);
			data.origin = best->object.position;
			data.origin.z += h;
			data.epicenter = data.origin;
			data.epicenter.x += 3.0f * cosf(yaw), data.epicenter.y += 3.0f * sinf(yaw);
			data.location = best->object.location;
			data.direction.i = -cosf(yaw), data.direction.j = -sinf(yaw), data.direction.k = 0.0f;
			object_cause_damage(&data, best_index, NONE, NONE, NONE, NULL);
			platform_log("op %ld: shootb %s from %.0f deg at %08lx: dead %d", (long)game_time_get(), tag_get_name(found), a,
				(unsigned long)best_index, TEST_FLAG(best->object.damage_flags, _object_dead_bit) ? 1 : 0);
		}
	}
	else if (sscanf(command, "spawn %95s %f", name, &a) == 2 && unit)
	{
		/* ("op spawn NAME N": N more crates of the kind NAME made in a grid ahead of the player, 1.2 wu apart, a little above
		the ground: a load test) */
		long existing = op_nearest_crate(&unit->object.position, name), made = 0, k, side;
		struct object_datum *model = existing != NONE ? object_try_and_get(existing) : NULL;

		side = (long)ceilf(sqrtf(MAX(a, 1.0f)));
		for (k = 0; model && k < (long)a; k++)
		{
			struct object_placement_data data;
			real_point3d top;
			real_vector3d down = { 0.0f, 0.0f, -10.0f };
			struct collision_result hit;

			object_placement_data_new(&data, model->definition_index, NONE);
			data.position = unit->object.position;
			data.position.x += unit->object.forward.i * (3.0f + 0.6f * (real)side) + 1.2f * (real)(k % side - side / 2);
			data.position.y += unit->object.forward.j * (3.0f + 0.6f * (real)side) + 1.2f * (real)(k / side - side / 2);
			top = data.position;
			top.z += 3.0f;
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &top, &down, NONE, &hit))
				data.position.z = hit.point.z + 0.05f;
			if (object_new(&data) != NONE)
				made++;
		}
		platform_log("op %ld: spawn %s: %ld made", (long)game_time_get(), name, made);
	}
	else if (sscanf(command, "wakeall %f", &a) == 1)
	{
		/* ("op wakeall R": every crate within R of the player given 0.5 wu/s up: a load test) */
		struct object_iterator iterator;
		struct object_datum *object;
		long n = 0;

		object_iterator_new(&iterator, _object_mask_scenery, 0);
		while (unit && (object = object_iterator_next(&iterator)) != NULL)
		{
			short kind = op_object_kind(iterator.index, NULL);
			real dv[3] = { 0.0f, 0.0f, 0.5f };

			if (kind == NONE || distance3d(&object->object.position, &unit->object.position) > a)
				continue;
			op_push_at(iterator.index, kind, dv, NULL, "wakeall");
			n++;
		}
		platform_log("op %ld: wakeall %.0f: %ld crates pushed, %d awake", (long)game_time_get(), a, n, (int)op.count);
	}
	else if (sscanf(command, "ray %f %f %f %f", &a, &b, &c, &e) == 4)
	{
		/* ("op ray X Y Z YAW": what a line 3 wu along YAW from X Y Z meets) */
		real_point3d from;
		real_vector3d line;
		struct collision_result hit;

		from.x = a, from.y = b, from.z = c;
		line.i = 3.0f * cosf(e * 0.017453292f), line.j = 3.0f * sinf(e * 0.017453292f), line.k = 0.0f;
		if (e < -0.5f)
			line.i = line.j = 0.0f, line.k = -3.0f;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
			FLAG(_collision_test_objects_vehicles_bit), &from, &line, NONE, &hit))
		{
			struct object_datum *o = hit.type == _collision_result_object ? object_try_and_get(hit.object_index) : NULL;

			platform_log("op ray: %.2f %.2f %.2f yaw %.0f meets %s %08lx at %.3f %.3f %.3f (%.2f wu) normal %.2f %.2f %.2f", a, b, c, e,
				o ? tag_get_name(o->definition_index) : "the structure", (unsigned long)(o ? hit.object_index : NONE), hit.point.x,
				hit.point.y, hit.point.z, 3.0f * hit.t, hit.plane.n.i, hit.plane.n.j, hit.plane.n.k);
		}
		else
			platform_log("op ray: %.2f %.2f %.2f yaw %.0f meets nothing", a, b, c, e);
	}
	else if (sscanf(command, "trace %95s", name) == 1)
	{
		/* ("op trace all|none|INDEX") */
		op.trace_all = !strcmp(name, "all");
		op.trace = !strcmp(name, "all") || !strcmp(name, "none") ? NONE : (long)strtoul(name, NULL, 16);
	}
	else if (sscanf(command, "corpse %f", &a) == 1)
	{
		/* ("op corpse N": the N-th object index traced as a body each tick: see op_corpse_trace) */
		op.trace = (long)a;
	}
	else
		platform_log("op: unknown %s", command);
	return TRUE;
}

/* (the tests' place: an asleep body dropped from the list now) */
void h3_objphys_tick_compact(void)
{
	short k, kept;

	for (k = 0, kept = 0; k < op.count; k++)
	{
		if (op.bodies[k].object_index != NONE)
			op.bodies[kept++] = op.bodies[k];
	}
	op.count = kept;
}

/* (the bind, made_bind.h: a level loaded with no make) the objects' physics kinds as the level's make added them -
their numbers are in the level's scenery tags -, and the level they are of */
void h3_objphys_bind(struct made_bind *bind)
{
	MADE_BIND_PLAIN(bind, op_kinds);
	MADE_BIND_PLAIN(bind, op_kind_count);
	MADE_BIND_PLAIN(bind, op_kinds_level);
}
