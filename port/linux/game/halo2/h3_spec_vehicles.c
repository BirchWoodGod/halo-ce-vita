/*
H3_SPEC_VEHICLES.C

port: Halo 3's vehicles driven by the player as the written Halo 3 behaviour
specs measure them ("spec h3/vehicles.md <rule>": the 10 vehicles' speed
after 1/2/3 s of full throttle, highest speed held, coast and brake to a
stop, reverse top speed, turn rate, boost), built in the clean-room builder
round 2. On a Halo 3 level only; HALO_H3_SPEC_RULES=0 or
HALO_H3_SPEC_VEHICLES=0: none of it (each vehicle on its force model alone).

How: each tick, after a driven vehicle's own force model moved it
(h2_vehicle_physics.c calls h3_spec_vehicle_govern), its speed along its
facing is held to the spec's curve - it may gain no more than the curve's
acceleration at its speed (a line between the measured speeds), never pass
the highest speed held (the boost's while boosting), coast and brake at the
measured rates, reverse to the measured top - and pushed up to the curve
when the force model is slower on the ground (not after a crash: a loss of
more than 1 wu/s in a tick is the world's); its yaw rate is capped (V-3).
The dunes caveat: the spec's "highest held" values were reached on
Sandtrap's dunes, not flat ground (marked in the table below).
*/

#include "cseries.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "game/game.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "tag_files/tag_groups.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
real h2_vehicle_boost_scale(long vehicle_index);

enum
{
	SV_POINTS = 6,
	SV_MAXIMUM_VEHICLES = 64,
};

struct sv_rule
{
	char const *name;           /* a part of the vehicle tag's name */
	char const *cite;
	/* the speed curve from rest, full throttle: (seconds, wu/s), the last the highest held */
	float curve[SV_POINTS][2];
	short point_count;
	float coast;                /* wu/s per second, stick released (0: the force model's) */
	float coast_exponential;    /* (or, the Hornet's: a rate per second, v x exp(-rate t)) */
	float brake;                /* wu/s per second, stick full back while moving forward */
	float reverse_top;
	float yaw_cap_degrees;      /* per second, 0 none */
	float boost_top;            /* 0 no boost */
	boolean linear_hover;       /* the Wraith: the same rate both ways (V-1) */
};

