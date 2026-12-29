/*
H2_JOLT_HULL.C

port: a Halo 2 jeep's, tank's or hovering vehicle's hull (the Warthog, the
Gauss Warthog, the Scorpion; the Ghost, the Spectre, the Wraith - not yet the
Banshee) as a Jolt rigid body: a compound of its physics model's convex
shapes with their mass, centre of mass and inertia (h2_vehicles.c
h2v_hull_read), in the props' Jolt world (h2_physics_jolt.cpp) with the
level's mesh. Nothing of
Havok's: the rigid body is Jolt's, the forces Bungie's game side
(h2_vehicle_physics.c), which also keeps the wheels on the game's collision -
a wheel's contact is a sphere test against the world, as Halo 2's is a test of
its own -; units stay on the game's collision too (physics.c's splatter).

The setting halo2.physics_engine "rukus" turns it on (HALO_H2_PHYSICS_ENGINE
for a test; the older test name HALO_H2_JOLT_HULLS=1 too). "classic", the
default, or a build without Jolt: the engine's physics, the stand-in's mass
points as the hull. It is read as each map starts, never under a moving
vehicle. A joiner of a network game plays as its host does: the host says
which in its build stamp (h2_net_stamp.c), and a host that says nothing
plays classic.

A tick:
- vehicle_update: h2_jolt_hull_begin puts the last step's pose and velocities
  on the object, through a sweep of its mass points against what the world
  of Jolt does not hold (machines, the props, physics_hull_move); the force
  model runs on that and pushes the body (h2_jolt_hull_push), and a hovering
  vehicle's controller turns it (h2_jolt_hull_turn).
- h2_jolt_hulls_before_step: what else moved the object since - a teleport, a
  blast's impulse, the brake, the network, the sweep - goes on the body. The
  vehicle's at-rest flag sleeps the body; a body riding on another object
  leaves the world until it is let go.
- the world steps once (ragdolls_props.c), after the game's tick.
- h2_jolt_hulls_after_step keeps the step's new contacts for the rule of
  h2_collision_damage.c.

HALO_H2_HULL_FRICTION, HALO_H2_HULL_RESTITUTION: the level's material as a
hull sees it; HALO_H2_HULL_LOG=1 logs each new body and contact.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/collisions.h"
#include "physics/physics.h"
#include "physics/physics_definitions.h"
#include "scenario/scenario.h"
#include "units/units.h"
#include "units/vehicle_datum.h"
#include "h2_collision_damage.h"
#include "h2_vehicle_physics.h"
#include "h2_jolt_hull.h"
#include "ragdolls_props.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void platform_log(char const *format, ...);
/* port/linux/src/port_config.c */
const char *config_string(const char *name);
extern unsigned long halo_map_generation;

#ifdef HALO_JOLT

long h2_cinematics_object_time(long object_index);

#include "h2_physics_jolt.h"
#include "h2_player_body.h"

#define H2JH_METRES 3.048f
#define H2JH_DT (1.0f / 30.0f)

struct h2jh_hull
{
	long object;
	long definition_index;
	int body;
	unsigned long generation;
	real mass;
	float center[3];            /* its centre of mass from the object's position, the body's axes, world units */
	/* what the body has: the object differing from these has been moved */
	real_point3d position;
	real_vector3d forward, up, velocity, angular_velocity;
	/* (the object's velocities as the force model left them: what changed
	them since is put on the body) */
	long updated_tick;
	boolean out_of_world;
	boolean resting;
	boolean touching;
	/* (the last step's new contacts, world units a second) */
	real fixed, moving;
	long other;
};

static struct
{
	int on;
	long scenario;
	boolean halo2;
	/* (the map and the host's word the choice was made for) */
	unsigned long decided_generation;
	int decided_host;
	struct h2jh_hull hulls[H2_PHYSICS_JOLT_HULLS];
} h2jh = { -1, NONE };

