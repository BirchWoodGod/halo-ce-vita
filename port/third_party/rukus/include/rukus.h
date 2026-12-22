/*
rukus.h: Rukus's C interface.

Rukus is a physics module built on Jolt Physics (Jorrit Rouwe and
contributors, MIT; Jolt/ in this repository). This header is the only part
a game sees: worlds, shapes, bodies, ragdoll rigs and their joints, and the
queries the games ask. Nothing here names a Jolt type.

Rules for every function and structure here:
- Only ints, unsigned ints, floats and pointers cross it (and size_t in
  the memory hooks): no double, no 64-bit integer, no long, no structure
  passed or returned by value. A
  caller built with another ABI's rules for those (an old console's, a
  32-bit game's) can still call it.
- Units are the caller's (Rukus was tuned in metres, kilograms and
  seconds). Rotations are quaternions x y z w. Matrices are 3x3, row major.
- Worlds are stepped on the caller's thread; one thread at a time per
  world.
- A body or a rig is an int, >= 0; -1 means none. Numbers are per world and
  not reused within a world's life.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#ifndef RUKUS_H
#define RUKUS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RUKUS_VERSION_MAJOR 0
#define RUKUS_VERSION_MINOR 2

typedef struct rukus_world rukus_world;
typedef struct rukus_shape rukus_shape;

/* ---------- the library */

/* the memory and log hooks, set once by rukus_init (any hook NULL: the C
heap's, or no log). reallocate gets the block's old size. log gets one
line, without a newline. */
struct rukus_hooks
{
	void *(*allocate)(size_t size);
	void *(*reallocate)(void *block, size_t old_size, size_t new_size);
	void (*free)(void *block);
	void *(*aligned_allocate)(size_t size, size_t alignment);
	void (*aligned_free)(void *block);
	void (*log)(const char *line);
};

/* the library ready (its hooks set, its types registered); only the first
call does anything; 1 done */
int rukus_init(struct rukus_hooks const *hooks);
int rukus_initialized(void);

/* ---------- math helpers: the engine's own math, so a caller's rotation is
bit for bit what the engine would have made itself */
void rukus_quat_normalize(float const in[4], float out[4]);
/* the shortest turn taking direction from to direction to (both unit) */
void rukus_quat_from_to(float const from[3], float const to[3], float out[4]);
/* a turn of angle radians about axis (unit) */
void rukus_quat_rotation(float const axis[3], float angle, float out[4]);

/* ---------- shapes

A shape's rotation (rukus_shape_transformed, a compound's parts) is used as
given and must be unit length (rukus_quat_normalize); a body's and a rig
part's are normalized by Rukus.

A shape is counted: each rukus_shape_* that makes one hands back one
reference, released with rukus_shape_release. A shape put into another
shape, or into a body, is held by it, so the caller may release its own
reference at once. NULL: none made (the reason logged). */

/* a friction and restitution of a shape's own, which a world's contact
callback sees (rukus_contact.material) */
struct rukus_material
{
	float friction, restitution;
};

/* (material: NULL none) */
rukus_shape *rukus_shape_sphere(float radius, struct rukus_material const *material);
/* a box of half extents half, its edges rounded inside by convex_radius */
rukus_shape *rukus_shape_box(float const half[3], float convex_radius, struct rukus_material const *material);
/* a capsule along Y: half_height the half length of its middle segment */
rukus_shape *rukus_shape_capsule(float half_height, float radius, struct rukus_material const *material);
/* a capsule (a pill) about the segment a..b, as a shape to place at
position, turned by rotation (the capsule's Y along a..b); a sphere at the
middle when a and b are under 1e-4 apart */
rukus_shape *rukus_shape_capsule_between(float const a[3], float const b[3], float radius,
	struct rukus_material const *material, float position[3], float rotation[4]);
/* a cylinder along Y */
rukus_shape *rukus_shape_cylinder(float half_height, float radius, float convex_radius);
/* the convex hull of point_count points (x y z each; 4 or more for a
solid: too few, or all in a plane, and none is made) */
rukus_shape *rukus_shape_hull(float const *points, int point_count, float convex_radius,
	struct rukus_material const *material);
/* shape moved to position and turned by rotation in the new shape's frame */
rukus_shape *rukus_shape_transformed(rukus_shape *shape, float const position[3], float const rotation[4]);

struct rukus_compound_part
{
	rukus_shape *shape;
	float position[3], rotation[4];
};
/* the parts, fixed together */
rukus_shape *rukus_shape_compound(struct rukus_compound_part const *parts, int count);

