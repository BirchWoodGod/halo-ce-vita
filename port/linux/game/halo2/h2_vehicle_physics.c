/* One rule here is checked against Kirk's Halo 2 decompilation
(Halo 2: kirklandsig/halo2-decompiled, src/ paths; credit KirkLazarus and
contributors) and matches it: the rider thrown out of an upside-down
vehicle, characters/bipeds.cpp:938 biped_tick_movement_and_animation
@0xdd360 (k_inverted_exit_delay_seconds 0.55, bipeds.cpp:250, the seat's
own time first). Righting a vehicle is h2_spec_play.c's FLIP_RULES
(vehicles/vehicles.cpp:1168 vehicle_update_flip_recovery @0xef870). The
other rules listed here are not yet checked against it; each is kept as it
is until it is, or until it is observed - the real game (MCC, or the H2EK's
tag test run as a program) against this port on the retail maps.
  - the force model: controls and steering, the Warthog's and the
        Ghost's, the engine and gears, the brakes, the contact counters, the
        friction and anti-gravity points, the step and its brake. Observe:
        top speed, acceleration, braking and turning circles timed in MCC (a
        Warthog and a Ghost on Coagulation's flats) against the same drives
        here.
  - the fighter: its tricks (a roll left or right, a loop) and its
        tuning (the trick's wait and lengths, the lift's speeds, the trick's
        strafe, the drift's brake, the 0.4 throttle floor, the dive's
        climb). Observe: a Banshee's tricks, idle drift and dives timed in
        MCC.
  - a rider is thrown out when the vehicle is upside down and touching
        longer than the seat's turnover time (0.55 s when the seat has
        none). Observe: a Warthog flipped with riders in MCC, timed.
  - a seat's aim clamped to its yaw and pitch limits; the looking vector
        free. Observe: a Warthog gunner and a Ghost driver turning past
        their limits in MCC.
  - a dying vehicle's push: the destroyed response's acceleration about
        the marker's forward, turned at random between its inner and outer
        cone angles. Observe: Warthogs and Ghosts destroyed by the same
        grenade in MCC: their flight's spread.
  - a hit on a child part (a turret) goes to the child alone unless the
        parent takes body damage for its children; turrets do not die from
        damage; the hit passes to the child's riders. Observe: shoot a
        Warthog's turret in MCC: the hull's state and the gunner's health.
  - a flying vehicle with power is held inside the level's vehicle floor
        and ceiling (a spring of 6 a second, vertical speed damped 0.3 a
        second). Observe: a Banshee flown up into a level's ceiling in MCC.
  - an impulse on a force model vehicle: its gravity scale's; a jeep
        with more than half its wheels not gripping takes 45% of the part
        along its floor of a push into the ground. Observe: a grenade under
        a Warthog on its wheels and on two wheels in MCC.
  - a rider getting in or out pushes the vehicle down at his place (his
        mass over the vehicle's, x dt x gravity x the seat's entrance or
        exit scale). Observe: a Ghost's dip as the player boards in MCC. */

/*
H2_VEHICLE_PHYSICS.C

port: Halo 2's vehicle force model on a Halo 2 level, in place of the stand-in
vehicle's (vehicles.c): Halo 2's game-side vehicle physics, each tick
summing forces and torques on one rigid body - the vehicle's - from its
Halo 2 tags (h2_vehicle_physics.h, read by the level's builder). The body
then moves as this engine moves a vehicle (physics.c's
physics_update_with_forces: its velocities, its mass points as its hull
against the world); none of the model's arithmetic is this engine's, so it
can stand on another solver's body as it is.

- Friction points (the Warthog's wheels): a sphere of the point's radius
  at its marker against the world; compression = radius - distance
  (0.001..radius), normal force N = mass (gravity / ground depth x
  compression - ground damp x normal velocity). The contact's velocity in
  the ground's plane; a powered point's along its rolling direction is the
  wheel's (gear ratio x engine angular velocity); a front turning point
  rolls the steering angle turned, a rear one against it. Within the
  point's moving friction velocity difference it grips: F = -slip x
  sqrt(0.9 ground friction) x fraction of mass x dt x slope x N; past it it
  slides: F = -slip direction x sqrt(0.9 ground moving friction) x fraction
  x slope x N. Slope = 1 - (slope 0 - n.k) / (slope 0 - slope 1), pinned.
  A braking Warthog's wheels lock (their whole velocity slips). The powered
  points' forward pushes are the engine's load.
- Engine: its load slews to the throttle less its speed at 45.45 a second;
  its angular velocity gains (load x ratio + torque) / momentum x dt, the
  torque its gear's cruising and loaded curves blended by the load,
  0.05..1.3 times its maximum; gears up and down at their engine scales
  after their minimum times, a shift taking 0.05 s, reverse and first at
  once, neutral when coasting below a quarter of its maximum.
- Anti-gravity points (the Ghost's): a ray down radius + height (scaled by
  the bank lift) from its marker; lift = (gravity c^2 - damp x normal
  velocity) x strength x mass x power x upright, c = 1 - (distance -
  radius) / height, upright ramping on up.z between normal k0 and k1, a
  small bob (its damage state's error).
- The Ghost (type 4): its ground g (touching points / all x up.z, at least
  0.4, slewed 0.1 a tick); a target velocity from the stick turned into its
  frame, forward and slide speeds blended by the stick's angle, cut on
  slopes (up to 33%), x0.8 braking, x the boost; accelerations capped by
  its acceleration or deceleration, less while touching and steering past
  45 degrees; a yaw torque toward sqrt(2 |steer| x max), countersteering
  harder; off the ground a levelling torque leaning with the stick up to 80
  degrees.
- The step: v += F/m dt, w += I^-1 tau dt; then a brake (the Warthog's
  parking brake) takes velocity off, at most 270 wu/s^2 (level) and 18
  rad/s^2.

HALO_H2_STOCK_VEHICLE_PHYSICS: the stand-in's physics (a comparison);
HALO_H2_VEHICLE_LOG: each driven vehicle's state every 5 ticks.
*/

#include "cseries.h"
#include "ptick.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "math/real_math.h"
#include "math/matrix_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_features.h"
#include "physics/collision_model_definitions.h"
#include "physics/collisions.h"
#include "physics/physics.h"
#include "physics/physics_definitions.h"
#include "physics/friction_datum.h"
#include "physics/mass_point_datum.h"
#include "scenario/scenario.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "units/units.h"
#include "units/vehicle_datum.h"
#include "models/model_animation_definitions.h"
#include "h2_vehicle_physics.h"

/* (h3_sound1.c: a Halo 3 vehicle's points touching - its rolling and grinding sounds) */
boolean h3_level_direct_loaded(void);
void h3_sound1_vehicle_contact(long vehicle_index, real_point3d const *point, long object_index, short material_index, short material_type,
	real speed, real slip, boolean wheel);
#include "h2_collision_damage.h"
#include "h2_jolt_hull.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
real h2_vehicle_boost_scale(long vehicle_index);
boolean h2_vehicle_boost_capable(long vehicle_index);

/* ---------- constants */

enum
{
	H2VP_MAXIMUM_VEHICLES = 64,
	H2VP_MAXIMUM_DEFINITIONS = 16,
	H2VP_NO_GEAR = -1,
	H2VP_NO_SHIFT = -2,
	H2VP_VEHICLE_TYPE_TANK = 0,
	H2VP_VEHICLE_TYPE_JEEP = 1,
	H2VP_VEHICLE_TYPE_SCOUT = 4,
	H2VP_VEHICLE_TYPE_FIGHTER = 5,
	H2VP_VEHICLE_TYPE_TURRET = 6,
	/* (a fighter's tricks: a roll to the left or right,
	a loop end over end) */
	H2VP_TRICK_NONE = 0,
	H2VP_TRICK_LEFT = 1,
	H2VP_TRICK_RIGHT = 2,
	H2VP_TRICK_LOOP = 3,
};

/* (the fighter's tuning: a trick's wait, its lengths, the lift's
speeds, the trick's strafe, the drift's brake, the fighter's throttle, the
dive's climb) */
#define H2VP_TRICK_WAIT 1.5f
#define H2VP_TRICK_LOOP_SECONDS 1.5f
#define H2VP_TRICK_ROLL_SECONDS 1.5f
#define H2VP_LIFT_SPEED_FULL 1.5f
#define H2VP_LIFT_SPEED_NONE 0.5f
#define H2VP_TRICK_STRAFE 7.5f
#define H2VP_DRIFT_BRAKE 0.1f
#define H2VP_FIGHTER_THROTTLE 0.4f
#define H2VP_DIVE_CLIMB 0.4f
/* (Halo 3's Banshee, its fighter block's own values where they differ from these:
the trick's wait 2.2 s (its maximum trick frequency), its roll and loop 1.8 s
each, no climb or dive scale (0); the strafe 7.5, the drift's brake 0.1 are
these) */
#define H2VP_H3_TRICK_WAIT 2.2f
#define H2VP_H3_TRICK_SECONDS 1.8f
#define H2VP_H3_DIVE_CLIMB 0.0f
/* (a Halo 3 level's fighter on those values; HALO_H3_FIGHTER_TAG=0: Halo 2's, as before) */
static boolean h2vp_h3_fighter(void);

#define H2VP_DT (1.0f / 30.0f)
#define H2VP_PI 3.1415927f
/* (the hull's friction on the ground, at most this times its normal force:
Halo 2's hull is a Havok body whose contacts the engine solves; this body's
hull is the stand-in's mass points, their viscous friction capped) */
#define H2VP_HULL_FRICTION 1.0f

/* ---------- structures */

struct h2vp_vehicle
{
	long vehicle;
	struct h2vp_definition const *definition;
	/* (the controls) */
	real speed;
	real turn;
	real steering_angle;
	/* (the engine: its angular velocity, load, the drive's
	reaction, gear, the gear being shifted to and the shift's ticks, ticks
	in the gear, over its up-shift scale and under its down-shift scale) */
	real engine_angular_velocity;
	real engine_load;
	real drive_reaction;
	signed char gear;
	signed char pending_gear;
	unsigned char shift_ticks;
	unsigned char gear_ticks;
	unsigned char upshift_ticks;
	unsigned char downshift_ticks;
	/* (the brakes) */
	unsigned char brake_ticks;
	unsigned char idle_ticks;
	/* (ticks off the ground, touching, upside down and touching) */
	unsigned char airborne_ticks;
	unsigned char contact_ticks;
	unsigned char upside_down_ticks;
	/* (a rigid hull's: ticks by the game's at-rest rule) */
	unsigned char rest_ticks;
	/* (the Ghost's ground) */
	real ground;
	/* (the e-brake held, this tick) */
	boolean e_brake;
	/* (a fighter's trick: its kind and its ticks since it began -
	or since the last one did) */
	unsigned char trick;
	unsigned char trick_ticks;
	/* (each friction point's: set when not gripping) */
	unsigned long contact_flags;
	real wheel_spin;
	boolean touching;
	/* (the log's) */
	long gripping, sliding, hull_points;
	real_vector3d last_velocity, outside_change, physics_change;
	unsigned long hull_mask;
	real last_wheel_speed;
	/* (the Halo 3 handling, h2_vehphys1.inc: each friction point sliding; ticks of an impact's hold) */
	unsigned long vp1_sliding;
	unsigned char vp1_impact_ticks;
	/* (the Halo 3 handling, tests: the last update's wheels / pads touching, the hull's touch: h3_gameplay.c's trace line) */
	unsigned char vp1_contacts;
	unsigned char vp1_hull;
	/* (each friction point's spring compression this update, 0 off the ground - the suspension overlays') */
	float vp1_compression[H2VP_MAXIMUM_POINTS];
	float vp1_depth;
	/* (Halo 3's fighter, h3vp_fighter: its strafe speed, its lift and thrust, its boost's timers, the brake of the
	last update; its forward speed and turn are speed and turn, its trick's kind and ticks trick and trick_ticks) */
	real h3_vertical;
	real h3_lift;
	real h3_thrust;
	real h3_boost_time, h3_boost_decay_time;
	real_vector3d h3_spin; /* (the spin it sets on its body this update, radians a second) */
	long h3_tick; /* (the game tick it last flew by h3vp_fighter; NONE never) */
	real h3_boost; /* (its boost's fraction while boosting, 0 not) */
	boolean h3_brake;
};

/* the state the step fills, a tick's */
struct h2vp_step
{
	real_point3d center;            /* the body's centre of mass */
	real_point3d center_of_mass;    /* (its place in the model: the stand-in's physics') */
	real_vector3d forward, left, up;
	real_vector3d velocity;         /* a second's */
	real_vector3d angular_velocity;
	real_vector3d force;            /* a mass's: world units a second squared */
	real_vector3d torque;           /* (r x the force a mass) */
	real_vector3d angular_acceleration; /* (radians a second squared, put as I alpha) */
	real steering;                  /* (the eased steering angle) */
	real reaction;                  /* (the powered points' forward pushes, the mass's) */
	long touching_antigrav;
	long gripping, touching_friction, sliding;
	boolean moving_ground;
};

/* ---------- globals */

static struct
{
	long scenario;
	boolean halo2;
	/* (a Halo 3 level - its Warthog, Mongoose and Ghost on this force model, h2_vehphys1.inc) */
	boolean halo3;
	struct
	{
		long definition_index;
		struct h2vp_definition const *physics;
	} definitions[H2VP_MAXIMUM_DEFINITIONS];
	long definition_count;
	struct h2vp_vehicle vehicles[H2VP_MAXIMUM_VEHICLES];
	/* (halo_map_generation when the level's values were taken) */
	unsigned long generation;
} h2vp = { NONE };

static boolean h3vp_fighter_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_FIGHTER_LOG") && atoi(getenv("HALO_H3_FIGHTER_LOG"));
	return on;
}

static boolean h2vp_h3_fighter(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_FIGHTER_TAG") && !atoi(getenv("HALO_H3_FIGHTER_TAG")));
	return h2vp.halo3 && on;
}

/* (HALO_H2_VEHICLE_LOG=2: each wheel's compression, normal, side and
forward force, a mass's) */
static boolean h2vp_wheel_log;
static char h2vp_wheel_log_text[512];
static int h2vp_wheel_log_length;

extern unsigned long halo_map_generation;

/* ---------- private code */

static void h2vp_level(void)
{
	char const *name;
	long i;

	/* (the map's generation too: consecutive maps' scenarios can have the
	same tag index - burial_mounds and coagulation, one after the other, did
	-, and the definitions and vehicles kept then point into the map gone,
	a vehicle of the same object index finding its slot with the last map's
	definition: a segfault in h2vp_antigrav) */
	if (h2vp.scenario == global_scenario_index && h2vp.generation == halo_map_generation)
		return;
	h2vp.scenario = global_scenario_index;
	h2vp.generation = halo_map_generation;
	name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : "";
	h2vp.halo2 = name && !strncmp(name, "h2\\", 3) && !getenv("HALO_H2_STOCK_VEHICLE_PHYSICS");
	{
		boolean halo3_mode_active(void);

		h2vp.halo3 = !h2vp.halo2 && global_scenario_index != NONE && halo3_mode_active() && !getenv("HALO_H2_STOCK_VEHICLE_PHYSICS");
	}
	h2vp.definition_count = 0;
	for (i = 0; i < H2VP_MAXIMUM_VEHICLES; i++)
		h2vp.vehicles[i].vehicle = NONE;
}

/* the force model's values of a vehicle's definition (its string list
"<definition's name> physics"), NULL if it has none */
static boolean vp1_wants(long definition_index);

/* (vehphys1: vehphys1 TRUE - also a Halo 3 level's Warthog, Mongoose or Ghost while its handling is this round's;
made TRUE - any Halo 3 level's vehicle, for what its made values say besides its handling) */
static struct h2vp_definition const *h2vp_definition_find_as(long definition_index, boolean vehphys1, boolean made)
{
	struct h2vp_definition const *physics = NULL;
	char name[256];
	long i, list;

	h2vp_level();
	if (!h2vp.halo2 && !(made && h2vp.halo3) && (!vehphys1 || !h2vp.halo3 || !vp1_wants(definition_index)))
		return NULL;
	for (i = 0; i < h2vp.definition_count; i++)
	{
		if (h2vp.definitions[i].definition_index == definition_index)
			return h2vp.definitions[i].physics;
	}
	snprintf(name, sizeof(name), "%s physics", tag_get_name(definition_index));
	list = tag_loaded('str#', name);
	if (list != NONE)
	{
		struct string_list *strings = (struct string_list *)tag_get('str#', list);

		/* (its first string; a second is its damage definition, h2_vehicle_damage.c) */
		if (strings->strings.count >= 1)
		{
			struct string_list_entry *entry = TAG_BLOCK_GET_ELEMENT(&strings->strings, 0, struct string_list_entry);
			struct h2vp_definition const *candidate = (struct h2vp_definition const *)xbox_pointer(entry->string.address);

			if (entry->string.size >= (long)sizeof(struct h2vp_definition) && candidate && candidate->magic == H2VP_MAGIC &&
				candidate->version == H2VP_VERSION && candidate->mass > 0.0f && candidate->gear_count <= H2VP_MAXIMUM_GEARS &&
				candidate->friction_count <= H2VP_MAXIMUM_POINTS && candidate->antigrav_count <= H2VP_MAXIMUM_POINTS &&
				(((candidate->type == H2VP_VEHICLE_TYPE_JEEP || candidate->type == H2VP_VEHICLE_TYPE_TANK) && candidate->friction_count > 0 &&
					candidate->gear_count > 0 &&
					candidate->engine_maximum_angular_velocity > 0.001f && candidate->engine_momentum > 0.0f) ||
				(candidate->type == H2VP_VEHICLE_TYPE_SCOUT && candidate->antigrav_count > 0) ||
				candidate->type == H2VP_VEHICLE_TYPE_FIGHTER || candidate->type == H2VP_VEHICLE_TYPE_TURRET))
			{
				physics = candidate;
			}
		}
	}
	if (h2vp.definition_count < H2VP_MAXIMUM_DEFINITIONS)
	{
		h2vp.definitions[h2vp.definition_count].definition_index = definition_index;
		h2vp.definitions[h2vp.definition_count++].physics = physics;
	}
	platform_log("h2 vehicle physics: %s: %s", tag_get_name(definition_index), physics ? "Halo 2's force model" : "the stand-in's");
	/* (for checking: its Halo 2 handling values as the level read them) */
	if (physics)
	{
		long g;

		platform_log("h2 vehicle physics: %s: type %d control %d specific %d, speed %.2f/%.2f wu/s accel %.2f/%.2f, slide %.2f/%.2f accel %.2f/%.2f, "
			"turn %.1f/%.1f deg at %.1f deg/s, overdampen %.1f^%.2f, turn scale %.2f, engine %.2f rad/s momentum %.3f, %ld gears, "
			"ground friction %.2f moving %.2f depth %.3f damp %.2f slope %.2f..%.2f, gravity scale %.2f, mass %.1f, damping %.3f/%.3f, flags %lx/%lx",
			tag_get_name(definition_index), (int)physics->type, (int)physics->control, (int)physics->specific_type, physics->speed[0], physics->speed[1],
			physics->speed[2], physics->speed[3], physics->slide[0], physics->slide[1], physics->slide[2], physics->slide[3], physics->turn_angles[0],
			physics->turn_angles[1], physics->turn_rate, physics->overdampen_cusp, physics->overdampen_exponent, physics->turn_scale,
			physics->engine_maximum_angular_velocity, physics->engine_momentum, physics->gear_count, physics->ground_friction,
			physics->ground_moving_friction, physics->ground_depth, physics->ground_damp, physics->slope[0], physics->slope[1], physics->gravity_scale,
			physics->mass, physics->linear_damping, physics->angular_damping, physics->vehicle_flags, physics->physics_flags);
		for (g = 0; g < physics->gear_count; g++)
		{
			struct h2vp_gear const *gear = &physics->gears[g];

			platform_log("h2 vehicle physics: %s: gear %ld ratio %.3f up after %.2f s over %.2f, down after %.2f s under %.2f, loaded %.1f..%.1f peak %.2f^%.2f max %.1f 2x %.1f, cruising %.1f..%.1f peak %.2f^%.2f max %.1f 2x %.1f",
				tag_get_name(definition_index), g, gear->ratio, gear->minimum_upshift_time, gear->upshift_scale, gear->minimum_downshift_time,
				gear->downshift_scale, gear->loaded[0], gear->loaded[1], gear->loaded[2], gear->loaded[3], gear->loaded[4], gear->loaded[5],
				gear->cruising[0], gear->cruising[1], gear->cruising[2], gear->cruising[3], gear->cruising[4], gear->cruising[5]);
		}
		for (g = 0; g < physics->friction_count; g++)
		{
			struct h2vp_friction_point const *f = &physics->friction[g];

			platform_log("h2 vehicle physics: %s: friction point %ld at %.3f %.3f %.3f flags %lx fraction %.3f radius %.3f moving dv %.2f e-brake %.2f/%.2f dv %.2f",
				tag_get_name(definition_index), g, f->position[0], f->position[1], f->position[2], f->flags, f->fraction, f->radius,
				f->moving_velocity_difference, f->e_brake_friction, f->e_brake_moving_friction, f->e_brake_moving_velocity_difference);
		}
		for (g = 0; g < physics->antigrav_count; g++)
		{
			struct h2vp_antigrav_point const *a = &physics->antigrav[g];

			platform_log("h2 vehicle physics: %s: anti-gravity point %ld at %.3f %.3f %.3f flags %lx strength %.2f height %.3f damp %.2f radius %.3f normal %.2f..%.2f error %.2f",
				tag_get_name(definition_index), g, a->position[0], a->position[1], a->position[2], a->flags, a->strength, a->height, a->damp,
				a->radius, a->normal_k0, a->normal_k1, a->error);
		}
	}
	return physics;
}

