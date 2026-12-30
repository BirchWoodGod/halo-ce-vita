/*
H2_VEHPHYS1.INC

port: vehicle handling for the Warthog, Mongoose and Ghost, written clean-room
from written behaviour notes on the original Halo 3 and Halo 2 vehicles
(their measured handling and acceptance checks), not from the games' code.
Included by h2_vehicle_physics.c (it uses that file's step
state and small vector helpers); none of the arithmetic below is taken from
that file's rules.

What it does, for the Warthog (and its gauss / troop kinds), the Mongoose
and the Ghost on Halo 2 and Halo 3 levels:
- steering: the nose steers toward the camera (the driver's facing).
  The wheels turn with the camera's angle off the nose, full lock (the tag's
  maximum turn, 60 deg Warthog / 55 Mongoose) at VP1_FULL_LOCK_ANGLE off,
  slewed at the tag's turn rate; the camera behind with the stick forward is
  full lock forward (a forward U-turn, never a reverse toward the camera); in
  reverse the wheels turn the other way so the nose still swings toward the
  camera; off the ground the tyres give nothing, so nothing steers; the left
  stick's sideways axis does not steer a wheeled vehicle.
- tyres: each friction point is a spring-damper wheel
  (sphere of the tag's radius at its marker) whose grip is a Coulomb limit
  mu x its normal force: Halo 3 mu = ground friction x the surface's
  friction (3.35 x 0.85 for the Warthog, ~2.85 g: the measured 10-12 wu/s^2);
  past the point's slide threshold (the tag's moving velocity difference,
  front 7 / rear 1.1 wu/s on the Warthog) it slides on the "moving" grip.
  The lateral force removes the wheel's sideways speed (a stiff tyre) up to
  the limit; longitudinal: drive, brake, coast and the parked hold, all in
  the same friction circle. No yaw-rate cap, no heading hold: the turn is
  what the tyres give.
- suspension: a spring per point, in by the tag's ground depth with
  the wheel resting on the ground, a damping ratio, a bottoming stop.
  On Halo 3 levels the wheels' ground and spring are Halo 3's own instead
  (vp1_wheel_sphere_ground and the spring in vp1_jeep): that part follows
  the game's vehicle physics, not the measured notes.
- the engine (INFERRED stand-in): the drive force is the
  measured speed curve's acceleration at the current speed, faded out at the
  part stick's measured plateau (keyed by the engine's throttle at the measured
  sticks 0.3 / 0.4 / 0.5 / 0.6 / 0.75 / 0.9: 0.03 / 0.17 / 0.31 / 0.45 / 0.66 /
  0.86 after its dead zone); the brake and coast decelerations as
  measured; reverse by the measured reverse curve. Applied as tyre forces
  (through the grip, uphill gravity acts on top). The speed governor
  (h3_spec_vehicles.c) and the Halo 2 caps (h2_spec_play.c) leave these
  vehicles alone.
- air: no linear damping at all, no angular damping off the ground,
  no air control: speed and spin are kept.
- impacts (INFERRED stand-in): a hull contact that takes more than
  VP1_IMPACT_LOSS wu/s off the speed in an update keeps no rebound along the
  travel and gains no roll/pitch spin past VP1_IMPACT_SPIN (it rides up a
  little and stays upright).
- Ghost (both games): the hull yaws with the camera (rate = the angle
  off x VP1_GHOST_YAW_GAIN, at most the measured limit), parked too; the
  stick drives a velocity in the camera's frame at the tag's caps, its
  forward target cut while turning (5 -> ~1.9 wu/s at the full turn); the
  acceleration toward it is limited (the slide in a U-turn); it banks into
  its turns; no air control. Its lift is the anti-gravity points' as before.
- the seated camera (Halo 3): a driver's full look stick 2.0 deg in the
  first update, +0.13 an update, at most 5.0 (150 deg/s) - h2_spec_play.c
  already does it on Halo 2 levels.
Switches: HALO_H3_VEHPHYS1=0: the older handling for Halo 3 (the rig/animation fixes stay: HALO_H3_UNTURN=root
for the older rigs); Halo 2 is OFF (older handling) unless HALO_H2_VEHPHYS1=1 (see vp1_switch); HALO_H3_VEHPHYS1_AI=1 puts Halo 3
AI drivers on this model too (off: they keep the older handling)
(nothing here acts). Parts (tests): HALO_VEHPHYS1_IMPACT=0, _LOOK=0.
Log: HALO_VEHPHYS1_LOG=1 (a line every 5 updates for each driven vehicle),
2 (each wheel too).
Every value marked INFERRED is a stand-in fitted to the measured
numbers where no rule was measured: not yet confirmed against
the original games.
*/

boolean halo3_mode_active(void);

enum
{
	VP1_NONE = 0,
	VP1_WARTHOG,
	VP1_MONGOOSE,
	VP1_GHOST,
};

#define VP1_DEG (H2VP_PI / 180.0f)
/* (inferred: full lock is reached at 25-30 deg of camera off the nose - 18 here: the yaw it gives at 4-5.5 wu/s
(80 / 123 deg/s at 10-20 / 20-40 deg off) needs the larger angle, slip lowers the yaw; Halo 2's 44 deg steps turn at ~60 deg/s
at 3.4 wu/s against Halo 3's 125 - its wheels turn less for the same look: full lock at 60 deg off, INFERRED) */
#define VP1_FULL_LOCK_ANGLE (18.0f * VP1_DEG)
#define VP1_H2_FULL_LOCK_ANGLE (60.0f * VP1_DEG)
/* (the highest yaw rate by speed is the tyres' grip over the speed (167 / 145 / 114 / 70 deg/s at 3.25 / 4.75 /
6.25 / 7.75 wu/s - ~10-12 wu/s^2): the wheels turn no further than the turn their grip holds without sliding, tan(lock)
<= this x grip x g x wheelbase / speed^2 (INFERRED stand-in for the driver's steering law). The Mongoose's turns
reach 16-25 wu/s^2 and fishtail, Halo 2's Warthog slides 30-80 deg in big turns: theirs larger) */
#define VP1_H3_WARTHOG_STEER_GRIP_DEFAULT 1.3f
#define VP1_H3_WARTHOG_STEER_GRIP vp1_tuned(2, VP1_H3_WARTHOG_STEER_GRIP_DEFAULT)
#define VP1_H3_MONGOOSE_STEER_GRIP_DEFAULT 1.5f
#define VP1_H3_MONGOOSE_STEER_GRIP vp1_tuned(3, VP1_H3_MONGOOSE_STEER_GRIP_DEFAULT)
#define VP1_H2_WARTHOG_STEER_GRIP_DEFAULT 1.4f
#define VP1_H2_WARTHOG_STEER_GRIP vp1_tuned(4, VP1_H2_WARTHOG_STEER_GRIP_DEFAULT)
/* (an earlier "big turn" rule - full lock whenever the camera was 40-110 deg off, the driven rear letting go
by the camera's angle, the sliding grip cut 45 % - is gone: a turn is the grip's at every camera angle, and a driven
rear lets go when its drive and its side load together ask more than its grip (power oversteer, below)) */
#define VP1_H2_DRIVE_GAIN 1.15f
#define VP1_DRIVE_KEEP_DEFAULT 0.6f
#define VP1_DRIVE_KEEP vp1_tuned(8, VP1_DRIVE_KEEP_DEFAULT)
#define VP1_REGRIP_DEFAULT 0.4f
#define VP1_REGRIP vp1_tuned(6, VP1_REGRIP_DEFAULT)
#define VP1_H2_REGRIP vp1_tuned(6, 0.8f)
/* (Sandtrap's "beach" 0.85; per-surface friction is not read yet - INFERRED for every surface) */
#define VP1_SURFACE_FRICTION 0.85f
/* (the lateral tyre: the share of a wheel's sideways speed it removes in a second; INFERRED, a stiff tyre: slip
angles of a few degrees in ordinary driving) */
#define VP1_LATERAL_STIFFNESS_DEFAULT 18.0f
#define VP1_LATERAL_STIFFNESS vp1_tuned(0, VP1_LATERAL_STIFFNESS_DEFAULT)
/* (the sliding grip, as g: the tag's ground moving friction x this; INFERRED - the measurements give the
numbers 0.0395 (H3 Warthog), 0.039 (Mongoose), 0.014 (H2 Warthog) and the rule "a drop to the moving friction", not
its scale; fitted so Halo 3 scrubs speed in a U-turn and Halo 2 keeps 3-5 wu/s) */
/* (45: with the big-turn rule gone, 25 let the U-turns at speed spin at 230-270 deg/s against 160-180; 45 gives
176-201 and keeps a 45 deg step at 8 wu/s to 5 deg of slip (15 at most); 55 tipped it off Sandtrap's west dunes) */
#define VP1_SLIDE_SCALE_DEFAULT 45.0f
#define VP1_SLIDE_SCALE vp1_tuned(1, VP1_SLIDE_SCALE_DEFAULT)
/* (H2: the Warthog's grip in g; INFERRED - Halo 2's tag stores 0.85 on another scale; measured: 8.5-11.7
wu/s^2 at 5 wu/s, 17-21 sliding over bumps) */
#define VP1_H2_GRIP 2.7f
/* (suspension, INFERRED reading of the tag's ground depth: the wheel at rest - its sphere just on the ground, as
the model draws it - holds its share of the weight with its spring already in by the ground depth (0.125 Halo 3, 0.15
Halo 2), the spring reaching the depth further down to a wheel off the ground: a soft spring (sqrt(g / depth) = 5.8
rad/s: the 2.8-3.8 s settling), and the body sits that far below where the wheels first touched (measured "rest below
first contact" 0.10-0.22). The damping ratio of each wheel's spring; past VP1_TRAVEL more the wheels bottom: the body's
own collision takes its speed into the ground at its centre - no turn - giving back VP1_*_BOTTOM_RESTITUTION of it
(retail's rebound 1.0-2.1 wu/s stays near constant from 1 to 4 wu drops; the stand-in's hull points, hit instead, flung
a 4 wu drop nose down at 78 deg/s)) */
/* (the damping ratio from the tag's ground damp factor, ratio = this x damp^2 - Halo 3's
Warthog 1.15 -> 0.177 (a spring that does not bottom returns exp(-pi z / sqrt(1 - z^2)) = 0.57 of the impact, a measured 1 wu
drop), the Mongoose 1.2 -> 0.193, Halo 2's Warthog 1.5 -> 0.30 (its measured 0.36 share); the square is a two-point fit,
INFERRED) */
#define VP1_DAMPING_PER_DAMP2 0.134f
#define VP1_H3_DAMPING 0.15f
#define VP1_H2_DAMPING 0.20f
#define VP1_TRAVEL 0.10f
/* (each wheel's own bump stop VP1_TRAVEL past the ground depth - a stiff spring, this many times the
wheel's, and half the wheel's speed into the ground taken in an update, at the wheel - so one side cannot sink to the hull
on a side slope. Only while the body's own stop (below, level drops) does not act: one side sinking; INFERRED) */
#define VP1_BUMP_STOP 4.0f
/* (0.5: the 1 wu drop's rebound 1.52 against 1.48; 0.6 gave 1.71) */
#define VP1_H3_BOTTOM_RESTITUTION 0.50f
#define VP1_H2_BOTTOM_RESTITUTION 0.45f
/* (and never more than this back, wu/s: the rebound stays near 1.5 (Halo 3) / 1.0-1.6 (Halo 2) whatever the drop) */
#define VP1_H3_BOTTOM_REBOUND 1.5f
#define VP1_MONGOOSE_BOTTOM_RESTITUTION 0.4f
#define VP1_MONGOOSE_BOTTOM_REBOUND 1.0f
#define VP1_H2_BOTTOM_REBOUND 1.25f