/* a static triangle mesh: vertices x y z, triangles three vertex indices
each, counter-clockwise seen from the front (an index out of range reads as
0). A mesh of more than piece_triangles triangles (> 0) is made in spatial
pieces of at most that many, each split at the median of its triangles'
centres along its longest side, under one compound: a mesh's build holds
some 250 bytes a triangle at once, and pieces keep that small. stop, when
given, is asked before each piece: nonzero stops the build (NULL made). A
piece all of degenerate triangles is left out. */
struct rukus_mesh_options
{
	int piece_triangles;
	int (*stop)(void *context);
	void *context;
};
rukus_shape *rukus_shape_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count,
	struct rukus_mesh_options const *options);
/* (the number of pieces the last rukus_shape_mesh made: 1 when it made one) */
int rukus_shape_mesh_last_pieces(void);

/* shape with its centre of mass moved by offset (the shape where it was) */
rukus_shape *rukus_shape_offset_center_of_mass(rukus_shape *shape, float const offset[3]);
void rukus_shape_center_of_mass(rukus_shape const *shape, float center[3]);
/* the shape's inertia (about its centre of mass) at mass, from its volume */
void rukus_shape_inertia(rukus_shape const *shape, float mass, float inertia[9]);
void rukus_shape_release(rukus_shape *shape);

/* ---------- worlds

A world's bodies sit in object layers (0..RUKUS_LAYERS-1). Two bodies can
meet only when each layer's collides mask has the other's bit. A layer's
broad value groups it for the broad phase: 0 for what never moves, 1 for
the rest. */
enum
{
	RUKUS_LAYERS = 16,
};

struct rukus_contact;

/* called during rukus_world_step for each touching pair's contact, new
(added 1) or kept from the last step (added 0): it may change the pair's
combined friction and restitution, which come in as the engine's defaults
(friction the square root of the product, restitution the larger). */
typedef void (*rukus_contact_callback)(void *context, struct rukus_contact const *contact, float *friction,
	float *restitution);

struct rukus_body_info
{
	int layer;
	int motion;
	unsigned int user;
	float friction, restitution;
	/* the material of the shape part touching, from the shape's own
	(rukus_shape_* material); has_material 0: the shape has none there */
	int has_material;
	struct rukus_material material;
};

struct rukus_contact
{
	int added;
	struct rukus_body_info a, b;
	/* the first contact point, on a, and the normal from a toward b (the
	world); reversed_normal the normal from b toward a, as the engine
	negates it */
	float point[3], normal[3], reversed_normal[3];
	/* the speed a's and b's points at point close along normal (> 0 toward
	each other) */
	float closing_speed;
	/* how far the two are inside each other along normal at their deepest
	point (> 0 overlapping, < 0 a gap still open) */
	float depth;
};

struct rukus_world_desc
{
	int max_bodies;
	/* (0: 4096 and 1024) */
	int max_body_pairs, max_contact_constraints;
	float gravity[3];
	unsigned short collides[RUKUS_LAYERS];
	unsigned char broad[RUKUS_LAYERS];
	/* the solver's iterations (0: the engine's 10 and 2) */
	int velocity_steps, position_steps;
	/* a body asleep when its points move under sleep_velocity for sleep_time
	(0: the engine's 0.03 m/s and 0.5 s) */
	float sleep_velocity, sleep_time;
	/* the step's fixed temporary memory, bytes (0: 1 MB); past it a step's
	extra blocks come from the hooks */
	unsigned int temporary_bytes;
	rukus_contact_callback contact;
	void *contact_context;
};

/* a desc of the defaults: nothing collides */
void rukus_world_desc_init(struct rukus_world_desc *desc);
rukus_world *rukus_world_create(struct rukus_world_desc const *desc);
void rukus_world_destroy(rukus_world *world);
/* dt seconds on, in collision_steps steps (at least 1) */
void rukus_world_step(rukus_world *world, float dt, int collision_steps);
/* after the static bodies and the first others are in */
void rukus_world_optimize(rukus_world *world);
int rukus_world_body_count(rukus_world const *world);
int rukus_world_max_bodies(rukus_world const *world);
int rukus_world_active_bodies(rukus_world const *world);
/* a ray from origin along direction (its length the ray's) against every
body: the fraction of it to the first hit, -1 none */
float rukus_world_ray(rukus_world *world, float const origin[3], float const direction[3]);

/* ---------- bodies */
enum
{
	RUKUS_STATIC = 0,
	RUKUS_KINEMATIC,
	RUKUS_DYNAMIC,
};