static int h2jh_log(void)
{
	static int level = -1;

	if (level < 0)
		level = getenv("HALO_H2_HULL_LOG") ? atoi(getenv("HALO_H2_HULL_LOG")) : 0;
	return level;
}

/* this machine's setting: halo2.physics_engine (HALO_H2_PHYSICS_ENGINE),
"rukus" or "classic"; HALO_H2_JOLT_HULLS=1, the older test name, is
"rukus" */
boolean h2_jolt_hull_setting(void)
{
	char const *setting = getenv("HALO_H2_PHYSICS_ENGINE");
	char const *old = getenv("HALO_H2_JOLT_HULLS");

	if (!setting || !*setting)
		setting = config_string("halo2.physics_engine");
	if (setting && *setting)
		return !strcasecmp(setting, "rukus");
	return old && atoi(old) != 0;
}

static boolean h2jh_enabled(void)
{
	/* (a joiner: its host's word, -1 none yet) */
	int host = game_connection() == _game_connection_network_client ? h2_net_stamp_host_physics() : -1;

	if (h2jh.on < 0 || h2jh.decided_generation != halo_map_generation || h2jh.decided_host != host)
	{
		int was = h2jh.on;
		int on;
		int i;

		if (game_connection() == _game_connection_network_client)
			on = host > 0 && (host & H2_NET_STAMP_PHYSICS_RUKUS) != 0;
		else
			on = h2_jolt_hull_setting();
		h2jh.decided_generation = halo_map_generation;
		h2jh.decided_host = host;
		if (on != was)
		{
			/* (off: the bodies of the hulls there were let go; on: none yet) */
			for (i = 0; i < H2_PHYSICS_JOLT_HULLS; i++)
			{
				if (was > 0 && h2jh.hulls[i].object != NONE && h2jh.hulls[i].generation == h2_physics_jolt_generation())
					h2_physics_jolt_remove_body(h2jh.hulls[i].body);
				h2jh.hulls[i].object = NONE;
			}
			if (on)
			{
				h2_physics_jolt_hull_material(getenv("HALO_H2_HULL_FRICTION") ? (float)atof(getenv("HALO_H2_HULL_FRICTION")) : 0.6f,
					getenv("HALO_H2_HULL_RESTITUTION") ? (float)atof(getenv("HALO_H2_HULL_RESTITUTION")) : 0.0f);
			}
			if (on || was > 0)
				platform_log("h2 vehicles: %s%s", on ? "rigid hulls on Rukus (halo2.physics_engine \"rukus\")" : "the engine's physics (classic)",
					game_connection() == _game_connection_network_client ? ", as the host plays" : "");
		}
		h2jh.on = on;
	}
	return h2jh.on > 0;
}

boolean h2_jolt_hull_engine_rukus(void)
{
	return h2jh_enabled();
}

static struct h2jh_hull *h2jh_get(long object_index)
{
	int i;

	if (!h2jh_enabled())
		return NULL;
	for (i = 0; i < H2_PHYSICS_JOLT_HULLS; i++)
	{
		if (h2jh.hulls[i].object == object_index)
			return &h2jh.hulls[i];
	}
	return NULL;
}

static void h2jh_metres(real_point3d const *p, float out[3])
{
	out[0] = p->x * H2JH_METRES;
	out[1] = p->y * H2JH_METRES;
	out[2] = p->z * H2JH_METRES;
}

/* a velocity, a tick's, as metres a second */
static void h2jh_speed(real_vector3d const *v, float out[3])
{
	real scale = H2JH_METRES * (real)TICKS_PER_SECOND;

	out[0] = v->i * scale;
	out[1] = v->j * scale;
	out[2] = v->k * scale;
}

static void h2jh_spin(real_vector3d const *w, float out[3])
{
	out[0] = w->i * (real)TICKS_PER_SECOND;
	out[1] = w->j * (real)TICKS_PER_SECOND;
	out[2] = w->k * (real)TICKS_PER_SECOND;
}