/* (tests: h3_gameplay.c's "vehload" / "vehlift", h2_spec_probe.c's
"vreset") a vehicle's force model state forgotten - its engine, gear,
steering and wheels start again as a vehicle just boarded */
void h2_vehicle_physics_forget(
	long vehicle_index)
{
	long i;
	void vehphys1_forget(long vehicle_index);

	for (i = 0; i < H2VP_MAXIMUM_VEHICLES; i++)
	{
		if (h2vp.vehicles[i].vehicle == vehicle_index)
			h2vp.vehicles[i].vehicle = NONE;
	}
	vehphys1_forget(vehicle_index);
}

/* the force model's state goes with the game state: a checkpoint saved keeps a copy of every
vehicle's slot (steering, sliding wheels, impact hold, the Ghost's ground, the engine), and a load of that checkpoint
puts it back; any other load (a core load, a saved game from disk, another level's) starts every vehicle afresh as one
just boarded. While a game's vehphys switch is off (HALO_H2_VEHPHYS1=0 / HALO_H3_VEHPHYS1=0): nothing */
static struct
{
	boolean valid;
	long tick;
	long scenario;
	unsigned long generation;
	struct h2vp_vehicle vehicles[H2VP_MAXIMUM_VEHICLES];
} h2vp_saved;

static int vp1_switch(boolean halo3);

void h2_vehicle_physics_game_state_saved(
	void)
{
	h2vp_saved.valid = FALSE;
	if (h2vp.scenario == NONE || h2vp.scenario != global_scenario_index || (!h2vp.halo2 && !h2vp.halo3) || !vp1_switch(h2vp.halo3))
		return;
	h2vp_saved.valid = TRUE;
	h2vp_saved.tick = (long)game_time_get();
	h2vp_saved.scenario = h2vp.scenario;
	h2vp_saved.generation = h2vp.generation;
	memcpy(h2vp_saved.vehicles, h2vp.vehicles, sizeof(h2vp_saved.vehicles));
}

void h2_vehicle_physics_game_state_loaded(
	void)
{
	long i;

	if (h2vp.scenario == NONE || (!h2vp.halo2 && !h2vp.halo3) || !vp1_switch(h2vp.halo3))
		return;
	if (h2vp_saved.valid && h2vp_saved.scenario == h2vp.scenario && h2vp_saved.generation == h2vp.generation &&
		h2vp_saved.tick == (long)game_time_get())
	{
		memcpy(h2vp.vehicles, h2vp_saved.vehicles, sizeof(h2vp.vehicles));
		platform_log("vehphys2: force model state put back with the checkpoint of tick %ld", h2vp_saved.tick);
		return;
	}
	for (i = 0; i < H2VP_MAXIMUM_VEHICLES; i++)
		h2vp.vehicles[i].vehicle = NONE;
	platform_log("vehphys2: a game state load at tick %ld: the force model's vehicles start afresh", (long)game_time_get());
}

static struct h2vp_definition const *h2vp_definition_find(long definition_index, boolean vehphys1)
{
	return h2vp_definition_find_as(definition_index, vehphys1, FALSE);
}

/* (h2_vehicle_boost.c, a Halo 3 level's canopies and hatches) a vehicle
definition's made values on a Halo 3 level too, whatever drives it there */
struct h2vp_definition const *h2_vehicle_physics_definition_made(long definition_index)
{
	return h2vp_definition_find_as(definition_index, FALSE, TRUE);
}

static struct h2vp_definition const *h2vp_definition_of(long definition_index)
{
	return h2vp_definition_find(definition_index, FALSE);
}

/* (h2_vehicle_boost.c) a vehicle definition's force model values, NULL if
it has none */
struct h2vp_definition const *h2_vehicle_physics_definition(long definition_index)
{
	return h2vp_definition_of(definition_index);
}

static struct h2vp_vehicle *h2vp_vehicle_get(long vehicle_index, struct h2vp_definition const *definition, boolean create)
{
	long i, free_slot = NONE;

	for (i = 0; i < H2VP_MAXIMUM_VEHICLES; i++)
	{
		if (h2vp.vehicles[i].vehicle == vehicle_index)
		{
			/* (ptick.h) a vehicle's Halo 2 physics state is kept HERE, outside
			the game state a speculative update's snapshot puts back (its
			gears, wheel spin, contact ticks: advanced every update): a
			vehicle with it is not speculated */
			if (HALO_PTICK_GUARDED(_ptick_abort_other, "h2 vehicle physics"))
				return NULL;
			return &h2vp.vehicles[i];
		}
		if (free_slot == NONE && (h2vp.vehicles[i].vehicle == NONE || !object_try_and_get(h2vp.vehicles[i].vehicle)))
			free_slot = i;
	}
	if (!create || free_slot == NONE)
	{
		/* (said once) */
		static boolean said;

		if (create && !said)
		{
			said = TRUE;
			platform_log("h2 vehicle physics: more than %d force model vehicles - vehicle %lx on the engine's own", H2VP_MAXIMUM_VEHICLES,
				(unsigned long)vehicle_index);
		}
		return NULL;
	}
	if (HALO_PTICK_GUARDED(_ptick_abort_other, "h2 vehicle physics"))
		return NULL;
	csmemset(&h2vp.vehicles[free_slot], 0, sizeof(h2vp.vehicles[free_slot]));
	h2vp.vehicles[free_slot].vehicle = vehicle_index;
	h2vp.vehicles[free_slot].definition = definition;
	h2vp.vehicles[free_slot].gear = H2VP_NO_GEAR;
	h2vp.vehicles[free_slot].pending_gear = H2VP_NO_SHIFT;
	h2vp.vehicles[free_slot].h3_tick = NONE;
	return &h2vp.vehicles[free_slot];
}

static real h2vp_sign(real value)
{
	return value == 0.0f ? 0.0f : (value < 0.0f ? -1.0f : 1.0f);
}

