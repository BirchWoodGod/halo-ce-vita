/*
H2_PHYSICS_JOLT.H

A small C face on Rukus (port/third_party/rukus, MIT;
h2_physics_jolt.cpp) for Halo 2 mode's physics: the props (ragdolls_props.c)
and the vehicles' rigid hulls (h2_jolt_hull.c), in a world of their own apart
from the ragdolls' (physics_jolt.h). Units are the caller's (metres);
rotations are quaternions x y z w. One world at a time, stepped on the
game's thread. As physics_jolt.h: no double, 64-bit integer, long, wide
character or structure by value crosses this face.
*/

#ifndef __H2_PHYSICS_JOLT_H
#define __H2_PHYSICS_JOLT_H

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	H2_PHYSICS_JOLT_STATIC = 0,	/* the level: never moves */
	H2_PHYSICS_JOLT_DYNAMIC,		/* a prop */
	H2_PHYSICS_JOLT_KINEMATIC,		/* a unit: moved to where the game puts it */
};

struct h2_physics_jolt_body_desc
{
	int motion;					/* H2_PHYSICS_JOLT_... */
	/* the shape: a convex hull of points (point_count >= 4), else a cylinder
	(radius, half_height > 0) about axis 0/1/2 through centre, else a capsule
	(radius, half_height) upright */
	float const *points;
	int point_count;
	float convex_radius;
	int cylinder_axis;			/* -1: a capsule if radius > 0 */
	float radius, half_height;
	float centre[3];
	float position[3];
	float rotation[4];
	float mass;					/* <= 0: from the shape at density 1000 */
	float friction, restitution;
	float linear_damping, angular_damping;
	int start_active;
};

struct h2_physics_jolt_stats
{
	unsigned int bytes_now, bytes_peak, allocations;
	int bodies, active_bodies;
	float step_ms_total;
	unsigned int steps;
};

/* a world for at most this many bodies; 0: failed */
int h2_physics_jolt_create(int maximum_bodies, float const gravity[3]);
void h2_physics_jolt_destroy(void);
/* the level mesh kept for the next world of the same map (h2_physics_jolt_add_mesh's, made again after a revert) let go: a
map left */
void h2_physics_jolt_forget_meshes(void);
int h2_physics_jolt_exists(void);

/* a static triangle mesh (vertices xyz, triangles' vertex indices counter-
clockwise seen from the front); the body's id, -1 failed */
int h2_physics_jolt_add_mesh(float const *vertices, int vertex_count, int const *triangles, int triangle_count);
int h2_physics_jolt_add_body(struct h2_physics_jolt_body_desc const *desc);
void h2_physics_jolt_remove_body(int body);

/* after adding the level */
void h2_physics_jolt_optimize(void);

void h2_physics_jolt_set_transform(int body, float const position[3], float const rotation[4], int activate);
void h2_physics_jolt_move_kinematic(int body, float const position[3], float const rotation[4], float dt);
void h2_physics_jolt_get_transform(int body, float position[3], float rotation[4]);
void h2_physics_jolt_get_velocity(int body, float linear[3], float angular[3]);
void h2_physics_jolt_set_velocity(int body, float const linear[3], float const angular[3]);
/* an impulse (mass x velocity) at a point (NULL: the centre of mass) */
void h2_physics_jolt_add_impulse(int body, float const impulse[3], float const point[3]);
float h2_physics_jolt_mass(int body);
void h2_physics_jolt_activate(int body);
void h2_physics_jolt_deactivate(int body);
int h2_physics_jolt_active(int body);
/* the body's collision on or off (a kinematic unit out of play) */
void h2_physics_jolt_set_enabled(int body, int enabled);

/* ---------- a Halo 2 prop's rigid body (ragdolls_props.c): its physics
model's shapes as they are, in the body's frame (the object's, metres) - a
sphere (radius about a), a pill (radius about the segment a..b), a box (half
extents half, its centre and rotation; radius rounds it outside, as Havok's
convex radius), a convex hull of points (radius outside it) -, each its own
friction and restitution (combined with what it meets as Havok does: the square
root of the product); the mass, centre of mass and inertia Halo 2's (kg m^2
about the centre, the body's axes). */
enum
{
	H2_PHYSICS_JOLT_SHAPE_SPHERE = 0,
	H2_PHYSICS_JOLT_SHAPE_PILL,
	H2_PHYSICS_JOLT_SHAPE_BOX,
	H2_PHYSICS_JOLT_SHAPE_HULL,
};

struct h2_physics_jolt_shape
{
	int type;
	float radius;
	float a[3], b[3];
	float half[3], centre[3], rotation[4];
	float const *points;
	int point_count;
	float friction, restitution;
};

struct h2_physics_jolt_prop_desc
{
	struct h2_physics_jolt_shape const *shapes;
	int shape_count;
	float mass, centre[3], inertia[9];
	float position[3], rotation[4];
	float linear_damping, angular_damping;
};

int h2_physics_jolt_add_prop(struct h2_physics_jolt_prop_desc const *desc);
/* (the level's material as the props see it) */
void h2_physics_jolt_prop_material(float friction, float restitution);