static void h2jh_center_from_position(struct h2jh_hull const *hull, real_vector3d const *forward, real_vector3d const *up, real_vector3d *arm)
{
	real_vector3d left;

	cross_product3d(up, forward, &left);
	arm->i = forward->i * hull->center[0] + left.i * hull->center[1] + up->i * hull->center[2];
	arm->j = forward->j * hull->center[0] + left.j * hull->center[1] + up->j * hull->center[2];
	arm->k = forward->k * hull->center[0] + left.k * hull->center[1] + up->k * hull->center[2];
}

/* the object's velocities (its position's, a tick's) as its centre of mass's
(a second's, metres) and spin */
static void h2jh_velocities_to_body(struct h2jh_hull const *hull, struct object_datum const *object, float linear[3], float angular[3])
{
	real_vector3d arm, swing, velocity;

	h2jh_center_from_position(hull, &object->object.forward, &object->object.up, &arm);
	cross_product3d(&object->object.angular_velocity, &arm, &swing);
	add_vectors3d(&object->object.translational_velocity, &swing, &velocity);
	h2jh_speed(&velocity, linear);
	h2jh_spin(&object->object.angular_velocity, angular);
}

static struct h2jh_hull *h2jh_make(long vehicle_index, struct object_datum *object, struct h2vp_definition const *d, struct physics_definition const *physics)
{
	struct h2_physics_jolt_hull_desc desc;
	static float vertices[H2VP_MAXIMUM_HULL_VERTICES * 3];
	struct h2jh_hull *hull = NULL;
	float linear[3], angular[3], origin[3];
	long used = 0, s;
	int i, c;

	for (i = 0; i < H2_PHYSICS_JOLT_HULLS && !hull; i++)
	{
		if (h2jh.hulls[i].object == NONE)
			hull = &h2jh.hulls[i];
		else if (!object_try_and_get(h2jh.hulls[i].object))
		{
			if (h2jh.hulls[i].generation == h2_physics_jolt_generation())
				h2_physics_jolt_remove_body(h2jh.hulls[i].body);
			h2jh.hulls[i].object = NONE;
			hull = &h2jh.hulls[i];
		}
	}
	if (!hull)
		return NULL;
	memset(&desc, 0, sizeof(desc));
	origin[0] = physics->center_of_mass.x;
	origin[1] = physics->center_of_mass.y;
	origin[2] = physics->center_of_mass.z;
	for (s = 0; s < d->hull_shape_count && s < H2_PHYSICS_JOLT_HULL_SHAPES; s++)
	{
		struct h2vp_hull_shape const *shape = &d->hull_shapes[s];
		long v;

		desc.first[s] = (int)used;
		desc.count[s] = (int)shape->vertex_count;
		for (v = 0; v < shape->vertex_count; v++, used++)
		{
			for (c = 0; c < 3; c++)
				vertices[3 * used + c] = (d->hull_vertices[shape->first_vertex + v][c] - origin[c]) * H2JH_METRES;
		}
	}
	memset(hull, 0, sizeof(*hull));
	desc.vertices = vertices;
	desc.shape_count = (int)s;
	desc.convex_radius = 0.02f;
	desc.friction = d->hull_shapes[0].friction;
	desc.restitution = d->hull_shapes[0].restitution;
	desc.mass = d->hull_mass;
	for (c = 0; c < 3; c++)
	{
		hull->center[c] = d->hull_center[c] - origin[c];
		desc.centre[c] = hull->center[c] * H2JH_METRES;
	}
	for (c = 0; c < 9; c++)
		desc.inertia[c] = d->hull_inertia[c] * H2JH_METRES * H2JH_METRES;
	h2jh_metres(&object->object.position, desc.position);
	ragdolls_props_jolt_quaternion(&object->object.forward, &object->object.up, desc.rotation);
	/* (its linear damping: the classic path's, 0.05 a second on the Warthog,
	when the hull's own is less. The hull's is 0 on the Warthog, and with it
	the Warthog came off the level faster than the original game - 7.08 and
	7.63 wu/s at 3 and 4 s against 6.58 and 7.40, past its 7.65 top on the
	level - and lost nothing in the air; with the classic's it keeps to
	that curve as the classic path does, and loses its 0.3 wu/s a second in
	the air as it does) */
	desc.linear_damping = d->hull_linear_damping > d->linear_damping ? d->hull_linear_damping : d->linear_damping;
	desc.angular_damping = d->hull_angular_damping;
	desc.gravity_factor = physics->gravity_scale;
	desc.slot = (int)(hull - h2jh.hulls);
	hull->body = h2_physics_jolt_add_hull(&desc);
	if (hull->body < 0)
	{
		platform_log("h2 vehicles: %s: no rigid hull (%d shapes)", tag_get_name(object->definition_index), desc.shape_count);
		return NULL;
	}
	hull->object = vehicle_index;
	hull->definition_index = object->definition_index;
	hull->generation = h2_physics_jolt_generation();
	hull->mass = d->hull_mass;
	hull->position = object->object.position;
	hull->forward = object->object.forward;
	hull->up = object->object.up;
	hull->velocity = object->object.translational_velocity;
	hull->angular_velocity = object->object.angular_velocity;
	hull->other = NONE;
	h2jh_velocities_to_body(hull, object, linear, angular);
	h2_physics_jolt_set_velocity(hull->body, linear, angular);
	platform_log("h2 vehicles: %08lx %s: rigid hull: %d shapes, %.0f kg, centre %.3f %.3f %.3f from the object's", (unsigned long)vehicle_index,
		tag_get_name(object->definition_index), desc.shape_count, (double)hull->mass, (double)hull->center[0], (double)hull->center[1], (double)hull->center[2]);
	return hull;
}