static real h2vp_dot(real_vector3d const *a, real_vector3d const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

static void h2vp_cross(real_vector3d const *a, real_vector3d const *b, real_vector3d *result)
{
	real_vector3d r;

	r.i = a->j * b->k - a->k * b->j;
	r.j = a->k * b->i - a->i * b->k;
	r.k = a->i * b->j - a->j * b->i;
	*result = r;
}

static void h2vp_add_scaled(real_vector3d *a, real_vector3d const *b, real scale)
{
	a->i += b->i * scale;
	a->j += b->j * scale;
	a->k += b->k * scale;
}

static void h2vp_scale(real_vector3d *v, real scale)
{
	v->i *= scale;
	v->j *= scale;
	v->k *= scale;
}

static real h2vp_length(real_vector3d const *v)
{
	return (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
}

/* (206094) made unit length, its length returned (0 and untouched: too short) */
static real h2vp_normalize(real_vector3d *v)
{
	real length = h2vp_length(v);

	if (fabs(length) < 0.0001f)
		return 0.0f;
	v->i /= length;
	v->j /= length;
	v->k /= length;
	return length;
}

static void h2vp_limit(real_vector3d *v, real maximum)
{
	real length_squared = h2vp_dot(v, v);

	if (length_squared > maximum * maximum)
	{
		real scale = maximum / (real)sqrt(length_squared);

		v->i *= scale;
		v->j *= scale;
		v->k *= scale;
	}
}

static real h2vp_normalize2d(real *x, real *y)
{
	real length = (real)sqrt(*x * *x + *y * *y);

	if (fabs(length) < 0.0001f || length == 0.0f)
	{
		*x = 1.0f;
		*y = 0.0f;
		return 0.0f;
	}
	*x /= length;
	*y /= length;
	return length;
}

/* a value moved toward rates' maximum (direction > 0) or minimum
by its acceleration, its deceleration while it is on the other side */
static void h2vp_rate_step(real *value, real const *rates, real direction)
{
	if (direction != 0.0f)
	{
		real acceleration = (real)fabs(direction) * rates[2] * H2VP_DT;
		real deceleration = (real)fabs(direction) * rates[3] * H2VP_DT;

		if (direction > 0.0f)
		{
			if (*value <= -deceleration)
				*value += deceleration;
			else if (*value >= 0.0f)
				*value += acceleration;
			else
				*value = (*value / deceleration + 1.0f) * acceleration;
			*value = *value > rates[0] ? rates[0] : *value;
		}
		else
		{
			if (*value >= deceleration)
				*value -= deceleration;
			else if (*value <= 0.0f)
				*value -= acceleration;
			else
				*value = (*value / deceleration - 1.0f) * acceleration;
			*value = *value > -rates[1] ? *value : -rates[1];
		}
	}
}

/* a value moved toward a bound, not past it */
static void h2vp_approach(real *value, real const *rates, real bound)
{
	if (*value > bound)
	{
		h2vp_rate_step(value, rates, -1.0f);
		if (bound >= *value)
			*value = bound;
	}
	else if (bound > *value)
	{
		h2vp_rate_step(value, rates, 1.0f);
		if (*value >= bound)
			*value = bound;
	}
}

/* a torque curve's torque at an engine angular velocity */
static real h2vp_curve_torque(struct h2vp_definition const *d, float const *curve, real angular_velocity)
{
	real maximum = d->engine_maximum_angular_velocity;
	real peak = maximum * (curve[2] < 0.001f ? 0.001f : curve[2]);

	if (peak > angular_velocity)
		return peak > 0.001f ? (curve[1] - curve[0]) / peak * angular_velocity + curve[0] : 0.0f;
	if (angular_velocity >= maximum)
	{
		real slope = (curve[5] - curve[4]) / maximum;

		return curve[4] - maximum * slope + slope * angular_velocity;
	}
	if (fabs(maximum - peak) > 0.0001f && fabs(curve[1]) > 0.001f)
	{
		real slope = (curve[4] - curve[1]) / (maximum - peak);
		real fraction = (slope * angular_velocity + curve[1] - slope * peak) / curve[1];

		if (fraction >= 0.0f && fraction <= 1.0f)
			fraction = (real)pow(fraction, curve[3]);
		return fraction * curve[1];
	}
	return 0.0f;
}

static real h2vp_gear_ratio(struct h2vp_definition const *d, long gear)
{
	return gear >= 0 && gear < d->gear_count ? d->gears[gear].ratio : 0.0f;
}

/* braking: a moment after the brake (or the throttle against the
motion) begins, or while the brake is held */
static boolean h2vp_braking(struct h2vp_vehicle const *s, boolean brake_control)
{
	return s->brake_ticks && (s->brake_ticks * H2VP_DT < 0.5f || brake_control);
}

/* the gear to shift to: neutral coasting slowly; a wheeled vehicle's
(type 1) reverse or first gear as the throttle's direction, up and down at
its engine's shift points; a tank's (type 0) as it is - its control's,
h2vp_tank_controls */
static long h2vp_gear_choose(struct h2vp_vehicle *s, real throttle_input, boolean brake_control, long driver)
{
	struct h2vp_definition const *d = s->definition;
	boolean braking = h2vp_braking(s, brake_control);
	long current = s->gear, gear = current;
	real throttle = braking ? 0.0f : throttle_input;
	real ratio = PIN(s->engine_angular_velocity / d->engine_maximum_angular_velocity, 0.0f, 1.0f);

	if (throttle == 0.0f)
	{
		if (d->engine_maximum_angular_velocity * 0.25f > s->engine_angular_velocity ||
			(driver == NONE && s->gear_ticks * H2VP_DT > 1.0f))
		{
			return H2VP_NO_GEAR;
		}
	}
	else if (d->type != H2VP_VEHICLE_TYPE_JEEP)
	{
	}
	else if (throttle < 0.0f)
	{
		if (!braking)
			return 0;
	}
	else if (current < 1)
	{
		if (!braking)
			return 1;
	}
	else
	{
		struct h2vp_gear const *g = &d->gears[current];

		if (s->upshift_ticks * H2VP_DT > g->minimum_upshift_time && throttle >= ratio && ratio > g->upshift_scale)
			gear = PIN(current + 1, 1, d->gear_count - 1);
		if (s->downshift_ticks * H2VP_DT > g->minimum_downshift_time && g->downshift_scale > ratio)
		{
			if (gear <= 0 || current - 1 < 1)
				return 1;
			gear = current - 1;
		}
	}
	return gear;
}

/* the engine run a tick */
static void h2vp_engine_update(struct h2vp_vehicle *s, real throttle_input, long new_gear, boolean brake_control)
{
	struct h2vp_definition const *d = s->definition;
	real maximum = d->engine_maximum_angular_velocity;
	real throttle = !s->shift_ticks && !h2vp_braking(s, brake_control) ? throttle_input : 0.0f;
	long current = s->gear;
	real gear_ratio = h2vp_gear_ratio(d, current);
	real engine = PIN(s->engine_angular_velocity, maximum * -0.5f, maximum * 1.5f) / maximum;
	boolean reversed = new_gear != H2VP_NO_SHIFT && (current >= 1) != (new_gear >= 1);

	s->engine_load = PIN(s->engine_load + (throttle - engine) * (H2VP_DT * 45.454544f), 0.0f, 1.0f);
	if (reversed || (current == H2VP_NO_GEAR && new_gear != current))
	{
		s->gear = (signed char)new_gear;
		s->pending_gear = H2VP_NO_SHIFT;
		s->gear_ticks = s->upshift_ticks = s->shift_ticks = s->downshift_ticks = 0;
	}
	else if (s->pending_gear == H2VP_NO_SHIFT && new_gear == current)
	{
		s->shift_ticks = 0;
		s->gear_ticks = (unsigned char)MIN(s->gear_ticks + 1, 0xFF);
		if (current >= 0)
		{
			struct h2vp_gear const *g = &d->gears[current];

			s->upshift_ticks = engine > g->upshift_scale ? (unsigned char)MIN(s->upshift_ticks + 1, 0xFF) : 0;
			s->downshift_ticks = g->downshift_scale > engine ? (unsigned char)MIN(s->downshift_ticks + 1, 0xFF) : 0;
		}
	}
	else
	{
		long delay = MAX(1, (long)(TICKS_PER_SECOND * 0.05f));

		if (!s->shift_ticks)
		{
			s->pending_gear = (signed char)new_gear;
			s->shift_ticks = 1;
		}
		else if (s->shift_ticks == delay)
		{
			s->gear = s->pending_gear;
			s->pending_gear = H2VP_NO_SHIFT;
			s->gear_ticks = s->upshift_ticks = s->shift_ticks = s->downshift_ticks = 0;
		}
		else
			s->shift_ticks++;
	}
	if (s->gear >= 0)
	{
		struct h2vp_gear const *g = &d->gears[s->gear];
		real torque = h2vp_curve_torque(d, g->cruising, s->engine_angular_velocity) * (1.0f - s->engine_load) +
			h2vp_curve_torque(d, g->loaded, s->engine_angular_velocity) * s->engine_load;

		s->engine_angular_velocity += (s->drive_reaction * gear_ratio + torque) / d->engine_momentum * H2VP_DT;
		s->engine_angular_velocity = PIN(s->engine_angular_velocity, maximum * 0.05f, maximum * 1.3f);
	}
	else
		s->engine_angular_velocity *= 0.95f;
}

/* the throttle's and steering's values, and the steering angle
slewed toward the eased angle to the driver's facing; the eased angle */
static real h2vp_controls_update(struct h2vp_vehicle *s, struct vehicle_datum const *vehicle, real angle, boolean braking)
{
	struct h2vp_definition const *d = s->definition;
	real throttle = vehicle->unit.throttle.i, steering = vehicle->unit.throttle.j;
	real cusp, exponent, eased, target, rate, minimum, maximum, difference;

	if (braking)
	{
		h2vp_approach(&s->speed, d->speed, 0.0f);
		if (d->control != 2)
			h2vp_approach(&s->turn, d->slide, 0.0f);
	}
	else
	{
		h2vp_approach(&s->speed, d->speed, (throttle < 0.0f ? d->speed[1] : d->speed[0]) * throttle);
		/* (a tank's turn is its control's: h2vp_tank_controls) */
		if (d->control != 2)
			h2vp_approach(&s->turn, d->slide, (steering < 0.0f ? d->slide[1] : d->slide[0]) * steering);
	}
	cusp = DEGREES_TO_RADIANS(d->overdampen_cusp == 0.0f ? 1.0f : d->overdampen_cusp);
	exponent = d->overdampen_exponent == 0.0f ? 1.0f : d->overdampen_exponent;
	angle = PIN(angle, -H2VP_PI, H2VP_PI);
	eased = (real)pow(fabs(angle / cusp), exponent) * (angle >= 0.0f ? 1.0f : -1.0f) * cusp;
	eased = PIN(eased, -H2VP_PI, H2VP_PI);
	target = s->gear ? eased : -eased;
	rate = DEGREES_TO_RADIANS(d->turn_rate);
	minimum = DEGREES_TO_RADIANS(d->turn_angles[1]);
	maximum = DEGREES_TO_RADIANS(d->turn_angles[0]);
	difference = target - s->steering_angle;
	if (difference != 0.0f)
	{
		real direction = difference > 0.0f ? 1.0f : -1.0f;
		real remaining;

		s->steering_angle = PIN(direction * rate * H2VP_DT + s->steering_angle, minimum, maximum);
		remaining = h2vp_sign(target - s->steering_angle);
		if (direction != remaining)
			s->steering_angle = target;
	}
	return eased;
}

/* (206090) a point's velocity: the body's at it */
static void h2vp_point_velocity(struct h2vp_step const *step, real_vector3d const *radius, real_vector3d *velocity)
{
	h2vp_cross(&step->angular_velocity, radius, velocity);
	velocity->i += step->velocity.i;
	velocity->j += step->velocity.j;
	velocity->k += step->velocity.k;
}

/* a point of the model's space in the world: the body's position is its
centre of mass, the model's origin the centre's place in it back from it
(objects.c's node matrices) */
static void h2vp_point_world(struct vehicle_datum const *vehicle, struct h2vp_step const *step, float const *place, real_point3d *point)
{
	real x = place[0] - step->center_of_mass.x, y = place[1] - step->center_of_mass.y, z = place[2] - step->center_of_mass.z;

	point->x = vehicle->object.position.x + step->forward.i * x + step->left.i * y + step->up.i * z;
	point->y = vehicle->object.position.y + step->forward.j * x + step->left.j * y + step->up.j * z;
	point->z = vehicle->object.position.z + step->forward.k * x + step->left.k * y + step->up.k * z;
}

/* the force a point's force puts on the body: its force and its torque
about the centre of mass */
static void h2vp_apply(struct h2vp_step *step, real_vector3d const *radius, real_vector3d const *force)
{
	real_vector3d torque;

	step->force.i += force->i;
	step->force.j += force->j;
	step->force.k += force->k;
	h2vp_cross(radius, force, &torque);
	step->torque.i += torque.i;
	step->torque.j += torque.j;
	step->torque.k += torque.k;
}

/* a smooth noise in 0..1 (Halo 2's periodic function 8's table is the
engine's: a stand-in with its period, 28 of its input) */
static real h2vp_noise(real x)
{
	real t = x * (2.0f * H2VP_PI / 28.0f);

	return 0.5f + 0.25f * (real)sin(t * 7.0f) + 0.15f * (real)sin(t * 13.0f + 1.3f) + 0.1f * (real)sin(t * 29.0f + 2.1f);
}

/* (206090) the anti-gravity points' lift */
static void h2vp_antigrav(struct h2vp_vehicle *s, struct vehicle_datum const *vehicle, struct h2vp_step *step, long vehicle_index,
	real power)
{
	struct h2vp_definition const *d = s->definition;
	real gravity = global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND;
	long i;

	for (i = 0; i < d->antigrav_count; i++)
	{
		struct h2vp_antigrav_point const *a = &d->antigrav[i];
		real_point3d point;
		real_vector3d radius, velocity, probe;
		real bank, by_steering, by_stick, larger, lift_scale, radius_scaled, height_scaled;
		struct collision_result collision;

		h2vp_point_world(vehicle, step, a->position, &point);
		vector_from_points3d(&step->center, &point, &radius);
		h2vp_point_velocity(step, &radius, &velocity);
		/* (a banking vehicle lifts its turn's outside: the steering's bank
		reaction against the throttle's direction, or the stick's slide, x
		the point's side) */
		bank = PIN(d->bank_reaction * step->steering * 0.31830987f, -1.0f, 1.0f) * (vehicle->unit.throttle.i >= 0.0f ? -1.0f : 1.0f);
		by_stick = -(vehicle->unit.throttle.j * a->position[1]);
		by_steering = bank * bank * h2vp_sign(bank) * a->position[1];
		larger = fabs(by_stick) > fabs(by_steering) ? by_stick : by_steering;
		larger = larger > 0.0f ? PIN(larger - 0.1f, 0.0f, 1.0f) : PIN(larger + 0.1f, -1.0f, 0.0f);
		lift_scale = d->bank_lift * larger + 1.0f;
		radius_scaled = lift_scale * a->radius;
		height_scaled = lift_scale * a->height;
		set_real_vector3d(&probe, 0.0f, 0.0f, -(radius_scaled + height_scaled));
		if (collision_test_vector(_collision_test_for_bipeds_dead_flags, &point, &probe, vehicle_index, &collision))
		{
			real distance = (radius_scaled + height_scaled) * collision.t - radius_scaled;
			real upright, c, lift;
			real_vector3d force;

			if (fabs(a->normal_k1 - a->normal_k0) < 0.001f)
				upright = a->normal_k0 < step->up.k ? 1.0f : 0.0f;
			else if (a->normal_k1 > a->normal_k0)
				upright = a->normal_k0 < step->up.k ? (step->up.k < a->normal_k1 ? (step->up.k - a->normal_k0) / (a->normal_k1 - a->normal_k0) : 1.0f) : 0.0f;
			else
				upright = a->normal_k1 < step->up.k ? (step->up.k < a->normal_k0 ? (a->normal_k0 - step->up.k) / (a->normal_k0 - a->normal_k1) : 0.0f) : 1.0f;
			c = distance > 0.0f ? 1.0f - distance / height_scaled : 1.0f;
			lift = (gravity * c * c - a->damp * h2vp_dot(&velocity, &collision.plane.n)) * power * a->strength * upright;
			if (a->error > 0.0f)
			{
				real phase = (((real)((i + 1) / d->antigrav_count) * 0.1f + 0.9f) * (real)game_time_get() * H2VP_DT * 0.3f + (real)i * 42.0f);

				lift *= 1.0f - a->error * (h2vp_noise(phase) * 0.55f + 0.45f);
			}
			force = collision.plane.n;
			force.i *= lift;
			force.j *= lift;
			force.k *= lift;
			h2vp_apply(step, &radius, &force);
			step->touching_antigrav++;
			if (h2vp_wheel_log)
			{
				h2vp_wheel_log_length += snprintf(h2vp_wheel_log_text + h2vp_wheel_log_length, sizeof(h2vp_wheel_log_text) - h2vp_wheel_log_length,
					" [%ld h%.3f c%.2f L%.2f]", i, distance + radius_scaled, c, lift);
			}
		}
	}
}

/* (206090) the friction points' (the wheels') forces; whether they grip */
static boolean h2vp_friction(struct h2vp_vehicle *s, struct vehicle_datum const *vehicle, struct h2vp_step *step, long vehicle_index,
	real wheel_speed, real right_wheel_speed, boolean locked, boolean e_brake)
{
	struct h2vp_definition const *d = s->definition;
	real gravity = global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND;
	real steering_cosine = (real)cos(s->steering_angle), steering_sine = (real)sin(s->steering_angle);
	long i, processed = 0;

	s->contact_flags = 0;
	for (i = 0; i < d->friction_count; i++)
	{
		struct h2vp_friction_point const *f = &d->friction[i];
		boolean powered = TEST_FLAG(f->flags, _h2vp_friction_powered_bit) != 0;
		real_point3d point;
		real_vector3d radius, velocity, roll, force;
		struct collision_feature_list features;
		struct collision_plane contact;
		boolean touching = FALSE, sliding = FALSE;

		processed++;
		h2vp_point_world(vehicle, step, f->position, &point);
		vector_from_points3d(&step->center, &point, &radius);
		h2vp_point_velocity(step, &radius, &velocity);
		set_real_vector3d(&force, 0.0f, 0.0f, 0.0f);
		/* (its rolling direction: the body's forward, a turning point's
		turned by the steering angle about its up) */
		roll = step->forward;
		if (TEST_FLAG(f->flags, _h2vp_friction_front_turning_bit) || TEST_FLAG(f->flags, _h2vp_friction_rear_turning_bit))
		{
			real sine = TEST_FLAG(f->flags, _h2vp_friction_front_turning_bit) ? steering_sine : -steering_sine;

			roll.i = step->forward.i * steering_cosine + step->left.i * sine;
			roll.j = step->forward.j * steering_cosine + step->left.j * sine;
			roll.k = step->forward.k * steering_cosine + step->left.k * sine;
		}
		if (f->radius > 0.0f &&
			collision_get_features_in_sphere(_collision_test_for_bipeds_dead_flags, &point, f->radius, 0.0f, f->radius, vehicle_index, &features) &&
			collision_features_test_point(&features, &point, &contact) && contact.t > 0.0f)
		{
			real compression = PIN(contact.t, 0.001f, f->radius);
			real_vector3d const *n = &contact.plane.n;

			if (compression > 0.0001f)
			{
				real normal_velocity = h2vp_dot(&velocity, n);
				real normal = gravity / d->ground_depth * compression - d->ground_damp * normal_velocity;
				real_vector3d direction = roll, plane, slip;
				real along;

				force = *n;
				force.i *= normal;
				force.j *= normal;
				force.k *= normal;
				along = h2vp_dot(&direction, n);
				h2vp_add_scaled(&direction, n, -along);
				if (h2vp_normalize(&direction) != 0.0f)
				{
					real slip_speed, grip, moving, threshold, slope;
					real_vector3d friction;
					real_vector3d const *use = &slip;

					plane = velocity;
					h2vp_add_scaled(&plane, n, -normal_velocity);
					slip = plane;
					/* (a tank's: its left points - even - and right - odd - at
					their sides' speeds) */
					if (powered)
						h2vp_add_scaled(&slip, &direction, -((i & 1) ? right_wheel_speed : wheel_speed));
					else
						h2vp_add_scaled(&slip, &direction, -h2vp_dot(&plane, &direction));
					slip_speed = h2vp_length(&slip);
					grip = d->ground_friction;
					moving = d->ground_moving_friction;
					threshold = f->moving_velocity_difference;
					/* (the e-brake held, its points - the
					Warthog's rear wheels - locked, on their e-brake
					friction, moving friction and its velocity difference) */
					if (e_brake && TEST_FLAG(f->flags, _h2vp_friction_e_brake_bit))
					{
						grip = f->e_brake_friction;
						moving = f->e_brake_moving_friction;
						threshold = f->e_brake_moving_velocity_difference;
						use = &plane;
						slip_speed = h2vp_length(&plane);
					}
					if (locked)
					{
						use = &plane;
						slip_speed = h2vp_length(&plane);
					}
					slope = 1.0f - PIN((d->slope[0] - n->k) / (d->slope[0] - d->slope[1]), 0.0f, 1.0f);
					if (slip_speed > threshold)
					{
						friction = *use;
						h2vp_normalize(&friction);
						h2vp_scale(&friction, -(f->fraction * (real)sqrt(moving * 0.9f) * slope * normal));
						sliding = TRUE;
					}
					else
					{
						friction = *use;
						h2vp_scale(&friction, -((real)sqrt(grip * 0.9f) * f->fraction * H2VP_DT * slope * normal));
						step->gripping++;
					}
					add_vectors3d(&force, &friction, &force);
					/* (a powered point's push along its rolling direction: the
					engine's load) */
					if (powered)
					{
						real forward = h2vp_dot(&direction, &friction);

						step->reaction += forward > 0.0f ? -(real)fabs(forward) : (real)fabs(forward);
					}
				}
				touching = TRUE;
				step->touching_friction++;
				if (h2vp_wheel_log)
				{
					h2vp_wheel_log_length += snprintf(h2vp_wheel_log_text + h2vp_wheel_log_length, sizeof(h2vp_wheel_log_text) - h2vp_wheel_log_length,
						" [%ld c%.3f N%.2f lat%.2f lon%.2f %s n%.2f,%.2f,%.2f o%lx]", i, compression, normal, h2vp_dot(&force, &step->left), h2vp_dot(&force, &step->forward),
						sliding ? "S" : "g", n->i, n->j, n->k, (unsigned long)contact.object_index);
				}
			}
		}
		/* (a touching wheel's rolling or grinding sound: its speed over the ground, its slip past its threshold) */
		if (touching && h3_level_direct_loaded())
		{
			real_vector3d planar = velocity;
			real slip = 0.0f;

			h2vp_add_scaled(&planar, &contact.plane.n, -h2vp_dot(&velocity, &contact.plane.n));
			slip = (real)sqrt(MAX(h2vp_dot(&planar, &planar) - h2vp_dot(&planar, &roll) * h2vp_dot(&planar, &roll), 0.0f));
			h3_sound1_vehicle_contact(vehicle_index, &contact.point, contact.object_index, contact.material_index,
				NONE, h2vp_length(&planar), MAX(slip - f->moving_velocity_difference, 0.0f), TRUE);
		}
		h2vp_apply(step, &radius, &force);
		if (!touching || sliding)
			s->contact_flags |= 1UL << i;
		if (sliding)
			step->sliding++;
	}
	return d->friction_count && step->gripping > (processed >> 1) && step->up.k > d->slope[1];
}

/* the Ghost's controller: its forces and torques */
static void h2vp_scout(struct h2vp_vehicle *s, struct vehicle_datum const *vehicle, struct h2vp_step *step, long vehicle_index,
	real steering, boolean braking, real power)
{
	struct h2vp_definition const *d = s->definition;
	real boost = h2_vehicle_boost_scale(vehicle_index);
	real_vector3d force, alpha;

	set_real_vector3d(&force, 0.0f, 0.0f, 0.0f);
	set_real_vector3d(&alpha, 0.0f, 0.0f, 0.0f);
	if (step->up.k > -0.2f)
	{
		real forward_speed = h2vp_dot(&step->forward, &step->velocity);
		real left_speed = h2vp_dot(&step->left, &step->velocity);
		real facing_x = vehicle->unit.desired_facing_vector.i, facing_y = vehicle->unit.desired_facing_vector.j;
		real forward_x = step->forward.i, forward_y = step->forward.j;
		real cosine, sine, input_x, input_y;

		h2vp_normalize2d(&facing_x, &facing_y);
		h2vp_normalize2d(&forward_x, &forward_y);
		cosine = forward_x * facing_x + forward_y * facing_y;
		sine = facing_y * forward_x - forward_y * facing_x;
		input_y = cosine * vehicle->unit.throttle.j + sine * vehicle->unit.throttle.i;
		input_x = cosine * vehicle->unit.throttle.i - sine * vehicle->unit.throttle.j;
		if (s->ground > 0.0f)
		{
			real angle = (real)atan2(input_y, input_x);
			real forward_fraction = (1.5707964f - (real)fabs(angle)) * 0.63661975f;
			real forward_weight = (real)fabs(forward_fraction);
			real side_weight = (real)fabs((1.0f - forward_weight) * (angle > 0.0f ? 1.0f : -1.0f));
			boolean forwards = forward_fraction > 0.0f, leftwards = angle > 0.0f && forward_weight < 1.0f;
			real forward_maximum = forwards ? d->speed[0] : d->speed[1];
			real side_maximum = leftwards ? d->slide[0] : d->slide[1];
			real target, target_forward, target_left, heading, heading_forward, heading_side, maximum_acceleration;
			real_vector3d acceleration;
			boolean driven;

			/* (a Ghost's slopes slow it, up to a third) */
			if (d->specific_type == 1)
			{
				real pitch = (real)atan2(step->forward.k, sqrt(step->forward.i * step->forward.i + step->forward.j * step->forward.j));
				real roll = (real)atan2(step->left.k, sqrt(step->left.i * step->left.i + step->left.j * step->left.j));
				real pitch_slope = MIN(pitch * 2.3149807f * (pitch * 2.3149807f), 1.0f);
				real roll_slope = MIN(roll * 2.3149807f * (roll * 2.3149807f), 1.0f);

				forward_maximum -= (forwards == (pitch > 0.0f) ? 1.0f : -1.0f) * (real)fabs(pitch_slope) * forward_maximum * 0.33f;
				side_maximum -= (leftwards == (roll > 0.0f) ? 1.0f : -1.0f) * (real)fabs(roll_slope) * side_maximum * 0.33f;
			}
			target = side_maximum * side_weight + forward_maximum * forward_weight;
			if (braking)
				target *= 0.8f;
			target *= boost;
			target_forward = target * input_x;
			target_left = target * input_y;
			acceleration.i = (target_forward - forward_speed) / H2VP_DT;
			acceleration.j = (target_left - left_speed) / H2VP_DT;
			acceleration.k = 0.0f;
			driven = vehicle->unit.throttle.i != 0.0f || vehicle->unit.throttle.j != 0.0f;
			heading = driven ? (real)atan2(target_left, target_forward) : (real)atan2(-acceleration.j, -acceleration.i);
			heading_forward = (real)fabs((1.5707964f - (real)fabs(heading)) * 0.63661975f);
			heading_side = (real)fabs((1.0f - heading_forward) * (heading > 0.0f ? 1.0f : -1.0f));
			maximum_acceleration = driven ? d->slide[2] * heading_side + d->speed[2] * heading_forward :
				d->slide[3] * heading_side + d->speed[3] * heading_forward;
			/* (touching something and steering hard: less push) */
			if (s->contact_ticks > 0 && fabs(steering) > 0.78539819f)
				maximum_acceleration *= 1.0f - MIN(s->contact_ticks * 0.05f, 0.98f);
			h2vp_limit(&acceleration, maximum_acceleration * boost);
			h2vp_add_scaled(&force, &step->forward, acceleration.i * s->ground);
			h2vp_add_scaled(&force, &step->left, acceleration.j * s->ground);
		}
		if (s->ground > 0.0f)
		{
			real current, maximum, target, yaw;

			if (d->specific_type != 1 && d->specific_type != 2 && d->specific_type != 3)
			{
				current = h2vp_dot(&step->angular_velocity, &step->up);
				maximum = H2VP_PI;
			}
			else
			{
				/* (countersteering: harder) */
				current = (h2vp_dot(&step->angular_velocity, &step->up) + step->angular_velocity.k) * 0.5f;
				maximum = 4.712389f;
				if ((steering > 0.0f) != (current > 0.0f))
					maximum += (PIN((real)fabs(current), 0.78539819f, H2VP_PI) - 0.78539819f) * 14.0f;
			}
			target = (real)sqrt(fabs(steering) * maximum * 2.0f) * h2vp_sign(steering);
			if (h2vp_sign(steering) == h2vp_sign(target) && fabs(target) * H2VP_DT * 2.0f > fabs(steering))
				target = steering / H2VP_DT * 0.5f;
			yaw = PIN((target - current) / H2VP_DT, -maximum, maximum) * s->ground;
			h2vp_add_scaled(&alpha, &step->up, yaw);
		}
		if (s->ground < 1.0f)
		{
			/* (off the ground: levelling, leaning with the stick up to 80
			degrees) */
			real forward2d_x = step->forward.i, forward2d_y = step->forward.j;
			real left2d_x = step->left.i, left2d_y = step->left.j;
			real pitch_target, roll_target, airborne = 1.0f - s->ground;

			h2vp_normalize2d(&forward2d_x, &forward2d_y);
			h2vp_normalize2d(&left2d_x, &left2d_y);
			if (step->up.k > 0.0f)
			{
				real error_x = -(step->up.i * forward2d_x + step->up.j * forward2d_y) -
					(step->angular_velocity.i * left2d_x + step->angular_velocity.j * left2d_y) * 0.5f;
				real error_y = -(step->up.i * left2d_x + step->up.j * left2d_y) +
					(step->angular_velocity.i * forward2d_x + step->angular_velocity.j * forward2d_y) * 0.5f;
				real pitch_error = (real)fabs(error_x) * h2vp_sign(error_x * input_x);
				real roll_error = (real)fabs(error_y) * h2vp_sign(error_y * input_y);
				real damping = (1.0f - step->up.k) * 3.4906585f;

				pitch_target = PIN(pitch_error + 1.0f, 0.3f, 2.5f) * input_x * 1.3962634f + error_x * damping;
				roll_target = PIN(roll_error + 1.0f, 0.3f, 2.5f) * input_y * 1.3962634f + error_y * damping;
			}
			else
			{
				pitch_target = input_x * 1.3962634f;
				roll_target = input_y * 1.3962634f;
			}
			h2vp_add_scaled(&alpha, &step->left, pitch_target * airborne);
			h2vp_add_scaled(&alpha, &step->forward, -roll_target * airborne);
		}
		if (braking)
		{
			/* (the brake held: its nose up and a little lift with speed;
			just off the ground, a push on) */
			real speed = PIN(h2vp_dot(&step->forward, &step->velocity) / d->speed[0], 0.0f, 1.0f);
			real_vector3d up = { 0.0f, 0.0f, 1.0f };

			if (speed > 0.0f)
			{
				h2vp_add_scaled(&alpha, &step->left, speed * s->ground * -5.2359877f);
				h2vp_add_scaled(&force, &up, speed * s->ground * 3.6000001f);
			}
			if (s->airborne_ticks > 0)
			{
				real_vector3d direction;

				h2vp_cross(&step->left, &up, &direction);
				if (h2vp_normalize(&direction) > 0.0f)
				{
					real fade = PIN(1.0f - s->airborne_ticks * H2VP_DT, 0.0f, 1.0f);
					real push = (1.0f - s->ground) * fade;

					h2vp_add_scaled(&force, &direction, push * 1.8000001f);
					h2vp_add_scaled(&force, &up, push * 0.90000004f);
				}
			}
		}
		force.i *= power;
		force.j *= power;
		force.k *= power;
		alpha.i *= power;
		alpha.j *= power;
		alpha.k *= power;
	}
	step->force.i += force.i;
	step->force.j += force.j;
	step->force.k += force.k;
	step->angular_acceleration.i += alpha.i;
	step->angular_acceleration.j += alpha.j;
	step->angular_acceleration.k += alpha.k;
}

/* a tank's control: the stick a direction in the world (turned by
the driver's facing, the camera's), the vehicle turning toward it - its
turn the angle to it x the turn scale, at most 45 degrees, x the maximum
turn (0x22C), slewed at its rates - and driving forward, or backward when
it lies more than 110 degrees behind an axis between the hull's forward and
the facing (forward x (1 - forward . facing) + facing: with the camera
turned 130 degrees from the hull the axis lies 37 degrees toward it, so
the stick pushed that way still drives forward, turning; backward only
from about 142 degrees), the gear the control's own, 1 forward or 0
reverse, while the stick is pushed (the gear chooser shifts a wheeled
vehicle's gears, "type 1", never a tank's); the stick's push its
throttle, signed by the gear */
static real h2vp_tank_controls(struct h2vp_vehicle *s, struct vehicle_datum const *vehicle, struct h2vp_step const *step)
{
	struct h2vp_definition const *d = s->definition;
	real facing_x = vehicle->unit.desired_facing_vector.i, facing_y = vehicle->unit.desired_facing_vector.j;
	real forward_x = step->forward.i, forward_y = step->forward.j;
	real stick_x = vehicle->unit.throttle.i, stick_y = vehicle->unit.throttle.j;
	real input_x, input_y, angle, magnitude = (real)sqrt(stick_x * stick_x + stick_y * stick_y), steer, bound;
	real blend_x, blend_y, k;
	boolean reversing;

	h2vp_normalize2d(&facing_x, &facing_y);
	h2vp_normalize2d(&forward_x, &forward_y);
	/* (the stick in the world: forward along the facing, left to its left) */
	input_x = facing_x * stick_x - facing_y * stick_y;
	input_y = facing_y * stick_x + facing_x * stick_y;
	/* (the reversing axis: the forward leaned toward the facing) */
	k = 1.0f - (facing_x * forward_x + facing_y * forward_y);
	blend_x = forward_x * k + facing_x;
	blend_y = forward_y * k + facing_y;
	if (h2vp_normalize2d(&blend_x, &blend_y) == 0.0f)
	{
		blend_x = forward_x;
		blend_y = forward_y;
	}
	reversing = !((real)fabs(atan2(input_y * blend_x - blend_y * input_x, blend_x * input_x + blend_y * input_y)) < 1.9198622f);
	angle = (real)atan2(input_y * forward_x - forward_y * input_x, forward_x * input_x + forward_y * input_y);
	if (reversing)
		angle += angle > 0.0f ? -H2VP_PI : H2VP_PI;
	if (magnitude > 0.0f)
		s->gear = reversing ? 0 : 1;
	steer = PIN(d->turn_scale * angle, -0.78539819f, 0.78539819f) * 1.2732395f;
	bound = (steer < 0.0f ? d->slide[1] : d->slide[0]) * steer;
	h2vp_approach(&s->turn, d->slide, bound);
	return MIN(magnitude, 1.0f) * (s->gear == 0 ? -1.0f : 1.0f);
}

/* the acceleration taking velocity to target in a tick, at most
limit, or aligned_limit for the part along target */
static void h2vp_seek(real_vector3d *acceleration, real_vector3d const *target, real_vector3d const *velocity, real aligned_limit, real limit)
{
	real dot, maximum, length_squared;

	acceleration->i = (target->i - velocity->i) / H2VP_DT;
	acceleration->j = (target->j - velocity->j) / H2VP_DT;
	acceleration->k = (target->k - velocity->k) / H2VP_DT;
	dot = h2vp_dot(target, acceleration);
	length_squared = h2vp_dot(acceleration, acceleration);
	if (dot > 0.0001f && length_squared > 0.0f && h2vp_dot(target, target) > 0.0f)
		maximum = dot * dot / length_squared / h2vp_dot(target, target) * (aligned_limit - limit) + limit;
	else
		maximum = limit;
	if (length_squared > maximum * maximum)
		h2vp_scale(acceleration, length_squared > 0.0f ? maximum / (real)sqrt(length_squared) : 0.0f);
}

/* how far through its trick the fighter is: eased out for a roll,
in for a loop; 0 none */
static real h2vp_trick_fraction(struct h2vp_vehicle const *s)
{
	real duration = s->trick == H2VP_TRICK_LOOP ? H2VP_TRICK_LOOP_SECONDS : s->trick ? H2VP_TRICK_ROLL_SECONDS : 0.0f;

	if (h2vp_h3_fighter() && s->trick)
		duration = H2VP_H3_TRICK_SECONDS;
	real elapsed = s->trick_ticks * H2VP_DT, fraction;

	if (!s->trick || elapsed >= duration)
		return 0.0f;
	fraction = elapsed / duration;
	if (s->trick != H2VP_TRICK_LOOP)
		return 1.0f - (1.0f - fraction) * (1.0f - fraction);
	return fraction * fraction;
}

/* a trick running: begun and not yet as long as its length (vehicle_is_performing_trick, vehicles.cpp: true
from its first tick, where the fraction is still 0) */
static boolean h2vp_trick_running(struct h2vp_vehicle const *s)
{
	real duration = s->trick == H2VP_TRICK_LOOP ? H2VP_TRICK_LOOP_SECONDS : s->trick ? H2VP_TRICK_ROLL_SECONDS : 0.0f;

	if (h2vp_h3_fighter() && s->trick)
		duration = H2VP_H3_TRICK_SECONDS;
	return s->trick != H2VP_TRICK_NONE && s->trick_ticks * H2VP_DT < duration;
}

/* the trick the fighter's controls ask for: the brake (the jump button) held, the boost not, and the
stick pushed far - back (144..216 degrees) a loop, else a roll to that side, none within 5 degrees of
straight ahead. Halo 2's vehicle_get_requested_trick (Kirk's halo2-decompiled, vehicles.cpp, retail
0xf4360): driving flag 3 (the brake, from the jump bit) and not control bit 11 (the boost, this port's
crouch bit on the vehicle, as h2_vehicle_boost.c reads it). It is no double tap: the button is read
held, each tick, once the last trick's wait is over */
static unsigned char h2vp_trick_asked(struct vehicle_datum const *vehicle, boolean brake_control)
{
	real throttle = vehicle->unit.throttle.i, steering = vehicle->unit.throttle.j, direction;

	if (!brake_control || TEST_FLAG(vehicle->unit.control_flags, _unit_control_crouch_modifier_bit) ||
		(fabs(throttle) <= 0.75f && fabs(steering) <= 0.7f))
		return H2VP_TRICK_NONE;
	direction = (real)fmod(atan2(steering, throttle) + 4.0 * H2VP_PI, 2.0 * H2VP_PI);
	if (direction >= 2.5132742f && direction <= 3.7699113f)
		return H2VP_TRICK_LOOP;
	if (direction < 0.08726646f || direction > 6.195919f)
		return H2VP_TRICK_NONE;
	return direction <= 2.5132742f ? H2VP_TRICK_LEFT : H2VP_TRICK_RIGHT;
}

/* a frame's (forward, left, up) turned about an axis by an angle (Rodrigues) */
static void h2vp_rotate(real_vector3d *v, real_vector3d const *axis, real angle)
{
	real c = (real)cos(angle), sn = (real)sin(angle), d = h2vp_dot(axis, v);
	real_vector3d cross, out;

	h2vp_cross(axis, v, &cross);
	out.i = v->i * c + cross.i * sn + axis->i * d * (1.0f - c);
	out.j = v->j * c + cross.j * sn + axis->j * d * (1.0f - c);
	out.k = v->k * c + cross.k * sn + axis->k * d * (1.0f - c);
	*v = out;
}

/* the fighter - the Banshee: a trick the controls start, a push
toward its speed along its facing (faster diving, with its boost), its
strafe, lift against its gravity with speed, and a turn toward its aim,
level, banked into its turns and strafe, its trick's roll or loop */
static void h2vp_fighter(struct h2vp_vehicle *s, struct vehicle_datum const *vehicle, struct h2vp_step *step, long vehicle_index,
	boolean brake_control, real power, real body_gravity_scale)
{
	struct h2vp_definition const *d = s->definition;
	real gravity = global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND;
	real boost_power = h2_vehicle_boost_scale(vehicle_index);
	boolean boosting = boost_power > 1.0f, flipping;
	real_vector3d aim, facing_forward, facing_up, facing_left, desired_forward, desired_up, desired_left;
	real_vector3d velocity = step->velocity, target, acceleration, alpha;
	real pitch, climb, maximum_speed, speed, throttle, fraction, lift, fastest, horizontal;
	unsigned char asked;

	/* (a trick, the last one's wait over) */
	if (s->trick_ticks > (unsigned char)((h2vp_h3_fighter() ? H2VP_H3_TRICK_WAIT : H2VP_TRICK_WAIT) * TICKS_PER_SECOND + 0.5f) && power > 0.0f &&
		(asked = h2vp_trick_asked(vehicle, brake_control)) != H2VP_TRICK_NONE)
	{
		s->trick = asked;
		s->trick_ticks = 0;
		if (getenv("HALO_H2_VEHICLE_LOG"))
			platform_log("h2 vehicle %lx trick %d", (unsigned long)vehicle_index, (int)asked);
	}
	fraction = h2vp_trick_fraction(s);
	flipping = fraction > 0.0f;
	if (s->trick_ticks < 0xFE)
		s->trick_ticks++;

	/* (its facing - its aim, held level) */
	aim = vehicle->unit.desired_aiming_vector;
	if (h2vp_normalize(&aim) <= 0.0f)
		aim = step->forward;
	if (getenv("HALO_H2_VEHICLE_LOG") && (game_time_get() % 15) == 0)
		platform_log("h2 fighter %lx aim %.2f %.2f %.2f facing %.2f %.2f %.2f speed %.2f turn %.2f trick %d/%d power %.2f", (unsigned long)vehicle_index,
			aim.i, aim.j, aim.k, vehicle->unit.desired_facing_vector.i, vehicle->unit.desired_facing_vector.j, vehicle->unit.desired_facing_vector.k,
			s->speed, s->turn, (int)s->trick, (int)s->trick_ticks, power);
	facing_forward = aim;
	set_real_vector3d(&facing_up, 0.0f, 0.0f, 1.0f);
	h2vp_add_scaled(&facing_up, &facing_forward, -facing_forward.k);
	if (h2vp_normalize(&facing_up) <= 0.0f)
		set_real_vector3d(&facing_up, 1.0f, 0.0f, 0.0f);
	h2vp_cross(&facing_up, &facing_forward, &facing_left);

	/* (the push along its forward: its speed, its boost, faster diving) */
	pitch = (real)atan2(step->forward.k, sqrt(step->forward.i * step->forward.i + step->forward.j * step->forward.j));
	climb = PIN((real)fabs(pitch), 0.0f, 0.58904862f) * (pitch < 0.0f ? 1.0f : -1.0f) * (h2vp_h3_fighter() ? H2VP_H3_DIVE_CLIMB : H2VP_DIVE_CLIMB) * 1.6976527f + 1.0f;
	maximum_speed = d->speed[0] * boost_power * climb;
	speed = s->speed * boost_power * climb;
	target = step->forward;
	h2vp_scale(&target, speed);
	if (boosting && !flipping && !brake_control)
		throttle = 1.0f;
	else if (s->speed > 0.0f)
		throttle = fabs(maximum_speed) < 0.001f ? 0.0f : s->speed / maximum_speed;
	else
		throttle = fabs(d->speed[1]) < 0.001f ? 0.0f : -s->speed / d->speed[1];
	h2vp_seek(&acceleration, &target, &velocity, d->speed[2] * throttle, d->speed[3] * throttle);
	if (s->speed == 0.0f)
	{
		/* (no throttle: its drift, less its sideways part, braked a little) */
		real_vector3d drift = velocity;

		h2vp_add_scaled(&drift, &facing_left, -h2vp_dot(&facing_left, &velocity));
		drift.k = 0.0f;
		h2vp_add_scaled(&acceleration, &drift, -(real)fabs(d->speed[3]) * H2VP_DRIFT_BRAKE);
	}
	if (!(s->speed > 0.0f))
	{
		/* (none past stopping; none up or down) */
		real *a = &acceleration.i, *v = &velocity.i;
		int c;

		for (c = 0; c < 3; c++)
		{
			if ((a[c] + v[c] >= 0.0f) != (a[c] <= 0.0f))
				a[c] = -v[c];
		}
		acceleration.k = 0.0f;
	}
	/* (its strafe: a roll's at its trick's speed) */
	{
		boolean rolling = flipping && s->trick != H2VP_TRICK_LOOP;

		if (!boosting || rolling)
		{
			real flip_scale = rolling ? (1.0f - fraction) * H2VP_TRICK_STRAFE * boost_power : 1.0f;
			real strafe_maximum = d->speed[0] * flip_scale;
			real strafe = s->turn * flip_scale;
			real strafe_fraction = fabs(strafe_maximum) < 0.001f ? 0.0f : (real)fabs(strafe) / strafe_maximum;
			real side_speed = h2vp_dot(&facing_left, &velocity), along;
			real_vector3d strafe_target = facing_left, strafe_velocity = facing_left, strafe_acceleration;

			if (rolling)
				strafe = (s->trick == H2VP_TRICK_LEFT ? 1.0f : -1.0f) * (real)fabs(d->slide[0]) * flip_scale;
			h2vp_scale(&strafe_target, strafe);
			h2vp_scale(&strafe_velocity, side_speed);
			h2vp_seek(&strafe_acceleration, &strafe_target, &strafe_velocity, d->slide[2] * strafe_fraction,
				strafe_fraction * flip_scale * d->slide[3]);
			along = h2vp_dot(&acceleration, &facing_left) * strafe_fraction;
			h2vp_add_scaled(&acceleration, &facing_left, -along);
			acceleration.i += strafe_acceleration.i;
			acceleration.j += strafe_acceleration.j;
			acceleration.k += strafe_acceleration.k;
			if (s->turn == 0.0f && !rolling)
			{
				real limit = H2VP_DRIFT_BRAKE * d->slide[3], brake = MIN((real)fabs(side_speed), limit);

				h2vp_add_scaled(&acceleration, &facing_left, side_speed < 0.0f ? brake : -brake);
			}
		}
	}
	/* (lift against its gravity, with speed: none below 0.5 wu/s, all of
	it from 1.5) */
	horizontal = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j);
	fastest = MAX((real)fabs(s->speed), MAX((real)fabs(s->turn), horizontal));
	lift = PIN(PIN(fastest - H2VP_LIFT_SPEED_NONE, 0.0f, H2VP_LIFT_SPEED_FULL) / (H2VP_LIFT_SPEED_FULL - H2VP_LIFT_SPEED_NONE), 0.0f, 1.0f);
	if (s->speed == 0.0f && !flipping)
		lift *= 1.0f - PIN(velocity.k, 0.0f, 1.0f) * 0.2f;
	lift = PIN(lift, 0.0f, 1.0f);
	acceleration.k += d->gravity_scale * lift * gravity;
	h2vp_scale(&acceleration, power);
	/* (its body falls by its own gravity scale - Halo 2's body's, the
	vehicle's 0x2E0 -, not the stand-in's) */
	if (d->gravity_scale > 0.0f)
		acceleration.k += (body_gravity_scale - d->gravity_scale) * gravity;
	step->force.i += acceleration.i;
	step->force.j += acceleration.j;
	step->force.k += acceleration.k;

	/* (the turn: toward its aim, level, banked; through its trick) */
	if (flipping)
	{
		real_vector3d axis;

		desired_forward = facing_forward;
		desired_up = facing_up;
		if (s->trick == H2VP_TRICK_LOOP)
		{
			/* (end over end about its left) */
			axis = facing_left;
			h2vp_rotate(&desired_forward, &axis, -fraction * 2.0f * H2VP_PI);
			h2vp_rotate(&desired_up, &axis, -fraction * 2.0f * H2VP_PI);
		}
		else
		{
			/* (a roll about its forward) */
			real angle = s->trick == H2VP_TRICK_LEFT ? 0.19634955f - fraction * 6.0868359f : fraction * 6.0868359f - 0.19634955f;

			axis = facing_forward;
			h2vp_rotate(&desired_up, &axis, angle);
		}
	}
	else
	{
		desired_forward = aim;
		desired_up = facing_up;
	}
	if (!flipping || s->trick != H2VP_TRICK_LOOP)
	{
		real maximum_steering = DEGREES_TO_RADIANS(d->turn_angles[0]);
		real speed_fraction = d->speed[0] < 0.001f ? 0.0f : (real)fabs(s->speed) / d->speed[0];
		real steering_fraction = (real)fabs(maximum_steering < 0.001f ? 0.0f : s->steering_angle / maximum_steering);
		real turn_fraction = d->slide[0] < 0.001f ? 0.0f : s->turn / d->slide[0];
		real steering_bias = (real)fabs(steering_fraction) * 2.0f;
		real slip = velocity.j * desired_forward.i - desired_forward.j * velocity.i;
		real slip_bank = 0.0f, turn_bank, strafe_bank, bank;

		if (fabs(slip) >= 0.001f)
		{
			if (slip < 0.0f)
				slip_bank = MIN(slip + steering_bias, 0.0f) - steering_bias;
			else
				slip_bank = MAX(slip - steering_bias, 0.0f) + steering_bias;
		}
		turn_bank = maximum_speed > 0.001f ? MAX(speed_fraction, steering_fraction) / maximum_speed * slip_bank * maximum_steering : 0.0f;
		strafe_bank = turn_fraction * maximum_steering * -0.7f;
		if (strafe_bank < 0.0f)
			bank = turn_bank < 0.0f ? MIN(turn_bank, strafe_bank) : strafe_bank + turn_bank;
		else
			bank = turn_bank < 0.0f ? strafe_bank + turn_bank : MAX(turn_bank, strafe_bank);
		{
			real_vector3d axis;

			h2vp_cross(&desired_forward, &desired_up, &axis);
			{
				real_vector3d up = desired_up;

				desired_up.i = axis.i * (real)sin(bank) + up.i * (real)cos(bank);
				desired_up.j = axis.j * (real)sin(bank) + up.j * (real)cos(bank);
				desired_up.k = axis.k * (real)sin(bank) + up.k * (real)cos(bank);
			}
		}
	}
	h2vp_cross(&desired_up, &desired_forward, &desired_left);
	{
		/* (the turn from its frame to the desired one: its axis and angle;
		a turn rate toward it of angle x the maximum turn rate / pi, reached
		in a tick, by its inertia x the flying torque scale) */
		real_vector3d error, torque_axis, want;
		real cosine, angle, rate, scale;

		h2vp_cross(&step->forward, &desired_forward, &error);
		{
			real_vector3d e;

			h2vp_cross(&step->left, &desired_left, &e);
			add_vectors3d(&error, &e, &error);
			h2vp_cross(&step->up, &desired_up, &e);
			add_vectors3d(&error, &e, &error);
		}
		cosine = PIN((h2vp_dot(&step->forward, &desired_forward) + h2vp_dot(&step->left, &desired_left) +
			h2vp_dot(&step->up, &desired_up) - 1.0f) * 0.5f, -1.0f, 1.0f);
		angle = (real)acos(cosine);
		torque_axis = error;
		if (h2vp_normalize(&torque_axis) <= 0.0f)
			angle = 0.0f;
		rate = angle * DEGREES_TO_RADIANS(d->turn_rate) * 0.31830987f;
		want = torque_axis;
		h2vp_scale(&want, rate);
		alpha.i = (want.i - step->angular_velocity.i) / H2VP_DT;
		alpha.j = (want.j - step->angular_velocity.j) / H2VP_DT;
		alpha.k = (want.k - step->angular_velocity.k) / H2VP_DT;
		/* (the tag's 0: its tags' flying torque scale is 0 - Havok's - , 1
		here) */
		scale = (d->flying_torque_scale > 0.0f ? d->flying_torque_scale : 1.0f) * power;
		h2vp_scale(&alpha, scale);
		step->angular_acceleration.i += alpha.i;
		step->angular_acceleration.j += alpha.j;
		step->angular_acceleration.k += alpha.k;
	}
}

/* ---------- Halo 3's fighter (the Banshee)

Ported from Aaron Summers' (summers-aaron) Halo 3 decomp, commit f0728e3:
objectslibxbox/vehicle_type_alien_fighter.cpp (update_control, update_physics,
compute_new_trick_type, compute_trick_t, compute_reference_and_trick_rotation),
objectslibxbox/vehicle_utilities.cpp (vehicle_update_boost,
vehicle_update_control_classic, vehicle_compute_acceleration),
objectslibxbox/units.cpp (the boost's timer, unit_compute_boost_fraction),
objectslibxbox/vehicle_type_component.cpp (adjust_gravity) and
blamlibxbox/physics_variables.cpp (the speed and position seeks). The values
are the vehicle's own alien fighter block (h3_vehicles.c). What the game
hands to Havok - a force and a torque, the body's velocity and spin set from
them, its gravity scaled - goes on this engine's body as the force model's
other vehicles do (h2_vehicle_physics_update's step). On a Halo 3 level, in
place of the engine's own fighter and the measured speed governor
(h3_spec_vehicles.c, which leaves it alone); HALO_H3_FIGHTER=0: those, as
before. HALO_H3_FIGHTER_LOG=1: a line every third update. */

enum
{
	H3VP_CUSP = 0, H3VP_EXPONENT, H3VP_TURN_UPPER, H3VP_TURN_LOWER, H3VP_TURN_RATE,
	H3VP_FORWARD, /* 5..8: positive limit, negative limit, away rate, toward rate */
	H3VP_STRAFE = 9, /* 9..12 */
	H3VP_TORQUE_SCALE = 13, H3VP_GUN_YAW, H3VP_GUN_PITCH, H3VP_TRICK_FREQUENCY, H3VP_LOOP_DURATION, H3VP_ROLL_DURATION,
	H3VP_ZERO_GRAVITY_SPEED, H3VP_FULL_GRAVITY_SPEED, H3VP_STRAFE_BOOST_SCALE, H3VP_OFF_STICK_DECEL, H3VP_CRUISING_THROTTLE,
	H3VP_DIVE_SPEED_SCALE,
};

static boolean h3vp_fighter_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		on = !(getenv("HALO_H3_FIGHTER") && !atoi(getenv("HALO_H3_FIGHTER")));
		platform_log("h3 fighter: Halo 3's own fighter %s", on ? "ON" : "OFF (HALO_H3_FIGHTER=0: the engine's, governed)");
	}
	return on;
}