/* (a tyre's sideways and lengthwise pushes act this share of the way up from the contact to the centre of mass's
height: the body rolls only 2-3 deg at up to 20 wu/s^2 sideways and never tips in a turn (measured); INFERRED) */
/* (1.0: at 0.95 the Mongoose rolled over in the 7.7 wu/s U-turn with the sliding grip raised; the measured trip
is a collision's) */
#define VP1_MONGOOSE_ROLL_ARM vp1_tuned(15, 1.0f)
/* (Halo 2's Warthog: 0.014 x 100 = 1.4 g sliding, half its grip - it slides 30-80 deg and keeps 3-5 wu/s) */
#define VP1_H2_SLIDE_SCALE vp1_tuned(14, 100.0f)
#define VP1_MONGOOSE_SLIDE_SCALE vp1_tuned(9, 55.0f)
/* (0.9, with the sliding grip raised) */
#define VP1_ROLL_ARM_DEFAULT 0.9f
#define VP1_ROLL_ARM vp1_tuned(7, VP1_ROLL_ARM_DEFAULT)
/* (hull impact stand-ins) */
#define VP1_IMPACT_LOSS 1.5f
#define VP1_IMPACT_SPIN 1.2f
#define VP1_IMPACT_KEEP 0.12f
/* (Ghost: yaw gain (1/s) so the hull trails a 90 deg/s camera by ~4 deg; the hull's turn limit; the speed kept
at the full turn; the acceleration available to change its velocity; its bank, radians of roll per rad/s of yaw
(13 deg at 150 deg/s) - INFERRED fits of the measured turns and bank */
#define VP1_GHOST_YAW_GAIN 22.0f
/* (Halo 2's Ghost lags its look ~4.5 updates through a swing - 50 % of a 44 deg step at 13-14
updates, 90 % at 18-19, a 150 deg U-turn's 90 % at 40-41 against the look's 37: a gain of ~7 a second;
INFERRED) */
#define VP1_H2_GHOST_YAW_GAIN 7.0f
#define VP1_H3_GHOST_YAW_LIMIT (147.0f * VP1_DEG)
#define VP1_H2_GHOST_YAW_LIMIT (150.0f * VP1_DEG)
#define VP1_GHOST_TURN_KEEP 0.37f
/* (the forward target is cut only near the turn limit - none at 70 % of it (it keeps 5.0 in a
90 deg/s swing), the whole cut at 95 % (1.85 wu/s measured in the 150 deg/s circle; an earlier power 6 held 2.48) -, and
the speed the cut takes goes at VP1_GHOST_CUT_RATE: the measured 5.3 -> 3.0 within 1.5 s; INFERRED) */
#define VP1_GHOST_CUT_FROM 0.70f
#define VP1_GHOST_CUT_TO 0.95f
/* (the speed the cut takes goes at this rate, wu/s^2: the tag's slide acceleration 3 took the U-turn's 5.0 to 2.2;
the measured ~3.0 wants ~2; INFERRED) */
#define VP1_GHOST_CUT_RATE 2.0f
#define VP1_GHOST_ACCELERATION_LIMIT 8.5f
/* (the hover's own damping of its up and down speed while its pads hold it, a second's: a landing bounces only 0.05-0.17
wu and settles in 54-83 updates; INFERRED) */
#define VP1_GHOST_HOVER_DAMPING 4.0f
#define VP1_GHOST_BANK 0.087f

/* the drive stand-in, per game and vehicle (measured tables): the speed curve from rest at a full stick (seconds, wu/s),
the part stick's plateaus (the engine's throttle 0..1 after its dead zone, wu/s), the reverse curve, the brake's and
the coast's decelerations (wu/s^2) */
struct vp1_drive
{
	float curve[12][2];
	short curve_count;
	float plateau[10][2];
	short plateau_count;
	float reverse[8][2];
	short reverse_count;
	float brake;
	float coast;
};

/* Halo 3 Warthog: 4.02 / 6.26 / 7.31 / 7.94 at 1-4 s, 8.2-8.6 at 5-6 s, 9.29 at 8 s, 9.57 at 9;
plateaus 0.3 -> 0.58, 0.4 -> 1.51, 0.6 -> 3.35, 0.9 -> 5.9, half 2.5, three-quarter 4.8 (keyed by the
engine's throttle there); brake ~8 (8.2-8.6 to 0 in 31-36 updates); coast 9.45 in 2.73 s; reverse
1.07 / 2.45 / 3.71 / 4.79 at 0.5 / 1 / 2 / 3 s */
static struct vp1_drive const vp1_h3_warthog =
{
	{ { 0, 0 }, { 1, 4.02f }, { 2, 6.26f }, { 3, 7.31f }, { 4, 7.94f }, { 5, 8.25f }, { 6, 8.6f }, { 8, 9.29f }, { 9, 9.57f }, { 12, 9.62f } }, 10,
	{ { 0, 0 }, { 0.03f, 0.58f }, { 0.17f, 1.51f }, { 0.31f, 2.5f }, { 0.45f, 3.35f }, { 0.66f, 4.8f }, { 0.86f, 5.9f }, { 0.97f, 6.6f }, { 1.0f, 99.0f } }, 9,
	{ { 0, 0 }, { 0.5f, 1.07f }, { 1, 2.45f }, { 2, 3.71f }, { 3, 4.79f }, { 5, 4.8f } }, 6,
	7.8f, 3.46f,
};

/* (wu/s^2 put back above the speed, wu/s: see the drive. Fitted on Sandtrap's lane from (-30, -50) heading +y, full
stick from rest, against the original on the same lane: without it the Warthog ran 8.31 -> 7.31 at 5 s and 9.24 -> 7.17
at 8 s, the Mongoose 8.07 -> 7.64 at 6 s; with 1.0 from 7.6 wu/s the Warthog runs 8.11 and 8.41 (9.60 at 9 s, the
original 9.91), with 0.7 from 6.8 the Mongoose 8.14 at 6 s) */
#define VP1_H3_WARTHOG_PUSH vp1_tuned(17, 1.0f)
#define VP1_H3_WARTHOG_PUSH_FROM 7.6f
#define VP1_H3_MONGOOSE_PUSH vp1_tuned(18, 0.7f)
#define VP1_H3_MONGOOSE_PUSH_FROM 6.8f

/* Halo 3 Mongoose: vehicles.md 2.56 / 4.43 / 6.12 / 7.68 / 7.78 at 1 / 2 / 3 / 5 / 8 s, highest 8.28; VP-15e plateaus 0.42
/ 1.27 / 2.56 / 6.03, half 2.05, three-quarter 3.75; brake 7.7 -> 0 in 42 updates; coast 8.1 in 2.05 s; reverse */
static struct vp1_drive const vp1_h3_mongoose =
{
	{ { 0, 0 }, { 1, 2.56f }, { 2, 4.43f }, { 3, 6.12f }, { 5, 7.68f }, { 8, 7.9f }, { 10, 8.28f }, { 14, 8.3f } }, 8,
	{ { 0, 0 }, { 0.03f, 0.42f }, { 0.17f, 1.27f }, { 0.31f, 2.05f }, { 0.45f, 2.56f }, { 0.66f, 3.75f }, { 0.86f, 6.03f }, { 0.97f, 6.8f }, { 1.0f, 99.0f } }, 9,
	{ { 0, 0 }, { 0.5f, 0.52f }, { 1, 1.22f }, { 2, 2.52f }, { 3, 3.07f }, { 4, 3.99f }, { 6, 4.0f } }, 7,
	5.6f, 3.83f,
};