/* the object's speed differs from what the body was given: the difference on
the body; its pose: the body put there */
static void h2jh_sync(struct h2jh_hull *hull, struct object_datum *object)
{
	real_vector3d dv, dw;
	boolean moved = object->object.position.x != hull->position.x || object->object.position.y != hull->position.y ||
		object->object.position.z != hull->position.z || object->object.forward.i != hull->forward.i || object->object.forward.j != hull->forward.j ||
		object->object.forward.k != hull->forward.k || object->object.up.i != hull->up.i || object->object.up.j != hull->up.j || object->object.up.k != hull->up.k;

	subtract_vectors3d(&object->object.translational_velocity, &hull->velocity, &dv);
	subtract_vectors3d(&object->object.angular_velocity, &hull->angular_velocity, &dw);
	if (moved)
	{
		float position[3], rotation[4];

		h2jh_metres(&object->object.position, position);
		ragdolls_props_jolt_quaternion(&object->object.forward, &object->object.up, rotation);
		h2_physics_jolt_set_transform(hull->body, position, rotation, !hull->resting);
		hull->position = object->object.position;
		hull->forward = object->object.forward;
		hull->up = object->object.up;
		/* (put somewhere: its velocities the object's, not what the solver
		gave it where it was) */
		{
			float linear[3], angular[3];

			h2jh_velocities_to_body(hull, object, linear, angular);
			h2_physics_jolt_set_velocity(hull->body, linear, angular);
			hull->velocity = object->object.translational_velocity;
			hull->angular_velocity = object->object.angular_velocity;
		}
		return;
	}
	if (dv.i != 0.0f || dv.j != 0.0f || dv.k != 0.0f || dw.i != 0.0f || dw.j != 0.0f || dw.k != 0.0f)
	{
		float linear[3], angular[3], change[3], turn[3];
		int c;

		h2_physics_jolt_get_velocity(hull->body, linear, angular);
		h2jh_speed(&dv, change);
		h2jh_spin(&dw, turn);
		for (c = 0; c < 3; c++)
		{
			linear[c] += change[c];
			angular[c] += turn[c];
		}
		h2_physics_jolt_set_velocity(hull->body, linear, angular);
		hull->velocity = object->object.translational_velocity;
		hull->angular_velocity = object->object.angular_velocity;
	}
}