/* (h2_vehicle_physics_update) a Halo 3 level's vehicle with its own alien fighter block, the switch on */
static boolean h3vp_fighter_definition(struct h2vp_definition const *d)
{
	return d && h2vp.halo3 && d->type == H2VP_VEHICLE_TYPE_FIGHTER && d->has_h3_fighter && h3vp_fighter_on();
}

/* (h2_vehicle_boost.c) a Halo 2 level's fighter running a trick: Halo 2's unit_update_control_input (Kirk's
halo2-decompiled, unit_object_type.cpp) holds the boost through it, as the boost button does */
boolean h2_vehicle_physics_trick_running(long vehicle_index)
{
	long i;

	if (!h2vp.halo2 || vehicle_index == NONE)
		return FALSE;
	for (i = 0; i < H2VP_MAXIMUM_VEHICLES; i++)
	{
		struct h2vp_vehicle const *s = &h2vp.vehicles[i];

		if (s->vehicle == vehicle_index && s->definition && s->definition->type == H2VP_VEHICLE_TYPE_FIGHTER)
			return h2vp_trick_running(s);
	}
	return FALSE;
}

/* (h3_spec_vehicles.c, h2_vehicle_boost.c) whether the vehicle flew by Halo 3's fighter this tick or the last
(the governor leaves it alone then); its boost's fraction while it boosts, 0 not */
boolean h3vp_fighter_flying(long vehicle_index, real *boost)
{
	long i, now = (long)game_time_get();

	if (boost)
		*boost = 0.0f;
	if (!h2vp.halo3 || vehicle_index == NONE)
		return FALSE;
	for (i = 0; i < H2VP_MAXIMUM_VEHICLES; i++)
	{
		struct h2vp_vehicle const *s = &h2vp.vehicles[i];

		if (s->vehicle == vehicle_index && s->h3_tick != NONE && s->h3_tick <= now && now - s->h3_tick <= 1)
		{
			if (boost)
				*boost = s->h3_boost;
			return TRUE;
		}
	}
	return FALSE;
}

/* physics_variable_speed_update / _update_seek (physics_variables.cpp): limits, then away and toward rates; the
negative limit as the tag has it (the Banshee's forward -3.5: a pull back seeks +3.5, it never backs up) */
static void h3vp_speed_update(real *value, float const *speed, real input)
{
	real magnitude = (real)fabs(input), away = speed[2] * magnitude * H2VP_DT, toward = speed[3] * magnitude * H2VP_DT;

	if (input > 0.0f)
	{
		if (*value <= -toward)
			*value += toward;
		else if (*value >= 0.0f)
			*value += away;
		else
			*value = (*value / toward + 1.0f) * away;
		*value = *value > speed[0] ? speed[0] : *value;
	}
	else
	{
		if (*value >= toward)
			*value -= toward;
		else if (*value <= 0.0f)
			*value -= away;
		else
			*value = (*value / toward - 1.0f) * away;
		*value = *value > -speed[1] ? *value : -speed[1];
	}
}

