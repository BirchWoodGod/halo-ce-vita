/*
H3_SPEC_VEHICLES.C

port: Halo 3's vehicles as measured in the Xbox 360 game under Xenia
(speeds, times and angles noted beside each rule), written clean-room
from those. On a Halo 3 level only; HALO_H3_SPEC_RULES=0: none of it.

The speed governor and the rest:
- the speed governor drives PLAYER drivers alone (an AI or bot driver keeps
  the vehicle's own force model), scaled by the stick's size: a half stick
  asks half the curve's top; it pushes a vehicle up its curve only on
  the ground, not up a grade past 10 %, and never one the
  world stopped (its speed fell short of last tick's by more than 0.5 wu/s:
  a wall, a rock - no shove); above the curve it is capped (not downhill:
  the Ghost passed 5.0 only downhill);
- aircraft by the speed along the nose, not the ground: the Banshee
  cruises at 4.84 with the stick, 3.7 without, never backwards,
  12.5 with LT; the Hornet to 9.0 / 8.85 back; no speed from a dive;
- boosts: the Ghost's for as long as LT is held (9.0), the
  Chopper's and the Wraith's in bursts (peak in 0.4 / 0.8 s, back over 1.5 /
  1.8 s, the next 4.0 / 4.2 s after), the Banshee's 12.5;
- the Banshee's tricks: A + the stick sideways a barrel roll, A +
  the stick back a loop, each 1.8 s, the next 2.2 s after one began;
- the vehicles' own turn limits (Ghost 136, Prowler 132, Wraith 47,
  Scorpion 45.5, Hornet 92 deg/s; the Warthog, Mongoose and
  Chopper turn as fast as the camera: their measured highest, 144 / 174 /
  180; the Banshee too - 127 with the stick -, as the game's fighter
  control has no limit past its tag's turn rate).
Further rules:
- part stick asks the measured plateau, nothing past it and at a
  full stick only the measured excess downhill; reverse from rest by
  the measured curve; a cap is held from the speed given last tick,
  less what the force model adds back (Chopper reverse 6.7 -> 2.6);
- hands off a vehicle tilted past 60 deg (no push, no cap: an overturned
  Warthog was pushed along a river bed), no push past 30 deg nor down a
  face steeper than 27 deg, the turn limit only upright;
- the soft-ceiling walls on their own switch and only where measured
  (Valhalla's pool edge), ground vehicles only; hover vehicles keep their
  lift over water;
- flips (HALO_H3_SPEC_FLIPS=1, OFF by default): every rider thrown out, a
  vehicle on its roof righted from any side;
- splatter OFF by default (HALO_H3_SPEC_SPLATTER=1), first contact only;
- vehicle damage keeps the engine's friendly-fire and difficulty scaling;
- the enter prompt names the Halo 3 vehicle.
Later additions:
- the turn limit held as a heading hold: the forward vector's yaw change in an
  update kept to the cap, the excess turned back about the vertical (the
  body's yaw, not the heading of travel); HALO_H3_SPEC_HEADING_HOLD=0 off;
- no brake on a vehicle tilted past ~30 deg;
- the walls per map (HALO_H3_SPEC_WALLS=valhalla,highground,sandtrap) and
  for every player this machine simulates (a host's joined players and
  bots too; a joined machine its own); HALO_H3_SPEC_WALLS_LOCAL=1 local players only;
- a never-eject vehicle (Chopper, Banshee, Hornet) lying overturned for its
  turnover time throws its riders out (bots and AI cannot flip it);
  HALO_H3_SPEC_NEVER_EJECT_STUCK=0 never;
- the chase camera's track per vehicle and pitch ends;
  HALO_H3_SPEC_CAMERA_TRACK=0 the older level and down points.
Switches: HALO_H3_SPEC_VEHICLES=0 the governor off (the force models alone);
HALO_H3_SPEC_WATER=0 water acts on vehicles again (HALO_H3_SPEC_WATER_HOVER=0
the hover lift alone as stock); HALO_H3_SPEC_WALLS=0 no walls, =1 every
level's kind-0 ceilings (tests only); HALO_H3_SPEC_FLIPS=1; HALO_H3_SPEC_SPLATTER=1;
HALO_H3_SPEC_VEHICLE_DAMAGE=0; HALO_H3_SPEC_CAMERA=0;
HALO_H3_SPEC_VEHICLE_LOG=1: each governed tick logged.
*/

#include "cseries.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "game/game.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "tag_files/tag_groups.h"
#include "h3_spec_rules.h"
#include "halo2_mode.h"
#include "h3_vehicle_stall.h"
#include "game/players.h"
#include "units/unit_definitions.h"
#include "physics/collisions.h"
#include "game/cheats.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "memory/data.h"
#include "models/model_definitions.h"
#include "objects/object_definitions.h"
#include <stdio.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
int mpbots_player_is_bot(long player_index);

enum
{
	SV_POINTS = 8,
	SV_MAXIMUM_VEHICLES = 64,
	SV_GROUND = 0,
	SV_HOVER_LINEAR,            /* the Wraith: one rate both ways */
	SV_BANSHEE,
	SV_HORNET,
	SV_BOOST_NONE = 0,
	SV_BOOST_HELD,              /* as long as LT is held */
	SV_BOOST_BURSTS,            /* bursts while LT is held */
};

struct sv_rule
{
	char const *name;           /* a part of the vehicle tag's name */
	short kind;
	/* the mean speed from rest, full stick: (seconds, wu/s), the last the highest */
	float curve[SV_POINTS][2];
	short point_count;
	float coast;                /* wu/s per second, stick released */
	float brake;                /* wu/s per second, stick full back while moving forward */
	float reverse_top;          /* 0: never backwards */
	float yaw_cap_degrees;      /* per second, its own limit; 0 the camera's */
	boolean exact_cap;          /* held at its top whatever the grade (Scorpion, Wraith) */
	short boost;
	float boost_top;            /* wu/s */
	float burst_rise, burst_fall, burst_every;  /* seconds (bursts) */
	float boost_rise;           /* seconds from cruise to the boost (held) */
};

/* measured in the Xbox 360 game under Xenia: means of 6 trials */
static struct sv_rule const sv_rules[] =
{
	/* Warthog: 4.30/6.35/7.18/8.20/9.29 at 1/2/3/5/8 s, highest 9.57 (still rising when the trials ended); coast 9.7 -> 0.25
	in 2.73 s, brake 7.5 in 1.08 s, reverse 4.79; turns with the camera */
	{ "warthog", SV_GROUND, { { 0, 0 }, { 1, 4.30f }, { 2, 6.35f }, { 3, 7.18f }, { 5, 8.20f }, { 8, 9.29f }, { 9, 9.57f } }, 7,
		9.45f / 2.73f, 7.5f / 1.08f, 4.79f, 144.0f, FALSE, SV_BOOST_NONE, 0, 0, 0, 0, 0 },
	/* Mongoose: 2.56/4.43/6.12/7.68/7.78, highest 8.28; coast 8.1 in 2.05 s, brake 6.5 in 1.14 s, reverse 3.99 */
	{ "mongoose", SV_GROUND, { { 0, 0 }, { 1, 2.56f }, { 2, 4.43f }, { 3, 6.12f }, { 5, 7.68f }, { 8, 8.28f } }, 6,
		7.85f / 2.05f, 6.5f / 1.14f, 3.99f, 174.0f, FALSE, SV_BOOST_NONE, 0, 0, 0, 0, 0 },
	/* Ghost: 50 % / 90 % of 5.0 at 0.52 / 0.88 s, capped 5.0; coast 5.0 in 0.63 s, brake 5.1 in 0.88 s, reverse 2.51,
	its own turn 136; LT: 9.04 held as long as LT is (90 % 0.9 s from rest) */
	{ "ghost", SV_GROUND, { { 0, 0 }, { 0.52f, 2.5f }, { 0.88f, 4.5f }, { 1.2f, 5.0f } }, 4,
		4.75f / 0.63f, 5.1f / 0.88f, 2.51f, 136.0f, FALSE, SV_BOOST_HELD, 9.04f, 0, 0, 0, 0.9f },
	/* Chopper: 50 % / 90 % of 6.4 at 0.70 / 1.69 s, 6.13 at 2, 6.36 at 5; coast 6.4 in 3.09 s, brake 6.3 in 0.94 s,
	reverse 2.59; turns with the camera; LT: bursts to 8.6-9.8 (9.2) in 0.4 s, back over 1.5 s, every 4.0 s */
	{ "chopper", SV_GROUND, { { 0, 0 }, { 0.7f, 3.2f }, { 1.69f, 5.76f }, { 2, 6.13f }, { 5, 6.36f }, { 6, 6.4f } }, 6,
		6.15f / 3.09f, 6.3f / 0.94f, 2.59f, 180.0f, FALSE, SV_BOOST_BURSTS, 9.2f, 0.4f, 1.5f, 4.0f, 0 },
	/* Prowler: 50 % / 90 % of 7.0 at 0.42 / 1.05 s, 6.24 at 1, 6.98 at 3; coast 7.0 in 2.13 s, brake 7.0 in 0.82 s,
	reverse 5.02, its own turn 132 */
	{ "mauler", SV_GROUND, { { 0, 0 }, { 0.42f, 3.5f }, { 1, 6.24f }, { 2, 6.74f }, { 3, 6.98f }, { 4, 7.0f } }, 6,
		6.75f / 2.13f, 7.0f / 0.82f, 5.02f, 132.0f, FALSE, SV_BOOST_NONE, 0, 0, 0, 0, 0 },
	/* Scorpion: 1.64/2.99/3.85/4.63/4.95, cap 5.00 exactly; coast 5.0 in 1.02 s, brake 4.1 in 0.29 s, reverse 2.0,
	its own turn 45.5 */
	{ "scorpion", SV_GROUND, { { 0, 0 }, { 1, 1.64f }, { 2, 2.99f }, { 3, 3.85f }, { 5, 4.63f }, { 8, 4.95f }, { 9, 5.0f } }, 7,
		4.75f / 1.02f, 4.1f / 0.29f, 2.0f, 45.5f, TRUE, SV_BOOST_NONE, 0, 0, 0, 0, 0 },
	/* Wraith: 2.0 wu/s a second both ways, 4.00 / 1.50 exactly; brake 3.9 in 1.74 s; its own turn 46.7; LT:
	bursts to 8.4-9.0 (8.7) in 0.8 s, back to 4.0 over 1.8 s, every 4.2 s */
	{ "wraith", SV_HOVER_LINEAR, { { 0, 0 }, { 2, 4.0f } }, 2,
		2.0f, 3.9f / 1.74f, 1.5f, 46.7f, TRUE, SV_BOOST_BURSTS, 8.7f, 0.8f, 1.8f, 4.2f, 0 },
	/* Elephant: 1.23 at 1 s, 1.57 at 2, highest 1.58 (held on every lane); coast 1.5 in 0.8 s, brake 1.5 in 0.17 s,
	reverse 1.55; turns 7-11 deg/s with the left stick, no measurable turn by the camera: capped at 11 */
	{ "behemoth", SV_GROUND, { { 0, 0 }, { 0.71f, 0.79f }, { 1, 1.23f }, { 2, 1.57f }, { 3, 1.58f } }, 5,
		1.5f / 0.8f, 1.5f / 0.17f, 1.55f, 11.0f, TRUE, SV_BOOST_NONE, 0, 0, 0, 0, 0 },
	/* Banshee: cruise 4.84 with the stick (3.7 = 0.75 of 5.0 without), never backwards, 12.5 with LT in ~0.6 s;
	turn 127 measured with the stick, no limit of its own: the game turns a fighter toward the aim at its tag's
	turn rate (540 deg/s for a half turn) and no cap past it, so a mouse turned it faster than any stick - the
	hold here turned it back each update and it lagged the aim (the "camera's": 0) */
	{ "banshee", SV_BANSHEE, { { 0, 0 }, { 0.5f, 4.84f } }, 2,
		0.0f, 0.0f, 0.0f, 0.0f, FALSE, SV_BOOST_HELD, 12.5f, 0, 0, 0, 0.6f },
	/* Hornet: 5.68/7.80/8.57/8.94/9.00, top 9.00 exactly (4 of 5 trials); eases out released (7.8 -> 1.0 in 2 s: x0.36 a second), brake 8.7
	in 0.56 s, reverse 8.85; turn 92 */
	{ "hornet", SV_HORNET, { { 0, 0 }, { 0.61f, 4.5f }, { 1, 5.68f }, { 2, 7.80f }, { 3, 8.57f }, { 5, 8.94f }, { 8, 9.0f } }, 7,
		1.03f, 8.7f / 0.56f, 8.85f, 92.0f, TRUE, SV_BOOST_NONE, 0, 0, 0, 0, 0 },
};

/* (in sv_rules' order) part stick = a lower speed target - the plateau's share of the
top at a half and a three-quarter stick (the engine's throttle reads 0.31 / 0.655 there: its own dead zone); the hover
and tracked vehicles exactly 1/3 and 2/3 (top x (stick - 0.25) / 0.75: Scorpion, Wraith), the others as measured (the
Elephant's plateaus 0.43 / 0.85 were 1/3 and 2/3 of that trial's 1.35, held here of its 1.58 cap; Warthog 2.5 / 4.8 of 9.57,
Mongoose 2.05 / 3.75 of 8.28, Ghost 1.85 / 3.55 of 5.0, Chopper 2.2 / 4.35 of 6.4, Prowler 4.15 / 5.78 of 7.0 - one trial);
the flyers not measured (the throttle's own share). Reverse from rest, full stick back (seconds, wu/s backwards; the
last point the reverse top, as in sv_rules); none: the forward curve's pace (the Hornet as fast backward, the Banshee never).
How far past its cap a vehicle runs downhill at a full stick, at the lanes' -3.7 % (Warthog 9.86 / 9.57, Ghost
5.91 / 5.0; the others held within 1 %) - and nothing past the part-stick plateau (the same plateau up and down) */
struct sv_more
{
	float part[2];
	float reverse[SV_POINTS][2];
	short reverse_count;
	float downhill;
};

static struct sv_more const sv_mores[NUMBEROF(sv_rules)] =
{
	/* warthog */ { { 0.261f, 0.502f }, { { 0, 0 }, { 0.5f, 1.07f }, { 1, 2.45f }, { 2, 3.71f }, { 3, 4.79f } }, 5, 1.03f },
	/* mongoose */ { { 0.248f, 0.453f }, { { 0, 0 }, { 0.5f, 0.52f }, { 1, 1.22f }, { 2, 2.52f }, { 3, 3.07f }, { 4, 3.99f } }, 6, 1.01f },
	/* ghost */ { { 0.37f, 0.71f }, { { 0, 0 }, { 0.5f, 1.88f }, { 1, 1.97f }, { 1.28f, 2.26f }, { 2, 2.51f } }, 5, 1.18f },
	/* chopper */ { { 0.344f, 0.68f }, { { 0, 0 }, { 0.5f, 0.84f }, { 1, 1.42f }, { 2, 2.26f }, { 3, 2.59f } }, 5, 1.02f },
	/* mauler */ { { 0.593f, 0.826f }, { { 0, 0 }, { 0.5f, 1.29f }, { 1, 2.61f }, { 2, 4.43f }, { 3, 5.02f } }, 5, 1.01f },
	/* scorpion */ { { 0.3333f, 0.6667f }, { { 0, 0 }, { 0.5f, 0.39f }, { 1, 0.88f }, { 2, 1.39f }, { 3, 1.55f }, { 4.5f, 2.0f } }, 6, 1.0f },
	/* wraith */ { { 0.3333f, 0.6667f }, { { 0, 0 }, { 0.5f, 0.17f }, { 1, 0.75f }, { 2, 1.45f }, { 2.5f, 1.5f } }, 5, 1.0f },
	/* behemoth */ { { 0.272f, 0.538f }, { { 0, 0 }, { 0.5f, 0.30f }, { 1, 1.05f }, { 2, 1.35f }, { 3, 1.55f } }, 5, 1.0f },
	/* banshee */ { { 0.31f, 0.655f }, { { 0 } }, 0, 1.0f },
	/* hornet */ { { 0.31f, 0.655f }, { { 0 } }, 0, 1.0f },
};

/* (the engine's throttle at a half and a three-quarter stick: its dead zone, measured in the logs: 0.31 at 0.5) */
#define SV_THROTTLE_HALF 0.31f
#define SV_THROTTLE_THREE_QUARTER 0.655f

