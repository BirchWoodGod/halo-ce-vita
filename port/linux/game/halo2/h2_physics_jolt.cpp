/*
H2_PHYSICS_JOLT.CPP

h2_physics_jolt.h's C face on Rukus, Chupathingy's physics module
(port/third_party/rukus, MIT: Jolt Physics and its C interface, rukus.h;
the same copy the ragdolls use; nothing here calls Jolt itself) for Halo 2
mode's physics: the props (ragdolls_props.c) and the vehicles' rigid hulls
(h2_jolt_hull.c). A world of its own, apart from the ragdolls'
(physics_jolt.cpp): this one is the game's state on the machine that runs
the game. Three layers: the level (static), the props and hulls (they meet
everything), the units (kinematic: they meet the props only). Rukus's
memory hooks are physics_jolt.cpp's, set once for both worlds; its steps
run on the caller's thread. The tuning here (each contact's friction and
bounce, the solver's iterations, a body's rest) is BirchWood's, matched to
Halo 2's own numbers.

The same ABI rule as physics_jolt.h: ints, floats and pointers only.
*/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "h2_physics_jolt.h"
#include "rukus.h"

extern "C" void platform_log(const char *format, ...);
/* (physics_jolt.cpp, Halo 2 mode's builds) Rukus's memory hooks and log
set, once; the hooks' counts */
extern "C" void physics_jolt_h2_register(void);
extern "C" void physics_jolt_h2_memory(unsigned int *now, unsigned int *peak, unsigned int *allocations);