/* Halo 2 Warthog: 3.73 / 4.82 / 6.58 / 7.40 at 1-4 s, another set 3.6 / 5.6 / 6.9, steady 6.7-7.65
(tag 7.65); plateaus 0.3 -> 0.30, 0.4 -> 0.53-0.60, 0.6 -> 2.1-2.3, 0.9 -> 3.5-3.9, half 1.48;
brake 6.41 -> 0.97 in 24 updates (the older handling was ~25 % harder); coast 6.7 to 0.25 in 68 updates; reverse 3.13 */
static struct vp1_drive const vp1_h2_warthog =
{
	{ { 0, 0 }, { 1, 3.75f }, { 2, 5.25f }, { 3, 6.65f }, { 4, 7.35f }, { 6, 7.65f }, { 9, 7.7f } }, 7,
	{ { 0, 0 }, { 0.03f, 0.30f }, { 0.17f, 0.57f }, { 0.31f, 1.48f }, { 0.45f, 2.2f }, { 0.86f, 3.7f }, { 0.97f, 4.4f }, { 1.0f, 99.0f } }, 8,
	{ { 0, 0 }, { 0.67f, 2.05f }, { 1.33f, 3.02f }, { 2, 3.13f }, { 4, 3.15f } }, 5,
	6.8f, 3.0f,
};

/* the Ghost's own (measured, both games): its acceleration from rest, its brake, its coast */
struct vp1_ghost_rates
{
	float acceleration;
	float brake;
	float coast;
};
/* (the tag's acceleration (Halo 3 6, Halo 2 as read) takes the place of the acceleration below when
it is read; the brake stays the fitted one: the tag's deceleration 8 as a straight ramp stops 5.07 wu/s in 19 updates
over 1.6 wu where retail took 25 updates and 2.1 wu - INFERRED) */
static struct vp1_ghost_rates const vp1_h3_ghost = { 5.6f, 6.1f, 7.6f };
static struct vp1_ghost_rates const vp1_h2_ghost = { 3.9f, 5.6f, 8.0f };

/* (tests: HALO_VEHPHYS1_TUNE="K:10,slide:40,..." overrides the INFERRED constants above by name - lateral, slide,
grip3w, grip3m, grip2w, letgo, regrip, rollarm - for fitting runs; the defaults otherwise) */
static real vp1_tuned(int which, real value)
{
	static char const *const keys[] = { "lateral", "slide", "grip3w", "grip3m", "grip2w", "letgo", "regrip", "rollarm", "drivekeep", "mslide",
		"oversteer", "mrebound", "rest", "mrest", "h2slide", "mroll", "h2scaled", "wpush", "mpush" };
	static real values[NUMBEROF(keys)];
	static int read = 0;
	static unsigned int have = 0;

	if (!read)
	{
		char const *text = getenv("HALO_VEHPHYS1_TUNE");
		int k;

		read = 1;
		for (k = 0; text && k < (int)NUMBEROF(keys); k++)
		{
			char const *at = strstr(text, keys[k]);

			/* (a whole key - "slide" is not "h2slide"'s or "mslide"'s tail) */
			while (at && at > text && at[-1] != ',')
				at = strstr(at + 1, keys[k]);
			if (at && at[strlen(keys[k])] == ':')
			{
				values[k] = (real)atof(at + strlen(keys[k]) + 1);
				have |= 1u << k;
				platform_log("vehphys1: tuned %s = %.3f", keys[k], values[k]);
			}
		}
	}
	return which >= 0 && which < (int)NUMBEROF(keys) && (have & (1u << which)) ? values[which] : value;
}

static int vp1_switch(boolean halo3)
{
	static int on[2] = { -1, -1 };
	int k = halo3 ? 1 : 0;

	if (on[k] < 0)
	{
		char const *value = getenv(halo3 ? "HALO_H3_VEHPHYS1" : "HALO_H2_VEHPHYS1");

		/* (Halo 2 OFF by default - with the steering clamp its Warthog swaps ends in an ordinary turn at
		speed (36 deg look step at 6.1 wu/s: slip 87, 0.13 wu/s left; U-turns to 0.06-0.08), and neither the earlier gain nor a
		steer grip of 1.0 / 0.8 cured it in test drives. HALO_H2_VEHPHYS1=1 turns it on; Halo 3 stays on unless 0) */
		on[k] = halo3 ? !(value && !atoi(value)) : (value && atoi(value) != 0);
		platform_log("vehphys1: %s handling %s", halo3 ? "Halo 3" : "Halo 2", on[k] ? "ON" : "OFF (B.2)");
	}
	return on[k];
}

static int vp1_part(char const *name)
{
	char const *value = getenv(name);

	return !(value && !atoi(value));
}

static int vp1_log_level(void)
{
	static int level = -1;

	if (level < 0)
		level = getenv("HALO_VEHPHYS1_LOG") ? atoi(getenv("HALO_VEHPHYS1_LOG")) : 0;
	return level;
}

/* which of this file's vehicles a definition is (by its tag's name: the Warthog's kinds, the Mongoose, the Ghost) */
static int vp1_kind_of_name(char const *name)
{
	char const *slash;

	if (!name)
		return VP1_NONE;
	slash = strrchr(name, '\\');
	slash = slash ? slash + 1 : name;
	if (strstr(slash, "turret") || strstr(slash, "_gun") || strstr(slash, "cannon"))
		return VP1_NONE;
	if (!strncmp(slash, "warthog", 7))
		return VP1_WARTHOG;
	if (!strncmp(slash, "mongoose", 8))
		return VP1_MONGOOSE;
	if (!strncmp(slash, "ghost", 5))
		return VP1_GHOST;
	return VP1_NONE;
}

/* (h2vp_definition_find) whether a Halo 3 level's vehicle definition is one of this file's, its handling on */
static boolean vp1_wants(long definition_index)
{
	return vp1_kind_of_name(tag_get_name(definition_index)) != VP1_NONE && vp1_switch(TRUE);
}

/* this file's kind of a vehicle whose handling is this file's (the game's switch on, a force model definition of
the right type), VP1_NONE otherwise */
static int vp1_kind(long definition_index, struct h2vp_definition const *d)
{
	int kind;

	if (!d)
		return VP1_NONE;
	kind = vp1_kind_of_name(tag_get_name(definition_index));
	if (kind == VP1_NONE || !vp1_switch(halo3_mode_active()))
		return VP1_NONE;
	if (kind == VP1_GHOST ? d->type != H2VP_VEHICLE_TYPE_SCOUT || d->antigrav_count <= 0 :
		d->type != H2VP_VEHICLE_TYPE_JEEP || d->friction_count <= 0)
	{
		return VP1_NONE;
	}
	return kind;
}

/* a Halo 3 vehicle driven by an AI stays on the older handling (the engine's jeep, the governor): no
Halo 3 AI driver has run on this model yet (the tests reached none). Player-driven and empty vehicles are this file's.
HALO_H3_VEHPHYS1_AI=1: AI drivers too */
static boolean vp1_ai_driven(long vehicle_index)
{
	static int ai = -1;
	struct unit_datum *vehicle, *driver;

	if (ai < 0)
		ai = getenv("HALO_H3_VEHPHYS1_AI") && atoi(getenv("HALO_H3_VEHPHYS1_AI"));
	if (ai || !halo3_mode_active() || !(vehicle = (struct unit_datum *)object_try_and_get(vehicle_index)) ||
		vehicle->unit.driver_object_index == NONE || !(driver = (struct unit_datum *)object_try_and_get(vehicle->unit.driver_object_index)))
	{
		return FALSE;
	}
	return driver->unit.player_index == NONE;
}

/* (h3_spec_vehicles.c's governor, h2_spec_play.c's caps) whether a vehicle's handling is this file's: those layers
leave it alone */
boolean vehphys1_handles(long vehicle_index)
{
	struct object_datum *object = object_try_and_get(vehicle_index);

	if (!object || object->object.type != _object_type_vehicle)
		return FALSE;
	return !vp1_ai_driven(vehicle_index) && vp1_kind(object->definition_index, h2vp_definition_find(object->definition_index, TRUE)) != VP1_NONE;
}

/* (h2_vehicle_physics_forget) nothing kept outside the force model's own slot */
void vehphys1_forget(long vehicle_index)
{
	(void)vehicle_index;
}

/* the body's angular damping (a second's): Halo 3's tags give a chassis damping of 0.65
(Warthog), 1.1 (Mongoose), 1.05 (Ghost) - the values h3_vehicles.c's reader keeps as the body's "linear" damping (its
"angular" 0.16 / 0.08); Halo 2's as read */
static real vp1_angular_damping(struct h2vp_definition const *d)
{
	return halo3_mode_active() ? d->linear_damping : d->angular_damping;
}