/* the share of the top asked at throttle T (0..1), through the measured plateaus */
static real sv_part_share(struct sv_rule const *rule, real t)
{
	struct sv_more const *more = &sv_mores[rule - sv_rules];

	t = PIN(t, 0.0f, 1.0f);
	if (t <= SV_THROTTLE_HALF)
		return more->part[0] * t / SV_THROTTLE_HALF;
	if (t <= SV_THROTTLE_THREE_QUARTER)
		return more->part[0] + (more->part[1] - more->part[0]) * (t - SV_THROTTLE_HALF) / (SV_THROTTLE_THREE_QUARTER - SV_THROTTLE_HALF);
	return more->part[1] + (1.0f - more->part[1]) * (t - SV_THROTTLE_THREE_QUARTER) / (1.0f - SV_THROTTLE_THREE_QUARTER);
}

/* the reverse curve's acceleration (wu/s per second) at backward speed V; the forward curve's when not measured */
static real sv_reverse_acceleration(struct sv_rule const *rule, real v)
{
	struct sv_more const *more = &sv_mores[rule - sv_rules];
	short k;

	if (more->reverse_count < 2)
		return -1.0f;
	for (k = 1; k < more->reverse_count; k++)
	{
		if (v < more->reverse[k][1])
			return (more->reverse[k][1] - more->reverse[k - 1][1]) / (more->reverse[k][0] - more->reverse[k - 1][0]);
	}
	return 0.0f;
}

/* (the governor keeps its hands off a vehicle tilted past this - on its side
or roof, or rolling over: it pushed an overturned Warthog to 5.97 wu/s along a river bed. The lowest tilt a vehicle was seen lying at is
the Warthog's 80 deg; 60 here so a vehicle on its way over is not shoved either - inferred) */
#define SV_UPRIGHT_UP 0.5f
/* (the turn limit only on a vehicle the right way up - within the 60 deg the governor acts in: a spin of one tumbling
from a crash or a blast is not a turn the driver asked; 0.85 let a Wraith tilted on a dune turn at 94 deg/s) */
#define SV_YAW_UPRIGHT_UP SV_UPRIGHT_UP
/* (no push up the curve on a vehicle tilted past ~30 deg, nor down a face steeper than ~27 deg - a Ghost sliding
down Valhalla's river cliff was pushed along it; the caps still hold) */
#define SV_PUSH_UP 0.85f
#define SV_PUSH_DESCENT -0.5f

/* (the grade past which no push up the curve: the measured lanes averaged +2..+6 % with dunes to ~10 % - inferred) */
#define SV_PUSH_GRADE 0.10f
/* (a speed lost to the world in a tick, wu/s: no push for SV_WALL_TICKS) */
#define SV_WALL_LOSS 0.5f
#define SV_WALL_TICKS 10

static struct
{
	long vehicle[SV_MAXIMUM_VEHICLES];
	real speed[SV_MAXIMUM_VEHICLES];        /* wu/s, the last tick's governed speed */
	long tick[SV_MAXIMUM_VEHICLES];
	long wall_until[SV_MAXIMUM_VEHICLES];   /* no push before this tick (the world stopped it) */
	long boost_since[SV_MAXIMUM_VEHICLES];  /* the tick LT went down (NONE up) */
	long trick_start[SV_MAXIMUM_VEHICLES];  /* the Banshee's trick (NONE none) */
	long trick_last[SV_MAXIMUM_VEHICLES];   /* the tick its last trick began (NONE none yet) */
	short trick[SV_MAXIMUM_VEHICLES];       /* 1 roll left, 2 roll right, 3 loop */
	real bias[SV_MAXIMUM_VEHICLES];         /* wu/s the force model adds back each tick while held at a cap */
	boolean capping[SV_MAXIMUM_VEHICLES];   /* held at a cap last tick */
	real yaw[SV_MAXIMUM_VEHICLES];          /* the forward vector's yaw after last tick's update, radians */
	long yaw_tick[SV_MAXIMUM_VEHICLES];     /* its tick (none: -1) */
	long next;
	short on;                               /* -1 not asked */
	short log;
	unsigned long generation;
} sv = { .on = -1 };

