/*
RAGDOLLS_SOLVER.C

The small position-based solver of ragdolls_solver.h, which the physics
props' particle engine uses (ragdolls_props.c: the builds and machines with
no Jolt, a dedicated server's): particles, the planes they met and keep to,
Coulomb friction along them, and the rotation that best fits a rigid shape.
It keeps no state: each caller owns its particles.
*/

#include "cseries.h"
#include "real_math.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "ragdolls_solver.h"

#include <math.h>
#include <string.h>

enum
{
	RAGDOLL_PLANES = RAGDOLLS_SOLVER_PLANES,
	RAGDOLL_PLANE_TICKS = RAGDOLLS_SOLVER_PLANE_TICKS,
};

/* moved less than this, against a plane met: not tested again */
#define RAGDOLL_RESTING 0.0008f
/* nearer a plane than its radius and this, a particle touches it */
#define RAGDOLL_TOUCHING 0.002f
/* a plane is forgotten once the particle is this far from where it met it */
#define RAGDOLL_PLANE_REACH 0.12f
#define RAGDOLL_SOLID_FLAGS FLAG(_collision_test_structure_bit)

static real ragdoll_dot(real_vector3d const *a, real_vector3d const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

static void ragdoll_cross(real_vector3d const *a, real_vector3d const *b, real_vector3d *result)
{
	real_vector3d c;

	c.i = a->j * b->k - a->k * b->j;
	c.j = a->k * b->i - a->i * b->k;
	c.k = a->i * b->j - a->j * b->i;
	*result = c;
}

static void ragdoll_between(real_point3d const *from, real_point3d const *to, real_vector3d *result)
{
	result->i = to->x - from->x;
	result->j = to->y - from->y;
	result->k = to->z - from->z;
}

static real ragdoll_length(real_vector3d const *v)
{
	return sqrtf(ragdoll_dot(v, v));
}

static real ragdoll_distance(real_point3d const *a, real_point3d const *b)
{
	real_vector3d v;

	ragdoll_between(a, b, &v);
	return ragdoll_length(&v);
}

static real ragdoll_normalize(real_vector3d *v)
{
	real length = ragdoll_length(v);

	if (length > 1e-12f)
	{
		v->i /= length;
		v->j /= length;
		v->k /= length;
	}
	return length;
}

static void ragdoll_move(real_point3d *point, real_vector3d const *v, real scale)
{
	point->x += v->i * scale;
	point->y += v->j * scale;
	point->z += v->k * scale;
}

static void ragdoll_rotate(struct ragdoll_rotation const *r, real_vector3d const *v, real_vector3d *result)
{
	real_vector3d c;

	c.i = r->axes[0].i * v->i + r->axes[1].i * v->j + r->axes[2].i * v->k;
	c.j = r->axes[0].j * v->i + r->axes[1].j * v->j + r->axes[2].j * v->k;
	c.k = r->axes[0].k * v->i + r->axes[1].k * v->j + r->axes[2].k * v->k;
	*result = c;
}

static void ragdoll_rotation_from_quaternion(
	real const q[4],
	struct ragdoll_rotation *r)
{
	real w = q[0], x = q[1], y = q[2], z = q[3];

	r->axes[0].i = 1.f - 2.f * (y * y + z * z);
	r->axes[0].j = 2.f * (x * y + w * z);
	r->axes[0].k = 2.f * (x * z - w * y);
	r->axes[1].i = 2.f * (x * y - w * z);
	r->axes[1].j = 1.f - 2.f * (x * x + z * z);
	r->axes[1].k = 2.f * (y * z + w * x);
	r->axes[2].i = 2.f * (x * z + w * y);
	r->axes[2].j = 2.f * (y * z - w * x);
	r->axes[2].k = 1.f - 2.f * (x * x + y * y);
}

/* the rotational part of a (its columns: the axes' images), from q on,
into q (Mueller, Bender, Chentanez, Macklin 2016) */
static void ragdoll_extract_rotation(
	real_vector3d const a[3],
	real q[4],
	short iterations)
{
	short iteration;

	for (iteration = 0; iteration < iterations; iteration++)
	{
		struct ragdoll_rotation r;
		real_vector3d omega = { 0.f, 0.f, 0.f };
		real denominator = 0.f;
		real angle;
		short axis;

		ragdoll_rotation_from_quaternion(q, &r);
		for (axis = 0; axis < 3; axis++)
		{
			real_vector3d c;

			ragdoll_cross(&r.axes[axis], &a[axis], &c);
			omega.i += c.i;
			omega.j += c.j;
			omega.k += c.k;
			denominator += ragdoll_dot(&r.axes[axis], &a[axis]);
		}
		denominator = fabsf(denominator) + 1e-9f;
		omega.i /= denominator;
		omega.j /= denominator;
		omega.k /= denominator;
		angle = ragdoll_length(&omega);
		if (angle < 1e-6f)
			break;
		{
			real half = 0.5f * angle;
			real s = sinf(half) / angle;
			real dq[4] = { cosf(half), omega.i * s, omega.j * s, omega.k * s };
			real n[4];
			real length;

			/* q = dq q */
			n[0] = dq[0] * q[0] - dq[1] * q[1] - dq[2] * q[2] - dq[3] * q[3];
			n[1] = dq[0] * q[1] + dq[1] * q[0] + dq[2] * q[3] - dq[3] * q[2];
			n[2] = dq[0] * q[2] - dq[1] * q[3] + dq[2] * q[0] + dq[3] * q[1];
			n[3] = dq[0] * q[3] + dq[1] * q[2] - dq[2] * q[1] + dq[3] * q[0];
			length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] + n[3] * n[3]);
			if (!(length > 1e-9f))
				break;
			q[0] = n[0] / length;
			q[1] = n[1] / length;
			q[2] = n[2] / length;
			q[3] = n[3] / length;
		}
	}
}