/* ---------- public code */

boolean h2_jolt_hull_begin(long vehicle_index, struct h2vp_definition const *d, struct physics_definition const *physics)
{
	struct object_datum *object = object_get(vehicle_index);
	struct h2jh_hull *hull;
	float position[3], rotation[4], linear[3], angular[3];
	real_point3d at;
	real_vector3d forward, up, arm, swing, velocity, spin;
	real speed = H2JH_METRES * (real)TICKS_PER_SECOND;

	if (!h2jh_enabled() || d->hull_shape_count <= 0 || d->hull_mass <= 0.0f || !(d->type == 0 || d->type == 1 || d->type == 4) || !ragdolls_props_hull_world())
		return FALSE;
	hull = h2jh_get(vehicle_index);
	if (hull && (hull->generation != h2_physics_jolt_generation() || hull->definition_index != object->definition_index))
	{
		if (hull->generation == h2_physics_jolt_generation())
			h2_physics_jolt_remove_body(hull->body);
		hull->object = NONE;
		hull = NULL;
	}
	if (!hull)
	{
		hull = h2jh_make(vehicle_index, object, d, physics);
		if (hull)
			hull->updated_tick = game_time_get();
		return hull != NULL;
	}
	hull->updated_tick = game_time_get();
	/* (a test's: HALO_H2_HULL_PROBE="x0_y0_x1_y1_step": the height of the
	game's collision and of Jolt's world over that grid, where they differ) */
	if (getenv("HALO_H2_HULL_PROBE"))
	{
		static int probes;
		char text[128], *c;
		float x0, y0, x1, y1, grid, x, y;

		snprintf(text, sizeof(text), "%s", getenv("HALO_H2_HULL_PROBE"));
		for (c = text; *c; c++)
		{
			if (*c == '_')
				*c = ' ';
		}
		if ((game_time_get() % 300) == 0 && probes < 3 && sscanf(text, "%f %f %f %f %f", &x0, &y0, &x1, &y1, &grid) == 5 && grid > 0.0f)
		{
			long compared = 0, differ = 0;

			probes++;
			for (y = y0; y <= y1; y += grid)
			{
				for (x = x0; x <= x1; x += grid)
				{
					real_point3d top = { x, y, 30.0f };
					real_vector3d down = { 0.0f, 0.0f, -80.0f };
					struct collision_result collision;
					float origin[3] = { x * H2JH_METRES, y * H2JH_METRES, 30.0f * H2JH_METRES };
					float way[3] = { 0.0f, 0.0f, -80.0f * H2JH_METRES };
					boolean game = collision_test_vector(_collision_test_for_vehicles_flags, &top, &down, vehicle_index, &collision);
					float t = h2_physics_jolt_ray(origin, way);
					float a = game ? collision.point.z : -999.0f, b = t >= 0.0f ? 30.0f - 80.0f * t : -999.0f;

					compared++;
					if (fabsf(a - b) > 0.1f)
					{
						differ++;
						if (differ <= 40)
							platform_log("h2 hull probe %.1f %.1f: game %.2f%s jolt %.2f", (double)x, (double)y, (double)a, game && collision.object_index != NONE ? "*" : "", (double)b);
					}
				}
			}
			platform_log("h2 hull probe t%ld: %ld points, %ld differ over 0.1 wu", (long)game_time_get(), compared, differ);
		}
	}
	if (h2jh_log() >= 3)
		platform_log("h2 hull %08lx t%ld: out %d resting %d flags %lx parent %lx at %.2f %.2f %.2f", (unsigned long)vehicle_index, (long)game_time_get(), (int)hull->out_of_world,
			(int)hull->resting, (unsigned long)object->object.flags, (unsigned long)object->object.parent_object_index, (double)object->object.position.x, (double)object->object.position.y,
			(double)object->object.position.z);
	if (hull->out_of_world)
		return TRUE;
	/* (its contacts of the last step: Halo 2's rule, h2_collision_damage.c) */
	if (hull->fixed > 0.0f)
		h2_collision_damage_contact(vehicle_index, NONE, hull->fixed);
	if (hull->moving > 0.0f)
		h2_collision_damage_contact(vehicle_index, hull->other, hull->moving);
	hull->fixed = hull->moving = 0.0f;
	hull->other = NONE;
	if (hull->resting)
		return TRUE;
	/* (moved since the step's start - a command of the tick's start, the
	network -: that, on the body, before it is read) */
	h2jh_sync(hull, object);
	h2_physics_jolt_get_transform(hull->body, position, rotation);
	h2_physics_jolt_get_velocity(hull->body, linear, angular);
	at.x = position[0] / H2JH_METRES;
	at.y = position[1] / H2JH_METRES;
	at.z = position[2] / H2JH_METRES;
	ragdolls_props_jolt_axes(rotation, &forward, &up);
	spin.i = angular[0] / (real)TICKS_PER_SECOND;
	spin.j = angular[1] / (real)TICKS_PER_SECOND;
	spin.k = angular[2] / (real)TICKS_PER_SECOND;
	h2jh_center_from_position(hull, &forward, &up, &arm);
	cross_product3d(&spin, &arm, &swing);
	velocity.i = linear[0] / speed - swing.i;
	velocity.j = linear[1] / speed - swing.j;
	velocity.k = linear[2] / speed - swing.k;
	/* (what the body now has) */
	hull->position = at;
	hull->forward = forward;
	hull->up = up;
	hull->velocity = velocity;
	hull->angular_velocity = spin;
	if (h2jh_log() >= 2)
	{
		platform_log("h2 hull %08lx t%ld: at %.3f %.3f %.3f velocity %.2f %.2f %.2f wu/s spin %.1f %.1f %.1f deg/s up %.3f %.3f %.3f", (unsigned long)vehicle_index,
			(long)game_time_get(), (double)at.x, (double)at.y, (double)at.z, (double)(velocity.i * 30.0f), (double)(velocity.j * 30.0f), (double)(velocity.k * 30.0f),
			(double)RADIANS_TO_DEGREES(spin.i * 30.0f), (double)RADIANS_TO_DEGREES(spin.j * 30.0f), (double)RADIANS_TO_DEGREES(spin.k * 30.0f), (double)up.i, (double)up.j, (double)up.k);
	}
	physics_hull_move(vehicle_index, &at, &forward, &up, &velocity, &spin);
	object->object.translational_velocity = velocity;
	object->object.angular_velocity = spin;
	return TRUE;
}