static void h3vp_speed_seek(real *value, float const *speed, real target)
{
	if (*value > target)
	{
		h3vp_speed_update(value, speed, -1.0f);
		if (*value <= target)
			*value = target;
	}
	else if (*value < target)
	{
		h3vp_speed_update(value, speed, 1.0f);
		if (*value >= target)
			*value = target;
	}
}

/* physics_variable_position_update_seek: toward the target at the rate, inside the bounds */
static void h3vp_position_seek(real *value, real upper, real lower, real target, real rate)
{
	real delta = target - *value, direction;

	if (delta == 0.0f)
		return;
	direction = delta > 0.0f ? 1.0f : -1.0f;
	*value += direction * rate * H2VP_DT;
	if (*value < lower)
		*value = lower;
	else if (*value > upper)
		*value = upper;
	if (direction != h2vp_sign(target - *value))
		*value = target;
}

/* vehicle_compute_acceleration: toward the desired velocity in a tick, at most between the two rates by how
square the change is to the desired velocity (the away rate along it) */
static void h3vp_compute_acceleration(real_vector3d const *current, real_vector3d const *desired, real maximum, real minimum,
	real_vector3d *result)
{
	real dot, length_squared, desired_squared;

	result->i = (desired->i - current->i) / H2VP_DT;
	result->j = (desired->j - current->j) / H2VP_DT;
	result->k = (desired->k - current->k) / H2VP_DT;
	dot = h2vp_dot(result, desired);
	length_squared = h2vp_dot(result, result);
	desired_squared = h2vp_dot(desired, desired);
	if (dot > 0.0001f && length_squared > 0.0f && desired_squared > 0.0f)
		maximum = minimum + dot * dot / length_squared / desired_squared * (maximum - minimum);
	else
		maximum = minimum;
	h2vp_limit(result, maximum);
}

/* a trick's length (trick_duration) */
static real h3vp_trick_duration(struct h2vp_definition const *d, unsigned char trick)
{
	if (trick == H2VP_TRICK_LEFT || trick == H2VP_TRICK_RIGHT)
		return d->h3_fighter[H3VP_ROLL_DURATION];
	return trick == H2VP_TRICK_LOOP ? d->h3_fighter[H3VP_LOOP_DURATION] : 0.0f;
}

/* (is_running_trick) */
static boolean h3vp_trick_running(struct h2vp_vehicle const *s)
{
	return s->trick != H2VP_TRICK_NONE && (real)s->trick_ticks * H2VP_DT < h3vp_trick_duration(s->definition, s->trick);
}

/* (compute_trick_t) how far through: a roll eased out, a loop in; 0 none */
static real h3vp_trick_t(struct h2vp_vehicle const *s)
{
	real elapsed = (real)s->trick_ticks * H2VP_DT, duration = h3vp_trick_duration(s->definition, s->trick), t;

	if (!(elapsed < duration))
		return 0.0f;
	if (s->trick == H2VP_TRICK_LEFT || s->trick == H2VP_TRICK_RIGHT)
	{
		t = 1.0f - elapsed / duration;
		return 1.0f - t * t;
	}
	t = elapsed / duration;
	return t * t;
}

/* (compute_new_trick_type) the brake held, not boosting, the stick pushed far: back (144..216 degrees) a loop, else
a roll to that side */
static unsigned char h3vp_trick_asked(struct vehicle_datum const *vehicle, boolean brake_flag, boolean boost_held)
{
	real throttle = vehicle->unit.throttle.i, steering = vehicle->unit.throttle.j, angle;

	if (!brake_flag || boost_held || !(fabs(throttle) > 0.75f || fabs(steering) > 0.7f))
		return H2VP_TRICK_NONE;
	angle = (real)fmod((double)((real)atan2(steering, throttle) + 12.566371f), (double)6.2831855f);
	if (angle >= 2.5132742f && angle <= 3.7699113f)
		return H2VP_TRICK_LOOP;
	if (angle >= 0.08726646f && angle <= 6.195919f)
		return angle <= 2.5132742f ? H2VP_TRICK_LEFT : H2VP_TRICK_RIGHT;
	return H2VP_TRICK_NONE;
}

/* v turned toward a perpendicular (rotate_vector: v cos + p sin) */
static void h3vp_turn_toward(real_vector3d *v, real_vector3d const *perpendicular, real sine, real cosine)
{
	v->i = v->i * cosine + perpendicular->i * sine;
	v->j = v->j * cosine + perpendicular->j * sine;
	v->k = v->k * cosine + perpendicular->k * sine;
}

/* (yaw_vectors) v turned about an axis square to it: v cos + (axis x v) sin */
static void h3vp_yaw(real_vector3d *v, real_vector3d const *axis, real sine, real cosine)
{
	real_vector3d perpendicular;

	h2vp_cross(axis, v, &perpendicular);
	h3vp_turn_toward(v, &perpendicular, sine, cosine);
}

/* (pitch_vectors) forward turned toward up, up toward -forward */
static void h3vp_pitch(real_vector3d *forward, real_vector3d *up, real sine, real cosine)
{
	real_vector3d negative_forward = *forward;

	h2vp_scale(&negative_forward, -1.0f);
	h3vp_turn_toward(forward, up, sine, cosine);
	h3vp_turn_toward(up, &negative_forward, sine, cosine);
}

/* the turn from one frame (forward, left, up) to another, world space: its axis and angle 0..pi (the game's
matrix3x3_rotation_to_quaternion of desired x current^T, then quaternion_to_angle_and_vector) */
static real h3vp_turn_between(real_vector3d const *from[3], real_vector3d const *to[3], real_vector3d *axis)
{
	real m[3][3], w, x, y, z, trace, length, angle;
	int r, c, k;

	/* (R = sum over the axes of to_k from_k^T: it takes each of FROM's axes onto TO's) */
	for (r = 0; r < 3; r++)
	{
		for (c = 0; c < 3; c++)
		{
			m[r][c] = 0.0f;
			for (k = 0; k < 3; k++)
				m[r][c] += (&to[k]->i)[r] * (&from[k]->i)[c];
		}
	}
	trace = m[0][0] + m[1][1] + m[2][2];
	if (trace > 0.0f)
	{
		real q = (real)sqrt(trace + 1.0f) * 2.0f;

		w = 0.25f * q;
		x = (m[2][1] - m[1][2]) / q;
		y = (m[0][2] - m[2][0]) / q;
		z = (m[1][0] - m[0][1]) / q;
	}
	else if (m[0][0] > m[1][1] && m[0][0] > m[2][2])
	{
		real q = (real)sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2.0f;

		w = (m[2][1] - m[1][2]) / q;
		x = 0.25f * q;
		y = (m[0][1] + m[1][0]) / q;
		z = (m[0][2] + m[2][0]) / q;
	}
	else if (m[1][1] > m[2][2])
	{
		real q = (real)sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2.0f;

		w = (m[0][2] - m[2][0]) / q;
		x = (m[0][1] + m[1][0]) / q;
		y = 0.25f * q;
		z = (m[1][2] + m[2][1]) / q;
	}
	else
	{
		real q = (real)sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2.0f;

		w = (m[1][0] - m[0][1]) / q;
		x = (m[0][2] + m[2][0]) / q;
		y = (m[1][2] + m[2][1]) / q;
		z = 0.25f * q;
	}
	if (w < 0.0f)
		w = -w, x = -x, y = -y, z = -z;
	length = (real)sqrt(x * x + y * y + z * z);
	if (length < 0.000001f)
	{
		set_real_vector3d(axis, 0.0f, 0.0f, 1.0f);
		return 0.0f;
	}
	angle = 2.0f * (real)atan2(length, w);
	set_real_vector3d(axis, x / length, y / length, z / length);
	return angle;
}

/* (units.cpp) the boost's timer a tick (held: the boost button or a trick running) and its fraction 0..1
(unit_compute_boost_fraction); the vehicle's tag: boost_rise_power the boost's peak time, boost_peak_time its dead
time, boost_fall_power its decay time, boost_dead_time its fraction (Halo 3's names) */
static real h3vp_boost_update(struct h2vp_vehicle *s, boolean held, boolean ai)
{
	struct h2vp_definition const *d = s->definition;
	real peak = d->boost_rise_power, dead = d->boost_peak_time, decay = d->boost_fall_power, share = d->boost_dead_time;

	if (!(d->boost_peak_power > 1.0f))
	{
		s->h3_boost_time = s->h3_boost_decay_time = 0.0f;
		return 0.0f;
	}
	if (held || s->h3_boost_time > 0.0f)
	{
		if (s->h3_boost_decay_time == 0.0f)
		{
			real peak_time = peak + dead;

			if (!held || (s->h3_boost_time += H2VP_DT) >= peak_time)
			{
				real decay_time, fraction;

				if (s->h3_boost_time < peak_time)
				{
					decay_time = s->h3_boost_time < peak && peak > 0.0f ? decay * s->h3_boost_time / peak : decay;
					fraction = share * (s->h3_boost_time + decay_time) / (peak_time + decay);
				}
				else
				{
					decay_time = decay;
					fraction = share;
				}
				if (ai)
					fraction = 0.0001f;
				s->h3_boost_time = decay_time + fraction;
				s->h3_boost_decay_time = fraction;
			}
		}
		else
		{
			s->h3_boost_time -= H2VP_DT;
			if (s->h3_boost_time <= 0.0f)
				s->h3_boost_time = s->h3_boost_decay_time = 0.0f;
		}
	}
	if (!(s->h3_boost_time > 0.0f))
		return 0.0f;
	if (s->h3_boost_decay_time == 0.0f)
		return peak <= 0.0f || s->h3_boost_time >= peak ? 1.0f : s->h3_boost_time / peak;
	if (!(s->h3_boost_time > s->h3_boost_decay_time) || decay <= 0.0f)
		return 0.0f;
	return PIN((s->h3_boost_time - s->h3_boost_decay_time) / decay, 0.0f, 1.0f);
}

static void h3vp_fighter(struct h2vp_vehicle *s, struct vehicle_datum *vehicle, struct h2vp_step *step, long vehicle_index,
	boolean brake_control, real power, real body_gravity_scale)
{
	struct h2vp_definition const *d = s->definition;
	float const *f = d->h3_fighter;
	real gravity = global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND;
	struct unit_datum *driver = vehicle->unit.driver_object_index != NONE ?
		(struct unit_datum *)object_try_and_get(vehicle->unit.driver_object_index) : NULL;
	boolean player = driver && driver->unit.player_index != NONE;
	boolean boost_held = driver && (TEST_FLAG(driver->unit.control_flags, _unit_control_crouch_modifier_bit) ||
		TEST_FLAG(driver->unit.control_flags, _unit_control_throw_grenade_bit));
	boolean running, running_roll, boosting, stopped;
	real boost_fraction, boost, pitch, pitch_scale, maximum_forward_speed, acceleration_scale, t, speed, horizontal;
	real steering_angle;
	real_vector3d facing, reference_forward, reference_up, reference_left, velocity = step->velocity, desired, acceleration;
	real_vector3d desired_forward, desired_up, desired_left;

	/* (the unit's update: the boost's timer, a trick holding it on) */
	boost_fraction = h3vp_boost_update(s, power > 0.0f && (boost_held || h3vp_trick_running(s)), driver && !player);
	boosting = s->h3_boost_time > s->h3_boost_decay_time && s->h3_boost_time > 0.0f;
	s->h3_boost = boosting ? boost_fraction : 0.0f;
	s->h3_tick = (long)game_time_get();
	boost = boosting ? 1.0f + boost_fraction * (d->boost_peak_power - 1.0f) : 1.0f;

	/* (update_control) the cruising throttle floor; the boost's or a trick's throttle; a roll's strafe */
	running = h3vp_trick_running(s);
	if (power != 0.0f)
	{
		if (!(vehicle->unit.throttle.i < 0.0f) && !(vehicle->unit.throttle.i > f[H3VP_CRUISING_THROTTLE]))
			vehicle->unit.throttle.i = f[H3VP_CRUISING_THROTTLE];
		/* (vehicle_update_boost: the boost held or a trick running flies it full ahead) */
		if (d->boost_peak_power > 1.0f && (running || boost_held))
		{
			set_real_vector3d(&vehicle->unit.throttle, 1.0f, 0.0f, 0.0f);
			if (running && s->trick == H2VP_TRICK_LEFT)
			{
				set_real_vector3d(&vehicle->unit.throttle, 0.0f, 1.0f, 0.0f);
				s->h3_vertical = (real)fabs(f[H3VP_STRAFE + 0]);
			}
			else if (running && s->trick == H2VP_TRICK_RIGHT)
			{
				set_real_vector3d(&vehicle->unit.throttle, 0.0f, -1.0f, 0.0f);
				s->h3_vertical = -(real)fabs(f[H3VP_STRAFE + 1]);
			}
		}
	}
	/* (vehicle_update_control_classic) the brake of the last update stops the speeds, but in a trick or a boost */
	stopped = s->h3_brake && !running && !(boost_fraction > 0.0f);
	s->h3_brake = brake_control;
	{
		real_vector3d left;

		h2vp_cross(&step->up, &step->forward, &left);
		facing = vehicle->unit.desired_facing_vector;
		if (h2vp_normalize(&facing) <= 0.0f)
			facing = step->forward;
		steering_angle = (real)atan2(h2vp_dot(&facing, &left), h2vp_dot(&facing, &step->forward));
	}
	{
		real throttle = vehicle->unit.throttle.i, strafe = vehicle->unit.throttle.j;

		h3vp_speed_seek(&s->speed, &f[H3VP_FORWARD], stopped ? 0.0f : throttle * (throttle < 0.0f ? f[H3VP_FORWARD + 1] : f[H3VP_FORWARD]));
		h3vp_speed_seek(&s->h3_vertical, &f[H3VP_STRAFE], stopped ? 0.0f : strafe * (strafe < 0.0f ? f[H3VP_STRAFE + 1] : f[H3VP_STRAFE]));
	}
	{
		real cusp = f[H3VP_CUSP], fraction;

		steering_angle = PIN(steering_angle, -3.14159265f, 3.14159265f);
		if (fabs(cusp) > 0.0f)
		{
			fraction = (real)fabs(steering_angle / cusp);
			steering_angle = (steering_angle >= 0.0f ? 1.0f : -1.0f) * cusp * (real)pow(fraction, f[H3VP_EXPONENT]);
		}
		steering_angle = PIN(steering_angle, -3.14159265f, 3.14159265f);
		h3vp_position_seek(&s->turn, f[H3VP_TURN_UPPER], f[H3VP_TURN_LOWER], steering_angle, f[H3VP_TURN_RATE]);
		s->steering_angle = s->turn;
	}

	/* (update_physics) a new trick, the last one's wait over */
	if (s->trick_ticks > (unsigned char)(long)(f[H3VP_TRICK_FREQUENCY] * TICKS_PER_SECOND + 0.5f))
	{
		unsigned char asked = power > 0.0f ? h3vp_trick_asked(vehicle, brake_control, boost_held) : H2VP_TRICK_NONE;

		if (asked != H2VP_TRICK_NONE)
		{
			s->trick = asked;
			s->trick_ticks = 0;
			if (h3vp_fighter_log())
				platform_log("h3 fighter %lx t%ld trick %d", (unsigned long)vehicle_index, (long)game_time_get(), (int)asked);
		}
	}
	pitch = (real)atan2(step->forward.k, sqrt(step->forward.i * step->forward.i + step->forward.j * step->forward.j));
	pitch_scale = 1.0f + (pitch >= 0.0f ? -1.0f : 1.0f) * f[H3VP_DIVE_SPEED_SCALE] * PIN((real)fabs(pitch), 0.0f, 0.5890486f) / 0.5890486f;
	maximum_forward_speed = f[H3VP_FORWARD] * pitch_scale * boost;

	/* (compute_reference_and_trick_rotation) the facing's frame, level; the trick's turn of it */
	t = h3vp_trick_t(s);
	running = t > 0.0f;
	reference_forward = facing;
	set_real_vector3d(&reference_up, 0.0f, 0.0f, 1.0f);
	h2vp_add_scaled(&reference_up, &reference_forward, -h2vp_dot(&reference_forward, &reference_up));
	if (h2vp_normalize(&reference_up) == 0.0f)
		set_real_vector3d(&reference_up, 1.0f, 0.0f, 0.0f);
	h2vp_cross(&reference_up, &reference_forward, &reference_left);
	if (running)
	{
		desired_forward = reference_forward;
		desired_up = reference_up;
		if (s->trick == H2VP_TRICK_LOOP)
		{
			real angle = t * 6.2831855f;

			h3vp_pitch(&desired_forward, &desired_up, (real)sin(angle), (real)cos(angle));
		}
		else
		{
			real angle = s->trick == H2VP_TRICK_LEFT ? -t * 6.086836f + 0.19634955f : t * 6.086836f - 0.19634955f;

			h3vp_yaw(&desired_up, &desired_forward, (real)sin(angle), (real)cos(angle));
		}
	}
	if (s->trick_ticks < 254)
		s->trick_ticks++;

	/* (its push along its nose, toward its speed) */
	desired = step->forward;
	h2vp_scale(&desired, s->speed * pitch_scale * boost);
	if (boosting && !running && !s->h3_brake)
		acceleration_scale = 1.0f;
	else if (s->speed > 0.0f)
		acceleration_scale = fabs(maximum_forward_speed) < 0.001f ? 0.0f : s->speed / maximum_forward_speed;
	else
		acceleration_scale = fabs(f[H3VP_FORWARD + 1]) < 0.001f ? 0.0f : -s->speed / f[H3VP_FORWARD + 1];
	h3vp_compute_acceleration(&velocity, &desired, f[H3VP_FORWARD + 2] * acceleration_scale, f[H3VP_FORWARD + 3] * acceleration_scale, &acceleration);
	if (s->speed == 0.0f)
	{
		/* (no forward speed: the drift but its sideways part slowed) */
		real_vector3d drift = velocity;

		h2vp_add_scaled(&drift, &reference_left, -h2vp_dot(&reference_left, &velocity));
		drift.k = 0.0f;
		if (h2vp_normalize(&drift) != 0.0f)
			h2vp_add_scaled(&acceleration, &drift, -f[H3VP_OFF_STICK_DECEL] * (real)fabs(f[H3VP_FORWARD + 3]));
	}
	if (s->speed <= 0.0f)
	{
		/* (none past stopping; none up or down) */
		real *a = &acceleration.i, *v = &velocity.i;
		int c;

		for (c = 0; c < 3; c++)
		{
			boolean nonpositive = a[c] <= 0.0f;

			if ((a[c] + v[c] >= 0.0f) != nonpositive)
				a[c] = -v[c];
		}
		acceleration.k = 0.0f;
	}
	/* (its strafe along the facing's left; a roll's at the trick's speed, boosted) */
	running_roll = h3vp_trick_running(s) && (s->trick == H2VP_TRICK_LEFT || s->trick == H2VP_TRICK_RIGHT);
	if (!boosting || running_roll)
	{
		real trick_scale = running_roll ? f[H3VP_STRAFE_BOOST_SCALE] * boost * (1.0f - h3vp_trick_t(s)) : 1.0f;
		real control = s->h3_vertical, limit = f[H3VP_FORWARD] * trick_scale, fraction, side_speed, along;
		real_vector3d target = reference_left, current = reference_left, strafe_acceleration;

		if (trick_scale * control > 0.0f)
			fraction = fabs(limit) < 0.001f ? 0.0f : trick_scale / limit * control;
		else
			fraction = fabs(limit) < 0.001f ? 0.0f : -trick_scale / limit * control;
		h2vp_scale(&target, control * trick_scale);
		side_speed = h2vp_dot(&reference_left, &velocity);
		h2vp_scale(&current, side_speed);
		h3vp_compute_acceleration(&current, &target, f[H3VP_STRAFE + 2] * fraction, trick_scale * fraction * f[H3VP_STRAFE + 3], &strafe_acceleration);
		along = h2vp_dot(&acceleration, &reference_left);
		h2vp_add_scaled(&acceleration, &reference_left, -along * fraction);
		add_vectors3d(&strafe_acceleration, &acceleration, &acceleration);
		if (control == 0.0f)
		{
			real current_speed = h2vp_dot(&velocity, &reference_left), absolute = (real)fabs(current_speed);
			real damping = PIN(f[H3VP_OFF_STICK_DECEL] * f[H3VP_STRAFE + 3], -absolute, absolute);

			h2vp_add_scaled(&acceleration, &reference_left, current_speed < 0.0f ? damping : -damping);
		}
	}
	/* (its lift by speed: none at the full gravity speed, all of it at the zero gravity speed (a trick all of it);
	the push's up part scaled by it, and its gravity by 1 - power x lift: adjust_gravity) */
	horizontal = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j);
	speed = MAX((real)fabs(s->speed), MAX((real)fabs(s->h3_vertical), horizontal));
	{
		real full = f[H3VP_FULL_GRAVITY_SPEED], zero = f[H3VP_ZERO_GRAVITY_SPEED];

		s->h3_lift = fabs(zero - full) > 0.0001f ? PIN(speed - full, 0.0f, zero) / (zero - full) : (speed >= zero ? 1.0f : 0.0f);
		s->h3_lift = PIN(s->h3_lift, 0.0f, 1.0f);
	}
	if (running)
		s->h3_lift = 1.0f;
	if (s->speed == 0.0f && !running)
		s->h3_lift *= 1.0f - PIN(velocity.k, 0.0f, 1.0f) * 0.2f;
	acceleration.k *= s->h3_lift;
	h2vp_scale(&acceleration, power);
	acceleration.k += d->gravity_scale * gravity * power * s->h3_lift;
	if (d->gravity_scale > 0.0f)
		acceleration.k += (body_gravity_scale - d->gravity_scale) * gravity;
	step->force.i += acceleration.i;
	step->force.j += acceleration.j;
	step->force.k += acceleration.k;

	/* (the turn: toward the facing, level (the trick's frame in a trick), a player's nose up by the fixed gun pitch,
	banked by its skid and strafe; a spin toward it of the angle x the turn rate / pi, reached in an update, by the
	flying torque scale x power) */
	if (!running)
	{
		desired_forward = facing;
		set_real_vector3d(&desired_up, 0.0f, 0.0f, 1.0f);
		h2vp_add_scaled(&desired_up, &desired_forward, -desired_forward.k);
		if (h2vp_normalize(&desired_up) == 0.0f)
			set_real_vector3d(&desired_up, 1.0f, 0.0f, 0.0f);
	}
	if (player)
		h3vp_pitch(&desired_forward, &desired_up, (real)sin(f[H3VP_GUN_PITCH]), (real)cos(f[H3VP_GUN_PITCH]));
	if (!running || s->trick != H2VP_TRICK_LOOP)
	{
		real forward_limit = f[H3VP_FORWARD], turn_limit = f[H3VP_TURN_UPPER];
		real forward_fraction = forward_limit < 0.001f ? 0.0f : (real)fabs(s->speed) / forward_limit;
		real turn_fraction = (real)fabs(turn_limit < 0.001f ? 0.0f : s->turn / turn_limit);
		real strafe_fraction = f[H3VP_STRAFE] < 0.001f ? 0.0f : s->h3_vertical / f[H3VP_STRAFE];
		real dead_zone = turn_fraction * 2.0f;
		real side_speed = desired_forward.i * velocity.j - desired_forward.j * velocity.i;
		real side_correction = fabs(side_speed) < 0.001f ? 0.0f :
			side_speed < 0.0f ? MIN(side_speed + dead_zone, 0.0f) - dead_zone : MAX(side_speed - dead_zone, 0.0f) + dead_zone;
		real skid = fabs(maximum_forward_speed) < 0.000001f ? 0.0f : MAX(forward_fraction, turn_fraction) / maximum_forward_speed * side_correction * turn_limit;
		real bank = strafe_fraction * turn_limit * -0.7f, yaw;

		if (bank < 0.0f)
			yaw = skid < 0.0f ? (skid > bank ? bank : skid) : skid + bank;
		else
			yaw = skid >= 0.0f ? (skid > bank ? skid : bank) : skid + bank;
		h3vp_yaw(&desired_up, &desired_forward, (real)sin(yaw), (real)cos(yaw));
	}
	h2vp_cross(&desired_up, &desired_forward, &desired_left);
	{
		real_vector3d const *from[3], *to[3];
		real_vector3d axis, want, alpha;
		real angle, scale;

		from[0] = &step->forward, from[1] = &step->left, from[2] = &step->up;
		to[0] = &desired_forward, to[1] = &desired_left, to[2] = &desired_up;
		angle = h3vp_turn_between(from, to, &axis);
		want = axis;
		h2vp_scale(&want, angle * f[H3VP_TURN_RATE] / 3.1415927f);
		alpha.i = (want.i - step->angular_velocity.i) / H2VP_DT;
		alpha.j = (want.j - step->angular_velocity.j) / H2VP_DT;
		alpha.k = (want.k - step->angular_velocity.k) / H2VP_DT;
		scale = f[H3VP_TORQUE_SCALE] * power;
		h2vp_scale(&alpha, scale);
		/* (havok_vehicle_physics_update, blamlibxbox/havok_vehicle_physics.cpp: the body's spin set to its spin plus
		the torque's turn in an update - at a flying torque scale of 1 with power, the spin wanted) */
		s->h3_spin = step->angular_velocity;
		h2vp_add_scaled(&s->h3_spin, &alpha, H2VP_DT);

		/* (its thrust, for its effects: toward its spin over its turn rate) */
		{
			real spin = f[H3VP_TURN_RATE] > 0.0f ? h2vp_length(&step->angular_velocity) / f[H3VP_TURN_RATE] : 0.0f, change;

			if (spin > s->h3_thrust)
			{
				change = PIN((1.0f - s->h3_thrust) * (1.0f - s->h3_thrust) * 0.2f, 0.01f, 0.05f);
				change = spin - s->h3_thrust > change ? change : spin - s->h3_thrust;
			}
			else
			{
				change = -MAX(s->h3_thrust * s->h3_thrust * 0.05f, 0.005f);
				change = MAX(spin - s->h3_thrust, change);
			}
			s->h3_thrust += change;
			vehicle->vehicle.thrust = s->h3_thrust;
		}
		if (h3vp_fighter_log() && (game_time_get() % 3) == 0)
		{
			real_vector3d const *v = &step->velocity;

			platform_log("h3 fighter %lx t%ld at %.2f %.2f %.2f fwd %.3f %.3f %.3f up %.3f %.3f %.3f facing %.3f %.3f %.3f off %.1f "
				"spin %.2f %.2f %.2f want %.2f %.2f %.2f vel %.2f %.2f %.2f nose %.2f | thr %.2f %.2f fwd %.2f strafe %.2f turn %.2f "
				"lift %.2f boost %.2f trick %d/%d power %.2f",
				(unsigned long)vehicle_index, (long)game_time_get(), step->center.x, step->center.y, step->center.z,
				step->forward.i, step->forward.j, step->forward.k, step->up.i, step->up.j, step->up.k, facing.i, facing.j, facing.k,
				angle * 57.29578f, step->angular_velocity.i, step->angular_velocity.j, step->angular_velocity.k, want.i, want.j, want.k,
				v->i, v->j, v->k, h2vp_dot(v, &step->forward), vehicle->unit.throttle.i, vehicle->unit.throttle.j, s->speed,
				s->h3_vertical, s->turn, s->h3_lift, boost, (int)s->trick, (int)s->trick_ticks, power);
		}
	}
}