/* a particle against a plane it met: out to its radius, no motion left
into it, and along it Coulomb's friction as position-based dynamics has it
(Macklin et al. 2014: a slide shorter than the static share of how far it
was pushed out is undone, a longer one shortened by the kinetic share);
TRUE: touching it */
static boolean ragdoll_plane_keep_with(
	struct ragdoll_particle *particle,
	real_vector3d const *normal,
	real d,
	real static_friction,
	real kinetic_friction)
{
	real distance = ragdoll_dot(normal, (real_vector3d const *)&particle->position) - d;
	real_vector3d motion, along;
	real depth, away, into, slide;

	if (distance >= particle->radius + RAGDOLL_TOUCHING)
		return FALSE;
	ragdoll_between(&particle->previous, &particle->position, &motion);
	/* (the step's rounds' pushes out of it are no motion away) */
	away = MAX(0.f, ragdoll_dot(&motion, normal) - particle->pushed);
	depth = MAX(0.f, particle->radius - distance);
	ragdoll_move(&particle->position, normal, depth);
	/* (and the step's rounds' pushes out of it) */
	depth += particle->pushed;
	if (depth <= 0.f)
		return TRUE;
	ragdoll_between(&particle->previous, &particle->position, &motion);
	into = ragdoll_dot(&motion, normal);
	along.i = motion.i - normal->i * into;
	along.j = motion.j - normal->j * into;
	along.k = motion.k - normal->k * into;
	slide = ragdoll_length(&along);
	if (slide <= static_friction * depth)
	{
		/* (it sticks) */
		ragdoll_move(&particle->position, &along, -1.f);
		along = *global_zero_vector3d;
	}
	else
	{
		real kept = 1.f - MIN(1.f, kinetic_friction * depth / slide);

		ragdoll_move(&particle->position, &along, kept - 1.f);
		along.i *= kept;
		along.j *= kept;
		along.k *= kept;
	}
	/* (what moved it away from the plane before it was pushed out, kept) */
	particle->previous.x = particle->position.x - along.i - normal->i * away;
	particle->previous.y = particle->position.y - along.j - normal->j * away;
	particle->previous.z = particle->position.z - along.k - normal->k * away;
	return TRUE;
}

static void ragdoll_plane_remember(
	struct ragdoll_particle *particle,
	real_vector3d const *normal,
	real_point3d const *point)
{
	short index, chosen = 0;

	for (index = 0; index < RAGDOLL_PLANES; index++)
	{
		struct ragdoll_plane *plane = &particle->planes[index];

		/* (the same surface met again, or a free place, or the oldest) */
		if (plane->ticks > 0 && ragdoll_dot(&plane->normal, normal) > 0.99f)
		{
			chosen = index;
			break;
		}
		if (plane->ticks <= 0 || plane->ticks < particle->planes[chosen].ticks)
			chosen = index;
	}
	particle->planes[chosen].normal = *normal;
	particle->planes[chosen].d = ragdoll_dot(normal, (real_vector3d const *)point);
	particle->planes[chosen].at = particle->position;
	particle->planes[chosen].ticks = RAGDOLL_PLANE_TICKS;
}