void h2_jolt_hull_center(long vehicle_index, real_point3d *center)
{
	struct object_datum const *object = object_get(vehicle_index);
	struct h2jh_hull const *hull = h2jh_get(vehicle_index);
	real_vector3d arm;

	*center = object->object.position;
	if (!hull)
		return;
	h2jh_center_from_position(hull, &object->object.forward, &object->object.up, &arm);
	center->x += arm.i;
	center->y += arm.j;
	center->z += arm.k;
}

boolean h2_jolt_hull_touching(long vehicle_index)
{
	struct h2jh_hull const *hull = h2jh_get(vehicle_index);

	return hull && hull->touching;
}

void h2_jolt_hull_push(long vehicle_index, real_vector3d const *acceleration, real_vector3d const *turning)
{
	struct h2jh_hull const *hull = h2jh_get(vehicle_index);
	float impulse[3], turn[3];
	real linear, angular;

	if (!hull || hull->out_of_world || hull->resting)
		return;
	linear = hull->mass * H2JH_METRES * H2JH_DT;
	angular = linear * H2JH_METRES;
	impulse[0] = acceleration->i * linear;
	impulse[1] = acceleration->j * linear;
	impulse[2] = acceleration->k * linear;
	turn[0] = turning->i * angular;
	turn[1] = turning->j * angular;
	turn[2] = turning->k * angular;
	h2_physics_jolt_add_impulse(hull->body, impulse, NULL);
	h2_physics_jolt_add_angular_impulse(hull->body, turn);
}