namespace
{

/* ---------- layers */

enum
{
	LAYER_STATIC = 0,
	LAYER_MOVING = 1,
	LAYER_UNIT = 2,
	/* (a prop's hanging part: meets nothing) */
	LAYER_SWING = 3,
	/* a player's pill (h2_player_body.c): meets the level alone */
	LAYER_PLAYER = 4,
};

/* (the hulls' contact notes, one step's; a hull body's user value is its
slot + 1) */
struct hull_notes
{
	h2_physics_jolt_contact contacts[256];
	int count;
	unsigned int touching[2];
	float level_friction = 0.6f, level_restitution = 0.f;
} hull;

struct prop_notes
{
	float level_friction = 0.9f, level_restitution = 0.2f;
} props;

/* (a prop body's user value: this bit) */
const unsigned int PROP_BODY = 0x80000000u;

/* one side's friction and restitution: a prop's shape's own, the level's,
else the body's */
void side_material(struct rukus_body_info const &body, float &friction, float &restitution)
{
	if ((body.user & PROP_BODY) && body.has_material)
	{
		friction = body.material.friction;
		restitution = body.material.restitution;
		return;
	}
	if (body.layer == LAYER_STATIC)
	{
		friction = props.level_friction;
		restitution = props.level_restitution;
		return;
	}
	friction = body.friction;
	restitution = body.restitution;
}

/* (a prop: the two sides' values combined as the square root of their
product) */
void prop_contact(struct rukus_contact const *c, float *friction, float *restitution)
{
	if (!((c->a.user | c->b.user) & PROP_BODY))
		return;
	float fa, ra, fb, rb;
	side_material(c->a, fa, ra);
	side_material(c->b, fb, rb);
	*friction = sqrtf(fa * fb);
	*restitution = sqrtf(ra * rb);
}

void hull_contact(struct rukus_contact const *c, float *friction, float *restitution)
{
	int slot_a = (c->a.user & PROP_BODY) ? -1 : (int)c->a.user - 1, slot_b = (c->b.user & PROP_BODY) ? -1 : (int)c->b.user - 1;
	bool hull_a = c->a.layer == LAYER_MOVING && slot_a >= 0, hull_b = c->b.layer == LAYER_MOVING && slot_b >= 0;

	if (c->a.user & PROP_BODY)
		hull_a = false;
	if (c->b.user & PROP_BODY)
		hull_b = false;
	if (!hull_a && !hull_b)
		return;
	/* (hull against level: the hull's shape's friction and restitution with
	the level's, the square root of the product) */
	if (hull_a != hull_b && !((c->a.user | c->b.user) & PROP_BODY))
	{
		struct rukus_body_info const &one = hull_a ? c->a : c->b;

		*friction = sqrtf(one.friction * hull.level_friction);
		*restitution = sqrtf(one.restitution * hull.level_restitution);
	}
	if (hull_a)
		hull.touching[slot_a >> 5] |= 1u << (slot_a & 31);
	if (hull_b)
		hull.touching[slot_b >> 5] |= 1u << (slot_b & 31);
	if (c->added)
	{
		float closing = c->closing_speed;

		for (int side = 0; side < 2; side++)
		{
			if (!(side ? hull_b : hull_a) || closing <= 0.f)
				continue;
			int index = hull.count++;

			if (index < (int)(sizeof(hull.contacts) / sizeof(hull.contacts[0])))
			{
				hull.contacts[index].slot = side ? slot_b : slot_a;
				hull.contacts[index].other = (side ? hull_a : hull_b) ? (side ? slot_a : slot_b) : -1;
				hull.contacts[index].speed = closing;
				for (int k = 0; k < 3; k++)
				{
					hull.contacts[index].point[k] = c->point[k];
					hull.contacts[index].normal[k] = side ? c->reversed_normal[k] : c->normal[k];
				}
			}
		}
	}
}

/* (a player's pill's user value: this bit and its slot) */
const unsigned int PLAYER_BODY = 0x40000000u;

struct h2_physics_jolt_player_contacts player_contacts[H2_PHYSICS_JOLT_PLAYER_SLOTS];

/* a player's pill on the level: kept for the game to read, no friction and
no bounce */
bool player_contact(struct rukus_contact const *c, float *friction, float *restitution)
{
	bool a_pill = c->a.layer == LAYER_PLAYER, b_pill = c->b.layer == LAYER_PLAYER;

	if (!a_pill && !b_pill)
		return false;
	struct rukus_body_info const &pill = a_pill ? c->a : c->b;
	int slot = (int)(pill.user & ~PLAYER_BODY);

	*friction = 0.f;
	*restitution = 0.f;
	if ((pill.user & PLAYER_BODY) && slot >= 0 && slot < H2_PHYSICS_JOLT_PLAYER_SLOTS)
	{
		struct h2_physics_jolt_player_contacts &kept = player_contacts[slot];
		int at = kept.count++;

		if (at < H2_PHYSICS_JOLT_PLAYER_CONTACTS)
		{
			/* (normal: from a toward b; out of the level is toward the pill) */
			float sign = a_pill ? -1.f : 1.f;

			kept.depth[at] = c->depth;
			for (int k = 0; k < 3; k++)
			{
				kept.normal[at][k] = sign * c->normal[k];
				kept.point[at][k] = c->point[k];
			}
		}
	}
	return true;
}

void contact(void *, struct rukus_contact const *c, float *friction, float *restitution)
{
	if (player_contact(c, friction, restitution))
		return;
	prop_contact(c, friction, restitution);
	hull_contact(c, friction, restitution);
}

/* ---------- the knobs (read once, at the first world's making):
HALO_JOLT_STEPS collision steps a tick (the game's 30 a second),
HALO_JOLT_VELOCITY_STEPS / HALO_JOLT_POSITION_STEPS the solver's iterations,
HALO_JOLT_SLEEP_VELOCITY / HALO_JOLT_SLEEP_TIME a body's rest */

struct knobs
{
	int collision_steps = 1;
	int velocity_steps = 6;
	int position_steps = 1;
	float sleep_velocity = 0.06f;
	float sleep_time = 0.5f;
	bool read = false;
} knob;

int knob_int(const char *name, int fallback, int low, int high)
{
	const char *value = getenv(name);
	int number;

	if (!value || !*value)
		return fallback;
	number = atoi(value);
	return number < low ? low : number > high ? high : number;
}

void knobs_read(void)
{
	knob.collision_steps = knob_int("HALO_JOLT_STEPS", knob.collision_steps, 1, 8);
	knob.velocity_steps = knob_int("HALO_JOLT_VELOCITY_STEPS", knob.velocity_steps, 1, 30);
	knob.position_steps = knob_int("HALO_JOLT_POSITION_STEPS", knob.position_steps, 0, 10);
	if (getenv("HALO_JOLT_SLEEP_VELOCITY"))
		knob.sleep_velocity = (float)atof(getenv("HALO_JOLT_SLEEP_VELOCITY"));
	if (getenv("HALO_JOLT_SLEEP_TIME"))
		knob.sleep_time = (float)atof(getenv("HALO_JOLT_SLEEP_TIME"));
	knob.read = true;
}

/* (h2_physics_jolt_add_mesh) the last level mesh made, and what it was made
from (mesh_key); h2_physics_jolt_forget_meshes lets it go */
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

/* a large mesh is made in spatial pieces of at most this many triangles
under one static compound, so its build never holds the whole at once */
const int MESH_PIECE_TRIANGLES = 4096;

struct world
{
	rukus_world *physics = nullptr;
	unsigned long long step_us = 0;
	unsigned int steps = 0;
};

world *the_world = nullptr;
unsigned int world_generation = 0;

void trace(const char *format, ...)
{
	char line[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	platform_log("h2 rukus: %s", line);
}

/* a body made: the caller's shape reference let go (the body holds its
own); the body's number, -1 none */
int add(struct rukus_body_desc const *body, rukus_shape *shape, const char *what)
{
	int id = rukus_body_create(the_world->physics, body);

	rukus_shape_release(shape);
	if (id < 0)
		trace("no %sbody (%d of at most %d)", what, rukus_world_body_count(the_world->physics),
			rukus_world_max_bodies(the_world->physics));
	return id;
}

/* (Halo 2's centre of mass: the shape's own moved to it, the body's origin
- the object's position - where it was); the caller's reference let go */
rukus_shape *centred(rukus_shape *whole, float const centre[3])
{
	float own[3], offset[3];

	rukus_shape_center_of_mass(whole, own);
	for (int k = 0; k < 3; k++)
		offset[k] = centre[k] - own[k];
	rukus_shape *shape = rukus_shape_offset_center_of_mass(whole, offset);
	rukus_shape_release(whole);
	return shape;
}

inline rukus_world *physics(void)
{
	return the_world ? the_world->physics : nullptr;
}

}

extern "C" {

int h2_physics_jolt_create(int maximum_bodies, float const gravity[3])
{
	h2_physics_jolt_destroy();
	physics_jolt_h2_register();
	if (!knob.read)
		knobs_read();
	struct rukus_world_desc desc;

	rukus_world_desc_init(&desc);
	desc.max_bodies = maximum_bodies;
	/* (pairs and contacts: what a few awake props need, not what every body
	at once might - the contacts' room is taken from the temporary allocator
	each step) */
	desc.max_body_pairs = 4096;
	desc.max_contact_constraints = 1024;
	memcpy(desc.gravity, gravity, sizeof(desc.gravity));
	/* (the props and hulls meet everything; the level and the units only
	those) */
	desc.collides[LAYER_STATIC] = (1 << LAYER_MOVING) | (1 << LAYER_PLAYER);
	desc.collides[LAYER_PLAYER] = 1 << LAYER_STATIC;
	desc.collides[LAYER_UNIT] = 1 << LAYER_MOVING;
	desc.collides[LAYER_MOVING] = (1 << LAYER_STATIC) | (1 << LAYER_MOVING) | (1 << LAYER_UNIT);
	desc.broad[LAYER_MOVING] = desc.broad[LAYER_UNIT] = desc.broad[LAYER_SWING] = desc.broad[LAYER_PLAYER] = 1;
	desc.velocity_steps = knob.velocity_steps;
	desc.position_steps = knob.position_steps;
	desc.sleep_velocity = knob.sleep_velocity;
	desc.sleep_time = knob.sleep_time;
	desc.temporary_bytes = 1024 * 1024;
	desc.contact = contact;
	rukus_world *made = rukus_world_create(&desc);
	if (!made)
		return 0;
	the_world = new world();
	the_world->physics = made;
	world_generation++;
	platform_log("h2 rukus: world for %d bodies: %d collision steps a tick, %d velocity and %d position iterations, "
		"sleep under %.3f m/s for %.2f s",
		maximum_bodies, knob.collision_steps, knob.velocity_steps, knob.position_steps,
		(double)knob.sleep_velocity, (double)knob.sleep_time);
	return 1;
}

void h2_physics_jolt_destroy(void)
{
	if (!the_world)
		return;
	rukus_world_destroy(the_world->physics);
	delete the_world;
	the_world = nullptr;
}

unsigned int h2_physics_jolt_generation(void)
{
	return world_generation;
}

void h2_physics_jolt_forget_meshes(void)
{
	level_let_go();
}

int h2_physics_jolt_exists(void)
{
	return the_world != nullptr;
}

int h2_physics_jolt_add_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count)
{
	if (!the_world || triangle_count <= 0)
		return -1;
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.layer = LAYER_STATIC;
	/* (a large mesh - a campaign level's structure and scenery, 78000
	triangles - is made in spatial pieces of MESH_PIECE_TRIANGLES, one after
	another, under one static compound. Every triangle is kept; the props and
	hulls remove the pieces' seams' edges as they do the triangles'
	(RUKUS_BODY_EDGE_REMOVAL)) */
	/* (the same level mesh as the last one made - the world made again
	after a revert: the props are the game state's, the level's mesh is not
	- kept, not made again) */
	unsigned long long key = mesh_key(vertices, vertex_count, triangles, triangle_count);
	if (level_kept && key == level_kept_key)
	{
		trace("mesh: %d triangles: the level's kept from before", triangle_count);
		body.shape = level_kept;
		return rukus_body_create(the_world->physics, &body);
	}
	/* (another level mesh - a switch to another structure BSP of the level:
	the kept one let go before this one is built, not held beside its build) */
	if (level_kept && key != level_kept_key && triangle_count > MESH_PIECE_TRIANGLES)
		level_let_go();
	struct rukus_mesh_options options = { MESH_PIECE_TRIANGLES, nullptr, nullptr };
	rukus_shape *whole = rukus_shape_mesh(vertices, vertex_count, triangles, triangle_count, &options);
	if (!whole)
		return -1;
	bool pieces = triangle_count > MESH_PIECE_TRIANGLES;
	if (pieces)
		trace("mesh: %d triangles made in %d pieces of %d at most", triangle_count, rukus_shape_mesh_last_pieces(),
			MESH_PIECE_TRIANGLES);
	body.shape = whole;
	int id = rukus_body_create(the_world->physics, &body);
	/* (a level's, in pieces: kept for the next world of this map) */
	if (pieces)
	{
		level_let_go();
		level_kept = whole;
		level_kept_key = key;
	}
	else
		rukus_shape_release(whole);
	return id;
}

int h2_physics_jolt_add_body(struct h2_physics_jolt_body_desc const *desc)
{
	if (!the_world)
		return -1;
	rukus_shape *shape;
	if (desc->point_count >= 4)
	{
		shape = rukus_shape_hull(desc->points, desc->point_count, desc->convex_radius, nullptr);
		if (!shape)
			return -1;
	}
	else if (desc->radius > 0.f && desc->half_height > 0.f)
	{
		float turn[4] = { 0.f, 0.f, 0.f, 1.f };
		static const float x[3] = { 1.f, 0.f, 0.f }, z[3] = { 0.f, 0.f, 1.f };
		const float half_turn = 0.5f * 3.14159265358979323846f;
		rukus_shape *inner;
		if (desc->cylinder_axis >= 0)
		{
			/* (Rukus's cylinder stands along Y) */
			if (desc->cylinder_axis == 0)
				rukus_quat_rotation(z, -half_turn, turn);
			else if (desc->cylinder_axis == 2)
				rukus_quat_rotation(x, half_turn, turn);
			inner = rukus_shape_cylinder(desc->half_height, desc->radius,
				desc->convex_radius < desc->radius ? desc->convex_radius : 0.5f * desc->radius);
		}
		else
		{
			/* (a capsule upright: along Z, the game's up) */
			rukus_quat_rotation(x, half_turn, turn);
			inner = rukus_shape_capsule(desc->half_height, desc->radius, nullptr);
		}
		shape = rukus_shape_transformed(inner, desc->centre, turn);
		rukus_shape_release(inner);
		if (!shape)
			return -1;
	}
	else
	{
		trace("no shape: %d points, radius %g, half height %g", desc->point_count, desc->radius, desc->half_height);
		return -1;
	}
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	memcpy(body.position, desc->position, sizeof(body.position));
	memcpy(body.rotation, desc->rotation, sizeof(body.rotation));
	body.motion = desc->motion == H2_PHYSICS_JOLT_DYNAMIC ? RUKUS_DYNAMIC :
		desc->motion == H2_PHYSICS_JOLT_KINEMATIC ? RUKUS_KINEMATIC : RUKUS_STATIC;
	body.layer = desc->motion == H2_PHYSICS_JOLT_DYNAMIC ? LAYER_MOVING :
		desc->motion == H2_PHYSICS_JOLT_KINEMATIC ? LAYER_UNIT : LAYER_STATIC;
	body.friction = desc->friction;
	body.restitution = desc->restitution;
	body.linear_damping = desc->linear_damping;
	body.angular_damping = desc->angular_damping;
	if (desc->motion == H2_PHYSICS_JOLT_DYNAMIC)
	{
		body.flags |= RUKUS_BODY_LINEAR_CAST;
		if (desc->mass > 0.f)
		{
			body.mass_mode = RUKUS_MASS_GIVEN;
			body.mass = desc->mass;
		}
	}
	if (desc->motion == H2_PHYSICS_JOLT_KINEMATIC)
		body.flags |= RUKUS_BODY_KINEMATIC_MEETS_DYNAMIC_ONLY;
	if (desc->start_active)
		body.flags |= RUKUS_BODY_START_ACTIVE;
	return add(&body, shape, "");
}

int h2_physics_jolt_add_hull(struct h2_physics_jolt_hull_desc const *desc)
{
	if (!the_world || desc->shape_count < 1 || desc->shape_count > H2_PHYSICS_JOLT_HULL_SHAPES)
		return -1;
	struct rukus_compound_part parts[H2_PHYSICS_JOLT_HULL_SHAPES];
	int made = 0;
	rukus_shape *whole = nullptr;

	for (int shape = 0; shape < desc->shape_count; shape++, made++)
	{
		std::memset(&parts[shape], 0, sizeof(parts[shape]));
		parts[shape].rotation[3] = 1.f;
		parts[shape].shape = rukus_shape_hull(desc->vertices + 3 * desc->first[shape], desc->count[shape],
			desc->convex_radius, nullptr);
		if (!parts[shape].shape)
		{
			trace("hull shape %d: none", shape);
			break;
		}
	}
	if (made == desc->shape_count)
		whole = rukus_shape_compound(parts, made);
	for (int shape = 0; shape < made; shape++)
		rukus_shape_release(parts[shape].shape);
	if (!whole)
		return -1;
	rukus_shape *shape = centred(whole, desc->centre);
	if (!shape)
		return -1;
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	memcpy(body.position, desc->position, sizeof(body.position));
	memcpy(body.rotation, desc->rotation, sizeof(body.rotation));
	body.motion = RUKUS_DYNAMIC;
	body.layer = LAYER_MOVING;
	body.friction = desc->friction;
	body.restitution = desc->restitution;
	body.linear_damping = desc->linear_damping;
	body.angular_damping = desc->angular_damping;
	body.gravity_factor = desc->gravity_factor;
	body.flags = RUKUS_BODY_LINEAR_CAST | RUKUS_BODY_NEVER_SLEEP | RUKUS_BODY_EDGE_REMOVAL | RUKUS_BODY_START_ACTIVE;
	body.user = (unsigned int)(desc->slot + 1);
	body.mass_mode = RUKUS_MASS_AND_INERTIA_GIVEN;
	body.mass = desc->mass;
	memcpy(body.inertia, desc->inertia, sizeof(body.inertia));
	return add(&body, shape, "hull ");
}

int h2_physics_jolt_add_prop(struct h2_physics_jolt_prop_desc const *desc)
{
	if (!the_world || desc->shape_count < 1 || !(desc->mass > 0.f))
		return -1;
	enum { MOST = 64 };
	struct rukus_compound_part parts[MOST];
	int count = 0;
	rukus_shape *single = nullptr, *whole = nullptr;
	float single_at[3] = { 0.f, 0.f, 0.f }, single_turn[4] = { 0.f, 0.f, 0.f, 1.f };

	for (int index = 0; index < desc->shape_count && count < MOST; index++)
	{
		h2_physics_jolt_shape const *in = &desc->shapes[index];
		struct rukus_material material = { in->friction, in->restitution };
		rukus_shape *shape = nullptr;
		float at[3] = { 0.f, 0.f, 0.f }, turn[4] = { 0.f, 0.f, 0.f, 1.f };
		switch (in->type)
		{
		case H2_PHYSICS_JOLT_SHAPE_SPHERE:
			if (!(in->radius > 0.f))
				continue;
			shape = rukus_shape_sphere(in->radius, &material);
			memcpy(at, in->a, sizeof(at));
			break;
		case H2_PHYSICS_JOLT_SHAPE_PILL:
			if (!(in->radius > 0.f))
				continue;
			/* (a sphere when its ends meet; else a capsule along a..b) */
			shape = rukus_shape_capsule_between(in->a, in->b, in->radius, &material, at, turn);
			break;
		case H2_PHYSICS_JOLT_SHAPE_BOX:
		{
			/* (Havok's box its half extents, its radius about them: Rukus's
			its outside, rounded inside by the radius - the same solid) */
			float half[3] = { in->half[0] + in->radius, in->half[1] + in->radius, in->half[2] + in->radius };
			float least = std::min(half[0], std::min(half[1], half[2]));
			if (!(least > 0.f))
				continue;
			/* (0.05: the engine's own convex radius) */
			float rounding = in->radius > 0.f ? in->radius : std::min(0.05f, 0.5f * least);
			shape = rukus_shape_box(half, std::min(rounding, 0.5f * least), &material);
			memcpy(at, in->centre, sizeof(at));
			rukus_quat_normalize(in->rotation, turn);
			break;
		}
		case H2_PHYSICS_JOLT_SHAPE_HULL:
			if (in->point_count < 4)
				continue;
			/* (the points are the hull's outside; Havok's radius, when there is
			one, already put out from them by the caller) */
			shape = rukus_shape_hull(in->points, in->point_count, in->radius > 0.f ? in->radius : 0.02f, &material);
			if (!shape)
			{
				trace("prop hull: none");
				continue;
			}
			break;
		default:
			continue;
		}
		if (!shape)
			continue;
		if (desc->shape_count == 1)
		{
			single = shape;
			memcpy(single_at, at, sizeof(single_at));
			memcpy(single_turn, turn, sizeof(single_turn));
		}
		else
		{
			parts[count].shape = shape;
			memcpy(parts[count].position, at, sizeof(at));
			memcpy(parts[count].rotation, turn, sizeof(turn));
			count++;
		}
	}
	if (single)
	{
		float at_length = single_at[0] * single_at[0] + single_at[1] * single_at[1] + single_at[2] * single_at[2];
		float turn_off = single_turn[0] * single_turn[0] + single_turn[1] * single_turn[1] +
			single_turn[2] * single_turn[2] + (single_turn[3] - 1.f) * (single_turn[3] - 1.f);
		if (at_length <= 1.0e-12f && turn_off <= 1.0e-12f)
			whole = single;
		else
		{
			whole = rukus_shape_transformed(single, single_at, single_turn);
			rukus_shape_release(single);
		}
	}
	else
	{
		if (count == 0)
			return -1;
		whole = rukus_shape_compound(parts, count);
		for (int index = 0; index < count; index++)
			rukus_shape_release(parts[index].shape);
		if (!whole)
			return -1;
	}
	/* (Halo 2's centre of mass) */
	rukus_shape *shape = centred(whole, desc->centre);
	if (!shape)
		return -1;
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	memcpy(body.position, desc->position, sizeof(body.position));
	memcpy(body.rotation, desc->rotation, sizeof(body.rotation));
	body.motion = RUKUS_DYNAMIC;
	body.layer = LAYER_MOVING;
	/* (the body's own: what a contact the callback does not change takes) */
	body.friction = desc->shapes[0].friction;
	body.restitution = desc->shapes[0].restitution;
	body.linear_damping = desc->linear_damping;
	body.angular_damping = desc->angular_damping;
	body.flags = RUKUS_BODY_LINEAR_CAST | RUKUS_BODY_EDGE_REMOVAL | RUKUS_BODY_SHAPE_MATERIALS;
	body.user = PROP_BODY;
	body.mass_mode = RUKUS_MASS_AND_INERTIA_GIVEN;
	body.mass = desc->mass;
	{
		float const *i = desc->inertia;

		/* (no tensor in the tag: the shapes' own at Halo 2's mass) */
		if (!(i[0] > 0.f && i[4] > 0.f && i[8] > 0.f))
			rukus_shape_inertia(shape, desc->mass, body.inertia);
		else
			memcpy(body.inertia, i, sizeof(body.inertia));
	}
	return add(&body, shape, "prop ");
}

int h2_physics_jolt_add_swing_body(float const centre[3], float mass, float inertia, float damping)
{
	if (!the_world || !(mass > 0.f) || !(inertia > 0.f))
		return -1;
	rukus_shape *shape = rukus_shape_sphere(0.05f, nullptr);
	if (!shape)
		return -1;
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	memcpy(body.position, centre, sizeof(body.position));
	body.motion = RUKUS_DYNAMIC;
	body.layer = LAYER_SWING;
	/* (a slow swing is not at rest: the props put it to sleep) */
	body.flags = RUKUS_BODY_NEVER_SLEEP;
	body.linear_damping = damping;
	body.angular_damping = damping;
	body.mass_mode = RUKUS_MASS_AND_INERTIA_GIVEN;
	body.mass = mass;
	body.inertia[0] = body.inertia[4] = body.inertia[8] = inertia;
	return add(&body, shape, "swing ");
}

int h2_physics_jolt_add_player_body(int slot, float radius, float half_height, float mass, float const centre[3], int seams)
{
	if (!the_world || slot < 0 || slot >= H2_PHYSICS_JOLT_PLAYER_SLOTS || radius <= 0.f)
		return -1;
	/* (a capsule upright: along Z, the game's up; a ball when it has no middle) */
	float x[3] = { 1.f, 0.f, 0.f }, none[3] = { 0.f, 0.f, 0.f }, turn[4];
	rukus_shape *inner = half_height > 1e-3f ? rukus_shape_capsule(half_height, radius, nullptr) :
		rukus_shape_sphere(radius, nullptr);

	if (!inner)
		return -1;
	rukus_quat_rotation(x, 1.5707963f, turn);
	rukus_shape *shape = rukus_shape_transformed(inner, none, turn);
	rukus_shape_release(inner);
	if (!shape)
		return -1;
	struct rukus_body_desc body;

	rukus_body_desc_init(&body);
	body.shape = shape;
	memcpy(body.position, centre, sizeof(body.position));
	body.motion = RUKUS_DYNAMIC;
	body.layer = LAYER_PLAYER;
	body.flags = RUKUS_BODY_NEVER_SLEEP | RUKUS_BODY_START_ACTIVE | (seams ? 0 : RUKUS_BODY_EDGE_REMOVAL);
	body.friction = 0.f;
	body.restitution = 0.f;
	body.linear_damping = 0.f;
	body.angular_damping = 0.f;
	body.gravity_factor = 0.f;
	body.mass_mode = RUKUS_MASS_GIVEN;
	body.mass = mass;
	body.user = PLAYER_BODY | (unsigned int)slot;
	memset(&player_contacts[slot], 0, sizeof(player_contacts[slot]));
	return add(&body, shape, "player ");
}

void h2_physics_jolt_take_player_contacts(int slot, struct h2_physics_jolt_player_contacts *contacts)
{
	if (slot < 0 || slot >= H2_PHYSICS_JOLT_PLAYER_SLOTS)
	{
		memset(contacts, 0, sizeof(*contacts));
		return;
	}
	*contacts = player_contacts[slot];
	memset(&player_contacts[slot], 0, sizeof(player_contacts[slot]));
}

/* a point (a direction: point 0) of the world in a body's frame */
static void to_body(int body, float const in[3], int point, float out[3])
{
	float at[3] = { 0.f, 0.f, 0.f }, q[4] = { 0.f, 0.f, 0.f, 1.f };

	if (body >= 0)
		rukus_body_get_transform(physics(), body, at, q);
	float v[3] = { in[0] - (point ? at[0] : 0.f), in[1] - (point ? at[1] : 0.f), in[2] - (point ? at[2] : 0.f) };
	/* (turned by the conjugate: v + 2 w (u x v) + 2 u x (u x v), u = -q.xyz) */
	float u[3] = { -q[0], -q[1], -q[2] }, w = q[3];
	float c[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
	float d[3] = { u[1] * c[2] - u[2] * c[1], u[2] * c[0] - u[0] * c[2], u[0] * c[1] - u[1] * c[0] };

	for (int k = 0; k < 3; k++)
		out[k] = v[k] + 2.f * (w * c[k] + d[k]);
}

int h2_physics_jolt_add_joint(struct h2_physics_jolt_joint_desc const *desc)
{
	if (!the_world || desc->body < 0)
		return -1;
	struct rukus_joint_desc joint;

	rukus_joint_desc_init(&joint);
	joint.kind = desc->kind == H2_PHYSICS_JOLT_JOINT_HINGE ? RUKUS_JOINT_HINGE : RUKUS_JOINT_SWING_TWIST;
	joint.body_a = desc->body;
	joint.body_b = desc->parent >= 0 ? desc->parent : -1;
	to_body(joint.body_a, desc->pivot, 1, joint.pivot_a);
	to_body(joint.body_a, desc->axis, 0, joint.axis_a);
	to_body(joint.body_a, desc->normal, 0, joint.normal_a);
	to_body(joint.body_b, desc->pivot, 1, joint.pivot_b);
	to_body(joint.body_b, desc->parent_axis, 0, joint.axis_b);
	to_body(joint.body_b, desc->parent_normal, 0, joint.normal_b);
	joint.limited = 1;
	memcpy(joint.limits, desc->limits, sizeof(joint.limits));
	return rukus_joint_create(physics(), &joint);
}

void h2_physics_jolt_remove_joint(int joint)
{
	if (the_world && joint >= 0)
		rukus_joint_destroy(physics(), joint);
}

void h2_physics_jolt_prop_material(float friction, float restitution)
{
	props.level_friction = friction;
	props.level_restitution = restitution;
}

void h2_physics_jolt_hull_material(float friction, float restitution)
{
	hull.level_friction = friction;
	hull.level_restitution = restitution;
}

void h2_physics_jolt_add_angular_impulse(int body, float const impulse[3])
{
	rukus_body_add_angular_impulse(physics(), body, impulse);
}

float h2_physics_jolt_ray(float const origin[3], float const direction[3])
{
	return the_world ? rukus_world_ray(the_world->physics, origin, direction) : -1.f;
}

int h2_physics_jolt_take_contacts(struct h2_physics_jolt_contact *contacts, int most)
{
	int count = hull.count < (int)(sizeof(hull.contacts) / sizeof(hull.contacts[0])) ? hull.count :
		(int)(sizeof(hull.contacts) / sizeof(hull.contacts[0]));

	if (count > most)
		count = most;
	memcpy(contacts, hull.contacts, sizeof(contacts[0]) * (size_t)count);
	return count;
}

int h2_physics_jolt_hull_touching(int slot)
{
	return slot >= 0 && slot < H2_PHYSICS_JOLT_HULLS && (hull.touching[slot >> 5] >> (slot & 31)) & 1;
}

void h2_physics_jolt_remove_body(int body)
{
	rukus_body_destroy(physics(), body);
}

void h2_physics_jolt_optimize(void)
{
	if (the_world)
		rukus_world_optimize(the_world->physics);
}

void h2_physics_jolt_set_transform(int body, float const position[3], float const rotation[4], int activate)
{
	rukus_body_set_transform(physics(), body, position, rotation, activate);
}

void h2_physics_jolt_move_kinematic(int body, float const position[3], float const rotation[4], float dt)
{
	/* (a parked vehicle - within 2 mm and about a tenth of a degree of
	where its body is, the game's own settling -: left where it is, so it
	sleeps; a kinematic body moved each tick stays awake, and one awake body
	costs a whole step's work) */
	rukus_body_move_kinematic(physics(), body, position, rotation, dt, 0.002f, 1e-6f);
}

void h2_physics_jolt_get_transform(int body, float position[3], float rotation[4])
{
	rukus_body_get_transform(physics(), body, position, rotation);
}

void h2_physics_jolt_get_velocity(int body, float linear[3], float angular[3])
{
	rukus_body_get_velocity(physics(), body, linear, angular);
}

void h2_physics_jolt_set_velocity(int body, float const linear[3], float const angular[3])
{
	rukus_body_set_velocity(physics(), body, linear, angular);
}

void h2_physics_jolt_add_impulse(int body, float const impulse[3], float const point[3])
{
	rukus_body_add_impulse(physics(), body, impulse, point);
}

float h2_physics_jolt_mass(int body)
{
	return rukus_body_mass(physics(), body);
}

void h2_physics_jolt_activate(int body)
{
	rukus_body_activate(physics(), body);
}

void h2_physics_jolt_deactivate(int body)
{
	rukus_body_deactivate(physics(), body);
}

int h2_physics_jolt_active(int body)
{
	return rukus_body_active(physics(), body);
}

void h2_physics_jolt_set_enabled(int body, int enabled)
{
	rukus_body_set_enabled(physics(), body, enabled);
}

void h2_physics_jolt_step(float dt, int collision_steps)
{
	if (!the_world)
		return;
	if (collision_steps <= 0)
		collision_steps = knob.collision_steps;
	hull.count = 0;
	hull.touching[0] = hull.touching[1] = 0;
	/* (no body awake: nothing a step could move, and a body asleep stays so
	until something wakes it; the hulls' notes are cleared above as for any
	step) */
	if (rukus_world_active_bodies(the_world->physics) == 0)
	{
		the_world->steps++;
		return;
	}
	auto started = std::chrono::steady_clock::now();
	rukus_world_step(the_world->physics, dt, collision_steps);
	the_world->step_us += (unsigned long long)std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now() - started).count();
	the_world->steps++;
}

void h2_physics_jolt_get_stats(struct h2_physics_jolt_stats *stats)
{
	std::memset(stats, 0, sizeof(*stats));
	physics_jolt_h2_memory(&stats->bytes_now, &stats->bytes_peak, &stats->allocations);
	if (!the_world)
		return;
	stats->bodies = rukus_world_body_count(the_world->physics);
	stats->active_bodies = rukus_world_active_bodies(the_world->physics);
	stats->step_ms_total = (float)(the_world->step_us / 1000.0);
	stats->steps = the_world->steps;
}

}