static boolean sv_on(void)
{
	if (sv.on < 0)
	{
		/* (ON by default; HALO_H3_SPEC_VEHICLES=0 off) */
		sv.on = !(getenv("HALO_H3_SPEC_VEHICLES") && !atoi(getenv("HALO_H3_SPEC_VEHICLES")));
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
	/* (the gauss and troop Warthogs drive as the Warthog; a turret of a vehicle is not the vehicle) */
	if (strstr(name, "turret") || strstr(name, "cannon") || strstr(name, "_gun"))
		return NULL;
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

/* sliding: more than 1.5 wu/s sideways - no push up the curve then (inferred: the wheeled ones slide
in a hard turn, heading / yaw 0.49-0.65; the governor held a Prowler at 7.0 forward while it slid 6 wu/s sideways and
it rolled in a test drive: up 0.02 against 0.96 with the rules off). HALO_H3_SPEC_SLIDE_PUSH=1: push anyway */
static boolean sv_sliding(struct unit_datum *vehicle, boolean aircraft)
{
	static int push = -1;
	real sx, sy, f;

	if (push < 0)
		push = getenv("HALO_H3_SPEC_SLIDE_PUSH") && atoi(getenv("HALO_H3_SPEC_SLIDE_PUSH"));
	if (push || aircraft)
		return FALSE;
	f = sqrtf(vehicle->object.forward.i * vehicle->object.forward.i + vehicle->object.forward.j * vehicle->object.forward.j);
	if (f < 0.3f)
		return FALSE;
	sx = -vehicle->object.forward.j / f;
	sy = vehicle->object.forward.i / f;
	return fabsf(vehicle->object.translational_velocity.i * sx + vehicle->object.translational_velocity.j * sy) * TICKS_PER_SECOND > 1.5f;
}

/* the heading hold's switch: HALO_H3_SPEC_HEADING_HOLD=0 off (the velocity clamp alone) */
static boolean sv_heading_hold(void)
{
	static int hold = -1;

	if (hold < 0)
		hold = !(getenv("HALO_H3_SPEC_HEADING_HOLD") && !atoi(getenv("HALO_H3_SPEC_HEADING_HOLD")));
	return hold;
}

/* (the Banshee's turn and tricks as the game's fighter control has them, h3_vehicles.c and h2_vehicle_physics.c
too; HALO_H3_FIGHTER_TAG=0: as before - a 127 deg/s cap, a trick on any half stick) */
static boolean sv_fighter_tag(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_FIGHTER_TAG") && !atoi(getenv("HALO_H3_FIGHTER_TAG")));
	return on;
}

/* the turn cap held (deg/s): the vehicle's own limit. The Warthog, Mongoose and Chopper "turn as fast as the camera
moves" (the camera's fastest swing 150 deg/s); their measured highest 0.5-s rates 144 / 174 / 180 are what
is held here. The measurements do not say whether the rates are a peak or a held turn (not yet confirmed
against the original game) */
static real sv_yaw_cap(struct sv_rule const *rule)
{
	return rule->kind == SV_BANSHEE && !sv_fighter_tag() ? 127.0f : rule->yaw_cap_degrees;
}

/* (every rule table reset on a new map and when time goes back) */
void h3_spec_vehicles_reset(void)
{
	long i;

	for (i = 0; i < SV_MAXIMUM_VEHICLES; i++)
	{
		sv.vehicle[i] = NONE;
		sv.tick[i] = -1;
		sv.yaw_tick[i] = -1;
	}
	sv.next = 0;
}

static long sv_slot(long vehicle_index, long tick)
{
	extern unsigned long halo_map_generation;
	long i;

	if (sv.generation != halo_map_generation)
	{
		sv.generation = halo_map_generation;
		h3_spec_vehicles_reset();
	}
	for (i = 0; i < SV_MAXIMUM_VEHICLES; i++)
	{
		if (sv.vehicle[i] == vehicle_index)
		{
			/* (time went back - a revert: start over) */
			if (sv.tick[i] >= tick)
				break;
			return i;
		}
	}
	if (i == SV_MAXIMUM_VEHICLES)
		i = sv.next++ % SV_MAXIMUM_VEHICLES;
	sv.vehicle[i] = vehicle_index;
	sv.speed[i] = 0.0f;
	sv.tick[i] = tick - 1;
	sv.wall_until[i] = 0;
	sv.boost_since[i] = NONE;
	sv.trick_start[i] = NONE;
	sv.trick_last[i] = NONE;
	sv.trick[i] = 0;
	sv.bias[i] = 0.0f;
	sv.capping[i] = FALSE;
	sv.yaw_tick[i] = -1;
	return i;
}

/* the driver a player's? (AI and bot drivers keep the force model) */
static struct unit_datum *sv_player_driver(struct unit_datum *vehicle)
{
	struct unit_datum *driver;

	if (vehicle->unit.driver_object_index == NONE ||
		(driver = (struct unit_datum *)object_try_and_get(vehicle->unit.driver_object_index)) == NULL)
	{
		return NULL;
	}
	return driver->unit.player_index != NONE && !mpbots_player_is_bot(driver->unit.player_index) ? driver : NULL;
}

/* the boost's speed this tick, 0 none; LT is the driver's boost: its crouch (h3 controls) or its grenade
button in the seat */
static real sv_boost(struct sv_rule const *rule, long slot, struct unit_datum *driver, real cruise, long tick)
{
	boolean held = driver && (TEST_FLAG(driver->unit.control_flags, _unit_control_crouch_modifier_bit) ||
		TEST_FLAG(driver->unit.control_flags, _unit_control_throw_grenade_bit));
	real t;

	if (rule->boost == SV_BOOST_NONE || !held)
	{
		sv.boost_since[slot] = NONE;
		return 0.0f;
	}
	if (sv.boost_since[slot] == NONE)
		sv.boost_since[slot] = tick;
	t = (real)(tick - sv.boost_since[slot]) / TICKS_PER_SECOND;
	if (rule->boost == SV_BOOST_HELD)
		return rule->boost_top;
	/* bursts: up to the peak over the rise, back to cruise over the fall, again every burst_every */
	t = (real)fmod(t, rule->burst_every);
	if (t < rule->burst_rise)
		return cruise + (rule->boost_top - cruise) * t / rule->burst_rise;
	if (t < rule->burst_rise + rule->burst_fall)
		return rule->boost_top - (rule->boost_top - cruise) * (t - rule->burst_rise) / rule->burst_fall;
	return 0.0f;
}

/* the Banshee's tricks - A + the stick sideways a barrel roll (rolled over ~1 s, level by
1.5-2 s, 11.2 wu/s at its fastest), A + the stick back a loop (inverted at 1.5 s, upright by 2.5 s, 9.3 at its
fastest); each one 1.8 s (disc data). The vehicle turned about its own axis each tick by the trick's rate (a sine
over the trick, the whole turn 360 deg) */
#define SV_TRICK_SECONDS 1.8f
/* (the loop as measured: inverted at ~1.5 s, upright by ~2.5 s - longer than the disc's 1.8: 2.8 s, its half at 1.4) */
#define SV_LOOP_SECONDS 2.8f
#define SV_TRICK_GAP_SECONDS 2.2f
static boolean sv_banshee_trick(long vehicle_index, struct unit_datum *vehicle, struct unit_datum *driver, long slot, long tick,
	real *speed)
{


	/* (the game's choice of trick, as the force model's (h2_vehicle_physics.c): A with the stick pushed far - past
	0.75 along it or 0.7 across -, back (144..216 degrees) a loop, else a roll to that side, none within 5 degrees
	of straight ahead; and none until 2.2 s after the last began (the tag's maximum trick frequency). It was any
	sideways half stick, or back, at once again: the two disagreed, one rolling the Banshee while the other held
	it level) */
	if (sv.trick_start[slot] == NONE && driver && TEST_FLAG(driver->unit.control_flags, _unit_control_jump_bit) &&
		(sv.trick_last[slot] == NONE || !sv_fighter_tag() || tick - sv.trick_last[slot] > (long)(SV_TRICK_GAP_SECONDS * TICKS_PER_SECOND + 0.5f)))
	{
		real i = vehicle->unit.throttle.i, j = vehicle->unit.throttle.j;

		sv.trick[slot] = 0;
		if (!sv_fighter_tag())
			sv.trick[slot] = j > 0.5f || j < -0.5f ? (j > 0.0f ? 1 : 2) : i < -0.5f ? 3 : 0;
		else if (fabs(i) > 0.75f || fabs(j) > 0.7f)
		{
			real direction = (real)fmod(atan2(j, i) + 4.0 * _pi, 2.0 * _pi);

			if (direction >= 2.5132742f && direction <= 3.7699113f)
				sv.trick[slot] = 3;
			else if (direction >= 0.08726646f && direction <= 6.195919f)
				sv.trick[slot] = direction <= 2.5132742f ? 1 : 2;
		}
		if (sv.trick[slot])
		{
			sv.trick_start[slot] = tick;
			sv.trick_last[slot] = tick;
			if (sv.log)
				platform_log("h3 spec vehicle %ld banshee: trick %s", tick, sv.trick[slot] == 3 ? "loop" : "roll");
		}
	}
	if (sv.trick_start[slot] == NONE)
		return FALSE;
	{
		real t = (real)(tick - sv.trick_start[slot]) / TICKS_PER_SECOND;
		real length = sv.trick[slot] == 3 ? SV_LOOP_SECONDS : SV_TRICK_SECONDS;
		real rate, angle;
		real_vector3d axis, forward = vehicle->object.forward, up = vehicle->object.up;

		if (t >= length)
		{
			sv.trick_start[slot] = NONE;
			return FALSE;
		}
		/* (the rate a sine over the trick: its integral 2 pi) */
		rate = (real)(_pi * _pi / length * sin(_pi * t / length));
		angle = rate / TICKS_PER_SECOND;
		if (sv.trick[slot] == 3)
		{
			/* loop: about the left axis, nose up */
			cross_product3d(&up, &forward, &axis);
			normalize3d(&axis);
			angle = -angle;
			*speed = 5.0f + (9.3f - 5.0f) * (real)sin(_pi * t / length);
		}
		else
		{
			axis = forward;
			if (sv.trick[slot] == 2)
				angle = -angle;
			*speed = 5.0f + (11.2f - 5.0f) * (real)sin(_pi * t / length);
		}
		{
			real c = (real)cos(angle), s = (real)sin(angle);
			real_vector3d *v[2] = { &forward, &up };
			short k;

			/* (Rodrigues: each axis turned about AXIS by ANGLE) */
			for (k = 0; k < 2; k++)
			{
				real_vector3d a = *v[k], cross;
				real dot = dot_product3d(&axis, &a);

				cross_product3d(&axis, &a, &cross);
				v[k]->i = a.i * c + cross.i * s + axis.i * dot * (1.0f - c);
				v[k]->j = a.j * c + cross.j * s + axis.j * dot * (1.0f - c);
				v[k]->k = a.k * c + cross.k * s + axis.k * dot * (1.0f - c);
			}
			normalize3d(&forward);
			normalize3d(&up);
			object_set_position(vehicle_index, NULL, &forward, &up);
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
		}
	}
	return TRUE;
}

static void sw_walls(long vehicle_index, struct object_datum *vehicle);

/* (h2_vehicle_boost.c, Halo 2's force model's boost scale) the Banshee on its force
model (cruise 5.0) boosts to 12.5 while LT is held, x2.5 (its disc peak power); 1 otherwise */
real h3_spec_vehicle_boost_scale(long vehicle_index)
{
	struct unit_datum *vehicle, *driver;
	struct sv_rule const *rule;

	if (!sv_on() || vehicle_index == NONE || !(vehicle = (struct unit_datum *)object_try_and_get(vehicle_index)) ||
		vehicle->object.type != _object_type_vehicle || !(rule = sv_rule_of(vehicle->definition_index)) || rule->kind != SV_BANSHEE ||
		!(driver = sv_player_driver(vehicle)))
	{
		return 1.0f;
	}
	/* (stalled: no boost, h3_vehicle_stall.c) */
	if (h3_vehicle_stalled(vehicle_index))
		return 1.0f;
	return TEST_FLAG(driver->unit.control_flags, _unit_control_crouch_modifier_bit) ||
		TEST_FLAG(driver->unit.control_flags, _unit_control_throw_grenade_bit) ? rule->boost_top / 5.0f : 1.0f;
}

/* (h2_vehicle_boost.c, a vehicle's boost for its effects) whether its driver holds its boost now */
boolean h3_spec_vehicle_boosting(long vehicle_index)
{
	struct unit_datum *vehicle, *driver;
	struct sv_rule const *rule;
	boolean h3vp_fighter_flying(long vehicle_index, real *boost);
	real boost;

	/* (Halo 3's fighter: its own boost's timer, a trick's boost too) */
	if (h3vp_fighter_flying(vehicle_index, &boost))
		return boost > 0.0f;
	return sv_on() && vehicle_index != NONE && (vehicle = (struct unit_datum *)object_try_and_get(vehicle_index)) != NULL &&
		vehicle->object.type == _object_type_vehicle && (rule = sv_rule_of(vehicle->definition_index)) != NULL && rule->boost != SV_BOOST_NONE &&
		(driver = sv_player_driver(vehicle)) != NULL && (TEST_FLAG(driver->unit.control_flags, _unit_control_crouch_modifier_bit) ||
		TEST_FLAG(driver->unit.control_flags, _unit_control_throw_grenade_bit));
}

/* (vehicles.c / h2_vehicle_physics.c, after the force model's update of a moving vehicle) */
void h3_spec_vehicle_govern(long vehicle_index, boolean grounded)
{
	struct unit_datum *vehicle, *driver;
	struct sv_rule const *rule;
	struct sv_more const *more;
	real_vector3d forward;
	real f, v, input, wanted, top, boost, grade, previous;
	long slot, tick;
	boolean apply = sv_on(), aircraft, pushed = FALSE, capping = FALSE;

	/* the walls at deep water's edge (on their own switch, sw_walls_on) */
	if (halo3_mode_active())
		sw_walls(vehicle_index, object_get(vehicle_index));
	/* (h2_vehphys1.inc: the Warthog, Mongoose and Ghost drive by their own tyres and engine stand-in - no
	governor, no turn cap, no heading hold; HALO_H3_VEHPHYS1=0 as before) */
	{
		boolean vehphys1_handles(long vehicle_index);

		if (vehphys1_handles(vehicle_index))
			return;
	}
	/* (h2_vehicle_physics.c h3vp_fighter: the Banshee flies by Halo 3's own fighter - its speeds, turn, tricks and
	boost are the original's: no governor; HALO_H3_FIGHTER=0 as before) */
	{
		boolean h3vp_fighter_flying(long vehicle_index, real *boost);

		if (h3vp_fighter_flying(vehicle_index, NULL))
			return;
	}
	/* (HALO_H3_SPEC_VEHICLE_LOG=1 with the rules off: the speeds logged, not held) */
	if (!apply && !(sv.log && halo3_mode_active()))
		return;
	vehicle = (struct unit_datum *)object_get(vehicle_index);
	if (!(rule = sv_rule_of(vehicle->definition_index)))
		return;
	more = &sv_mores[rule - sv_rules];
	/* (a player's driving alone; AI drivers, bots and empty vehicles keep their force model) */
	if (!(driver = sv_player_driver(vehicle)))
		return;
	tick = (long)game_time_get();
	slot = sv_slot(vehicle_index, tick);
	aircraft = rule->kind == SV_BANSHEE || rule->kind == SV_HORNET;
	/* (hands off a tilted or overturned ground vehicle - no push, no cap, no turn limit; an aircraft
	only when it lies on the ground so: the Banshee's roll and loop turn it over in the air) */
	/* (an aircraft upside down with no trick running too - an overturned Banshee was pushed along the ground at
	the released stick's cruise: never at rest, so never thrown out) */
	if (vehicle->object.up.k < SV_UPRIGHT_UP && (!aircraft || grounded || vehicle->object.up.k < 0.0f) && sv.trick_start[slot] == NONE)
	{
		v = dot_product3d(&vehicle->object.translational_velocity, &vehicle->object.forward) * TICKS_PER_SECOND;
		sv.speed[slot] = v;
		sv.tick[slot] = tick;
		sv.capping[slot] = FALSE;
		sv.bias[slot] = 0.0f;
		sv.yaw_tick[slot] = -1;
		if (sv.log)
			platform_log("h3 spec vehicle %ld %s: tilted (up %.2f): not governed", tick, rule->name, vehicle->object.up.k);
		return;
	}
	forward = vehicle->object.forward;
	if (!aircraft)
	{
		/* (ground vehicles: the speed over the ground along the heading) */
		forward.k = 0.0f;
		f = (real)sqrt(forward.i * forward.i + forward.j * forward.j);
		if (f < 0.3f)
			return;
		grade = vehicle->object.forward.k / f;
		forward.i /= f;
		forward.j /= f;
	}
	else
	{
		/* (aircraft along the nose) */
		normalize3d(&forward);
		grade = 0.0f;
	}
	v = dot_product3d(&vehicle->object.translational_velocity, &forward) * TICKS_PER_SECOND;
	{
		/* (stalled, h3_vehicle_stall.c: no stick, no boost, no push - on the ground its speed comes down at its measured
		rate from what it was given last tick; an aircraft is left to fall) */
		real slowing;

		if (h3_vehicle_stall_slowing(vehicle_index, &slowing))
		{
			if (apply && !aircraft && grounded && slowing > 0.0f)
			{
				/* (the last tick's speed where it gained some since; where the rate is the whole of its slowing, also
				where its own coasting took some, but not what a wall took) */
				boolean kept = sv.tick[slot] == tick - 1 && (fabs(sv.speed[slot]) < fabs(v) ||
					(h3_vehicle_stall_slowing_whole(vehicle_index) && fabs(v) > fabs(sv.speed[slot]) - SV_WALL_LOSS));
				real from = kept ? sv.speed[slot] : v;
				real to = from > 0.0f ? MAX(from - slowing / TICKS_PER_SECOND, 0.0f) : MIN(from + slowing / TICKS_PER_SECOND, 0.0f);

				vehicle->object.translational_velocity.i += forward.i * (to - v) / TICKS_PER_SECOND;
				vehicle->object.translational_velocity.j += forward.j * (to - v) / TICKS_PER_SECOND;
				v = to;
			}
			sv.speed[slot] = v;
			sv.tick[slot] = tick;
			sv.capping[slot] = FALSE;
			sv.bias[slot] = 0.0f;
			sv.yaw_tick[slot] = -1;
			if (sv.log)
				platform_log("h3 spec vehicle %ld %s: stalled: %.2f", tick, rule->name, v);
			return;
		}
	}
	/* (the world took speed from it - a wall, a rock, another vehicle: no push for a while) */
	if (sv.tick[slot] == tick - 1 && fabs(sv.speed[slot]) > 0.5f && fabs(v) < fabs(sv.speed[slot]) - SV_WALL_LOSS)
		sv.wall_until[slot] = tick + SV_WALL_TICKS;
	/* (the curve runs on from the speed it gave last tick - the force model's own drag and the ground's friction in
	between are not the original game's -, unless the world stopped it) */
	previous = sv.tick[slot] == tick - 1 && tick >= sv.wall_until[slot] ? sv.speed[slot] : v;
	input = vehicle->unit.throttle.i;
	top = sv_top(rule);
	boost = sv_boost(rule, slot, driver, top, tick);
	wanted = v;
	if (rule->kind == SV_BANSHEE && grounded && input < -0.1f && boost <= 0.0f && v < 1.0f)
	{
		/* (parked on the ground with the stick back: it does not back away - measured: "never reverses" - its force model
		backed at 5. Released, it lifts off and cruises at 3.65 like the released stick in flight, as measured;
		it does not stay parked) */
		if (v < 0.0f)
			wanted = 0.0f, capping = TRUE;
	}
	else if (rule->kind == SV_BANSHEE)
	{
		/* cruise 4.84 with the stick, 0.75 x 5.0 without, slowed by the stick back but never backwards;
		LT 12.5 (reached in ~0.6 s); the tricks */
		/* (the released stick 3.65: the parked lift-off; 3.7 in flight) */
		real cruise = input > 0.1f ? 4.84f * MIN(input / 0.9f, 1.0f) + 3.7f * (1.0f - MIN(input / 0.9f, 1.0f)) :
			input < -0.1f ? 3.7f - (3.7f - 2.8f) * MIN(-input, 1.0f) : 3.65f;
		real rate = boost > 0.0f ? (12.5f - 4.84f) / rule->boost_rise : 6.0f;
		real goal = boost > 0.0f ? boost : cruise;
		real trick_speed;

		if (sv_banshee_trick(vehicle_index, vehicle, driver, slot, tick, &trick_speed))
			goal = trick_speed, rate = 30.0f;
		wanted = v < goal ? MIN(goal, MAX(v, 0.0f) + rate / TICKS_PER_SECOND) : MAX(goal, v - rate / TICKS_PER_SECOND);
		pushed = TRUE;
	}
	else if (input > 0.1f)
	{
		/* (the stick asks the measured plateau's share of the top; a boost its own) */
		real share = sv_part_share(rule, input);
		real asked = boost > 0.0f ? MIN(input, 1.0f) * MAX(boost, top) : share * top;
		real cap = asked;

		/* (at a full stick on a descent the measured excess, growing to the lanes' -3.7 %; none at part stick and
		none past it - nothing is capped downhill) */
		if (input > 0.95f && boost <= 0.0f && grade < 0.0f)
			cap = asked * (1.0f + (more->downhill - 1.0f) * MIN(-grade / 0.037f, 1.0f));
		/* (a brake only on the ground - an airborne Prowler's backward speed was zeroed off a ledge) */
		/* (no brake on a vehicle tilted past ~30 deg - the brake
		moved a Ghost at up 0.5-0.85 on a steep face) */
		if (previous < -0.05f && (grounded || rule->kind == SV_HORNET) && (aircraft || vehicle->object.up.k > SV_PUSH_UP))
			wanted = MIN(previous + rule->brake / TICKS_PER_SECOND, 0.0f), pushed = TRUE;
		else if (previous < -0.05f)
		{
		}
		else
		{
			real a = rule->kind == SV_HOVER_LINEAR ? 2.0f : sv_acceleration(rule, MAX(previous, 0.0f));
			real upper;

			/* (a boost rises to its speed as measured: the held Ghost 90 % in 0.9 s; the bursts their own) */
			if (boost > top)
				a = rule->boost == SV_BOOST_HELD ? (boost - top) / MAX(rule->boost_rise, 0.1f) * 1.5f : 30.0f * 4.0f;
			upper = MIN(MAX(previous, 0.0f) + a / TICKS_PER_SECOND, asked);
			if (v > cap)
			{
				/* above what is asked: back down to it at the coast rate (after a boost, the stick eased off) and held
				there from the speed it was given last tick - the force model's own throttle is not the stick's; the
				tanks' exact caps at their brake rate */
				if (rule->exact_cap && boost <= 0.0f && v > top)
					wanted = MAX(top, MIN(v, previous) - rule->brake / TICKS_PER_SECOND);
				else
					wanted = MAX(cap, MIN(v, previous) - MAX(rule->coast, 2.0f) / TICKS_PER_SECOND);
				capping = TRUE;
			}
			else if (v < upper && (grounded || rule->kind == SV_HORNET) && grade < SV_PUSH_GRADE && grade > SV_PUSH_DESCENT &&
				(aircraft || vehicle->object.up.k > SV_PUSH_UP) && tick >= sv.wall_until[slot] && !sv_sliding(vehicle, aircraft))
			{
				wanted = upper, pushed = TRUE;
			}
			else if (v > upper && grade > -0.02f)
			{
				/* (never faster than the measured curve on the level or uphill: the force model's own pace is not the
				original game's - the Hornet's reached 7.6 at 1 s against 5.68) */
				wanted = upper;
			}
		}
	}
	else if (input < -0.1f && rule->reverse_top > 0.0f)
	{
		real asked = MIN(-input, 1.0f) * rule->reverse_top;

		if (previous > 0.05f && (grounded || rule->kind == SV_HORNET) && (aircraft || vehicle->object.up.k > SV_PUSH_UP))
			wanted = MAX(previous - rule->brake / TICKS_PER_SECOND, 0.0f), pushed = TRUE;
		else if (previous > 0.05f)
		{
		}
		else
		{
			/* (the measured reverse curve from rest; the Wraith its 2.0 a second before; the Hornet the
			forward curve's pace) */
			real a = sv_reverse_acceleration(rule, MAX(-previous, 0.0f));
			real lower;

			if (a < 0.0f)
				a = rule->kind == SV_HOVER_LINEAR ? 2.0f : sv_acceleration(rule, MAX(-previous, 0.0f));
			lower = MAX(MIN(previous, 0.0f) - a / TICKS_PER_SECOND, -asked);
			if (v < -asked)
			{
				/* (the Chopper backed at 6.7 against 2.59 - the force model's reverse outran the coast
				rate the cap came back at; now held from the speed it was given last tick) */
				wanted = rule->exact_cap ? -asked : MIN(-asked, MAX(v, previous) + MAX(rule->coast, 2.0f) / TICKS_PER_SECOND);
				capping = TRUE;
			}
			else if (v > lower && (grounded || rule->kind == SV_HORNET) && grade > -SV_PUSH_GRADE && grade < -SV_PUSH_DESCENT &&
				(aircraft || vehicle->object.up.k > SV_PUSH_UP) && tick >= sv.wall_until[slot])
			{
				wanted = lower, pushed = TRUE;
			}
			else if (v < lower && grade < 0.02f)
				wanted = lower;
		}
	}
	else if (rule->coast > 0.0f && (grounded || rule->kind == SV_HORNET) && !(fabs(previous) < 0.25f && fabs(v) < 0.5f))
	{
		/* (a vehicle at rest - under the measured "to < 0.25" - is left to its own friction: holding a parked
		Mongoose at 0 against a slope every update popped it up and over in a test drive: up -0.11 against 0.85 with
		the rules off) */
		/* coasting, stick released: the measured rate (the Hornet eases out: x exp(-rate t)) */
		if (rule->kind == SV_HORNET)
			wanted = previous * (real)exp(-rule->coast / TICKS_PER_SECOND);
		else if (previous > 0.0f)
			wanted = MAX(previous - rule->coast / TICKS_PER_SECOND, 0.0f);
		else
			wanted = MIN(previous + rule->coast / TICKS_PER_SECOND, 0.0f);
		/* (never kept going against what stopped it) */
		if (tick < sv.wall_until[slot] && fabs(wanted) > fabs(v))
			wanted = v;
	}
	if (!apply)
		wanted = v, capping = FALSE;
	{
		/* (a cap written to the velocity did not hold - Hornet 9.32 against 9.00, Elephant 1.82 against
		1.58: the force model adds its own push back each tick. While held at a cap, what it adds back between two ticks
		is learned and given less: the speed written is the cap less that bias) */
		real written = wanted;

		if (capping && sv.capping[slot] && sv.tick[slot] == tick - 1)
		{
			real added = fabs(v) - fabs(sv.speed[slot]);

			sv.bias[slot] = PIN(sv.bias[slot] + 0.5f * added, 0.0f, 1.5f);
		}
		else if (!capping)
			sv.bias[slot] = 0.0f;
		if (capping)
			written = wanted > 0.0f ? MAX(wanted - sv.bias[slot], 0.0f) : MIN(wanted + sv.bias[slot], 0.0f);
		if (written != v)
		{
			real change = (written - v) / TICKS_PER_SECOND;
			boolean h2_jolt_hull_of(long object_index);

			if (h2_jolt_hull_of(vehicle_index))
			{
				/* (a vehicle on a rigid hull, Halo 2's force model - the Banshee: its body's velocity is the hull's, so
				the change given to the hull as an acceleration over the next step) */
				void h2_jolt_hull_push(long vehicle_index, real_vector3d const *acceleration, real_vector3d const *turning);
				real_vector3d acceleration, none = { 0.0f, 0.0f, 0.0f };

				scale_vector3d(&forward, (written - v) * TICKS_PER_SECOND, &acceleration);
				h2_jolt_hull_push(vehicle_index, &acceleration, &none);
			}
			else
			{
				vehicle->object.translational_velocity.i += forward.i * change;
				vehicle->object.translational_velocity.j += forward.j * change;
				vehicle->object.translational_velocity.k += forward.k * change;
			}
		}
	}
	sv.speed[slot] = wanted;
	sv.tick[slot] = tick;
	sv.capping[slot] = capping;
	/* the vehicle's own turn limit, while it is driven (not a spin from a blast: only a
	turn the driver's stick or camera asks, i.e. while the stick is pushed; and only upright, on the ground or
	flying - not a vehicle tumbling) */
	if (apply && sv_yaw_cap(rule) > 0.0f && (fabs(input) > 0.1f || fabs(vehicle->unit.throttle.j) > 0.1f) &&
		vehicle->object.up.k > SV_YAW_UPRIGHT_UP && (grounded || aircraft))
	{
		real cap = sv_yaw_cap(rule) * 0.017453292f / TICKS_PER_SECOND;

		if (vehicle->object.angular_velocity.k > cap)
			vehicle->object.angular_velocity.k = cap;
		else if (vehicle->object.angular_velocity.k < -cap)
			vehicle->object.angular_velocity.k = -cap;
		/* (the velocity clamp after the step did not hold - upright
		0.5 s windows 3-24 % over the caps, the Elephant 26 against 11. As the Halo 2 vehicles do: the yaw's own change
		this update (the forward vector's yaw, not the heading of travel) held to the cap by turning the step's
		result back about the vertical, from the yaw this table kept last update. HALO_H3_SPEC_HEADING_HOLD=0: the clamp
		alone) */
		if (sv_heading_hold() && sv.yaw_tick[slot] == tick - 1)
		{
			real yaw = atan2f(vehicle->object.forward.j, vehicle->object.forward.i);
			real delta = yaw - sv.yaw[slot], excess;

			while (delta > 3.14159265f)
				delta -= 6.2831853f;
			while (delta < -3.14159265f)
				delta += 6.2831853f;
			excess = delta > cap ? delta - cap : delta < -cap ? delta + cap : 0.0f;
			if (excess != 0.0f)
			{
				real_vector3d const z = { 0.0f, 0.0f, 1.0f };
				real sine_value = sinf(-excess), cosine_value = cosf(-excess);

				rotate_vector_about_axis(&vehicle->object.forward, &z, sine_value, cosine_value);
				rotate_vector_about_axis(&vehicle->object.up, &z, sine_value, cosine_value);
				normalize3d(&vehicle->object.forward);
				normalize3d(&vehicle->object.up);
				/* (its motion turned with it, so the hold does not make it slide sideways: turning the body alone back
				under a Prowler sliding in a hard turn rolled it in a test drive: up 0.02, rules off 0.96) */
				rotate_vector_about_axis(&vehicle->object.translational_velocity, &z, sine_value, cosine_value);
				if (sv.log)
					platform_log("h3 spec vehicle %ld %s: yaw %.1f deg/s held to %.1f", tick, rule->name, delta * TICKS_PER_SECOND * 57.29578f,
						sv_yaw_cap(rule));
			}
		}
	}
	/* (the yaw after this update, held or not: the next update's change is read from it) */
	sv.yaw[slot] = atan2f(vehicle->object.forward.j, vehicle->object.forward.i);
	sv.yaw_tick[slot] = tick;
	if (sv.log)
	{
		/* (its speed to its left, level: a strafe's) */
		real_vector3d left;

		cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
		platform_log("h3 spec vehicle %ld %s: input %.2f %.2f boost %.2f ground %d grade %.3f speed %.3f -> %.3f%s%s%s yaw %.1f deg/s up %.2f left %.2f",
			tick, rule->name, input, vehicle->unit.throttle.j, boost, (int)grounded, grade, v, wanted, pushed ? " pushed" : "",
			capping ? " held" : "", tick < sv.wall_until[slot] ? " (stopped by the world)" : "",
			vehicle->object.angular_velocity.k * TICKS_PER_SECOND * 57.29578f, vehicle->object.up.k,
			dot_product3d(&vehicle->object.translational_velocity, &left) * TICKS_PER_SECOND);
	}
}

/* ---------- vehicle damage (as measured in the Xbox 360 game under Xenia)

A vehicle's body in points (no shield); the Elephant takes nothing.
A direct hit's points by the weapon: bullets, needles and spikes x0.25
of the Spartan value on the armour (the Scorpion's armour 0), the battle
rifle x0.5, the plasma pistol bolt x0.1 (the overcharged one, EMP, x0.001 on
every vehicle: 0.4 of its 400), the shotgun pellet ~x0.5, the
sniper rifle 20, the Spartan laser 114 a beam update (57 on the tanks), a
rocket's direct hit 440 (350 on the Chopper, Banshee, Hornet; the Mongoose
dies), a brute shot grenade's 73 (18.25 on the tanks). Applied to the
body's share of a direct hit (not a blast: the blast values are built on the
falloff, not here - not yet handled). The Mongoose's full-value parts
(region names not measured) are taken as armour. HALO_H3_SPEC_VEHICLE_DAMAGE=0: off. */

/* a damage effect's side effect "emp" (Halo 3's number is this engine's) */
#define SD_SIDE_EFFECT_EMP 3

struct sd_vehicle
{
	char const *name;
	float vitality;
	boolean tank;
	float rocket;
};

static struct sd_vehicle const sd_vehicles[] =
{
	{ "warthog", 500.0f, FALSE, 440.0f }, { "mongoose", 200.0f, FALSE, 200.0f }, { "ghost", 400.0f, FALSE, 440.0f },
	{ "chopper", 350.0f, FALSE, 350.0f }, { "mauler", 450.0f, FALSE, 440.0f }, { "scorpion", 750.0f, TRUE, 440.0f },
	{ "wraith", 750.0f, TRUE, 440.0f }, { "behemoth", 0.0f, TRUE, 0.0f }, { "banshee", 350.0f, FALSE, 350.0f },
	{ "hornet", 350.0f, FALSE, 350.0f },
};

/* the turrets somebody mounts, by the end of their tags' names (a vehicle's own gun is not one) */
static struct sd_vehicle const sd_turrets[] =
{
	{ "\\machinegun_turret", 175.0f, FALSE, 440.0f }, { "\\plasma_cannon", 175.0f, FALSE, 440.0f }, { "\\shade", 250.0f, FALSE, 440.0f },
};

static struct sd_vehicle const *sd_turret_of(char const *name)
{
	size_t length = strlen(name), end;
	long i;

	for (i = 0; i < (long)NUMBEROF(sd_turrets); i++)
	{
		end = strlen(sd_turrets[i].name);
		if (length >= end && !strcmp(name + length - end, sd_turrets[i].name))
			return &sd_turrets[i];
	}
	return NULL;
}

static struct sd_vehicle const *sd_vehicle_of(long object_index)
{
	struct object_datum *object = object_try_and_get(object_index);
	char const *name;
	long i;

	if (!object || object->object.type != _object_type_vehicle || !(name = tag_get_name(object->definition_index)))
		return NULL;
	if (sd_turret_of(name))
		return sd_turret_of(name);
	if (strstr(name, "turret") || strstr(name, "cannon"))
		return NULL;
	for (i = 0; i < (long)NUMBEROF(sd_vehicles); i++)
	{
		if (strstr(name, sd_vehicles[i].name))
			return &sd_vehicles[i];
	}
	return NULL;
}

/* (damage.c, a blast about to be dealt to an object) whether the blast's centre is on the vehicle: within the spike
zone of its collision surface, found by a ray from just outside the centre toward the middle of the vehicle. A turret
or other part riding on the vehicle counts as its surface. Kept until the blast's damage on that object is done */
#define SD_BLAST_SPIKE_RADIUS 0.15f
#define SD_BLAST_RAY_BACK 0.3f

static struct
{
	long object_index;
	boolean direct;
} sd_blast = { NONE, FALSE };

/* a broken mounted turret seats nobody and gives no gun. HALO_H3_TURRET_BREAK=0: as before */
static boolean sd_turret_break_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_TURRET_BREAK") && !atoi(getenv("HALO_H3_TURRET_BREAK")));
	return on;
}

static struct sd_vehicle const *sd_turret_object(long object_index)
{
	struct object_datum *object = object_index != NONE ? object_try_and_get(object_index) : NULL;
	char const *name;

	return object && object->object.type == _object_type_vehicle && (name = tag_get_name(object->definition_index)) != NULL ?
		sd_turret_of(name) : NULL;
}

void h3_spec_vehicle_blast_begin(long object_index, real_point3d const *epicenter)
{
	struct object_datum *object;
	struct collision_result collision;
	real_vector3d toward, ray;
	real_point3d start;
	real length;

	sd_blast.object_index = NONE;
	sd_blast.direct = FALSE;
	if (!h3_spec_rules() || !sd_vehicle_of(object_index))
		return;
	object = object_get(object_index);
	vector_from_points3d(epicenter, &object->object.bounding_sphere_center, &toward);
	length = normalize3d(&toward);
	sd_blast.object_index = object_index;
	if (length < 0.01f)
	{
		sd_blast.direct = TRUE;
		return;
	}
	start.x = epicenter->x - toward.i * SD_BLAST_RAY_BACK;
	start.y = epicenter->y - toward.j * SD_BLAST_RAY_BACK;
	start.z = epicenter->z - toward.k * SD_BLAST_RAY_BACK;
	ray.i = toward.i * (length + SD_BLAST_RAY_BACK);
	ray.j = toward.j * (length + SD_BLAST_RAY_BACK);
	ray.k = toward.k * (length + SD_BLAST_RAY_BACK);
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
		FLAG(_collision_test_objects_vehicles_bit), &start, &ray, NONE, &collision) && collision.object_index != NONE)
	{
		long hit = collision.object_index;
		struct object_datum *part;

		while (hit != object_index && hit != NONE && (part = object_try_and_get(hit)) != NULL)
			hit = part->object.parent_object_index;
		if (hit == object_index)
		{
			real_vector3d to_hit;

			vector_from_points3d(&start, &collision.point, &to_hit);
			sd_blast.direct = magnitude3d(&to_hit) - SD_BLAST_RAY_BACK <= SD_BLAST_SPIKE_RADIUS;
		}
	}
}

