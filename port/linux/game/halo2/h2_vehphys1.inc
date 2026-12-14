/*
H2_VEHPHYS1.INC

port: vehicle handling round "vehphys1" (clean-room builder, 2026-12-14),
written from the behaviour specs alone: work/spec/h3/physics-vehicles.md
(VP-1..VP-17, acceptance R1-R11) and work/spec/h2/physics-vehicles.md
(VP-1..VP-14). Included by h2_vehicle_physics.c (it uses that file's step
state and small vector helpers); none of the arithmetic below is taken from
that file's rules.

What it does, for the Warthog (and its gauss / troop kinds), the Mongoose
and the Ghost on Halo 2 and Halo 3 levels:
- VP-1 steering: the nose steers toward the camera (the driver's facing).
  The wheels turn with the camera's angle off the nose, full lock (the disc's
  maximum turn, 60 deg Warthog / 55 Mongoose) at VP1_FULL_LOCK_ANGLE off,
  slewed at the disc's turn rate; the camera behind with the stick forward is
  full lock forward (a forward U-turn, never a reverse toward the camera); in
  reverse the wheels turn the other way so the nose still swings toward the
  camera; off the ground the tyres give nothing, so nothing steers; the left
  stick's sideways axis does not steer a wheeled vehicle.
- tyres (VP-2, VP-3, VP-15): each friction point is a spring-damper wheel
  (sphere of the disc's radius at its marker) whose grip is a Coulomb limit
  mu x its normal force: Halo 3 mu = ground friction x the surface's
  friction (3.35 x 0.85 for the Warthog, ~2.85 g: the measured 10-12 wu/s^2);
  past the point's slide threshold (the disc's moving velocity difference,
  front 7 / rear 1.1 wu/s on the Warthog) it slides on the "moving" grip.
  The lateral force removes the wheel's sideways speed (a stiff tyre) up to
  the limit; longitudinal: drive, brake, coast and the parked hold, all in
  the same friction circle. No yaw-rate cap, no heading hold: the turn is
  what the tyres give.
- suspension (VP-7): a spring per point, in by the disc's ground depth with
  the wheel resting on the ground, a damping ratio, a bottoming stop.
- the engine (VP-4, VP-5, VP-6; INFERRED stand-in): the drive force is the
  measured speed curve's acceleration at the current speed, faded out at the
  part stick's measured plateau (keyed by the engine's throttle at the spec's
  sticks 0.3 / 0.4 / 0.5 / 0.6 / 0.75 / 0.9: 0.03 / 0.17 / 0.31 / 0.45 / 0.66 /
  0.86 after its dead zone); the brake and coast decelerations as
  measured; reverse by the measured reverse curve. Applied as tyre forces
  (through the grip, uphill gravity acts on top). The speed governor
  (h3_spec_vehicles.c) and the Halo 2 caps (h2_spec_play.c) leave these
  vehicles alone.
- air (VP-8): no linear damping at all, no angular damping off the ground,
  no air control: speed and spin are kept.
- impacts (VP-12a; INFERRED stand-in): a hull contact that takes more than
  VP1_IMPACT_LOSS wu/s off the speed in an update keeps no rebound along the
  travel and gains no roll/pitch spin past VP1_IMPACT_SPIN (it rides up a
  little and stays upright).
- Ghost (VP-14; H2 VP-2c): the hull yaws with the camera (rate = the angle
  off x VP1_GHOST_YAW_GAIN, at most the measured limit), parked too; the
  stick drives a velocity in the camera's frame at the disc's caps, its
  forward target cut while turning (5 -> ~1.9 wu/s at the full turn); the
  acceleration toward it is limited (the slide in a U-turn); it banks into
  its turns; no air control. Its lift is the anti-gravity points' as before.
- the seated camera (R1, Halo 3): a driver's full look stick 2.0 deg in the
  first update, +0.13 an update, at most 5.0 (150 deg/s) - h2_spec_play.c
  already does it on Halo 2 levels.
Switches: HALO_H3_VEHPHYS1=0 / HALO_H2_VEHPHYS1=0: B.2 exactly for that game
(nothing here acts). Parts (tests): HALO_VEHPHYS1_IMPACT=0, _LOOK=0.
Log: HALO_VEHPHYS1_LOG=1 (a line every 5 updates for each driven vehicle),
2 (each wheel too).
Every value marked INFERRED is a stand-in fitted to the spec's measured
numbers where the spec gives no rule; the questions are in
work/spec/h3/questions.md and work/spec/h2/questions.md.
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
/* (VP-2c inferred: full lock is reached at 25-30 deg of camera off the nose - 18 here: the yaw it gives at 4-5.5 wu/s
(80 / 123 deg/s at 10-20 / 20-40 deg off) needs the larger angle, slip lowers the yaw; Halo 2's 44 deg steps turn at ~60 deg/s
at 3.4 wu/s against Halo 3's 125 - its wheels turn less for the same look: full lock at ~45 deg, INFERRED) */
#define VP1_FULL_LOCK_ANGLE (18.0f * VP1_DEG)
#define VP1_H2_FULL_LOCK_ANGLE (60.0f * VP1_DEG)
/* (VP-2a: the highest yaw rate by speed is the tyres' grip over the speed (167 / 145 / 114 / 70 deg/s at 3.25 / 4.75 /
6.25 / 7.75 wu/s - ~10-12 wu/s^2): the wheels turn no further than the turn their grip holds without sliding, tan(lock)
<= this x grip x g x wheelbase / speed^2 (INFERRED stand-in for the driver's steering law; Q-VP1-2). The Mongoose's turns
reach 16-25 wu/s^2 and fishtail (VP-15a/b), Halo 2's Warthog slides 30-80 deg in big turns (H2 VP-3a): theirs larger) */
#define VP1_H3_WARTHOG_STEER_GRIP_DEFAULT 1.3f
#define VP1_H3_WARTHOG_STEER_GRIP vp1_tuned(2, VP1_H3_WARTHOG_STEER_GRIP_DEFAULT)
#define VP1_H3_MONGOOSE_STEER_GRIP_DEFAULT 1.5f
#define VP1_H3_MONGOOSE_STEER_GRIP vp1_tuned(3, VP1_H3_MONGOOSE_STEER_GRIP_DEFAULT)
#define VP1_H2_WARTHOG_STEER_GRIP_DEFAULT 1.4f
#define VP1_H2_WARTHOG_STEER_GRIP vp1_tuned(4, VP1_H2_WARTHOG_STEER_GRIP_DEFAULT)
#define VP1_BIG_TURN_FROM (40.0f * VP1_DEG)
#define VP1_BIG_TURN_TO (110.0f * VP1_DEG)
#define VP1_BIG_TURN_LET_GO_DEFAULT 0.95f
#define VP1_BIG_TURN_SLIDE 0.45f
#define VP1_H2_DRIVE_GAIN 1.15f
#define VP1_BIG_TURN_LET_GO vp1_tuned(5, VP1_BIG_TURN_LET_GO_DEFAULT)
#define VP1_DRIVE_KEEP_DEFAULT 0.6f
#define VP1_DRIVE_KEEP vp1_tuned(8, VP1_DRIVE_KEEP_DEFAULT)
#define VP1_REGRIP_DEFAULT 0.4f
#define VP1_REGRIP vp1_tuned(6, VP1_REGRIP_DEFAULT)
/* (VP-11: Sandtrap's "beach" 0.85; per-surface friction is not read this round - INFERRED for every surface) */
#define VP1_SURFACE_FRICTION 0.85f
/* (the lateral tyre: the share of a wheel's sideways speed it removes in a second; INFERRED, a stiff tyre: slip
angles of a few degrees in ordinary driving, VP-3a) */
#define VP1_LATERAL_STIFFNESS_DEFAULT 18.0f
#define VP1_LATERAL_STIFFNESS vp1_tuned(0, VP1_LATERAL_STIFFNESS_DEFAULT)
/* (VP-3/VP-15: the sliding grip, as g: the disc's ground moving friction x this; INFERRED - the spec gives the
numbers 0.0395 (H3 Warthog), 0.039 (Mongoose), 0.014 (H2 Warthog) and the rule "a drop to the moving friction", not
its scale; fitted so Halo 3 scrubs speed in a U-turn and Halo 2 keeps 3-5 wu/s, Q-VP1-1) */
#define VP1_SLIDE_SCALE_DEFAULT 25.0f
#define VP1_SLIDE_SCALE vp1_tuned(1, VP1_SLIDE_SCALE_DEFAULT)
/* (H2: the Warthog's grip in g; INFERRED - Halo 2's disc stores 0.85 on another scale; the spec measured 8.5-11.7
wu/s^2 at 5 wu/s, 17-21 sliding over bumps, Q-VP1-H2-1) */
#define VP1_H2_GRIP 2.7f
/* (VP-7 suspension, INFERRED reading of the disc's ground depth: the wheel at rest - its sphere just on the ground, as
the model draws it - holds its share of the weight with its spring already in by the ground depth (0.125 Halo 3, 0.15
Halo 2), the spring reaching the depth further down to a wheel off the ground: a soft spring (sqrt(g / depth) = 5.8
rad/s: the 2.8-3.8 s settling), and the body sits that far below where the wheels first touched (VP-7 "rest below
first contact" 0.10-0.22). The damping ratio of each wheel's spring; past VP1_TRAVEL more the wheels bottom: the body's
own collision takes its speed into the ground at its centre - no turn - giving back VP1_*_BOTTOM_RESTITUTION of it
(retail's rebound 1.0-2.1 wu/s stays near constant from 1 to 4 wu drops; the stand-in's hull points, hit instead, flung
a 4 wu drop nose down at 78 deg/s). Q-VP1-3) */
#define VP1_H3_DAMPING 0.15f
#define VP1_H2_DAMPING 0.20f
#define VP1_TRAVEL 0.10f
#define VP1_H3_BOTTOM_RESTITUTION 0.60f
#define VP1_H2_BOTTOM_RESTITUTION 0.45f
/* (and never more than this back, wu/s: the rebound stays near 1.5 (Halo 3) / 1.0-1.6 (Halo 2) whatever the drop) */
#define VP1_H3_BOTTOM_REBOUND 1.5f
#define VP1_H2_BOTTOM_REBOUND 1.25f

