/*
PHYSICS_JOLT.CPP

physics_jolt.h's C face on Rukus, Chupathingy's physics module
(port/third_party/rukus, MIT: Jolt Physics 5.5.0 and its C interface,
rukus.h; nothing here calls Jolt itself). Three layers: the level (static),
what moves in it (kinematic: a vehicle's hull, a machine's parts, put where
the game has them), and the ragdolls' parts, which meet all three. Nothing
else is in the world, and nothing in it reaches the game: it is only the
picture.

Rukus's memory goes through counting hooks (physics_jolt_get_stats); its
steps run on the caller's thread.

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "physics_jolt.h"
#include "rukus.h"

extern "C" void platform_log(const char *format, ...);

namespace
{

/* ---------- memory: counted (the block's size in a header before it) */

struct counters
{
	unsigned int now, peak, allocations;
} memory;

const size_t HEADER = 16;

void note(long delta)
{
	memory.now += (unsigned int)delta;
	if (memory.now > memory.peak)
		memory.peak = memory.now;
	if (delta > 0)
		memory.allocations++;
}

/* whether the C heap has bytes free in one piece now (taken and given back):
a 32-bit process's address space can run short (the game's windows, the
graphics driver's mappings), and Jolt does not check what it is given, so
a world or a ragdoll is made only with room to spare */
bool room_for(size_t bytes)
{
	void *probe = std::malloc(bytes);

	if (!probe)
		return false;
	std::free(probe);
	return true;
}

/* the room asked for before a world (its system, the level's mesh being
made, the step's memory) and before a ragdoll */
const size_t WORLD_ROOM = 32 * 1024 * 1024;
const size_t RAGDOLL_ROOM = 4 * 1024 * 1024;

/* the reserve: what an allocation the C heap refuses all the same is given
(Jolt does not check for a null, so it is never handed one). Taken when a
world is made, given back when nothing in it is used any more. From the
first refusal on, physics_jolt_out_of_memory says so: the ragdolls let every
body go and the world goes, all in the same tick (ragdolls.c). A mesh being
made stops at its next piece; the reserve holds the rest of what a step or
a ragdoll asks. Only an allocation the reserve has no room for either still
stops the game. */
const size_t RESERVE_SIZE = 2 * 1024 * 1024;
const size_t RESERVE_ALIGNMENT = 16;

struct reserve_state
{
	unsigned char *block;
	size_t used;
	/* (the reserve's allocations not yet freed: it starts again empty at 0) */
	unsigned int live;
	bool out_of_memory;
	/* (the tests: the allocation this many from now refused, as the C heap
	would refuse it, and every one after it until the world goes; 0 none) */
	unsigned int refuse_after;
	bool refusing;
} reserve;

bool reserve_owns(void const *block)
{
	return reserve.block && (unsigned char const *)block >= reserve.block &&
		(unsigned char const *)block < reserve.block + RESERVE_SIZE;
}

/* the reserve given back when nothing in it is used */
void reserve_release(void)
{
	if (reserve.block && !reserve.live)
	{
		std::free(reserve.block);
		reserve.block = nullptr;
		reserve.used = 0;
	}
}

void *raw_allocate(size_t bytes)
{
	void *block = nullptr;

	if (reserve.refuse_after && !--reserve.refuse_after)
		reserve.refusing = true;
	if (!reserve.refusing)
		block = std::malloc(bytes);
	if (block)
		return block;
	if (!reserve.out_of_memory)
		platform_log("jolt: no memory for %lu bytes: the ragdolls stop", (unsigned long)bytes);
	reserve.out_of_memory = true;
	size_t start = (reserve.used + RESERVE_ALIGNMENT - 1) & ~(RESERVE_ALIGNMENT - 1);
	if (!reserve.block || bytes > RESERVE_SIZE - start)
	{
		platform_log("jolt: no memory for %lu bytes, and the reserve has no room either: the game stops here",
			(unsigned long)bytes);
		std::abort();
	}
	reserve.used = start + bytes;
	reserve.live++;
	return reserve.block + start;
}

void raw_free(void *block)
{
	if (!reserve_owns(block))
	{
		std::free(block);
		return;
	}
	if (reserve.live && !--reserve.live)
		reserve.used = 0;
}

void *counted_allocate(size_t size)
{
	unsigned char *block = (unsigned char *)raw_allocate(size + HEADER);

	*(size_t *)block = size;
	note((long)size);
	return block + HEADER;
}

