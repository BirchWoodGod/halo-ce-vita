/*
RAGDOLLS_SOLVER.H

The ragdolls' small position-based solver (ragdolls.c), lent to the
physics props (ragdolls_props.c): its particles, the surfaces they meet,
their friction, the rotation that best fits a rigid shape. Nothing here
keeps state of its own; each caller owns its particles.
*/

#ifndef __RAGDOLLS_SOLVER_H
#define __RAGDOLLS_SOLVER_H

#include "cseries.h"
#include "real_math.h"

enum
{
	/* the surfaces a particle keeps to without a test */
	RAGDOLLS_SOLVER_PLANES = 2,
	/* a remembered plane, kept this many ticks without touching it */
	RAGDOLLS_SOLVER_PLANE_TICKS = 20,
};

/* a rotation: the images of the three axes */
struct ragdoll_rotation
{
	real_vector3d axes[3];
};

/* a surface a particle met, kept to without a test a while */
struct ragdoll_plane
{
	real_vector3d normal;
	real d;
	real_point3d at;
	short ticks;
};

struct ragdoll_particle
{
	real_point3d position;
	real_point3d previous;
	/* where it stood at the tick's start (the collision test's start) */
	real_point3d start;
	/* (following the death animation) where the animation had its node
	at the tick's start */
	real_point3d animated;
	real inverse_mass;
	real radius;
	short node_index;
	/* its parent particle (NONE: the root), its one child (a bone: NONE
	when it has none or more than one), how many it has, the cluster it is
	the centre of (NONE: none) */
	short parent;
	short child;
	short child_count;
	short cluster;
	/* a knee or an elbow: it bends one way only, about this axis (as it
	stood at the death, carried by its parent's turn), its child on the
	side cross(parent to it, it to its child) . axis > 0 */
	boolean hinge;
	real_vector3d hinge_axis;
	/* how far the step's rounds pushed it out of the planes it touches
	(its friction's measure, ragdoll_plane_keep) */
	real pushed;
	/* its turn is wanted while stepping (a hinge's parent, and theirs up
	to a rigid part's centre) */
	boolean turned;
	/* it meets the world with a vector each tick it moves (one near the
	centre of its rigid part only once its centre has gone into solid
	structure: the centre's sphere stands for it) */
	boolean collides;
	/* toward its child at the death (a bone) */
	real_vector3d handoff_direction;
	/* the turn since the death */
	struct ragdoll_rotation delta;
	struct ragdoll_plane planes[RAGDOLLS_SOLVER_PLANES];
};

/* the friction a particle meets surfaces with (ragdolls: 0.85, 0.6) */
struct ragdolls_solver_friction
{
	real static_share;
	real kinetic_share;
};

/* ---------- prototypes/RAGDOLLS.C */

/* the rotational part of a (its columns: the axes' images), from q (w, i,
j, k) on, into q */
void ragdolls_solver_extract_rotation(real_vector3d const a[3], real q[4], short iterations);
void ragdolls_solver_rotation_from_quaternion(real const q[4], struct ragdoll_rotation *r);
void ragdolls_solver_rotate(struct ragdoll_rotation const *r, real_vector3d const *v, real_vector3d *result);
/* a particle against a plane it met: out to its radius, its motion into it
gone, friction along it; TRUE: touching it */
boolean ragdolls_solver_plane_keep(struct ragdoll_particle *particle, real_vector3d const *normal, real d,
	struct ragdolls_solver_friction const *friction);
/* the planes the particle touches: kept to (each step's end) */
void ragdolls_solver_keep_planes(struct ragdoll_particle *particle, struct ragdolls_solver_friction const *friction);
/* a plane met another way (a physics prop's box, ragdolls_props.c): kept
to as one a vector met is */
void ragdolls_solver_plane_remember(struct ragdoll_particle *particle, real_vector3d const *normal, real_point3d const *point);
/* ... pushed out of them (each round) */
void ragdolls_solver_solve_planes(struct ragdoll_particle *particle);
/* the particle moved this tick met with the world (flags: the collision
test's; ignore_object's own surfaces not): one vector from where it stood
to where it ends, its radius further; the object it met in object_met
(NONE: the structure, or nothing); TRUE: it met something */
boolean ragdolls_solver_collide_particle(struct ragdoll_particle *particle, unsigned long flags, long ignore_object,
	struct ragdolls_solver_friction const *friction, long *object_met);

#endif // __RAGDOLLS_SOLVER_H