/* a table's value at x (pairs x, y ascending; held at its ends) */
static real vp1_table(float const (*table)[2], short count, real x)
{
	short k;

	if (count <= 0)
		return 0.0f;
	if (x <= table[0][0])
		return table[0][1];
	for (k = 1; k < count; k++)
	{
		if (x <= table[k][0])
		{
			real span = table[k][0] - table[k - 1][0];

			return span > 0.0f ? table[k - 1][1] + (table[k][1] - table[k - 1][1]) * (x - table[k - 1][0]) / span : table[k][1];
		}
	}
	return table[count - 1][1];
}

/* a curve's acceleration (wu/s^2) at speed v: the slope of the (time, speed) segment that speed lies on */
static real vp1_curve_acceleration(float const (*curve)[2], short count, real v)
{
	short k;

	for (k = 1; k < count; k++)
	{
		if (v < curve[k][1])
		{
			real dt = curve[k][0] - curve[k - 1][0];

			return dt > 0.0f ? (curve[k][1] - curve[k - 1][1]) / dt : 0.0f;
		}
	}
	return 0.0f;
}

static struct vp1_drive const *vp1_drive_of(int kind)
{
	if (kind == VP1_MONGOOSE)
		return &vp1_h3_mongoose;
	return halo3_mode_active() ? &vp1_h3_warthog : &vp1_h2_warthog;
}

/* the camera's (the driver's facing) angle off the nose, about the body's up (radians, + to the left) */
static real vp1_camera_angle(struct vehicle_datum const *vehicle, struct h2vp_step const *step)
{
	real_vector3d const *facing = &vehicle->unit.desired_facing_vector;
	real x = h2vp_dot(facing, &step->forward), y = h2vp_dot(facing, &step->left);

	if (vehicle->unit.driver_object_index == NONE || (fabs(x) < 0.0001f && fabs(y) < 0.0001f))
		return 0.0f;
	return (real)atan2(y, x);
}

/* angular acceleration of the body from an acceleration (per mass) at arm r: the tag's inertia (the vehicle's
rigid bodies, per its mass) when read, else into the step's torque for the stand-in's */
static void vp1_apply(struct h2vp_step *step, struct h2vp_definition const *d, real_vector3d const *r, real_vector3d const *a)
{
	real_vector3d tau;

	step->force.i += a->i;
	step->force.j += a->j;
	step->force.k += a->k;
	h2vp_cross(r, a, &tau);
	if (d->hull_shape_count > 0 && d->hull_mass > 0.0f)
	{
		/* (in the body's axes: forward, left, up; solved against I / m) */
		real b[3] = { h2vp_dot(&tau, &step->forward), h2vp_dot(&tau, &step->left), h2vp_dot(&tau, &step->up) };
		float const *m = d->hull_inertia;
		real i[9], det, x[3];
		int k;

		for (k = 0; k < 9; k++)
			i[k] = m[k] / d->hull_mass;
		det = i[0] * (i[4] * i[8] - i[5] * i[7]) - i[1] * (i[3] * i[8] - i[5] * i[6]) + i[2] * (i[3] * i[7] - i[4] * i[6]);
		if (fabs(det) > 1e-9f)
		{
			x[0] = (b[0] * (i[4] * i[8] - i[5] * i[7]) - i[1] * (b[1] * i[8] - i[5] * b[2]) + i[2] * (b[1] * i[7] - i[4] * b[2])) / det;
			x[1] = (i[0] * (b[1] * i[8] - i[5] * b[2]) - b[0] * (i[3] * i[8] - i[5] * i[6]) + i[2] * (i[3] * b[2] - b[1] * i[6])) / det;
			x[2] = (i[0] * (i[4] * b[2] - b[1] * i[7]) - i[1] * (i[3] * b[2] - b[1] * i[6]) + b[0] * (i[3] * i[7] - i[4] * i[6])) / det;
			h2vp_add_scaled(&step->angular_acceleration, &step->forward, x[0]);
			h2vp_add_scaled(&step->angular_acceleration, &step->left, x[1]);
			h2vp_add_scaled(&step->angular_acceleration, &step->up, x[2]);
			return;
		}
	}
	step->torque.i += tau.i;
	step->torque.j += tau.j;
	step->torque.k += tau.k;
}

/* Halo 3's wheel is a sphere at its marker, not a ray: its ground is the nearest surface the sphere reaches whose own
normal points up more than the tag's minimum slope (steeper faces are the hull's to collide with, never a wheel's
ground), and its compression is how far the sphere is into that surface, never more than its radius. HALO_H3_WHEEL_SPHERE=0: the
earlier ray along the body's down with its bump stops */
static boolean vp1_wheel_sphere_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *text = getenv("HALO_H3_WHEEL_SPHERE");

		on = !text || atoi(text) != 0;
	}
	return on;
}

static boolean vp1_wheel_sphere_ground(real_point3d const *center, real radius, real minimum_k, long vehicle_index, real_vector3d *n,
	real *compression)
{
	struct collision_feature_list features;
	real deepest = 0.0f;
	short type, index;
	boolean found = FALSE;

	if (!collision_get_features_in_sphere(_collision_test_for_bipeds_dead_flags, center, radius, 0.0f, radius, vehicle_index, &features))
		return FALSE;
	for (type = 0; type < NUMBER_OF_COLLISION_FEATURE_TYPES; type++)
	{
		for (index = 0; index < features.count[type]; index++)
		{
			real_plane3d plane;
			real depth;

			if (((type == _collision_feature_sphere && collision_sphere_test_point(&features.spheres[index], center, &depth, &plane)) ||
				(type == _collision_feature_cylinder && collision_cylinder_test_point(&features.cylinders[index], center, &depth, &plane)) ||
				(type == _collision_feature_prism && collision_prism_test_point(&features.prisms[index], center, &depth, &plane))) &&
				depth > deepest)
			{
				/* (the ground's normal is its surface's own, at an edge or a corner too - where that surface is among the
				features; the line from the edge otherwise) */
				if (type != _collision_feature_prism)
				{
					long surface_index = type == _collision_feature_sphere ? features.spheres[index].surface_index : features.cylinders[index].surface_index;
					long object_index = type == _collision_feature_sphere ? features.spheres[index].object_index : features.cylinders[index].object_index;
					short k;

					for (k = 0; k < features.count[_collision_feature_prism]; k++)
					{
						if (features.prisms[k].surface_index == surface_index && features.prisms[k].object_index == object_index)
						{
							plane.n = features.prisms[k].plane.n;
							break;
						}
					}
				}
				if (plane.n.k > minimum_k)
				{
					deepest = depth;
					*n = plane.n;
					found = TRUE;
				}
			}
		}
	}
	*compression = deepest;
	return found;
}