void counted_free(void *pointer)
{
	if (!pointer)
		return;
	unsigned char *block = (unsigned char *)pointer - HEADER;
	note(-(long)*(size_t *)block);
	raw_free(block);
}

void *counted_reallocate(void *pointer, size_t old_size, size_t new_size)
{
	void *result = counted_allocate(new_size);

	if (pointer)
		std::memcpy(result, pointer, old_size < new_size ? old_size : new_size);
	counted_free(pointer);
	return result;
}

/* (aligned: the block's start and size kept just before the aligned
pointer) */
void *counted_aligned_allocate(size_t size, size_t alignment)
{
	if (alignment < sizeof(void *) * 2)
		alignment = sizeof(void *) * 2;
	unsigned char *block = (unsigned char *)raw_allocate(size + alignment + 2 * sizeof(void *));
	uintptr_t aligned = ((uintptr_t)block + 2 * sizeof(void *) + alignment - 1) & ~(uintptr_t)(alignment - 1);

	((void **)aligned)[-1] = block;
	((size_t *)aligned)[-2] = size;
	note((long)size);
	return (void *)aligned;
}

void counted_aligned_free(void *pointer)
{
	if (!pointer)
		return;
	note(-(long)((size_t *)pointer)[-2]);
	raw_free(((void **)pointer)[-1]);
}


/* ---------- layers */

enum
{
	LAYER_STATIC = 0,
	LAYER_MOVING = 1,
	LAYER_PART = 2,
};

/* (a part against the level: its own friction with the level's, the square
root of the product, and no bounce) */
const float LEVEL_FRICTION = 0.6f;

void contact(void *, struct rukus_contact const *c, float *friction, float *restitution)
{
	if (c->a.layer == LAYER_STATIC || c->b.layer == LAYER_STATIC)
	{
		struct rukus_body_info const &part = c->a.layer == LAYER_PART ? c->a : c->b;

		*friction = std::sqrt(part.friction * LEVEL_FRICTION);
		*restitution = 0.f;
	}
}

/* (physics_jolt_add_mesh) the last level mesh made, and what it was made
from; physics_jolt_forget_meshes lets it go */
rukus_shape *level_kept;
unsigned long long level_kept_key;

void level_let_go(void)
{
	rukus_shape_release(level_kept);
	level_kept = nullptr;
	level_kept_key = 0;
}

unsigned long long mesh_key(float const *vertices, int vertex_count, int const *triangles, int triangle_count)
{
	unsigned long long key = 1469598103934665603ULL ^ ((unsigned long long)vertex_count << 32) ^ (unsigned)triangle_count;
	unsigned int word;

	for (int k = 0; k < 3 * vertex_count; k++)
	{
		std::memcpy(&word, &vertices[k], 4);
		key = (key ^ word) * 1099511628211ULL;
	}
	for (int k = 0; k < 3 * triangle_count; k++)
		key = (key ^ (unsigned int)triangles[k]) * 1099511628211ULL;
	return key;
}

/* a large mesh is made in spatial pieces of at most this many triangles,
under one static compound: the build of a mesh holds some 250 bytes a
triangle at once, a campaign level's 80,000 triangles 20 MB in one piece */
const int MESH_PIECE_TRIANGLES = 4096;

struct world
{
	rukus_world *physics = nullptr;
	unsigned long long step_us = 0;
	unsigned int steps = 0;
};

world *the_world = nullptr;
unsigned int world_generation = 0;

void trace(const char *line)
{
	platform_log("rukus: %s", line);
}

/* Rukus's memory hooks (counted) and log, set once for both worlds */
void register_hooks(void)
{
	static const struct rukus_hooks hooks = {
		counted_allocate, counted_reallocate, counted_free, counted_aligned_allocate, counted_aligned_free, trace,
	};

	rukus_init(&hooks);
}

/* (out of memory: a mesh being made stops at its next piece) */
int mesh_stop(void *)
{
	return reserve.out_of_memory;
}

rukus_shape *mesh_shape(float const *vertices, int vertex_count, int const *triangles, int triangle_count)
{
	struct rukus_mesh_options options = { MESH_PIECE_TRIANGLES, mesh_stop, nullptr };

	return rukus_shape_mesh(vertices, vertex_count, triangles, triangle_count, &options);
}