void h3_spec_vehicle_blast_end(void)
{
	sd_blast.object_index = NONE;
	sd_blast.direct = FALSE;
}

/* (units.c, a unit asking for a seat) a broken mounted turret seats nobody: the machine gun and the plasma cannon are
gone, the Shade's wreck has no seat left */
boolean h3_spec_turret_refuses_seat(long target_unit_index)
{
	return h3_spec_rules() && sd_turret_break_on() && sd_turret_object(target_unit_index) &&
		TEST_FLAG(object_get(target_unit_index)->object.damage_flags, _object_dead_bit);
}

/* (damage.c object_damage_body, after the materials) the body fraction a direct hit takes; DAMAGE the engine's; ENGINE_SCALE
what the engine scaled the hit by before the materials (friendly-fire resistance, the difficulty, the
vitality's difficulty scale, "only hurt while occupied" - the measured points are an unscaled multiplayer hit's) */
real h3_spec_vehicle_body_damage(long object_index, long damage_definition_index, boolean area, real spartan_points, real damage,
	real engine_scale)
{
	static int off = -1;
	struct sd_vehicle const *v;
	char const *name;
	real points;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_VEHICLE_DAMAGE") && !atoi(getenv("HALO_H3_SPEC_VEHICLE_DAMAGE"));
	if (off || !h3_spec_rules() || !(v = sd_vehicle_of(object_index)))
		return damage;
	/* (the log's setting is read with the vehicles' rules') */
	(void)sv_on();
	if (v->vitality <= 0.0f)
		return 0.0f;
	/* (an empty vehicle is nobody's teammate: this engine counts a hit on an unoccupied one as friendly - x0.9 on a parked
	Warthog, where the original game took the full 1.875 - so the engine's scale is kept only while someone sits in it, unless
	it is 0: "only hurt while occupied") */
	{
		struct unit_datum *unit = (struct unit_datum *)object_get(object_index);

		if (unit->unit.driver_object_index == NONE && engine_scale > 0.0f)
		{
			long child;
			boolean ridden = FALSE;

			for (child = unit->object.first_child_object_index; child != NONE && !ridden; child = object_get(child)->object.next_object_index)
				ridden = object_get(child)->object.type == _object_type_biped;
			if (!ridden)
				engine_scale = 1.0f;
		}
	}
	/* (the laser beam is area damage - h3_spec_weapons.c; 114 an update on every vehicle:
	measured "114 per beam update on Warthog/Mongoose/Chopper/Prowler/Banshee, 57 on Scorpion/Wraith") */
	{
		boolean h3_spec_round9(void);
		char const *beam = damage_definition_index != NONE ? tag_get_name(damage_definition_index) : NULL;

		if (area && beam && strstr(beam, "h3_spartan_laser") && strstr(beam, "detonation") && h3_spec_round9())
		{
			/* (114 an update on every vehicle measured - the Scorpion and Wraith as two hits of 57) */
			points = 114.0f;
			(void)spartan_points;
			if (sv.log || getenv("HALO_H3_SPEC_LOG"))
				platform_log("h3 spec vehicle damage %ld: %s hit by the laser's beam: %.2f points of %.0f (beam %.1f)", (long)game_time_get(),
					v->name, points, v->vitality, spartan_points);
			return points / v->vitality * engine_scale;
		}
	}
	/* (a blast: the explosion's own value in points at the vehicle's distance, of the vehicle's Halo 3 body - a rocket's 240,
	a frag's 160, a plasma grenade's 240 where it reaches fully. The tanks take a quarter of the hand grenades', the brute
	shot's and the Gauss round's. A rocket that bursts on the vehicle itself is its direct hit: 440, or the vehicle's whole
	body where that is less. Before, a blast took its share of the stand-in's body instead: a rocket did 96 of the stand-in
	tank's 10000. HALO_H3_VEHICLE_BLAST_POINTS=0: as before) */
	if (area)
	{
		static int blast_off = -1;

		if (blast_off < 0)
			blast_off = getenv("HALO_H3_VEHICLE_BLAST_POINTS") && !atoi(getenv("HALO_H3_VEHICLE_BLAST_POINTS"));
		if (blast_off || damage_definition_index == NONE || !(name = tag_get_name(damage_definition_index)) || spartan_points <= 0.0f)
			return damage;
		points = spartan_points;
		if (v->tank && (strstr(name, "frag grenade") || strstr(name, "plasma grenade") || strstr(name, "h3_brute_shot") || strstr(name, "gauss")))
			points *= 0.25f;
		if (sd_blast.direct && sd_blast.object_index == object_index && strstr(name, "h3_rocket_launcher"))
			points = v->rocket;
		if (sv.log || getenv("HALO_H3_SPEC_LOG"))
			platform_log("h3 spec vehicle damage %ld: %s in the blast of %s: %.2f points of %.0f%s (the blast's %.2f; the engine's %.4f of its body)",
				(long)game_time_get(), v->name, name, points, v->vitality, sd_blast.direct && sd_blast.object_index == object_index ?
				", burst on it" : "", spartan_points, damage);
		return points / v->vitality * engine_scale;
	}
	if (damage_definition_index == NONE || !(name = tag_get_name(damage_definition_index)))
		return damage;
	if (strstr(name, "h3_spartan_laser"))
		points = v->tank ? spartan_points : 2.0f * spartan_points;
	else if (strstr(name, "h3_rocket_launcher"))
		points = v->rocket;
	else if (strstr(name, "h3_brute_shot"))
		points = v->tank ? 18.25f : 73.0f;
	else if (strstr(name, "h3_sniper_rifle"))
		points = v->tank && !strcmp(v->name, "scorpion") ? 0.0f : 20.0f;
	else if (strstr(name, "h3_battle_rifle"))
		points = !strcmp(v->name, "scorpion") ? 0.0f : 0.5f * spartan_points;
	else if (((struct damage_effect_definition *)tag_get(DAMAGE_EFFECT_DEFINITION_TAG, damage_definition_index))->damage.side_effect ==
		SD_SIDE_EFFECT_EMP)
	{
		/* (the overcharged plasma pistol bolt: 400 points, of which a vehicle's armor lets through a thousandth) */
		points = 0.001f * spartan_points;
	}
	else if (strstr(name, "h3_plasma_pistol") || strstr(name, "h3_needler"))
		points = !strcmp(v->name, "scorpion") ? 0.0f : 0.1f * spartan_points;
	else if (strstr(name, "h3_shotgun"))
		points = !strcmp(v->name, "scorpion") ? 0.0f : 0.5f * spartan_points;
	else if (strstr(name, "h3_assault_rifle") || strstr(name, "h3_smg") || strstr(name, "h3_magnum") || strstr(name, "h3_spike_rifle"))
		points = !strcmp(v->name, "scorpion") ? 0.0f : 0.25f * spartan_points;
	else
		return damage;
	if (sv.log)
		platform_log("h3 spec vehicle damage %ld: %s hit by %s: %.2f points of %.0f (Spartan value %.2f; the engine's %.4f of its body)",
			(long)game_time_get(), v->name, name, points, v->vitality, spartan_points, damage);
	return points / v->vitality * engine_scale;
}