/* (a tyre's sideways and lengthwise pushes act this share of the way up from the contact to the centre of mass's
height: the body rolls only 2-3 deg at up to 20 wu/s^2 sideways and never tips in a turn (VP-9a); INFERRED, Q-VP1-4) */
#define VP1_MONGOOSE_ROLL_ARM 0.95f
/* (Halo 2's Warthog: 0.014 x 100 = 1.4 g sliding, half its grip - it slides 30-80 deg and keeps 3-5 wu/s, H2 VP-3a) */
#define VP1_H2_SLIDE_SCALE 100.0f
#define VP1_MONGOOSE_SLIDE_SCALE vp1_tuned(9, 55.0f)
#define VP1_ROLL_ARM_DEFAULT 0.8f
#define VP1_ROLL_ARM vp1_tuned(7, VP1_ROLL_ARM_DEFAULT)
/* (VP-12a stand-ins) */
#define VP1_IMPACT_LOSS 1.5f
#define VP1_IMPACT_SPIN 1.2f
#define VP1_IMPACT_KEEP 0.12f
/* (VP-14 Ghost: yaw gain (1/s) so the hull trails a 90 deg/s camera by ~4 deg; the hull's turn limit; the speed kept
at the full turn; the acceleration available to change its velocity; its bank, radians of roll per rad/s of yaw
(13 deg at 150 deg/s) - INFERRED fits of VP-14a..c, VP-9b */
#define VP1_GHOST_YAW_GAIN 22.0f
#define VP1_H3_GHOST_YAW_LIMIT (147.0f * VP1_DEG)
#define VP1_H2_GHOST_YAW_LIMIT (150.0f * VP1_DEG)
#define VP1_GHOST_TURN_KEEP 0.37f
#define VP1_GHOST_ACCELERATION_LIMIT 8.5f
/* (the hover's own damping of its up and down speed while its pads hold it, a second's: a landing bounces only 0.05-0.17
wu and settles in 54-83 updates, VP-14h; INFERRED) */
#define VP1_GHOST_HOVER_DAMPING 4.0f
#define VP1_GHOST_BANK 0.087f