int add_moving(rukus_shape *shape, float const position[3], float const rotation[4])
{
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	memcpy(body.position, position, sizeof(body.position));
	memcpy(body.rotation, rotation, sizeof(body.rotation));
	body.motion = RUKUS_KINEMATIC;
	body.layer = LAYER_MOVING;
	body.flags = RUKUS_BODY_KINEMATIC_MEETS_DYNAMIC_ONLY;
	/* (a mesh has no mass of its own) */
	body.mass_mode = RUKUS_MASS_AND_INERTIA_GIVEN;
	body.mass = 1.f;
	body.inertia[0] = body.inertia[4] = body.inertia[8] = 1.f;
	int id = rukus_body_create(the_world->physics, &body);
	rukus_shape_release(shape);
	return id;
}

inline float pin_angle(float value)
{
	const float most = 3.05f;
	return value > most ? most : (value < -most ? -most : value);
}

}

extern "C" {

int physics_jolt_create(int maximum_bodies, float const gravity[3])
{
	physics_jolt_destroy();
	if (!room_for(WORLD_ROOM))
	{
		platform_log("rukus: no world: the C heap has no %u MB free in one piece", (unsigned)(WORLD_ROOM >> 20));
		return 0;
	}
	reserve.out_of_memory = false;
	if (!reserve.block && (reserve.block = (unsigned char *)std::malloc(RESERVE_SIZE)) == nullptr)
	{
		platform_log("rukus: no world: no memory for its reserve");
		return 0;
	}
	register_hooks();
	struct rukus_world_desc desc;

	rukus_world_desc_init(&desc);
	desc.max_bodies = maximum_bodies;
	/* (pairs and contacts: what a few awake ragdolls need, their room taken
	from the temporary allocator each step) */
	desc.max_body_pairs = 4096;
	desc.max_contact_constraints = 1024;
	memcpy(desc.gravity, gravity, sizeof(desc.gravity));
	/* (a part meets everything; the level and what moves in it, only the
	parts) */
	desc.collides[LAYER_STATIC] = 1 << LAYER_PART;
	desc.collides[LAYER_MOVING] = 1 << LAYER_PART;
	desc.collides[LAYER_PART] = (1 << LAYER_STATIC) | (1 << LAYER_MOVING) | (1 << LAYER_PART);
	desc.broad[LAYER_MOVING] = desc.broad[LAYER_PART] = 1;
	/* (a body asleep when its points move under 6 cm/s for half a second) */
	desc.sleep_velocity = 0.06f;
	desc.sleep_time = 0.5f;
	desc.temporary_bytes = 1024 * 1024;
	desc.contact = contact;
	rukus_world *physics = rukus_world_create(&desc);
	if (!physics)
		return 0;
	the_world = new world();
	the_world->physics = physics;
	world_generation++;
	return 1;
}

void physics_jolt_destroy(void)
{
	if (!the_world)
		return;
	rukus_world_destroy(the_world->physics);
	delete the_world;
	the_world = nullptr;
	reserve.refusing = false;
	reserve_release();
}

int physics_jolt_exists(void)
{
	return the_world != nullptr;
}

#ifdef HALO_HALO2
/* (Halo 2 mode's own world, halo2/h2_physics_jolt.cpp) Rukus's memory
hooks and log set, once, as physics_jolt_create sets them; the hooks'
counts */
void physics_jolt_h2_register(void)
{
	register_hooks();
}

void physics_jolt_h2_memory(unsigned int *now, unsigned int *peak, unsigned int *allocations)
{
	*now = memory.now;
	*peak = memory.peak;
	*allocations = memory.allocations;
}
#endif

unsigned int physics_jolt_generation(void)
{
	return world_generation;
}

void physics_jolt_forget_meshes(void)
{
	level_let_go();
	if (!the_world)
		reserve_release();
}

int physics_jolt_out_of_memory(void)
{
	return reserve.out_of_memory;
}

void physics_jolt_refuse_allocations_after(unsigned int count)
{
	reserve.refuse_after = count;
}

int physics_jolt_add_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count)
{
	if (!the_world || triangle_count <= 0 || reserve.out_of_memory)
		return -1;
	/* (the same level as the last world's - made again after a checkpoint
	revert -: its mesh kept, not made again) */
	unsigned long long key = mesh_key(vertices, vertex_count, triangles, triangle_count);
	rukus_shape *shape;
	if (level_kept && key == level_kept_key)
		shape = level_kept;
	else
	{
		shape = mesh_shape(vertices, vertex_count, triangles, triangle_count);
		if (!shape)
			return -1;
		if (triangle_count > MESH_PIECE_TRIANGLES)
		{
			level_let_go();
			level_kept = shape;
			level_kept_key = key;
		}
	}
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	body.layer = LAYER_STATIC;
	int id = rukus_body_create(the_world->physics, &body);
	if (shape != level_kept)
		rukus_shape_release(shape);
	return id;
}