/* (spec h3/vehicles.md section 1; "dunes": the highest held was reached on
Sandtrap's dunes - flat-ground tops are the spec's gap) */
static struct sv_rule const sv_rules[] =
{
	/* Mongoose: 2.54/4.39/6.22 at 1/2/3 s, 8.2 at 6 s; coast 4.1 -> 0 in 2.0 s,
	brake 6.0 -> 0 in 1.07 s, reverse 3.85, turn by the camera 150 */
	{ "mongoose", "vehicles.md table, V-3, V-4", { { 0, 0 }, { 1, 2.54f }, { 2, 4.39f }, { 3, 6.22f }, { 6, 8.2f } }, 5,
		4.1f / 2.0f, 0.0f, 6.0f / 1.07f, 3.85f, 150.0f, 0.0f, FALSE },
	/* Warthog: 4.15/6.28/7.32, 8.06 (dunes; INFERRED at 4 s); coast 7.7/2.2 s,
	brake 7.0/0.93 s, reverse 4.65 */
	{ "warthog", "vehicles.md table, V-3", { { 0, 0 }, { 1, 4.15f }, { 2, 6.28f }, { 3, 7.32f }, { 4, 8.06f } }, 5,
		7.7f / 2.2f, 0.0f, 7.0f / 0.93f, 4.65f, 150.0f, 0.0f, FALSE },
	/* Ghost: 50 % / 90 % of its 5.1 cruise at 0.47 / 0.80 s; coast 4.8/0.53 s,
	brake 5.1/0.87 s, reverse 2.48; boost 8.2-8.3 (V-2) */
	{ "ghost", "vehicles.md table, V-2, V-3", { { 0, 0 }, { 0.47f, 2.55f }, { 0.8f, 4.59f }, { 1.0f, 5.1f } }, 4,
		4.8f / 0.53f, 0.0f, 5.1f / 0.87f, 2.48f, 150.0f, 8.25f, FALSE },
	/* Chopper: 50 % / 90 % of 6.55 at 0.67 / 1.53 s, 6.37 at 2, 6.45 at 3;
	brake 6.3/0.9 s, reverse 2.6; boost peak 8.97; coast not measured (an
	obstacle) */
	{ "chopper", "vehicles.md table, V-3", { { 0, 0 }, { 0.67f, 3.28f }, { 1.53f, 5.9f }, { 2, 6.37f }, { 3, 6.55f } }, 5,
		0.0f, 0.0f, 6.3f / 0.9f, 2.6f, 150.0f, 8.97f, FALSE },
	/* Prowler: 50 % / 90 % of 7.0 at 0.47 / 1.07 s, 6.22/6.96/7.04 at 1/2/3;
	coast 7.0/1.8 s, brake 7.0/0.83 s, reverse 4.95 */
	{ "mauler", "vehicles.md table, V-3", { { 0, 0 }, { 0.47f, 3.5f }, { 1, 6.22f }, { 2, 6.96f }, { 3, 7.0f } }, 5,
		7.0f / 1.8f, 0.0f, 7.0f / 0.83f, 4.95f, 150.0f, 0.0f, FALSE },
	/* Scorpion: 1.58/2.85/3.72, 4.96 at 6 s; coast 4.9/0.97 s, brake
	3.7/0.27 s, reverse 2.05, its own turn 75 */
	{ "scorpion", "vehicles.md table, V-3", { { 0, 0 }, { 1, 1.58f }, { 2, 2.85f }, { 3, 3.72f }, { 6, 4.96f } }, 5,
		4.9f / 0.97f, 0.0f, 3.7f / 0.27f, 2.05f, 75.0f, 0.0f, FALSE },
	/* Wraith: 2.0 wu/s per second both ways, 4.00 forward / 1.50 back
	exactly; brake 4.0/1.77 s; its own turn 50 (V-1) */
	{ "wraith", "vehicles.md V-1, V-3", { { 0, 0 }, { 2, 4.0f } }, 2,
		2.0f, 0.0f, 4.0f / 1.77f, 1.5f, 50.0f, 0.0f, TRUE },
	/* Elephant: 1.24 at 1 s, ~1.5-1.6 held (1.55); coast 1.5/0.8 s, brake
	1.5/0.17 s, reverse ~1.5; no turn from the right stick (V-5: left as is) */
	{ "behemoth", "vehicles.md table, V-5", { { 0, 0 }, { 0.73f, 0.78f }, { 1, 1.24f }, { 1.2f, 1.4f }, { 2, 1.55f } }, 5,
		1.5f / 0.8f, 0.0f, 1.5f / 0.17f, 1.5f, 0.0f, 0.0f, FALSE },
	/* Banshee: 4.0 with full stick, boost 10.0 (V-6: never below ~2.5-3.0 in
	flight, pitch not isolated - not built) */
	{ "banshee", "vehicles.md table, V-3, V-6", { { 0, 0 }, { 1, 4.0f } }, 2,
		0.0f, 0.0f, 0.0f, 0.0f, 150.0f, 10.0f, FALSE },
	/* Hornet: 5.74/7.82/8.57, 8.9 held; coast eases out (8.1, 4.9, 2.9, 1.8,
	1.1, 0.6 every 0.5 s: x0.6 a half second, rate 1.02 a second), brake
	8.6/0.67 s, reverse 8.9, turn 100 */
	{ "hornet", "vehicles.md table, V-3", { { 0, 0 }, { 0.7f, 4.45f }, { 1, 5.74f }, { 2, 7.82f }, { 3, 8.57f }, { 4, 8.9f } }, 6,
		0.0f, 1.02f, 8.6f / 0.67f, 8.9f, 100.0f, 0.0f, FALSE },
};

static struct
{
	long vehicle[SV_MAXIMUM_VEHICLES];
	real speed[SV_MAXIMUM_VEHICLES];        /* wu/s, the last tick's governed speed */
	long tick[SV_MAXIMUM_VEHICLES];
	long next;
	short on;                               /* -1 not asked */
	short log;
} sv = { .on = -1 };