/* the drive stand-in, per game and vehicle (spec tables): the speed curve from rest at a full stick (seconds, wu/s),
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

/* Halo 3 Warthog: VP-5 4.02 / 6.26 / 7.31 / 7.94 at 1-4 s, 8.2-8.6 at 5-6 s, vehicles.md V2-D1 9.29 at 8 s, 9.57 at 9;
VP-4b plateaus 0.3 -> 0.58, 0.4 -> 1.51, 0.6 -> 3.35, 0.9 -> 5.9, half 2.5, three-quarter 4.8 (keyed by the
engine's throttle there); VP-6 brake ~8 (8.2-8.6 to 0 in 31-36 updates); coast 9.45 in 2.73 s; reverse
1.07 / 2.45 / 3.71 / 4.79 at 0.5 / 1 / 2 / 3 s */
static struct vp1_drive const vp1_h3_warthog =
{
	{ { 0, 0 }, { 1, 4.02f }, { 2, 6.26f }, { 3, 7.31f }, { 4, 7.94f }, { 5, 8.25f }, { 6, 8.6f }, { 8, 9.29f }, { 9, 9.57f }, { 12, 9.62f } }, 10,
	{ { 0, 0 }, { 0.03f, 0.58f }, { 0.17f, 1.51f }, { 0.31f, 2.5f }, { 0.45f, 3.35f }, { 0.66f, 4.8f }, { 0.86f, 5.9f }, { 0.97f, 6.6f }, { 1.0f, 99.0f } }, 9,
	{ { 0, 0 }, { 0.5f, 1.07f }, { 1, 2.45f }, { 2, 3.71f }, { 3, 4.79f }, { 5, 4.8f } }, 6,
	7.8f, 3.46f,
};