int physics_jolt_add_moving_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count,
	float const position[3], float const rotation[4])
{
	if (!the_world || triangle_count <= 0 || reserve.out_of_memory)
		return -1;
	rukus_shape *shape = mesh_shape(vertices, vertex_count, triangles, triangle_count);
	if (!shape)
		return -1;
	return add_moving(shape, position, rotation);
}

int physics_jolt_add_moving_hull(float const *points, int point_count, float convex_radius,
	float const position[3], float const rotation[4])
{
	if (!the_world || point_count < 4 || reserve.out_of_memory)
		return -1;
	rukus_shape *shape = rukus_shape_hull(points, point_count, convex_radius, nullptr);
	if (!shape)
		return -1;
	return add_moving(shape, position, rotation);
}

void physics_jolt_remove_body(int body)
{
	if (the_world)
		rukus_body_destroy(the_world->physics, body);
}

void physics_jolt_set_enabled(int body, int enabled)
{
	if (the_world)
		rukus_body_set_enabled(the_world->physics, body, enabled);
}

void physics_jolt_move(int body, float const position[3], float const rotation[4], float dt)
{
	if (!the_world || !rukus_body_enabled(the_world->physics, body))
		return;
	/* (one that has not moved - a parked vehicle, a closed door: within 2 mm
	and about a tenth of a degree - is left where it is, so it sleeps: a body
	moved each step stays awake, and one awake body costs a whole step) */
	rukus_body_move_kinematic(the_world->physics, body, position, rotation, dt, 0.002f, 1e-6f);
}

void physics_jolt_optimize(void)
{
	if (the_world)
		rukus_world_optimize(the_world->physics);
}

void physics_jolt_step(float dt, int collision_steps)
{
	if (!the_world || reserve.out_of_memory)
		return;
	auto started = std::chrono::steady_clock::now();
	rukus_world_step(the_world->physics, dt, collision_steps > 0 ? collision_steps : 1);
	the_world->step_us += (unsigned long long)std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now() - started).count();
	the_world->steps++;
}

void physics_jolt_get_stats(struct physics_jolt_stats *stats)
{
	std::memset(stats, 0, sizeof(*stats));
	stats->bytes_now = memory.now;
	stats->bytes_peak = memory.peak;
	stats->allocations = memory.allocations;
	if (!the_world)
		return;
	stats->bodies = rukus_world_body_count(the_world->physics);
	stats->active_bodies = rukus_world_active_bodies(the_world->physics);
	stats->step_ms_total = (float)(the_world->step_us / 1000.0);
	stats->steps = the_world->steps;
}