enum
{
	/* the mass and inertia from the shape (its volume at 1000 kg/m^3) */
	RUKUS_MASS_FROM_SHAPE = 0,
	/* mass given, the inertia the shape's at that mass */
	RUKUS_MASS_GIVEN,
	/* mass and inertia given */
	RUKUS_MASS_AND_INERTIA_GIVEN,
};

enum
{
	/* continuous collision: a fast body does not pass through a thin wall */
	RUKUS_BODY_LINEAR_CAST = 1 << 0,
	RUKUS_BODY_NEVER_SLEEP = 1 << 1,
	/* no ghost contacts on a mesh's inner edges */
	RUKUS_BODY_EDGE_REMOVAL = 1 << 2,
	/* (a kinematic body) meets only dynamic bodies */
	RUKUS_BODY_KINEMATIC_MEETS_DYNAMIC_ONLY = 1 << 3,
	RUKUS_BODY_START_ACTIVE = 1 << 4,
	/* made but not in the world (rukus_body_set_enabled) */
	RUKUS_BODY_START_DISABLED = 1 << 5,
	/* the contact callback is given this body's shape materials
	(rukus_body_info.material) */
	RUKUS_BODY_SHAPE_MATERIALS = 1 << 6,
};

struct rukus_body_desc
{
	rukus_shape *shape;
	float position[3], rotation[4];
	int motion;
	int layer;
	int flags;
	float friction, restitution;
	float linear_damping, angular_damping;
	float gravity_factor;
	/* (0: the engine's 500) */
	float max_linear_velocity;
	int mass_mode;
	float mass;
	float inertia[9];
	/* the solver's iterations for this body (0: the world's) */
	int velocity_steps, position_steps;
	unsigned int user;
};

/* a desc of the engine's defaults (friction 0.2, damping 0.05, gravity 1,
mass from the shape, identity rotation) */
void rukus_body_desc_init(struct rukus_body_desc *desc);
int rukus_body_create(rukus_world *world, struct rukus_body_desc const *desc);
void rukus_body_destroy(rukus_world *world, int body);
/* in the world or out of it (not stepped, not met, kept) */
void rukus_body_set_enabled(rukus_world *world, int body, int enabled);
int rukus_body_enabled(rukus_world const *world, int body);
void rukus_body_get_transform(rukus_world *world, int body, float position[3], float rotation[4]);
void rukus_body_set_transform(rukus_world *world, int body, float const position[3], float const rotation[4],
	int activate);
/* a kinematic body moved to position and rotation over dt. When it is
already within settle_distance and settle_rotation (the squared length of
the quaternions' difference) of there, it is not moved and its velocity
stops, so it may sleep (0 and 0: always moved). */
void rukus_body_move_kinematic(rukus_world *world, int body, float const position[3], float const rotation[4],
	float dt, float settle_distance, float settle_rotation);
/* (either may be NULL) */
void rukus_body_get_velocity(rukus_world *world, int body, float linear[3], float angular[3]);
void rukus_body_set_velocity(rukus_world *world, int body, float const linear[3], float const angular[3]);
/* the velocity changed by linear, the body woken */
void rukus_body_add_velocity(rukus_world *world, int body, float const linear[3]);
/* an impulse (mass x velocity) at point (NULL: the centre of mass) */
void rukus_body_add_impulse(rukus_world *world, int body, float const impulse[3], float const point[3]);
/* an angular impulse (kg m^2 / s) */
void rukus_body_add_angular_impulse(rukus_world *world, int body, float const impulse[3]);
/* a dynamic body's mass; 0 any other */
float rukus_body_mass(rukus_world *world, int body);
void rukus_body_activate(rukus_world *world, int body);
void rukus_body_deactivate(rukus_world *world, int body);
int rukus_body_active(rukus_world *world, int body);
/* a body pulled toward position and rotation: its velocity and spin turned
weight of the way (0..1) toward those that bring it there in dt, woken */
void rukus_body_drive(rukus_world *world, int body, float const position[3], float const rotation[4], float dt,
	float weight);