/* Halo 3 Mongoose: vehicles.md 2.56 / 4.43 / 6.12 / 7.68 / 7.78 at 1 / 2 / 3 / 5 / 8 s, highest 8.28; VP-15e plateaus 0.42
/ 1.27 / 2.56 / 6.03, half 2.05, three-quarter 3.75; brake 7.7 -> 0 in 42 updates; coast 8.1 in 2.05 s; reverse */
static struct vp1_drive const vp1_h3_mongoose =
{
	{ { 0, 0 }, { 1, 2.56f }, { 2, 4.43f }, { 3, 6.12f }, { 5, 7.68f }, { 8, 7.9f }, { 10, 8.28f }, { 14, 8.3f } }, 8,
	{ { 0, 0 }, { 0.03f, 0.42f }, { 0.17f, 1.27f }, { 0.31f, 2.05f }, { 0.45f, 2.56f }, { 0.66f, 3.75f }, { 0.86f, 6.03f }, { 0.97f, 6.8f }, { 1.0f, 99.0f } }, 9,
	{ { 0, 0 }, { 0.5f, 0.52f }, { 1, 1.22f }, { 2, 2.52f }, { 3, 3.07f }, { 4, 3.99f }, { 6, 4.0f } }, 7,
	5.6f, 3.83f,
};

/* Halo 2 Warthog: physics-vehicles VP-5 3.73 / 4.82 / 6.58 / 7.40 at 1-4 s, vehicles.md 3.6 / 5.6 / 6.9, steady 6.7-7.65
(disc 7.65); VP-4c plateaus 0.3 -> 0.30, 0.4 -> 0.53-0.60, 0.6 -> 2.1-2.3, 0.9 -> 3.5-3.9, half 1.48 (data-vehicles DV-3);
VP-6 6.41 -> 0.97 in 24 updates (ours was ~25 % harder); coast 6.7 to 0.25 in 68 updates; reverse 3.13 */
static struct vp1_drive const vp1_h2_warthog =
{
	{ { 0, 0 }, { 1, 3.75f }, { 2, 5.25f }, { 3, 6.65f }, { 4, 7.35f }, { 6, 7.65f }, { 9, 7.7f } }, 7,
	{ { 0, 0 }, { 0.03f, 0.30f }, { 0.17f, 0.57f }, { 0.31f, 1.48f }, { 0.45f, 2.2f }, { 0.86f, 3.7f }, { 0.97f, 4.4f }, { 1.0f, 99.0f } }, 8,
	{ { 0, 0 }, { 0.67f, 2.05f }, { 1.33f, 3.02f }, { 2, 3.13f }, { 4, 3.15f } }, 5,
	6.8f, 3.0f,
};

/* the Ghost's own (VP-14f/g, H2 VP-2c, VP-6, vehicles.md): its acceleration from rest, its brake, its coast */
struct vp1_ghost_rates
{
	float acceleration;
	float brake;
	float coast;
};
static struct vp1_ghost_rates const vp1_h3_ghost = { 5.6f, 6.1f, 7.6f };
static struct vp1_ghost_rates const vp1_h2_ghost = { 3.9f, 5.6f, 8.0f };