/* a particle moved this tick met with the world (flags: the vector's
surfaces; ignore_object's own not): one vector from where it stood to where
it ends, its radius further; the object it met in object_met (NONE: the
structure or nothing); TRUE: it met something */
static boolean ragdoll_collide_particle(
	struct ragdoll_particle *particle,
	unsigned long flags,
	long ignore_object,
	real static_friction,
	real kinetic_friction,
	long *object_met)
{
	struct collision_result collision;
	real_vector3d move, vector;
	real length;
	boolean resting = FALSE;
	short plane;

	if (object_met)
		*object_met = NONE;
	for (plane = 0; plane < RAGDOLL_PLANES; plane++)
	{
		if (particle->planes[plane].ticks > 0)
		{
			resting = TRUE;
			if (--particle->planes[plane].ticks <= 0 ||
				ragdoll_distance(&particle->planes[plane].at, &particle->position) > RAGDOLL_PLANE_REACH)
			{
				particle->planes[plane].ticks = 0;
			}
		}
	}
	ragdoll_between(&particle->start, &particle->position, &move);
	length = ragdoll_length(&move);
	if (resting && length < RAGDOLL_RESTING)
		return FALSE;
	/* (one its rigid part's centre stands for: only a point test, the
	vector only when it went into solid structure all the same) */
	if (!particle->collides)
	{
		
		if (!collision_test_point(RAGDOLL_SOLID_FLAGS, &particle->position, NONE))
			return FALSE;
	}
	if (length > 1e-6f)
	{
		vector = move;
		ragdoll_move((real_point3d *)&vector, &move, particle->radius / length);
	}
	else
	{
		vector.i = vector.j = 0.f;
		vector.k = -particle->radius - 0.01f;
	}
	
	if (collision_test_vector(flags, &particle->start, &vector, ignore_object, &collision))
	{
		real_vector3d normal = collision.plane.n;

		if (object_met)
			*object_met = collision.object_index;
		if (ragdoll_dot(&normal, &vector) > 0.f)
		{
			normal.i = -normal.i;
			normal.j = -normal.j;
			normal.k = -normal.k;
		}
		ragdoll_plane_remember(particle, &normal, &collision.point);
		ragdoll_plane_keep_with(particle, &normal, ragdoll_dot(&normal, (real_vector3d const *)&collision.point),
			static_friction, kinetic_friction);
		/* (never left in solid structure - put out of one surface into
		another, in a corner -: back where it stood; a vector that met
		nothing ends where it started, in the open) */
		
		if (collision_test_point(RAGDOLL_SOLID_FLAGS, &particle->position, NONE))
		{
			particle->position = particle->start;
			particle->previous = particle->start;
			
		}
		return TRUE;
	}
	return FALSE;
}

/* ---------- ragdolls_solver.h */

void ragdolls_solver_extract_rotation(
	real_vector3d const a[3],
	real q[4],
	short iterations)
{
	ragdoll_extract_rotation(a, q, iterations);
}

void ragdolls_solver_rotation_from_quaternion(
	real const q[4],
	struct ragdoll_rotation *r)
{
	ragdoll_rotation_from_quaternion(q, r);
}

void ragdolls_solver_rotate(
	struct ragdoll_rotation const *r,
	real_vector3d const *v,
	real_vector3d *result)
{
	ragdoll_rotate(r, v, result);
}

boolean ragdolls_solver_plane_keep(
	struct ragdoll_particle *particle,
	real_vector3d const *normal,
	real d,
	struct ragdolls_solver_friction const *friction)
{
	return ragdoll_plane_keep_with(particle, normal, d, friction->static_share, friction->kinetic_share);
}

void ragdolls_solver_keep_planes(
	struct ragdoll_particle *particle,
	struct ragdolls_solver_friction const *friction)
{
	short plane;

	for (plane = 0; plane < RAGDOLL_PLANES; plane++)
	{
		if (particle->planes[plane].ticks > 0 &&
			ragdoll_plane_keep_with(particle, &particle->planes[plane].normal, particle->planes[plane].d,
				friction->static_share, friction->kinetic_share))
		{
			particle->planes[plane].ticks = RAGDOLL_PLANE_TICKS;
		}
	}
}

void ragdolls_solver_solve_planes(
	struct ragdoll_particle *particle)
{
	short plane;

	for (plane = 0; plane < RAGDOLL_PLANES; plane++)
	{
		struct ragdoll_plane const *touched = &particle->planes[plane];
		real distance;

		if (touched->ticks <= 0)
			continue;
		distance = ragdoll_dot(&touched->normal, (real_vector3d const *)&particle->position) - touched->d;
		if (distance < particle->radius)
		{
			ragdoll_move(&particle->position, &touched->normal, particle->radius - distance);
			particle->pushed += particle->radius - distance;
		}
	}
}

void ragdolls_solver_plane_remember(
	struct ragdoll_particle *particle,
	real_vector3d const *normal,
	real_point3d const *point)
{
	ragdoll_plane_remember(particle, normal, point);
}

boolean ragdolls_solver_collide_particle(
	struct ragdoll_particle *particle,
	unsigned long flags,
	long ignore_object,
	struct ragdolls_solver_friction const *friction,
	long *object_met)
{
	return ragdoll_collide_particle(particle, flags, ignore_object, friction->static_share, friction->kinetic_share,
		object_met);
}