/* ---------- a vehicle's rigid hull (h2_jolt_hull.c)

A compound of convex hulls about the body's origin (the object's position,
metres), with the mass, centre of mass and inertia given (Halo 2's: kg m^2
about the centre, the body's axes), its contacts' friction and restitution
combined with the level's by h2_physics_jolt_hull_material. slot (0..63) names it
in the contact notes. */
enum
{
	H2_PHYSICS_JOLT_HULLS = 64,
	H2_PHYSICS_JOLT_HULL_SHAPES = 8,
};

struct h2_physics_jolt_hull_desc
{
	float const *vertices;
	int first[H2_PHYSICS_JOLT_HULL_SHAPES], count[H2_PHYSICS_JOLT_HULL_SHAPES];
	int shape_count;
	float convex_radius;
	float friction, restitution;
	float centre[3];
	float mass;
	float inertia[9];
	float position[3];
	float rotation[4];
	float linear_damping, angular_damping, gravity_factor;
	int slot;
};

/* a new contact of a hull, as the step found it: the speed its point closes
at along the contact's normal (metres a second, > 0 toward each other),
other the other hull's slot, else -1 (the level, a prop) */
struct h2_physics_jolt_contact
{
	int slot, other;
	float speed;
	float point[3], normal[3];
};

int h2_physics_jolt_add_hull(struct h2_physics_jolt_hull_desc const *desc);
/* (the level's material as the hulls see it, and the hulls' contact tuning) */
void h2_physics_jolt_hull_material(float friction, float restitution);
/* a torque's impulse (kg m^2 / s) */
void h2_physics_jolt_add_angular_impulse(int body, float const impulse[3]);
/* (a test's) a ray against the level and everything in the world: the
fraction of it to the first hit, or -1 */
float h2_physics_jolt_ray(float const origin[3], float const direction[3]);
/* the last step's new contacts (they are forgotten); how many */
int h2_physics_jolt_take_contacts(struct h2_physics_jolt_contact *contacts, int most);
/* whether the hull of a slot touched anything in the last step */
int h2_physics_jolt_hull_touching(int slot);

/* ---------- a player's pill beside the game's own player (h2_player_body.c):
a moving body that meets the level alone, upright, without friction or
gravity, awake always; slot 0..H2_PHYSICS_JOLT_PLAYER_SLOTS - 1 names it in
its contacts. seams: 1 it feels the edges between the level's polygons, 0
they are removed for it as for the props. Metres; centre the pill's middle. */
enum
{
	H2_PHYSICS_JOLT_PLAYER_SLOTS = 16,
	H2_PHYSICS_JOLT_PLAYER_CONTACTS = 8,
};

struct h2_physics_jolt_player_contacts
{
	/* (count: all of the step's; the first H2_PHYSICS_JOLT_PLAYER_CONTACTS kept) */
	int count;
	/* how far inside the level (> 0), the normal out of the level, the point */
	float depth[H2_PHYSICS_JOLT_PLAYER_CONTACTS];
	float normal[H2_PHYSICS_JOLT_PLAYER_CONTACTS][3];
	float point[H2_PHYSICS_JOLT_PLAYER_CONTACTS][3];
};

int h2_physics_jolt_add_player_body(int slot, float radius, float half_height, float mass, float const centre[3], int seams);
/* the last step's contacts of a slot's pill (they are forgotten) */
void h2_physics_jolt_take_player_contacts(int slot, struct h2_physics_jolt_player_contacts *contacts);

/* a hanging or hinged part of a prop (ragdolls_props.c's swings): a moving
body that meets nothing - the level, the props, the units -, a small ball at
its centre of mass (the world, metres) of the mass and inertia given (the
same about every axis, kg m^2), asleep. Held by joints: */
int h2_physics_jolt_add_swing_body(float const centre[3], float mass, float inertia, float damping);

/* a joint of a body to its parent (-1: the world), both where they were
made, everything in the world (metres):
- H2_PHYSICS_JOLT_JOINT_HINGE: turns about axis; the parent's turn from the
  body's, measured from normal to parent_normal about it, kept between
  limits[0] and limits[1] radians (Halo 2's limited hinge: frame B from
  frame A);
- H2_PHYSICS_JOLT_JOINT_CONE: axis the body's forward and normal its left,
  the parent's its own; limits[0..5] the low and high of the twist about
  forward, the swing about left and the swing about up, radians (Halo 2's
  ragdoll constraint; a ball and socket with wide limits).
-1: none made. */
enum
{
	H2_PHYSICS_JOLT_JOINT_HINGE = 0,
	H2_PHYSICS_JOLT_JOINT_CONE,
};

struct h2_physics_jolt_joint_desc
{
	int kind;
	int body, parent;
	float pivot[3];
	float axis[3], normal[3];
	float parent_axis[3], parent_normal[3];
	float limits[6];
};

int h2_physics_jolt_add_joint(struct h2_physics_jolt_joint_desc const *desc);
void h2_physics_jolt_remove_joint(int joint);

unsigned int h2_physics_jolt_generation(void);
/* (collision_steps <= 0: HALO_JOLT_STEPS, else the default) */
void h2_physics_jolt_step(float dt, int collision_steps);
void h2_physics_jolt_get_stats(struct h2_physics_jolt_stats *stats);

#ifdef __cplusplus
}
#endif

#endif // __H2_PHYSICS_JOLT_H