/* (damage.c, a direct hit on a vehicle, for its riders) a mounted turret's: the machine gun's and the plasma cannon's
gunner takes the whole hit too - the gun in front of him is no cover -, the Shade's none of it. TRUE: a mounted turret,
its rider seen to here */
boolean h3_spec_turret_rider_hit(struct damage_data *damage, long vehicle_index)
{
	struct object_datum *vehicle = object_try_and_get(vehicle_index);
	char const *name = vehicle ? tag_get_name(vehicle->definition_index) : NULL;
	struct sd_vehicle const *v = name && h3_spec_rules() ? sd_turret_of(name) : NULL;
	long child, next;

	if (!v)
		return FALSE;
	damage->multiplier = 1.0f;
	for (child = vehicle->object.first_child_object_index; child != NONE && !strstr(v->name, "shade"); child = next)
	{
		next = object_get(child)->object.next_object_index;
		if (object_get(child)->object.type == _object_type_biped)
			object_cause_damage(damage, child, NONE, NONE, NONE, NULL);
	}
	return TRUE;
}

/* (units.c, a vehicle destroyed) spec h3/vehicles.md V2-H5: whether its riders die with it (Warthog, Ghost,
Prowler, Scorpion, Wraith, Hornet, Elephant) or are thrown out alive (Chopper, Banshee); -1 not a rule's */
int h3_spec_vehicle_riders_die(long vehicle_index)
{
	struct sd_vehicle const *v;

	if (!h3_spec_rules() || !(v = sd_vehicle_of(vehicle_index)))
		return -1;
	if (!strcmp(v->name, "chopper") || !strcmp(v->name, "banshee"))
		return 0;
	if (!strcmp(v->name, "mongoose"))
		return -1;
	/* (a mounted turret: its gunner dies of what broke it, or gets off) */
	if (v->name[0] == '\\')
		return 0;
	return 1;
}

/* (units.c unit_died, a vehicle) its riders killed in the same update whatever their health (thrown out dead)
or thrown out alive */
void h3_spec_vehicle_died(long vehicle_index)
{
	int die = h3_spec_vehicle_riders_die(vehicle_index);
	struct sd_vehicle const *v = sd_vehicle_of(vehicle_index);
	struct object_iterator iterator;
	struct object_datum *object;
	long riders[16], count = 0, i;

	if (die < 0 || !v)
		return;
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL && count < 16)
	{
		if (object->object.parent_object_index == vehicle_index && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			riders[count++] = iterator.index;
	}
	for (i = 0; i < count; i++)
	{
		void unit_exit_seat_end(long unit_index);
		void unit_kill(long unit_index);

		if (die)
		{
			/* (unit_kill throws the body out of its seat: unit_died) */
			if (!cheat.deathless_player || ((struct unit_datum *)object_get(riders[i]))->unit.player_index == NONE)
				unit_kill(riders[i]);
		}
		else
			unit_exit_seat_end(riders[i]);
		if (sv.log)
			platform_log("h3 spec vehicle %ld: %s destroyed: rider %08lx %s", (long)game_time_get(), tag_get_name(object_get(vehicle_index)->definition_index),
				(unsigned long)riders[i], die ? "killed" : "thrown out alive");
	}
	/* (the machine gun and the plasma cannon go when they break: nothing is left standing, seen or run into, until the
	level puts another there. The Shade's wreck stays) */
	if (v->name[0] == '\\' && strcmp(v->name, "\\shade"))
	{
		object_set_visibility(vehicle_index, FALSE);
		SET_FLAG(object_get(vehicle_index)->object.flags, _object_no_collisions_bit, TRUE);
	}
}

/* (physics.c, a vehicle running a biped down) the first contact does k x (speed - v0)
points to the biped, shield first then body (a direct hit of the game's vehicle collision damage, its amount set to
those points); none below v0 (V2-K2). The Wraith's k from its one point with the others' v0 (INFERRED), the Prowler's
from its lethal speed 4.53 (INFERRED), the Elephant's from its one point.
TRUE: handled here. An earlier build had it OFF by default - no run reached it
and the stock damage was taken to kill at the same speeds. It does not at the low ones: the stock rule does its whole
(lethal) damage from 1 wu/s of closing speed, where V2-K1 gives 4 points and kills from ~4 wu/s - an empty Banshee
settling on the player who had just left it killed him (Valhalla, the sweep's Banshee #1; "gp vehdrop" repeats it).
mp-gaps: ON by default, HALO_H3_SPEC_SPLATTER=0 the stock rule. The flyers (Banshee, Hornet) are not measured: the
light vehicles' mean, k 40 and v0 0.90, stands in for them (INFERRED, Q-MPG-2). The first contact alone does the
formula's points (a pair struck again within SP_LATCH_TICKS takes nothing: before, a contact every tick did the
points every tick). The pairs struck are the game's: a new level, a game state load or time going back (a revert, a
film's game started over) forgets them, as the other tables keyed by object index here are forgotten. Kept for the
process, a pair struck at a tick held its next game - or the same game played again to that tick - from taking the
same contact: the hit was dealt in one run of the game and not in the next */
#define SP_LATCH_TICKS 15
enum { SP_LATCHES = 8 };

static struct
{
	struct { long vehicle, biped, tick; } pair[SP_LATCHES];
	long next, last_tick;
	unsigned long generation, epoch;
} sp_latch = { .last_tick = -1, .generation = ~0UL };

/* (each tick, h3_spec_vehicles_update, and each contact) the pairs struck forgotten on a new level, a game state load
or time going back */
static void sp_latch_check(void)
{
	extern unsigned long halo_map_generation;
	long tick = (long)game_time_get(), k;

	if (sp_latch.generation != halo_map_generation || sp_latch.epoch != h3_spec_load_epoch() || tick < sp_latch.last_tick)
	{
		for (k = 0; k < SP_LATCHES; k++)
			sp_latch.pair[k].vehicle = sp_latch.pair[k].biped = NONE;
		sp_latch.next = 0;
		sp_latch.generation = halo_map_generation;
		sp_latch.epoch = h3_spec_load_epoch();
	}
	sp_latch.last_tick = tick;
}

boolean h3_spec_splatter(long vehicle_index, long biped_index, long effect_index)
{
	static struct { char const *name; float k, v0; } const ks[] =
	{
		{ "warthog", 40.5f, 0.90f }, { "mongoose", 32.8f, 1.34f }, { "ghost", 35.2f, 0.93f }, { "chopper", 39.6f, 0.86f },
		{ "scorpion", 41.3f, 0.94f }, { "wraith", 40.4f, 0.90f }, { "mauler", 40.6f, 1.70f }, { "behemoth", 34.8f, 0.90f },
		{ "banshee", 40.0f, 0.90f }, { "hornet", 40.0f, 0.90f },
	};
	static int off = -1;
	struct object_datum *vehicle = object_try_and_get(vehicle_index), *biped = object_try_and_get(biped_index);
	struct damage_definition const *definition;
	real_vector3d closing;
	real speed, points;
	char const *name;
	long i;

	long tick = (long)game_time_get(), k;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_SPLATTER") && !atoi(getenv("HALO_H3_SPEC_SPLATTER"));
	if (off || !h3_spec_rules() || !vehicle || !biped || effect_index == NONE || !(name = tag_get_name(vehicle->definition_index)))
		return FALSE;
	for (i = 0; i < (long)NUMBEROF(ks) && !strstr(name, ks[i].name); i++)
		;
	if (i == (long)NUMBEROF(ks))
		return FALSE;
	sp_latch_check();
	for (k = 0; k < SP_LATCHES; k++)
	{
		if (sp_latch.pair[k].vehicle == vehicle_index && sp_latch.pair[k].biped == biped_index && tick >= sp_latch.pair[k].tick &&
			tick - sp_latch.pair[k].tick <= SP_LATCH_TICKS)
		{
			return TRUE;
		}
	}
	k = sp_latch.next++ % SP_LATCHES;
	sp_latch.pair[k].vehicle = vehicle_index;
	sp_latch.pair[k].biped = biped_index;
	sp_latch.pair[k].tick = tick;
	closing.i = vehicle->object.translational_velocity.i - biped->object.translational_velocity.i;
	closing.j = vehicle->object.translational_velocity.j - biped->object.translational_velocity.j;
	closing.k = vehicle->object.translational_velocity.k - biped->object.translational_velocity.k;
	speed = magnitude3d(&closing) * TICKS_PER_SECOND;
	points = ks[i].k * (speed - ks[i].v0);
	if (points <= 0.0f)
		return TRUE;
	/* (mp-gaps: the effect's damage part - the tag's root was read as it, so its bound read 0 and the stock rule ran) */
	definition = &damage_effect_definition_get(effect_index)->damage;
	if (definition->damage_upper_bound <= 0.0f)
		return FALSE;
	{
		struct unit_datum *rammer = (struct unit_datum *)vehicle;
		long responsible = rammer->unit.driver_object_index != NONE ? rammer->unit.driver_object_index : vehicle_index;
		struct object_datum *owner = object_get(responsible);
		struct damage_data damage;

		damage_data_new(&damage, effect_index);
		damage.scale = 1.0f;
		damage.multiplier = points / definition->damage_upper_bound;
		damage.owner_player_index = owner->object.owner_player_index;
		damage.owner_object_index = owner->object.owner_object_index != NONE ? owner->object.owner_object_index : responsible;
		damage.owner_team_index = owner->object.owner_team_index;
		damage.origin = biped->object.bounding_sphere_center;
		damage.epicenter = vehicle->object.bounding_sphere_center;
		damage.direction = closing;
		normalize3d(&damage.direction);
		/* (mp-gaps: as the stock rule's hit - area damage under the ram's mark, so the ram carries the biped with the
		vehicle: spec h3/physics.md P-11b, h3_spec_physics.c) */
		SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
		{
			void h3_phys_ram(long vehicle_index);

			h3_phys_ram(vehicle_index);
			object_cause_damage(&damage, biped_index, NONE, NONE, NONE, NULL);
			h3_phys_ram(NONE);
		}
		if (sv.log)
			platform_log("h3 spec splatter %ld: %s at %.2f wu/s: %.1f points to %08lx", (long)game_time_get(), ks[i].name, speed, points,
				(unsigned long)biped_index);
	}
	return TRUE;
}

/* ---------- hijacking: the boarding hit */

/* (units.c, the host: a boarder throws a seat's rider out) Halo 3's hijack hurts the one thrown out: a full Spartan
leaves with no shield and 5 points off the body (75 points, the shield first), dealt by the hijacker as the rider is
thrown out; the hijacker takes nothing. Before, the rider left unhurt. Dealt as a hit of the game's vehicle collision
damage with its amount set to those points, the hijacker its owner. HALO_H3_BOARDING_HIT=0: none */
#define SB_BOARDING_HIT_POINTS 75.0f
#include "scenario/scenario.h"
#include "h2_make_state.h"
/* (the game globals' falling damage block: no shared header declares it; physics.c, damage.c and bipeds.c keep the same copy) */
struct sb_falling_damage
{
	long unused0[2];
	real falling_distance_lower_bound;
	real falling_distance_upper_bound;
	struct tag_reference falling_damage;
	long terminal_velocity_unused[2];
	real maximum_distance;
	struct tag_reference maximum_distance_damage;
	struct tag_reference vehicle_hit_environment_damage_effect;
	struct tag_reference vehicle_killed_unit_damage_effect;
	struct tag_reference vehicle_collision_damage;
	struct tag_reference flaming_death_damage;
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};
void h3_spec_boarding_hit(long boarder_index, long occupant_index)
{
	static int off = -1;
	struct object_datum *boarder = object_try_and_get(boarder_index), *occupant = object_try_and_get(occupant_index);
	struct game_globals *globals = scenario_get_game_globals();
	struct damage_definition const *definition;
	struct damage_data damage;
	long effect_index;

	if (off < 0)
		off = getenv("HALO_H3_BOARDING_HIT") && !atoi(getenv("HALO_H3_BOARDING_HIT"));
	if (off || !h3_spec_rules() || !boarder || !occupant || !globals || globals->falling_damage.count < 1)
		return;
	effect_index = TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0, struct sb_falling_damage)->vehicle_collision_damage.index;
	if (effect_index == NONE)
		return;
	definition = &damage_effect_definition_get(effect_index)->damage;
	if (definition->damage_upper_bound <= 0.0f)
		return;
	damage_data_new(&damage, effect_index);
	damage.scale = 1.0f;
	damage.multiplier = SB_BOARDING_HIT_POINTS / definition->damage_upper_bound;
	damage.owner_player_index = boarder->object.type == _object_type_biped ? ((struct unit_datum *)boarder)->unit.player_index : NONE;
	damage.owner_object_index = boarder_index;
	damage.owner_team_index = boarder->object.owner_team_index;
	damage.origin = occupant->object.bounding_sphere_center;
	damage.epicenter = boarder->object.bounding_sphere_center;
	vector_from_points3d(&boarder->object.bounding_sphere_center, &occupant->object.bounding_sphere_center, &damage.direction);
	if (normalize3d(&damage.direction) == 0.0f)
		damage.direction = boarder->object.forward;
	object_cause_damage(&damage, occupant_index, NONE, NONE, NONE, NULL);
	if (sv.log || getenv("HALO_H3_SPEC_LOG"))
		platform_log("h3 spec boarding %ld: %08lx thrown out by %08lx: %.0f points (shield %.3f, body %.3f now)", (long)game_time_get(),
			(unsigned long)occupant_index, (unsigned long)boarder_index, SB_BOARDING_HIT_POINTS, occupant->object.shield_vitality,
			occupant->object.body_vitality);
}

/* (units.c, the host: a board done, its rider thrown out) whether the hijacker then sits in the seat. Halo 3's Ghost,
Chopper, Banshee and Hornet boarding seats put him in it; the Warthog's do not - he drops off beside it 22 updates after
the driver is thrown out, and gets in as anyone would. Other games' vehicles: in the seat, as before.
HALO_H3_BOARDING_DROP_OFF=0: in the seat on every vehicle */
boolean h3_spec_boarding_enters_seat(long vehicle_index)
{
	static int off = -1;
	struct object_datum *vehicle = object_try_and_get(vehicle_index);
	char const *name;

	if (off < 0)
		off = getenv("HALO_H3_BOARDING_DROP_OFF") && !atoi(getenv("HALO_H3_BOARDING_DROP_OFF"));
	if (off || !h3_spec_rules() || !vehicle || !(name = tag_get_name(vehicle->definition_index)))
		return TRUE;
	return strstr(name, "warthog") == NULL;
}

/* (units.c, the host) how many updates after a boarder takes a Halo 3 vehicle's boarding seat its rider is hit and
thrown out, as timed in the original: Warthog 55, Chopper 45, Ghost 39, Hornet 32 (the button goes down 14 or 15
updates before the seat is taken). 0: the board animation's own moment, as before - the Chopper's came 16 updates
early. HALO_H3_BOARDING_TIMES=0: the animation's on every vehicle */
long h3_spec_boarding_strike_ticks(long vehicle_index)
{
	static struct { char const *name; long ticks; } const times[] =
	{
		{ "warthog", 55 }, { "chopper", 45 }, { "ghost", 39 }, { "hornet", 32 },
	};
	static int off = -1;
	struct object_datum *vehicle;
	char const *name;
	long k;

	if (off < 0)
		off = getenv("HALO_H3_BOARDING_TIMES") && !atoi(getenv("HALO_H3_BOARDING_TIMES"));
	if (off || !h3_spec_rules() || !(vehicle = object_try_and_get(vehicle_index)) || !(name = tag_get_name(vehicle->definition_index)))
		return 0;
	for (k = 0; k < (long)NUMBEROF(times); k++)
	{
		if (strstr(name, times[k].name))
			return times[k].ticks;
	}
	return 0;
}

/* ---------- flips (spec h3/vehicles.md V2-F1..V2-F3) */

/* tilt past which a vehicle lies on its side or roof (degrees; 0 never) and its driver seat's turnover time
(s, disc data): the rider thrown out, unhurt, once it has lain that long (the measured 48-85 updates after the tilt
include ~30 of settling: counted here from when it lies still) */
static struct { char const *name; float lies, turnover; } const sf_rules[] =
{
	{ "warthog", 80.0f, 0.65f }, { "mongoose", 95.0f, 0.75f }, { "ghost", 95.0f, 0.5f }, { "mauler", 110.0f, 0.65f },
	{ "scorpion", 95.0f, 1.0f }, { "wraith", 95.0f, 1.0f }, { "chopper", 0.0f, 1.0f }, { "behemoth", 0.0f, 1.0f },
	{ "banshee", 0.0f, 10.0f }, { "hornet", 0.0f, 10.0f },
};

static int sf_rule(long definition_index)
{
	char const *name = tag_get_name(definition_index);
	int i;

	for (i = 0; name && i < (int)NUMBEROF(sf_rules); i++)
	{
		if (strstr(name, sf_rules[i].name))
			return i;
	}
	return -1;
}

