/* Both rules here are checked against Kirk's Halo 2 decompilation
(Halo 2: kirklandsig/halo2-decompiled, src/ paths; credit KirkLazarus and
contributors) and match it:
  1. characters/bipeds.cpp:2479 biped_ragdoll_scale_joints @0xe0e00 (scales
     2, 1, 1.333, 1.666 by the biped's index; the settle rate 0.8 a second,
     characters/biped_lunge_and_ragdoll.cpp:99);
  2. bipeds.cpp:2761 biped_update_ragdoll @0xe0ef0 (strength 1.5..3.25, then
     lift 0.75..1.5, push scale at most 0.7, the hit body x2, else a push
     down of 2: bipeds.cpp:270-276).
The observations below still compare the real game (MCC, or the H2EK's
tag test run as a program) against this port on the retail maps.
  1. the joints' schedule: every ragdoll joint's limits and friction
        scaled by 1 + (1 - min(0.8 s, 1)) x 2, 1, 1.333 or 1.666 by the
        biped's index, a body loose for 1.25 s. Observe: bodies falling in
        MCC, frame by frame: how loose they are in the first second.
  2. the push of a body going limp: with a killing blow a spin about the
        mass centre (random 1.5..3.25 wu/s x min(push scale, 0.7), each body
        by its place along the line); else its own. Observe: Elites and
        Marines killed by the same BR headshot and by a melee in MCC: how
        their bodies are thrown. */

/*
H2_RAGDOLL_RULES.C

port: Halo 2's ragdoll rules (h2_ragdoll_rules.h; the two rules above). No solver of
its own.
*/

#include "cseries.h"
#include "real_math.h"
#include "h2_ragdoll_rules.h"

#include <math.h>

/* (Halo 2: kirklandsig/halo2-decompiled characters/bipeds.cpp:2479
biped_ragdoll_scale_joints @0xe0e00) */
real h2_ragdoll_settle_scale(
	long biped_index,
	real seconds)
{
	static real const looseness[4] = { 2.0f, 1.0f, 1.333f, 1.666f };
	real t = seconds * 0.8f;

	t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
	return 1.0f + (1.0f - t) * looseness[biped_index & 3];
}

static real h2_ragdoll_random_range(
	real (*random)(void *context),
	void *context,
	real lower,
	real upper)
{
	return lower + (upper - lower) * random(context);
}

boolean h2_ragdoll_death_push(
	short count,
	real_point3d const *positions,
	real const *masses,
	short root,
	short hit,
	real_vector3d const *direction_in,
	real push_scale,
	real (*random)(void *context),
	void *context,
	real_vector3d *changes)
{
	short i;

	if (count <= 0)
		return FALSE;
	for (i = 0; i < count; i++)
		changes[i].i = changes[i].j = changes[i].k = 0.0f;
	if (direction_in && hit >= 0 && hit < count)
	{
		/* (Bungie draws the strength, then the lift) */
		real strength = h2_ragdoll_random_range(random, context, 1.5f, 3.25f);
		real lift = h2_ragdoll_random_range(random, context, 0.75f, 1.5f);
		real_point3d center = { 0.0f, 0.0f, 0.0f };
		real_vector3d along, direction = *direction_in;
		real total = 0.0f, length;

		for (i = 0; i < count; i++)
		{
			center.x += positions[i].x * masses[i];
			center.y += positions[i].y * masses[i];
			center.z += positions[i].z * masses[i];
			total += masses[i];
		}
		if (total > 0.0f)
		{
			real farthest = 0.0f;
			real dot;

			center.x /= total;
			center.y /= total;
			center.z /= total;
			along.i = positions[hit].x - center.x;
			along.j = positions[hit].y - center.y;
			along.k = positions[hit].z - center.z;
			length = (real)sqrt(along.i * along.i + along.j * along.j + along.k * along.k);
			if (length > 0.001f)
			{
				along.i /= length;
				along.j /= length;
				along.k /= length;
				dot = along.i * direction.i + along.j * direction.j + along.k * direction.k;
				direction.i -= along.i * dot;
				direction.j -= along.j * dot;
				direction.k -= along.k * dot;
				length = (real)sqrt(direction.i * direction.i + direction.j * direction.j + direction.k * direction.k);
				if (length != 0.0f)
				{
					real push = (push_scale > H2_RAGDOLL_PUSH_SCALE_MAXIMUM ? H2_RAGDOLL_PUSH_SCALE_MAXIMUM : push_scale) *
						strength / length;

					direction.i *= push;
					direction.j *= push;
					direction.k *= push;
					for (i = 0; i < count; i++)
					{
						real distance = (positions[i].x - center.x) * along.i + (positions[i].y - center.y) * along.j +
							(positions[i].z - center.z) * along.k;

						if (!(farthest > distance))
							farthest = distance;
					}
					/* (none ahead of the centre: Halo 2 would divide by
					nothing) */
					if (farthest > 0.0f)
					{
						for (i = 0; i < count; i++)
						{
							real distance = (positions[i].x - center.x) * along.i + (positions[i].y - center.y) * along.j +
								(positions[i].z - center.z) * along.k;
							real scale = (0.0f > distance ? 0.65f : 1.0f) * distance / farthest;

							if (i == hit)
								scale *= 2.0f;
							changes[i].i = direction.i * scale;
							changes[i].j = direction.j * scale;
							changes[i].k = direction.k * scale + lift;
						}
						return TRUE;
					}
				}
			}
		}
	}
	if (root < 0 || root >= count)
		return FALSE;
	changes[root].k = -2.0f;
	return TRUE;
}