/* steering + the tyres + the springs + the drive: a wheeled vehicle's forces this update; *wheel_speed the wheels'
rolling speed (their animation); TRUE if any wheel touches */
static boolean vp1_jeep(struct h2vp_vehicle *s, struct vehicle_datum *vehicle, struct h2vp_step *step, long vehicle_index, int kind,
	boolean brake_control, real *wheel_speed)
{
	struct h2vp_definition const *d = s->definition;
	struct vp1_drive const *drive = vp1_drive_of(kind);
	boolean halo3 = halo3_mode_active();
	real gravity = global_gravity * TICKS_PER_SECOND * TICKS_PER_SECOND;
	real throttle = vehicle->unit.throttle.i;
	real_vector3d ground_forward = step->forward;
	real forward_speed, angle, target, maximum, rate, cosine, sine, total_share = 0.0f, powered_share = 0.0f;
	real grip, slide_grip, damping, omega, drive_acceleration = 0.0f, brake_acceleration = 0.0f, coast_acceleration = 0.0f;
	real front_x = 0.0f, rear_x = 0.0f, front_n = 0.0f, rear_n = 0.0f, wheelbase, steer_grip, grip_lock;
	real compression_sum = 0.0f, last_compression = 0.0f, depth, normal_cap;
	/* (each wheel past its bump stop: where, its ground's normal, its compression, its speed into the ground, its share) */
	struct { real_vector3d radius, n; real compression, into, share; } stops[H2VP_MAXIMUM_POINTS];
	long stop_count = 0;
	long compressed = 0;
	boolean reversing, braking, parked, touching = FALSE;
	boolean sphere = halo3 && vp1_wheel_sphere_on();
	long i;

	{
		static long logged[4] = { NONE, NONE, NONE, NONE };

		if (logged[kind] != (long)(size_t)s->definition)
		{
			logged[kind] = (long)(size_t)s->definition;
			platform_log("vehphys2: %s: ground friction %.3f depth %.3f damp %.3f moving %.4f maximum friction acceleration %.2f, %ld wheels",
				tag_get_name(vehicle->definition_index), d->ground_friction, d->ground_depth, d->ground_damp, d->ground_moving_friction,
				d->maximum_friction_acceleration, d->friction_count);
		}
		if (vp1_log_level() && logged[kind] == (long)(size_t)s->definition && (game_time_get() % 900) == 0)
		{
			platform_log("vehphys1: %s: hull mass %.1f shapes %ld inertia / mass %.4f %.4f %.4f (off %.4f %.4f %.4f) centre %.3f %.3f %.3f",
				tag_get_name(vehicle->definition_index), d->hull_mass, d->hull_shape_count, d->hull_inertia[0] / MAX(d->hull_mass, 1.0f),
				d->hull_inertia[4] / MAX(d->hull_mass, 1.0f), d->hull_inertia[8] / MAX(d->hull_mass, 1.0f), d->hull_inertia[1] / MAX(d->hull_mass, 1.0f),
				d->hull_inertia[2] / MAX(d->hull_mass, 1.0f), d->hull_inertia[5] / MAX(d->hull_mass, 1.0f), d->hull_center[0], d->hull_center[1], d->hull_center[2]);
		}
	}
	ground_forward.k = 0.0f;
	if (h2vp_normalize(&ground_forward) == 0.0f)
		ground_forward = step->forward;
	forward_speed = h2vp_dot(&step->velocity, &step->forward);

	/* the grips: Halo 3 the tag's ground friction x the surface's; Halo 2 its own (INFERRED); sliding
	the tag's moving friction x VP1_SLIDE_SCALE (INFERRED) */
	grip = halo3 ? d->ground_friction * VP1_SURFACE_FRICTION : VP1_H2_GRIP;
	slide_grip = MIN(grip, d->ground_moving_friction * (!halo3 ? VP1_H2_SLIDE_SCALE : kind == VP1_MONGOOSE ? VP1_MONGOOSE_SLIDE_SCALE : VP1_SLIDE_SCALE));
	/* (its wheelbase: the steering points' mean place along the body against the others') */
	for (i = 0; i < d->friction_count; i++)
	{
		if (TEST_FLAG(d->friction[i].flags, _h2vp_friction_front_turning_bit))
			front_x += d->friction[i].position[0], front_n += 1.0f;
		else
			rear_x += d->friction[i].position[0], rear_n += 1.0f;
	}
	wheelbase = front_n > 0.0f && rear_n > 0.0f ? (real)fabs(front_x / front_n - rear_x / rear_n) : 1.3f;
	wheelbase = MAX(wheelbase, 0.3f);

	/* the steering angle from the camera's angle off the nose (no driver: straight), no further than the grip
	holds at this speed */
	angle = vp1_camera_angle(vehicle, step);
	reversing = forward_speed < -0.3f || (throttle < -0.005f && forward_speed < 0.3f);
	maximum = (d->turn_angles[0] > 1.0f ? d->turn_angles[0] : 60.0f) * VP1_DEG;
	steer_grip = !halo3 ? VP1_H2_WARTHOG_STEER_GRIP : kind == VP1_MONGOOSE ? VP1_H3_MONGOOSE_STEER_GRIP : VP1_H3_WARTHOG_STEER_GRIP;
	grip_lock = (real)atan(steer_grip * grip * gravity * wheelbase / MAX(forward_speed * forward_speed, 0.01f));
	{
		/* (the wheels turn with the angle at full lock's gain at every speed and stop at the grip's lock -
		an earlier version scaled the gain down with the lock, so a step at speed ended on a long tail) */
		real lock = MIN(maximum, grip_lock);

		target = PIN(angle / (halo3 ? VP1_FULL_LOCK_ANGLE : VP1_H2_FULL_LOCK_ANGLE) * maximum, -lock, lock) * (reversing ? -1.0f : 1.0f);
		/* (tests: HALO_VEHPHYS1_TUNE=h2scaled:1 - Halo 2 on the earlier gain, the lock's share of the angle) */
		if (!halo3 && vp1_tuned(16, 0.0f) > 0.5f)
			target = PIN(angle / VP1_H2_FULL_LOCK_ANGLE, -1.0f, 1.0f) * lock * (reversing ? -1.0f : 1.0f);
	}
	rate = (d->turn_rate > 1.0f ? d->turn_rate : 540.0f) * VP1_DEG * H2VP_DT;
	if (target > s->steering_angle + rate)
		s->steering_angle += rate;
	else if (target < s->steering_angle - rate)
		s->steering_angle -= rate;
	else
		s->steering_angle = target;
	cosine = (real)cos(s->steering_angle);
	sine = (real)sin(s->steering_angle);
	step->steering = s->steering_angle;

	/* the drive: forward to the part stick's plateau along the measured curve; backward by the reverse
	curve; braking when the stick is against the motion; coasting released; parked when slow and released */
	braking = brake_control || (throttle < -0.005f && forward_speed > 0.5f) || (throttle > 0.005f && forward_speed < -0.5f);
	parked = !braking && fabs(throttle) < 0.005f && fabs(forward_speed) < 0.3f && h2vp_length(&step->velocity) < 0.5f;
	if (braking)
		brake_acceleration = drive->brake;
	else if (throttle > 0.005f)
	{
		/* (never past the curve's last speed - downhill at a full stick the coast takes it back) */
		real plateau = MIN(vp1_table(drive->plateau, drive->plateau_count, MIN(throttle, 1.0f)), drive->curve[drive->curve_count - 1][1]);
		real a = vp1_curve_acceleration(drive->curve, drive->curve_count, MAX(forward_speed, 0.0f));

		/* (Halo 3: the curve's upper part was timed on Sandtrap's lane, whose bumps and rises had already taken their
		share of the engine's push; this engine's lane takes its own share again. So near the top of the curve the
		push the lane took is put back - found by driving the same lane from the same start in both games) */
		if (halo3)
			a += (kind == VP1_MONGOOSE ? VP1_H3_MONGOOSE_PUSH : VP1_H3_WARTHOG_PUSH) *
				PIN((forward_speed - (kind == VP1_MONGOOSE ? VP1_H3_MONGOOSE_PUSH_FROM : VP1_H3_WARTHOG_PUSH_FROM)) / 0.3f, 0.0f, 1.0f);

		/* (faded over the last 0.3 wu/s below the plateau; none above it: the coast takes it back down) */
		/* (Halo 2's lane climbs and rolls: its curve was measured on it - the drive x VP1_H2_DRIVE_GAIN, INFERRED) */
		drive_acceleration = a * PIN((plateau - forward_speed) / 0.3f, 0.0f, 1.0f) * (halo3 ? 1.0f : VP1_H2_DRIVE_GAIN);
		if (forward_speed > plateau + 0.05f)
			coast_acceleration = drive->coast * PIN((forward_speed - plateau) / 0.5f, 0.0f, 1.0f);
	}
	else if (throttle < -0.005f)
	{
		real asked = vp1_table(drive->reverse, drive->reverse_count, 99.0f) * MIN(-throttle, 1.0f);
		real a = vp1_curve_acceleration(drive->reverse, drive->reverse_count, MAX(-forward_speed, 0.0f));

		drive_acceleration = -a * PIN((asked + forward_speed) / 0.3f, 0.0f, 1.0f);
	}
	else if (!parked)
		coast_acceleration = drive->coast;
	if (halo3)
	{
		/* (a stalled Halo 3 vehicle, h3_vehicle_stall.c: no drive; it rolls on, then slows at its measured rate) */
		boolean h3_vehicle_stall_slowing(long vehicle_index, real *deceleration);
		real slowing;

		if (h3_vehicle_stall_slowing(vehicle_index, &slowing))
		{
			drive_acceleration = 0.0f;
			if (!braking)
				coast_acceleration = parked ? 0.0f : slowing;
		}
	}

	s->vp1_depth = MAX(d->ground_depth, 0.05f);
	damping = d->ground_damp > 0.5f && d->ground_damp < 3.0f ? VP1_DAMPING_PER_DAMP2 * d->ground_damp * d->ground_damp :
		halo3 ? VP1_H3_DAMPING : VP1_H2_DAMPING;
	/* (no wheel's spring pushes more than the tag's maximum normal force contribution x its share of
	the weight (Warthog 2.2, Mongoose 2.0); past it the wheel's bump stop and the body's take the rest. Not read (0) or not
	plausible: no cap) */
	normal_cap = d->maximum_friction_acceleration > 1.0f && d->maximum_friction_acceleration < 10.0f ? d->maximum_friction_acceleration * gravity : 1e9f;
	depth = MAX(d->ground_depth, 0.05f);
	omega = (real)sqrt(gravity / depth);
	for (i = 0; i < d->friction_count; i++)
	{
		total_share += d->friction[i].fraction;
		if (TEST_FLAG(d->friction[i].flags, _h2vp_friction_powered_bit))
			powered_share += d->friction[i].fraction;
	}
	if (total_share <= 0.0f)
		return FALSE;
	if (powered_share <= 0.0f)
		powered_share = total_share;

	s->contact_flags = 0;
	for (i = 0; i < d->friction_count; i++)
	{
		struct h2vp_friction_point const *f = &d->friction[i];
		real share = f->fraction / total_share;
		boolean powered = TEST_FLAG(f->flags, _h2vp_friction_powered_bit) != 0;
		real_point3d point;
		real_vector3d radius, velocity, roll;
		struct collision_result ground;
		real_vector3d probe, ground_normal;
		real compression = 0.0f;
		boolean wheel_touching = FALSE, sliding = FALSE, grounded;

		h2vp_point_world(vehicle, step, f->position, &point);
		vector_from_points3d(&step->center, &point, &radius);
		h2vp_point_velocity(step, &radius, &velocity);
		roll = step->forward;
		if (TEST_FLAG(f->flags, _h2vp_friction_front_turning_bit) || TEST_FLAG(f->flags, _h2vp_friction_rear_turning_bit))
		{
			real turned = TEST_FLAG(f->flags, _h2vp_friction_front_turning_bit) ? sine : -sine;

			roll.i = step->forward.i * cosine + step->left.i * turned;
			roll.j = step->forward.j * cosine + step->left.j * turned;
			roll.k = step->forward.k * cosine + step->left.k * turned;
		}
		if (sphere)
			grounded = f->radius > 0.0f && vp1_wheel_sphere_ground(&point, f->radius, d->slope[1], vehicle_index, &ground_normal, &compression);
		else
		{
			/* (the ground along the body's down from the wheel's centre, within its radius and the spring's reach) */
			probe = step->up;
			h2vp_scale(&probe, -(f->radius + depth));
			grounded = f->radius > 0.0f && collision_test_vector(_collision_test_for_bipeds_dead_flags, &point, &probe, vehicle_index, &ground);
			if (grounded)
			{
				compression = PIN((f->radius + depth) * (1.0f - ground.t), 0.0f, f->radius + depth);
				ground_normal = ground.plane.n;
			}
		}
		if (grounded)
		{
			real_vector3d const *n = &ground_normal;
			real normal_velocity = h2vp_dot(&velocity, n);
			real damp = 2.0f * damping * omega * normal_velocity;
			real normal, grip_normal;

			if (sphere)
			{
				/* (Halo 3's spring: the tag's spring constant is the compression at which one wheel carries the whole
				weight, its damping takes the wheel's speed along the ground's normal; the push is the whole body's, not the
				wheel's share, and is not held at zero - a wheel leaving the ground fast pulls the body down. The spring's
				part of the grip is capped by the tag's maximum friction acceleration) */
				compression = PIN(compression, 0.001f, f->radius);
				normal = gravity * compression / depth - (d->ground_damp > 0.0f ? d->ground_damp : 1.0f) * normal_velocity;
				grip_normal = d->maximum_friction_acceleration > 0.0f ? MIN(normal, d->maximum_friction_acceleration) : normal;
				if (normal <= 0.0f)
				{
					real_vector3d pull = *n;

					h2vp_scale(&pull, normal);
					vp1_apply(step, d, &radius, &pull);
				}
			}
			else
			{
				/* (the damper takes at most half the point's speed into the ground in an update) */
				damp = PIN(damp, -0.5f * (real)fabs(normal_velocity) * TICKS_PER_SECOND, 0.5f * (real)fabs(normal_velocity) * TICKS_PER_SECOND);
				/* (the cap on the spring's push alone: capping the damper too let a landing keep its speed - the drops came back
				livelier, 0.70 of a 1 wu drop's impact against 0.57) */
				normal = share * (MIN(gravity * compression / depth, normal_cap) - damp);
				grip_normal = normal;
			}
			/* (what the suspension's look reads: at rest in by the spring constant either way) */
			last_compression = sphere ? compression + depth * (1.0f - share) : compression;
			if (!sphere && compression > depth + VP1_TRAVEL && stop_count < H2VP_MAXIMUM_POINTS)
			{
				stops[stop_count].radius = radius;
				stops[stop_count].n = *n;
				stops[stop_count].compression = compression;
				stops[stop_count].into = normal_velocity;
				stops[stop_count].share = share;
				stop_count++;
			}

			if (normal > 0.0f)
			{
				real_vector3d direction = roll, side, planar, force;
				real slope_factor, limit, along, across, want_along, want_across, slip, magnitude;

				wheel_touching = TRUE;
				touching = TRUE;
				step->touching_friction++;
				h2vp_add_scaled(&direction, n, -h2vp_dot(&direction, n));
				if (h2vp_normalize(&direction) == 0.0f)
					direction = step->forward;
				h2vp_cross(n, &direction, &side);
				planar = velocity;
				h2vp_add_scaled(&planar, n, -normal_velocity);
				along = h2vp_dot(&planar, &direction);
				across = h2vp_dot(&planar, &side);
				/* (full grip to the tag's first slope, none past the second) */
				slope_factor = d->slope[0] > d->slope[1] ? 1.0f - PIN((d->slope[0] - n->k) / (d->slope[0] - d->slope[1]), 0.0f, 1.0f) : 1.0f;
				/* (sliding past the point's threshold - sideways, or the whole speed with the wheels locked; back to grip
				under 80 % of it) */
				slip = braking && brake_control ? h2vp_length(&planar) : (real)fabs(across);
				/* (once sliding, a wheel grips again only when its slip is well under the threshold: the swing past the
				camera after a U-turn, the measured 60-80 deg overshoot) */
				/* (Halo 2's rear grips again sooner - at 80 % of its threshold: with the clamp's lock at speed it spun
				to a stop in its 45 deg step at 6 wu/s (slip 90, 0.1 wu/s left); at 0.8 it slides 39 deg and keeps 4.8, the measured
				69 / 4.9; INFERRED) */
				sliding = TEST_FLAG(s->vp1_sliding, i) ? slip > (halo3 ? VP1_REGRIP : VP1_H2_REGRIP) * f->moving_velocity_difference :
					slip > f->moving_velocity_difference;
				limit = (sliding ? slide_grip * normal : grip * grip_normal) * slope_factor;
				/* (the tyre's wants: sideways, its speed off; along, the drive / brake / coast / parked hold) */
				want_across = -across * VP1_LATERAL_STIFFNESS * share;
				if (parked)
					want_along = -along * share * TICKS_PER_SECOND * 0.5f;
				else if (brake_acceleration > 0.0f)
					want_along = -(along > 0.0f ? 1.0f : -1.0f) * MIN(brake_acceleration, (real)fabs(along) * TICKS_PER_SECOND) * share;
				else
				{
					want_along = powered ? drive_acceleration * f->fraction / powered_share : 0.0f;
					if (coast_acceleration > 0.0f)
						want_along -= (along > 0.0f ? 1.0f : -1.0f) * MIN(coast_acceleration, (real)fabs(along) * TICKS_PER_SECOND) * share;
				}
				/* (the friction circle, sideways first: a tyre turning hard has little left to drive with - the speed a big
				turn scrubs) */
				{
					/* (a gripping driven wheel keeps up to VP1_DRIVE_KEEP of its grip for the drive: the forward U-turn from
					rest gains speed as it turns, measured 0.4 / 1.4 / 2.4 / 3.1 wu/s; a sliding one none - its slide is sideways
					first, so a full stick does not push the car through the slide) */
					real keep = powered && !sliding && drive_acceleration != 0.0f ? MIN((real)fabs(want_along), VP1_DRIVE_KEEP * limit) : 0.0f;
					real side_room = (real)sqrt(MAX(limit * limit - keep * keep, 0.0f));

					/* (power oversteer - a driven rear wheel whose drive and side load together ask
					more than its grip lets go, onto the sliding grip; it grips again under VP1_REGRIP of its threshold.
					Halo 3 only: Halo 2's Warthog slides 30-80 deg in its U-turns but keeps 3-5 wu/s - with the
					let-go it spun to a stop. INFERRED) */
					if (halo3 && !sliding && powered && !TEST_FLAG(f->flags, _h2vp_friction_front_turning_bit) && drive_acceleration > 0.0f &&
						(real)fabs(want_across) > side_room * vp1_tuned(10, 1.0f))
					{
						sliding = TRUE;
						limit = slide_grip * slope_factor * normal;
						keep = 0.0f;
						side_room = limit;
					}

					want_across = PIN(want_across, -side_room, side_room);
					magnitude = (real)sqrt(MAX(limit * limit - want_across * want_across, 0.0f));
					want_along = PIN(want_along, -magnitude, magnitude);
				}
				force = *n;
				h2vp_scale(&force, normal);
				vp1_apply(step, d, &radius, &force);
				{
					/* (the tyre's pushes at VP1_ROLL_ARM of the way up to the centre of mass's height) */
					real_vector3d arm = radius, push = direction;

					h2vp_add_scaled(&arm, &step->up, -h2vp_dot(&radius, &step->up) * (kind == VP1_MONGOOSE ? VP1_MONGOOSE_ROLL_ARM : VP1_ROLL_ARM));
					h2vp_scale(&push, want_along);
					h2vp_add_scaled(&push, &side, want_across);
					vp1_apply(step, d, &arm, &push);
				}
				if (sliding)
					step->sliding++;
				else
					step->gripping++;
				/* (its rolling or grinding sound: its speed over the ground, its sideways slip past its threshold) */
				if (h3_level_direct_loaded())
					h3_sound1_vehicle_contact(vehicle_index, &ground.point, ground.object_index, ground.material_index, ground.material_type,
						h2vp_length(&planar), MAX((real)fabs(across) - f->moving_velocity_difference, 0.0f), TRUE);
				if (vp1_log_level() >= 2 && (game_time_get() % 5) == 0)
				{
					platform_log("vehphys1 wheel %lx t%ld %ld: c %.3f N %.2f nk %.2f along %.2f across %.2f F %.2f %.2f lim %.2f %s", (unsigned long)vehicle_index,
						(long)game_time_get(), i, compression, normal, n->k, along, across, want_along, want_across, limit, sliding ? "SLIDE" : "grip");
				}
			}
		}
		SET_FLAG(s->vp1_sliding, i, sliding);
		s->vp1_compression[i] = wheel_touching ? last_compression : 0.0f;
		if (wheel_touching)
			compression_sum += last_compression, compressed++;
		if (!wheel_touching || sliding)
			s->contact_flags |= 1UL << i;
	}
	/* (bottomed: the body's speed into the ground at its centre turned back, VP1_*_BOTTOM_RESTITUTION of it. Not with
	Halo 3's sphere wheels: their springs and the hull's own collision take a landing - with this stop on top a 4 wu drop
	rolled the Warthog onto its roof) */
	if (compressed >= 3 && !sphere)
	{
		real into = h2vp_dot(&step->velocity, &step->up);

		/* (by where this update takes it: the stand-in's hull points are 0.16 under the wheels' spheres' bottoms) */
		if (into < 0.0f && compression_sum / compressed - into * H2VP_DT > depth + VP1_TRAVEL)
		{
			stop_count = 0;
			/* (the Mongoose its own - its measured rebound 1.19 / 1.35 / 1.44 wu/s from 1 / 2 / 4 wu, below the
			Warthog's 1.48 / 1.65; INFERRED) */
			real restitution = !halo3 ? VP1_H2_BOTTOM_RESTITUTION : kind == VP1_MONGOOSE ? vp1_tuned(13, VP1_MONGOOSE_BOTTOM_RESTITUTION) :
				vp1_tuned(12, VP1_H3_BOTTOM_RESTITUTION);
			real rebound = !halo3 ? VP1_H2_BOTTOM_REBOUND : kind == VP1_MONGOOSE ? vp1_tuned(11, VP1_MONGOOSE_BOTTOM_REBOUND) : VP1_H3_BOTTOM_REBOUND;
			real back = MIN(-into * restitution, rebound);

			h2vp_add_scaled(&step->force, &step->up, (back - into) * TICKS_PER_SECOND);
		}
	}
	/* (the wheels' own bump stops, while the body's did not act and the wheels' mean is short of the stop: one side
	sinking, not a level landing) */
	if (compressed > 0 && compression_sum / compressed > depth + VP1_TRAVEL)
		stop_count = 0;
	for (i = 0; i < stop_count; i++)
	{
		real stop = gravity * VP1_BUMP_STOP * (stops[i].compression - depth - VP1_TRAVEL) / depth;
		real_vector3d push = stops[i].n;

		if (stops[i].into < 0.0f)
			stop -= stops[i].into * TICKS_PER_SECOND * 0.5f;
		h2vp_scale(&push, stops[i].share * stop);
		vp1_apply(step, d, &stops[i].radius, &push);
	}
	*wheel_speed = forward_speed;
	return touching;
}