/* the flip rules' switch, HALO_H3_SPEC_FLIPS: OFF by default (stock ejection
and the stock righting until both of the rules below are proven); =1 on */
static boolean sf_on(void)
{
	static int flips = -1;

	if (flips < 0)
		flips = getenv("HALO_H3_SPEC_FLIPS") && atoi(getenv("HALO_H3_SPEC_FLIPS"));
	return flips && h3_spec_rules();
}

/* (lying flat on its roof the underside faces up, so no side was "the underside's" and it could never
be righted; within this of fully inverted RB rights it from either side - measured at 170-190 deg) */
#define SF_ROOF_UP -0.866f

/* (players.c) RB rights it only from the side its underside faces (0 of 24 from the other side, the front or
the back); on its roof from either side */
boolean h3_spec_vehicle_flip_allowed(long vehicle_index, long unit_index)
{
	struct object_datum *vehicle = object_try_and_get(vehicle_index), *unit = unit_index != NONE ? object_try_and_get(unit_index) : NULL;
	real_vector3d to;
	boolean allowed;

	if (!vehicle || !unit || !sf_on() || sf_rule(vehicle->definition_index) < 0)
		return TRUE;
	to.i = unit->object.position.x - vehicle->object.position.x;
	to.j = unit->object.position.y - vehicle->object.position.y;
	to.k = 0.0f;
	if (vehicle->object.up.k < SF_ROOF_UP)
	{
		/* (on its roof from either SIDE - never from the front or the back, 0 of 12) */
		real along = (real)fabs(to.i * vehicle->object.forward.i + to.j * vehicle->object.forward.j);
		real across = (real)fabs(-to.i * vehicle->object.forward.j + to.j * vehicle->object.forward.i);

		allowed = across > along && along < 1.5f;
	}
	else
	{
		/* (the underside faces -up; across, not along its length: the side) */
		allowed = -(to.i * vehicle->object.up.i + to.j * vehicle->object.up.j) > 0.3f &&
			fabs(to.i * vehicle->object.forward.i + to.j * vehicle->object.forward.j) < 1.5f;
	}
	if (sv.log)
	{
		static long logged_tick = -1;

		if (logged_tick != (long)game_time_get())
		{
			logged_tick = (long)game_time_get();
			platform_log("h3 spec vehicle %ld: %s up %.2f: righting from %.2f %.2f %s", logged_tick, tag_get_name(vehicle->definition_index),
				vehicle->object.up.k, unit->object.position.x - vehicle->object.position.x, unit->object.position.y - vehicle->object.position.y,
				allowed ? "allowed" : "not from this side");
		}
	}
	return allowed;
}

/* (bipeds.c) whether a Halo 3 vehicle's riders are thrown out by its own rule here, not the stock one (up below 0
on the ground: a Banshee's barrel roll near the ground threw its pilot out) */
static boolean sf_never_eject_on(void)
{
	static int never = -1;

	if (never < 0)
		never = !getenv("HALO_H3_SPEC_NEVER_EJECT") || atoi(getenv("HALO_H3_SPEC_NEVER_EJECT")) != 0;
	return never && h3_spec_rules();
}

boolean h3_spec_vehicle_ejection_own(long vehicle_index)
{
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
	int r;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || (r = sf_rule(vehicle->definition_index)) < 0)
		return FALSE;
	if (sf_on())
		return TRUE;
	/* with the flip rules off the stock up<0 ejection stays off for the
	vehicles never seen to eject anyone in the original game (Chopper, Elephant, Banshee, Hornet - "lies" 0 above); the others
	keep the stock rule. HALO_H3_SPEC_NEVER_EJECT=0: the stock ejection for every vehicle again */
	return sf_never_eject_on() && sf_rules[r].lies <= 0.0f;
}

/* the original game's "never ejects" rests on the Chopper, Banshee and Hornet
righting themselves ("always lands on its wheel", "flying: rights itself"); this engine's do not, and a bot or an
AI cannot press RB to flip one: it sat in an overturned one for good. So one that lies past this tilt, at rest, for its
seat's turnover time (disc data: Chopper 1.0 s, Banshee / Hornet pilot 10 s) throws its riders out, as the
others. The tilt is inferred (past lying on its side). The Elephant keeps its rider (it "stayed tilted with the
driver in" at 135). HALO_H3_SPEC_NEVER_EJECT_STUCK=0: never */
#define SF_NEVER_LIES 100.0f

static boolean sf_stuck_out_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_SPEC_NEVER_EJECT_STUCK") && !atoi(getenv("HALO_H3_SPEC_NEVER_EJECT_STUCK")));
	return on && sf_never_eject_on();
}

/* (each tick) the riders thrown out of an overturned vehicle - every rider (measured: "the
vehicle keeps no rider while overturned"), each after the driver seat's turnover time (the other seats' times are not
measured: the driver's taken - inferred); a vehicle with no driver but a passenger or gunner too; one table entry a
vehicle (an index mod 32 let two vehicles reset each other's time) */
enum { SF_SLOTS = 32 };

static void sf_update(boolean flips)
{
	static long lying_vehicle[SF_SLOTS], lying_since[SF_SLOTS];
	static unsigned long generation = ~0UL;
	extern unsigned long halo_map_generation;
	struct object_iterator iterator;
	struct object_datum *object;
	long tick = (long)game_time_get(), k;

	if (generation != halo_map_generation)
	{
		generation = halo_map_generation;
		for (k = 0; k < SF_SLOTS; k++)
			lying_vehicle[k] = NONE;
	}
	/* (entries of vehicles gone, or of a time gone back) */
	for (k = 0; k < SF_SLOTS; k++)
	{
		if (lying_vehicle[k] != NONE && (!object_try_and_get(lying_vehicle[k]) || lying_since[k] > tick))
			lying_vehicle[k] = NONE;
	}
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		int r = sf_rule(object->definition_index);
		long slot = NONE, riders[16], count = 0, i;
		struct object_iterator seated;
		struct object_datum *rider;
		real tilt, lies;

		if (r < 0)
			continue;
		lies = sf_rules[r].lies;
		/* (a never-eject vehicle lying overturned for its turnover time; the others only under the flip rules) */
		if (lies <= 0.0f)
		{
			if (!strcmp(sf_rules[r].name, "behemoth") || !sf_stuck_out_on())
				continue;
			lies = SF_NEVER_LIES;
		}
		else if (!flips)
			continue;
		for (k = 0; k < SF_SLOTS && slot == NONE; k++)
		{
			if (lying_vehicle[k] == iterator.index)
				slot = k;
		}
		tilt = (real)(acos(PIN(object->object.up.k, -1.0f, 1.0f)) * 57.29578);
		/* (a never-eject vehicle by its tilt alone - an overturned Banshee slid on at 1.5-2 wu/s on its hover
		and was never at rest) */
		if (tilt < lies || (lies != SF_NEVER_LIES && magnitude3d(&object->object.translational_velocity) * TICKS_PER_SECOND > 1.0f))
		{
			if (slot != NONE)
				lying_vehicle[slot] = NONE;
			continue;
		}
		object_iterator_new(&seated, _object_mask_biped, 0);
		while ((rider = object_iterator_next(&seated)) != NULL && count < 16)
		{
			if (rider->object.parent_object_index == iterator.index && !TEST_FLAG(rider->object.damage_flags, _object_dead_bit))
				riders[count++] = seated.index;
		}
		if (!count)
		{
			if (slot != NONE)
				lying_vehicle[slot] = NONE;
			continue;
		}
		if (slot == NONE)
		{
			for (k = 0; k < SF_SLOTS && slot == NONE; k++)
			{
				if (lying_vehicle[k] == NONE)
					slot = k;
			}
			if (slot == NONE)
				continue;
			lying_vehicle[slot] = iterator.index;
			lying_since[slot] = tick;
		}
		if (tick - lying_since[slot] >= (long)(sf_rules[r].turnover * TICKS_PER_SECOND + 0.5f))
		{
			void unit_exit_seat_end(long unit_index);

			for (i = 0; i < count; i++)
			{
				unit_exit_seat_end(riders[i]);
				if (sv.log)
					platform_log("h3 spec vehicle %ld: %s lies at %.0f deg: rider %08lx thrown out", tick, sf_rules[r].name, tilt, (unsigned long)riders[i]);
			}
			lying_vehicle[slot] = NONE;
		}
	}
}

/* ---------- water and the play space's walls (as measured in the Xbox 360 game under Xenia)

No vehicle was slowed, lifted, floated or sunk by water - its mass
points see no water (physics.c asks h3_spec_object_water_depth) and the
current does not pull it (h3_water.c); the shallow river is driven on its
bed at full speed. HALO_H3_SPEC_WATER=0: water lifts and drags
vehicles again.

The play space's walls: the map's structure design soft
ceilings (each sddt's 0x10 block - 0 name, 4 kind, 8 triangles: plane,
bounding sphere, three corners; h3_level.c reads them with their list
entry) of the acceleration kind (0) are a hard stop from either side (
no push to overpower, no bounce, no damage, sliding along) - but only the
entries seen to act in the original game: Valhalla entry 0 (the valley's walls, the
pool edge, the roof at ~z 20.5 that holds a Banshee), High Ground entry 0
(the beach and base-cliff walls), Sandtrap entry 1's roof (flyers held at
z 14-16); Sandtrap entry 0 stops nothing in the original, Last Resort and
the missions are untested: none. They stop vehicles and the players on
foot. Every level's kind-0 ceilings as walls stopped too much;
HALO_H3_SPEC_WALLS=0 none, =1 that every-level set (tests only). Soft
kill (kind 1) and slip surfaces (kind 2) are not applied (soft kill: not
tested on vehicles; a player above it dies - not built). The scripts'
soft_ceiling_ statements are not modelled (no mission has walls). */

enum
{
	SW_MAXIMUM_TRIANGLES = 8192,
};

/* (how close a vehicle's origin comes to the wall, wu: the measured vehicles
stopped with their origins at y -40.0..-40.8 against the pool wall at
~-39..-40.7 - inferred; and the corner slack, a choice) */
#define SW_MARGIN 0.25f
#define SW_EDGE_SLACK 0.3f
/* (how far behind a wall a vehicle is still put back in front: the most a tick carries it, wu) */
#define SW_DEPTH 1.0f

struct sw_triangle
{
	short entry, roof_only_for_flyers;
	float plane[4];
	float sphere[4];
	float corner[3][3];
};

static struct sw_triangle sw_staged[SW_MAXIMUM_TRIANGLES], sw_live[SW_MAXIMUM_TRIANGLES];
static long sw_staged_count, sw_live_count;
/* (a dedicated server's kept level brings the staged walls back; its load commits them - h2_make_state.h) */
H2_MAKE_STATE(sw_staged);
H2_MAKE_STATE(sw_staged_count);
static int sw_off = -1;

static boolean sw_on(void)
{
	if (sw_off < 0)
		sw_off = getenv("HALO_H3_SPEC_WATER") && !atoi(getenv("HALO_H3_SPEC_WATER"));
	return !sw_off && h3_spec_rules();
}

/* the walls' own switch: 0 none, 1 every level's kind-0 ceilings, 2 (default) the entries
seen to act in the original game, on those maps */
static int sw_walls_mode = -1;

/* the entry that acts on this map (as measured): NONE none; *roof: flyers only, downward
faces only (Sandtrap entry 1) */
static long sw_map_entry(boolean *roof)
{
	extern long global_scenario_index;
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

	*roof = FALSE;
	/* (the stock maps' alone: a custom map's scenario may have a stock map's name, halo2_mode.h) */
	if (!scenario || halo2_mode_loaded_map_custom())
		return NONE;
	if (strstr(scenario, "riverworld") || strstr(scenario, "deadlock"))
		return 0;
	if (strstr(scenario, "shrine"))
		return *roof = TRUE, 1;
	return NONE;
}

/* per map: HALO_H3_SPEC_WALLS=valhalla,highground,sandtrap (any
of the three names) applies those maps' entries only; 0 none; 1 the every-level set; 2 the default set below */
static char sw_walls_maps[96];

/* the maps whose entry is applied by default: those proven in this build's tests. Valhalla's walls
stopped vehicles, players on foot and a Banshee at ground level; High Ground's: its beach (sw_highground_beach_only);
Sandtrap's roof: below */
/* (Sandtrap's flyer roof left out - no Banshee of this build climbs to it (in tests it sinks from
z 11.5 to the ground), so it is not shown. HALO_H3_SPEC_WALLS=valhalla,highground,
sandtrap puts it back) */
#define SW_DEFAULT_MAPS "valhalla,highground"

static boolean sw_map_named(void)
{
	extern long global_scenario_index;
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *maps = sw_walls_maps[0] ? sw_walls_maps : SW_DEFAULT_MAPS;

	if (!scenario || halo2_mode_loaded_map_custom())
		return FALSE;
	if (strstr(scenario, "riverworld"))
		return strstr(maps, "valhalla") != NULL;
	if (strstr(scenario, "deadlock"))
		return strstr(maps, "highground") != NULL;
	if (strstr(scenario, "shrine"))
		return strstr(maps, "sandtrap") != NULL;
	return FALSE;
}

/* High Ground: the beach part of its entry 0 only (on its map, unless "highground-all" is named) */
static boolean sw_highground_beach_only(void)
{
	extern long global_scenario_index;
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

	return scenario && strstr(scenario, "deadlock") && !strstr(sw_walls_maps, "highground-all") &&
		!halo2_mode_loaded_map_custom();
}

static int sw_walls_on(void)
{
	boolean roof;

	if (sw_walls_mode < 0)
	{
		char const *value = getenv("HALO_H3_SPEC_WALLS");

		sw_walls_mode = 2;
		if (value && value[0] >= '0' && value[0] <= '9')
			sw_walls_mode = atoi(value);
		else if (value && value[0])
			snprintf(sw_walls_maps, sizeof(sw_walls_maps), "%s", value);
	}
	if (!sw_walls_mode || !h3_spec_rules())
		return 0;
	if (sw_walls_mode == 1)
		return 1;
	return sw_map_entry(&roof) != NONE && sw_map_named() ? 2 : 0;
}

/* (h3_level.c, a level's make) */
void h3_soft_ceilings_begin(void)
{
	sw_staged_count = 0;
}

/* (h3_level.c) one soft ceiling triangle of the kind KIND (0 the walls'); 17 reals */
void h3_soft_ceiling_add(long kind, float const values[17])
{
	struct sw_triangle *t;
	long entry = kind >> 8;

	/* (KIND carries the list entry in bits 8 and up) */
	kind &= 0xFF;
	if (kind != 0 || sw_staged_count >= SW_MAXIMUM_TRIANGLES)
		return;
	t = &sw_staged[sw_staged_count++];
	t->entry = (short)entry;
	t->roof_only_for_flyers = FALSE;
	memcpy(t->plane, values, sizeof(t->plane));
	memcpy(t->sphere, values + 4, sizeof(t->sphere));
	memcpy(t->corner, values + 8, sizeof(t->corner));
}

void h3_soft_ceilings_commit(void)
{
	memcpy(sw_live, sw_staged, sizeof(sw_live[0]) * (size_t)sw_staged_count);
	sw_live_count = sw_staged_count;
	platform_log("h3 spec: %ld soft ceiling wall triangles (spec h3/vehicles.md V2-W3)", sw_live_count);
}

/* (physics.c) a Halo 3 vehicle's mass point sees no water */
real h3_spec_object_water_depth(long object_index, real depth)
{
	struct object_datum *object;

	if (depth <= 0.0f || !sw_on() || (object = object_try_and_get(object_index)) == NULL || object->object.type != _object_type_vehicle)
		return depth;
	return -1.0f;
}

/* (physics.c) the ground a Halo 3 level's surface (object_index NONE) or one of its objects is to a vehicle's mass points:
dirt and metal, whatever their materials. Its vehicles' grip was measured so, from before the surfaces had their materials'
types (h3_level.c), and Halo 3's own grip is not Halo CE's materials' */
short h3_spec_vehicle_ground_material(long object_index, short material_type)
{
	struct object_datum *object;

	if (material_type == NONE || !sw_on())
		return material_type;
	if (object_index == NONE)
		return _material_dirt;
	object = object_try_and_get(object_index);
	return object && (object->object.type == _object_type_scenery || object->object.type == _object_type_machine ||
		object->object.type == _object_type_light_fixture) ? _material_thick_metal : material_type;
}

/* (vehicles.c, a hover vehicle's lift: pass 4) the depth under it, as the mass points' - unless HALO_H3_SPEC_WATER_HOVER=0
(the stock lift off in water deeper than 0.5) */
real h3_spec_hover_water_depth(long object_index, real depth)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_WATER_HOVER") && !atoi(getenv("HALO_H3_SPEC_WATER_HOVER"));
	return off ? depth : h3_spec_object_water_depth(object_index, depth);
}