static boolean sv_on(void)
{
	if (sv.on < 0)
	{
		/* (combined build, the Fable h3-build2 audit's F1/F2: OFF by default - the governor drove AI and bot
		drivers at full throttle, took any stick past 0.1 as full, shoved vehicles into walls and up slopes and
		doubled an aircraft's speed along a pitched nose; the stock physics drive until a vehicle round fixes it.
		HALO_H3_SPEC_VEHICLES=1: on, as round 2 had it) */
		sv.on = getenv("HALO_H3_SPEC_VEHICLES") && atoi(getenv("HALO_H3_SPEC_VEHICLES"));
		sv.log = getenv("HALO_H3_SPEC_VEHICLE_LOG") && atoi(getenv("HALO_H3_SPEC_VEHICLE_LOG"));
	}
	return sv.on && h3_spec_rules();
}

static struct sv_rule const *sv_rule_of(long definition_index)
{
	char const *name = tag_get_name(definition_index);
	long r;

	if (!name)
		return NULL;
	/* (the gauss and troop Warthogs drive as the Warthog) */
	for (r = 0; r < (long)NUMBEROF(sv_rules); r++)
	{
		if (strstr(name, sv_rules[r].name))
			return &sv_rules[r];
	}
	return NULL;
}

/* the curve's acceleration (wu/s per second) at speed v */
static real sv_acceleration(struct sv_rule const *rule, real v)
{
	short k;

	for (k = 1; k < rule->point_count; k++)
	{
		if (v < rule->curve[k][1])
			return (rule->curve[k][1] - rule->curve[k - 1][1]) / (rule->curve[k][0] - rule->curve[k - 1][0]);
	}
	return 0.0f;
}

static real sv_top(struct sv_rule const *rule)
{
	return rule->curve[rule->point_count - 1][1];
}

static long sv_slot(long vehicle_index, long tick)
{
	long i;

	for (i = 0; i < SV_MAXIMUM_VEHICLES; i++)
	{
		if (sv.vehicle[i] == vehicle_index)
			return i;
	}
	i = sv.next++ % SV_MAXIMUM_VEHICLES;
	sv.vehicle[i] = vehicle_index;
	sv.speed[i] = 0.0f;
	sv.tick[i] = tick - 1;
	return i;
}