/* a turn the force model asks for as an angular acceleration, radians a
second squared - a Ghost's, a Spectre's or a Wraith's controller's -: the classic path
puts it as its inertia's torque, so its spin changes by just that; here on
the body's spin as it is */
void h2_jolt_hull_turn(long vehicle_index, real_vector3d const *angular_acceleration)
{
	struct h2jh_hull const *hull = h2jh_get(vehicle_index);
	float linear[3], angular[3];

	if (!hull || hull->out_of_world || hull->resting)
		return;
	h2_physics_jolt_get_velocity(hull->body, linear, angular);
	angular[0] += angular_acceleration->i * H2JH_DT;
	angular[1] += angular_acceleration->j * H2JH_DT;
	angular[2] += angular_acceleration->k * H2JH_DT;
	h2_physics_jolt_set_velocity(hull->body, linear, angular);
}

/* a push that wakes it: a dead Ghost's effects' */
void h2_jolt_hull_kick(long vehicle_index, real_vector3d const *acceleration, real_vector3d const *turning)
{
	struct h2jh_hull *hull = (struct h2jh_hull *)h2jh_get(vehicle_index);

	if (hull && hull->resting)
	{
		hull->resting = FALSE;
		h2_physics_jolt_activate(hull->body);
	}
	h2_jolt_hull_push(vehicle_index, acceleration, turning);
}

boolean h2_jolt_hull_of(long object_index)
{
	return h2jh_get(object_index) != NULL;
}

void h2_jolt_hulls_before_step(void)
{
	long tick = game_time_get();
	int i;

	if (!h2jh_enabled())
		return;
	for (i = 0; i < H2_PHYSICS_JOLT_HULLS; i++)
	{
		struct h2jh_hull *hull = &h2jh.hulls[i];
		struct object_datum *object;

		if (hull->object == NONE)
			continue;
		if (hull->generation != h2_physics_jolt_generation())
		{
			hull->object = NONE;
			continue;
		}
		object = object_try_and_get(hull->object);
		if (!object || object->definition_index != hull->definition_index)
		{
			h2_physics_jolt_remove_body(hull->body);
			hull->object = NONE;
			continue;
		}
		/* (riding on another object - a Pelican's cargo -, or moved by a
		cinematic's animation: out of the world) */
		if (object->object.parent_object_index != NONE || TEST_FLAG(object->object.flags, _object_no_collisions_bit) ||
			h2_cinematics_object_time(hull->object) != NONE)
		{
			if (!hull->out_of_world)
			{
				h2_physics_jolt_set_enabled(hull->body, FALSE);
				hull->out_of_world = TRUE;
			}
			hull->position = object->object.position;
			hull->forward = object->object.forward;
			hull->up = object->object.up;
			hull->velocity = object->object.translational_velocity;
			hull->angular_velocity = object->object.angular_velocity;
			continue;
		}
		if (hull->out_of_world)
		{
			float position[3], rotation[4], linear[3], angular[3];

			hull->out_of_world = FALSE;
			h2_physics_jolt_set_enabled(hull->body, TRUE);
			h2jh_metres(&object->object.position, position);
			ragdolls_props_jolt_quaternion(&object->object.forward, &object->object.up, rotation);
			h2_physics_jolt_set_transform(hull->body, position, rotation, TRUE);
			h2jh_velocities_to_body(hull, object, linear, angular);
			h2_physics_jolt_set_velocity(hull->body, linear, angular);
			h2_physics_jolt_activate(hull->body);
			hull->position = object->object.position;
			hull->forward = object->object.forward;
			hull->up = object->object.up;
			hull->velocity = object->object.translational_velocity;
			hull->angular_velocity = object->object.angular_velocity;
			continue;
		}
		/* (at rest by the game's rule, or not run this tick: asleep) */
		if (TEST_FLAG(object->object.flags, _object_at_rest_bit) || hull->updated_tick != tick)
		{
			if (!hull->resting)
			{
				float zero[3] = { 0.0f, 0.0f, 0.0f };

				h2_physics_jolt_set_velocity(hull->body, zero, zero);
				h2_physics_jolt_deactivate(hull->body);
				hull->resting = TRUE;
			}
		}
		else if (hull->resting)
		{
			hull->resting = FALSE;
			h2_physics_jolt_activate(hull->body);
		}
		h2jh_sync(hull, object);
	}
}