/* ---------- ragdoll rigs

A rig is a tree of dynamic bodies, parents first, each joined to its parent
at its own origin. The joint's frames are given in each body's frame:
- RUKUS_JOINT_HINGE: turns about axis (parent_axes[0..2] on the parent,
  axes[0..2] on this body) between limits[0] and limits[1] radians (the
  range must hold 0), turning measured from parent_axes[3..5] toward
  axes[3..5];
- RUKUS_JOINT_SWING_TWIST: limits[0..5] the low and high of the twist about
  forward, a swing about left and a swing about up (a pyramid), radians,
  each frame given by its forward (parent_axes[0..2], axes[0..2]) and left
  (parent_axes[3..5], axes[3..5]).
joint_friction: the joint's friction, N m. */
enum
{
	RUKUS_JOINT_NONE = 0,
	RUKUS_JOINT_HINGE,
	RUKUS_JOINT_SWING_TWIST,
	/* (rukus_joint_create only) */
	RUKUS_JOINT_BALL,
	RUKUS_JOINT_SPRING,
	RUKUS_JOINT_SLIDER,
};

struct rukus_rig_part
{
	int parent;
	int joint;
	rukus_shape *shape;
	float position[3], rotation[4], velocity[3], angular_velocity[3];
	/* (> 0: given, the inertia the shape's at it; else from the shape) */
	float mass;
	float friction, restitution, linear_damping, angular_damping;
	float max_linear_velocity;
	int layer;
	int flags;
	float parent_axes[6], axes[6];
	float limits[6], joint_friction;
};

struct rukus_rig_desc
{
	struct rukus_rig_part const *parts;
	int count;
	/* the parts' and joints' solver iterations (0: the world's) */
	int velocity_steps, position_steps;
	/* parts this many joints apart or fewer never meet (0: only those joined,
	and those overlapping at the start, as always) */
	int no_collision_joints;
};

int rukus_rig_create(rukus_world *world, struct rukus_rig_desc const *desc);
void rukus_rig_destroy(rukus_world *world, int rig);
int rukus_rig_part_count(rukus_world const *world, int rig);
/* the part's body (a body number the rukus_body_* functions take; it goes
with the rig) */
int rukus_rig_body(rukus_world const *world, int rig, int part);
int rukus_rig_active(rukus_world *world, int rig);
void rukus_rig_set_active(rukus_world *world, int rig, int active);

/* ---------- joints

A joint holds two bodies together, or one body to the world (body_b -1),
outside a rig: a hinged lamp, a crane's arm, a door on a rail. Each side of
it is given in its own body's frame (the world's for the world): pivot, the
point held; axis, the joint's main direction; normal, a second direction
square to axis, which a turn is measured from. A side given off the other's
place is pulled to it as the world steps.
- RUKUS_JOINT_HINGE: turns about axis; limited: between limits[0] and
  limits[1] radians (the range must hold 0), b's turn from a's. friction
  N m.
- RUKUS_JOINT_SWING_TWIST: axis the forward, normal the left; limits[0..5]
  the low and high of the twist about forward, a swing about left and a swing
  about up (a pyramid), radians, always held. friction N m.
- RUKUS_JOINT_BALL: the pivots held together, any turn.
- RUKUS_JOINT_SPRING: the pivots kept limits[0] to limits[1] apart (the same
  twice: a rod). frequency > 0: held softly, a spring of that many turns a
  second and that damping ratio; 0: stiff.
- RUKUS_JOINT_SLIDER: slides along axis without turning; limited: between
  limits[0] and limits[1] along it from where the pivots meet, b's place
  from a's (the range must hold 0). friction N.
The two bodies do not meet each other while joined, unless collide is set.
A joint is an int, >= 0; -1 none made. It goes with either of its bodies
(rukus_body_destroy); a rig's part may be joined, and its joint goes with
the rig. */
struct rukus_joint_desc
{
	int kind;
	int body_a, body_b;
	float pivot_a[3], axis_a[3], normal_a[3];
	float pivot_b[3], axis_b[3], normal_b[3];
	int limited;
	float limits[6];
	float friction;
	float frequency, damping;
	int collide;
	/* the solver's iterations for this joint (0: the world's) */
	int velocity_steps, position_steps;
};

/* a desc of a ball joint to the world at the origin: axes X, normals Y */
void rukus_joint_desc_init(struct rukus_joint_desc *desc);
int rukus_joint_create(rukus_world *world, struct rukus_joint_desc const *desc);
void rukus_joint_destroy(rukus_world *world, int joint);
/* held or let go (kept, to hold again) */
void rukus_joint_set_enabled(rukus_world *world, int joint, int enabled);
int rukus_joint_enabled(rukus_world const *world, int joint);
/* a hinge's turn (radians) or a slider's place along its axis, b's side
from a's (a body hung from the world as a: the world's from the body's);
0 any other */
float rukus_joint_position(rukus_world const *world, int joint);

#ifdef __cplusplus
}
#endif

#endif /* RUKUS_H */