/* (h3_water.c) whether the water's current pulls a vehicle: not with the rules */
boolean h3_spec_vehicle_water_current(void)
{
	return !sw_on();
}

static boolean sw_inside(struct sw_triangle const *t, float const p[3])
{
	/* (the point in the triangle's plane inside its three edges, a little grown) */
	int k;
	float sign = 0.0f;

	for (k = 0; k < 3; k++)
	{
		float const *a = t->corner[k], *b = t->corner[(k + 1) % 3];
		float e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, q[3] = { p[0] - a[0], p[1] - a[1], p[2] - a[2] };
		float c[3] = { e[1] * q[2] - e[2] * q[1], e[2] * q[0] - e[0] * q[2], e[0] * q[1] - e[1] * q[0] };
		float side = c[0] * t->plane[0] + c[1] * t->plane[1] + c[2] * t->plane[2];
		float length = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);

		/* (side / length = the distance inside this edge: SW_EDGE_SLACK outside still counts) */
		if (length > 1e-4f)
			side /= length;
		if (side < -SW_EDGE_SLACK)
			return FALSE;
		(void)sign;
	}
	return TRUE;
}

/* (h3_spec_vehicle_govern, each moving vehicle's tick after its force model; h3_spec_vehicles_update, each player on
foot) an object moving into an acting ceiling triangle from either side loses the speed into it (a dead stop
driving straight in, sliding along it otherwise) and is kept SW_MARGIN on the side it came from */
static void sw_walls(long object_index, struct object_datum *object)
{
	float c[3] = { object->object.position.x, object->object.position.y, object->object.position.z };
	real_vector3d *u = &object->object.translational_velocity;
	long i, entry = NONE;
	int mode;
	boolean flyer = FALSE, roof = FALSE, beach_only = FALSE;
	struct sv_rule const *rule;

	if (!sw_live_count || !(mode = sw_walls_on()))
		return;
	if (object->object.type == _object_type_vehicle && (rule = sv_rule_of(object->definition_index)) != NULL)
		flyer = rule->kind == SV_BANSHEE || rule->kind == SV_HORNET;
	if (mode == 2)
	{
		entry = sw_map_entry(&roof);
		if (roof && !flyer)
			return;
		/* (asked once an object, not for each triangle: it compares the map's name) */
		beach_only = sw_highground_beach_only();
	}
	for (i = 0; i < sw_live_count; i++)
	{
		struct sw_triangle const *t = &sw_live[i];
		float d[3] = { c[0] - t->sphere[0], c[1] - t->sphere[1], c[2] - t->sphere[2] };
		float reach = t->sphere[3] + SW_MARGIN + 1.0f;
		float s0, into, s1, side, p[3];

		if (mode == 2 && (t->entry != entry || (roof && t->plane[2] > -0.5f)))
			continue;
		/* (High Ground's entry 0 only along the beach - the triangles whose bounding centre lies south of y -30,
		where it was measured (on foot y -35.6..-37.9, vehicles -33..-37, x -27..-10). The same entry's walls
		round the base cliffs were not measured; this build's walk round the base met one at (-34, 1, 17), inside the play
		space - left out until it is confirmed to act in the original game. HALO_H3_SPEC_WALLS=highground-all:
		the whole entry) */
		if (beach_only && t->sphere[1] > -30.0f)
			continue;
		if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > reach * reach)
			continue;
		s0 = t->plane[0] * c[0] + t->plane[1] * c[1] + t->plane[2] * c[2] - t->plane[3];
		into = t->plane[0] * u->i + t->plane[1] * u->j + t->plane[2] * u->k;
		s1 = s0 + into;
		side = s0 >= 0.0f ? 1.0f : -1.0f;
		/* (near it and moving toward it, or about to cross it this tick; a vehicle at rest beside it is left alone -
		otherwise a parked Banshee was corrected every tick) */
		if (fabsf(s0) >= SW_MARGIN && s1 * side > 0.0f)
			continue;
		if (into * side >= 0.0f)
			continue;
		p[0] = c[0] - t->plane[0] * s0;
		p[1] = c[1] - t->plane[1] * s0;
		p[2] = c[2] - t->plane[2] * s0;
		if (!sw_inside(t, p))
			continue;
		u->i -= t->plane[0] * into;
		u->j -= t->plane[1] * into;
		u->k -= t->plane[2] * into;
		if (fabsf(s0) < SW_MARGIN)
		{
			/* (back out to the margin on its own side, by the normal) */
			real_point3d back = object->object.position;
			real out = side * SW_MARGIN - s0;

			back.x += t->plane[0] * out;
			back.y += t->plane[1] * out;
			back.z += t->plane[2] * out;
			object_set_position(object_index, &back, NULL, NULL);
			c[0] = back.x, c[1] = back.y, c[2] = back.z;
		}
		if (sv.log)
		{
			/* (which object, and a biped's player - local or not - so a bot's or a joined player's stop shows) */
			long player_index = TEST_FLAG(_object_mask_unit, object->object.type) ? ((struct unit_datum *)object)->unit.player_index : NONE;
			struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

			platform_log("h3 spec wall %ld: %s %lx%s stopped against soft ceiling entry %d at %.2f %.2f %.2f (%.2f wu/s into it)", (long)game_time_get(),
				tag_get_name(object->definition_index), (unsigned long)object_index,
				!player ? "" : player->local_player_index != NONE ? " (local player)" : mpbots_player_is_bot(player_index) ? " (bot)" : " (remote player)",
				(int)t->entry, c[0], c[1], c[2], -into * side * TICKS_PER_SECOND);
		}
	}
}

/* ---------- the chase camera (as measured in the Xbox 360 game under Xenia)

Where the driver's camera sits: the measured position relative to the
vehicle's origin, by the camera's pitch along a track - level, looking fully
down (at the disc's lower pitch limit, or where it was measured), and
looking up - and trailing at speed; the observer's own pull-in (observer.c:
the line from the focus back to the camera, structure and scenery) keeps it
in front of walls with the focus set above the vehicle. Boarding
cuts to it at once and turns the look to the vehicle's heading.
HALO_H3_SPEC_CAMERA=0: the stock camera (the seat's own track, a glide in). */

struct sc_rule
{
	char const *name;
	float level[2];             /* behind, above: parked, level */
	float down[2];              /* behind, above: looking fully down */
	float down_pitch;           /* degrees, where "down" was measured */
	float pitch[2];             /* the pitch limits (disc data) */
	float trail;                /* seconds: behind grows by this x speed; 0 not measured */
};

static struct sc_rule const sc_rules[] =
{
	{ "mongoose", { 1.39f, 0.71f }, { 0.45f, 1.33f }, -45.0f, { -45.0f, 45.0f }, 0.07f },
	{ "warthog", { 2.89f, 1.19f }, { 1.26f, 2.32f }, -45.0f, { -45.0f, 45.0f }, 0.16f },
	{ "ghost", { 1.38f, 0.56f }, { 0.16f, 1.33f }, -45.0f, { -45.0f, 45.0f }, 0.12f },
	{ "chopper", { 2.18f, 0.98f }, { -0.11f, 1.92f }, -45.0f, { -45.0f, 45.0f }, 0.0f },
	{ "mauler", { 2.78f, 1.05f }, { 0.93f, 2.17f }, -49.0f, { -60.0f, 60.0f }, 0.0f },
	{ "scorpion", { 3.66f, 1.81f }, { 3.23f, 2.67f }, -17.5f, { -17.5f, 75.0f }, 0.0f },
	{ "wraith", { 4.99f, 1.96f }, { 3.08f, 3.25f }, -25.0f, { -25.0f, 55.0f }, 0.0f },
	{ "behemoth", { 10.12f, 3.90f }, { 9.32f, 6.44f }, -15.0f, { -15.0f, 35.0f }, 0.0f },
	{ "banshee", { 4.44f, 1.54f }, { 2.20f, 3.86f }, -40.0f, { -40.0f, 40.0f }, 0.0f },
	{ "hornet", { 3.90f, 1.77f }, { 3.10f, 4.12f }, -31.0f, { -35.0f, 10.0f }, 0.0f },
};

/* (the Warthog looking up +32 deg - 1.68 behind,
0.43 above against 2.89 / 1.19 level; the other vehicles' up end was not
measured: inferred, the Warthog's ratios at the same fraction of each one's
upper limit) */
#define SC_UP_BEHIND (1.68f / 2.89f)
#define SC_UP_ABOVE (0.43f / 1.19f)
#define SC_UP_FRACTION (32.0f / 45.0f)
/* (how far in front of an obstacle the pulled camera stops, wu: a choice) */
#define SC_WALL_MARGIN 0.2f

/* the camera's track per vehicle, driver seat, parked - the eye's distance
behind along the view and height over the vehicle's origin by the camera's pitch (degrees, negative looking down);
the first and last rows the measured pitch ends. Replaces the older level / down points and the Warthog's ratios
taken for every vehicle looking up (SC_UP_*: inferred). Linear between the rows (inferred: the rows are 15-30 deg
steps). HALO_H3_SPEC_CAMERA_TRACK=0: those older points */
struct sc_track { char const *name; short count; float rows[8][3]; };
static struct sc_track const sc_tracks[] =
{
	{ "warthog", 7, { { -45, 1.30f, 2.32f }, { -30, 1.93f, 2.18f }, { -15, 2.83f, 1.75f }, { 0, 2.91f, 1.21f }, { 15, 2.75f, 0.54f },
		{ 30, 2.10f, 0.27f }, { 43, 1.61f, 0.19f } } },
	{ "mongoose", 7, { { -45, 0.48f, 1.32f }, { -30, 0.76f, 1.24f }, { -15, 1.25f, 0.98f }, { 0, 1.40f, 0.72f }, { 15, 1.35f, 0.50f },
		{ 30, 1.23f, 0.36f }, { 42, 1.10f, 0.32f } } },
	{ "ghost", 7, { { -45, 0.19f, 1.35f }, { -30, 0.66f, 1.22f }, { -15, 1.13f, 0.99f }, { 0, 1.38f, 0.56f }, { 15, 1.45f, 0.25f },
		{ 30, 1.34f, -0.07f }, { 38.5f, 1.28f, -0.10f } } },
	{ "chopper", 7, { { -45, -0.07f, 1.91f }, { -30, 0.65f, 1.85f }, { -15, 2.00f, 1.60f }, { 0, 2.16f, 1.00f }, { 15, 1.95f, 0.43f },
		{ 30, 1.33f, 0.33f }, { 41, 1.13f, 0.33f } } },
	{ "mauler", 5, { { -57, 0.61f, 2.17f }, { -30, 1.81f, 2.01f }, { 0, 2.76f, 1.08f }, { 30, 2.45f, 0.47f }, { 60, 2.00f, 0.29f } } },
	{ "scorpion", 5, { { -17, 3.35f, 2.55f }, { 0, 3.69f, 1.81f }, { 15, 3.57f, 1.29f }, { 30, 3.06f, 0.92f }, { 75, 1.68f, 0.75f } } },
	{ "wraith", 6, { { -24, 3.27f, 3.16f }, { -15, 4.10f, 2.88f }, { 0, 5.03f, 1.91f }, { 15, 4.88f, 0.94f }, { 30, 3.76f, 0.31f },
		{ 55, 2.74f, 0.21f } } },
	{ "behemoth", 4, { { -17, 9.40f, 6.03f }, { 0, 10.12f, 3.90f }, { 30, 4.86f, 1.13f }, { 33, 4.92f, 1.04f } } },
	{ "banshee", 6, { { -40, 2.21f, 3.77f }, { -30, 2.99f, 3.45f }, { 0, 4.44f, 1.54f }, { 15, 4.21f, 0.58f }, { 30, 3.21f, -0.30f },
		{ 40.5f, 2.86f, -0.67f } } },
	{ "hornet", 5, { { -35, 2.90f, 4.28f }, { -30, 3.22f, 4.02f }, { -15, 3.93f, 3.00f }, { 0, 3.90f, 1.78f }, { 10, 3.74f, 1.28f } } },
};

static struct sc_track const *sc_track_of(struct sc_rule const *rule)
{
	static int off = -1;
	long k;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_CAMERA_TRACK") && !atoi(getenv("HALO_H3_SPEC_CAMERA_TRACK"));
	for (k = 0; !off && k < (long)NUMBEROF(sc_tracks); k++)
	{
		if (!strcmp(sc_tracks[k].name, rule->name))
			return &sc_tracks[k];
	}
	return NULL;
}

/* the track at PITCH (radians): behind, above; the pitch held to the track's ends */
static void sc_track_at(struct sc_track const *track, real *pitch, real *behind, real *above)
{
	real p = *pitch * 57.29578f;
	short k;

	p = PIN(p, track->rows[0][0], track->rows[track->count - 1][0]);
	for (k = 1; k < track->count - 1 && p > track->rows[k][0]; k++)
		;
	{
		real t = (p - track->rows[k - 1][0]) / (track->rows[k][0] - track->rows[k - 1][0]);

		t = PIN(t, 0.0f, 1.0f);
		*behind = track->rows[k - 1][1] + (track->rows[k][1] - track->rows[k - 1][1]) * t;
		*above = track->rows[k - 1][2] + (track->rows[k][2] - track->rows[k - 1][2]) * t;
	}
	*pitch = p * 0.017453292f;
}

static int sc_off = -1;

static boolean sc_on(void)
{
	if (sc_off < 0)
		sc_off = getenv("HALO_H3_SPEC_CAMERA") && !atoi(getenv("HALO_H3_SPEC_CAMERA"));
	return !sc_off && h3_spec_rules();
}

static struct sc_rule const *sc_rule_of(long vehicle_index, short seat_index)
{
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
	struct unit_definition *definition;
	char const *name;
	long r;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || seat_index < 0)
		return NULL;
	definition = unit_definition_get(vehicle->definition_index);
	/* (the driver's seat: the one measured) */
	if (seat_index >= definition->unit.seats.count ||
		!TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat)->flags, _unit_seat_driver_bit))
	{
		return NULL;
	}
	name = tag_get_name(vehicle->definition_index);
	if (!name)
		return NULL;
	for (r = 0; r < (long)NUMBEROF(sc_rules); r++)
	{
		if (strstr(name, sc_rules[r].name))
			return &sc_rules[r];
	}
	return NULL;
}

/* (director.c) boarding cuts to the chase camera, no glide in, as in the original game */
boolean h3_chase_camera_cut(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? (struct unit_datum *)object_try_and_get(unit_index) : NULL;

	return unit && sc_on() && unit->object.parent_object_index != NONE &&
		sc_rule_of(unit->object.parent_object_index, unit->unit.parent_seat_index) != NULL;
}

/* the point the measured camera is placed from: Halo 3's object origin of the vehicle. The measured
positions are relative to the original's origin, and the original's root node sits at its default place from it
(a parked Warthog's hull at its 0.42 over the origin, measured). A made vehicle's origin is its stand-in's: its
root node is put elsewhere from it (the Warthog's hull 0.32 lower and 0.13 further back), so the measured camera
sat that much higher and nearer the vehicle's own model. The root's default place taken off the root's own place
gives the original's origin in the made vehicle. HALO_H3_CAMERA_ORIGIN=0: the made vehicle's origin, as before */
static void sc_camera_origin(long vehicle_index, real_point3d *origin)
{
	static int off = -1;
	struct object_datum *vehicle = object_get(vehicle_index);
	long model_index = object_definition_get(vehicle->definition_index)->object.model.index;
	struct model const *model;

	*origin = vehicle->object.position;
	if (off < 0)
		off = getenv("HALO_H3_CAMERA_ORIGIN") && !atoi(getenv("HALO_H3_CAMERA_ORIGIN"));
	if (off || model_index == NONE)
		return;
	model = model_definition_get(model_index);
	if (!model || model->nodes.count < 1)
		return;
	{
		struct model_node const *root = TAG_BLOCK_GET_ELEMENT(&model->nodes, 0, struct model_node);
		real_matrix4x3 const *node = object_get_node_matrix(vehicle_index, 0);
		real_vector3d left;

		cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
		origin->x = node->position.x - (vehicle->object.forward.i * root->default_translation.x + left.i * root->default_translation.y +
			vehicle->object.up.i * root->default_translation.z);
		origin->y = node->position.y - (vehicle->object.forward.j * root->default_translation.x + left.j * root->default_translation.y +
			vehicle->object.up.j * root->default_translation.z);
		origin->z = node->position.z - (vehicle->object.forward.k * root->default_translation.x + left.k * root->default_translation.y +
			vehicle->object.up.k * root->default_translation.z);
	}
}