/* a velocity change (a tick's) given the body at a point: all of it to
its centre, and its turn by the body's inertia (this engine's: the
stand-in's inverse inertia, its mass) */
static void h2vp_point_impulse(long vehicle_index, real_point3d const *at, real_vector3d const *change)
{
	struct vehicle_datum *vehicle = vehicle_datum_get(vehicle_index);
	struct object_definition *object_definition = object_definition_get(vehicle->definition_index);
	struct physics_definition *physics;
	real_vector3d radius, moment, turn;
	real_matrix3x3 frame, inverse, frame_transpose;

	add_vectors3d(&vehicle->object.translational_velocity, change, &vehicle->object.translational_velocity);
	vehicle->object.flags &= ~FLAG(_object_at_rest_bit);
	if (!at || object_definition->object.physics.index == NONE)
		return;
	physics = physics_definition_get(object_definition->object.physics.index);
	if (physics->inertial_matrix.count < 2 || physics->mass <= 0.0f)
		return;
	vector_from_points3d(&vehicle->object.position, at, &radius);
	h2vp_cross(&radius, change, &moment);
	h2vp_scale(&moment, physics->mass);
	matrix3x3_from_forward_and_up(&frame, &vehicle->object.forward, &vehicle->object.up);
	matrix3x3_multiply(&frame, TAG_BLOCK_GET_ELEMENT(&physics->inertial_matrix, 1, real_matrix3x3), &inverse);
	frame_transpose = frame;
	matrix3x3_multiply(&inverse, matrix3x3_transpose(&frame_transpose, &frame_transpose), &inverse);
	matrix3x3_transform_vector(&inverse, &moment, &turn);
	add_vectors3d(&vehicle->object.angular_velocity, &turn, &vehicle->object.angular_velocity);
}

/* (the Halo 3 handling of the Warthog, Mongoose and Ghost, from measurements) */
#include "h2_vehphys1.inc"

/* ---------- public code */

/* (tests: h3_gameplay.c's vehicle trace) the last update's wheels or pads touching the ground and whether
its hull touched (hull x 100 + points); -1 not a force model vehicle */
long h2_vehicle_physics_contacts(
	long vehicle_index)
{
	struct h2vp_vehicle *s;

	if (!(h2vp.halo2 || h2vp.halo3) || h2vp.scenario != global_scenario_index || (s = h2vp_vehicle_get(vehicle_index, NULL, FALSE)) == NULL)
		return -1;
	return (long)s->vp1_hull * 100 + s->vp1_contacts;
}

/* (vehicles.c) whether the vehicle moves by Halo 2's force model (and has,
this tick): its update in place of its vehicle type's */
boolean h2_vehicle_physics_update(
	long vehicle_index,
	real steering_angle,
	struct mass_point_datum *mass_points)
{
	struct vehicle_datum *vehicle = vehicle_datum_get(vehicle_index);
	struct h2vp_definition const *d = h2vp_definition_find(vehicle->definition_index, TRUE);
	boolean h3_fighter = FALSE;
	struct object_definition *object_definition;
	struct physics_definition *physics;
	struct h2vp_vehicle *s;
	struct h2vp_step step;
	boolean brake_control, braking, grips = FALSE, rigid_hull;
	real throttle, power, brake = 0.0f, wheel_speed = 0.0f;
	unsigned long passive = 0, touching_mask = 0;
	long driver = vehicle->unit.driver_object_index, i;
	real_vector3d force, torque, last_angular_velocity;
	/* (the Halo 3 handling's kind, its velocities before the physics' step) */
	int vp1 = VP1_NONE;
	real_vector3d vp1_before_velocity, vp1_before_angular;