/* (without this the Mongoose's suspension arms never moved) a Halo 3 Warthog's or Mongoose's
suspension overlays (h2_vehicles.c gives them no stand-in mass point) from its own wheels: each overlay's wheel by its
animation's name (left / right, front / back) - the friction point on that side and end -, its frame the wheel's spring
compression over twice the ground depth (at rest half way; off the ground the first frame, hanging), eased as
vehicles.c eases its own (INFERRED: the overlay's frames span its arm's travel) */
static void vp1_suspension_write(struct vehicle_datum *vehicle, struct h2vp_vehicle const *s)
{
	struct object_definition *definition;
	struct animation_graph *graph;
	struct h2vp_definition const *d = s->definition;
	/* (vehicles.c's vehicle block: the steering screen 0x18, 0x44 unused, the animations' and the suspensions' blocks) */
	struct vp1_vehicle_animation { byte screen[0x18]; byte unused[0x44]; struct tag_block animations; struct tag_block suspensions; } *block;
	struct vp1_vehicle_suspension { short mass_point_index; short animation_index; real extension; real compression; byte unused[8]; } *suspension;
	long k, i;

	if (!h2vp.halo3 || !d || d->type != H2VP_VEHICLE_TYPE_JEEP || vp1_kind(vehicle->definition_index, d) == VP1_NONE)
		return;
	definition = object_definition_get(vehicle->definition_index);
	if (definition->object.animation_graph.index == NONE)
		return;
	graph = animation_graph_definition_get(definition->object.animation_graph.index);
	if (graph->vehicle_animations.count < 1 || !(block = TAG_BLOCK_GET_ELEMENT(&graph->vehicle_animations, 0, struct vp1_vehicle_animation)))
		return;
	for (k = 0; k < block->suspensions.count && k < (long)NUMBEROF(vehicle->vehicle.suspension); k++)
	{
		char const *name;
		int left, front;
		long best = NONE;
		real value, current;

		suspension = TAG_BLOCK_GET_ELEMENT(&block->suspensions, k, struct vp1_vehicle_suspension);
		if (!suspension || suspension->mass_point_index != NONE || suspension->animation_index < 0 ||
			suspension->animation_index >= graph->animations.count)
		{
			continue;
		}
		name = TAG_BLOCK_GET_ELEMENT(&graph->animations, suspension->animation_index, struct animation)->name;
		left = strstr(name, "left") ? 1 : strstr(name, "right") ? 0 : -1;
		front = strstr(name, "front") ? 1 : strstr(name, "back") ? 0 : -1;
		if (left < 0 || front < 0)
			continue;
		for (i = 0; i < d->friction_count; i++)
		{
			if ((d->friction[i].position[1] > 0.0f) == (left != 0) && (d->friction[i].position[0] > 0.0f) == (front != 0))
				best = i;
		}
		if (best == NONE)
			continue;
		value = PIN(s->vp1_compression[best] / (2.0f * MAX(s->vp1_depth, 0.05f)), 0.0f, 1.0f);
		current = vehicle->vehicle.suspension[k] == 0xFF ? 1.0f : vehicle->vehicle.suspension[k] * (1.0f / 255.0f);
		vehicle->vehicle.suspension[k] = (byte)PIN((value + current) * 0.5f * 255.0f + 0.5f, 0.0f, 255.0f);
	}
}