unsigned int physics_jolt_clock_us(void)
{
	return (unsigned int)std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

/* ---------- ragdolls */

int physics_jolt_rig_create(struct physics_jolt_rig_body const *in, int count, struct physics_jolt_rig_options const *options)
{
	static const struct physics_jolt_rig_options none = { 0, 0 };
	enum { MOST = 64 };
	struct rukus_rig_part parts[MOST];
	int made = 0, rig = -1;

	if (!options)
		options = &none;
	if (!the_world || count <= 0 || count > MOST || reserve.out_of_memory)
		return -1;
	if (!room_for(RAGDOLL_ROOM))
	{
		platform_log("rukus: no ragdoll: the C heap has no %u MB free in one piece", (unsigned)(RAGDOLL_ROOM >> 20));
		return -1;
	}
	for (int body = 0; body < count; body++)
	{
		if (in[body].parent >= body)
			return -1;
	}
	for (int body = 0; body < count; body++, made++)
	{
		struct physics_jolt_rig_body const *b = &in[body];
		struct rukus_rig_part *part = &parts[body];

		std::memset(part, 0, sizeof(*part));
		if (b->points && b->point_count >= 4)
			part->shape = rukus_shape_hull(b->points, b->point_count, 0.01f, nullptr);
		else
		{
			float small = std::min(b->half[0], std::min(b->half[1], b->half[2])), turn[4];
			rukus_shape *box = rukus_shape_box(b->half, small < 0.04f ? small * 0.5f : 0.02f, nullptr);

			rukus_quat_normalize(b->box_rotation, turn);
			part->shape = rukus_shape_transformed(box, b->box_centre, turn);
			rukus_shape_release(box);
		}
		if (!part->shape)
			goto done;
		part->parent = b->parent;
		memcpy(part->position, b->position, sizeof(part->position));
		memcpy(part->rotation, b->rotation, sizeof(part->rotation));
		memcpy(part->velocity, b->velocity, sizeof(part->velocity));
		memcpy(part->angular_velocity, b->angular_velocity, sizeof(part->angular_velocity));
		part->mass = b->mass;
		part->friction = b->friction;
		part->restitution = b->restitution;
		part->linear_damping = b->linear_damping;
		part->angular_damping = b->angular_damping;
		part->max_linear_velocity = 60.f;
		part->layer = LAYER_PART;
		/* (no ghost contacts on the level mesh's inner edges, which kicked a
		part lying still on uneven ground) */
		part->flags = RUKUS_BODY_EDGE_REMOVAL | (b->linear_cast ? RUKUS_BODY_LINEAR_CAST : 0);
		if (b->parent < 0 || b->joint == PHYSICS_JOLT_RIG_JOINT_NONE)
			continue;
		part->joint = b->joint == PHYSICS_JOLT_RIG_JOINT_HINGE ? RUKUS_JOINT_HINGE : RUKUS_JOINT_SWING_TWIST;
		memcpy(part->parent_axes, b->parent_axes, sizeof(part->parent_axes));
		memcpy(part->axes, b->axes, sizeof(part->axes));
		part->joint_friction = b->joint_friction;
		if (part->joint == RUKUS_JOINT_HINGE)
		{
			part->limits[0] = std::min(0.f, pin_angle(b->limits[0]));
			part->limits[1] = std::max(0.f, pin_angle(b->limits[1]));
		}
		else
		{
			for (int k = 0; k < 6; k++)
				part->limits[k] = pin_angle(b->limits[k]);
		}
	}
	{
		/* (parts joined, or overlapping as it died, never meet; nor parts two
		joints or fewer apart - a bone and the one above it, two on one
		joint -: only the limbs meet the trunk and each other, and the parts
		that pinched each other at a joint no longer fight it. The masses and
		inertia made steady for the joints - a part no more than 1:8 its
		parent, a parent's inertia at least its children's: Jolt's, from
		Havok's "Stop my constraints from blowing up") */
		struct rukus_rig_desc desc = { parts, count, options->velocity_steps, options->position_steps, 2 };
		rig = rukus_rig_create(the_world->physics, &desc);
	}
done:
	for (int body = 0; body < made; body++)
		rukus_shape_release(parts[body].shape);
	return rig;
}

void physics_jolt_rig_destroy(int ragdoll)
{
	if (the_world)
		rukus_rig_destroy(the_world->physics, ragdoll);
}

void physics_jolt_rig_get_body(int ragdoll, int body, float position[3], float rotation[4])
{
	if (!the_world)
		return;
	int id = rukus_rig_body(the_world->physics, ragdoll, body);
	if (id >= 0)
		rukus_body_get_transform(the_world->physics, id, position, rotation);
}

void physics_jolt_rig_add_velocity(int ragdoll, int body, float const velocity[3])
{
	if (!the_world)
		return;
	int id = rukus_rig_body(the_world->physics, ragdoll, body);
	if (id >= 0)
		rukus_body_add_velocity(the_world->physics, id, velocity);
}

void physics_jolt_rig_drive(int ragdoll, int body, float const position[3], float const rotation[4], float dt,
	float weight)
{
	if (!the_world)
		return;
	int id = rukus_rig_body(the_world->physics, ragdoll, body);
	if (id >= 0)
		rukus_body_drive(the_world->physics, id, position, rotation, dt, weight);
}

int physics_jolt_rig_active(int ragdoll)
{
	return the_world && rukus_rig_active(the_world->physics, ragdoll);
}

void physics_jolt_rig_set_active(int ragdoll, int active)
{
	if (the_world)
		rukus_rig_set_active(the_world->physics, ragdoll, active);
}

}