	/* (a Halo 3 level's Banshee: Halo 3's own fighter, a player's or an empty one - an AI driver keeps the engine's
	fighter and the governor, as the Halo 3 handling's vehicles do; HALO_H3_FIGHTER_AI=1 AI drivers too) */
	if (!d && h2vp.halo3)
	{
		d = h2vp_definition_find_as(vehicle->definition_index, FALSE, TRUE);
		h3_fighter = h3vp_fighter_definition(d) && ((HALO_ENV_ONCE("HALO_H3_FIGHTER_AI") && atoi(HALO_ENV_ONCE("HALO_H3_FIGHTER_AI"))) || !vp1_ai_driven(vehicle_index));
		if (!h3_fighter)
			d = NULL;
	}
	if (!d)
		return FALSE;
	vp1 = vp1_ai_driven(vehicle_index) ? VP1_NONE : vp1_kind(vehicle->definition_index, d);
	/* (on a Halo 3 level only the Halo 3 handling's vehicles are the force model's - a name that matched with
	the wrong type stays on the engine's jeep, not Halo 2's model -, and Halo 3's fighter, h3vp_fighter) */
	if (h2vp.halo3 && vp1 == VP1_NONE && !h3_fighter)
		return FALSE;
	object_definition = object_definition_get(vehicle->definition_index);
	if (object_definition->object.physics.index == NONE)
		return FALSE;
	physics = physics_definition_get(object_definition->object.physics.index);
	if (physics->mass <= 0.0f || physics->inertial_matrix.count < 2 || physics->mass_points.count > 32)
		return FALSE;
	s = h2vp_vehicle_get(vehicle_index, d, TRUE);
	if (!s)
		return FALSE;
	/* (a test's: HALO_H2_VEHICLE_PROBE="x0 y0 x1 y1 step" logs the ground's
	height over that grid once, for finding flat ground to drive on) */
	if (getenv("HALO_H2_VEHICLE_PROBE"))
	{
		static boolean probed;
		float x0, y0, x1, y1, grid;

		char text[128], *c;

		snprintf(text, sizeof(text), "%s", getenv("HALO_H2_VEHICLE_PROBE"));
		for (c = text; *c; c++)
		{
			if (*c == '_' || *c == ',')
				*c = ' ';
		}
		if (!probed && sscanf(text, "%f %f %f %f %f", &x0, &y0, &x1, &y1, &grid) == 5 && grid > 0.0f)
		{
			float x, y;

			probed = TRUE;
			for (y = y0; y <= y1; y += grid)
			{
				char line[1024];
				int length = 0;

				for (x = x0; x <= x1 && length < 1000; x += grid)
				{
					real_point3d top = { x, y, 12.0f };
					real_vector3d down = { 0.0f, 0.0f, -40.0f };
					struct collision_result collision;

					/* (HALO_H2_VEHICLE_PROBE_FLAGS: the test's collision flags,
					hexadecimal - 1000e9 a projectile's -, the vehicles' else;
					an object hit marked '*') */
					unsigned long flags = getenv("HALO_H2_VEHICLE_PROBE_FLAGS") ?
						strtoul(getenv("HALO_H2_VEHICLE_PROBE_FLAGS"), NULL, 16) : (unsigned long)_collision_test_for_bipeds_dead_flags;

					if (collision_test_vector(flags, &top, &down, vehicle_index, &collision))
						length += snprintf(line + length, sizeof(line) - length, " %6.2f%s", collision.point.z, collision.object_index != NONE ? "*" : "");
					else
						length += snprintf(line + length, sizeof(line) - length, "   none");
				}
				platform_log("h2 vehicle probe y %6.1f:%s", y, line);
			}
		}
	}
	if (getenv("HALO_H2_VEHICLE_PHYSICS_DUMP"))
	{
		static long dumped[8];
		static long dumped_count;
		long k;

		for (k = 0; k < dumped_count && dumped[k] != vehicle->definition_index; k++)
			;
		if (k == dumped_count && dumped_count < 8)
		{
			dumped[dumped_count++] = vehicle->definition_index;
			platform_log("h2 vehicle physics: %s stand-in physics mass %.1f com %.3f %.3f %.3f moments %.1f %.1f %.1f, %ld mass points",
				tag_get_name(vehicle->definition_index), physics->mass, physics->center_of_mass.x, physics->center_of_mass.y,
				physics->center_of_mass.z, physics->xx_moment, physics->yy_moment, physics->zz_moment, physics->mass_points.count);
			for (k = 0; k < physics->mass_points.count; k++)
			{
				struct mass_point_definition *m = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, k, struct mass_point_definition);

				platform_log("h2 vehicle physics:   mass point %ld '%s' powered %d at %.3f %.3f %.3f radius %.3f mass %.1f friction %d %.2f %.2f",
					k, m->name, m->powered_mass_point_index, m->position.x, m->position.y, m->position.z, m->radius, m->mass,
					m->friction_type, m->friction_parallel_scale, m->friction_perpendicular_scale);
			}
		}
	}

	/* (the controls: the jump button the brake, as the stand-in's) */
	brake_control = TEST_FLAG(vehicle->unit.control_flags, _unit_control_jump_bit) != 0;
	/* (a fighter's throttle is at least the fighter throttle, 0.4:
	the stick let go still flies the Banshee forward at 0.4 of its maximum
	forward speed, a push past it flies it faster, to its 4.5 wu/s, and its
	boost (peak power 2.5) past that. Not a ceiling too (anything outside
	0..0.4 made 0.4) - the tags say so:
	the Banshee's strafe is 3.5 wu/s and the Ghost flies 5.0, so a 1.8 wu/s
	Banshee that strafes faster than it flies, and boosts to 4.5 while a
	Ghost boosts to 8.25, is not Halo 2's - a floor of 0.4 is) */
	if (d->type == H2VP_VEHICLE_TYPE_FIGHTER && !h3_fighter && vehicle->unit.throttle.i >= 0.0f &&
		vehicle->unit.throttle.i < H2VP_FIGHTER_THROTTLE)
	{
		vehicle->unit.throttle.i = H2VP_FIGHTER_THROTTLE;
	}
	/* (only a throttle of 0 up to 0.4 is raised: Halo 2's vehicle_update_controls, Kirk's halo2-decompiled,
	vehicles.cpp, retail 0xef4f0, pins the throttle to 0..0.4 and sets 0.4 only where the pin left it as it
	was. The stick pulled back stays back: the Banshee, its reverse speed 0, slows toward a stop, and A with
	the stick back asks for the loop - raised to 0.4 it never could.
	And a trick holds the boost and flies on the trick's own input, whatever the stick: full ahead for the
	loop, full left or right for a roll with the slide at its fastest that way, there; so a roll's sideways
	lunge, the juke, keeps its whole strength after the stick is let go) */
	if (d->type == H2VP_VEHICLE_TYPE_FIGHTER && !h3_fighter && h2vp_trick_running(s) && h2_vehicle_boost_capable(vehicle_index))
	{
		set_real_vector3d(&vehicle->unit.throttle, 1.0f, 0.0f, 0.0f);
		if (s->trick == H2VP_TRICK_LEFT)
		{
			set_real_vector3d(&vehicle->unit.throttle, 0.0f, 1.0f, 0.0f);
			s->turn = (real)fabs(d->slide[0]);
		}
		else if (s->trick == H2VP_TRICK_RIGHT)
		{
			set_real_vector3d(&vehicle->unit.throttle, 0.0f, -1.0f, 0.0f);
			s->turn = -(real)fabs(d->slide[1]);
		}
	}
	throttle = vehicle->unit.throttle.i;
	power = vehicle->unit.seat_power[0];

	/* (a rigid hull, h2_jolt_hull.c: the last step's result on the object) */
	last_angular_velocity = vehicle->object.angular_velocity;
	rigid_hull = h2_jolt_hull_begin(vehicle_index, d, physics);

	/* (the log's: what changed its velocity since the last tick's end) */
	vector_from_points3d((real_point3d *)&s->last_velocity, (real_point3d *)&vehicle->object.translational_velocity, &s->outside_change);

	/* (the body) */
	csmemset(&step, 0, sizeof(step));
	step.forward = vehicle->object.forward;
	step.up = vehicle->object.up;
	h2vp_cross(&step.up, &step.forward, &step.left);
	step.center = vehicle->object.position;
	step.center_of_mass = physics->center_of_mass;
	step.velocity = vehicle->object.translational_velocity;
	step.velocity.i *= TICKS_PER_SECOND;
	step.velocity.j *= TICKS_PER_SECOND;
	step.velocity.k *= TICKS_PER_SECOND;
	step.angular_velocity = vehicle->object.angular_velocity;
	step.angular_velocity.i *= TICKS_PER_SECOND;
	step.angular_velocity.j *= TICKS_PER_SECOND;
	step.angular_velocity.k *= TICKS_PER_SECOND;
	/* (a rigid body turns about its own centre of mass, Halo 2's: the
	state's centre and velocity its, not the object's position's) */
	if (rigid_hull)
	{
		real_vector3d arm, swing;

		h2_jolt_hull_center(vehicle_index, &step.center);
		vector_from_points3d(&vehicle->object.position, &step.center, &arm);
		h2vp_cross(&step.angular_velocity, &arm, &swing);
		step.velocity.i += swing.i;
		step.velocity.j += swing.j;
		step.velocity.k += swing.k;
	}

	if (d->type == H2VP_VEHICLE_TYPE_JEEP)
	{
		/* (the brake's ticks - the brake, or the throttle against
		the motion past 1 wu/s) */
		boolean counting = brake_control;

		if (!counting && throttle != 0.0f && h2vp_length(&step.velocity) > 1.0f)
		{
			real along = h2vp_dot(&step.forward, &step.velocity);

			counting = (throttle < 0.0f && along > 0.0f) || (throttle > 0.0f && along < 0.0f);
		}
		s->brake_ticks = counting ? (unsigned char)MIN(s->brake_ticks + 1, 0xFE) : 0;
	}
	/* (braking - the brake, or the throttle against the
	speed when the vehicle says so - and the steering) */
	braking = brake_control || (TEST_FLAG(d->vehicle_flags, 4) &&
		((throttle > 0.0f && s->speed < 0.0f) || (throttle < 0.0f && s->speed > 0.0f)));
	/* (a fighter brakes but while it does a trick or boosts) */
	if (d->type == H2VP_VEHICLE_TYPE_FIGHTER && (h2vp_trick_fraction(s) > 0.0f || h2_vehicle_boost_scale(vehicle_index) > 1.0f))
		braking = FALSE;
	if (vp1 == VP1_NONE && !h3_fighter)
		step.steering = h2vp_controls_update(s, vehicle, steering_angle, braking);

	if (vp1 != VP1_NONE && d->type == H2VP_VEHICLE_TYPE_JEEP)
	{
		/* (Halo 3 handling: steering, tyres, springs and drive as measured; no parking brake of the force model's) */
		h2vp_wheel_log = FALSE;
		grips = vp1_jeep(s, vehicle, &step, vehicle_index, vp1, brake_control, &wheel_speed);
		s->e_brake = FALSE;
		brake = 0.0f;
		s->last_wheel_speed = wheel_speed;
	}
	else if (vp1 != VP1_NONE)
	{
		/* (Halo 3 handling: the Ghost's controller as measured, its lift the anti-gravity points') */
		h2vp_wheel_log = FALSE;
		step.steering = vp1_camera_angle(vehicle, &step);
		vp1_ghost(s, vehicle, &step, vehicle_index, braking);
		h2vp_antigrav(s, vehicle, &step, vehicle_index, power);
	}
	else if (d->type == H2VP_VEHICLE_TYPE_JEEP)
	{
		/* (the engine, the wheels' speed, the steering) */
		boolean locked = h2vp_braking(s, brake_control);

		h2vp_wheel_log = getenv("HALO_H2_VEHICLE_LOG") && atoi(getenv("HALO_H2_VEHICLE_LOG")) >= 2 && (game_time_get() % 5) == 0 && driver != NONE;
		h2vp_wheel_log_length = 0;
		h2vp_wheel_log_text[0] = 0;
		h2vp_engine_update(s, (real)fabs(throttle), h2vp_gear_choose(s, throttle, brake_control, driver), brake_control);
		wheel_speed = locked || s->gear == H2VP_NO_GEAR ? 0.0f : h2vp_gear_ratio(d, s->gear) * s->engine_angular_velocity;
		/* (the tag's maximum forward and reverse speeds, 0x1F4/0x1F8: Halo
		2's Warthog keeps to its 7.65 wu/s, where on this engine's body - the
		stand-in's hull, no Havok solver between its ticks - its top gear's
		wheels (1.2 x the engine's 7.75) ran it to 9. A cap of this port's,
		not Bungie's code: the powered wheels roll no faster than the
		maximum speed; HALO_H2_NO_SPEED_CAP none; a rigid hull none) */
		if (!rigid_hull && !getenv("HALO_H2_NO_SPEED_CAP"))
		{
			if (d->speed[0] > 0.5f && wheel_speed > d->speed[0])
				wheel_speed = d->speed[0];
			if (d->speed[1] > 0.5f && wheel_speed < -d->speed[1])
				wheel_speed = -d->speed[1];
		}
		/* (the e-brake - a vehicle with one, its driver's crouch:
		the left trigger, Left Shift or Ctrl, the Vita's L as the boost) */
		s->e_brake = TEST_FLAG(d->vehicle_flags, 17) && driver != NONE &&
			TEST_FLAG(vehicle->unit.control_flags, _unit_control_crouch_modifier_bit) && !getenv("HALO_H2_NO_EBRAKE");
		grips = h2vp_friction(s, vehicle, &step, vehicle_index, wheel_speed, wheel_speed, locked, s->e_brake);
		/* (the parking brake, after 0.45 s idle and slow) */
		if (s->idle_ticks > 14 && (driver == NONE || h2vp_dot(&step.velocity, &step.velocity) < 3.0625f))
			brake = PIN((s->idle_ticks * H2VP_DT - 0.45f) * 1.25f, 0.0f, 1.0f);
		if (!grips)
			brake = 0.0f;
		s->last_wheel_speed = wheel_speed;
	}
	else if (d->type == H2VP_VEHICLE_TYPE_TANK)
	{
		/* (the engine by the stick's push, each side's points at
		the wheel speed less or more by the turn: a pivot turning in place) */
		real drive = h2vp_tank_controls(s, vehicle, &step), turn, torque, left, right;

		h2vp_wheel_log = getenv("HALO_H2_VEHICLE_LOG") && atoi(getenv("HALO_H2_VEHICLE_LOG")) >= 2 && (game_time_get() % 5) == 0 && driver != NONE;
		h2vp_wheel_log_length = 0;
		h2vp_wheel_log_text[0] = 0;
		h2vp_engine_update(s, (real)fabs(drive), h2vp_gear_choose(s, drive, brake_control, driver), brake_control);
		torque = s->gear == H2VP_NO_GEAR ? 0.0f : h2vp_gear_ratio(d, s->gear) * s->engine_angular_velocity;
		turn = s->turn / MAX(0.001f, d->slide[0]);
		left = (1.0f - (real)fabs(turn)) * torque - (real)fabs(torque) * turn;
		right = (1.0f - (real)fabs(turn)) * torque + (real)fabs(torque) * turn;
		throttle = drive;
		wheel_speed = (left + right) * 0.5f;
		grips = h2vp_friction(s, vehicle, &step, vehicle_index, left, right, FALSE, FALSE);
		if (s->idle_ticks > 14 && (driver == NONE || h2vp_dot(&step.velocity, &step.velocity) < 3.0625f))
			brake = PIN((s->idle_ticks * H2VP_DT - 0.45f) * 1.25f, 0.0f, 1.0f);
		if (!grips)
			brake = 0.0f;
		s->last_wheel_speed = wheel_speed;
	}
	else if (d->type == H2VP_VEHICLE_TYPE_FIGHTER)
	{
		h2vp_wheel_log = FALSE;
		if (h3_fighter)
			h3vp_fighter(s, vehicle, &step, vehicle_index, brake_control, power, physics->gravity_scale);
		else
			h2vp_fighter(s, vehicle, &step, vehicle_index, brake_control, power, physics->gravity_scale);
	}
	else
	{
		h2vp_wheel_log = getenv("HALO_H2_VEHICLE_LOG") && atoi(getenv("HALO_H2_VEHICLE_LOG")) >= 2 && (game_time_get() % 5) == 0 && driver != NONE;
		h2vp_wheel_log_length = 0;
		h2vp_wheel_log_text[0] = 0;
		h2vp_scout(s, vehicle, &step, vehicle_index, step.steering, braking, power);
		h2vp_antigrav(s, vehicle, &step, vehicle_index, power);
	}

	/* (the step: the force model's force and torque, a mass's, as this
	engine's - a tick's, its mass's, about its centre - with the hull's
	mass points; the model's points' work the wheels' and pads') */
	{
		real scale = physics->mass / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);
		real_matrix3x3 frame, inertia, frame_transpose;
		real_vector3d alpha_torque;

		force = step.force;
		force.i *= scale;
		force.j *= scale;
		force.k *= scale;
		torque = step.torque;
		torque.i *= scale;
		torque.j *= scale;
		torque.k *= scale;
		/* (angular accelerations: the body's inertia's torque) */
		matrix3x3_from_forward_and_up(&frame, &vehicle->object.forward, &vehicle->object.up);
		matrix3x3_multiply(&frame, TAG_BLOCK_GET_ELEMENT(&physics->inertial_matrix, 0, real_matrix3x3), &inertia);
		frame_transpose = frame;
		matrix3x3_multiply(&inertia, matrix3x3_transpose(&frame_transpose, &frame_transpose), &inertia);
		matrix3x3_transform_vector(&inertia, &step.angular_acceleration, &alpha_torque);
		torque.i += alpha_torque.i / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);
		torque.j += alpha_torque.j / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);
		torque.k += alpha_torque.k / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);
		/* (its weight at Halo 2's centre of mass C, not the stand-in's P -
		the body turns about P: its weight's turn about it. About P a body
		whose mass is at C turns by its forces' moments less (C - P) x m a:
		supported (on its pads or wheels) that is the weight's moment, as
		here; falling free (a = g) it is none - a Ghost off a ledge kept its
		attitude in Halo 2 and pitched 25-37 degrees nose up here before it
		landed. HALO_H2_COM_FREEFALL=1: none while no pad or wheel touches (a
		vehicle with neither - the Scarab, turrets - as before); OFF by default
		for now: it moves 08b's FAST run onto a path whose Tartarus fight never
		completes a cycle, to be understood first) */
		if (d->has_center_of_mass && !d->weight_at_body && !h3_fighter &&
			(!HALO_ENV_ONCE("HALO_H2_COM_FREEFALL") || step.touching_friction > 0 || step.touching_antigrav > 0 ||
			(d->friction_count == 0 && d->antigrav_count == 0)))
		{
			float offset[3];
			real_point3d at;
			real_vector3d arm, weight, moment;

			offset[0] = d->center_of_mass[0];
			offset[1] = d->center_of_mass[1];
			offset[2] = d->center_of_mass[2];
			h2vp_point_world(vehicle, &step, offset, &at);
			vector_from_points3d(&step.center, &at, &arm);
			set_real_vector3d(&weight, 0.0f, 0.0f, -physics->mass * physics->gravity_scale * global_gravity);
			h2vp_cross(&arm, &weight, &moment);
			add_vectors3d(&torque, &moment, &torque);
		}
	}
	s->touching = step.touching_friction > 0 || step.touching_antigrav > 0;
	if (rigid_hull)
	{
		/* (the force on the mass of the rigid body; its weight, the world's) */
		h2_jolt_hull_push(vehicle_index, &step.force, &step.torque);
		/* (a hovering vehicle's controller's turn, an angular acceleration:
		the classic path puts it as its inertia times it, the spin it gives) */
		if (d->type == H2VP_VEHICLE_TYPE_SCOUT)
			h2_jolt_hull_turn(vehicle_index, &step.angular_acceleration);
	}
	for (i = 0; i < physics->mass_points.count; i++)
	{
		struct mass_point_definition *m = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, i, struct mass_point_definition);

		/* (the hull: every mass point but a jeep's wheels - its friction
		points roll where they are; a hovering vehicle's pads stand high
		over the ground on its anti-gravity points, touching only as a
		hull does) */
		if (m->powered_mass_point_index == NONE || (d->type != H2VP_VEHICLE_TYPE_JEEP && d->type != H2VP_VEHICLE_TYPE_TANK))
			passive |= 1UL << i;
		else if (s->touching)
			touching_mask |= 1UL << i;
	}
	if (rigid_hull)
	{
		real_vector3d extra_force, extra_torque;
		real per_mass = (real)(TICKS_PER_SECOND * TICKS_PER_SECOND) / physics->mass;

		physics_hull_state(vehicle_index, mass_points, passive, touching_mask, &s->last_velocity, &last_angular_velocity, &extra_force, &extra_torque);
		/* (at rest by the game's rule for a whole second, the wheels' spring
		and the solver settled: a hull perched for a tick is not) */
		if (TEST_FLAG(vehicle->object.flags, _object_at_rest_bit))
		{
			s->rest_ticks = (unsigned char)MIN(s->rest_ticks + 1, 0xFF);
			if (s->rest_ticks < TICKS_PER_SECOND)
				vehicle->object.flags &= ~FLAG(_object_at_rest_bit);
		}
		else
			s->rest_ticks = 0;
		h2vp_scale(&extra_force, per_mass);
		h2vp_scale(&extra_torque, per_mass);
		h2_jolt_hull_push(vehicle_index, &extra_force, &extra_torque);
		h2_collision_damage_tick(vehicle_index, d->has_collision ? d->collision : NULL, -1.0f);
	}
	else
	{
		real_vector3d before = vehicle->object.translational_velocity;

		vp1_before_velocity = vehicle->object.translational_velocity;
		vp1_before_angular = vehicle->object.angular_velocity;
		if (h2vp.halo2)
			h2_collision_damage_hull(vehicle_index, passive);
		/* (Halo 3's fighter: its spin set, no torque's turn on top) */
		if (h3_fighter)
		{
			vehicle->object.angular_velocity = s->h3_spin;
			h2vp_scale(&vehicle->object.angular_velocity, 1.0f / (real)TICKS_PER_SECOND);
			set_real_vector3d(&torque, 0.0f, 0.0f, 0.0f);
		}
		physics_update_with_forces(vehicle_index, mass_points, passive, touching_mask, H2VP_HULL_FRICTION, &force, &torque);
		vector_from_points3d((real_point3d *)&before, (real_point3d *)&vehicle->object.translational_velocity, &s->physics_change);
		/* (Halo 2's collision damage over this tick's contacts, its speed
		the one before its physics: h2_collision_damage.c) */
		if (h2vp.halo2)
			h2_collision_damage_tick(vehicle_index, d->has_collision ? d->collision : NULL, magnitude3d(&before) * (real)TICKS_PER_SECOND);
	}

	/* (the body's damping, its heaviest rigid body's: a second's fraction
	off its velocities; a rigid hull's is its solver's) */
	if (!rigid_hull && vp1 != VP1_NONE)
	{
		/* (Halo 3 handling: no linear damping - the speed is kept in the air, the ground's losses are the tyres'; the
		body's angular damping only while it touches: in the air the spin is kept) */
		if (step.touching_friction || step.touching_antigrav)
			h2vp_scale(&vehicle->object.angular_velocity, (real)exp(-vp1_angular_damping(d) * H2VP_DT));
	}
	else if (!rigid_hull)
	{
		real linear = (real)exp(-d->linear_damping * H2VP_DT), angular = (real)exp(-d->angular_damping * H2VP_DT);

		h2vp_scale(&vehicle->object.translational_velocity, linear);
		h2vp_scale(&vehicle->object.angular_velocity, angular);
	}

	/* (the brake takes velocity off, at most 270 wu/s^2 level and
	18 rad/s^2) */
	if (brake > 0.0f)
	{
		real_vector3d linear = vehicle->object.translational_velocity, angular = vehicle->object.angular_velocity;
		real per_tick = 1.0f / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);

		linear.i *= -brake;
		linear.j *= -brake;
		linear.k = 0.0f;
		h2vp_limit(&linear, 270.0f * per_tick);
		angular.i *= -brake;
		angular.j *= -brake;
		angular.k *= -brake;
		h2vp_limit(&angular, 18.0f * per_tick);
		add_vectors3d(&vehicle->object.translational_velocity, &linear, &vehicle->object.translational_velocity);
		add_vectors3d(&vehicle->object.angular_velocity, &angular, &vehicle->object.angular_velocity);
	}

	/* (a flying vehicle with power is held inside the level's
	vehicle floor and ceiling, a soft spring of 6 a second, its vertical
	speed damped 0.3 a second) */
	if (d->type == H2VP_VEHICLE_TYPE_FIGHTER && power > 0.0f && global_structure_bsp_get())
	{
		real floor = global_structure_bsp_get()->vehicle_floor, ceiling = global_structure_bsp_get()->vehicle_ceiling;
		real z = vehicle->object.position.z, vz = vehicle->object.translational_velocity.k * TICKS_PER_SECOND;
		real damping = (real)pow(0.3, H2VP_DT);

		if (floor != 0.0f && z < floor)
			vehicle->object.translational_velocity.k = ((floor - z) * 6.0f * H2VP_DT + vz * damping) / TICKS_PER_SECOND;
		if (ceiling != 0.0f && z > ceiling)
			vehicle->object.translational_velocity.k = ((ceiling - z) * 6.0f * H2VP_DT + vz * damping) / TICKS_PER_SECOND;
	}

	if (d->type == H2VP_VEHICLE_TYPE_JEEP || d->type == H2VP_VEHICLE_TYPE_TANK)
	{
		boolean pushed = fabs(throttle) > 0.001f;
		unsigned long all_lifted = (1UL << d->friction_count) - 1;

		/* (the engine's load; no upshift timing in the air. A tank's
		twelve powered points' reaction, a tick's, swung its engine between
		its limits each tick at this engine's one step a tick - Havok's
		solver steps finer -: eased, a quarter of the new each tick) */
		real body_mass = rigid_hull ? d->hull_mass : d->mass;

		if (d->type == H2VP_VEHICLE_TYPE_TANK)
			s->drive_reaction += (step.reaction * body_mass - s->drive_reaction) * 0.25f;
		else
			s->drive_reaction = step.reaction * body_mass;
		if (!step.touching_friction)
			s->upshift_ticks = 0;
		/* (the idle ticks) */
		if ((!pushed || h2vp_braking(s, brake_control)) && s->contact_flags != all_lifted &&
			(driver == NONE || h2vp_dot(&step.velocity, &step.velocity) <= 3.0625f))
		{
			s->idle_ticks = (unsigned char)MIN(s->idle_ticks + 1, 0x7E);
		}
		else
			s->idle_ticks = 0;
		/* (the stand-in's animation: its wheels spin at the wheels' speed, a
		tick's, its front ones turned the steering angle) */
		vehicle->vehicle.speed = wheel_speed / TICKS_PER_SECOND;
		vehicle->vehicle.turn = d->type == H2VP_VEHICLE_TYPE_TANK ? s->turn / TICKS_PER_SECOND : s->steering_angle;
	}
	else
	{
		/* (the ground - the pads touching, upright -, slewed; a
		fighter has none) */
		real grounded = d->antigrav_count > 0 ? PIN((real)step.touching_antigrav / (real)d->antigrav_count * MAX(step.up.k, 0.4f), 0.0f, 1.0f) : 0.0f;

		if (grounded - s->ground > 0.1f)
			s->ground += 0.1f;
		else if (grounded - s->ground < -0.1f)
			s->ground -= 0.1f;
		else
			s->ground = grounded;
		vehicle->vehicle.hover = s->ground;
		vehicle->vehicle.speed = vp1 != VP1_NONE ? h2vp_dot(&vehicle->object.translational_velocity, &vehicle->object.forward) : s->speed / TICKS_PER_SECOND;
	}

	/* (ticks off the ground, touching anything - the model's points
	or the hull -, upside down and touching) */
	{
		boolean hull = FALSE;

		s->hull_points = 0;
		s->hull_mask = 0;
		for (i = 0; i < physics->mass_points.count; i++)
		{
			if (TEST_FLAG(passive, i) && TEST_FLAG(mass_points[i].flags, 1))
			{
				hull = TRUE;
				s->hull_points++;
				s->hull_mask |= 1UL << i;
				/* (the hull touching: its rolling or grinding sound by the body's speed and
				the point's own speed along the surface, as Halo 3's contacts tell them) */
				if (h3_level_direct_loaded())
				{
					real_vector3d radius, sliding;

					radius.i = mass_points[i].position.x - step.center.x;
					radius.j = mass_points[i].position.y - step.center.y;
					radius.k = mass_points[i].position.z - step.center.z;
					h2vp_point_velocity(&step, &radius, &sliding);
					h2vp_add_scaled(&sliding, &mass_points[i].ground_plane.n, -h2vp_dot(&sliding, &mass_points[i].ground_plane.n));
					h3_sound1_vehicle_contact(vehicle_index, &mass_points[i].position, NONE, NONE, mass_points[i].ground_material_type,
						h2vp_length(&step.velocity), h2vp_length(&sliding), FALSE);
				}
			}
		}
		if (rigid_hull)
		{
			hull = h2_jolt_hull_touching(vehicle_index);
			s->hull_points = hull;
		}
		if (s->airborne_ticks < 0xFF)
			s->airborne_ticks++;
		if (step.touching_antigrav)
			s->airborne_ticks = 0;
		if (hull || step.touching_friction)
		{
			s->contact_ticks = (unsigned char)MIN(s->contact_ticks + 1, 0xFF);
			s->airborne_ticks = 0;
			/* (a fighter counts as upside down a little past level: Kirk's Halo 2 decompilation) */
			if (vehicle->object.up.k < (d->type == H2VP_VEHICLE_TYPE_FIGHTER ? -0.075f : 0.0f))
				s->upside_down_ticks = (unsigned char)MIN(s->upside_down_ticks + 1, 0xFF);
			else
				s->upside_down_ticks = 0;
		}
		else
		{
			s->contact_ticks = 0;
			s->upside_down_ticks = 0;
		}
		s->touching = s->touching || hull;
		s->vp1_contacts = (unsigned char)MIN(step.touching_friction + step.touching_antigrav, 0xFF);
		s->vp1_hull = hull ? 1 : 0;
		/* (Halo 3 handling: an impact keeps no rebound, gains no tumbling spin) */
		if (vp1 != VP1_NONE && !rigid_hull)
			vp1_impact(s, vehicle, &vp1_before_velocity, &vp1_before_angular, hull);
	}
	s->gripping = step.gripping;
	s->sliding = step.sliding;
	{
		/* (a driven Halo 3 vehicle's speed and turn
		held to the measured curve; nothing on a Halo 2 level) */
		void h3_spec_vehicle_govern(long vehicle_index, boolean grounded);

		/* (Halo 3's fighter is its own: the governor's walls alone, h3vp_fighter_flying) */
		h3_spec_vehicle_govern(vehicle_index, step.touching_friction || step.touching_antigrav || s->hull_points > 0);
	}
	{
		/* (a player's driving held to the measured caps - h2_spec_play.c) */
		void h2_spec_vehicle_cap(long vehicle_index, boolean grounded);

		h2_spec_vehicle_cap(vehicle_index, step.touching_friction || step.touching_antigrav || s->hull_points > 0);
	}
	s->last_velocity = vehicle->object.translational_velocity;
	if (h2vp_wheel_log)
	{
		real_vector3d const *f = &vehicle->object.forward, *u = &vehicle->object.up;

		platform_log("h2 wheels t%ld pitch %.1f roll %.1f hull %lx:%s", (long)game_time_get(), RADIANS_TO_DEGREES(asin(PIN(f->k, -1.0f, 1.0f))),
			RADIANS_TO_DEGREES(asin(PIN(step.left.k, -1.0f, 1.0f))), s->hull_mask, h2vp_wheel_log_text);
		(void)u;
	}

	if (vp1 != VP1_NONE && vp1_log_level() && (game_time_get() % 5) == 0 && (driver != NONE || h2vp_length(&step.velocity) > 0.05f))
	{
		real_vector3d const *v = &vehicle->object.translational_velocity;

		platform_log("vehphys1 %lx %s t%ld speed %.2f fwd %.2f side %.2f yawrate %.1f up %.3f thr %.2f %.2f steer %.1f cam %.1f grip %ld slide %ld touch %ld ag %ld hull %ld g %.2f",
			(unsigned long)vehicle_index, tag_get_name(vehicle->definition_index), (long)game_time_get(), h2vp_length(v) * TICKS_PER_SECOND,
			h2vp_dot(v, &vehicle->object.forward) * TICKS_PER_SECOND, h2vp_dot(v, &step.left) * TICKS_PER_SECOND,
			RADIANS_TO_DEGREES(vehicle->object.angular_velocity.k * TICKS_PER_SECOND), vehicle->object.up.k, throttle, vehicle->unit.throttle.j,
			RADIANS_TO_DEGREES(s->steering_angle), RADIANS_TO_DEGREES(vp1_camera_angle(vehicle, &step)), step.gripping, step.sliding,
			step.touching_friction, step.touching_antigrav, s->hull_points, s->ground);
	}
	if (getenv("HALO_H2_VEHICLE_LOG") && (game_time_get() % 5) == 0 && (driver != NONE || h2vp_length(&step.velocity) > 0.05f))
	{
		real_vector3d const *v = &vehicle->object.translational_velocity;

		platform_log("h2 vehicle %lx %s t%ld at %.2f %.2f %.2f speed %.2f fwd %.2f yaw %.1f up %.3f | thr %.2f str %.2f steer %.1f | gear %d w %.2f load %.2f react %.0f wheel %.2f | grip %ld slide %ld touch %ld hull %ld ag %ld g %.2f brake %.2f side %.2f afwd %.2f aup %.2f phys %.2f out %.2f",
			(unsigned long)vehicle_index, tag_get_name(vehicle->definition_index), (long)game_time_get(), vehicle->object.position.x,
			vehicle->object.position.y, vehicle->object.position.z, h2vp_length(v) * TICKS_PER_SECOND,
			h2vp_dot(v, &vehicle->object.forward) * TICKS_PER_SECOND, RADIANS_TO_DEGREES(vehicle->object.angular_velocity.k * TICKS_PER_SECOND),
			vehicle->object.up.k, throttle, vehicle->unit.throttle.j, RADIANS_TO_DEGREES(s->steering_angle), (int)s->gear,
			s->engine_angular_velocity, s->engine_load, s->drive_reaction, wheel_speed, step.gripping, step.sliding, step.touching_friction,
			s->hull_points, step.touching_antigrav, s->ground, brake, h2vp_dot(v, &step.left) * TICKS_PER_SECOND,
			h2vp_dot(&step.force, &step.forward), step.force.k, h2vp_dot(&s->physics_change, &step.forward) * 900.0f,
			h2vp_dot(&s->outside_change, &step.forward) * 900.0f);
	}
	return TRUE;
}