void h2_jolt_hulls_after_step(void)
{
	struct h2_physics_jolt_contact contacts[256];
	int count, i;

	if (!h2jh_enabled())
		return;
	count = h2_physics_jolt_take_contacts(contacts, 256);
	for (i = 0; i < H2_PHYSICS_JOLT_HULLS; i++)
	{
		struct h2jh_hull *hull = &h2jh.hulls[i];

		if (hull->object == NONE)
			continue;
		hull->touching = h2_physics_jolt_hull_touching(i) != 0;
		/* (asleep and struck by another: awake, the game's flag too) */
		if (hull->resting && h2_physics_jolt_active(hull->body))
		{
			struct object_datum *object = object_try_and_get(hull->object);

			hull->resting = FALSE;
			if (object)
				object->object.flags &= ~FLAG(_object_at_rest_bit);
		}
	}
	for (i = 0; i < count; i++)
	{
		struct h2_physics_jolt_contact const *contact = &contacts[i];
		struct h2jh_hull *hull = &h2jh.hulls[contact->slot];
		real speed = contact->speed / H2JH_METRES;

		if (hull->object == NONE)
			continue;
		if (h2jh_log())
			platform_log("h2 hull %08lx: a new contact closing at %.2f wu/s (%s) at %.2f %.2f %.2f normal %.2f %.2f %.2f", (unsigned long)hull->object, (double)speed,
				contact->other < 0 ? "fixed" : "another hull", (double)(contact->point[0] / H2JH_METRES), (double)(contact->point[1] / H2JH_METRES), (double)(contact->point[2] / H2JH_METRES),
				(double)contact->normal[0], (double)contact->normal[1], (double)contact->normal[2]);
		if (contact->other >= 0 && h2jh.hulls[contact->other].object != NONE)
		{
			struct h2jh_hull const *other = &h2jh.hulls[contact->other];
			real share = other->mass / (hull->mass + other->mass);

			if (speed * share > hull->moving)
			{
				hull->moving = speed * share;
				hull->other = other->object;
			}
		}
		else if (speed > hull->fixed)
			hull->fixed = speed;
	}
}

void h2_jolt_hulls_tick(void)
{
	if (h2jh_enabled())
		ragdolls_props_hull_step();
	h2_player_bodies_tick();
}

#else // HALO_JOLT

boolean h2_jolt_hull_setting(void)
{
	return FALSE;
}

boolean h2_jolt_hull_engine_rukus(void)
{
	return FALSE;
}

boolean h2_jolt_hull_begin(long vehicle_index, struct h2vp_definition const *definition, struct physics_definition const *physics)
{
	return FALSE;
}

void h2_jolt_hull_center(long vehicle_index, real_point3d *center)
{
}

boolean h2_jolt_hull_touching(long vehicle_index)
{
	return FALSE;
}

void h2_jolt_hull_push(long vehicle_index, real_vector3d const *acceleration, real_vector3d const *turning)
{
}

void h2_jolt_hull_kick(long vehicle_index, real_vector3d const *acceleration, real_vector3d const *turning)
{
}

void h2_jolt_hull_turn(long vehicle_index, real_vector3d const *angular_acceleration)
{
}

boolean h2_jolt_hull_of(long object_index)
{
	return FALSE;
}

void h2_jolt_hulls_tick(void)
{
}

#endif