/* (following_camera.c) the driver's camera of a Halo 3 vehicle, as
measured; FALSE: the stock track */
boolean h3_chase_camera_place(long vehicle_index, short seat_index, real *pitch, real yaw, real_point3d *position,
	real_vector3d *offset, real *depth, real_vector3d *forward)
{
	struct sc_rule const *rule = sc_on() ? sc_rule_of(vehicle_index, seat_index) : NULL;
	struct sc_track const *track;
	struct object_datum *vehicle;
	real_point3d origin;
	real p, behind, above, d, c, speed;
	real low, high;

	if (!rule)
		return FALSE;
	vehicle = object_get(vehicle_index);
	low = rule->pitch[0] * 0.017453292f;
	high = rule->pitch[1] * 0.017453292f;
	p = PIN(*pitch, low, high);
	if ((track = sc_track_of(rule)) != NULL)
	{
		/* (the measured track and its pitch ends) */
		p = *pitch;
		sc_track_at(track, &p, &behind, &above);
	}
	else if (p <= 0.0f)
	{
		/* level to looking down, along the measured line; held past the measured pitch */
		real down = rule->down_pitch * 0.017453292f;
		real f = down < 0.0f ? MIN(p / down, 1.0f) : 0.0f;

		behind = rule->level[0] + (rule->down[0] - rule->level[0]) * f;
		above = rule->level[1] + (rule->down[1] - rule->level[1]) * f;
	}
	else
	{
		real up = high * SC_UP_FRACTION;
		real f = up > 0.0f ? MIN(p / up, 1.0f) : 0.0f;

		behind = rule->level[0] * (1.0f + (SC_UP_BEHIND - 1.0f) * f);
		above = rule->level[1] * (1.0f + (SC_UP_ABOVE - 1.0f) * f);
	}
	/* (farther behind at speed - the speed over the ground, forward or not) */
	if (rule->trail > 0.0f)
	{
		speed = (real)sqrt(vehicle->object.translational_velocity.i * vehicle->object.translational_velocity.i +
			vehicle->object.translational_velocity.j * vehicle->object.translational_velocity.j) * TICKS_PER_SECOND;
		behind += rule->trail * speed;
	}
	/* never behind an obstacle - pulled toward its pivot until the
	line from the pivot is clear (inferred; the pivot's height,
	half the level camera's over Halo 3's origin, is inferred: not measured) */
	sc_camera_origin(vehicle_index, &origin);
	{
		real_point3d pivot = origin;
		real_vector3d line;
		struct collision_result collision;
		real length;

		pivot.z += rule->level[1] * 0.5f;
		line.i = -behind * (real)cos(yaw);
		line.j = -behind * (real)sin(yaw);
		line.k = above - rule->level[1] * 0.5f;
		length = magnitude3d(&line);
		if (length > 0.01f)
		{
			/* (five lines - to the camera and to points SC_WALL_MARGIN beside,
			above and below it - so a line through a crack does not let it
			jump back behind the obstacle for a frame) */
			static real const spread[5][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f } };
			real t = 1.0f;
			short k;

			for (k = 0; k < 5; k++)
			{
				real_vector3d ray = line;

				ray.i += -(real)sin(yaw) * spread[k][0] * SC_WALL_MARGIN;
				ray.j += (real)cos(yaw) * spread[k][0] * SC_WALL_MARGIN;
				ray.k += spread[k][1] * SC_WALL_MARGIN;
				if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit), &pivot, &ray, vehicle_index, &collision))
				{
					t = MIN(t, collision.t);
				}
			}
			if (t < 1.0f)
			{
				/* (a little in front of the obstacle: SC_WALL_MARGIN) */
				real s = MAX(t - SC_WALL_MARGIN / length, 0.0f);

				behind *= s;
				above = rule->level[1] * 0.5f + line.k * s;
			}
		}
	}
	*pitch = p;
	c = (real)cos(p);
	forward->i = c * (real)cos(yaw);
	forward->j = c * (real)sin(yaw);
	forward->k = (real)sin(p);
	/* the camera looks at a point over the vehicle (the observer's pull-in
	casts from there back to the camera) */
	d = behind > 0.0f ? behind / MAX(c, 0.2f) : 0.0f;
	d = MAX(d, 0.6f);
	*position = origin;
	offset->i = -behind + d * c;
	offset->j = 0.0f;
	offset->k = above + d * forward->k;
	*depth = d;
	return TRUE;
}

/* (each tick, h3_gameplay.c) the look turned to the vehicle's
heading in the update a local player is attached to a driver's seat; the
look's pitch held to the seat's limits */
void h3_spec_vehicles_update(void)
{
	static long last_parent[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = { NONE, NONE, NONE, NONE };
	short local;

	sp_latch_check();

	if (sf_on() || sf_stuck_out_on())
		sf_update(sf_on());
	/* (the acting ceilings stop players on foot too - "on foot stopped at the pool
	edge", High Ground's beach. Every player this machine simulates - on a
	host or a local game every player, joined players and bots too (the host's word is the game's); on a joined
	machine its own local players, as its prediction - not only the local ones. HALO_H3_SPEC_WALLS_LOCAL=1: the
	local players alone) */
	{
		static int local_only = -1;

		if (local_only < 0)
			local_only = getenv("HALO_H3_SPEC_WALLS_LOCAL") && atoi(getenv("HALO_H3_SPEC_WALLS_LOCAL"));
		if (!local_only && game_connection() != _game_connection_network_client)
		{
			struct data_iterator iterator;
			struct player_datum *player;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				struct object_datum *unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;

				if (unit && unit->object.parent_object_index == NONE && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
					sw_walls(player->unit_index, unit);
			}
		}
		else
		{
			for (local = 0; local < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local++)
			{
				long player_index = local_player_get_player_index(local);
				struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
				struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;

				if (unit && unit->object.parent_object_index == NONE && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
					sw_walls(player->unit_index, unit);
			}
		}
	}
	if (!sc_on())
		return;
	for (local = 0; local < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local++)
	{
		long player_index = local_player_get_player_index(local);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct unit_datum *unit = player && player->unit_index != NONE ? (struct unit_datum *)object_try_and_get(player->unit_index) : NULL;
		long parent = unit ? unit->object.parent_object_index : NONE;
		struct sc_rule const *rule = parent != NONE ? sc_rule_of(parent, unit->unit.parent_seat_index) : NULL;

		if (rule && parent != last_parent[local])
		{
			void player_control_set_facing(short local_player_index, real_vector3d const *facing);
			real_vector3d heading = object_get(parent)->object.forward;

			heading.k = 0.0f;
			if (normalize3d(&heading) > 0.01f)
			{
				player_control_set_facing(local, &heading);
				if (sv.log)
					platform_log("h3 spec camera %ld: local player %d boarded %s: look turned to its heading %.1f", (long)game_time_get(),
						(int)local, rule->name, (double)atan2f(heading.j, heading.i) * 57.29578);
			}
		}
		if (rule)
		{
			struct player_control *player_control_get(short local_player_index);
			struct player_control *control = player_control_get(local);

			if (control)
			{
				struct sc_track const *track = sc_track_of(rule);
				real low = track ? track->rows[0][0] : rule->pitch[0], high = track ? track->rows[track->count - 1][0] : rule->pitch[1];

				control->desired_angles.pitch = PIN(control->desired_angles.pitch, low * 0.017453292f, high * 0.017453292f);
			}
		}
		last_parent[local] = parent;
	}
}

/* (director.c) a Halo 3 vehicle's every seat third person (the disc's seats all are; the stand-in's passenger
seats were not). HALO_H3_SPEC_CAMERA=0: the seat's own flag */
boolean h3_vehicle_seat_third_person(long vehicle_index)
{
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
	char const *name;
	long r;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || !sc_on() || !(name = tag_get_name(vehicle->definition_index)))
		return FALSE;
	for (r = 0; r < (long)NUMBEROF(sc_rules); r++)
	{
		if (strstr(name, sc_rules[r].name))
			return TRUE;
	}
	return FALSE;
}

/* (hud.c) the flip prompt's words after the button with the Halo 3
vehicle's own name: the stand-in rig's name ("flip Ghost" on a Wraith) is
not the vehicle's. NULL: the stock prompt */
wchar_t const *h3_vehicle_flip_prompt(long vehicle_index)
{
	static struct { char const *part; wchar_t const *words; } const names[] =
	{
		{ "mongoose", L" to flip Mongoose" }, { "warthog", L" to flip Warthog" }, { "ghost", L" to flip Ghost" },
		{ "chopper", L" to flip Chopper" }, { "mauler", L" to flip Prowler" }, { "scorpion", L" to flip Scorpion" },
		{ "wraith", L" to flip Wraith" }, { "behemoth", L" to flip Elephant" }, { "banshee", L" to flip Banshee" },
		{ "hornet", L" to flip Hornet" },
	};
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
	char const *name;
	long i;
	boolean halo3_mode_active(void);

	if (!vehicle || !halo3_mode_active() || (name = tag_get_name(vehicle->definition_index)) == NULL)
		return NULL;
	for (i = 0; i < (long)NUMBEROF(names); i++)
	{
		if (strstr(name, names[i].part))
			return names[i].words;
	}
	return NULL;
}

/* (hud.c) the enter prompt's words after the button with the Halo 3 vehicle's own name: the stand-in's seat
text named the stand-in ("driver seat of Ghost" on a Wraith). NULL: the stock prompt */
wchar_t const *h3_vehicle_seat_prompt(long vehicle_index, short seat_index, boolean evict)
{
	static struct { char const *part; wchar_t const *name; } const names[] =
	{
		{ "mongoose", L"Mongoose" }, { "warthog", L"Warthog" }, { "ghost", L"Ghost" }, { "chopper", L"Chopper" },
		{ "mauler", L"Prowler" }, { "scorpion", L"Scorpion" }, { "wraith", L"Wraith" }, { "behemoth", L"Elephant" },
		{ "banshee", L"Banshee" }, { "hornet", L"Hornet" },
	};
	static wchar_t text[64];
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
	struct unit_definition *definition;
	struct unit_seat const *seat;
	wchar_t const *verb;
	char const *name;
	long i;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || seat_index < 0 || !halo3_mode_active() ||
		!(name = tag_get_name(vehicle->definition_index)))
	{
		return NULL;
	}
	/* (the turrets somebody mounts have words of their own: "Hold [button] to operate turret", "... Plasma Cannon",
	"... Shade Turret" - not the stand-in's "gunner seat of Warthog") */
	{
		static struct { char const *end; wchar_t const *words; } const turrets[] =
		{
			{ "\\machinegun_turret", L" to operate turret" }, { "\\plasma_cannon", L" to operate Plasma Cannon" },
			{ "\\shade", L" to operate Shade Turret" },
		};
		size_t length = strlen(name), end;

		for (i = 0; i < (long)NUMBEROF(turrets); i++)
		{
			end = strlen(turrets[i].end);
			if (length >= end && !strcmp(name + length - end, turrets[i].end))
				return turrets[i].words;
		}
	}
	if (strstr(name, "turret"))
		return NULL;
	for (i = 0; i < (long)NUMBEROF(names) && !strstr(name, names[i].part); i++)
		;
	if (i == (long)NUMBEROF(names))
		return NULL;
	definition = unit_definition_get(vehicle->definition_index);
	if (seat_index >= definition->unit.seats.count)
		return NULL;
	seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
	if (evict || unit_seat_boarding_target(vehicle_index, seat_index) != NONE)
		verb = L" to board ";
	else if (TEST_FLAG(seat->flags, _unit_seat_driver_bit))
		verb = L" to drive ";
	else if (TEST_FLAG(seat->flags, _unit_seat_gunner_bit))
		verb = L" to gun ";
	else
		verb = L" to ride in ";
	{
		/* (the game's 16-bit characters: no wide printf) */
		long length = 0, k;

		for (k = 0; verb[k] && length < (long)NUMBEROF(text) - 1; k++)
			text[length++] = verb[k];
		for (k = 0; names[i].name[k] && length < (long)NUMBEROF(text) - 1; k++)
			text[length++] = names[i].name[k];
		text[length] = 0;
	}
	return text;
}

/* (director.c) Halo CE's switch of the game camera by the black button held
a second (first person, flying, following) is not Halo 3's: there the
button is RB, held to enter and leave a seat, and the switch left the
camera at the boarding spot (a flying camera). HALO_H3_CAMERA_SWITCH=1: as before */
boolean h3_camera_switch_by_pad(void)
{
	static int on = -1;
	boolean halo3_mode_active(void);

	if (on < 0)
		on = getenv("HALO_H3_CAMERA_SWITCH") && atoi(getenv("HALO_H3_CAMERA_SWITCH"));
	return on || !halo3_mode_active();
}

#else

#include "math/real_math.h"

void h3_spec_vehicle_govern(long vehicle_index, boolean grounded)
{
	(void)vehicle_index;
	(void)grounded;
}

void h3_spec_vehicles_update(void)
{
}

boolean h3_chase_camera_cut(long unit_index)
{
	(void)unit_index;
	return FALSE;
}

boolean h3_chase_camera_place(long vehicle_index, short seat_index, real *pitch, real yaw, real_point3d *position,
	real_vector3d *offset, real *depth, real_vector3d *forward)
{
	(void)vehicle_index, (void)seat_index, (void)pitch, (void)yaw, (void)position, (void)offset, (void)depth, (void)forward;
	return FALSE;
}

boolean h3_camera_switch_by_pad(void)
{
	return TRUE;
}

boolean h3_vehicle_seat_third_person(long vehicle_index)
{
	(void)vehicle_index;
	return FALSE;
}

wchar_t const *h3_vehicle_flip_prompt(long vehicle_index)
{
	(void)vehicle_index;
	return NULL;
}

wchar_t const *h3_vehicle_seat_prompt(long vehicle_index, short seat_index, boolean evict)
{
	(void)vehicle_index, (void)seat_index, (void)evict;
	return NULL;
}

void h3_spec_boarding_hit(long boarder_index, long occupant_index)
{
	(void)boarder_index, (void)occupant_index;
}

boolean h3_spec_boarding_enters_seat(long vehicle_index)
{
	(void)vehicle_index;
	return TRUE;
}

long h3_spec_boarding_strike_ticks(long vehicle_index)
{
	(void)vehicle_index;
	return 0;
}

real h3_spec_vehicle_body_damage(long object_index, long damage_definition_index, boolean area, real spartan_points, real damage,
	real engine_scale)
{
	(void)object_index, (void)damage_definition_index, (void)area, (void)spartan_points, (void)engine_scale;
	return damage;
}

void h3_spec_vehicle_blast_begin(long object_index, real_point3d const *epicenter)
{
	(void)object_index, (void)epicenter;
}

void h3_spec_vehicle_blast_end(void)
{
}

boolean h3_spec_turret_refuses_seat(long target_unit_index)
{
	(void)target_unit_index;
	return FALSE;
}

int h3_spec_vehicle_riders_die(long vehicle_index)
{
	(void)vehicle_index;
	return -1;
}

void h3_spec_vehicle_died(long vehicle_index)
{
	(void)vehicle_index;
}

boolean h3_spec_splatter(long vehicle_index, long biped_index, long effect_index)
{
	(void)vehicle_index, (void)biped_index, (void)effect_index;
	return FALSE;
}

boolean h3_spec_vehicle_flip_allowed(long vehicle_index, long unit_index)
{
	(void)vehicle_index, (void)unit_index;
	return TRUE;
}

real h3_spec_vehicle_boost_scale(long vehicle_index)
{
	(void)vehicle_index;
	return 1.0f;
}

boolean h3_spec_vehicle_boosting(long vehicle_index)
{
	(void)vehicle_index;
	return FALSE;
}

boolean h3_spec_vehicle_ejection_own(long vehicle_index)
{
	(void)vehicle_index;
	return FALSE;
}

void h3_soft_ceilings_begin(void)
{
}

void h3_soft_ceiling_add(long kind, float const values[17])
{
	(void)kind, (void)values;
}

void h3_soft_ceilings_commit(void)
{
}

real h3_spec_object_water_depth(long object_index, real depth)
{
	(void)object_index;
	return depth;
}

short h3_spec_vehicle_ground_material(long object_index, short material_type)
{
	(void)object_index;
	return material_type;
}

boolean h3_spec_vehicle_water_current(void)
{
	return TRUE;
}

real h3_spec_hover_water_depth(long object_index, real depth)
{
	(void)object_index;
	return depth;
}

#endif