/* (tests: HALO_VEHPHYS1_TUNE="K:10,slide:40,..." overrides the INFERRED constants above by name - lateral, slide,
grip3w, grip3m, grip2w, letgo, regrip, rollarm - for fitting runs; the defaults otherwise) */
static real vp1_tuned(int which, real value)
{
	static char const *const keys[] = { "lateral", "slide", "grip3w", "grip3m", "grip2w", "letgo", "regrip", "rollarm", "drivekeep", "mslide" };
	static real values[10];
	static int read = 0;
	static unsigned int have = 0;

	if (!read)
	{
		char const *text = getenv("HALO_VEHPHYS1_TUNE");
		int k;

		read = 1;
		for (k = 0; text && k < 10; k++)
		{
			char const *at = strstr(text, keys[k]);

			if (at && at[strlen(keys[k])] == ':')
			{
				values[k] = (real)atof(at + strlen(keys[k]) + 1);
				have |= 1u << k;
				platform_log("vehphys1: tuned %s = %.3f", keys[k], values[k]);
			}
		}
	}
	return which >= 0 && which < 10 && (have & (1u << which)) ? values[which] : value;
}

static int vp1_switch(boolean halo3)
{
	static int on[2] = { -1, -1 };
	int k = halo3 ? 1 : 0;

	if (on[k] < 0)
	{
		char const *value = getenv(halo3 ? "HALO_H3_VEHPHYS1" : "HALO_H2_VEHPHYS1");

		on[k] = !(value && !atoi(value));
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

/* which of this round's vehicles a definition is (by its tag's name: the Warthog's kinds, the Mongoose, the Ghost) */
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

/* (h2vp_definition_find) whether a Halo 3 level's vehicle definition is one of this round's, its handling on */
static boolean vp1_wants(long definition_index)
{
	return vp1_kind_of_name(tag_get_name(definition_index)) != VP1_NONE && vp1_switch(TRUE);
}

/* this round's kind of a vehicle whose handling is this file's (the game's switch on, a force model definition of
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

/* (h3_spec_vehicles.c's governor, h2_spec_play.c's caps) whether a vehicle's handling is this file's: those layers
leave it alone */
boolean vehphys1_handles(long vehicle_index)
{
	struct object_datum *object = object_try_and_get(vehicle_index);

	if (!object || object->object.type != _object_type_vehicle)
		return FALSE;
	return vp1_kind(object->definition_index, h2vp_definition_find(object->definition_index, TRUE)) != VP1_NONE;
}

/* (h2_vehicle_physics_forget) nothing kept outside the force model's own slot */
void vehphys1_forget(long vehicle_index)
{
	(void)vehicle_index;
}

/* the body's angular damping (a second's): spec h3/physics-vehicles.md section 2 gives the disc's chassis damping 0.65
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

/* angular acceleration of the body from an acceleration (per mass) at arm r: the disc's inertia (the vehicle's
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

/* VP-1 + the tyres + the springs + the drive: a wheeled vehicle's forces this update; *wheel_speed the wheels'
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
	real compression_sum = 0.0f, last_compression = 0.0f, depth, big = 0.0f, big_slide = 0.0f;
	long compressed = 0;
	boolean reversing, braking, parked, touching = FALSE, has_driver = vehicle->unit.driver_object_index != NONE;
	long i;

	{
		static long logged[4] = { NONE, NONE, NONE, NONE };

		if (logged[kind] != (long)(size_t)s->definition && vp1_log_level())
		{
			logged[kind] = (long)(size_t)s->definition;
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

	/* the grips (VP-3, VP-11): Halo 3 the disc's ground friction x the surface's; Halo 2 its own (INFERRED); sliding
	the disc's moving friction x VP1_SLIDE_SCALE (INFERRED) */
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

	/* VP-1: the steering angle from the camera's angle off the nose (no driver: straight), no further than the grip
	holds at this speed */
	angle = vp1_camera_angle(vehicle, step);
	reversing = forward_speed < -0.3f || (throttle < -0.005f && forward_speed < 0.3f);
	maximum = (d->turn_angles[0] > 1.0f ? d->turn_angles[0] : 60.0f) * VP1_DEG;
	steer_grip = !halo3 ? VP1_H2_WARTHOG_STEER_GRIP : kind == VP1_MONGOOSE ? VP1_H3_MONGOOSE_STEER_GRIP : VP1_H3_WARTHOG_STEER_GRIP;
	grip_lock = (real)atan(steer_grip * grip * gravity * wheelbase / MAX(forward_speed * forward_speed, 0.01f));
	{
		/* (a big turn - the camera far off the nose - turns the wheels past the grip's lock up to full lock: the U-turns at
		speed spin and scrub (VP-2 167-176 deg/s, slip 60-70, VP-3b); VP1_BIG_TURN_* INFERRED) */
		real lock = MIN(maximum, grip_lock);

		big = PIN(((real)fabs(angle) - VP1_BIG_TURN_FROM) / (VP1_BIG_TURN_TO - VP1_BIG_TURN_FROM), 0.0f, 1.0f);
		/* (Halo 2's Warthog slides in its big turns but keeps 3-5 wu/s (H2 VP-3a): its rear does not let go sooner and its
		slide does not fall further - only the lock opens) */
		big_slide = halo3 ? big : 0.0f;
		lock += (maximum - lock) * big;
		target = PIN(angle / (halo3 ? VP1_FULL_LOCK_ANGLE : VP1_H2_FULL_LOCK_ANGLE), -1.0f, 1.0f) * lock * (reversing ? -1.0f : 1.0f);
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

	/* the drive (VP-4, VP-5): forward to the part stick's plateau along the measured curve; backward by the reverse
	curve; braking when the stick is against the motion (VP-6); coasting released; parked when slow and released */
	braking = brake_control || (throttle < -0.005f && forward_speed > 0.5f) || (throttle > 0.005f && forward_speed < -0.5f);
	parked = !braking && fabs(throttle) < 0.005f && fabs(forward_speed) < 0.3f && h2vp_length(&step->velocity) < 0.5f;
	if (braking)
		brake_acceleration = drive->brake;
	else if (throttle > 0.005f)
	{
		real plateau = vp1_table(drive->plateau, drive->plateau_count, MIN(throttle, 1.0f));
		real a = vp1_curve_acceleration(drive->curve, drive->curve_count, MAX(forward_speed, 0.0f));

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

	damping = halo3 ? VP1_H3_DAMPING : VP1_H2_DAMPING;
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
		real_vector3d probe;
		boolean wheel_touching = FALSE, sliding = FALSE;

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
		/* (the ground along the body's down from the wheel's centre, within its radius and the spring's reach) */
		probe = step->up;
		h2vp_scale(&probe, -(f->radius + depth));
		if (f->radius > 0.0f && collision_test_vector(_collision_test_for_bipeds_dead_flags, &point, &probe, vehicle_index, &ground))
		{
			real compression = PIN((f->radius + depth) * (1.0f - ground.t), 0.0f, f->radius + depth);
			real_vector3d const *n = &ground.plane.n;
			real normal_velocity = h2vp_dot(&velocity, n);
			real damp = 2.0f * damping * omega * normal_velocity;
			real normal;

			last_compression = compression;
			/* (the damper takes at most half the point's speed into the ground in an update) */
			damp = PIN(damp, -0.5f * (real)fabs(normal_velocity) * TICKS_PER_SECOND, 0.5f * (real)fabs(normal_velocity) * TICKS_PER_SECOND);
			normal = share * (gravity * compression / depth - damp);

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
				/* (VP-10: full grip to the disc's first slope, none past the second) */
				slope_factor = d->slope[0] > d->slope[1] ? 1.0f - PIN((d->slope[0] - n->k) / (d->slope[0] - d->slope[1]), 0.0f, 1.0f) : 1.0f;
				/* (sliding past the point's threshold - sideways, or the whole speed with the wheels locked; back to grip
				under 80 % of it) */
				slip = braking && brake_control ? h2vp_length(&planar) : (real)fabs(across);
				{
					/* (in a big turn the driven rear lets go sooner - power oversteer: the U-turns' 167-176 deg/s, slip 60-70 and
					overshoots; INFERRED, Q-VP1-1) */
					real threshold = f->moving_velocity_difference * (powered && !TEST_FLAG(f->flags, _h2vp_friction_front_turning_bit) ?
						1.0f - VP1_BIG_TURN_LET_GO * big_slide : 1.0f);

					/* (once sliding, a wheel grips again only when its slip is well under the threshold: the swing past the
					camera after a U-turn, VP-1b's 60-80 deg overshoot) */
					sliding = TEST_FLAG(s->vp1_sliding, i) ? slip > VP1_REGRIP * f->moving_velocity_difference : slip > threshold;
				}
				/* (a big turn's sliding wheels hold less still: the U-turns at speed spin to a stand, VP-3b; INFERRED) */
				limit = (sliding ? slide_grip * (1.0f - VP1_BIG_TURN_SLIDE * big_slide) : grip) * slope_factor * normal;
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
				turn scrubs, VP-3b) */
				{
					/* (a driven wheel keeps up to VP1_DRIVE_KEEP of its grip for the drive: the forward U-turn from rest
					gains speed as it turns, VP-1b 0.4 / 1.4 / 2.4 / 3.1 wu/s) */
					real keep = powered && drive_acceleration != 0.0f ? MIN((real)fabs(want_along), VP1_DRIVE_KEEP * limit) : 0.0f;
					real side_room = (real)sqrt(MAX(limit * limit - keep * keep, 0.0f));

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
				if (vp1_log_level() >= 2 && (game_time_get() % 5) == 0)
				{
					platform_log("vehphys1 wheel %lx t%ld %ld: c %.3f N %.2f along %.2f across %.2f F %.2f %.2f lim %.2f %s", (unsigned long)vehicle_index,
						(long)game_time_get(), i, compression, normal, along, across, want_along, want_across, limit, sliding ? "SLIDE" : "grip");
				}
			}
		}
		SET_FLAG(s->vp1_sliding, i, sliding);
		if (wheel_touching)
			compression_sum += last_compression, compressed++;
		if (!wheel_touching || sliding)
			s->contact_flags |= 1UL << i;
	}
	/* (bottomed: the body's speed into the ground at its centre turned back, VP1_*_BOTTOM_RESTITUTION of it) */
	if (compressed >= 3)
	{
		real into = h2vp_dot(&step->velocity, &step->up);

		/* (by where this update takes it: the stand-in's hull points are 0.16 under the wheels' spheres' bottoms) */
		if (into < 0.0f && compression_sum / compressed - into * H2VP_DT > depth + VP1_TRAVEL)
		{
			real back = MIN(-into * (halo3 ? VP1_H3_BOTTOM_RESTITUTION : VP1_H2_BOTTOM_RESTITUTION),
				halo3 ? VP1_H3_BOTTOM_REBOUND : VP1_H2_BOTTOM_REBOUND);

			h2vp_add_scaled(&step->force, &step->up, (back - into) * TICKS_PER_SECOND);
		}
	}
	*wheel_speed = forward_speed;
	return touching;
}

/* VP-14 (H2 VP-2c): the Ghost's controller - its forces and yaw */
static void vp1_ghost(struct h2vp_vehicle *s, struct vehicle_datum *vehicle, struct h2vp_step *step, long vehicle_index, boolean braking_control)
{
	struct h2vp_definition const *d = s->definition;
	boolean halo3 = halo3_mode_active();
	struct vp1_ghost_rates const *rates = halo3 ? &vp1_h3_ghost : &vp1_h2_ghost;
	real ground = s->ground, angle, yaw_limit, yaw_rate, yaw_target, turn, boost, power = vehicle->unit.seat_power[0];
	real forward_speed, left_speed, stick_forward, stick_left, target_forward, target_left, a_forward, a_left, a_length, limit;
	real cosine, sine;

	(void)vehicle_index;
	if (ground <= 0.0f || step->up.k < 0.2f)
		return;
	/* the yaw: toward the camera, at most its limit, parked too (VP-14a/d) */
	angle = vp1_camera_angle(vehicle, step);
	yaw_limit = halo3 ? VP1_H3_GHOST_YAW_LIMIT : VP1_H2_GHOST_YAW_LIMIT;
	yaw_rate = h2vp_dot(&step->angular_velocity, &step->up);
	yaw_target = vehicle->unit.driver_object_index != NONE ? PIN(angle * VP1_GHOST_YAW_GAIN, -yaw_limit, yaw_limit) : 0.0f;
	h2vp_add_scaled(&step->angular_acceleration, &step->up, (yaw_target - yaw_rate) / H2VP_DT * ground * power);
	/* its bank into the turn (VP-9b: 12-20 deg in its circle; INFERRED spring toward it) */
	{
		real roll = (real)atan2(step->left.k, step->up.k);
		real roll_rate = h2vp_dot(&step->angular_velocity, &step->forward);
		real bank = -PIN(yaw_rate, -yaw_limit, yaw_limit) * VP1_GHOST_BANK;

		/* (roll + about the forward axis lifts the left side: a left turn (yaw +) banks the left side down) */
		h2vp_add_scaled(&step->angular_acceleration, &step->forward, ((bank - roll) * 40.0f - roll_rate * 9.0f) * ground * power);
	}
	/* the drive: the stick in the camera's frame (the Ghost strafes with LX), at its caps; the forward target cut while
	it turns (VP-14c: 5 -> ~1.9 at the full turn) */
	cosine = (real)cos(angle);
	sine = (real)sin(angle);
	stick_forward = vehicle->unit.throttle.i * cosine - vehicle->unit.throttle.j * sine;
	stick_left = vehicle->unit.throttle.i * sine + vehicle->unit.throttle.j * cosine;
	boost = h2_vehicle_boost_scale(vehicle->unit.driver_object_index != NONE ? vehicle_index : NONE);
	if (halo3 && vehicle->unit.driver_object_index != NONE)
	{
		struct unit_datum *driver = (struct unit_datum *)object_try_and_get(vehicle->unit.driver_object_index);

		/* (VP-14g: LT held -> 8.75-9.0 wu/s) */
		if (driver && (TEST_FLAG(driver->unit.control_flags, _unit_control_crouch_modifier_bit) ||
			TEST_FLAG(driver->unit.control_flags, _unit_control_throw_grenade_bit)))
		{
			boost = 9.0f / MAX(d->speed[0], 1.0f);
		}
	}
	turn = PIN((real)fabs(yaw_rate) / yaw_limit, 0.0f, 1.0f);
	/* (the cut grows steeply near the hull's turn limit: 5.0 kept in a 90 deg/s swing (VP-14a), ~1.9 at the full turn) */
	target_forward = stick_forward * (stick_forward >= 0.0f ? d->speed[0] * boost * (1.0f - (1.0f - VP1_GHOST_TURN_KEEP) * (real)pow(turn, 6.0)) : d->speed[1]);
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
		limit = rates->acceleration * (boost > 1.01f ? 1.6f : 1.0f);
	else if (fabs(vehicle->unit.throttle.i) < 0.05f && fabs(vehicle->unit.throttle.j) < 0.05f)
		limit = rates->coast;
	else
		limit = rates->brake;
	a_forward = PIN(a_forward, -limit, limit);
	a_left = PIN(a_left, -VP1_GHOST_ACCELERATION_LIMIT, VP1_GHOST_ACCELERATION_LIMIT);
	a_length = (real)sqrt(a_forward * a_forward + a_left * a_left);
	if (turn > 0.2f && a_length > VP1_GHOST_ACCELERATION_LIMIT)
	{
		a_forward *= VP1_GHOST_ACCELERATION_LIMIT / a_length;
		a_left *= VP1_GHOST_ACCELERATION_LIMIT / a_length;
	}
	h2vp_add_scaled(&step->force, &step->forward, a_forward * ground * power);
	h2vp_add_scaled(&step->force, &step->left, a_left * ground * power);
	h2vp_add_scaled(&step->force, &step->up, -h2vp_dot(&step->velocity, &step->up) * (halo3 ? VP1_GHOST_HOVER_DAMPING : 2.0f) * ground);
}

/* VP-12a (INFERRED stand-in): after the physics' step, a hull impact keeps no rebound and gains no tumbling spin */
static void vp1_impact(struct h2vp_vehicle *s, struct vehicle_datum *vehicle, real_vector3d const *before_velocity,
	real_vector3d const *before_angular, boolean hull_touching)
{
	real_vector3d travel = *before_velocity, after_h, before_h, gained;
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
	/* (Halo 3 only (VP-12a; Halo 2's spec measured no wall hits): a hull hit taking a quarter or more of the speed - a
	scrape over Coagulation's bumps had stopped its Warthog dead) */
	if (halo3_mode_active() && hull_touching && loss > VP1_IMPACT_LOSS && loss > 0.25f * speed_before * TICKS_PER_SECOND &&
		s->vp1_impact_ticks == 0)
	{
		/* (a dead stop: 7.09 -> 0.83 -> 0.07 wu/s in the spec's trial - the horizontal speed kept x VP1_IMPACT_KEEP for two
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
		gained = after_h;
		h2vp_add_scaled(&gained, &before_h, -1.0f);
		length = h2vp_length(&after_h);
		if (length > limit && length > h2vp_length(&before_h))
		{
			real keep = MAX(limit, h2vp_length(&before_h)) / length;

			h2vp_add_scaled(&vehicle->object.angular_velocity, &after_h, keep - 1.0f);
		}
		(void)gained;
	}
}

/* (player_control.c, after h2_spec_seat_look) R1: a Halo 3 driver's look in this round's vehicles: a full look stick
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