/* (h2_vehicle_physics.c, after the force model's update) */
void h3_spec_vehicle_govern(long vehicle_index, boolean grounded)
{
	struct unit_datum *vehicle;
	struct sv_rule const *rule;
	real_vector3d forward;
	real f, v, previous, input, wanted, top, boost;
	long slot, tick;
	boolean boosting, apply = sv_on();
	boolean halo3_mode_active(void);

	/* (HALO_H3_SPEC_VEHICLE_LOG=1 with the rules off: the speeds logged, not held) */
	if (!apply && !(sv.log && halo3_mode_active()))
		return;
	vehicle = (struct unit_datum *)object_get(vehicle_index);
	if (vehicle->unit.driver_object_index == NONE || !(rule = sv_rule_of(vehicle->definition_index)))
		return;
	tick = (long)game_time_get();
	slot = sv_slot(vehicle_index, tick);
	forward = vehicle->object.forward;
	forward.k = 0.0f;
	f = (real)sqrt(forward.i * forward.i + forward.j * forward.j);
	if (f < 0.3f)
		return;
	forward.i /= f;
	forward.j /= f;
	v = (vehicle->object.translational_velocity.i * forward.i + vehicle->object.translational_velocity.j * forward.j) * TICKS_PER_SECOND;
	/* (a slot not updated last tick starts from the vehicle's own speed) */
	previous = sv.tick[slot] == tick - 1 ? sv.speed[slot] : v;
	input = vehicle->unit.throttle.i;
	boost = h2_vehicle_boost_scale(vehicle_index);
	boosting = boost > 1.0f && rule->boost_top > 0.0f;
	top = boosting ? rule->boost_top : sv_top(rule);
	wanted = v;
	if (input > 0.1f)
	{
		if (previous < -0.05f)
			wanted = MIN(previous + rule->brake / TICKS_PER_SECOND, 0.0f);
		else if (boosting)
			wanted = MIN(v, top);
		else
		{
			real a = rule->linear_hover ? 2.0f : sv_acceleration(rule, MAX(previous, 0.0f));
			real upper = MIN(MAX(previous, 0.0f) + a / TICKS_PER_SECOND, top);

			/* (above the curve's top - after a boost - it slows at the coast rate) */
			if (previous > top)
				upper = MAX(top, previous - MAX(rule->coast, 2.0f) / TICKS_PER_SECOND);
			/* never faster than the curve; pushed up to it on the ground (or
			flying) unless it lost speed to the world */
			wanted = MIN(v, upper);
			if ((grounded || rule->brake <= 0.0f || !strcmp(rule->name, "hornet")) && v >= previous - 1.0f)
				wanted = upper;
		}
	}
	else if (input < -0.1f && rule->reverse_top > 0.0f)
	{
		if (previous > 0.05f)
			wanted = MAX(previous - rule->brake / TICKS_PER_SECOND, 0.0f);
		else
		{
			/* (reverse: the forward curve's acceleration - INFERRED; the Wraith
			its 2.0) */
			real a = rule->linear_hover ? 2.0f : sv_acceleration(rule, MAX(-previous, 0.0f));
			real lower = MAX(MIN(previous, 0.0f) - a / TICKS_PER_SECOND, -rule->reverse_top);

			wanted = MAX(v, lower);
			if (grounded && v <= previous + 1.0f)
				wanted = lower;
		}
	}
	else if (rule->coast > 0.0f || rule->coast_exponential > 0.0f)
	{
		/* coasting, stick released */
		if (rule->coast_exponential > 0.0f)
			wanted = previous * (real)exp(-rule->coast_exponential / TICKS_PER_SECOND);
		else if (previous > 0.0f)
			wanted = MAX(previous - rule->coast / TICKS_PER_SECOND, 0.0f);
		else
			wanted = MIN(previous + rule->coast / TICKS_PER_SECOND, 0.0f);
		if (!grounded && rule->brake > 0.0f && strcmp(rule->name, "hornet"))
			wanted = v;
	}
	else if (rule->brake <= 0.0f)
	{
		/* (the Banshee: its own speed, capped) */
		wanted = MIN(v, top);
	}
	/* (a crash: more than 1 wu/s lost in a tick is the world's) */
	if (v < previous - 1.0f && v < wanted && input > 0.1f)
		wanted = v;
	if (!apply)
		wanted = v;
	if (wanted != v)
	{
		real change = (wanted - v) / TICKS_PER_SECOND;

		vehicle->object.translational_velocity.i += forward.i * change;
		vehicle->object.translational_velocity.j += forward.j * change;
	}
	sv.speed[slot] = wanted;
	sv.tick[slot] = tick;
	/* spec h3/vehicles.md V-3: the yaw rate capped */
	if (apply && rule->yaw_cap_degrees > 0.0f)
	{
		real cap = rule->yaw_cap_degrees * 0.017453292f / TICKS_PER_SECOND;

		if (vehicle->object.angular_velocity.k > cap)
			vehicle->object.angular_velocity.k = cap;
		else if (vehicle->object.angular_velocity.k < -cap)
			vehicle->object.angular_velocity.k = -cap;
	}
	if (sv.log)
		platform_log("h3 spec vehicle %ld %s: input %.2f %.2f boost %.2f ground %d speed %.3f -> %.3f yaw %.1f deg/s", tick, rule->name,
			input, vehicle->unit.throttle.j, boost, (int)grounded, v, wanted, vehicle->object.angular_velocity.k * TICKS_PER_SECOND * 57.29578f);
}

void h3_spec_vehicles_update(void)
{
}

#else

void h3_spec_vehicle_govern(long vehicle_index, boolean grounded)
{
	(void)vehicle_index;
	(void)grounded;
}

void h3_spec_vehicles_update(void)
{
}

#endif