/* the Ghost's controller - its forces and yaw */
static void vp1_ghost(struct h2vp_vehicle *s, struct vehicle_datum *vehicle, struct h2vp_step *step, long vehicle_index, boolean braking_control)
{
	struct h2vp_definition const *d = s->definition;
	boolean halo3 = halo3_mode_active();
	struct vp1_ghost_rates const *rates = halo3 ? &vp1_h3_ghost : &vp1_h2_ghost;
	real ground = s->ground, angle, yaw_limit, yaw_rate, yaw_target, turn, boost, power = vehicle->unit.seat_power[0];
	real forward_speed, left_speed, stick_forward, stick_left, target_forward, target_left, a_forward, a_left, a_length, limit;
	real cosine, sine, cut, acceleration, slide_gain, slide_loss;

	(void)vehicle_index;
	/* (the tag's acceleration and slide acceleration / deceleration where read) */
	acceleration = d->speed[2] > 1.0f && d->speed[2] < 30.0f ? d->speed[2] : rates->acceleration;
	slide_gain = d->slide[2] > 0.5f && d->slide[2] < 30.0f ? d->slide[2] : 3.0f;
	slide_loss = d->slide[3] > 0.5f && d->slide[3] < 30.0f ? d->slide[3] : VP1_GHOST_ACCELERATION_LIMIT;
	if (ground <= 0.0f || step->up.k < 0.2f)
		return;
	/* the yaw: toward the camera, at most its limit, parked too */
	angle = vp1_camera_angle(vehicle, step);
	yaw_limit = halo3 ? VP1_H3_GHOST_YAW_LIMIT : VP1_H2_GHOST_YAW_LIMIT;
	yaw_rate = h2vp_dot(&step->angular_velocity, &step->up);
	yaw_target = vehicle->unit.driver_object_index != NONE ? PIN(angle * (halo3 ? VP1_GHOST_YAW_GAIN : VP1_H2_GHOST_YAW_GAIN), -yaw_limit, yaw_limit) : 0.0f;
	h2vp_add_scaled(&step->angular_acceleration, &step->up, (yaw_target - yaw_rate) / H2VP_DT * ground * power);
	/* its bank into the turn (12-20 deg measured in its circle; INFERRED spring toward it) */
	{
		real roll = (real)atan2(step->left.k, step->up.k);
		real roll_rate = h2vp_dot(&step->angular_velocity, &step->forward);
		real bank = -PIN(yaw_rate, -yaw_limit, yaw_limit) * VP1_GHOST_BANK;

		/* (roll + about the forward axis lifts the left side: a left turn (yaw +) banks the left side down) */
		h2vp_add_scaled(&step->angular_acceleration, &step->forward, ((bank - roll) * 40.0f - roll_rate * 9.0f) * ground * power);
	}
	/* the drive: the stick in the camera's frame (the Ghost strafes with LX), at its caps; the forward target cut while
	it turns (5 -> ~1.9 at the full turn) */
	cosine = (real)cos(angle);
	sine = (real)sin(angle);
	stick_forward = vehicle->unit.throttle.i * cosine - vehicle->unit.throttle.j * sine;
	stick_left = vehicle->unit.throttle.i * sine + vehicle->unit.throttle.j * cosine;
	boost = h2_vehicle_boost_scale(vehicle->unit.driver_object_index != NONE ? vehicle_index : NONE);
	if (halo3 && vehicle->unit.driver_object_index != NONE && !__extension__ ({ boolean h3_vehicle_stalled(long); h3_vehicle_stalled(vehicle_index); }))
	{
		struct unit_datum *driver = (struct unit_datum *)object_try_and_get(vehicle->unit.driver_object_index);

		/* (LT held -> 8.75-9.0 wu/s) */
		if (driver && (TEST_FLAG(driver->unit.control_flags, _unit_control_crouch_modifier_bit) ||
			TEST_FLAG(driver->unit.control_flags, _unit_control_throw_grenade_bit)))
		{
			boost = 9.0f / MAX(d->speed[0], 1.0f);
		}
	}
	turn = PIN((real)fabs(yaw_rate) / yaw_limit, 0.0f, 1.0f);
	/* (the cut only near the hull's turn limit: 5.0 kept in a 90 deg/s swing, ~1.9 at the full turn) */
	cut = PIN((turn - VP1_GHOST_CUT_FROM) / (VP1_GHOST_CUT_TO - VP1_GHOST_CUT_FROM), 0.0f, 1.0f);
	target_forward = stick_forward * (stick_forward >= 0.0f ? d->speed[0] * boost * (1.0f - (1.0f - VP1_GHOST_TURN_KEEP) * cut) : d->speed[1]);
	target_left = stick_left * (stick_left >= 0.0f ? d->slide[0] : d->slide[1]);
	if (braking_control)
		target_forward = target_left = 0.0f;
	forward_speed = h2vp_dot(&step->velocity, &step->forward);
	left_speed = h2vp_dot(&step->velocity, &step->left);
	a_forward = (target_forward - forward_speed) / H2VP_DT;
	a_left = (target_left - left_speed) / H2VP_DT;
	/* (its rates: speeding up at its acceleration - more for a boost -, slowing at its brake against the stick, its
	coast released; the whole push at most VP1_GHOST_ACCELERATION_LIMIT (its slide)) */
	if (fabs(target_forward) > fabs(forward_speed) && target_forward * forward_speed >= 0.0f)
		limit = acceleration * (boost > 1.01f ? 1.6f : 1.0f);
	else if (fabs(vehicle->unit.throttle.i) < 0.05f && fabs(vehicle->unit.throttle.j) < 0.05f)
		limit = rates->coast;
	else if (cut > 0.0f && stick_forward > 0.0f && !braking_control)
		limit = VP1_GHOST_CUT_RATE;
	else
		limit = rates->brake;
	a_forward = PIN(a_forward, -limit, limit);
	/* (sideways: gaining a strafe at the tag's slide acceleration, losing a slide at its slide deceleration) */
	a_left = fabs(target_left) > fabs(left_speed) && target_left * left_speed >= 0.0f ? PIN(a_left, -slide_gain, slide_gain) :
		PIN(a_left, -slide_loss, slide_loss);
	a_length = (real)sqrt(a_forward * a_forward + a_left * a_left);
	if (turn > 0.2f && a_length > slide_loss)
	{
		a_forward *= slide_loss / a_length;
		a_left *= slide_loss / a_length;
	}
	h2vp_add_scaled(&step->force, &step->forward, a_forward * ground * power);
	h2vp_add_scaled(&step->force, &step->left, a_left * ground * power);
	h2vp_add_scaled(&step->force, &step->up, -h2vp_dot(&step->velocity, &step->up) * (halo3 ? VP1_GHOST_HOVER_DAMPING : 2.0f) * ground);
}