/* (vehicles.c, after the update) the vehicle's ground ticks, its model's
points' touching (none: the stand-in's) */
void h2_vehicle_physics_ground_ticks(
	long vehicle_index)
{
	struct vehicle_datum *vehicle = vehicle_datum_get(vehicle_index);
	struct h2vp_vehicle *s;

	if (!(h2vp.halo2 || h2vp.halo3) || h2vp.scenario != global_scenario_index || (s = h2vp_vehicle_get(vehicle_index, NULL, FALSE)) == NULL)
		return;
	vp1_suspension_write(vehicle, s);
	if (s->touching)
	{
		vehicle->vehicle.airborne_ticks = 0;
		if (vehicle->vehicle.on_ground_ticks < 0xFF)
			vehicle->vehicle.on_ground_ticks++;
	}
	else
	{
		vehicle->vehicle.on_ground_ticks = 0;
		if (vehicle->vehicle.airborne_ticks < 0xFF)
			vehicle->vehicle.airborne_ticks++;
	}
}

/* (bipeds.c) whether a rider of a Halo 2 force model's vehicle is thrown
out: the vehicle upside down and touching longer than its seat's turnover
time (VPH-3, 0.55 s if the seat has none); FALSE and *handled
FALSE: not such a vehicle (the stand-in's rule). Behavior checked against
Kirk's Halo 2 decompilation: a rider stays in until the vehicle has been
upside down and in contact for longer than that time, where this engine
threw him out on the first such update. HALO_H2_TURNOVER_OLD=1: the
stand-in's rule */
boolean h2_vehicle_physics_rider_ejected(
	long vehicle_index,
	boolean *handled)
{
	struct h2vp_vehicle *s;
	long delay;

	*handled = FALSE;
	if (!h2vp.halo2 || h2vp.scenario != global_scenario_index || (HALO_ENV_ONCE("HALO_H2_TURNOVER_OLD") && atoi(HALO_ENV_ONCE("HALO_H2_TURNOVER_OLD"))) ||
		(s = h2vp_vehicle_get(vehicle_index, NULL, FALSE)) == NULL)
	{
		return FALSE;
	}
	*handled = TRUE;
	delay = (long)floor((s->definition->turnover_time > 0.0f ? s->definition->turnover_time : 0.55f) * TICKS_PER_SECOND + 0.5f);
	/* (HALO_H2_TURNOVER_LOG=1: the count each update it is asked) */
	if (HALO_ENV_ONCE("HALO_H2_TURNOVER_LOG") && atoi(HALO_ENV_ONCE("HALO_H2_TURNOVER_LOG")) && s->upside_down_ticks > 0)
		platform_log("h2 vehicle physics %ld: %s upside down and touching %d updates (its riders out past %ld)", (long)game_time_get(),
			tag_get_name(vehicle_datum_get(vehicle_index)->definition_index), (int)s->upside_down_ticks, delay);
	return s->upside_down_ticks > 0 && s->upside_down_ticks > delay;
}

/* (bipeds.c) h2_vehicle_physics_rider_ejected as a number: -1 not such a
vehicle, 0 its riders stay, 1 they are thrown out */
int h2_vehicle_physics_rider_turnover(
	long vehicle_index)
{
	boolean handled;
	boolean ejected = h2_vehicle_physics_rider_ejected(vehicle_index, &handled);

	return handled ? (ejected ? 1 : 0) : -1;
}

/* (units.c, each unit's update) a vehicle whose aim turns only so far aims no
further from its forward, whoever sits in it, a player or an actor: its
desired and actual aiming turned back within its yaw and pitch limits, as
Halo 2's unit clamps its aim to its aim screen; the looking vector
stays free */
void h2_vehicle_seat_aim_limits(
	long unit_index)
{
	struct vehicle_datum *vehicle = (struct vehicle_datum *)object_try_and_get(unit_index);
	struct h2vp_definition const *d;
	real_vector3d left, *vectors[2];
	int k;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || (d = h2vp_definition_of(vehicle->definition_index)) == NULL ||
		!d->has_yaw_limits)
	{
		return;
	}
	h2vp_cross(&vehicle->object.up, &vehicle->object.forward, &left);
	vectors[0] = &vehicle->unit.desired_aiming_vector;
	vectors[1] = &vehicle->unit.aiming_vector;
	for (k = 0; k < 2; k++)
	{
		real_vector3d *a = vectors[k];
		real x = h2vp_dot(a, &vehicle->object.forward), y = h2vp_dot(a, &left), z = h2vp_dot(a, &vehicle->object.up);
		real length = (real)sqrt(x * x + y * y + z * z), yaw, pitch;

		if (length < 0.0001f)
			continue;
		yaw = (real)atan2(y, x);
		pitch = (real)atan2(z, (real)sqrt(x * x + y * y));
		if (yaw >= d->yaw_limits[0] && yaw <= d->yaw_limits[1] && pitch >= d->pitch_limits[0] && pitch <= d->pitch_limits[1])
			continue;
		yaw = PIN(yaw, d->yaw_limits[0], d->yaw_limits[1]);
		pitch = PIN(pitch, d->pitch_limits[0], d->pitch_limits[1]);
		x = length * (real)cos(yaw) * (real)cos(pitch);
		y = length * (real)sin(yaw) * (real)cos(pitch);
		z = length * (real)sin(pitch);
		a->i = vehicle->object.forward.i * x + left.i * y + vehicle->object.up.i * z;
		a->j = vehicle->object.forward.j * x + left.j * y + vehicle->object.up.j * z;
		a->k = vehicle->object.forward.k * x + left.k * y + vehicle->object.up.k * z;
	}
}

/* (player_control.c, as a player's view turns) the rider of a vehicle whose aim
turns only so far looks no further: Halo 2's turret stops his view at its
limits, the tag test on the anti-personnel turret stops it at 90 degrees either
side and at 50 up and down, the mouse moving on. */
void h2_vehicle_seat_view_limits(
	long unit_index,
	real_euler_angles2d *angles)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	struct vehicle_datum *vehicle;
	struct h2vp_definition const *d;
	real_vector3d left, view;
	real x, y, z, yaw, pitch, cosine;

	if (!unit || unit->object.parent_object_index == NONE ||
		(vehicle = (struct vehicle_datum *)object_try_and_get(unit->object.parent_object_index)) == NULL ||
		vehicle->object.type != _object_type_vehicle || (d = h2vp_definition_of(vehicle->definition_index)) == NULL || !d->has_yaw_limits)
	{
		return;
	}
	h2vp_cross(&vehicle->object.up, &vehicle->object.forward, &left);
	cosine = (real)cos(angles->pitch);
	view.i = (real)cos(angles->yaw) * cosine;
	view.j = (real)sin(angles->yaw) * cosine;
	view.k = (real)sin(angles->pitch);
	x = h2vp_dot(&view, &vehicle->object.forward);
	y = h2vp_dot(&view, &left);
	z = h2vp_dot(&view, &vehicle->object.up);
	yaw = (real)atan2(y, x);
	pitch = (real)atan2(z, (real)sqrt(x * x + y * y));
	if (yaw >= d->yaw_limits[0] && yaw <= d->yaw_limits[1] && pitch >= d->pitch_limits[0] && pitch <= d->pitch_limits[1])
		return;
	yaw = PIN(yaw, d->yaw_limits[0], d->yaw_limits[1]);
	pitch = PIN(pitch, d->pitch_limits[0], d->pitch_limits[1]);
	x = (real)cos(yaw) * (real)cos(pitch);
	y = (real)sin(yaw) * (real)cos(pitch);
	z = (real)sin(pitch);
	view.i = vehicle->object.forward.i * x + left.i * y + vehicle->object.up.i * z;
	view.j = vehicle->object.forward.j * x + left.j * y + vehicle->object.up.j * z;
	view.k = vehicle->object.forward.k * x + left.k * y + vehicle->object.up.k * z;
	angles->yaw = (real)atan2(view.j, view.i);
	if (angles->yaw < 0.0f)
		angles->yaw += 6.2831855f;
	angles->pitch = (real)asin(PIN(view.k, -1.0f, 1.0f));
}

/* (h2_vehicle_wrecks.c, as a vehicle dies, on the machine that runs the
game) its death's push: Halo 2's destroyed response's transition effect's
acceleration, as Halo 2's effects give it their object:
the location's direction (the marker's forward) turned by an angle between
the acceleration's inner and outer cone angles, as the tag has them, about
an axis square to it picked at random (random_vector_in_cone: the angle
goes to sin and cos as it is - the Warthog's 0 to 180 and the Ghost's 120
to 180 turn it every way), times the acceleration and the vehicle's
acceleration scale (the Warthog 2 x 0.75, the Ghost 3 x 1, the Scorpion
-30 x 0.1), taken as that velocity change (a second's) at the marker - the
body thrown and turned about its centre of mass by where the marker is.
"it didn't jump around in the air the way it does in Halo 2", from
playtests (Oct 25, Oct 27): the push was along the marker alone, the
Ghost's backward and flat. HALO_H2_DEATH_PUSH_NO_SCOUT leaves the Ghost's
out. FALSE: none (HALO_H2_NO_DEATH_PUSH) */
boolean h2_vehicle_physics_death_push(
	long vehicle_index)
{
	struct vehicle_datum *vehicle = (struct vehicle_datum *)object_try_and_get(vehicle_index);
	struct object_definition *object_definition;
	struct h2vp_definition const *d;
	real_vector3d left, direction, change;
	real_point3d at;
	real_point3d com = { 0.0f, 0.0f, 0.0f };
	float const *place, *facing;
	real x, y, z;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || getenv("HALO_H2_NO_DEATH_PUSH") ||
		(d = h2vp_definition_of(vehicle->definition_index)) == NULL || !d->has_death_push ||
		(d->type == H2VP_VEHICLE_TYPE_SCOUT && getenv("HALO_H2_DEATH_PUSH_NO_SCOUT")))
	{
		return FALSE;
	}
	object_definition = object_definition_get(vehicle->definition_index);
	if (object_definition->object.physics.index != NONE)
		com = physics_definition_get(object_definition->object.physics.index)->center_of_mass;
	h2vp_cross(&vehicle->object.up, &vehicle->object.forward, &left);
	place = d->death_push_position;
	facing = d->death_push_direction;
	x = place[0] - com.x;
	y = place[1] - com.y;
	z = place[2] - com.z;
	at.x = vehicle->object.position.x + vehicle->object.forward.i * x + left.i * y + vehicle->object.up.i * z;
	at.y = vehicle->object.position.y + vehicle->object.forward.j * x + left.j * y + vehicle->object.up.j * z;
	at.z = vehicle->object.position.z + vehicle->object.forward.k * x + left.k * y + vehicle->object.up.k * z;
	direction.i = vehicle->object.forward.i * facing[0] + left.i * facing[1] + vehicle->object.up.i * facing[2];
	direction.j = vehicle->object.forward.j * facing[0] + left.j * facing[1] + vehicle->object.up.j * facing[2];
	direction.k = vehicle->object.forward.k * facing[0] + left.k * facing[1] + vehicle->object.up.k * facing[2];
	if (h2vp_normalize(&direction) <= 0.0f)
		return FALSE;
	/* (random_vector_in_cone: a random unit vector, the axis square to
	the direction and it, the direction turned about it by the angle) */
	{
		real_vector3d random, axis, across;
		real z = real_random_range(-1.0f, 1.0f), around = real_random_range(0.0f, 2.0f * (real)M_PI), flat = (real)sqrt(1.0f - z * z);
		real angle, sine, cosine;

		random.i = flat * (real)cos(around);
		random.j = flat * (real)sin(around);
		random.k = z;
		h2vp_cross(&direction, &random, &axis);
		if (h2vp_normalize(&axis) > 0.0001f)
		{
			angle = real_random_range(d->death_push_inner, d->death_push_cone);
			sine = (real)sin(angle);
			cosine = (real)cos(angle);
			h2vp_cross(&axis, &direction, &across);
			direction.i = direction.i * cosine + across.i * sine;
			direction.j = direction.j * cosine + across.j * sine;
			direction.k = direction.k * cosine + across.k * sine;
			h2vp_normalize(&direction);
		}
	}
	change = direction;
	h2vp_scale(&change, d->death_push_acceleration * object_definition->object.acceleration_scale / (real)TICKS_PER_SECOND);
	h2vp_point_impulse(vehicle_index, &at, &change);
	if (getenv("HALO_H2_WRECK_TRACE"))
		platform_log("h2 wrecks: %08lx death push %.2f x %.2f wu/s along %.2f %.2f %.2f at %.2f %.2f %.2f: velocity %.2f %.2f %.2f, spin %.1f deg/s",
			(unsigned long)vehicle_index, d->death_push_acceleration, object_definition->object.acceleration_scale, direction.i, direction.j, direction.k, at.x, at.y, at.z,
			vehicle->object.translational_velocity.i * TICKS_PER_SECOND, vehicle->object.translational_velocity.j * TICKS_PER_SECOND,
			vehicle->object.translational_velocity.k * TICKS_PER_SECOND, RADIANS_TO_DEGREES(h2vp_length(&vehicle->object.angular_velocity) * TICKS_PER_SECOND));
	return TRUE;
}

/* (damage.c, a hit on a Halo 2 level's vehicle) whether the collision
node it struck is one of its Halo 2 child object's - the Scorpion's cannon,
the Warthog's turret - and its damage info does not take body damage for
its children (flag 1): Halo 2 deals such a hit to the child alone
(a parent's body only for a child's hit when it takes body damage
for children; the turrets cannot die from damage), and passes it on to the
child's riders alone (h2_damage.c) */
boolean h2_vehicle_physics_child_part(
	long vehicle_index,
	short node_index)
{
	struct object_datum *vehicle = object_try_and_get(vehicle_index);
	struct h2vp_definition const *d;
	struct object_definition *object_definition;
	struct collision_model *collision_model;
	char const *name;
	boolean child = FALSE;
	long i;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || node_index < 0 ||
		(d = h2vp_definition_of(vehicle->definition_index)) == NULL)
	{
		return FALSE;
	}
	object_definition = object_definition_get(vehicle->definition_index);
	if (object_definition->object.collision_model.index == NONE)
		return FALSE;
	collision_model = collision_model_definition_get(object_definition->object.collision_model.index);
	if (node_index >= collision_model->nodes.count)
		return FALSE;
	name = TAG_BLOCK_GET_ELEMENT(&collision_model->nodes, node_index, struct collision_node)->name;
	for (i = 0; i < d->child_node_count && i < H2VP_MAXIMUM_CHILD_NODES && !child; i++)
		child = !strcmp(d->child_nodes[i], name);
	/* (HALO_H2_DAMAGE_LOG: each direct hit on a vehicle and whose it is) */
	if (getenv("HALO_H2_DAMAGE_LOG"))
		platform_log("h2 vehicle hit: %s node %d '%s': %s", tag_get_name(vehicle->definition_index), (int)node_index, name,
			child && !TEST_FLAG(d->damage_info_flags, 1) ? "its child object's (the turret's)" : "its body's");
	return child && !TEST_FLAG(d->damage_info_flags, 1) && !getenv("HALO_H2_TURRET_HITS_HURT");
}

/* (damage.c) an impulse (a velocity, a tick's) on a Halo 2 force model's
vehicle: its gravity scale's, and a jeep with more than half its
wheels not gripping takes 45% of the part along its floor of a push into
the ground; given to its body at the damage's origin (its velocity and its
turn, the body's inertia's: a point impulse). FALSE: not such a
vehicle (the stand-in's vehicle_accelerate) */
boolean h2_vehicle_physics_impulse(
	long vehicle_index,
	real_vector3d *impulse,
	real_point3d const *origin)
{
	struct vehicle_datum *vehicle = (struct vehicle_datum *)object_try_and_get(vehicle_index);
	struct h2vp_definition const *d;
	struct h2vp_vehicle *s;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || (d = h2vp_definition_of(vehicle->definition_index)) == NULL)
		return FALSE;
	/* (as it is while it has no power: no driver) */
	if (vehicle->unit.seat_power[0] != 0.0f)
	{
		h2vp_scale(impulse, d->gravity_scale);
		if (d->type == H2VP_VEHICLE_TYPE_JEEP && d->friction_count > 0 && (s = h2vp_vehicle_get(vehicle_index, NULL, FALSE)) != NULL)
		{
			long empty = 0, i;

			for (i = 0; i < d->friction_count; i++)
			{
				if (TEST_FLAG(s->contact_flags, i))
					empty++;
			}
			if (empty > d->friction_count >> 1)
			{
				real dot = h2vp_dot(&vehicle->object.up, impulse);

				if (dot < 0.0f)
				{
					real_vector3d into = vehicle->object.up;

					h2vp_scale(&into, dot);
					impulse->i = (impulse->i - into.i) * 0.45f + into.i;
					impulse->j = (impulse->j - into.j) * 0.45f + into.j;
					impulse->k = (impulse->k - into.k) * 0.45f + into.k;
				}
			}
		}
	}
	h2vp_point_impulse(vehicle_index, origin, impulse);
	return TRUE;
}

/* (units.c) a rider getting in (entering TRUE: or boarding) or out of a
Halo 2 force model's vehicle pushes it down at the rider: a
velocity of the rider's mass over the vehicle's x dt x gravity x the
vehicle's seat entrance or exit scale, at the rider's place - but, as Halo 2
has it, only a vehicle that itself has a parent (one riding another object)
takes the push: a Ghost or a Warthog on the ground does not dip as a rider gets
in or out, where this engine pushed every vehicle once.
Halo 2: kirklandsig/halo2-decompiled vehicles/vehicle_seat_impulse.cpp:28
biped_apply_vehicle_seat_impulse @0xe5300 ("if (vehicle->parent_index !=
NONE)"); unchanged in the title updates (TU1 @0xe52e0, TU2 @0xe55c0, TU3
@0xe6930) */
void h2_vehicle_physics_rider_push(
	long vehicle_index,
	real_point3d const *at,
	boolean entering)
{
	struct object_datum *object = object_try_and_get(vehicle_index);
	struct h2vp_definition const *d;
	real factor, scale;
	real_vector3d change;

	if (!object || object->object.type != _object_type_vehicle || object->object.parent_object_index == NONE ||
		(d = h2vp_definition_of(object->definition_index)) == NULL)
	{
		return;
	}
	factor = entering ? d->seat_entrance_scale : d->seat_exit_scale;
	if (factor <= 0.0f || d->rider_mass <= 0.0f)
		return;
	scale = d->rider_mass / d->mass * H2VP_DT * global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND * factor;
	set_real_vector3d(&change, 0.0f, 0.0f, -scale / TICKS_PER_SECOND);
	h2vp_point_impulse(vehicle_index, at, &change);
}