/* hull impacts (INFERRED stand-in): after the physics' step, a hull impact keeps no rebound and gains no tumbling spin */
static void vp1_impact(struct h2vp_vehicle *s, struct vehicle_datum *vehicle, real_vector3d const *before_velocity,
	real_vector3d const *before_angular, boolean hull_touching)
{
	real_vector3d travel = *before_velocity, after_h, before_h;
	real speed_before, along_after, loss;

	if (!vp1_part("HALO_VEHPHYS1_IMPACT"))
		return;
	if (s->vp1_impact_ticks > 0)
		s->vp1_impact_ticks--;
	/* (the horizontal travel: a landing takes the vertical speed, not this) */
	travel.k = 0.0f;
	speed_before = h2vp_normalize(&travel);
	if (speed_before <= 0.0f)
		return;
	along_after = h2vp_dot(&vehicle->object.translational_velocity, &travel);
	loss = (speed_before - along_after) * TICKS_PER_SECOND;
	/* (Halo 3 only (no wall hits were measured on Halo 2): a hull hit taking a quarter or more of the speed - a
	scrape over Coagulation's bumps had stopped its Warthog dead) */
	if (halo3_mode_active() && hull_touching && loss > VP1_IMPACT_LOSS && loss > 0.25f * speed_before * TICKS_PER_SECOND &&
		s->vp1_impact_ticks == 0)
	{
		/* (a dead stop: 7.09 -> 0.83 -> 0.07 wu/s in a measured trial - the horizontal speed kept x VP1_IMPACT_KEEP for two
		updates, no rebound) */
		s->vp1_impact_ticks = 3;
		if (vp1_log_level())
			platform_log("vehphys1 %lx t%ld: impact, %.2f wu/s lost (%.2f -> %.2f)", (unsigned long)s->vehicle, (long)game_time_get(), loss,
				speed_before * TICKS_PER_SECOND, along_after * TICKS_PER_SECOND);
	}
	/* (a hard landing on the hull: no tumbling spin from it either - retail lands level, tilt < 10 deg) */
	if (hull_touching && (vehicle->object.translational_velocity.k - before_velocity->k) * TICKS_PER_SECOND > 2.0f && s->vp1_impact_ticks == 0)
		s->vp1_impact_ticks = 1;
	if (s->vp1_impact_ticks >= 2)
	{
		vehicle->object.translational_velocity.i *= VP1_IMPACT_KEEP;
		vehicle->object.translational_velocity.j *= VP1_IMPACT_KEEP;
		if (vehicle->object.translational_velocity.k > 0.0f)
			vehicle->object.translational_velocity.k *= VP1_IMPACT_KEEP;
	}
	if (s->vp1_impact_ticks > 0)
	{
		/* (the roll / pitch spin: none gained past VP1_IMPACT_SPIN rad/s) */
		real_vector3d const *up = &vehicle->object.up;
		real limit = VP1_IMPACT_SPIN / TICKS_PER_SECOND, length;

		after_h = vehicle->object.angular_velocity;
		h2vp_add_scaled(&after_h, up, -h2vp_dot(&after_h, up));
		before_h = *before_angular;
		h2vp_add_scaled(&before_h, up, -h2vp_dot(&before_h, up));
		length = h2vp_length(&after_h);
		if (length > limit && length > h2vp_length(&before_h))
		{
			real keep = MAX(limit, h2vp_length(&before_h)) / length;

			h2vp_add_scaled(&vehicle->object.angular_velocity, &after_h, keep - 1.0f);
		}
	}
}

/* (player_control.c, after h2_spec_seat_look) a Halo 3 driver's look in this file's vehicles: a full look stick
2.0 deg in its first update, +0.13 an update, at most 5.0 (150 deg/s) - by held time, as h2_spec_play.c's Halo 2 one;
part stick (INFERRED): the share ((s - 0.25) / 0.75)^2.3 of the top (RX 0.35 -> ~1.5 deg/s) */
void vehphys1_seat_look(long unit_index, short local_player_index, real stick_yaw, real facing_scale, real *yaw_delta)
{
	static struct { real held; long tick; long unit; } look[4];
	struct unit_datum *unit, *vehicle;
	real raw, degrees, sign;
	long tick = (long)game_time_get();

	if (local_player_index < 0 || local_player_index >= 4)
		return;
	if (unit_index == NONE || !halo3_mode_active() || !vp1_switch(TRUE) || !vp1_part("HALO_VEHPHYS1_LOOK") ||
		!(unit = (struct unit_datum *)object_try_and_get(unit_index)) || unit->object.parent_object_index == NONE ||
		!(vehicle = (struct unit_datum *)object_try_and_get(unit->object.parent_object_index)) || vehicle->object.type != _object_type_vehicle ||
		vehicle->unit.driver_object_index != unit_index || !vehphys1_handles(unit->object.parent_object_index))
	{
		look[local_player_index].held = 0.0f;
		return;
	}
	if (look[local_player_index].unit != unit_index || tick < look[local_player_index].tick || tick > look[local_player_index].tick + 2)
		look[local_player_index].held = 0.0f;
	look[local_player_index].unit = unit_index;
	look[local_player_index].tick = tick;
	sign = *yaw_delta != 0.0f ? (*yaw_delta < 0.0f ? -1.0f : 1.0f) : (stick_yaw < 0.0f ? 1.0f : -1.0f);
	/* (the stick before the engine's right-stick dead zone, as h2_spec_play.c reads it back) */
	raw = (real)fabs(stick_yaw);
	raw = raw > 0.0f ? 0.2747f + raw * (1.0f - 0.2747f) : 0.0f;
	if (raw < 0.25f || *yaw_delta == 0.0f)
	{
		look[local_player_index].held = 0.0f;
		*yaw_delta = 0.0f;
		return;
	}
	if (raw >= 0.95f)
	{
		/* (the ramp by held updates: this call's frame is facing_scale updates long) */
		real n = look[local_player_index].held;

		degrees = MIN(2.0f + 0.13f * n, 5.0f);
		look[local_player_index].held += facing_scale;
	}
	else
	{
		real x = (raw - 0.25f) / 0.75f;

		look[local_player_index].held = 0.0f;
		degrees = 5.0f * (real)pow(x, 2.3);
	}
	*yaw_delta = sign * degrees * VP1_DEG * facing_scale;
}
