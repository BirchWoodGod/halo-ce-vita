/*
H2_SPEC_PLAY.C

port: Halo 2 mode, clean-room rules for animation and vehicles:
the player's movement, actions, weapons, deaths and the vehicles as the
written Halo 2 behaviour notes give them (animation, animation graphs,
vehicles). On a Halo 2 level
only. Every rule has its own switch (HALO_H2_SPEC_<NAME>=0 turns it off,
=1 on); HALO_H2_SPEC_PLAY=0 turns all of them off (this engine's behaviour
before these rules). Each rule below names what it changes and the
measurement behind it.

Rules here:
- MOVE: the left stick's dead zone the Xbox's 9000 of 32767, then linear
  (HALO_H2_STICK_QUARTER=1: the 25 % first measured); strafe 1.71 wu/s with a 0.27 a
  tick ramp; forward 2.25 / back 2.00 / crouch 0.90 and the 0.32
  ramp are Halo 2's own globals already (h2_biped.c).
- ACTION: a press acts in the update after the one it is first seen in
  (the timing convention): fire, melee, grenade, reload, a seated rider's
  exit (the action button) and the weapon switch are given to the unit one
  update late. Movement, crouch and jump are not delayed. Entering a seat is
  not delayed (seated in the update after the
  request).
- SWITCH: the new weapon is in hand 3 updates after the press plus the old
  weapon's put_away (4 frames; 5 for the pistol, missile and support
  classes and the plasma rifle, from the
  animation graphs), its ready 20 updates after that (press ->
  ready done 27, 28 from a pistol); it may fire from its ready's type 4
  frame event, 16 updates after it is in hand where the Spartan's ready
  has one at 15 (READY_INTERRUPT, the decompiled rule).
- RELOAD: rounds go in at the first-person reload animation's key frame
  (its end without one), counted from the reload's start: BR 57, SMG 49,
  magnum 46, needler 43, carbine 61, sniper 71, brute shot 94; the rocket
  launcher's measured 102 (spec_reload_ticks).
- FRAG: a player's frag grenade explodes at the later of the throw's action
  update + 46 and its first contact + 15 (AN-G, spec pass 4; was + 51):
  the Xbox maps' arming time and timer; each map's own (MCC's arms sooner).
- BOOST_LT: a driver's left trigger is the boost of a vehicle that has one
  ("LT held"): given to the vehicle as its crouch,
  the boost control (h2_vehicle_boost.c).
Further rules:
PUSH (a round or a melee blow keeps a living
biped's facing and footing), SEAT_LOOK (a driver's look rate),
DIAGONAL (diagonal stick speed), BANSHEE_FLOOR, WARTHOG_GEARS (Warthog
reverse), FLIPS, SHELLS (the shotgun shell by shell, the rocket's
automatic reload at +8), MELEE_LUNGE, WRAITH_DASH; the stuck
plasma's 400 is h2_damage.c's HALO_H2_SPEC_STUCK.
Later corrections:
SEAT_LOOK's ramp counts held time, not frames (right at any frame rate);
the shotgun's shells after the first 16 again; RELOAD_FACTORY (sniper 71,
brute shot 94, rocket 102; =0 70 / 70 / 104) its own switch; GHOST_RISE
removed; MELEE_STRIKE_20 (a lunging strike kept at the standing value)
opt-in OFF until 20 against 60 is confirmed; the Warthog's reverse
closed-loop; the lunge toward enemy bipeds only, from the ground only;
flips only for a tank at rest; the Wraith dash table 16 wide.
MELEE_REACH: whom a strike lunges at by Halo 2's reach and angle rule.
CROUCH_LATCH: a crouch pressed at a run waits for a new press.
PITCH_RAMP: the pitch ramps at a held stick as the yaw does.
MELEE_TURN: a lunge turns the aim toward its target, up to 540 deg/s.
MELEE_SIGHT: a lunge only at a target seen from the eye.
MELEE_LEVELS: a strike's three levels (none, half above 0.9 of the run
speed, full after 15 updates in the air), replacing MELEE_SPEED's ramp.
On a Halo 3 level the melee's target test, its turn, its dash and the
assassination test are Halo 3's own, ported from Aaron Summers' Halo 3
decomp (f0728e3: bipeds.cpp, character_physics_mode_melee.cpp, units.cpp),
each cited where it is.
*/

#include "cseries.h"
#include "h2_spec_play.h"

#include "game/game.h"
#include "items/weapon_definitions.h"
#include "models/model_animation_definitions.h"
#include "game/players.h"
#include "game/aim_assist.h"
#include "interface/first_person_weapons.h"
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_control_data.h"
#include "units/unit_definitions.h"
#include "units/biped_definitions.h"
#include "items/weapon_definitions.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "math/real_math.h"
#include "h2_level_fast.h"
#include "items/h2_weapon_fields.h"
#include "models/model_animation_definitions.h"
#include "game/game_allegiance.h"
#include "physics/physics.h"
#include "ai/actors.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* (h2_sword.c) */
void h2_sword_player_action(long unit_index, void *player_action);
void h3_spec_player_melee_unzoom(long unit_index, void *player_action);
boolean h2_sword_melee_start(long biped_index, long weapon_index, char *ticks, char *attack_tick);
void h2_sword_update(void);

void platform_log(char const *format, ...);
void h2_spec_probe_update(void);
void h2_spec_probe_tick_end(void);
boolean h2_vehicle_boost_capable(long vehicle_index);
static unsigned long spec_generation(void);
static void spec_flip_try(long slot, long unit_index);
static boolean spec_flip_tank(long definition_index);
static real spec_vehicle_speed_before(long vehicle_index, real now);

enum
{
	SPEC_MAXIMUM_PLAYERS = 16,
	/* (the unit control bit Halo CE's melee is: bit 7, named "use equipment" in units.h's Halo 3 list) */
	SPEC_MELEE_BIT = 7,
	/* (the delayed bits: the action button, melee, reload, primary and secondary triggers, grenade, the keyboard's
	action key - UNIT_CONTROL_PORT_ACTION_ONLY_BIT) */
	SPEC_DELAYED_FLAGS = FLAG(_unit_control_action_bit) | FLAG(SPEC_MELEE_BIT) | FLAG(_unit_control_weapon_reload_bit) |
		FLAG(_unit_control_weapon_primary_trigger_bit) | FLAG(_unit_control_weapon_secondary_trigger_bit) |
		FLAG(_unit_control_throw_grenade_bit) | FLAG(UNIT_CONTROL_PORT_ACTION_ONLY_BIT),
	SPEC_SWITCH_START = 3,
	/* (each player's presses kept by the tick they were seen, 8 ticks back) */
	SPEC_ACTION_RING = 8,
};

/* ---------- the switches */

static int spec_switch(char const *name, int fallback)
{
	char variable[64];
	char const *all = getenv("HALO_H2_SPEC_PLAY"), *own;

	snprintf(variable, sizeof(variable), "HALO_H2_SPEC_%s", name);
	own = getenv(variable);
	if (own && *own)
		return atoi(own) != 0;
	if (all && *all && !atoi(all))
		return 0;
	return fallback;
}

static struct
{
	int read;
	int move, action, swap, reload, frag, boost_lt, melee, boost, riders, caps, yaw, stick, deaths, hatch, vbo, action_remote, log;
	/* (second set) */
	int push, look, diagonal, banshee_floor, gears, flips, shells, lunge, dash, factory, foot_look;
	/* (a jump in the first moments off a ledge) */
	int late_jump;
	/* (what a hit does to active camouflage) */
	int camo;
	/* (two weapons fired together: wider and weaker) */
	int dual_penalty;
	/* (a strike damages whatever object it lands on) */
	int melee_objects;
	/* (h2-build7) */
	int reload_factory, strike20;
	/* (a seat offered only to a player who faces its entrance) */
	int seat_facing;
	int flip_rules;
	/* (h2-build8: HALO_H2_BUILD8=0 all four off) */
	int melee_speed, warthog_contact, warthog_slope, look_table, flip_ground;
	/* (the strike over the weapon's damage pyramid, the lunge up to the target) */
	int pyramid;
	/* (whom a strike lunges at: Halo 2's reach and angle) */
	int melee_reach;
	/* (a crouch pressed at a run waits for the stick under half way) */
	int crouch_latch;
	/* (the pitch ramps as the yaw does) */
	int pitch_ramp;
	/* (a lunge's aim turned toward its target; a lunge only at a target in sight; the strike's three levels) */
	int melee_turn, melee_sight, melee_levels;
} sw;

int halo2_mode_game(void);

static void spec_switches(void)
{
	if (sw.read)
		return;
	sw.read = 1;
	sw.move = spec_switch("MOVE", 1);
	sw.action = spec_switch("ACTION", 1);
	sw.swap = spec_switch("SWITCH", 1);
	sw.reload = spec_switch("RELOAD", 1);
	sw.frag = spec_switch("FRAG", 1);
	sw.boost_lt = spec_switch("BOOST_LT", 1);
	sw.melee = spec_switch("MELEE", 1);
	sw.boost = spec_switch("BOOST", 1);
	sw.riders = spec_switch("RIDERS", 1);
	sw.caps = spec_switch("VEHICLE_CAPS", 1);
	/* (the yaw part of the caps its own switch - the Banshee turned 207 deg/s past it in a test drive,
	the step's turn not held; held now, the heading itself: Banshee 142.0, Ghost 167.0 at full look stick, measured
	in test drives) */
	sw.yaw = spec_switch("VEHICLE_YAW", 1);
	/* (the caps scale with the stick) */
	sw.stick = spec_switch("VEHICLE_STICK", 1);
	sw.deaths = spec_switch("DEATHS", 1);
	/* (the Banshee's canopy, the Scorpion's and Spectre's hatches: on by default - the canopy shut while a pilot
	sits, open while one gets in or out and while it is empty, as Halo 2 plays them; HALO_H2_SPEC_VEHICLE_HATCH=0: the
	canopy held open. VBO-1 / VBO-2 of h2_vehicle_boost.c, the brake-light and headlight rules, stay opt-in) */
	sw.hatch = spec_switch("VEHICLE_HATCH", 1);
	sw.vbo = getenv("HALO_H2_VBO_DECOMP") && atoi(getenv("HALO_H2_VBO_DECOMP"));
	/* (HALO_H2_SPEC_ACTION_REMOTE=0: the action delay for this machine's own players only) */
	sw.action_remote = spec_switch("ACTION_REMOTE", 1);
	/* (pushes, seated look, diagonals, Banshee floor, Warthog gears, flips, shells, lunge, Wraith dash) */
	sw.push = spec_switch("PUSH", 1);
	sw.look = spec_switch("SEAT_LOOK", 1);
	sw.diagonal = spec_switch("DIAGONAL", 1);
	sw.banshee_floor = spec_switch("BANSHEE_FLOOR", 1);
	sw.gears = spec_switch("WARTHOG_GEARS", 1);
	sw.flips = spec_switch("FLIPS", 1);
	sw.shells = spec_switch("SHELLS", 1);
	sw.lunge = spec_switch("MELEE_LUNGE", 1);
	sw.dash = spec_switch("WRAITH_DASH", 1);
	/* (LATE_JUMP: a player who has just left the ground without jumping may still jump; =0 never once in the air) */
	sw.late_jump = spec_switch("LATE_JUMP", 1);
	/* (CAMO_DAMAGE: a hit takes from active camouflage only when it did damage, and never below a twentieth; =0 any
	hit, down to nothing) */
	sw.camo = spec_switch("CAMO_DAMAGE", 1);
	/* (DUAL_PENALTY: a dual wielded weapon fired while the other hand's has just fired has the tag's dual error and
	damage scale; =0 the single weapon's always) */
	sw.dual_penalty = spec_switch("DUAL_PENALTY", 1);
	/* (MELEE_OBJECTS: a player's strike damages whatever object it lands on, and pushes no vehicle; =0 bipeds only,
	and a vehicle pushed) */
	sw.melee_objects = spec_switch("MELEE_OBJECTS", 1);
	/* (h2-build6, the measurement factory's pass 1 - spec h2/data-globals.md DG-2, diff-port.md - newer than
	animation.md's strafe 1.71 / diagonal 2.07 where they disagree; =0 the older spec's values) */
	sw.factory = spec_switch("MOVE_FACTORY", 1);
	sw.foot_look = spec_switch("FOOT_LOOK", 1);
	/* (SEAT_FACING: a seat is offered to a player whose aim is within the seat's own angle of its entrance; =0 by
	distance alone) */
	sw.seat_facing = spec_switch("SEAT_FACING", 1);
	/* (FLIP_RULES: an overturned vehicle of any kind is righted by the action button of a player beside it, its spin
	held for up to two seconds - h2_spec_flip_level; =0 the earlier rule, tanks only, turned upright in place) */
	sw.flip_rules = spec_switch("FLIP_RULES", 1);
	/* (h2-build7: GHOST_RISE removed, audit M-1; RELOAD_FACTORY: the factory's sniper 71 / brute shot 94 / rocket 102,
	=0 AN-R's 70 / 70 / 104 - audit item 4; MELEE_STRIKE_20: h2-build6's hook that kept a lunging strike at the
	standing value, opt-in OFF until the spec settles 20 against 60 - audit M-3) */
	sw.reload_factory = spec_switch("RELOAD_FACTORY", 1);
	sw.strike20 = spec_switch("MELEE_STRIKE_20", 0);
	/* (melee by the attacker's speed, a Warthog stops on a parked
	vehicle, the seated look at a partial stick, a flip's press begun on the ground. HALO_H2_BUILD8=0: these
	rules off together; each HALO_H2_SPEC_<NAME> still decides its own) */
	{
		char const *round = getenv("HALO_H2_BUILD8");
		int on = !(round && *round && !atoi(round));

		sw.melee_speed = spec_switch("MELEE_SPEED", on);
		sw.warthog_contact = spec_switch("WARTHOG_CONTACT", on);
		sw.warthog_slope = spec_switch("WARTHOG_SLOPE", on);
		sw.look_table = spec_switch("SEAT_LOOK_TABLE", on);
		sw.flip_ground = spec_switch("FLIP_GROUND", on);
		/* (MELEE_SPEED replaces the lunge-scale hook it settles) */
		if (sw.melee_speed)
			sw.strike20 = 0;
	}
	/* (MELEE_PYRAMID: a Halo 2 weapon's strike reaches over its own damage pyramid and the lunge carries the player up
	to his target; =0 this engine's fixed fan and the five-update pull) */
	sw.pyramid = spec_switch("MELEE_PYRAMID", 1);
	/* (MELEE_REACH: whom a strike lunges at, by Halo 2's own reach rule, h2_spec_melee_reachable; =0 the measured
	1.55 wu between the bodies' centers within 45 degrees of the aim) */
	sw.melee_reach = spec_switch("MELEE_REACH", 1);
	sw.crouch_latch = spec_switch("CROUCH_LATCH", 1);
	sw.pitch_ramp = spec_switch("PITCH_RAMP", 1);
	/* (MELEE_TURN: during a lunge the player's aim turns toward his target, up to 540 deg/s; MELEE_SIGHT: a lunge only
	at a target seen from his eye; MELEE_LEVELS: the strike's three levels by his motion at the press, Halo 2's rule;
	=0 each: as before) */
	sw.melee_turn = spec_switch("MELEE_TURN", 1);
	sw.melee_sight = spec_switch("MELEE_SIGHT", 1);
	sw.melee_levels = spec_switch("MELEE_LEVELS", 1);
	sw.log = getenv("HALO_H2_SPEC_PLAY_LOG") ? atoi(getenv("HALO_H2_SPEC_PLAY_LOG")) : 0;
	/* (the switches in the log in Halo 2 mode only: a Halo 1 game reads them, unused) */
	if (!halo2_mode_game())
		return;
	platform_log("h2 spec play (h2-build8): melee_speed %d warthog_contact %d warthog_slope %d seat_look_table %d flip_ground %d", sw.melee_speed,
		sw.warthog_contact, sw.warthog_slope, sw.look_table, sw.flip_ground);
	platform_log("h2 spec play: move %d action %d (remote players %d) switch %d reload %d frag %d boost_lt %d melee %d boost %d riders %d caps %d yaw %d stick %d deaths %d hatch %d vbo(decompilation-derived) %d",
		sw.move, sw.action, sw.action_remote, sw.swap, sw.reload, sw.frag, sw.boost_lt, sw.melee, sw.boost, sw.riders, sw.caps, sw.yaw, sw.stick, sw.deaths,
		sw.hatch, sw.vbo);
	platform_log("h2 spec play (h2-build6/7): push %d seat_look %d diagonal %d banshee_floor %d warthog_gears %d flips %d shells %d melee_lunge %d wraith_dash %d move_factory %d foot_look %d reload_factory %d melee_strike_20 %d",
		sw.push, sw.look, sw.diagonal, sw.banshee_floor, sw.gears, sw.flips, sw.shells, sw.lunge, sw.dash, sw.factory, sw.foot_look, sw.reload_factory, sw.strike20);
}

static boolean spec_level(void)
{
	spec_switches();
	return h2_player_physics_level_fast();
}

/* ---------- SEAT_FACING */

boolean h3_level_direct_loaded(void);

/* (units.c's unit_find_nearby_seat) Halo 2 offers a seat only to a unit whose aim is within the seat's own angle of
the line to its entry marker (the seat tag's angle, h2_vehicles.c: the Warthog driver's 70 degrees, its gunner's
boarding seat 50); this engine offered it by distance alone, so a player with his back to a vehicle got its prompt.
Here: a player's aim against the line to the seat's entrance, on the level (his pitch not counted). TRUE for a seat
with no angle, for a unit nobody plays, standing on the entrance, and off a Halo 2 level */
boolean h2_spec_seat_faced(long unit_index, struct unit_seat const *seat, real_point3d const *entrance)
{
	struct unit_datum *unit;
	real dx, dy, d, fx, fy, f, c;

	if ((unsigned long)seat->unused[5] != UNIT_SEAT_FACING_MAGIC || !spec_level() || !sw.seat_facing || h3_level_direct_loaded())
		return TRUE;
	unit = unit_get(unit_index);
	if (unit->unit.player_index == NONE)
		return TRUE;
	memcpy(&c, &seat->unused[4], sizeof(c));
	dx = entrance->x - unit->object.position.x;
	dy = entrance->y - unit->object.position.y;
	d = sqrtf(dx * dx + dy * dy);
	fx = unit->unit.aiming_vector.i;
	fy = unit->unit.aiming_vector.j;
	f = sqrtf(fx * fx + fy * fy);
	if (d < 0.15f || f < 0.01f)
		return TRUE;
	if (sw.log)
	{
		/* (once a second a seat) */
		static long last[8];
		long slot = (long)(((unsigned long)seat->label[0] + (unsigned long)seat->label[2] + strlen(seat->label)) & 7);

		if (game_time_get() - last[slot] >= 30)
		{
			real off = (dx * fx + dy * fy) / (d * f);

			last[slot] = game_time_get();
			platform_log("h2 spec play %ld: seat %s: its entrance %.2f wu away, %.0f degrees off the aim (at most %.0f): %s", (long)game_time_get(),
				seat->label, d, acosf(PIN(off, -1.0f, 1.0f)) * 57.29578f, acosf(PIN(c, -1.0f, 1.0f)) * 57.29578f, off >= c ? "faced" : "not faced");
		}
	}
	return (dx * fx + dy * fy) / (d * f) >= c;
}

/* ---------- names */

static char const *spec_short_name(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "";
}

/* ---------- MOVE */

/* (input_xbox.c) the left stick's dead range on a Halo 2 level: the Xbox
game's 9000 of 32767 on every stick, the rest linear (Kirk's Halo 2
decompilation, the pad's read) - this engine's own, as the right stick and
the on-foot look already have it. The 25 % (8192) the movement was first
measured at is not the Xbox's: HALO_H2_STICK_QUARTER=1 keeps it */
static boolean spec_stick_quarter(void)
{
	static int quarter = -1;

	if (quarter < 0)
	{
		char const *value = getenv("HALO_H2_STICK_QUARTER");

		quarter = value && atoi(value) != 0;
	}
	return quarter != 0;
}

short h2_spec_left_stick_dead_range(short fallback)
{
	if (!h2_player_physics_level_fast())
		return fallback;
	spec_switches();
	return sw.move && spec_stick_quarter() ? (short)8192 : fallback;
}

/* (player_control.c) whether a full stick keeps the crouch button (this engine's Xbox rule drops it past 0.98 of
the stick): Halo 2 crouches at stick 1.0 (0.90 wu/s, ramp 0.155) - a probe's
crouch at full stick never held without this */
boolean h2_spec_crouch_full_stick(void)
{
	return spec_level() && sw.move;
}

/* CROUCH_LATCH (player_control.c, after this engine sets the crouch bit from the pad): Halo 2's crouch is a latch
(Kirk's Halo 2 decompilation, the pad's read): the frame the button goes down it crouches only in the air or with the
movement stick less than half way out (its length squared under 0.25); held, it stays as that frame left it, even
with the stick pushed out after; let go, it stands. So a crouch pressed at a full run does nothing until pressed
again, and one pressed standing still holds at a full stick (the 0.90 wu/s crouch walk measured). The keyboard's
crouch key crouches at any speed (Halo PC's rule, kept). DOWN the pad's button now (its press seen here as the
frame it is first down, as the original's first frame);
HALO_H2_SPEC_CROUCH_LATCH=0: the button as it is, at any stick */
boolean h3_level_direct_loaded(void);
static struct { boolean held, down; } spec_crouch[4];

/* the latch: *HELD the crouch, *WAS_DOWN the button's state the frame before, DOWN now */
boolean h2_spec_crouch_latch_rule(boolean *held, boolean *was_down, boolean down, boolean airborne, real stick_squared)
{
	if (down && !*was_down)
		*held = airborne || stick_squared < 0.25f;
	else if (!down)
		*held = FALSE;
	*was_down = down;
	return *held;
}

boolean h2_spec_crouch_latch(short local_player_index, boolean down, boolean airborne, real stick_squared, boolean keyboard, boolean crouch)
{
	if (local_player_index < 0 || local_player_index >= 4)
		return crouch;
	if (!spec_level() || !sw.move || !sw.crouch_latch || h3_level_direct_loaded())
	{
		spec_crouch[local_player_index].held = spec_crouch[local_player_index].down = FALSE;
		return crouch;
	}
	h2_spec_crouch_latch_rule(&spec_crouch[local_player_index].held, &spec_crouch[local_player_index].down, down, airborne, stick_squared);
	if (keyboard)
		return crouch;
	return spec_crouch[local_player_index].held;
}

/* (bipeds.c, a player's biped's movement: the crouch its speeds and acceleration are blended by) in Halo 2
the biped is crouched in update 0 itself (no transition), standing the update after the release, and
crouched speed ramps 0.155 a tick from rest to 0.90 - this engine blends by its crouch value, which takes the
biped's crouch transition time to arrive (measured: 1.44 after 5 updates, then down to 0.90). On a Halo
2 level a player's speeds use the crouch the biped is in now (its seat), 1 or 0; the body's height still moves by
the engine's transition */
real h2_spec_speed_crouch(long biped_index, real crouch)
{
	struct unit_datum *unit;

	if (!spec_level() || !sw.move || !(unit = unit_try_and_get(biped_index)) || unit->unit.player_index == NONE)
		return crouch;
	return unit->unit.animation.base_seat_index == _unit_base_seat_crouch ? 1.0f : 0.0f;
}

/* (bipeds.c, a player's biped's movement) strafe 1.71 standing (Halo 2's
globals say 2.0; measured 1.71), its ramp 0.27
a tick where the forward ramp is 0.32: the standing sideways part scaled
1.71 / run_sideways, the acceleration by the throttle's share of it */
void h2_spec_player_move(long biped_index, real crouch, real run_sideways_speed, real *forward_speed, real *sideways_speed, real *acceleration)
{
	struct unit_datum *unit;
	real uncrouch = 1.0f - crouch, ratio, i, j;
	real const base_acceleration = *acceleration;

	if (!spec_level() || !sw.move || run_sideways_speed <= 0.0f)
		return;
	unit = unit_try_and_get(biped_index);
	if (!unit || unit->unit.player_index == NONE)
		return;
	/* (MOVE_FACTORY: measurements of the original game put the strafe at 1.97 wu/s - the map's sideways 2.0 -
	where this port's 1.71 rule gave 1.70, and every direction reaching its speed at +0.32 a tick:
	the map's sideways speed and the forward ramp kept) */
	ratio = sw.factory ? 1.0f : 1.71f / run_sideways_speed;
	if (ratio >= 1.0f && !sw.diagonal)
		return;
	if (ratio > 1.0f)
		ratio = 1.0f;
	*sideways_speed -= run_sideways_speed * uncrouch * (1.0f - ratio);
	i = unit->unit.throttle.i < 0.0f ? -unit->unit.throttle.i : unit->unit.throttle.i;
	j = unit->unit.throttle.j < 0.0f ? -unit->unit.throttle.j : unit->unit.throttle.j;
	if (i + j > 0.0f)
		*acceleration *= 1.0f - uncrouch * (1.0f - ratio) * j / (i + j);
	/* DIAGONAL: a diagonal stick moves the body exactly along
	the stick (45 deg for a 45 deg stick - this engine's per-axis speeds, 2.25 forward and 1.71 sideways, put it at 37 deg),
	a full forward diagonal holds 2.07 (2.11 for one update first: not built) and a back diagonal 1.85-1.90, (0.5, 0.5)
	1.36-1.38; ramps 0.32 forward / back, 0.273 sideways, 0.297 diagonal. Here both axes get one speed, so the motion
	follows the throttle's direction: that speed is the measured one at 45 deg and, between an axis and the diagonal, read
	linearly in the angle (forward 2.25 -> 2.07 -> sideways 1.71; back 2.00 -> 1.875 -> 1.71: inferred between the
	measured directions). This engine's throttle for the measured sticks: (0.707, 0.707) and (1, 1) -> 0.71 a side,
	(0.5, 0.5) -> 0.47 (measured), so the held speed = that speed x the throttle's length (0.665 x 2.07 =
	1.38). The ramp likewise 0.32 -> 0.297 -> 0.273 a tick by the angle, as a share of this engine's 0.32. Standing only
	(the crouched table has no diagonal) */
	if (sw.diagonal && i > 0.0f && j > 0.0f && crouch <= 0.0f)
	{
		real angle = atan2f(j, i) * 57.29578f, speed, ramp;
		boolean back = unit->unit.throttle.i < 0.0f;
		/* (MOVE_FACTORY: the full forward diagonal 2.24 - "capped by the forward value" -, sideways 2.0, ramps
		0.32 in every direction; the back diagonal not remeasured: the older 1.875) */
		real const axis = back ? 2.00f : 2.25f, diagonal = back ? 1.875f : sw.factory ? 2.24f : 2.07f;
		real const side = sw.factory ? 2.0f : 1.71f;

		if (angle <= 45.0f)
		{
			speed = axis + (diagonal - axis) * angle / 45.0f;
			ramp = 0.32f + (0.297f - 0.32f) * angle / 45.0f;
		}
		else
		{
			speed = diagonal + (side - diagonal) * (angle - 45.0f) / 45.0f;
			ramp = 0.297f + (0.273f - 0.297f) * (angle - 45.0f) / 45.0f;
		}
		if (sw.factory)
			ramp = 0.32f;
		/* (a partial diagonal: the measured (0.5, 0.5) 1.36-1.38 and (0.35, 0.35) 0.39 are not a straight line through the
		full diagonal's 2.07 - this engine's throttle lengths for those sticks 0.665 and 0.269 -, so the held
		speed is read from that table by the throttle's length: 0 / 0.39 / 1.37 / 2.07 at 0 / 0.269 / 0.665 / 1, the
		back diagonal scaled 1.875 / 2.07. Toward an axis the table weighs less and the length's straight line more (a
		partial axis stick is linear): inferred between) */
		{
			static real const lengths[4] = { 0.0f, 0.269f, 0.665f, 1.0f }, speeds[4] = { 0.0f, 0.39f, 1.37f, 2.07f };
			real length = sqrtf(i * i + j * j), table = 1.0f, weight;
			int n;

			if (length > 1.0f)
				length = 1.0f;
			for (n = 1; n < 4; n++)
			{
				if (length <= lengths[n])
				{
					table = (speeds[n - 1] + (speeds[n] - speeds[n - 1]) * (length - lengths[n - 1]) / (lengths[n] - lengths[n - 1])) / 2.07f;
					break;
				}
			}
			weight = 1.0f - (angle > 45.0f ? angle - 45.0f : 45.0f - angle) / 45.0f;
			if (length > 0.001f)
				speed *= (table * weight + length * (1.0f - weight)) / length;   /* (the older table's shape, scaled to the full value: inferred) */
		}
		*forward_speed = speed;
		*sideways_speed = speed;
		*acceleration = base_acceleration * ramp / 0.32f;
	}
}

/* ---------- BOOST */

/* (units.c, each unit's update, before its controls are used) Halo 2's boost (h2_vehicle_boost.c: the rise,
peak, fall and dead time of a vehicle that has one, and its sound) - written for Project Ark's units.c and never
called in this engine before: held, the driver's crouch (BOOST_LT: his left trigger) and the stick forward.
h2-build5 (audit M-3 / M-4): the boost power for a player's driving only (spec h2/vehicles.md V-3 measures a
player holding LT; it says nothing of AI drivers boosting); the hatch / canopy on by default
(HALO_H2_SPEC_VEHICLE_HATCH=0: held open); the brake-tick rule VBO-1 opt-in (HALO_H2_VBO_DECOMP=1) */
void h2_spec_vehicle_unit_update(long unit_index)
{
	void h2_vehicle_boost_update_parts(long unit_index, unsigned long parts);
	struct unit_datum *vehicle, *driver;
	unsigned long parts = 4;    /* (h2_vehicle_boost.c's H2VB_PART_BOOST) */

	if (!spec_level() || !sw.boost || !(vehicle = unit_try_and_get(unit_index)) || vehicle->object.type != _object_type_vehicle)
		return;
	driver = vehicle->unit.driver_object_index != NONE ? unit_try_and_get(vehicle->unit.driver_object_index) : NULL;
	if (driver && driver->unit.player_index != NONE)
		parts |= 8;             /* (H2VB_PART_DRIVER_MAY_BOOST) */
	if (sw.hatch)
		parts |= 1;             /* (H2VB_PART_HATCH) */
	if (sw.vbo)
		parts |= 2;             /* (H2VB_PART_BRAKE) */
	/* WRAITH_DASH: the Wraith's boost is a dash - its peak 0.5 s after LT,
	3.7 again 1.2 s after it, and with LT still held the next dash ~4.2 s after the first (n = 4, the same shape). The
	tag's own boost gives the shape (measured: 9.18-9.19 at +0.3 s, 3.65 at +1.0 s) but the next dash 3.5 s
	after the last: the boost held off until 4.2 s (126 updates) after the last dash began */
	if (sw.dash && !strncmp(spec_short_name(vehicle->definition_index), "wraith", 6))
	{
		real h2_vehicle_boost_value(long vehicle_index);
		/* (16 slots, not 4 - a fifth Wraith went without the rule; emptied on a new map;
		a slot first seen with the boost already on - a machine that joined in mid-dash, or a Wraith met mid-dash -
		takes it as on with no known start, so it does not invent a later start than the host's and hold the next
		dash off past it) */
		enum { SPEC_DASH_SLOTS = 16 };
		static struct { long vehicle; long start; boolean on; } dash[SPEC_DASH_SLOTS];
		static unsigned long dash_generation;
		long tick = (long)game_time_get();
		int k, slot = -1;

		if (dash_generation != spec_generation())
		{
			memset(dash, 0, sizeof(dash));
			dash_generation = spec_generation();
		}
		for (k = 0; k < SPEC_DASH_SLOTS; k++)
		{
			if (dash[k].vehicle == unit_index)
				slot = k;
		}
		for (k = 0; slot < 0 && k < SPEC_DASH_SLOTS; k++)
		{
			if (dash[k].vehicle == 0 || !object_try_and_get(dash[k].vehicle) || dash[k].start > tick || tick - dash[k].start > 600)
			{
				slot = k;
				dash[k].vehicle = unit_index;
				dash[k].start = -100000;
				dash[k].on = h2_vehicle_boost_value(unit_index) > 0.0f;
			}
		}
		if (slot >= 0)
		{
			if (dash[slot].start > tick)
				dash[slot].start = -100000;
			if (tick - dash[slot].start < 126 && !dash[slot].on)
				vehicle->unit.control_flags &= ~(unsigned long)FLAG(_unit_control_crouch_modifier_bit);
		}
		h2_vehicle_boost_update_parts(unit_index, parts);
		if (slot >= 0)
		{
			boolean on = h2_vehicle_boost_value(unit_index) > 0.0f;

			if (on && !dash[slot].on)
			{
				dash[slot].start = tick;
				if (sw.log)
					platform_log("h2 spec play %ld: wraith %lx dash", tick, (unsigned long)unit_index);
			}
			dash[slot].on = on;
		}
		return;
	}
	h2_vehicle_boost_update_parts(unit_index, parts);
}

/* ---------- RIDERS */

/* (a rider the riders rule kills: thrown, airborne_dead until it lands, then landing_dead; read by
h2_spec_death_airborne) */
static struct { long unit; long tick; } spec_rider_death = { NONE, 0 };

/* (units.c, a unit's death) a Halo 2 level's vehicle destroyed: every rider dies in the same update, credited to
whoever destroyed the vehicle (its last attacker), the body thrown up 1.5 wu/s */
void h2_spec_vehicle_died(long unit_index, boolean feigned)
{
	void damage_kill_object_for_player(long object_index, long player_index);
	struct unit_datum *vehicle;
	struct unit_definition *definition;
	long killer_player = NONE;
	unsigned long latest = 0;
	short seat, k;

	if (feigned || !spec_level() || !sw.riders || !(vehicle = unit_try_and_get(unit_index)) || vehicle->object.type != _object_type_vehicle)
		return;
	/* (only the measured vehicles (Warthog, Ghost, Banshee, Spectre,
	Wraith, Scorpion) - not a turret, which was not measured -, and only destroyed by damage: a script's kill
	(unit_kill and the like: an act of god, drop pods, set pieces) keeps the engine's own way */
	{
		static char const *const covered[] = { "warthog", "ghost", "banshee", "spectre", "wraith", "scorpion" };
		char const *name = spec_short_name(vehicle->definition_index);
		boolean found = FALSE;

		for (k = 0; k < (short)(sizeof(covered) / sizeof(covered[0])); k++)
		{
			size_t n = strlen(covered[k]);

			if (!strncmp(name, covered[k], n) && (name[n] == 0 || name[n] == '_'))
				found = TRUE;
		}
		if (!found || (vehicle->object.damage_flags & (FLAG(_object_die_act_of_god_bit) | FLAG(_object_die_act_of_god_silent_bit) |
			FLAG(_object_die_act_of_god_no_statistics_bit))))
		{
			if (sw.log)
				platform_log("h2 spec play %ld: %s destroyed: riders rule not applied (%s)", (long)game_time_get(), name,
					found ? "a script's kill" : "not a vehicle the spec covers");
			return;
		}
	}
	definition = unit_definition_get(vehicle->definition_index);
	for (k = 0; k < MAXIMUM_ATTACKERS_PER_UNIT; k++)
	{
		struct unit_attacker const *a = &vehicle->unit.attackers[k];

		if (a->player_index != NONE && player_try_and_get(a->player_index) && a->game_time_stamp >= latest && a->damage_inflicted > 0.0f)
		{
			latest = a->game_time_stamp;
			killer_player = a->player_index;
		}
	}
	for (seat = 0; seat < definition->unit.seats.count; seat++)
	{
		long rider_index = unit_seat_occupant(unit_index, seat);
		struct unit_datum *rider = rider_index != NONE ? unit_try_and_get(rider_index) : NULL;

		if (!rider || TEST_FLAG(rider->object.damage_flags, _object_dead_bit))
			continue;
		/* (out of the seat first - a seat passes on or keeps off the damage dealt its rider -, then killed now:
		the kill credited to the player who destroyed the vehicle, or, with no such player, by the globals'
		falling damage as an act of god's death is) */
		unit_exit_seat_end(rider_index);
		spec_rider_death.unit = rider_index;
		spec_rider_death.tick = (long)game_time_get();
		if (killer_player != NONE)
			damage_kill_object_for_player(rider_index, killer_player);
		else
		{
			/* (the globals' falling damage block's head, as damage.c lays it out) */
			struct spec_falling_damage { long unused0[2]; real lower, upper; struct tag_reference falling_damage; };
			struct spec_falling_damage const *falling = scenario_get_game_globals()->falling_damage.count > 0 ?
				TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->falling_damage, 0, struct spec_falling_damage) : NULL;

			if (falling && falling->falling_damage.index != NONE)
			{
				struct damage_data damage;

				damage_data_new(&damage, falling->falling_damage.index);
				damage.scale = 1.0f;
				SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE);
				object_cause_damage(&damage, rider_index, NONE, NONE, NONE, NULL);
			}
		}
		rider = unit_try_and_get(rider_index);
		if (rider)
		{
			rider->object.translational_velocity.k += 1.5f / TICKS_PER_SECOND;
			if (sw.log)
				platform_log("h2 spec play %ld: %s destroyed: rider %lx (seat %d) dead %d (killer player %lx)", (long)game_time_get(),
					spec_short_name(vehicle->definition_index), (unsigned long)rider_index, (int)seat,
					TEST_FLAG(rider->object.damage_flags, _object_dead_bit) ? 1 : 0, (unsigned long)killer_player);
		}
	}
}

/* ---------- DEATHS */

static struct { long unit; long tick; boolean area; } spec_death_cause;

/* (units.c, a unit's damage, before its ping or death animation is chosen) area: the damage is an area's - this
engine deals a melee blow as one too (units.c), and a vehicle's collision; category: the damage effect's (damage.c's
list: 3 grenade, 4 high explosive, 6 melee, 1 falling, 9 vehicle). A blast is an area damage
that is neither a melee blow nor a collision, or a grenade's or high explosive's hit (a rocket's direct impact) - Halo 2
throws the body for frag, rocket and vehicle explosion. angle / valid: the angle
units.c computed between the damage's way and the unit's facing (0 = from behind), logged for the death probe */
void h2_spec_death_cause(long unit_index, boolean lethal, boolean area, short category, real angle, boolean valid)
{
	boolean blast = (area && category != 6 && category != 1 && category != 9) || category == 3 || category == 4;

	if (sw.log && (lethal || sw.log > 1))
	{
		struct object_datum *object = object_try_and_get(unit_index);

		platform_log("h2 spec play %ld: %lx %s damage (area %d category %d -> blast %d) angle %.1f deg (%s) facing %.3f %.3f",
			(long)game_time_get(), (unsigned long)unit_index, lethal ? "lethal" : "non-lethal", (int)area, (int)category, (int)blast, angle * 57.29578f,
			valid ? "valid" : "no direction", object ? object->object.forward.i : 0.0f, object ? object->object.forward.j : 0.0f);
	}
	if (!lethal)
		return;
	spec_death_cause.unit = unit_index;
	spec_death_cause.tick = (long)game_time_get();
	spec_death_cause.area = (!spec_level() || sw.deaths) ? blast : area;
}

/* (damage.c, a biped pushed by a hit, before the push) this engine's push (bipeds.c, biped_accelerate) turns a
biped on foot to face the way it is pushed - before units.c reads the hit's direction against its facing, so every
pushed hit read as from behind (in tests every kill played a :back: cell, even a frontal kill).
So the facing before the push is kept for that reading (DEATHS) */
static struct { long unit; long tick; real_vector2d forward; } spec_push = { NONE, 0, { 0.0f, 0.0f } };

void h2_spec_death_push(long biped_index)
{
	struct object_datum *object = object_try_and_get(biped_index);

	if (!object || !spec_level() || !sw.deaths)
		return;
	spec_push.unit = biped_index;
	spec_push.tick = (long)game_time_get();
	spec_push.forward.i = object->object.forward.i;
	spec_push.forward.j = object->object.forward.j;
}

/* (damage.c, a biped pushed by a hit, after h2_spec_death_push) PUSH: this
engine's push (bipeds.c biped_accelerate) turns a living biped on foot to face along every round that hits it and
marks it airborne - so the second round of a burst found it already turned (bullet kills back 14 / front 8 / right 5
in a test) and enemies and the player's body snapped round when hit. Halo 2 has no turn and no
lift for a round: a bullet kill plays the s_kill / h_kill cell of the side it came from (the original game:
Grunt s_kill:right:gut x2 - a body turned by the round would read "back"), only a blast kill is thrown airborne
(seen in the original game), and a standing body turns only toward its aim. So on a Halo 2 level a biped hit by anything
but an area damage keeps its facing and its footing (not marked airborne or slipping, no spin). Its velocity: the
round's push on a living body has not been measured - the
engine's own push is kept (halved for a living body, as biped_accelerate does; the round that kills it the full
push). Blasts, bodies already dying and the engine's special units keep biped_accelerate. TRUE: the push is done (melee blows: below) */
boolean h2_spec_bullet_push(long biped_index, unsigned long damage_flags, short category, real_vector3d const *acceleration)
{
	struct biped_datum *biped;
	boolean dead, killed_now;
	real scale;

	/* (a melee blow - an area damage in this engine, category 6 - too: the original game measured strike
	after strike from the front of a dummy, 20 each (shield 1.0 -> 0.714 -> 0.429): the first strike had not turned it,
	or the next would have come from behind and killed it. In a test the second front strike read
	"from behind" with the engine's turn) */
	if (!spec_level() || !sw.push || (TEST_FLAG(damage_flags, _damage_area_of_effect_bit) && category != 6))
		return FALSE;
	biped = (struct biped_datum *)object_try_and_get(biped_index);
	if (!biped || biped->object.type != _object_type_biped ||
		TEST_FLAG(unit_definition_get(biped->definition_index)->unit.flags, _unit_is_special_bit))
	{
		return FALSE;
	}
	dead = TEST_FLAG(biped->object.damage_flags, _object_dead_bit) != 0;
	killed_now = dead && biped->unit.animation.state != _unit_state_dying && biped->unit.animation.state != _unit_state_dying_airborne;
	if (dead && !killed_now)
		return FALSE;
	scale = dead ? 1.0f : 0.5f;
	biped->object.translational_velocity.i += acceleration->i * scale;
	biped->object.translational_velocity.j += acceleration->j * scale;
	biped->object.translational_velocity.k += acceleration->k * scale;
	SET_FLAG(biped->object.flags, _object_at_rest_bit, FALSE);
	if (sw.log > 1)
		platform_log("h2 spec play %ld: %s %lx pushed by a round%s: %.3f wu/s, facing kept %.1f deg, on the ground %d", (long)game_time_get(),
			spec_short_name(biped->definition_index), (unsigned long)biped_index, killed_now ? " that killed it" : "",
			magnitude3d(acceleration) * scale * TICKS_PER_SECOND, atan2f(biped->object.forward.j, biped->object.forward.i) * 57.29578f,
			!TEST_FLAG(biped->biped.flags, _biped_airborne_bit));
	return TRUE;
}

/* (units.c, the facing a hit's direction is read against) */
void h2_spec_death_facing(long unit_index, real_vector2d *forward)
{
	if (spec_push.unit != unit_index || spec_push.tick != (long)game_time_get() || !spec_level() || !sw.deaths)
		return;
	*forward = spec_push.forward;
	spec_push.unit = NONE;
}

/* (units.c, a biped killed) whether it dies "airborne" - airborne_dead, then landing_dead when it lands: on a
Halo 2 level a kill by a blast always is (the body thrown, ~20 seen), a death in the air is (the
biped airborne three updates, as bipeds.c's dying rule counts it), and any other kill plays the s_kill / h_kill of
the hit's direction (Grunt s_kill:right:gut, Elite s_kill:back:gut) - this engine's airborne flag alone, set
by a bullet's push for an update, had every kill in the air */
boolean h2_spec_death_airborne(long unit_index, boolean airborne)
{
	struct object_datum *object;

	if (!spec_level() || !sw.deaths || !(object = object_try_and_get(unit_index)) || object->object.type != _object_type_biped)
		return airborne;
	if (spec_death_cause.unit == unit_index && spec_death_cause.tick == (long)game_time_get() && spec_death_cause.area)
		return TRUE;
	if (spec_rider_death.unit == unit_index && spec_rider_death.tick == (long)game_time_get())
		return TRUE;
	return airborne && ((struct biped_datum *)object)->biped.airborne_ticks >= 3;
}

/* (units.c, a death's or hard ping's animation looked up by kind, direction and body part) in Halo 2
a cell the graph does not have falls back to the gut (part 0) of the same direction; this engine had none
then - every Grunt killed by a head or limb hit played no death and fell into landing_dead */
long h2_spec_damage_animation_gut(long unit_index, void *animation_graph, short type, short direction, long selected)
{
	struct animation_graph *graph = (struct animation_graph *)animation_graph;
	short index;

	if (sw.log)
		platform_log("h2 spec play %ld: %lx death/hard ping animation type %d direction %d: cell %ld (table %ld)", (long)game_time_get(),
			(unsigned long)unit_index, (int)type, (int)direction, selected, graph ? (long)graph->unit_damage_animations.count : -1L);
	if (selected != NONE || !graph || !spec_level() || !sw.deaths || type < 0 || type >= 4 || direction < 0 ||
		direction >= 4)
	{
		return selected;
	}
	/* (the gut of the same direction - Halo 2's rule -; inferred beyond it, for a graph that has not that
	either - a Grunt's s_kill:back -: the other kill of the same direction - h_kill:back:gut is the Grunt's seen
	death from behind -, then the front's gut) */
	{
		short const tries[3][2] = { { type, direction }, { (short)(type == 2 ? 3 : type == 3 ? 2 : type), direction }, { type, 0 } };
		int t;

		for (t = 0; t < 3; t++)
		{
			index = build_damage_animation_index(tries[t][0], tries[t][1], 0);
			if (index >= 0 && index < graph->unit_damage_animations.count &&
				animation_graph_animation_index_get(&graph->unit_damage_animations)[index].animation_index != NONE)
			{
				return animation_graph_animation_index_get(&graph->unit_damage_animations)[index].animation_index;
			}
		}
	}
	return selected;
}

/* ---------- VEHICLE CAPS */

/* the measured caps a player's driving holds (wu/s along the vehicle's forward, deg/s): forward, reverse,
boosted forward (0: none), yaw rate, whether it flies; the Warthog has none (wheel physics, not capped), nor
the Scorpion (its measured 2.4-2.6 is not explained by the cap rule) */
static struct spec_vehicle_cap { char const *name; real forward, reverse, boosted, yaw; boolean flies; } const spec_vehicle_caps[] = {
	{ "ghost", 5.2f, 2.51f, 0.0f, 167.0f, FALSE },       /* 5.0-5.2 steady, reverse 2.51; boost not capped (8.1-9.9); yaw 167 */
	{ "banshee", 4.50f, 0.0f, 11.24f, 142.0f, TRUE },    /* 4.50, no reverse; boosted 11.24; yaw 142 */
	{ "spectre", 4.51f, 2.00f, 0.0f, 157.0f, FALSE },    /* 4.51 / 2.00; yaw 157 */
	{ "wraith", 3.70f, 2.30f, 0.0f, 181.0f, FALSE },     /* 3.70 / 2.30; yaw 181 (dash: the tag boost, uncapped while it lasts - measured peak 9.2, 3.65 again 1.3 s on) */
};

/* a vehicle's speed along its forward at the end of the last update's cap (now's kept for the next):
NONE-like 0 when not seen the update before */
static real spec_vehicle_speed_before(long vehicle_index, real now)
{
	static struct { long vehicle; long tick; real speed; } last[8];
	long tick = (long)game_time_get();
	real before = now;
	int k, slot = -1;

	for (k = 0; k < 8; k++)
	{
		if (last[k].vehicle == vehicle_index)
			slot = k;
	}
	for (k = 0; slot < 0 && k < 8; k++)
	{
		if (last[k].vehicle == 0 || last[k].tick < tick - 30 || last[k].tick > tick)
			slot = k;
	}
	if (slot < 0)
		return now;
	if (last[slot].vehicle == vehicle_index && last[slot].tick == tick - 1)
		before = last[slot].speed;
	else if (last[slot].vehicle == vehicle_index && last[slot].tick == tick)
		before = last[slot].speed;   /* (a second call this update: the first's answer is gone; keep "now") */
	if (!(last[slot].vehicle == vehicle_index && last[slot].tick == tick))
	{
		last[slot].vehicle = vehicle_index;
		last[slot].tick = tick;
		last[slot].speed = now;
		return before;
	}
	last[slot].speed = now;
	return before;
}

/* WARTHOG_GEARS: the Warthog reverses from rest at
-2.05 / -3.02 / -3.50 wu/s after 20 / 40 / 60 updates (top -3.47..-3.9) - its reverse gear (ratio -0.7) and that gear's
torque curve, not its "max reverse" 3. This engine's force model reverses it slower (measured: -1.94 /
-2.60 / -2.77, top -2.86). Short of a gear model built from the measurements (or, short of that, from the measured
curves), a player's Warthog backing up at full stick is given the measured curve's gain where the model's is
less: by its backward speed, 0.1025 wu/s an update up to 2.05, 0.0485 to 3.02, 0.024 to 3.50, then 0.005 to 3.60
(inferred: the curve read as a function of speed; partial sticks scaled by the stick). Only ever adds backward speed;
on the ground, upright. Forward: 3.82 / 6.27 at 1 / 2 s against the measured 3.62 +- 0.31 / 5.64 +- 0.46 - left as is.
(closed loop) "before" is the speed the vehicle really left the last update with (the model's,
or ours where we topped it up); the curve's step from it is a flat-ground step, so gravity's share along the slope is
added to it as the model's own step has it (backing up a hill loses what gravity takes); and the top-up is never more
than the curve's step plus the model's own drag above its top (0.04 wu/s an update at -3.57, measured;
0.05 allowed), so speed a wall, a rock or another vehicle takes off is not made up - backed into one it pushes no
harder than one step of the curve. Players' Warthogs only: h2_spec_vehicle_cap returns for an AI driver (the
measurements are of a player's) */
static void spec_warthog_reverse(long vehicle_index, struct unit_datum *vehicle)
{
	static struct { long vehicle; long tick; real speed; long blocked; real contact; long reverse_start; } last[8];
	long tick = (long)game_time_get();
	real throttle = vehicle->unit.throttle.i, speed, before, gain, want, slope_share;
	int k, slot = -1;

	speed = dot_product3d(&vehicle->object.translational_velocity, &vehicle->object.forward) * TICKS_PER_SECOND;
	for (k = 0; k < 8; k++)
	{
		if (last[k].vehicle == vehicle_index)
			slot = k;
	}
	if (slot < 0)
	{
		for (k = 0; k < 8; k++)
		{
			if (last[k].vehicle == 0 || last[k].tick < tick - 30 || last[k].tick > tick)
			{
				slot = k;
				break;
			}
		}
	}
	if (slot < 0)
		return;
	before = last[slot].vehicle == vehicle_index && last[slot].tick == tick - 1 ? last[slot].speed : speed;
	if (last[slot].vehicle != vehicle_index)
		last[slot].blocked = 0, last[slot].reverse_start = 0;
	/* (WARTHOG_SLOPE: when this reverse began - the stick back from at rest or forward) */
	if (throttle >= -0.3f || speed > 0.25f || last[slot].vehicle != vehicle_index || last[slot].tick != tick - 1)
		last[slot].reverse_start = tick;
	last[slot].vehicle = vehicle_index;
	last[slot].tick = tick;
	last[slot].speed = speed;
	/* (WARTHOG_CONTACT: in the original game, backed into a parked Scorpion at ~3.1 wu/s the Warthog stops - 0.04-0.14
	wu/s after the contact - and the Scorpion moves 0.11 wu; it is not pushed along (this port before: 2.47 wu/s mean, this
	engine's own model 1.77). The contact: the backward speed drops by more than 0.25 wu/s in an update with a vehicle no
	one drives behind, within the two bounding spheres; then, while the stick is held back and that vehicle is still
	there, the Warthog backs no faster than 0.1 wu/s) */
	if (sw.warthog_contact)
	{
		if (throttle >= -0.3f)
			last[slot].blocked = 0;
		else
		{
			if (!last[slot].blocked && before < -1.0f && speed > before + 0.25f)
			{
				struct object_iterator others;
				struct unit_datum *other;
				real best = 1e9f;

				object_iterator_new(&others, FLAG(_object_type_vehicle), 0);
				while ((other = (struct unit_datum *)object_iterator_next(&others)) != NULL)
				{
					real dx = other->object.bounding_sphere_center.x - vehicle->object.bounding_sphere_center.x;
					real dy = other->object.bounding_sphere_center.y - vehicle->object.bounding_sphere_center.y;
					real d = sqrtf(dx * dx + dy * dy);

					/* (measured against a parked Scorpion only (n 3): the stop for a tank no one drives -
					a Scorpion, a Wraith (the Wraith inferred); a parked light vehicle keeps this engine's push) */
					if (others.index == vehicle_index || other->unit.driver_object_index != NONE || TEST_FLAG(other->object.damage_flags, _object_dead_bit) ||
						!spec_flip_tank(other->definition_index) ||
						-(dx * vehicle->object.forward.i + dy * vehicle->object.forward.j) <= 0.0f ||
						d > vehicle->object.bounding_sphere_radius + other->object.bounding_sphere_radius || d >= best)
					{
						continue;
					}
					best = d, last[slot].blocked = others.index, last[slot].contact = d;
				}
				if (last[slot].blocked && sw.log)
					platform_log("h2 spec play %ld: warthog reverse: contact with %s %lx at %.2f wu/s (%.2f before), %.2f wu apart: stops", tick,
						spec_short_name(object_get(last[slot].blocked)->definition_index), (unsigned long)last[slot].blocked, speed, before, best);
			}
			if (last[slot].blocked)
			{
				struct object_datum *other = object_try_and_get(last[slot].blocked);
				real dx = other ? other->object.bounding_sphere_center.x - vehicle->object.bounding_sphere_center.x : 0.0f;
				real dy = other ? other->object.bounding_sphere_center.y - vehicle->object.bounding_sphere_center.y : 0.0f;

				if (!other || sqrtf(dx * dx + dy * dy) > last[slot].contact + 0.3f)
					last[slot].blocked = 0;
				else
				{
					if (speed < -0.1f)
					{
						real off = (speed + 0.1f) / TICKS_PER_SECOND;

						vehicle->object.translational_velocity.i -= vehicle->object.forward.i * off;
						vehicle->object.translational_velocity.j -= vehicle->object.forward.j * off;
						vehicle->object.translational_velocity.k -= vehicle->object.forward.k * off;
						last[slot].speed = -0.1f;
					}
					if (sw.log > 1 && (tick % 5) == 0)
						platform_log("h2 spec play %ld: warthog reverse held at the contact: %.2f -> %.2f", tick, speed, MAX(speed, -0.1f));
					return;
				}
			}
		}
	}
	if (throttle >= -0.3f || vehicle->object.up.k <= 0.7f || before > 0.25f)
		return;
	/* (the measured curve's gain at the speed it had: backward speeds positive) */
	{
		real back = -before;

		gain = back < 2.05f ? 0.1025f : back < 3.02f ? 0.0485f : back < 3.50f ? 0.024f : back < 3.60f ? 0.005f : 0.0f;
	}
	gain *= (-throttle - 0.25f) / 0.75f;
	/* (the curve is flat ground's: on a slope gravity's share along the vehicle's forward this update is added on
	top, as the model's own step has it - backing up a hill it loses what gravity takes, down one it gains it; the
	vehicle's gravity scale taken as 1, inferred) */
	/* (WARTHOG_SLOPE: backing down a grade of 0.16-0.19 gains only 0.10-0.15 wu/s over flat ground at
	+20 / +40 updates, not gravity's full share (0.76 wu/s a second at 0.19): a fifth of it downhill, inferred from those
	two points; uphill the full share, as measured (-1.84..-1.96 / -2.78..-2.87 / -3.17..-3.25 against ours -1.80 / -2.69 / -3.16)) */
	/* (later measurements: downhill minus flat +0.08 / +0.15 / +0.14 at +20 / +40 / +60 = ~1/6 of gravity's share for the first
	1.3 s, then the cap rises only ~0.05-0.1: 1/6 for 39 updates from the reverse's start, then none. Uphill as before
	(full share: -0.33 / -0.33 / -0.28 against flat, measured -0.26 / -0.24 / -0.29)) */
	slope_share = sw.warthog_slope && vehicle->object.forward.k > 0.0f ? (tick - last[slot].reverse_start < 39 ? 1.0f / 6.0f : 0.0f) : 1.0f;
	want = before - gain - slope_share * global_gravity * vehicle->object.forward.k * TICKS_PER_SECOND;
	if (want < speed - (gain + 0.05f))
		want = speed - (gain + 0.05f);
	if (speed > want && gain > 0.0f)
	{
		real off = (speed - want) / TICKS_PER_SECOND;

		vehicle->object.translational_velocity.i -= vehicle->object.forward.i * off;
		vehicle->object.translational_velocity.j -= vehicle->object.forward.j * off;
		vehicle->object.translational_velocity.k -= vehicle->object.forward.k * off;
		last[slot].speed = want;
		if (sw.log > 1 && (tick % 5) == 0)
			platform_log("h2 spec play %ld: warthog reverse %.2f -> %.2f (the model's %.2f)", tick, before, want, speed);
	}
}

/* (h2_vehicle_physics.c, a Halo 2 vehicle's force model update, after its physics step: the step has already moved
and turned the vehicle by the velocities it had then, so a cap set on the velocities alone would only show in them -
an earlier yaw cap on the velocities alone: the Banshee still turned 207 deg/s. So the excess is taken off the step's move and turn as
well.) grounded: its pads or hull touch the ground. The measured caps are flat-ground values (valley lanes): held
only upright (up.k > 0.7) and level within 15 deg (|forward.k| < 0.26), a hovering vehicle only on the ground - not
thrown, falling, nose-down off a drop, nor a Banshee in a dive (no value measured there) */
void h2_spec_vehicle_cap(long vehicle_index, boolean grounded)
{
	real h2_vehicle_boost_value(long vehicle_index);
	struct unit_datum *vehicle, *driver;
	struct spec_vehicle_cap const *cap = NULL;
	char const *name;
	real forward, limit, reverse, rate, yaw_limit, boost, before, off = 0.0f;
	int k;

	boolean vehphys1_handles(long vehicle_index);
	/* (the Warthog and the Ghost handle by h2_vehphys1.inc's tyres and controller - no caps here;
	HALO_H2_VEHPHYS1=0 as before. But the Warthog's reverse rules below - WARTHOG_CONTACT,
	WARTHOG_SLOPE and the measured reverse curve - still act, as they did before that model) */
	boolean handled = vehphys1_handles(vehicle_index);

	if (!spec_level() || !sw.caps || !(vehicle = unit_try_and_get(vehicle_index)) || vehicle->object.type != _object_type_vehicle ||
		vehicle->unit.driver_object_index == NONE || !(driver = unit_try_and_get(vehicle->unit.driver_object_index)) ||
		driver->unit.player_index == NONE || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
	{
		return;
	}
	name = spec_short_name(vehicle->definition_index);
	for (k = 0; k < (int)(sizeof(spec_vehicle_caps) / sizeof(spec_vehicle_caps[0])); k++)
	{
		size_t n = strlen(spec_vehicle_caps[k].name);

		if (!strncmp(name, spec_vehicle_caps[k].name, n) && (name[n] == 0 || name[n] == '_'))
			cap = &spec_vehicle_caps[k];
	}
	if (!cap && sw.gears && (!strcmp(name, "warthog") || !strncmp(name, "warthog_", 8)) && grounded)
		spec_warthog_reverse(vehicle_index, vehicle);
	if (!cap || handled)
		return;
	if ((!cap->flies && !grounded) || vehicle->object.up.k <= 0.0f)
		return;
	/* (only ever slowed to the cap: a driver below it - easing, uphill - is left alone) */
	forward = dot_product3d(&vehicle->object.translational_velocity, &vehicle->object.forward) * TICKS_PER_SECOND;
	boost = h2_vehicle_boost_value(vehicle_index);
	before = cap->flies ? spec_vehicle_speed_before(vehicle_index, forward) : forward;
	limit = cap->forward;
	reverse = cap->reverse;
	/* (the speed held scales with the stick like the player's run, cap x (s - 0.25)
	/ 0.75 - the throttle after the 25 % dead zone (MOVE); the Banshee not below its idle floor 1.80 (the floor
	itself: BANSHEE_FLOOR below). VEHICLE_STICK=0: the caps an upper bound at any stick) */
	if (sw.stick)
	{
		real throttle = vehicle->unit.throttle.i;

		if (throttle >= 0.0f)
			limit = MAX(cap->forward * throttle, cap->flies ? 1.80f : 0.0f);
		else
			reverse = cap->reverse * -throttle;
	}
	if (boost > 0.0f)
		limit = cap->boosted > 0.0f ? cap->forward + (cap->boosted - cap->forward) * boost : 0.0f;
	if (limit > 0.0f && forward > limit)
	{
		off = (forward - limit) / TICKS_PER_SECOND;
		/* (below the full cap the stick's lower one is reached gradually: the Banshee released
		from 4.50 is at 1.80 in 7 updates, 0.386 wu/s an update; the same slope used for every hover vehicle and every
		stick change, inferred) */
		if (sw.stick && boost <= 0.0f && forward <= cap->forward + 0.05f && off > 0.386f / TICKS_PER_SECOND)
			off = 0.386f / TICKS_PER_SECOND;
	}
	else if (reverse > 0.0f && forward < -reverse)
		off = (forward + reverse) / TICKS_PER_SECOND;
	/* BANSHEE_FLOOR: the Banshee never hovers still - with the
	stick centred (or below half: 0.5 holds 1.80 too) it flies on at 1.80 wu/s; let go from below that it comes back
	up at ~0.2 wu/s an update; held back it slows toward -0.3 (1.4 -> -0.32 over ~2.5 s) and no further (no reverse) */
	else if (sw.banshee_floor && cap->flies && boost <= 0.0f)
	{
		/* (a hovering Banshee counts as "grounded" here - its pads reach the ground - so no test of it: an earlier version had one
		and the rule never acted; level and upright only, below) */
		if (vehicle->unit.throttle.i >= 0.0f && forward < 1.80f - 0.005f && before <= 1.80f + 0.005f)
			off = -MIN(0.2f, 1.80f - forward) / TICKS_PER_SECOND;
		else if (vehicle->unit.throttle.i < 0.0f && forward < -0.30f)
			off = (forward + 0.30f) / TICKS_PER_SECOND;
	}
	/* (BANSHEE_FLOOR: let go from its 4.50 the Banshee slows 4.50 -> 3.82, 3.29, 2.92, 2.59, 2.25, 1.92, 1.80 - 7
	updates; this engine's force model with the cap's gradual lower bound drops it 4.24 -> 2.93 -> 2.24 -> 1.80 (measured
	here). With the stick centred the speed lost an update is the measured one at that speed - 0.68 at 4.50, 0.53 at
	3.82, 0.37 at 3.29, 0.34 below, read linearly between - down to 1.80) */
	/* (the stick let go: the stick's cap at or under the 1.80 floor - this engine's flying model keeps a 0.4 throttle with
	the stick centred, 0.4 x 4.50 = 1.80, so the throttle is not 0 then) */
	if (sw.banshee_floor && sw.stick && cap->flies && boost <= 0.0f && vehicle->unit.throttle.i >= 0.0f && limit <= 1.80f + 0.01f &&
		before > 1.80f + 0.005f)
	{
		real loss = before >= 4.50f ? 0.68f : before >= 3.82f ? 0.53f + (0.68f - 0.53f) * (before - 3.82f) / 0.68f :
			before >= 3.29f ? 0.37f + (0.53f - 0.37f) * (before - 3.29f) / 0.53f : 0.34f;
		real want = MAX(1.80f, before - loss);

		off = (forward - want) / TICKS_PER_SECOND;
		if (sw.log)
			platform_log("h2 spec play %ld: banshee let go: %.2f -> %.2f (the model's %.2f)", (long)game_time_get(), before, want, forward);
	}
	/* (the stick held back slows it toward -0.3, 1.4 -> -0.32 over ~2.5 s - 0.023 wu/s an update, inferred as even
	- and no further; this engine's model held 1.80 with the stick back. The driver's stick read, the
	model keeping its own throttle at 0.4) */
	if (sw.banshee_floor && cap->flies && boost <= 0.0f && driver->unit.throttle.i < -0.01f)
	{
		real want = MAX(-0.30f, MIN(before, forward) - 0.023f);

		if (before < -0.30f)
			want = -0.30f;
		off = (forward - want) / TICKS_PER_SECOND;
		if (sw.log > 1)
			platform_log("h2 spec play %ld: banshee stick back: %.2f -> %.2f (the model's %.2f)", (long)game_time_get(), before, want, forward);
	}
	/* (the speed cap level and upright only - not a dive, a drop, a tumble) */
	if (vehicle->object.up.k <= (cap->flies ? 0.5f : 0.7f) || vehicle->object.forward.k >= 0.26f || vehicle->object.forward.k <= -0.26f)
		off = 0.0f;
	/* (GHOST_RISE - the Ghost's gain from rest taken at 0.84 of the model's after
	7 updates - removed. It rested on one trace of the original game on one lane, cut every later gain under the cap too, not only
	a start from rest, and moved the Ghost away from both measured tables (4.79 +- 0.30 wu/s at
	1 s, and 4.54 +- 0.68): this port's own rise is left as it is until the curve is confirmed) */
	if (cap->flies && off != 0.0f)
		spec_vehicle_speed_before(vehicle_index, forward - off * TICKS_PER_SECOND);
	if (off != 0.0f)
	{
		real_point3d position = vehicle->object.position;
		struct location location;

		vehicle->object.translational_velocity.i -= vehicle->object.forward.i * off;
		vehicle->object.translational_velocity.j -= vehicle->object.forward.j * off;
		vehicle->object.translational_velocity.k -= vehicle->object.forward.k * off;
		/* (the step's move along the way it came back by the excess) */
		position.x -= vehicle->object.forward.i * off;
		position.y -= vehicle->object.forward.j * off;
		position.z -= vehicle->object.forward.k * off;
		scenario_location_from_line(&location, &vehicle->object.location, &vehicle->object.position, &position);
		object_translate(vehicle_index, &position, &location);
	}
	/* (the yaw rate the driver steers: its own switch, VEHICLE_YAW, OFF by default; any bank of a flying one, a
	hovering one upright - not tumbled by a blast) */
	if (!sw.yaw || (!cap->flies && vehicle->object.up.k <= 0.5f))
		return;
	yaw_limit = cap->yaw * 0.0174532925f / TICKS_PER_SECOND;
	rate = vehicle->object.angular_velocity.k;
	if (rate > yaw_limit || rate < -yaw_limit)
		vehicle->object.angular_velocity.k = rate > 0.0f ? yaw_limit : -yaw_limit;
	/* (the heading's own change this update - what was measured: the turn about the other axes of a tilted or banked
	vehicle turns its heading too (measured: the Ghost's heading 183 deg/s with its yaw velocity at 167) -
	held to the cap by turning the step's result back about the vertical) */
	{
		static struct { long vehicle; long tick; real heading; } last[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];   /* (a driver each, at most) */
		static unsigned long last_generation;
		long tick = (long)game_time_get();
		real heading = atan2f(vehicle->object.forward.j, vehicle->object.forward.i);
		int slot = -1, free_slot = -1;

		/* (after a long game a new one's ticks are lower and no slot
		was ever freed - the hold silently stopped. The table is emptied on a new map, and a slot whose tick is ahead
		of the game's (a revert, a new game) is free) */
		if (last_generation != spec_generation())
		{
			memset(last, 0, sizeof(last));
			last_generation = spec_generation();
		}
		for (k = 0; k < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; k++)
		{
			if (last[k].vehicle != 0 && last[k].tick > tick)
				last[k].vehicle = 0;
		}
		for (k = 0; k < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; k++)
		{
			if (last[k].vehicle == vehicle_index)
				slot = k;
			else if (free_slot < 0 && (last[k].vehicle == 0 || last[k].tick < tick - 30))
				free_slot = k;
		}
		if (slot < 0)
			slot = free_slot;
		if (slot >= 0)
		{
			if (last[slot].vehicle == vehicle_index && last[slot].tick == tick - 1)
			{
				real delta = heading - last[slot].heading, excess;

				while (delta > 3.14159265f)
					delta -= 6.2831853f;
				while (delta < -3.14159265f)
					delta += 6.2831853f;
				excess = delta > yaw_limit ? delta - yaw_limit : delta < -yaw_limit ? delta + yaw_limit : 0.0f;
				if (excess != 0.0f)
				{
					real_vector3d const z = { 0.0f, 0.0f, 1.0f };
					real sine_value = sinf(-excess), cosine_value = cosf(-excess);

					rotate_vector_about_axis(&vehicle->object.forward, &z, sine_value, cosine_value);
					rotate_vector_about_axis(&vehicle->object.up, &z, sine_value, cosine_value);
					normalize3d(&vehicle->object.forward);
					normalize3d(&vehicle->object.up);
					heading -= excess;
					if (sw.log && (tick % 15) == 0)
						platform_log("h2 spec play %ld: %s heading %.1f deg/s held to %.1f", tick, name, delta * TICKS_PER_SECOND * 57.29578f, cap->yaw);
				}
			}
			last[slot].vehicle = vehicle_index;
			last[slot].tick = tick;
			last[slot].heading = heading;
		}
	}
}

/* ---------- SEAT_LOOK */

/* (player_control.c, a local player's look from the pad, after the engine's rate) a Halo 2 driver's camera turns at
the seat's measured look rate: full look stick 2.0 -> 5.0 deg an update for the Ghost and the Warthog (150 deg/s top,
+0.13 an update), Banshee 1.67 -> 4.18 (125 deg/s), Scorpion 1.36 -> 3.34 (100 deg/s) - each starts at 40 % of its top
and grows by 2.6 % of it an update (the on-foot shape scaled down, "the same shape"). The vehicle then turns
toward the camera at its own limit (167 / 142 are the vehicles' peaks with the camera at 5 deg an update), so a
held turn settles at the camera's rate (without this, ours held 167 / 142 as long as the stick was held).
Partial stick: half stick 0.15-0.18 (Ghost), 0.13 (Banshee), 0.09-0.13 (Scorpion) deg an update = 3.1 % of the top,
as on foot (0.31 of 10); on foot 0.75 -> 1.36 of 10 = 13.6 %; 0.25 and below nothing - the shares between
those points read linearly from that table (inferred). The stick here is after this engine's right-stick dead zone
(9000 of 32767); the measured values are the raw stick's: read back through it. Not the passengers, gunners, Spectre or
Wraith (not measured); not the mouse.
The ramp counts held TIME, not calls: this hook runs once a drawn frame, and a frame is
facing_scale updates long (time_delta x 30: 0.5 at 60 Hz, 0.21 at 144 Hz, 1.5 at 20 fps). An earlier version counted calls
and restarted whenever two calls shared an update, so at 60 Hz and above the camera stayed near 40 % of its top;
every test had run with HALO_FIXED_TICK=1 (one frame an update). Now each frame's share is the one at the held
time reached so far (updates held, a real number), and the time grows by the frame's own length; it restarts on a
release below 0.95, a new unit or vehicle, a revert / load (the update going back) or a pause in the hook's calls
of more than 15 updates (was 2) (no frame drawn for this player) */
static struct { real held; long tick; long unit; long vehicle; unsigned long generation; } spec_look[4];

/* ---------- FOOT_LOOK_RAMP */

/* (player_control.c, a local player's look from the pad: after the engine's rate, its look acceleration and the stun
penalty, BEFORE aim assist) a Halo 2 player on foot turns by Halo 2's ramp: the engine's own ramp (its acceleration time
by each frame's wall time, under the 10-an-update clamp) wobbled 118..232 deg/s with 0 and 641 single-update pairs.
The base rate a frame, in degrees an update, is the globals' look (spec_foot_look_from_globals); the measured
table, kept for globals without a look function: full stick 4.0 growing 0.26 an update held to
10.0 (300 deg/s, after 24 updates); 0.75 -> 1.36, 0.5 -> 0.31, 0.25 and below nothing (constant). Between 0.75 and full
stick (no on-foot data: inferred) the seat look's measured shape scaled to the foot's top (measured:
a ramping row at 0.9 - starts at 0.32 of the top, grows 0.0178 of it an update, caps at 0.71 - and the full row
at 1.0), read linearly between the rows: no cliff (the first version jumped from a constant 3.9 to the ramp at 0.95).
The time held grows above 0.75 by the frame's share of the game clock (ticks and the tick fraction, so a tick's turn is
the rate whatever the frames' pacing) and restarts on a release, a new unit, a revert or a gap of 15 updates (under
10 fps the first version restarted every frame). The look sensitivity scales it (the player's yaw rate over the
globals' default); the stun penalty is the engine's (its body stun x the globals' stun turning penalty); aim assist's
friction and adhesion then act on it as on the engine's rate (the first version overwrote the yaw after them).
Zoomed: the engine's. HALO_H2_FOOT_LOOK_RAMP=0: the engine's ramp under the clamp, as before */
static struct { real held; long tick; long unit; unsigned long generation; double clock; boolean set_frame; real ramp_yaw; } foot_look[4];

/* FOOT_LOOK_RAMP's rate from the globals' look: RAW the raw stick (0..1), *HELD the updates held at or past the
pegging threshold (grown by SHARE, reset under it), *RATE degrees an update; FALSE: no usable globals */
static boolean spec_foot_look_from_globals(real raw, real *held, real share, real *rate)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct game_globals_player_control *constants;
	real const *points;
	real stick, position, scale = 1.0f;
	long count, index;

	if (HALO_ENV_ONCE("HALO_H2_FOOT_LOOK_TABLE") || !globals || globals->player_control.count < 1)
		return FALSE;
	constants = TAG_BLOCK_GET_ELEMENT(&globals->player_control, 0, struct game_globals_player_control);
	count = constants->look_function.count;
	if (count < 2 || count > 32 || constants->look_default_yaw_rate <= 0.0f)
		return FALSE;
	points = TAG_BLOCK_GET_ELEMENT(&constants->look_function, 0, real);
	/* (the Xbox game's stick past its dead range, 9000 of 32767 - the look function is read at the stick as the pad
	gives it, no second dead zone (Kirk's Halo 2 decompilation); HALO_H2_STICK_QUARTER=1: a quarter of it dead, as
	first measured, h2_spec_left_stick_dead_range) */
	if (spec_stick_quarter())
		stick = PIN((raw - 0.25f) / 0.75f, 0.0f, 1.0f);
	else
		stick = PIN((raw - 0.2747f) / (1.0f - 0.2747f), 0.0f, 1.0f);
	position = stick * (real)(count - 1);
	index = MIN((long)position, count - 1);
	*rate = points[index] + (points[MIN(index + 1, count - 1)] - points[index]) * (position - (real)index);
	if (constants->look_pegging_threshold > 0.0f && stick >= constants->look_pegging_threshold)
	{
		if (constants->look_acceleration_time > 0.0f)
			scale = 1.0f + (constants->look_acceleration_scale - 1.0f) * PIN(*held / (constants->look_acceleration_time * TICKS_PER_SECOND), 0.0f, 1.0f);
		if (*held < 1000.0f)
			*held += share;
	}
	else
		*held = 0.0f;
	*rate *= constants->look_default_yaw_rate / TICKS_PER_SECOND * scale;
	return TRUE;
}

void h2_spec_foot_look(long unit_index, short local_player_index, real stick_yaw, real time_delta_sec, real *yaw_delta)
{
	static int ramp = -1;
	int h2_bugfix1_switch(char const *name);
	short player_control_get_zoom_level(short local_player_index);
	real game_time_get_tick_fraction(void);
	struct unit_datum *unit;
	long tick = (long)game_time_get();
	real raw, rate, facing_scale = time_delta_sec * TICKS_PER_SECOND, share, sign;
	double clock;

	if (ramp < 0)
		ramp = h2_bugfix1_switch("FOOT_LOOK_RAMP");
	if (local_player_index < 0 || local_player_index >= 4)
		return;
	foot_look[local_player_index].set_frame = FALSE;
	if (!ramp || unit_index == NONE || !spec_level() || !sw.foot_look || !(unit = unit_try_and_get(unit_index)) ||
		unit->object.parent_object_index != NONE || facing_scale <= 0.0f)
	{
		foot_look[local_player_index].held = 0.0f;
		return;
	}
	clock = (double)tick + (double)game_time_get_tick_fraction();
	share = facing_scale;
	raw = stick_yaw < 0.0f ? -stick_yaw : stick_yaw;
	raw = raw > 0.0f ? 0.2747f + raw * (1.0f - 0.2747f) : 0.0f;
	if (foot_look[local_player_index].unit != unit_index || foot_look[local_player_index].generation != spec_generation() ||
		tick < foot_look[local_player_index].tick || tick > foot_look[local_player_index].tick + 15)
	{
		foot_look[local_player_index].held = 0.0f;
	}
	else if (clock >= foot_look[local_player_index].clock && clock - foot_look[local_player_index].clock < 4.0)
		share = (real)(clock - foot_look[local_player_index].clock);
	foot_look[local_player_index].clock = clock;
	foot_look[local_player_index].unit = unit_index;
	foot_look[local_player_index].generation = spec_generation();
	foot_look[local_player_index].tick = tick;
	if (player_control_get_zoom_level(local_player_index) != NONE || raw <= 0.0f)
	{
		foot_look[local_player_index].held = 0.0f;
		return;
	}
	/* (the look from the globals - Kirk's Halo 2 decompilation, a player's look: the stick past its dead quarter,
	read through the look function, times the default yaw rate; held at or past the pegging threshold it grows
	to the acceleration scale times over the acceleration time. MCC's globals: the function 0, .05, .1, .25, .58,
	1 across the stick, 120 deg/s, x2.5 over 0.8 s from 0.85 - full stick 4.0 deg an update growing 0.25 an
	update to 10, 0.75 of the raw stick 1.44, 0.5 of it 0.33, 0.9 of it 2.9 growing to 7.2; the measured table
	gave 4.0 + 0.26 to 10, 1.36, 0.31, 3.2 to 7.1. HALO_H2_FOOT_LOOK_TABLE=1, or globals without a look function:
	the measured table) */
	if (!spec_foot_look_from_globals(raw, &foot_look[local_player_index].held, share, &rate))
	{
		real held = foot_look[local_player_index].held;
		real at_9 = MIN(3.2f + 0.178f * held, 7.1f);
		real at_10 = MIN(4.0f + 0.26f * held, 10.0f);

		if (raw <= 0.25f)
			rate = 0.0f;
		else if (raw <= 0.5f)
			rate = 0.31f * (raw - 0.25f) / 0.25f;
		else if (raw <= 0.75f)
			rate = 0.31f + (1.36f - 0.31f) * (raw - 0.5f) / 0.25f;
		else if (raw <= 0.9f)
			rate = 1.36f + (at_9 - 1.36f) * (raw - 0.75f) / 0.15f;
		else if (raw < 0.995f)
			rate = at_9 + (at_10 - at_9) * (raw - 0.9f) / 0.095f;
		else
			rate = at_10;
		if (raw > 0.75f)
		{
			if (foot_look[local_player_index].held < 1000.0f)
				foot_look[local_player_index].held += share;
		}
		else
			foot_look[local_player_index].held = 0.0f;
	}
	/* (the look sensitivity: the player's yaw rate over the globals' default; the stun penalty as the engine's) */
	{
		struct game_globals *globals = scenario_get_game_globals();
		struct game_globals_player_control *constants = globals->player_control.count > 0 ?
			TAG_BLOCK_GET_ELEMENT(&globals->player_control, 0, struct game_globals_player_control) : NULL;
		struct game_globals_player_information *information = globals->player_information.count > 0 ?
			TAG_BLOCK_GET_ELEMENT(&globals->player_information, 0, struct game_globals_player_information) : NULL;

		if (constants && constants->look_default_yaw_rate > 0.0f && player_look_yaw_rate[local_player_index] > 0.0f)
			rate *= player_look_yaw_rate[local_player_index] / constants->look_default_yaw_rate;
		if (information)
			rate *= 1.0f - unit->unit.body_stun * information->stun_turning_penalty;
	}
	sign = *yaw_delta != 0.0f ? (*yaw_delta < 0.0f ? -1.0f : 1.0f) : (stick_yaw < 0.0f ? -1.0f : 1.0f);
	/* (the engine multiplies this by the frame's wall-time share after aim assist: given so that it comes to the
	game clock's share) */
	*yaw_delta = sign * rate * 0.0174532925f * share / facing_scale;
	foot_look[local_player_index].ramp_yaw = sign * rate * 0.0174532925f * share;
	foot_look[local_player_index].set_frame = TRUE;
}

/* PITCH_RAMP (player_control.c, a local player's look from the pad, after the engine's own yaw ramp): Halo 2 ramps
the pitch too (Kirk's Halo 2 decompilation, the pad's read): held at or past the globals' pegging threshold (0.85 of
the stick, after its dead zone and the diagonal's scale), the pitch rate grows from the default (60 deg/s) by the
globals' pitch acceleration scale over its acceleration time - x2.5 over 0.8 s, the same as the yaw's -, to 150
deg/s; under it, back to the default. This engine ramped the yaw alone: the pitch stayed at 2 deg an update however
long the stick was held. On foot and seated alike, zoomed or not (the original's). The time held is the frames' own
(the original's frame time). HALO_H2_SPEC_PITCH_RAMP=0: no pitch ramp */
static struct { real held; } spec_pitch[4];

/* the ramp's scale this frame (the original's rule, as its yaw's): *HELD seconds held at or past THRESHOLD */
real h2_spec_pitch_ramp_scale(real *held, real stick, real seconds, real threshold, real time, real scale)
{
	real result = 1.0f;

	if (threshold <= 0.0f || time <= 0.0f || scale <= 1.0f || (stick < 0.0f ? -stick : stick) < threshold)
	{
		*held = 0.0f;
		return 1.0f;
	}
	result = 1.0f + (scale - 1.0f) * (*held / time > 1.0f ? 1.0f : *held / time);
	if (*held < 1000.0f)
		*held += seconds;
	return result;
}

void h2_spec_look_pitch_ramp(short local_player_index, real stick_pitch, real time_delta_sec, real *pitch_delta)
{
	struct game_globals *globals;
	struct game_globals_player_control *constants;

	if (local_player_index < 0 || local_player_index >= 4)
		return;
	if (!spec_level() || !sw.pitch_ramp || h3_level_direct_loaded() || !(globals = scenario_get_game_globals()) ||
		globals->player_control.count < 1)
	{
		spec_pitch[local_player_index].held = 0.0f;
		return;
	}
	constants = TAG_BLOCK_GET_ELEMENT(&globals->player_control, 0, struct game_globals_player_control);
	*pitch_delta *= h2_spec_pitch_ramp_scale(&spec_pitch[local_player_index].held, stick_pitch, time_delta_sec,
		constants->look_pegging_threshold, constants->look_unused[0], constants->look_unused[1]);
}


void h2_spec_seat_look(long unit_index, short local_player_index, real stick_yaw, real facing_scale, real *yaw_delta)
{
	static struct { char const *name; real top; } const seats[] = {
		{ "ghost", 150.0f }, { "warthog", 150.0f }, { "banshee", 125.0f }, { "scorpion", 100.0f } };
	struct unit_datum *unit, *vehicle;
	char const *name;
	real top = 0.0f, raw, share, rate, sign;
	long tick = (long)game_time_get();
	int k;

	/* FOOT_LOOK: on foot the full look stick ramps the same
	in both games but the original tops at 300 deg/s (10 deg an update) and this port at 338: the top held to 10.
	(not where the on-foot ramp below - h2_spec_foot_look - set this frame's base rate: aim assist's
	adhesion is added to it after, and is not cut) */
	if (local_player_index >= 0 && local_player_index < 4 && unit_index != NONE && spec_level() && sw.foot_look &&
		(unit = unit_try_and_get(unit_index)) != NULL && unit->object.parent_object_index == NONE)
	{
		real top = 10.0f * 0.0174532925f * facing_scale;

		if (foot_look[local_player_index].set_frame)
		{
			/* (tests: HALO_H2_SPEC_PLAY_LOG=2 - the ramp's yaw against the yaw aim assist left of it: friction and
			adhesion acting on the ramped rate; =3 every frame) */
			if (sw.log > 2 || (sw.log > 1 && (tick % 5) == 0))
				platform_log("h2 spec play %ld: foot look: stick %.2f ramp %.3f deg -> after stun/aim assist %.3f deg (this frame)",
					tick, stick_yaw, foot_look[local_player_index].ramp_yaw * 57.29578f, *yaw_delta * 57.29578f);
			foot_look[local_player_index].set_frame = FALSE;
		}
		else if (*yaw_delta > top)
			*yaw_delta = top;
		else if (*yaw_delta < -top)
			*yaw_delta = -top;
	}
	if (local_player_index < 0 || local_player_index >= 4 || unit_index == NONE || !spec_level() || !sw.look ||
		!(unit = unit_try_and_get(unit_index)) || unit->object.parent_object_index == NONE ||
		!(vehicle = unit_try_and_get(unit->object.parent_object_index)) || vehicle->object.type != _object_type_vehicle ||
		vehicle->unit.driver_object_index != unit_index)
	{
		if (local_player_index >= 0 && local_player_index < 4)
			spec_look[local_player_index].held = 0.0f;
		return;
	}
	name = spec_short_name(vehicle->definition_index);
	for (k = 0; k < (int)(sizeof(seats) / sizeof(seats[0])); k++)
	{
		size_t n = strlen(seats[k].name);

		if (!strncmp(name, seats[k].name, n) && (name[n] == 0 || name[n] == '_'))
			top = seats[k].top;
	}
	if (top <= 0.0f)
	{
		spec_look[local_player_index].held = 0.0f;
		return;
	}
	sign = stick_yaw < 0.0f ? -1.0f : 1.0f;
	if (*yaw_delta != 0.0f)
		sign = *yaw_delta < 0.0f ? -1.0f : 1.0f;
	raw = stick_yaw < 0.0f ? -stick_yaw : stick_yaw;
	raw = raw > 0.0f ? 0.2747f + raw * (1.0f - 0.2747f) : 0.0f;
	if (spec_look[local_player_index].unit != unit_index || spec_look[local_player_index].vehicle != unit->object.parent_object_index ||
		spec_look[local_player_index].generation != spec_generation() || tick < spec_look[local_player_index].tick ||
		tick > spec_look[local_player_index].tick + 15)
	{
		spec_look[local_player_index].held = 0.0f;
	}
	spec_look[local_player_index].unit = unit_index;
	spec_look[local_player_index].vehicle = unit->object.parent_object_index;
	spec_look[local_player_index].generation = spec_generation();
	if (sw.look_table)
	{
		/* (Ghost driver in the original game, the camera's rate as a share of the seat's top: 0.5 -> 4.7 deg/s,
		0.6 -> 8.2, 0.7 -> 14.4, 0.8 -> 27.3 steady; 0.9 starts at 48 and grows 2.67 deg/s an update to 106.5; 1.0
		starts at 40 % and grows 2.6 % an update to the top (as before). Between the rows: interpolated, as
		measured - not a blend of one curve. The time held counts above 0.8, where the rows ramp) */
		/* (the row at 0.25 -> 0 is inferred: no data below 0.5) */
		static real const rows[][2] = { { 0.25f, 0.0f }, { 0.5f, 4.7f / 150.0f }, { 0.6f, 8.2f / 150.0f }, { 0.7f, 14.4f / 150.0f },
			{ 0.8f, 27.3f / 150.0f } };
		real held = spec_look[local_player_index].held;
		real at_9 = MIN(48.0f / 150.0f + 2.67f / 150.0f * held, 106.5f / 150.0f);
		/* (measured: 1.0 starts at 67.5 of 150 - 0.45 of the cap - and grows 3.74 deg/s an update, every seat) */
		real at_10 = MIN(0.45f + 3.74f / 150.0f * held, 1.0f);

		if (raw > 0.8f)
		{
			if (raw >= 0.995f)
				share = at_10;
			else if (raw >= 0.9f)
				share = at_9 + (at_10 - at_9) * (raw - 0.9f) / 0.1f;
			else
				share = rows[4][1] + (at_9 - rows[4][1]) * (raw - 0.8f) / 0.1f;
			if (spec_look[local_player_index].held < 1000.0f && facing_scale > 0.0f)
				spec_look[local_player_index].held += facing_scale;
		}
		else
		{
			int r;

			spec_look[local_player_index].held = 0.0f;
			share = 0.0f;
			for (r = 0; r + 1 < (int)(sizeof(rows) / sizeof(rows[0])); r++)
			{
				if (raw > rows[r][0] && raw <= rows[r + 1][0])
					share = rows[r][1] + (rows[r + 1][1] - rows[r][1]) * (raw - rows[r][0]) / (rows[r + 1][0] - rows[r][0]);
			}
		}
	}
	else if (raw >= 0.95f)
	{
		share = 0.40f + 0.026f * spec_look[local_player_index].held;
		if (share > 1.0f)
			share = 1.0f;
		if (spec_look[local_player_index].held < 1000.0f && facing_scale > 0.0f)
			spec_look[local_player_index].held += facing_scale;
	}
	else
	{
		spec_look[local_player_index].held = 0.0f;
		if (raw <= 0.25f)
			share = 0.0f;
		else if (raw <= 0.5f)
			share = 0.031f * (raw - 0.25f) / 0.25f;
		else if (raw <= 0.75f)
			share = 0.031f + (0.136f - 0.031f) * (raw - 0.5f) / 0.25f;
		else
			share = 0.136f + (0.40f - 0.136f) * (raw - 0.75f) / 0.20f;
	}
	spec_look[local_player_index].tick = tick;
	rate = top * share * 0.0174532925f / TICKS_PER_SECOND;
	if (sw.log > 1 && (tick % 5) == 0 && raw > 0.0f)
		platform_log("h2 spec play %ld: %s driver look: stick %.2f (raw %.2f) engine %.2f -> %.2f deg an update", tick, name, stick_yaw, raw,
			*yaw_delta * 57.29578f, sign * rate * facing_scale * 57.29578f);
	*yaw_delta = sign * rate * facing_scale;
}

/* ---------- ACTION and SWITCH */

static struct
{
	long unit;
	boolean have;
	/* (the presses seen, by tick) the update gives the unit the presses seen in the
	update before it - only when that update ran for this player. After a skipped update (a cutscene, input off, a
	death), a revert or a load there is none, so nothing pressed before it acts again (the phantom press); a tick
	run again gives what that tick's update before gave, so a replayed tick is given the same */
	struct { long tick; unsigned long flags; real trigger; } seen[SPEC_ACTION_RING];
	long action_tick;           /* the last update the action hook ran for this player */
	long control_tick;          /* the last update the control hook ran */
	unsigned long generation;   /* the map's (a load) */
	/* (the switch) */
	short weapon_seen;          /* the desired weapon the player asked for last update */
	short weapon_given;         /* what the unit is told */
	long switch_request;        /* the update the request was first seen (NONE: none) */
	short switch_to;
	short switch_from;          /* the slot in hand when it was asked */
	long switch_current;        /* the update the new weapon is put in hand */
} pa[SPEC_MAXIMUM_PLAYERS];

static unsigned long spec_generation(void)
{
	extern unsigned long halo_map_generation;

	return halo_map_generation;
}

static void spec_action_reset(long slot, long unit_index)
{
	int k;

	memset(&pa[slot], 0, sizeof(pa[slot]));
	pa[slot].unit = unit_index;
	pa[slot].have = TRUE;
	pa[slot].switch_request = NONE;
	pa[slot].weapon_seen = -2;
	pa[slot].action_tick = NONE;
	pa[slot].control_tick = NONE;
	pa[slot].generation = spec_generation();
	for (k = 0; k < SPEC_ACTION_RING; k++)
		pa[slot].seen[k].tick = -0x7FFFFFFF;
}

/* the put_away frames of the weapon class in the unit's hands (from the animation graphs: rifle 4,
sword 4, pistol 5, missile 5, support 5, the plasma rifle's own 5) */
static short spec_put_away_frames(long weapon_index)
{
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	char const *name = weapon ? spec_short_name(weapon->definition_index) : "";
	static char const *const five[] = { "magnum", "plasma_pistol", "needler", "rocket_launcher", "brute_shot", "plasma_rifle", "brute_plasma_rifle",
		"fuel_rod_gun", "flak_cannon", "sentinel_beam" };
	int k;

	for (k = 0; k < (int)(sizeof(five) / sizeof(five[0])); k++)
	{
		if (!strcmp(name, five[k]))
			return 5;
	}
	return 4;
}

/* the weapon being put away in a player's switch, NONE without one */
static long spec_switch_held(long slot)
{
	struct unit_datum *unit = pa[slot].have && pa[slot].switch_request != NONE ? unit_try_and_get(pa[slot].unit) : NULL;

	return unit && pa[slot].switch_from >= 0 && pa[slot].switch_from < MAXIMUM_WEAPONS_PER_UNIT ?
		unit->unit.weapon_object_indices[pa[slot].switch_from] : NONE;
}

/* (first_person_weapons.c, a weapon held at the end of its put_away) TRUE when nothing is putting it away any more: its
switch was dropped (the old weapon asked for again, a revert in the middle of it) */
boolean h2_spec_lowering_dropped(long weapon_index)
{
	struct weapon_datum *weapon;
	long slot;

	if (!spec_level() || weapon_index == NONE || !(weapon = weapon_try_and_get(weapon_index)) || weapon->weapon.state == _weapon_state_put_away)
		return FALSE;
	for (slot = 0; slot < SPEC_MAXIMUM_PLAYERS; slot++)
	{
		if (spec_switch_held(slot) == weapon_index)
			return FALSE;
	}
	return TRUE;
}

/* a Halo 3 level's weapon in hand takes its share of its holder's throttle, forward and sideways, by its tag's rule
(always; zoomed; zoomed or reloading - items/weapons.c's weapon_compute_movement_penalty, which nothing called):
the carried turrets' and the missile pod's 0.4 of both, so a player carrying one runs at 0.6 of his speed. On foot
only: a seat's throttle is its vehicle's. Halo 3 scales the throttle the same way, by one less the penalty, each
way by its own. HALO_H3_WEAPON_MOVEMENT_PENALTY=0: none, as before */
static void spec_h3_weapon_movement_penalty(long unit_index, struct player_action *action)
{
	real weapon_compute_movement_penalty(long weapon_index, boolean forward, boolean zoomed);
	struct unit_datum *unit;
	char const *setting;
	long weapon_index;
	boolean zoomed;

	if (!h3_level_direct_loaded() || !(unit = unit_try_and_get(unit_index)) || unit->object.parent_object_index != NONE ||
		unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT ||
		(weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index]) == NONE || !object_try_and_get(weapon_index))
	{
		return;
	}
	setting = HALO_ENV_ONCE("HALO_H3_WEAPON_MOVEMENT_PENALTY");
	if (setting && !atoi(setting))
		return;
	zoomed = action->desired_zoom_level != NONE;
	action->throttle.i *= 1.0f - weapon_compute_movement_penalty(weapon_index, TRUE, zoomed);
	action->throttle.j *= 1.0f - weapon_compute_movement_penalty(weapon_index, FALSE, zoomed);
}

/* (players.c, a player's action as the update queue gives it, before anything acts on it - the vehicle's
seat, the pick-up, the reload the action button falls back to) */
void h2_spec_player_action(long player_index, long unit_index, void *player_action)
{
	struct player_action *action = (struct player_action *)player_action;
	struct unit_datum *unit;
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	unsigned long now_flags;
	real now_trigger;

	spec_h3_weapon_movement_penalty(unit_index, action);
	/* (the energy sword's fire button swings it: h2_sword.c) */
	h2_sword_player_action(unit_index, player_action);
	/* (a Halo 3 level's melee asked while zoomed leaves the zoom: h3_spec_player.c) */
	h3_spec_player_melee_unzoom(unit_index, player_action);
	if (!spec_level() || slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS || !(unit = unit_try_and_get(unit_index)))
		return;
	/* BOOST_LT: a driver's left trigger - his grenade - is the vehicle's boost, its crouch */
	if (sw.boost_lt && unit->object.parent_object_index != NONE && TEST_FLAG(action->control_flags, _unit_control_throw_grenade_bit))
	{
		struct unit_datum *vehicle = unit_try_and_get(unit->object.parent_object_index);

		if (vehicle && vehicle->unit.driver_object_index == unit_index && h2_vehicle_boost_capable(unit->object.parent_object_index))
			action->control_flags |= FLAG(_unit_control_crouch_modifier_bit);
	}
	if (pa[slot].unit != unit_index || !pa[slot].have || pa[slot].generation != spec_generation())
		spec_action_reset(slot, unit_index);
	/* ACTION: this update's presses kept for the next; last update's given now - fire, melee, grenade, reload
	and the action button (a seat entered, a rider's exit, its reload). HALO_H2_SPEC_ACTION_REMOTE=0: this
	machine's own players only */
	if (sw.action && (sw.action_remote || (player_try_and_get(player_index) && player_try_and_get(player_index)->local_player_index != NONE)))
	{
		long tick = (long)game_time_get();
		unsigned long given_flags = 0;
		real given_trigger = 0.0f;
		int before = (int)((unsigned long)(tick - 1) % SPEC_ACTION_RING), now = (int)((unsigned long)tick % SPEC_ACTION_RING);

		now_flags = action->control_flags & SPEC_DELAYED_FLAGS;
		now_trigger = action->primary_trigger;
		if (pa[slot].seen[before].tick == tick - 1)
		{
			given_flags = pa[slot].seen[before].flags;
			given_trigger = pa[slot].seen[before].trigger;
		}
		else if (sw.log && pa[slot].action_tick != NONE && (pa[slot].seen[(unsigned long)pa[slot].action_tick % SPEC_ACTION_RING].flags ||
			pa[slot].seen[(unsigned long)pa[slot].action_tick % SPEC_ACTION_RING].trigger > 0.0f))
		{
			platform_log("h2 spec play %ld: player %ld: update %ld did not run for him (last %ld): the presses seen then (%lx) dropped",
				tick, slot, tick - 1, pa[slot].action_tick, pa[slot].seen[(unsigned long)pa[slot].action_tick % SPEC_ACTION_RING].flags);
		}
		if (sw.log)
		{
			int two = (int)((unsigned long)(tick - 2) % SPEC_ACTION_RING);
			unsigned long rising = given_flags & ~(pa[slot].seen[two].tick == tick - 2 ? pa[slot].seen[two].flags : 0UL);

			if (rising)
				platform_log("h2 spec play %ld: player %ld given %lx (pressed in %ld)", tick, slot, rising, tick - 1);
		}
		action->control_flags = (action->control_flags & ~(unsigned long)SPEC_DELAYED_FLAGS) | (given_flags & SPEC_DELAYED_FLAGS);
		action->primary_trigger = given_trigger;
		pa[slot].seen[now].tick = tick;
		pa[slot].seen[now].flags = now_flags;
		pa[slot].seen[now].trigger = now_trigger;
		pa[slot].action_tick = tick;
	}
	/* FLIPS: the action button as the unit is given it (h2-build6) */
	if (sw.flips && !sw.flip_rules && TEST_FLAG(action->control_flags, _unit_control_action_bit))
		spec_flip_try(slot, unit_index);
}

/* (players.c, a player's controls just before they are given to his unit) */
void h2_spec_player_control(long player_index, long unit_index, void *control_data)
{
	struct unit_control_data *control = (struct unit_control_data *)control_data;
	struct unit_datum *unit;
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index), tick = (long)game_time_get();
	boolean seated;

	if (!spec_level() || slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS || !(unit = unit_try_and_get(unit_index)) || pa[slot].unit != unit_index)
		return;
	seated = unit->object.parent_object_index != NONE;
	/* (after an update that did not run for him - a revert, a cutscene, a death - the
	switch in progress is dropped and the weapon asked for read again) */
	if (pa[slot].control_tick != NONE && pa[slot].control_tick != tick - 1)
	{
		if (sw.log && pa[slot].switch_request != NONE)
			platform_log("h2 spec play %ld: player %ld: the switch asked at %ld dropped (last update %ld)", tick, slot, pa[slot].switch_request,
				pa[slot].control_tick);
		pa[slot].switch_request = NONE;
		pa[slot].weapon_seen = -2;
	}
	pa[slot].control_tick = tick;
	if (pa[slot].weapon_seen == -2)
	{
		pa[slot].weapon_seen = control->weapon_index;
		pa[slot].weapon_given = control->weapon_index;
	}
	/* SWITCH: the weapon asked for given to the unit when the old one is put away */
	if (sw.swap && !seated)
	{
		short asked = control->weapon_index;

		if (asked != pa[slot].weapon_seen)
		{
			/* (a new request: from the weapon in hand) */
			if (asked != NONE && asked != unit->unit.current_weapon_index)
			{
				short from = unit->unit.current_weapon_index;
				long held = from >= 0 && from < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[from] : NONE;

				pa[slot].switch_request = tick;
				pa[slot].switch_to = asked;
				pa[slot].switch_from = from;
				pa[slot].switch_current = tick + SPEC_SWITCH_START + spec_put_away_frames(held);
				if (sw.log)
					platform_log("h2 spec play %ld: player %ld asks for weapon %d (in hand %d): in hand at %ld", tick, slot, (int)asked, (int)from,
						pa[slot].switch_current);
			}
			pa[slot].weapon_seen = asked;
		}
		if (pa[slot].switch_request != NONE)
		{
			if (tick < pa[slot].switch_current && unit->unit.current_weapon_index == pa[slot].switch_from)
			{
				/* (the old weapon still in hand, being put away: not fired from the press's third update) */
				control->weapon_index = pa[slot].switch_from;
				if (tick >= pa[slot].switch_request + SPEC_SWITCH_START)
				{
					control->control_flags &= (word)~(FLAG(_unit_control_weapon_primary_trigger_bit) | FLAG(_unit_control_weapon_secondary_trigger_bit) |
						FLAG(SPEC_MELEE_BIT) | FLAG(_unit_control_throw_grenade_bit) | FLAG(_unit_control_weapon_reload_bit));
					control->primary_trigger = 0.0f;
				}
				/* (and lowered in first person from then on: the engine puts it away and draws the new one in one
				update, so its put_away would never be seen) */
				if (tick == pa[slot].switch_request + SPEC_SWITCH_START)
				{
					long held = spec_switch_held(slot);

					if (held != NONE && first_person_weapon_get_local_index(held) != NONE)
						first_person_weapon_message_from_weapon(held, _first_person_weapon_message_put_away);
				}
			}
			else
				pa[slot].switch_request = NONE;
		}
	}
}

/* ---------- MELEE */

/* the strike's k1 (its damage frame) by weapon and strike (melee_strike_1 / _2, chosen at random: the
animation graphs, the Spartan's stances); measured: BR 5, magnum 5, plasma pistol 5, needler 5,
carbine 5, rocket launcher 5, sniper 4, shotgun 3, brute shot 3, beam rifle 3; the energy sword's strike lands at
action + 8 (k1 3, n = 1: the measured value used) */
static short spec_melee_k1(long weapon_index, boolean second)
{
	static struct { char const *name; short k1, k2; } const table[] = {
		{ "battle_rifle", 5, 5 }, { "smg", 3, 3 }, { "magnum", 5, 5 }, { "plasma_pistol", 5, 8 }, { "needler", 5, 5 },
		{ "covenant_carbine", 5, 5 }, { "carbine", 5, 5 }, { "rocket_launcher", 5, 5 }, { "sniper_rifle", 4, 4 }, { "shotgun", 3, 6 },
		{ "brute_shot", 3, 3 }, { "beam_rifle", 3, 3 }, { "plasma_rifle", 6, 6 }, { "brute_plasma_rifle", 3, 3 }, { "energy_sword", 8, 8 } };
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	char const *name = weapon ? spec_short_name(weapon->definition_index) : "";
	int k;

	for (k = 0; k < (int)(sizeof(table) / sizeof(table[0])); k++)
	{
		if (!strcmp(name, table[k].name))
			return second ? table[k].k2 : table[k].k1;
	}
	return 0;
}

/* MELEE_LUNGE: the player is pulled ~0.68-0.77 wu toward a
target 1.1 wu away during the strike, 0.68 in 5 updates, then stops (`airborne` briefly, `idle`). This engine's strike
does not move him. The target: the nearest living biped or vehicle within 2 wu and 45 deg of his aim (inferred - only
1.1 wu was measured); the pull: 0.72 wu, at most down to 0.38 wu from the target (1.1 - 0.72, inferred), over 5
updates; then his own way again.
The target is the melee's target only: a living ENEMY biped on foot (game_team_is_enemy - not
an ally, not a vehicle, empty or driven, nor a rider); the lunge starts only with the player on the ground (no
airborne flag) and, when it stops, an airborne player's velocity is left alone (an earlier version zeroed it: a jumping
melee beside an ally dropped him straight down) */
static struct
{
	long unit; long target; long tick; short left; real step; real speed_before;
	/* (MELEE_PYRAMID: the lunge up to the target - the gap between the two bodies closed at a speed that climbs to its
	peak over three updates and falls off before he arrives) */
	boolean eased, braking; short count, duration; real contact, peak, speed, fall;
	/* (MELEE_TURN: his aim when the lunge began, and whether his weapon lunges - the reach rule's longer gap) */
	real_vector3d aim0; boolean lunges;
	/* (a Halo 3 level's dash: c_character_physics_mode_melee_datum's state, below) */
	struct spec_h3_dash
	{
		boolean fast, lead, initialized, decelerating, finished;
		long count, elapsed, duration, remaining;
		real rate, distance, initial_speed, minimum_speed, deceleration;
		real_point3d target;
		real_vector3d direction, target_velocity, initial_velocity;
	} dash;
} spec_lunge[SPEC_MAXIMUM_PLAYERS];

boolean h3_level_direct_loaded(void);

/* a Halo 2 level's own melee (not a Halo 3 level's, whose pyramid and lunge are that game's) */
static boolean spec_melee_pyramid_on(void)
{
	return spec_level() && sw.pyramid && !h3_level_direct_loaded();
}

/* a Halo 3 level's strike: whom it goes at and the way to him are that game's own (below); the way itself is the
ease a Halo 2 strike takes here, whose rule Halo 3's melee physics shares - 0.375 of the gap between the bodies an
update. HALO_H3_MELEE_LUNGE=0: none, a strike from where he stands, as before */
static boolean spec_h3_melee(void)
{
	char const *setting;

	if (!h3_level_direct_loaded())
		return FALSE;
	setting = HALO_ENV_ONCE("HALO_H3_MELEE_LUNGE");
	spec_switches();
	return !(setting && !atoi(setting));
}

/* the striker a Halo 3 reach test is about, as spec_melee_measure_along last measured him: his weapon the energy
blade, him in the air (not on the ground), the target's pitch from his feet to the target's across his ground; and
whether the test is the one a strike in its lunge keeps (spec_lunge_turn) */
static struct { boolean blade, airborne, turning; real ground_pitch; } spec_h3_striker;

/* (a weapon the energy blade: Halo 3's weapon_is_energy_blade, bipeds.cpp, its reload interrupt mode 6 - which the make
does not carry -: the level's energy blade by its tag's name) */
static boolean spec_h3_energy_blade(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	long weapon_index;
	char const *name;

	if (!unit || unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT ||
		(weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index]) == NONE || !object_try_and_get(weapon_index))
	{
		return FALSE;
	}
	name = tag_get_name(object_get(weapon_index)->definition_index);
	return name && strstr(name, "energy_blade") != NULL;
}

/* whether a Halo 3 strike goes at a target, that game's own rule beside Halo 2's below (h2_spec_melee_reachable):
GAP, YAW and PITCH as that one's. Halo 3's biped_is_melee_target_in_range (tu/objectslibxbox/bipeds.cpp:690, Aaron
Summers' Halo 3 decomp at f0728e3): a strike reaches 1.05 wu across the gap between the bodies (1.6 with the energy
blade, as biped_calculate_better_melee_target passes it), within 30 degrees up or down of the aim; across, the angle
allowed falls from 50 degrees at contact to 20 at 1.05 wu. On the ground the target may be no more than 30 degrees
below his feet across his ground. A strike already in its lunge keeps a wider test while it turns to the target
(biped_update_melee_turning passes its last argument TRUE): 60 degrees across at any gap, 80 up or down. The sword's
and the hammer's lunges are h2_sword.c's */
boolean h3_spec_melee_reachable(real gap, real yaw, real pitch)
{
	real t, limit, far, near, up;

	if (gap < 0.0f)
		gap = 0.0f;
	if (gap >= (spec_h3_striker.blade ? 1.6f : 1.05f))
		return FALSE;
	if (!spec_h3_striker.airborne && !(spec_h3_striker.ground_pitch > -0.52359879f))
		return FALSE;
	far = spec_h3_striker.turning ? 1.04719758f : 0.87266463f;
	near = spec_h3_striker.turning ? 1.04719758f : 0.34906584f;
	up = spec_h3_striker.turning ? 1.39626336f : 0.52359879f;
	t = gap * 0.952381f;
	limit = (1.0f - t) * far + t * near;
	return yaw >= -limit && yaw <= limit && pitch >= -up && pitch <= up;
}

/* (damage.c, a damage effect lethal to the unsuspecting - an assassination - on a Halo 3 level) whether the unit is
killed outright by damage from POINT: Halo 3's unit_can_be_assassinated (tu/objectslibxbox/units.cpp:4071, 0x327440, Aaron
Summers' Halo 3 decomp at f0728e3) and its gate in object_cause_damage (tu/objectslibxbox/damage.cpp:3966-3979). A biped
only, not one whose definition says never; not seated (damage_unit_seat_allows_assassination wants the seat's flag bit
20, which the make does not carry); taken when the point is within k_unit_assassination_angle (75 degrees,
1.30899692 rad) of straight behind the body's facing, across the ground (facing . body-to-point < -cos 75); and never
by a teammate. Halo CE's test (unit_unsuspecting) took any hit from the back half (90 degrees each way). Not ported:
retail's other way in for an AI, an actor in behavior mode 1 or under 0.2 s from its first danger (units.cpp
units_actor_is_unsuspecting), which this engine's actors do not keep; an asleep one (the CE action) stands in for it */
boolean h3_spec_unit_can_be_assassinated(long unit_index, real_point3d const *point, short owner_team_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	real_vector2d to_point, facing;
	real length;

	if (!unit || unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit_definition_get(unit->definition_index)->unit.flags, _unit_never_unsuspecting_bit))
	{
		return FALSE;
	}
	if (owner_team_index != NONE && unit->object.owner_team_index != NONE && !game_team_is_enemy(owner_team_index, unit->object.owner_team_index))
		return FALSE;
	if (unit->unit.actor_index != NONE && actor_get(unit->unit.actor_index)->state.action == _actor_action_sleep)
		return TRUE;
	to_point.i = point->x - unit->object.bounding_sphere_center.x;
	to_point.j = point->y - unit->object.bounding_sphere_center.y;
	length = sqrtf(to_point.i * to_point.i + to_point.j * to_point.j);
	if (length == 0.0f)
		return FALSE;
	to_point.i /= length, to_point.j /= length;
	facing.i = unit->object.forward.i, facing.j = unit->object.forward.j;
	length = sqrtf(facing.i * facing.i + facing.j * facing.j);
	if (length == 0.0f)
		return FALSE;
	facing.i /= length, facing.j /= length;
	length = facing.i * to_point.i + facing.j * to_point.j;
	if (sw.log)
		platform_log("h3 assassination %ld: %lx struck from %.0f degrees off his facing: %s", (long)game_time_get(), (unsigned long)unit_index,
			acosf(PIN(length, -1.0f, 1.0f)) * 57.29578f, length < -cosf(1.30899692f) ? "from behind, an assassination" : "not from behind");
	return length < -cosf(1.30899692f);
}

/* a biped's body radius (its definition's; a Spartan's 0.19 where it has none) */
static real spec_body_radius(struct object_datum const *object)
{
	real radius = object->object.type == _object_type_biped ? biped_definition_get(object->definition_index)->biped.collision_radius : 0.0f;

	return radius > 0.01f ? radius : 0.19f;
}

/* (units.c, a player's strike: one ray of its five by five) MELEE_PYRAMID: a Halo 2 weapon's strike reaches over its
tag's damage pyramid - as deep as the tag says along the aim, the rays spread level across its width and up its height
(the tag's values the outermost rays' at that depth) - where this engine casts a fixed fan 0.8 wu deep, 0.2 each way.
FALSE: not a Halo 2 weapon on a Halo 2 level, the engine's own ray stands */
boolean h2_spec_melee_pyramid_ray(long unit_index, long across_index, long up_index, real_vector3d *ray)
{
	struct unit_datum *unit;
	struct weapon_definition const *definition;
	real_vector3d const *aim;
	real_vector3d across, up;
	long weapon_index;
	real width, height, depth, length;

	if (!spec_melee_pyramid_on() || !(unit = unit_try_and_get(unit_index)) || unit->unit.current_weapon_index < 0 ||
		unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT)
	{
		return FALSE;
	}
	weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	if (weapon_index == NONE || !object_try_and_get(weapon_index))
		return FALSE;
	definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	depth = definition->weapon.port_melee_pyramid[2];
	if (!TEST_FLAG(definition->weapon.flags, _weapon_h2_melee_bit) || depth <= 0.0f)
		return FALSE;
	width = definition->weapon.port_melee_pyramid[0] * 0.5f;
	height = definition->weapon.port_melee_pyramid[1] * 0.5f;
	aim = &unit->unit.aiming_vector;
	across.i = -aim->j, across.j = aim->i, across.k = 0.0f;
	length = sqrtf(across.i * across.i + across.j * across.j);
	if (length < 0.0001f)
		across.i = 1.0f, across.j = 0.0f;
	else
		across.i /= length, across.j /= length;
	cross_product3d(aim, &across, &up);
	ray->i = aim->i * depth + (real)across_index * width * across.i + (real)up_index * height * up.i;
	ray->j = aim->j * depth + (real)across_index * width * across.j + (real)up_index * height * up.j;
	ray->k = aim->k * depth + (real)across_index * width * across.k + (real)up_index * height * up.k;
	return TRUE;
}
/* (h2-build8, MELEE_SPEED: the player's motion when his melee began - answers.md R5-1 - by player) */
static struct { long unit; long tick; real ground; real vertical; boolean airborne; real forward; short airborne_ticks; } spec_melee_press[SPEC_MAXIMUM_PLAYERS];

static boolean spec_biped_airborne(struct unit_datum const *unit)
{
	return unit->object.type == _object_type_biped && TEST_FLAG(((struct biped_datum const *)unit)->biped.flags, _biped_airborne_bit);
}

/* ---------- a Halo 3 level's melee dash

Halo 3's melee physics (tu/blamlibxbox/character_physics_mode_melee.cpp, Aaron Summers' Halo 3 decomp at f0728e3), its
update_internal (0x2f50e0) with predict_impact (0x2f4d98), predict_ticks (0x2f5008), compute_rate (0x2f4910) and
clamp_velocity (0x2f4ac8), on this engine's biped: each update the striker's way to where the target will be - his
feet to the target's, short by the target's radius (less 0.1 wu ahead of a player) and 0.1, led by the target's motion
for the updates the dash needs (at most 3, at most 0.5 wu) -, at a rate of 0.375 of that distance an update, 12 wu/s at
most; the speed climbs a third of the rate an update for the first three updates, cruises, and then brakes to the
larger of 1.5 times the target's speed along the way (3.5 wu/s at most) and his own toward it, in a third of what is
left an update. The dash lasts the updates it predicts plus 2 (30 at most) and 6 more at most; it gives up past
5 wu or when the target swings about him faster than 18.85 rad/s (g_melee_maximum_angular_speed). As it ends his speed
is held to his speed when it began (at most 1.5 wu/s, biped_start_melee_dash) + 0.8 wu/s, 1.2 wu/s across that and
0.3 up. Kept as this engine's: the dash stops where the two bodies touch (Halo 3's character proxies stop each other;
this engine's bipeds do not), and the ground's braking is added back (an update of this engine's ground physics runs
under it). Not ported: the count of updates to the blow the motor request gives (compute_rate's second term, 0 here) */
static real spec_h3_dash_rate(real value, long count, boolean fast)
{
	real threshold = fast ? 0.15f : 0.1f, step = 0.0f, scaled = value * 0.375f, maximum = 12.0f / TICKS_PER_SECOND;

	if (count > 1 && value > threshold)
		step = (value - threshold) * 2.0f / (real)(count - 1);
	step = MAX(scaled, step);
	if (MAX(step, 0.001f) >= maximum)
		return maximum;
	return step <= 0.001f ? 0.001f : step;
}

static real spec_h3_dash_ticks(struct spec_h3_dash const *dash, real value)
{
	real rate = spec_h3_dash_rate(value, dash->count, dash->fast), adjustment = MAX((rate * 2.0f + rate * 3.0f) * 0.5f, 0.0f);

	if (rate >= 0.001f)
		return MAX((value - (adjustment + rate * 2.0f)) / rate + 6.0f, 0.0001f);
	return 6.0f;
}

/* (predict_impact) where to go: *impact, the way there (unit), how far, and the updates it takes */
static void spec_h3_dash_predict(struct spec_h3_dash const *dash, real_point3d const *from, real_point3d const *target, real target_radius,
	real_vector3d const *target_velocity, real_vector3d const *forward, real_point3d *impact, real_vector3d *direction, real *distance,
	real *ticks)
{
	real_vector3d offset, predicted;
	real length, lead, rate, capped, squared;

	vector_from_points3d(from, target, &offset);
	length = magnitude3d(&offset);
	if (length > 0.0001f)
	{
		real shortened;

		lead = MAX(target_radius - (dash->lead && !dash->fast ? 0.1f : 0.0f), 0.0f);
		shortened = MAX(length - (lead + (dash->fast ? 0.15f : 0.1f)), 0.0001f);
		scale_vector3d(&offset, shortened / length, &offset);
		length = shortened;
	}
	else
		length = 0.0001f;
	rate = spec_h3_dash_ticks(dash, length);
	capped = MIN(rate, 3.0f);
	/* (the target's motion over those updates, world units a second) */
	scale_vector3d(target_velocity, capped / TICKS_PER_SECOND, &predicted);
	squared = dot_product3d(&predicted, &predicted);
	if (squared > 0.25f)
		scale_vector3d(&predicted, 0.5f / sqrtf(squared), &predicted);
	add_vectors3d(&predicted, &offset, direction);
	*distance = MAX(magnitude3d(direction), 0.0001f);
	*ticks = spec_h3_dash_ticks(dash, *distance);
	impact->x = from->x + direction->i, impact->y = from->y + direction->j, impact->z = from->z + direction->k;
	if (normalize3d(direction) == 0.0f)
		*direction = *forward;
}

/* (clamp_velocity) VELOCITY (world units a second) held near the dash's starting velocity as it ends */
static void spec_h3_dash_clamp(struct spec_h3_dash const *dash, real_vector3d *velocity)
{
	real speed = magnitude3d(velocity), top = magnitude3d(&dash->initial_velocity) + 0.8f, across;
	real_vector3d offset, previous;

	if (speed > top)
		scale_vector3d(velocity, top / speed, velocity);
	previous = *velocity;
	vector_from_points3d((real_point3d const *)velocity, (real_point3d const *)&dash->initial_velocity, &offset);
	across = normalize3d(&offset);
	if (across > 1.2f)
	{
		real excess = across - 1.2f, back = -dot_product3d(&previous, &offset);

		if (back <= excess)
			excess = back;
		if (excess > 0.0f)
			point_from_line3d((real_point3d const *)&previous, &offset, excess, (real_point3d *)velocity);
	}
	if (velocity->k - dash->initial_velocity.k > 0.3f)
		velocity->k = dash->initial_velocity.k + 0.3f;
}

/* a biped's feet for the dash: the bottom of its capsule (biped_get_melee_target_physics_pill less its radius) */
static void spec_h3_dash_feet(long object_index, real_point3d *feet, real *radius)
{
	real height = 0.0f;

	*radius = 0.0f;
	if (object_get_type(object_index) == _object_type_biped)
	{
		biped_get_physics_pill(object_index, feet, &height, radius);
		feet->z -= *radius;
	}
	else
		*feet = object_get(object_index)->object.position;
}

static void spec_h3_dash_start(long slot, struct unit_datum const *unit, long target_index)
{
	struct spec_h3_dash *dash = &spec_lunge[slot].dash;
	struct unit_datum const *target = unit_try_and_get(target_index);
	real_vector3d velocity;

	memset(dash, 0, sizeof(*dash));
	scale_vector3d(&unit->object.translational_velocity, TICKS_PER_SECOND, &velocity);
	limit3d(&velocity, 1.5f);
	dash->initial_velocity = velocity;
	dash->lead = target && target->unit.player_index != NONE;
}

/* one update of the dash: the striker's velocity for it; FALSE when it is over */
static boolean spec_h3_dash_update(long slot, struct unit_datum *unit, struct object_datum const *target)
{
	struct spec_h3_dash *dash = &spec_lunge[slot].dash;
	real_point3d from, to, impact;
	real_vector3d target_velocity, direction, displacement, out;
	real from_radius, to_radius, distance, ticks, tick = 1.0f / TICKS_PER_SECOND;
	boolean finished = FALSE;

	spec_h3_dash_feet(spec_lunge[slot].unit, &from, &from_radius);
	spec_h3_dash_feet(spec_lunge[slot].target, &to, &to_radius);
	scale_vector3d(&target->object.translational_velocity, TICKS_PER_SECOND, &target_velocity);
	spec_h3_dash_predict(dash, &from, &to, to_radius, &target_velocity, &unit->unit.aiming_vector, &impact, &direction, &distance, &ticks);
	/* (his own velocity now, world units a second) */
	scale_vector3d(&unit->object.translational_velocity, TICKS_PER_SECOND, &out);
	if (!dash->initialized)
	{
		dash->initial_speed = dot_product3d(&target_velocity, &direction);
		dash->target = impact;
		dash->direction = direction;
		dash->target_velocity = target_velocity;
		dash->distance = distance;
		dash->duration = MIN(30, (long)((dash->fast ? 6.0f : 2.0f) + ticks + 0.5f));
		dash->rate = spec_h3_dash_rate(distance, dash->count, dash->fast);
		out.i = out.j = out.k = 0.0f;
		dash->initialized = TRUE;
	}
	else
	{
		real cosine = PIN(dot_product3d(&dash->direction, &direction), -1.0f, 1.0f), angular = acosf(cosine) * TICKS_PER_SECOND;

		if (distance < 5.0f && angular < 18.849556f)
		{
			real along = MAX(dot_product3d(&out, &dash->direction), 0.0f);

			point_from_line3d((real_point3d const *)&out, &dash->direction, -along, (real_point3d *)&out);
			point_from_line3d((real_point3d const *)&out, &direction, along, (real_point3d *)&out);
			dash->target = impact;
			dash->direction = direction;
			dash->target_velocity = target_velocity;
			dash->distance = distance;
			if (!dash->decelerating)
			{
				dash->rate = MAX(dash->rate, spec_h3_dash_rate(distance, dash->count, dash->fast));
				dash->duration = MAX(dash->duration, MIN(30, (long)((dash->fast ? 6.0f : 2.0f) + distance + 0.5f)));
			}
		}
		else
			dash->initialized = FALSE;
	}
	if (dash->initialized)
	{
		real rate = dash->rate, acceleration = rate / 3.0f, stopping = MAX(rate * 2.0f * 0.0f + rate * 3.0f * 0.5f, 0.0f);
		real speed, relative_speed, relative_distance = 0.0f, current_stopping, next, next_stopping;

		scale_vector3d(&out, tick, &displacement);
		speed = dot_product3d(&displacement, &dash->direction);
		relative_speed = -dot_product3d(&dash->target_velocity, &dash->direction) * tick;
		current_stopping = MAX((speed * 2.0f + speed * 3.0f) * 0.5f, 0.0f);
		next = speed + acceleration;
		next_stopping = MAX((next * 3.0f + (next + speed)) * 0.5f, 0.0f);
		if (relative_speed > 0.0f || dash->lead || dash->fast)
			relative_distance = relative_speed * 1.5f;
		if (rate < 0.001f)
		{
			dash->remaining = 0;
			dash->decelerating = dash->finished = TRUE;
		}
		else if (!dash->decelerating && dash->distance > current_stopping + relative_distance && (real)(dash->duration - dash->elapsed) > 3.0f)
		{
			if (dash->elapsed < 3 && dash->distance > next_stopping + relative_distance)
			{
				real increase = rate - speed <= acceleration ? rate - speed : acceleration;
				real to_cruise;

				point_from_line3d((real_point3d const *)&displacement, &dash->direction, increase, (real_point3d *)&displacement);
				to_cruise = (3.0f - (real)dash->elapsed) * ((increase + speed + rate) * 0.5f) + stopping;
				dash->remaining = (long)((real)(long)(floorf((dash->distance - to_cruise) / rate) + 0.5f) + (3.0f - (real)dash->elapsed) + 2.0f);
			}
			else
				dash->remaining = (long)((real)(long)(floorf((dash->distance - stopping) / rate) + 0.5f) + 2.0f);
		}
		else
		{
			real_vector3d way = displacement;
			real length = normalize3d(&way);

			if (!dash->decelerating)
			{
				real minimum = PIN(dash->initial_speed * 1.5f, 0.0f, 3.5f) * tick, relative_minimum = MAX(relative_speed * -1.5f, 0.0f);

				dash->decelerating = TRUE;
				dash->minimum_speed = minimum <= relative_minimum ? minimum : relative_minimum;
				dash->deceleration = (length - dash->minimum_speed) / 3.0f;
				if (dash->deceleration <= 0.0001f)
					dash->finished = TRUE;
			}
			if (dash->finished || length < dash->minimum_speed)
			{
				dash->remaining = 0;
				dash->finished = TRUE;
			}
			else if (length - dash->deceleration < dash->minimum_speed)
			{
				dash->remaining = 0;
				dash->finished = TRUE;
				point_from_line3d((real_point3d const *)&displacement, &way, -(length - dash->minimum_speed), (real_point3d *)&displacement);
			}
			else
			{
				point_from_line3d((real_point3d const *)&displacement, &way, -dash->deceleration, (real_point3d *)&displacement);
				dash->remaining = (long)(floorf(length / dash->deceleration - 0.5f) + 0.5f);
			}
		}
		scale_vector3d(&displacement, TICKS_PER_SECOND, &out);
	}
	dash->elapsed++;
	if (dash->distance > 5.0f || !dash->initialized || dash->finished || dash->remaining <= 0 || dash->elapsed >= dash->duration + 6)
		finished = TRUE;
	/* (this engine's: no further than where the bodies touch) */
	{
		real dx = to.x - from.x, dy = to.y - from.y, gap = sqrtf(dx * dx + dy * dy) - spec_lunge[slot].contact;
		real across = sqrtf(out.i * out.i + out.j * out.j) * tick;

		if (gap <= 0.002f)
			finished = TRUE, out.i = out.j = 0.0f;
		else if (across > gap)
			scale_vector3d(&out, gap / across, &out);
	}
	if (finished)
		spec_h3_dash_clamp(dash, &out);
	unit->object.translational_velocity.i = out.i * tick;
	unit->object.translational_velocity.j = out.j * tick;
	if (!finished)
	{
		real_vector3d level = out;

		level.k = 0.0f;
		if (normalize3d(&level) > 0.0f)
		{
			/* (+ the ground's braking this update: 0.32 wu/s an update, the player's ramp with the stick let go) */
			unit->object.translational_velocity.i += level.i * 0.32f / TICKS_PER_SECOND;
			unit->object.translational_velocity.j += level.j * 0.32f / TICKS_PER_SECOND;
		}
	}
	SET_FLAG(unit->object.flags, _object_at_rest_bit, FALSE);
	if (sw.log)
		platform_log("h3 dash %ld: update %ld of %ld: %.3f wu to go, rate %.3f wu an update, speed %.2f wu/s across the ground%s", (long)game_time_get(),
			dash->elapsed, dash->duration, dash->distance, dash->rate, sqrtf(out.i * out.i + out.j * out.j), finished ? ": over" : "");
	return !finished;
}

/* (MELEE_PYRAMID) one update of the lunge up to the target: the speed climbs a third of its peak an update, holds,
and from where what is left is its braking distance - or four updates before its time is up - falls off a quarter of
the way to a walk's 0.75 wu/s an update; over when the bodies touch, he has slowed to that, or its time is up */
static void spec_lunge_ease(long slot, struct unit_datum *unit, struct object_datum const *target)
{
	if (h3_level_direct_loaded())
	{
		/* (Halo 3's dash, above; over: its last velocity stands, no stop the update after) */
		if (!spec_h3_dash_update(slot, unit, target))
			spec_lunge[slot].left = 0;
		return;
	}
	{
	real dx = target->object.position.x - unit->object.position.x, dy = target->object.position.y - unit->object.position.y;
	real d = sqrtf(dx * dx + dy * dy), gap = d - spec_lunge[slot].contact, slow = 0.75f / TICKS_PER_SECOND, step;

	if (gap <= 0.002f || d < 0.01f || spec_lunge[slot].count >= spec_lunge[slot].duration + 6)
	{
		spec_lunge[slot].left = -1;
		return;
	}
	if (!spec_lunge[slot].braking && spec_lunge[slot].count >= 3 &&
		(1.5f * (spec_lunge[slot].speed - spec_lunge[slot].peak / 3.0f) > gap || spec_lunge[slot].duration - spec_lunge[slot].count <= 4))
	{
		spec_lunge[slot].braking = TRUE;
		spec_lunge[slot].fall = MAX(spec_lunge[slot].speed - slow, 0.0f) * 0.25f;
	}
	if (spec_lunge[slot].braking)
		spec_lunge[slot].speed = MAX(spec_lunge[slot].speed - spec_lunge[slot].fall, slow);
	else if (spec_lunge[slot].count < 5)
		spec_lunge[slot].speed = MIN(spec_lunge[slot].speed + spec_lunge[slot].peak / 3.0f, spec_lunge[slot].peak);
	step = MIN(spec_lunge[slot].speed, gap);
	/* (+ the ground's braking this update: 0.32 wu/s an update, the player's ramp with the stick let go) */
	unit->object.translational_velocity.i = dx / d * (step + 0.32f / TICKS_PER_SECOND);
	unit->object.translational_velocity.j = dy / d * (step + 0.32f / TICKS_PER_SECOND);
	SET_FLAG(unit->object.flags, _object_at_rest_bit, FALSE);
	spec_lunge[slot].count++;
	if (spec_lunge[slot].braking && spec_lunge[slot].speed <= slow + 0.0001f)
		spec_lunge[slot].left = -1;
	}
}

/* MELEE_REACH: whether a strike may lunge at a target, Halo 2's rule (read in Kirk's Halo 2 decompilation, the
biped's melee target test; Halo 2: kirklandsig/halo2-decompiled characters/bipeds.cpp:310-316, the
constants, and :5084 biped_choose_melee_target @0xe5bc0): GAP the distance from the striker's eye to the nearest point of the target's body at
that height, less both bodies' radii; YAW and PITCH the angles to that point from the aim (radians). A strike
reaches 1.2 wu across the gap (2.0 with a weapon that lunges, the sword), within 30 degrees up or down; across, the
angle allowed falls from 50 degrees at contact to 15 at 1.2 wu (and on to none at about 1.7: the sword's last part
of its 2.0 never used) */
boolean h2_spec_melee_reachable(real gap, real yaw, real pitch, boolean lunges)
{
	real range = lunges ? 2.0f : 1.2f, t, limit;

	if (gap < 0.0f)
		gap = 0.0f;
	if (gap >= range)
		return FALSE;
	t = gap / 1.2f;
	limit = (1.0f - t) * 0.87266463f + t * 0.2617994f;
	return yaw >= -limit && yaw <= limit && pitch >= -0.5235988f && pitch <= 0.5235988f;
}

/* MELEE_REACH: of two reachable targets the one with the smaller gap, or, both under 0.6 wu, the one nearer the aim
across (a tie keeps the first): TRUE when the candidate (GAP, YAW) wins over the best so far */
boolean h2_spec_melee_target_better(real gap, real yaw, real best_gap, real best_yaw)
{
	if (gap < 0.6f && best_gap < 0.6f)
		return fabsf(yaw) < fabsf(best_yaw);
	return gap < best_gap;
}

/* the level's own reach rule, and its choice between two targets in reach (Halo 3's: both nearer than 0.525 wu,
the one nearer the aim across; else the nearer - Halo 2's rule with 0.6) */
static boolean spec_melee_reachable_here(real gap, real yaw, real pitch, boolean lunges)
{
	return h3_level_direct_loaded() ? h3_spec_melee_reachable(gap, yaw, pitch) : h2_spec_melee_reachable(gap, yaw, pitch, lunges);
}

static boolean spec_melee_target_better_here(real gap, real yaw, real best_gap, real best_yaw)
{
	if (!h3_level_direct_loaded())
		return h2_spec_melee_target_better(gap, yaw, best_gap, best_yaw);
	if (gap < 0.525f && best_gap < 0.525f)
		return fabsf(yaw) < fabsf(best_yaw);
	return gap < best_gap;
}

/* MELEE_REACH: measures OTHER from BIPED_INDEX's eye along its aim for h2_spec_melee_reachable: the gap, yaw and
pitch */
static void spec_melee_measure_along(long biped_index, struct unit_datum const *unit, long other_index, real_vector3d const *along,
	real *gap, real *yaw, real *pitch)
{
	real_point3d eye, base, aim_point;
	real height = 0.0f, radius = 0.0f, length;
	real_vector3d forward = *along, direction, left, up;
	struct object_datum *other = object_get(other_index);

	unit_get_camera_position(biped_index, &eye);
	if (other->object.type == _object_type_biped)
	{
		/* (the body's capsule: biped_get_physics_pill's, but a whole one for any biped - the engine's own pill is a
		ball for a body no player controls) */
		struct biped_definition *definition = biped_definition_get(other->definition_index);

		biped_get_physics_pill(other_index, &base, &height, &radius);
		if (!TEST_FLAG(definition->biped.flags, _biped_spherical_bit))
		{
			height = definition->biped.collision_height_standing + (definition->biped.collision_height_crouching -
				definition->biped.collision_height_standing) * ((struct biped_datum *)other)->biped.crouch - 2.0f * definition->biped.collision_radius;
			if (height < 0.0f)
				height = 0.0f;
		}
	}
	else
		base = other->object.position;
	/* (Halo 3: the striker's side of the reach test - biped_calculate_melee_target_parameters, bipeds.cpp:1684: in the
	air or not, and the target's pitch from his feet to the target's, the bottoms of their capsules, across his ground) */
	if (h3_level_direct_loaded())
	{
		real_point3d from;
		real from_height = 0.0f, from_radius = 0.0f, d;
		real_vector3d feet;

		spec_h3_striker.blade = spec_h3_energy_blade(biped_index);
		spec_h3_striker.airborne = !(unit->object.type == _object_type_biped) || spec_biped_airborne(unit);
		spec_h3_striker.ground_pitch = 0.0f;
		if (!spec_h3_striker.airborne)
		{
			struct biped_datum const *biped = (struct biped_datum const *)unit;

			biped_get_physics_pill(biped_index, &from, &from_height, &from_radius);
			feet.i = base.x - from.x, feet.j = base.y - from.y;
			feet.k = (base.z - radius) - (from.z - from_radius);
			if ((d = normalize3d(&feet)) > 0.0f)
				spec_h3_striker.ground_pitch = asinf(PIN(dot_product3d(&feet, &biped->biped.ground_plane.n), -1.0f, 1.0f));
		}
	}
	aim_point = base;
	if (eye.z > base.z + height)
		aim_point.z = base.z + height;
	else if (eye.z > base.z)
		aim_point.z = eye.z;
	direction.i = aim_point.x - eye.x, direction.j = aim_point.y - eye.y, direction.k = aim_point.z - eye.z;
	length = normalize3d(&direction);
	*gap = length - radius - spec_body_radius((struct object_datum const *)unit);
	if (*gap < 0.0f)
		*gap = 0.0f;
	*yaw = 0.0f, *pitch = 0.0f;
	if (length <= 0.0f)
	{
		*yaw = 3.1415927f;
		return;
	}
	if (normalize3d(&forward) <= 0.0f)
		return;
	/* (the aim's frame: left level, up square to the aim in its upright plane) */
	left.i = -forward.j, left.j = forward.i, left.k = 0.0f;
	if (normalize3d(&left) <= 0.0f)
		left.i = 0.0f, left.j = 1.0f;
	cross_product3d(&forward, &left, &up);
	{
		real x = dot_product3d(&direction, &forward), y = dot_product3d(&direction, &left), z = dot_product3d(&direction, &up);

		*yaw = atan2f(y, x);
		*pitch = atan2f(z, sqrtf(x * x + y * y));
	}
}

static void spec_melee_measure(long biped_index, struct unit_datum const *unit, long other_index, real *gap, real *yaw, real *pitch)
{
	spec_melee_measure_along(biped_index, unit, other_index, &unit->unit.aiming_vector, gap, yaw, pitch);
}

/* MELEE_SIGHT: whether a line from the striker's eye reaches the target, Halo 2's rule (read in Kirk's Halo 2
decompilation, the biped's melee target sight test; our own code): to a biped's body at three heights - its capsule's
foot less half its radius, its middle and its top - any of them clear; any other target counts as seen */
static boolean spec_melee_seen(long biped_index, long other_index)
{
	struct object_datum *other = object_get(other_index);
	real_point3d eye, base;
	real height = 0.0f, radius = 0.0f;
	int i, count = 3;

	if (other->object.type != _object_type_biped)
		return TRUE;
	unit_get_camera_position(biped_index, &eye);
	biped_get_physics_pill(other_index, &base, &height, &radius);
	if (TEST_FLAG(biped_definition_get(other->definition_index)->biped.flags, _biped_spherical_bit))
		base = other->object.bounding_sphere_center, count = 1, height = 0.0f;
	else
		height += radius, base.z -= radius * 0.5f;
	for (i = 0; i < count; i++)
	{
		if (aim_assist_clear_line_of_sight(&eye, &base, biped_index, other_index))
			return TRUE;
		if (count > 1)
			base.z += height / (real)(count - 1);
	}
	return FALSE;
}

/* MELEE_TURN: one update of a lunge's aim turn (Halo 2's rule, the biped's lunge update in Kirk's decompilation; our
own code): while the target is in reach both from the aim the lunge began with and from his aim now, the aim turns
across toward it, at most 540 deg/s (18 deg an update) */
real h2_spec_melee_turn_step(real yaw)
{
	real limit = 9.424778f / TICKS_PER_SECOND;

	return yaw < -limit ? -limit : yaw > limit ? limit : yaw;
}

static void spec_lunge_turn(long slot, struct unit_datum *unit)
{
	real gap, yaw, pitch, turn;
	real_vector3d facing, turned;
	short local = unit->unit.player_index != NONE ? player_get(unit->unit.player_index)->local_player_index : NONE;

	if (local == NONE || !object_try_and_get(spec_lunge[slot].target))
		return;
	real yaw0 = 0.0f;
	boolean reachable;

	spec_h3_striker.turning = TRUE;
	spec_melee_measure_along(spec_lunge[slot].unit, unit, spec_lunge[slot].target, &spec_lunge[slot].aim0, &gap, &yaw, &pitch);
	reachable = spec_melee_reachable_here(gap, yaw, pitch, spec_lunge[slot].lunges);
	yaw0 = yaw;
	/* (his aim now: the look he is given, which the unit's aim follows an update later) */
	player_control_get_facing_direction(local, &facing);
	if (reachable)
	{
		spec_melee_measure_along(spec_lunge[slot].unit, unit, spec_lunge[slot].target, &facing, &gap, &yaw, &pitch);
		reachable = spec_melee_reachable_here(gap, yaw, pitch, spec_lunge[slot].lunges);
	}
	spec_h3_striker.turning = FALSE;
	if (!reachable)
		return;
	turn = h2_spec_melee_turn_step(yaw);
	/* (Halo 3: biped_update_melee_turning, bipeds.cpp:2866 - the aim turns across at most 9.42 rad/s, 18 degrees an
	update, as Halo 2's does, and no farther than 50 degrees from the aim the lunge began with. (An earlier rule turned it
	twice as fast; 18.85 rad/s is the lunge's own limit on how fast its target may swing about the striker,
	character_physics_mode_melee.cpp's g_melee_maximum_angular_speed, not a turn rate.) Retail turns the pitch too, from
	15 degrees down to 25 up of the starting aim: not here, the yaw only, as before) */
	if (h3_level_direct_loaded())
	{
		real moved = yaw0 - yaw;

		turn = PIN(yaw, -0.87266463f - moved, 0.87266463f - moved);
		turn = PIN(turn, -9.424778f / TICKS_PER_SECOND, 9.424778f / TICKS_PER_SECOND);
	}
	if (fabsf(turn) < 0.0001f)
		return;
	turned.i = facing.i * cosf(turn) - facing.j * sinf(turn);
	turned.j = facing.i * sinf(turn) + facing.j * cosf(turn);
	turned.k = facing.k;
	if (normalize3d(&turned) > 0.0f)
		player_control_set_facing(local, &turned);
	if (sw.log)
		platform_log("h2 spec play %ld: melee turn: %.2f deg across, turned %.2f deg", (long)game_time_get(), yaw * 57.29578f, turn * 57.29578f);
}

static void spec_lunge_start(long biped_index)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	struct object_iterator iterator;
	struct object_datum *other;
	long best = NONE, slot;
	real best_distance = 2.0f, aim_length;
	real_vector2d aim;

	if (!unit || unit->unit.player_index == NONE || unit->object.parent_object_index != NONE)
		return;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	if (slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS)
		return;
	spec_lunge[slot].left = 0;
	/* (Halo 2's strike goes at no one from the air; Halo 3's does) */
	if (spec_biped_airborne(unit) && !spec_h3_melee())
		return;
	/* (MELEE_SPEED: in the original game hits land at 1.21-1.51 wu, misses from 1.61: the lunge's reach 1.55
	(an earlier guess of 1.35 replaced)) */
	if (sw.melee_speed)
		best_distance = 1.55f;
	aim.i = unit->unit.aiming_vector.i, aim.j = unit->unit.aiming_vector.j;
	aim_length = sqrtf(aim.i * aim.i + aim.j * aim.j);
	if (aim_length < 0.01f)
		return;
	aim.i /= aim_length, aim.j /= aim_length;
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	if (spec_h3_melee() || (spec_melee_pyramid_on() && sw.melee_reach))
	{
		long weapon_index = unit->unit.current_weapon_index >= 0 && unit->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT ?
			unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
		boolean lunges = weapon_index != NONE && object_try_and_get(weapon_index) &&
			TEST_FLAG(weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.flags, _weapon_melee_lunges_bit);
		real best_gap = 0.0f, best_yaw = 0.0f;
		boolean sight = spec_h3_melee() || sw.melee_sight;

		/* (Halo 2's: a living enemy biped on foot that passes the reach rule; of those the nearest across the gap,
		or the one nearest the aim when both are under 0.6 wu) */
		while ((other = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
		{
			real gap, yaw, pitch;

			if (iterator.index == biped_index || TEST_FLAG(other->object.damage_flags, _object_dead_bit) ||
				other->object.parent_object_index != NONE ||
				!game_team_is_enemy(unit->object.owner_team_index, other->object.owner_team_index))
			{
				continue;
			}
			spec_melee_measure(biped_index, unit, iterator.index, &gap, &yaw, &pitch);
			if (sw.log)
				platform_log("h2 spec play %ld: melee reach: %lx gap %.2f wu, %.1f deg across, %.1f deg up: %s", (long)game_time_get(),
					(unsigned long)iterator.index, gap, yaw * 57.29578f, pitch * 57.29578f, spec_melee_reachable_here(gap, yaw, pitch, lunges) ? "in reach" : "out of reach");
			if (!spec_melee_reachable_here(gap, yaw, pitch, lunges) ||
				(best != NONE && !spec_melee_target_better_here(gap, yaw, best_gap, best_yaw)))
			{
				continue;
			}
			best = iterator.index;
			best_gap = gap, best_yaw = yaw;
		}
		/* (MELEE_SIGHT: none at a target hidden from his eye) */
		if (best != NONE && sight && !spec_melee_seen(biped_index, best))
		{
			if (sw.log)
				platform_log("h2 spec play %ld: melee reach: %lx not in sight: no lunge", (long)game_time_get(), (unsigned long)best);
			best = NONE;
		}
		spec_lunge[slot].lunges = lunges;
		if (best != NONE)
		{
			real dx = object_get(best)->object.position.x - unit->object.position.x;
			real dy = object_get(best)->object.position.y - unit->object.position.y;

			best_distance = sqrtf(dx * dx + dy * dy);
		}
	}
	else while ((other = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		real dx = other->object.position.x - unit->object.position.x, dy = other->object.position.y - unit->object.position.y;
		real dz = other->object.position.z - unit->object.position.z, d = sqrtf(dx * dx + dy * dy);

		if (iterator.index == biped_index || TEST_FLAG(other->object.damage_flags, _object_dead_bit) || d < 0.01f || d >= best_distance ||
			dz > 1.0f || dz < -1.0f || (dx * aim.i + dy * aim.j) / d < 0.7071f || other->object.parent_object_index != NONE ||
			!game_team_is_enemy(unit->object.owner_team_index, other->object.owner_team_index))
		{
			continue;
		}
		best = iterator.index;
		best_distance = d;
	}
	spec_lunge[slot].eased = FALSE;
	if (best != NONE && (spec_h3_melee() || spec_melee_pyramid_on()))
	{
		/* (the lunge up to the target: the gap between the two bodies, at most 0.375 of it an update and 8 wu/s) */
		real contact = spec_body_radius((struct object_datum const *)unit) + spec_body_radius(object_get(best));
		real gap = best_distance - contact, peak, rest;

		if (gap <= 0.0f)
			return;
		peak = MIN(gap * 0.375f, 8.0f / TICKS_PER_SECOND);
		peak = MAX(peak, 0.001f);
		rest = MAX(gap - 3.0f * peak, 0.0f);
		spec_lunge[slot].eased = TRUE;
		spec_lunge[slot].braking = FALSE;
		spec_lunge[slot].count = 0;
		spec_lunge[slot].duration = (short)(7.0f + rest / peak);
		spec_lunge[slot].contact = contact;
		spec_lunge[slot].peak = peak;
		spec_lunge[slot].speed = 0.0f;
		spec_lunge[slot].fall = 0.0f;
		spec_lunge[slot].unit = biped_index;
		spec_lunge[slot].speed_before = dot_product3d(&unit->object.translational_velocity, &unit->object.forward) * TICKS_PER_SECOND;
		spec_lunge[slot].target = best;
		spec_lunge[slot].tick = (long)game_time_get();
		spec_lunge[slot].left = 1;
		spec_lunge[slot].aim0 = unit->unit.aiming_vector;
		spec_lunge[slot].step = gap;
		if (h3_level_direct_loaded())
		{
			/* (Halo 3's dash: at most 30 updates and 6 more) */
			spec_lunge[slot].duration = 30;
			spec_h3_dash_start(slot, unit, best);
		}
		if (sw.log)
			platform_log("h2 spec play %ld: melee lunge toward %lx %.2f wu away: the %.2f wu between the bodies (they touch at %.2f), at most %.3f wu an update, %d updates",
				(long)game_time_get(), (unsigned long)best, best_distance, gap, contact, peak, (int)spec_lunge[slot].duration);
		/* (its first update now, the strike's own: the blow's update counts from here) */
		spec_lunge_ease(slot, unit, object_get(best));
		return;
	}
	if (best == NONE || best_distance <= 0.38f)
		return;
	spec_lunge[slot].unit = biped_index;
	spec_lunge[slot].speed_before = dot_product3d(&unit->object.translational_velocity, &unit->object.forward) * TICKS_PER_SECOND;
	spec_lunge[slot].target = best;
	spec_lunge[slot].tick = (long)game_time_get();
	spec_lunge[slot].left = 5;
	spec_lunge[slot].step = MIN(0.72f, best_distance - 0.38f) / 5.0f;
	if (sw.log)
		platform_log("h2 spec play %ld: melee lunge toward %lx %.2f wu away: %.2f wu in 5 updates (team %d -> %d)", (long)game_time_get(), (unsigned long)best,
			best_distance, spec_lunge[slot].step * 5.0f, (int)unit->object.owner_team_index, (int)object_get(best)->object.owner_team_index);
}

/* (units.c, a player's strike: this engine scales the blow by his forward speed over the run speed - a running
strike) the lunge's own speed does not count: the scale his speed before the lunge gives (in the original
game the measured strikes did the lower value, 20; a test with the lunge counted gave 34.5) */
real h2_spec_melee_lunge_scale(long unit_index, real scale, real run_speed)
{
	long slot;

	/* (opt-in. One measurement has a standing strike at 20; others at
	60, 20 only just after a teleport. Until it is confirmed which, neither is enforced: the engine's own scale stands) */
	if (!spec_level() || !sw.lunge || !sw.strike20 || run_speed <= 0.0f)
		return scale;
	for (slot = 0; slot < SPEC_MAXIMUM_PLAYERS; slot++)
	{
		if (spec_lunge[slot].unit == unit_index && spec_lunge[slot].tick <= (long)game_time_get() &&
			(long)game_time_get() <= spec_lunge[slot].tick + 8 && spec_lunge[slot].step > 0.0f)
		{
			real before = spec_lunge[slot].speed_before / run_speed;

			return before < 0.0f ? 0.0f : before > 1.0f ? 1.0f : before;
		}
	}
	return scale;
}

/* MELEE_LEVELS: the strike's level by his motion at the press, Halo 2's rule (read in Kirk's Halo 2 decompilation, the
melee strike's start; our own code): none, half (127 of 255) moving forward faster than 0.9 of the run speed, full after
more than 15 updates in the air. The lower and upper damage of the tag between them: the battle rifle's 20 / 39.9 / 60,
as measured standing, at a run (2.25 wu/s: 39.9) and falling */
real h2_spec_melee_level(real forward_speed, real run_speed, short airborne_ticks)
{
	if (airborne_ticks > 15)
		return 1.0f;
	if (run_speed > 0.0f && forward_speed / run_speed > 0.9f)
		return 127.0f / 255.0f;
	return 0.0f;
}

static real spec_run_forward_speed(void)
{
	struct game_globals *globals = scenario_get_game_globals();

	if (!globals || globals->player_information.count < 1)
		return 0.0f;
	return TAG_BLOCK_GET_ELEMENT(&globals->player_information, 0, struct game_globals_player_information)->run_forward_speed;
}

/* (units.c, a player's strike, after this engine's scale - his forward speed over the run speed, x1.5 after 15
updates in the air) MELEE_SPEED (measured over 45 strikes): the blow by his motion when the melee began -
on the ground the lower value (20 for the battle rifle) below 2.0 wu/s, the upper (60) from 2.5, linear between (2.25:
39.9 measured; the ramp inferred); in the air the upper only when falling at 2.04 wu/s or more, else the lower. The
lunge's own speed does not count */
real h2_spec_melee_speed_scale(long unit_index, real scale)
{
	struct unit_datum *unit;
	long slot;
	real out;

	if (!spec_level() || !sw.melee_speed || !(unit = unit_try_and_get(unit_index)) || unit->unit.player_index == NONE)
		return scale;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	if (slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS || spec_melee_press[slot].unit != unit_index ||
		(long)game_time_get() < spec_melee_press[slot].tick || (long)game_time_get() > spec_melee_press[slot].tick + 15)
	{
		return scale;
	}
	if (sw.melee_levels)
		out = h2_spec_melee_level(spec_melee_press[slot].forward, spec_run_forward_speed(), spec_melee_press[slot].airborne_ticks);
	else if (spec_melee_press[slot].airborne)
		out = spec_melee_press[slot].vertical <= -2.04f ? 1.0f : 0.0f;
	else
		out = PIN((spec_melee_press[slot].ground - 2.0f) / 0.5f, 0.0f, 1.0f);
	if (sw.log)
		platform_log("h2 spec play %ld: melee strike: at the press (%ld) %s %.2f wu/s, fall %.2f: scale %.3f (the engine's %.3f)", (long)game_time_get(),
			spec_melee_press[slot].tick, spec_melee_press[slot].airborne ? "airborne" : "on the ground", spec_melee_press[slot].ground,
			spec_melee_press[slot].vertical, out, scale);
	return out;
}

/* (each tick before the objects move) the lunge's update: the body's way toward the target set to this update's step
(and what the ground's braking takes off it), stopped the update after */
static void spec_lunge_update(void)
{
	long slot, tick = (long)game_time_get();

	for (slot = 0; slot < SPEC_MAXIMUM_PLAYERS; slot++)
	{
		struct unit_datum *unit;
		struct object_datum *target;
		real dx, dy, d;

		if (spec_lunge[slot].left <= 0 && spec_lunge[slot].left != -1)
			continue;
		unit = unit_try_and_get(spec_lunge[slot].unit);
		if (!unit || tick < spec_lunge[slot].tick || tick > spec_lunge[slot].tick + (spec_lunge[slot].eased ? spec_lunge[slot].duration + 7 : 8) ||
			unit->object.parent_object_index != NONE ||
			TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		{
			spec_lunge[slot].left = 0;
			continue;
		}
		if (spec_lunge[slot].left == -1)
		{
			/* (the update after: stopped - on the ground only) */
			if (!spec_biped_airborne(unit))
			{
				unit->object.translational_velocity.i = 0.0f;
				unit->object.translational_velocity.j = 0.0f;
			}
			spec_lunge[slot].left = 0;
			continue;
		}
		target = object_try_and_get(spec_lunge[slot].target);
		if (!target)
		{
			spec_lunge[slot].left = 0;
			continue;
		}
		dx = target->object.position.x - unit->object.position.x, dy = target->object.position.y - unit->object.position.y;
		d = sqrtf(dx * dx + dy * dy);
		if (spec_lunge[slot].eased)
		{
			/* (MELEE_TURN: the reach rule's lunges only) */
			if (spec_h3_melee() || (sw.melee_turn && sw.melee_reach))
				spec_lunge_turn(slot, unit);
			spec_lunge_ease(slot, unit, target);
			continue;
		}
		if (d <= 0.38f)
		{
			spec_lunge[slot].left = -1;
			continue;
		}
		/* (+ the ground's braking this update: 0.32 wu/s an update, the player's ramp with the stick let go) */
		unit->object.translational_velocity.i = dx / d * (spec_lunge[slot].step + 0.32f / TICKS_PER_SECOND);
		unit->object.translational_velocity.j = dy / d * (spec_lunge[slot].step + 0.32f / TICKS_PER_SECOND);
		SET_FLAG(unit->object.flags, _object_at_rest_bit, FALSE);
		spec_lunge[slot].left--;
		if (spec_lunge[slot].left == 0)
			spec_lunge[slot].left = -1;
	}
}

/* FLIPS: no vehicle rights itself; a player on foot holding the
action button (X) next to an overturned Scorpion or Wraith (on its roof or side, 3.7-3.9 wu from its centre) has it
upright 31-45 updates after the press (3 of 3). The same press 3.9-5.7 wu from an overturned Warthog, Ghost, Spectre or
Banshee did nothing (0 of 8: their reach not measured): tanks only. Here: within 4.0 wu of the tank's centre, the tank
turned back upright about its own heading over 38 updates (the middle of 31-45: inferred), lifted clear of the ground
for the first half (0.025 wu an update, inferred) and still while it turns; then the engine's physics again */
static struct { long vehicle; long start; real_vector3d up0; real_vector3d forward0; } spec_flip[4];
static unsigned long spec_flip_generation;

enum { SPEC_FLIP_UPDATES_OLD = 38 };
/* (FLIP_GROUND: upright 41 updates after the press, as measured; the older 38 gave +38) */
#define SPEC_FLIP_UPDATES (sw.flip_ground ? 41 : SPEC_FLIP_UPDATES_OLD)
/* (a Wraith upright at +55, measured) */
#define SPEC_FLIP_UPDATES_MOST (sw.flip_ground ? 55 : SPEC_FLIP_UPDATES_OLD)
#define SPEC_FLIP_UPDATES_OF(vehicle) (sw.flip_ground && !strncmp(spec_short_name(object_get(vehicle)->definition_index), "wraith", 6) ? 55 : SPEC_FLIP_UPDATES)

static boolean spec_flip_tank(long definition_index)
{
	char const *name = spec_short_name(definition_index);

	return !strncmp(name, "scorpion", 8) || !strncmp(name, "wraith", 6);
}

/* ---------- FLIP_RULES: righting an overturned vehicle (players.c, vehicles.c)

Behavior checked against Kirk's Halo 2 decompilation (Halo 2: kirklandsig/halo2-decompiled
vehicles/vehicles.cpp:1168 vehicle_update_flip_recovery @0xef870: k_flip_timeout_seconds
2.0, k_flip_upright_threshold 0.9, k_flip_strength 0.3 at vehicles.cpp:297-310): the action button
offers a flip for any overturned vehicle (overturned as this engine
already tests it, from the globals' flipping angle) that is not already
flipping and is not carried by another object, driver or not, when the
player's bounding sphere is within 0.2 wu of touching the vehicle's. The
flip is the same spin as this engine's (0.3 of the tag's flipping
angular velocity, about the side or forward axis by the approach), but
held for up to two seconds, not one, while the vehicle's up is at most
0.9; a fighter's fall is not held back during it. This engine's flip
asked for an empty vehicle whose sphere touched the player's and spun
for one second, which stopped a Warthog short of its wheels. */

boolean h2_spec_flip_level(void)
{
	return spec_level() && sw.flip_rules && !h3_level_direct_loaded();
}

/* (players.c, an overturned vehicle near a player: whether he may flip it) */
boolean h2_spec_flip_reach(long unit_index, long vehicle_index)
{
	struct object_datum *unit = object_try_and_get(unit_index), *vehicle = object_try_and_get(vehicle_index);
	real reach, d2;

	if (!unit || !vehicle)
		return FALSE;
	if (vehicle->object.parent_object_index != NONE)
		return FALSE;
	reach = unit->object.bounding_sphere_radius + vehicle->object.bounding_sphere_radius + 0.2f;
	d2 = distance_squared3d(&unit->object.bounding_sphere_center, &vehicle->object.bounding_sphere_center);
	if (sw.log)
	{
		static long logged_tick = -1;

		if (logged_tick != (long)game_time_get())
		{
			logged_tick = (long)game_time_get();
			platform_log("h2 spec play %ld: flip: %s %lx up %.2f, %.2f wu from the player (reach %.2f; %.2f between their origins), driver %s: %s",
				logged_tick, spec_short_name(vehicle->definition_index), (unsigned long)vehicle_index, vehicle->object.up.k, sqrtf(d2), reach,
				sqrtf(distance_squared3d(&unit->object.position, &vehicle->object.position)),
				((struct unit_datum *)vehicle)->unit.driver_object_index != NONE ? "yes" : "no", d2 < reach * reach ? "offered" : "out of reach");
		}
	}
	return d2 < reach * reach;
}

/* (vehicles.c) how many updates a flip's spin is held: two seconds on a Halo 2 level, this engine's 30 else */
long h2_spec_flip_ticks(void)
{
	return h2_spec_flip_level() ? (long)floor(TICKS_PER_SECOND * 2.0f + 0.5f) : 30;
}

/* (h2_spec_player_action: a player's action button pressed this update - the one-update press this engine makes of X)
an overturned tank within reach starts its flip */
static void spec_flip_try(long slot, long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index), *vehicle;
	struct object_iterator objects;
	long tick = (long)game_time_get();
	int k;

	if (spec_flip_generation != spec_generation())
	{
		memset(spec_flip, 0, sizeof(spec_flip));
		spec_flip_generation = spec_generation();
	}
	if (!unit || unit->object.parent_object_index != NONE || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return;
	/* (FLIP_GROUND: a press begun in the air does nothing) */
	if (sw.flip_ground && spec_biped_airborne(unit))
	{
		if (sw.log)
			platform_log("h2 spec play %ld: player %ld: flip press in the air: nothing", tick, slot);
		return;
	}
	object_iterator_new(&objects, FLAG(_object_type_vehicle), 0);
	while ((vehicle = (struct unit_datum *)object_iterator_next(&objects)) != NULL)
	{
		real dx = vehicle->object.bounding_sphere_center.x - unit->object.position.x;
		real dy = vehicle->object.bounding_sphere_center.y - unit->object.position.y;
		real dz = vehicle->object.bounding_sphere_center.z - unit->object.position.z;
		int free_slot = -1;

		/* (at rest only - under 0.5 wu/s and 30 deg/s. A tank still rolling or tumbling is not
		caught in mid-air and stood upright) */
		real move = magnitude3d(&vehicle->object.translational_velocity) * TICKS_PER_SECOND;
		real spin = magnitude3d(&vehicle->object.angular_velocity) * TICKS_PER_SECOND * 57.29578f;

		if (vehicle->object.up.k > 0.3f || dx * dx + dy * dy + dz * dz > 4.0f * 4.0f || !spec_flip_tank(vehicle->definition_index) ||
			TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
		{
			continue;
		}
		/* (FLIP_GROUND, measured over 26 trials: no aim condition (flipped with the camera 0-90 deg off it);
		reach from its centre: Scorpion ~3.3 wu (3.04 yes, 3.47 no), Wraith ~2.7 (2.59 yes, 2.88 no). The older 3.1 / 3.9
		aimed rule replaced) */
		if (sw.flip_ground)
		{
			real d = sqrtf(dx * dx + dy * dy + dz * dz);
			real reach = !strncmp(spec_short_name(vehicle->definition_index), "wraith", 6) ? 2.7f : 3.3f;

			if (d > reach)
			{
				if (sw.log)
					platform_log("h2 spec play %ld: player %ld: %s %lx %.2f wu away: out of reach (%.1f)", tick, slot, spec_short_name(vehicle->definition_index),
						(unsigned long)objects.index, d, reach);
				continue;
			}
		}
		if (move > 0.5f || spin > 30.0f)
		{
			if (sw.log)
				platform_log("h2 spec play %ld: player %ld: %s %lx overturned but not at rest (%.2f wu/s, %.0f deg/s): no flip", tick, slot,
					spec_short_name(vehicle->definition_index), (unsigned long)objects.index, move, spin);
			continue;
		}
		for (k = 0; k < 4; k++)
		{
			if (spec_flip[k].vehicle == objects.index && tick - spec_flip[k].start <= SPEC_FLIP_UPDATES_MOST && tick >= spec_flip[k].start)
				free_slot = -2;
			else if (free_slot == -1 && (spec_flip[k].vehicle == 0 || tick - spec_flip[k].start > SPEC_FLIP_UPDATES_MOST || tick < spec_flip[k].start))
				free_slot = k;
		}
		if (free_slot < 0)
			continue;
		spec_flip[free_slot].vehicle = objects.index;
		spec_flip[free_slot].start = tick;
		spec_flip[free_slot].up0 = vehicle->object.up;
		spec_flip[free_slot].forward0 = vehicle->object.forward;
		if (sw.log)
			platform_log("h2 spec play %ld: player %ld flips %s %lx (up %.2f, %.2f wu from its centre)", tick, slot,
				spec_short_name(vehicle->definition_index), (unsigned long)objects.index, vehicle->object.up.k, sqrtf(dx * dx + dy * dy + dz * dz));
		break;
	}
}

static void spec_flips_update(void)
{
	long tick = (long)game_time_get();
	int k;

	if (spec_flip_generation != spec_generation())
	{
		memset(spec_flip, 0, sizeof(spec_flip));
		spec_flip_generation = spec_generation();
	}
	/* (each flip in progress turned on by one step) */
	for (k = 0; k < 4; k++)
	{
		struct object_datum *vehicle;
		long n = tick - spec_flip[k].start + 1;
		real_vector3d axis, up, forward;
		real_vector3d const z = { 0.0f, 0.0f, 1.0f };
		real angle, sine_value, cosine_value, length;
		real_point3d position;

		if (spec_flip[k].vehicle == 0 || n < 1 || n > SPEC_FLIP_UPDATES_MOST || !(vehicle = object_try_and_get(spec_flip[k].vehicle)))
			continue;
		long flip_length = SPEC_FLIP_UPDATES_OF(spec_flip[k].vehicle);

		if (n > flip_length)
			continue;
		/* (the turn from its overturned attitude to upright about the horizontal axis up0 x z, this step's share) */
		cross_product3d(&spec_flip[k].up0, &z, &axis);
		length = normalize3d(&axis);
		if (length < 0.001f)
		{
			/* (flat on its roof: about its forward's level axis) */
			axis.i = spec_flip[k].forward0.i, axis.j = spec_flip[k].forward0.j, axis.k = 0.0f;
			if (normalize3d(&axis) < 0.001f)
				axis.i = 1.0f, axis.j = 0.0f, axis.k = 0.0f;
		}
		angle = acosf(PIN(spec_flip[k].up0.k, -1.0f, 1.0f)) * (real)n / (real)flip_length;
		sine_value = sinf(angle), cosine_value = cosf(angle);
		up = spec_flip[k].up0, forward = spec_flip[k].forward0;
		rotate_vector_about_axis(&up, &axis, sine_value, cosine_value);
		rotate_vector_about_axis(&forward, &axis, sine_value, cosine_value);
		normalize3d(&up);
		normalize3d(&forward);
		position = vehicle->object.position;
		if (n <= flip_length / 2)
			position.z += 0.025f;
		vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
		vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
		object_set_position(spec_flip[k].vehicle, &position, &forward, &up);
		if (sw.log && (n == 1 || n == flip_length))
			platform_log("h2 spec play %ld: flip %lx step %ld: up %.2f %.2f %.2f", tick, (unsigned long)spec_flip[k].vehicle, n, up.i, up.j, up.k);
	}
}

/* ---------- MELEE_READY: when a player may strike again */

/* (per player: the tick his melee began, the ticks before another may) */
static struct { long unit; long tick; short ready; } spec_melee_ready[SPEC_MAXIMUM_PLAYERS];

/* the weapon's first-person strike: its length, its damage frame and its
end frame (NONE: none), FALSE without one */
static boolean spec_melee_frames(long weapon_index, short *frames, short *key, short *end)
{
	struct weapon_definition *definition;
	struct animation_graph *graph;
	struct spec_first_person_animations { long unused[4]; struct tag_block animations; } *set;
	short index;
	struct animation *animation;

	if (weapon_index == NONE)
		return FALSE;
	definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	if (definition->weapon.interface_definition.first_person_animations.index == NONE)
		return FALSE;
	graph = animation_graph_definition_get(definition->weapon.interface_definition.first_person_animations.index);
	if (graph->first_person_weapon_animations.count < 1)
		return FALSE;
	set = TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations, 0, struct spec_first_person_animations);
	if (_first_person_weapon_animation_melee >= set->animations.count)
		return FALSE;
	index = animation_graph_animation_index_get(&set->animations)[_first_person_weapon_animation_melee].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return FALSE;
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);
	*frames = animation->frame_count;
	*key = animation->private_key_frame_index;
	*end = animation->private_second_key_frame_index;
	return *frames > 0;
}

/* (h2_spec_play_melee_strike) a player's next strike may begin at his
strike's end frame, or with none once it is over, and not before half a
second after its blow (Kirk's Halo 2 decompilation, the melee action and
the player's input: a new melee is taken once the one under way has passed
its end frame, and a player's blow keeps his melee button idle for half a
second). This engine let him strike again after three quarters of the
animation, whatever its frames: the shotgun's 32 frame strike again after
24 ticks where Halo 2 has 18, the rocket launcher's 35 after 27 where it
has 35. Longer than this engine's: the countdown made as long (*ticks,
*attack_tick moved with it). HALO_H2_MELEE_READY_OLD=1: as before */
static void spec_melee_ready_start(long biped_index, struct unit_datum const *unit, long weapon_index, char *ticks, char *attack_tick)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	short frames, key, end, ready;

	if (slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS)
		return;
	spec_melee_ready[slot].unit = NONE;
	if (HALO_ENV_ONCE("HALO_H2_MELEE_READY_OLD") || !spec_melee_frames(weapon_index, &frames, &key, &end))
		return;
	ready = end >= 0 && end < frames ? end : frames;
	if (key >= 0 && ready < key + TICKS_PER_SECOND / 2)
		ready = (short)(key + TICKS_PER_SECOND / 2);
	if (ready > 120)
		return;
	if (ready > *ticks)
	{
		*attack_tick = (char)(*attack_tick + (ready - *ticks));
		*ticks = (char)ready;
	}
	spec_melee_ready[slot].unit = biped_index;
	spec_melee_ready[slot].tick = (long)game_time_get();
	spec_melee_ready[slot].ready = ready;
	if (sw.log)
		platform_log("h2 spec play %ld: melee ready again in %d (frames %d, blow %d, end %d)", (long)game_time_get(), (int)ready, (int)frames,
			(int)key, (int)end);
}

/* (bipeds.c, a player's melee under way) TRUE: his melee pressed again
past his strike's ready point - a new strike begins now, the old one's
blow long landed */
boolean h2_spec_play_melee_ready(long biped_index)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot, weapon_index;

	if (!biped || biped->unit.player_index == NONE || !spec_level() ||
		!TEST_FLAG(biped->unit.control_flags, _unit_control_use_equipment_bit) || biped->unit.current_zoom_level != NONE)
	{
		return FALSE;
	}
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(biped->unit.player_index);
	if (slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS || spec_melee_ready[slot].unit != biped_index ||
		(long)game_time_get() - spec_melee_ready[slot].tick < spec_melee_ready[slot].ready ||
		biped->biped.player_melee_ticks > biped->biped.player_melee_attack_tick)
	{
		return FALSE;
	}
	weapon_index = unit_inventory_get_weapon(biped_index, biped->unit.current_weapon_index);
	return !weapon_prevents_melee_attack(weapon_index);
}

/* (bipeds.c, a player's melee starting - the action update): its damage in update action + k1. This engine
strikes when its ticks counted down (from TICKS, once a tick from the next update) reach the attack tick:
damage at action + TICKS - ATTACK + 1 */
static void spec_melee_strike(long biped_index, long weapon_index, char *ticks, char *attack_tick)
{
	struct unit_datum *unit;
	boolean second = FALSE;
	short k1;

	/* (a Halo 3 level's energy sword and gravity hammer lunge as Halo 2's sword does - h2_sword.c; the melee rules
	below this block are Halo 2's alone) */
	if (!spec_level())
	{
		/* (and any other weapon's strike goes at the enemy in its reach, Halo 3's own rule: spec_h3_melee) */
		if (h3_level_direct_loaded() && (unit = unit_try_and_get(biped_index)) != NULL && unit->unit.player_index != NONE &&
			!h2_sword_melee_start(biped_index, weapon_index, ticks, attack_tick) && spec_h3_melee() && sw.lunge)
		{
			spec_lunge_start(biped_index);
		}
		return;
	}
	if (!(unit = unit_try_and_get(biped_index)) || unit->unit.player_index == NONE)
		return;
	if (sw.log)
		platform_log("h2 spec play %ld: melee starts: %s, %d ticks, the blow at %d", (long)game_time_get(),
			weapon_index != NONE ? spec_short_name(object_get(weapon_index)->definition_index) : "-", (int)*ticks, (int)*attack_tick);
	/* (the energy sword's swing and lunge are its own: h2_sword.c) */
	if (h2_sword_melee_start(biped_index, weapon_index, ticks, attack_tick))
		return;
	/* (MELEE_SPEED: his speed on the ground, his fall, at the press - before any lunge) */
	if (sw.melee_speed)
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);

		if (slot >= 0 && slot < SPEC_MAXIMUM_PLAYERS)
		{
			real_vector3d const *v = &unit->object.translational_velocity;

			spec_melee_press[slot].unit = biped_index;
			spec_melee_press[slot].tick = (long)game_time_get();
			spec_melee_press[slot].ground = sqrtf(v->i * v->i + v->j * v->j) * TICKS_PER_SECOND;
			spec_melee_press[slot].vertical = v->k * TICKS_PER_SECOND;
			spec_melee_press[slot].airborne = spec_biped_airborne(unit);
			spec_melee_press[slot].forward = dot_product3d(v, &unit->object.forward) * TICKS_PER_SECOND;
			spec_melee_press[slot].airborne_ticks = unit->object.type == _object_type_biped ? (short)((struct biped_datum *)unit)->biped.airborne_ticks : 0;
		}
	}
	if (sw.lunge)
		spec_lunge_start(biped_index);
	if (!sw.melee)
		return;
	if (unit->unit.animation.action_animation.index >= 0 && unit->object.animation.animation_graph_index != NONE)
	{
		struct animation_graph *graph = animation_graph_definition_get(unit->object.animation.animation_graph_index);

		if (unit->unit.animation.action_animation.index < graph->animations.count)
			second = strstr(TAG_BLOCK_GET_ELEMENT(&graph->animations, unit->unit.animation.action_animation.index, struct animation)->name,
				"melee_strike_2") != NULL;
	}
	k1 = spec_melee_k1(weapon_index, second);
	/* (MELEE_PYRAMID: the damage frame of the weapon's own first-person strike, from the map's files, where the table
	has another for that strike: the same frame for every weapon in it but the SMG, the table's 3 against its strike's
	6 - a blow that landed before the lunge had carried him to a target more than 1.3 wu away. A second strike with
	its own frame in the table keeps it) */
	if (spec_melee_pyramid_on() && weapon_index != NONE && *ticks - *attack_tick > 1 && *ticks - *attack_tick != k1 &&
		(!second || k1 == spec_melee_k1(weapon_index, FALSE)) &&
		TEST_FLAG(weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.flags, _weapon_h2_melee_bit))
	{
		if (sw.log)
			platform_log("h2 spec play %ld: melee %s: its own strike's damage frame %d, not the table's %d", (long)game_time_get(),
				spec_short_name(object_get(weapon_index)->definition_index), (int)(*ticks - *attack_tick), (int)k1);
		k1 = (short)(*ticks - *attack_tick);
	}
	/* (h2-build8, MELEE_SPEED - answers.md R5-1, every hit: the strike lands 8 updates after the press; the press acts
	the update after the one it is seen in (ACTION), so the action update + 7. h2-build7's k1 gave +6) */
	if (sw.melee_speed && k1 > 0 && weapon_index != NONE && !strcmp(spec_short_name(object_get(weapon_index)->definition_index), "battle_rifle"))
		k1 = 7;   /* (measured for the battle rifle only; the other weapons keep their table) */
	if (k1 <= 0 || *ticks < k1)
		return;
	if (sw.log)
		platform_log("h2 spec play %ld: melee %s strike %d: damage at +%d (was +%d)", (long)game_time_get(),
			weapon_index != NONE ? spec_short_name(object_get(weapon_index)->definition_index) : "-", second ? 2 : 1, (int)k1,
			(int)(*ticks - *attack_tick + 1));
	*attack_tick = (char)(*ticks - k1 + 1);
}

/* (units.c, a player's strike) MELEE_OBJECTS: Halo 2's strike does its damage to whatever object it lands on - a
vehicle, a crate, a weapon on the ground - and gives a vehicle no push of its own; this engine damaged bipeds only and
nudged a vehicle along the aim instead. TRUE on a Halo 2 level */
boolean h3_level_direct_loaded(void);
boolean h2_spec_melee_objects(void)
{
	return spec_level() && sw.melee_objects && !h3_level_direct_loaded();
}

void h2_spec_play_melee_strike(long biped_index, long weapon_index, char *ticks, char *attack_tick)
{
	struct unit_datum *unit;
	long slot;

	spec_melee_strike(biped_index, weapon_index, ticks, attack_tick);
	if (!spec_level() || !(unit = unit_try_and_get(biped_index)) || unit->unit.player_index == NONE)
		return;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	/* (the energy sword's: its own, h2_sword.c) */
	if (weapon_index != NONE &&
		TEST_FLAG(weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.flags, _weapon_melee_lunges_bit))
	{
		if (slot >= 0 && slot < SPEC_MAXIMUM_PLAYERS)
			spec_melee_ready[slot].unit = NONE;
		return;
	}
	spec_melee_ready_start(biped_index, unit, weapon_index, ticks, attack_tick);
}

/* (items/weapons.c, a trigger's projectiles; items/projectiles.c, a projectile's impact) DUAL_PENALTY: Halo 2's
barrel has a second set of error angles, a second minimum and a damage scale for a dual wielded weapon. They count
only while both hands are firing: each shot starts a 0.3 second count on its hand, and a weapon's factor is the OTHER
hand's count over those 0.3 seconds (1 just after the other hand fired, 0 once it has been quiet 0.3 seconds, and
always 0 with one weapon). The error's two bounds and its minimum are read that far toward the dual values (a dual
bound of 0 = the single one), and a projectile's damage is scaled by (1 - factor) + factor x the dual scale. This
engine read none of it: two SMGs were as tight and as strong as one. */
#define SPEC_DUAL_SHOTS 16
#define SPEC_DUAL_TICKS 9
#define SPEC_DUAL_ROUNDS 64
static struct { long weapon_index; long tick; } spec_dual_shots[SPEC_DUAL_SHOTS];
static struct { long projectile_index; real scale; } spec_dual_rounds[SPEC_DUAL_ROUNDS];
static int spec_dual_round_next;
long dual_wield_left_weapon(long unit_index);
struct h2_weapon_fields const *h2_weapon_fields_get(long definition_index);
boolean h3_level_direct_loaded(void);

static boolean spec_dual_on(void)
{
	return spec_level() && sw.dual_penalty && !h3_level_direct_loaded();
}

void h2_spec_dual_fired(long weapon_index)
{
	int i, slot = 0;

	if (!spec_dual_on())
		return;
	for (i = 0; i < SPEC_DUAL_SHOTS; i++)
	{
		if (spec_dual_shots[i].weapon_index == weapon_index)
		{
			slot = i;
			break;
		}
		/* (else the oldest) */
		if (spec_dual_shots[i].tick < spec_dual_shots[slot].tick)
			slot = i;
	}
	spec_dual_shots[slot].weapon_index = weapon_index;
	spec_dual_shots[slot].tick = (long)game_time_get();
}

/* 0..1: how much of the dual values this weapon's shot takes now */
static real spec_dual_factor(long weapon_index, long owner_index)
{
	struct object_datum *owner;
	struct unit_datum *unit;
	long left, other, now = (long)game_time_get();
	int i;

	if (!spec_dual_on() || owner_index == NONE || (owner = object_try_and_get(owner_index)) == NULL ||
		!TEST_FLAG(_object_mask_unit, owner->object.type))
		return 0.0f;
	left = dual_wield_left_weapon(owner_index);
	if (left == NONE)
		return 0.0f;
	unit = (struct unit_datum *)owner;
	other = left;
	if (weapon_index == left)
		other = unit->unit.current_weapon_index >= 0 && unit->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT ?
			unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	if (other == NONE || other == weapon_index)
		return 0.0f;
	for (i = 0; i < SPEC_DUAL_SHOTS; i++)
	{
		if (spec_dual_shots[i].weapon_index == other && spec_dual_shots[i].tick > 0)
		{
			long left_ticks = SPEC_DUAL_TICKS - (now - spec_dual_shots[i].tick);

			/* (a count from an earlier game: none) */
			if (now < spec_dual_shots[i].tick)
				return 0.0f;
			return left_ticks <= 0 ? 0.0f : left_ticks >= SPEC_DUAL_TICKS ? 1.0f : (real)left_ticks / SPEC_DUAL_TICKS;
		}
	}
	return 0.0f;
}

/* (h2_recoil.c h2_spread_update) the weight of a weapon's dual wield spread rates against its single ones: its dual
factor, or with Halo 2's "uses dual wield spread" (weapon flag bit 27) 1 whenever it is one of two in hand.
Halo 2: kirklandsig/halo2-decompiled weapons/weapons.cpp:3683-3688 weapon_tick @0xfdfb0 */
real h2_spec_dual_blend(long weapon_index)
{
	struct h2_weapon_fields const *fields;
	long owner_index;

	if (!spec_dual_on() || !weapon_try_and_get(weapon_index))
		return 0.0f;
	owner_index = weapon_get(weapon_index)->object.parent_object_index;
	if (owner_index == NONE)
		return 0.0f;
	fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index);
	if (fields && TEST_FLAG(fields->h2_flags, 27))
		return dual_wield_left_weapon(owner_index) != NONE ? 1.0f : 0.0f;
	return spec_dual_factor(weapon_index, owner_index);
}

real h2_spec_dual_error(long weapon_index, long owner_index, real fraction, real lower, real upper, real error)
{
	real factor = spec_dual_factor(weapon_index, owner_index);
	struct h2_weapon_fields const *fields;
	real low, high;

	if (factor <= 0.0f || (fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index)) == NULL)
		return error;
	low = fields->dual_error_lower != 0.0f ? fields->dual_error_lower : lower;
	high = fields->dual_error_upper != 0.0f ? fields->dual_error_upper : upper;
	low = low * factor + lower * (1.0f - factor);
	high = high * factor + upper * (1.0f - factor);
	if (sw.log)
		platform_log("h2 spec play %ld: dual: weapon %08lx factor %.2f: error %.2f -> %.2f degrees", (long)game_time_get(),
			(unsigned long)weapon_index, factor, error * 57.29578f, (low + (high - low) * fraction) * 57.29578f);
	return low + (high - low) * fraction;
}

real h2_spec_dual_minimum(long weapon_index, long owner_index, real minimum)
{
	real factor = spec_dual_factor(weapon_index, owner_index);
	struct h2_weapon_fields const *fields;

	if (factor <= 0.0f || (fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index)) == NULL)
		return minimum;
	return fields->dual_error_minimum * factor + minimum * (1.0f - factor);
}

void h2_spec_dual_projectile(long weapon_index, long owner_index, long projectile_index)
{
	real factor = spec_dual_factor(weapon_index, owner_index);
	struct h2_weapon_fields const *fields;
	real scale;

	/* (HALO_H2_VEHICLE_TRIGGER_LOG=1: each round a vehicle's gun fires, h2_vehicle_boost.c's log's) */
	if (HALO_ENV_ONCE("HALO_H2_VEHICLE_TRIGGER_LOG") && owner_index != NONE && object_try_and_get(owner_index) &&
		object_get(owner_index)->object.type == _object_type_vehicle && object_try_and_get(projectile_index))
	{
		platform_log("h2 vehicle triggers %ld: %s fires %s", (long)game_time_get(), tag_get_name(object_get(owner_index)->definition_index),
			tag_get_name(object_get(projectile_index)->definition_index));
	}
	if (factor <= 0.0f || (fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index)) == NULL)
		return;
	/* (the fields' scale is 1 where the tag gives none) */
	scale = (1.0f - factor) + factor * fields->dual_damage_scale;
	if (scale == 1.0f)
		return;
	spec_dual_rounds[spec_dual_round_next].projectile_index = projectile_index;
	spec_dual_rounds[spec_dual_round_next].scale = scale;
	spec_dual_round_next = (spec_dual_round_next + 1) % SPEC_DUAL_ROUNDS;
	if (sw.log)
		platform_log("h2 spec play %ld: dual: weapon %08lx factor %.2f: its round's damage x %.3f", (long)game_time_get(),
			(unsigned long)weapon_index, factor, scale);
}

real h2_spec_dual_projectile_scale(long projectile_index)
{
	int i;

	if (!spec_dual_on())
		return 1.0f;
	for (i = 0; i < SPEC_DUAL_ROUNDS; i++)
		if (spec_dual_rounds[i].projectile_index == projectile_index && spec_dual_rounds[i].scale > 0.0f)
			return spec_dual_rounds[i].scale;
	return 1.0f;
}

/* (bipeds.c, the jump's two tests) LATE_JUMP: Halo 2 counts a biped as in the air only once it has been off the
ground for 0.18 seconds, and a jump puts it there at once: so a player who runs off a ledge can still jump for the
first five updates of the fall, and nobody jumps twice. This engine refused a jump from the first update in the air.
TRUE while a player's biped, on a Halo 2 level, is in those first updates of a fall it did not jump into: the jump
recovery timer is zeroed by a jump and only counts on the ground, so it tells the two apart */
#define SPEC_LATE_JUMP_SECONDS 0.18f
boolean h3_level_direct_loaded(void);
boolean h2_spec_late_jump(long biped_index)
{
	struct biped_datum *biped;

	if (!spec_level() || !sw.late_jump || h3_level_direct_loaded())
		return FALSE;
	biped = biped_get(biped_index);
	return biped->unit.player_index != NONE && biped->object.parent_object_index == NONE &&
		TEST_FLAG(biped->biped.flags, _biped_airborne_bit) && biped->biped.jump_recovery_timer > 5 &&
		biped->biped.airborne_ticks < (long)(SPEC_LATE_JUMP_SECONDS * TICKS_PER_SECOND);
}

/* (units.c, a unit's damage) CAMO_DAMAGE: in Halo 2 a hit takes its damage effect's amount from the unit's active
camouflage only when it did damage to the shield or the body, and the camouflage never goes below a twentieth while
it is on (the same floor a shot leaves). This engine took the amount for any hit and let it reach nothing. TRUE when
the rule was applied here (a Halo 2 level): the caller then leaves the camouflage alone */
boolean h3_level_direct_loaded(void);
boolean h2_spec_camo_damage(long unit_index, real amount, real shield_damage, real body_damage)
{
	struct unit_datum *unit;

	if (!spec_level() || !sw.camo || h3_level_direct_loaded())
		return FALSE;
	if (shield_damage <= 0.0f && body_damage <= 0.0f)
		return TRUE;
	unit = unit_get(unit_index);
	unit->unit.active_camouflage -= amount;
	if (unit->unit.active_camouflage < 0.05f)
		unit->unit.active_camouflage = 0.05f;
	return TRUE;
}

/* ---------- the tick's end: RELOAD, FRAG, and the switch's ready */

/* a weapon's first-person animation of TYPE; NULL without one */
static struct animation *spec_first_person_animation(long weapon_index, short type)
{
	struct weapon_definition *definition;
	struct animation_graph *graph;
	struct spec_first_person_animations { long unused[4]; struct tag_block animations; } *set;
	short index;

	if (weapon_index == NONE)
		return NULL;
	definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	if (definition->weapon.interface_definition.first_person_animations.index == NONE)
		return NULL;
	graph = animation_graph_definition_get(definition->weapon.interface_definition.first_person_animations.index);
	if (graph->first_person_weapon_animations.count < 1)
		return NULL;
	set = TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations, 0, struct spec_first_person_animations);
	if (type < 0 || type >= set->animations.count)
		return NULL;
	index = animation_graph_animation_index_get(&set->animations)[type].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);
}

/* a weapon's first-person animation of TYPE: its frames and its key frame (NONE none); FALSE without one */
static boolean spec_first_person_frames(long weapon_index, short type, short *frames, short *key)
{
	struct animation *animation = spec_first_person_animation(weapon_index, type);

	if (!animation)
		return FALSE;
	*frames = animation->frame_count;
	*key = animation->private_key_frame_index;
	return *frames > 0;
}

/* the weapon's first-person ready's type 4 frame event (h2_weapons.c keeps it in the animation's first unused
rotation word, the frame + 1), 0 none; its frames and key frame */
static short spec_ready_interrupt_frame(long weapon_index, short *frames, short *key)
{
	struct animation *animation = spec_first_person_animation(weapon_index, _first_person_weapon_animation_ready);

	*frames = *key = 0;
	if (!animation)
		return 0;
	*frames = animation->frame_count;
	*key = animation->private_key_frame_index;
	return animation->unused_rotation[0] > 1 && animation->unused_rotation[0] <= animation->frame_count ? (short)(animation->unused_rotation[0] - 1) : 0;
}

/* updates from the reload's start to the rounds in. Halo 2 (Kirk's Halo 2 decompilation, a magazine's
reload) puts the rounds in when its first-person reload animation's key frame is reached - the reload of an
empty magazine's or of a magazine with rounds left's -, at its end where it has none; this engine's count is
one less (the reload's first update seen at its end). The measured counts are what the rule gives: BR 57 (58
frames), SMG 49 (50), magnum 46 (47), sniper 71 (72), brute shot 94 (95), needler 43 (its key frame 44 of 64),
carbine 61 (62 of 69). Kept as measured: the rocket launcher's 102 (its animation's 112 frames, no key frame,
give 111) and the shotgun's first shell, 34 (SHELLS). A weapon whose animation is not found: the table.
HALO_H2_RELOAD_KEY_OLD=1: the table alone, as before (a weapon not in it the engine's own time) */
static short spec_reload_ticks(long weapon_index)
{
	static struct { char const *name; short ticks; } const table[] = {
		{ "battle_rifle", 57 }, { "smg", 49 }, { "magnum", 46 }, { "needler", 43 }, { "covenant_carbine", 61 }, { "carbine", 61 },
		/* (newer measurements, where they differ from the older table: sniper 71 (70),
		brute shot 94 (70), rocket 102 (104). Their own switch, RELOAD_FACTORY - =0 gives
		the older 70 / 70 / 104; not hung on MOVE_FACTORY any more) */
		{ "sniper_rifle", 71 }, { "brute_shot", 94 }, { "rocket_launcher", 102 },
		/* (SHELLS: the first shell; the next ones spec_reload_check) */
		{ "shotgun", 34 } };
	static struct { char const *name; short ticks; } const older[] = {
		{ "sniper_rifle", 70 }, { "brute_shot", 70 }, { "rocket_launcher", 104 } };
	struct weapon_datum *weapon = weapon_get(weapon_index);
	char const *name = spec_short_name(weapon->definition_index);
	short frames, key;
	int k;

	if (!sw.reload_factory)
	{
		for (k = 0; k < (int)(sizeof(older) / sizeof(older[0])); k++)
		{
			if (!strcmp(name, older[k].name))
				return older[k].ticks;
		}
	}
	if (!HALO_ENV_ONCE("HALO_H2_RELOAD_KEY_OLD") && strcmp(name, "rocket_launcher") && strcmp(name, "shotgun") &&
		spec_first_person_frames(weapon_index, weapon->weapon.magazines[0].rounds_loaded > 0 ?
			_first_person_weapon_animation_reload_while_full : _first_person_weapon_animation_reload_while_empty, &frames, &key))
	{
		short at = key > 0 && key < frames ? key : frames;

		if (sw.log)
			platform_log("h2 spec play %ld: %s reload: its animation's %s %d of %d frames -> rounds in at +%d", (long)game_time_get(), name,
				key > 0 && key < frames ? "key frame" : "end", (int)at, (int)frames, (int)(at - 1));
		if (at > 1)
			return (short)(at - 1);
	}
	for (k = 0; k < (int)(sizeof(table) / sizeof(table[0])); k++)
	{
		if (!strcmp(name, table[k].name))
			return table[k].ticks;
	}
	return 0;
}

static struct
{
	long unit;
	char throw_state;
	long throw_tick;            /* the throw's first update (the action update) */
	long grenade;
	long last_tick;             /* (the last tick end it ran for this player - a gap, a revert: reset) */
	unsigned long generation;
	short ready_weapon;         /* the slot whose ready was set */
	boolean reloading[MAXIMUM_WEAPONS_PER_UNIT];
	short shells[MAXIMUM_WEAPONS_PER_UNIT];     /* (SHELLS: the rounds loaded when the shell's reload was timed) */
	short loaded[MAXIMUM_WEAPONS_PER_UNIT];     /* (the rocket's auto reload: the rounds loaded last tick end) */
	long fired[MAXIMUM_WEAPONS_PER_UNIT];       /* (... and the last tick end a round left) */
	boolean grenade_done;
	long impact_tick;           /* (h2-build5, AN-G pass 4: the frag's first contact; NONE none yet) */
	long logged_end;            /* (the log's: the update the frag was last said to go off at) */
	real_vector3d grenade_velocity;
	boolean have_velocity;
} te[SPEC_MAXIMUM_PLAYERS];

static void spec_reload_check(long slot, short k, long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	struct weapon_magazine *magazine;
	short ticks, counted, loaded_before;

	if (!weapon)
	{
		te[slot].reloading[k] = FALSE;
		te[slot].fired[k] = 0;
		te[slot].loaded[k] = -1;
		return;
	}
	magazine = &weapon->weapon.magazines[0];
	/* (the last tick end a round left the magazine: the rocket's automatic reload below) */
	loaded_before = te[slot].loaded[k];
	if (loaded_before > magazine->rounds_loaded && magazine->state != _magazine_reloading)
		te[slot].fired[k] = (long)game_time_get();
	te[slot].loaded[k] = magazine->rounds_loaded;
	if (magazine->state != _magazine_reloading)
	{
		te[slot].reloading[k] = FALSE;
		return;
	}
	if (te[slot].reloading[k])
	{
		/* SHELLS: the shotgun loads shell by shell, the first 34
		updates after the press, then one every 16 - this engine starts the next shell's reload in the update the last
		went in (weapons.c), so a reload that runs on with one more round loaded is the next shell's: 16 from now */
		if (sw.shells && sw.reload && magazine->rounds_loaded > te[slot].shells[k] && !strcmp(spec_short_name(weapon->definition_index), "shotgun"))
		{
			if (sw.log)
				platform_log("h2 spec play %ld: shotgun shell %d in, the next (timer %d) -> at +16", (long)game_time_get(),
					(int)magazine->rounds_loaded, (int)magazine->state_timer);
			/* (16 under every switch. The newer "34 per shell" measurement timed one shell only - its
			reload came after a single shot - so it is the first shell; 16 for each shell after it stands) */
			magazine->state_timer = (short)(16 + 1);
			magazine->original_time = magazine->state_timer;
			te[slot].shells[k] = magazine->rounds_loaded;
		}
		return;
	}
	te[slot].shells[k] = magazine->rounds_loaded;
	/* (the reload's first update, seen at its end: this engine's rounds go in the update the timer seen now
	minus 1 later - measured, BR 57 -> +56, SMG 49 -> +48 - so the timer now is the measured count + 1) */
	te[slot].reloading[k] = TRUE;
	ticks = spec_reload_ticks(weapon_index);
	if (!sw.shells && !strcmp(spec_short_name(weapon->definition_index), "shotgun"))
		ticks = 0;
	counted = (short)(magazine->original_time - magazine->state_timer);
	/* (RELOAD: the rocket launcher's automatic reload starts 8 updates after the last rocket in the
	original game, this engine's the update after it (measured: last rocket 122, reload 123): its rounds
	go in 104 updates after the original's start, so the wait is added to the time; SHELLS=0 leaves it as before) */
	if (ticks > 0 && !strcmp(spec_short_name(weapon->definition_index), "rocket_launcher") && sw.shells && magazine->rounds_loaded == 0 &&
		te[slot].fired[k] != 0)
	{
		long start = (long)game_time_get() - counted, wanted = te[slot].fired[k] + 8;

		if (wanted > start && wanted - start <= 8)
		{
			if (sw.log)
				platform_log("h2 spec play %ld: rocket launcher: automatic reload from %ld, the spec's from %ld (last rocket %ld)", (long)game_time_get(),
					start, wanted, te[slot].fired[k]);
			ticks = (short)(ticks + (wanted - start));
		}
	}
	if (ticks > 0)
	{
		if (sw.log)
			platform_log("h2 spec play %ld: %s reload %d (timer %d) -> rounds in at +%d", (long)game_time_get(),
				spec_short_name(weapon->definition_index), (int)magazine->original_time, (int)magazine->state_timer, (int)ticks);
		magazine->state_timer = (short)(ticks + 1);
		magazine->original_time = (short)(ticks + 1 + counted);
	}
}

/* (spec_frag_check) the frag's two waits, in updates, from its projectile:
its arming time from the throw's action update (the spec's + 46 is the Xbox
maps' 1.5 s: 45 updates, gone the one after) and its timer from its first
contact (the spec's + 15 is both maps' 0.5 s). MCC's frag arms in 1.3 s, so
there it goes 6 updates sooner than on the Xbox maps. A projectile without
the values: the spec's numbers */
static void spec_frag_fuse(long definition_index, long *arming, long *timer)
{
	struct projectile_definition const *definition = definition_index != NONE ? projectile_definition_get(definition_index) : NULL;

	*arming = 46;
	*timer = 15;
	if (!definition)
		return;
	if (definition->projectile.arming_time > 0.0f && definition->projectile.arming_time < 10.0f)
		*arming = 1 + (long)floorf(definition->projectile.arming_time * (real)TICKS_PER_SECOND + 0.5f);
	if (definition->projectile.timer_lower_bound > 0.0f && definition->projectile.timer_lower_bound < 10.0f)
		*timer = (long)floorf(definition->projectile.timer_lower_bound * (real)TICKS_PER_SECOND + 0.5f);
}

static void spec_frag_check(long slot, struct unit_datum *unit, long tick)
{
	struct projectile_datum *grenade;

	if (unit->unit.grenade_throw_state && !te[slot].throw_state)
		te[slot].throw_tick = tick;
	te[slot].throw_state = unit->unit.grenade_throw_state;
	if (unit->unit.grenade_object_index != NONE && unit->unit.grenade_object_index != te[slot].grenade)
	{
		te[slot].grenade = unit->unit.grenade_object_index;
		te[slot].grenade_done = FALSE;
		te[slot].impact_tick = NONE;
		te[slot].have_velocity = FALSE;
	}
	if (te[slot].grenade == NONE || te[slot].grenade_done)
		return;
	grenade = (struct projectile_datum *)object_try_and_get(te[slot].grenade);
	if (!grenade || grenade->object.type != _object_type_projectile || !strstr(spec_short_name(grenade->definition_index), "frag") ||
		grenade->projectile.arming_time_delta <= 0.0f || te[slot].throw_tick == NONE)
	{
		te[slot].grenade_done = TRUE;
		return;
	}
	/* (it explodes at the later of the throw's action update + 46 and its first
	contact + 15 (n 9; an earlier "+51" was a grenade that landed at +36). From its release - out of the hand - each
	update its arming is set to end then; calibrated in this engine: it is gone the update after its arming ends. The
	first contact is read from its velocity: the update it changes by more than a third of itself - a bounce or a
	stop -, gravity alone changes it far less) */
	if (grenade->object.parent_object_index != NONE)
		return;
	{
		real_vector3d const *v = &grenade->object.translational_velocity;
		long end, arming, timer;

		if (te[slot].have_velocity && te[slot].impact_tick == NONE)
		{
			real_vector3d const *w = &te[slot].grenade_velocity;
			real dx = v->i - w->i, dy = v->j - w->j, dz = v->k - w->k;
			real before = w->i * w->i + w->j * w->j + w->k * w->k;

			if (before > 0.0f && dx * dx + dy * dy + dz * dz > before / 9.0f)
			{
				te[slot].impact_tick = tick;
				if (sw.log)
					platform_log("h2 spec play %ld: frag %lx first contact (throw %ld)", tick, (unsigned long)te[slot].grenade, te[slot].throw_tick);
			}
		}
		te[slot].grenade_velocity = *v;
		te[slot].have_velocity = TRUE;
		spec_frag_fuse(grenade->definition_index, &arming, &timer);
		end = te[slot].throw_tick + arming;
		if (te[slot].impact_tick != NONE && te[slot].impact_tick + timer > end)
			end = te[slot].impact_tick + timer;
		if (sw.log && end != te[slot].logged_end)
		{
			te[slot].logged_end = end;
			platform_log("h2 spec play %ld: frag %lx goes off at %ld (throw %ld + %ld, contact %ld + %ld)", tick, (unsigned long)te[slot].grenade,
				end, te[slot].throw_tick, arming, te[slot].impact_tick, timer);
		}
		if (end - tick > 1 && grenade->projectile.arming_time < 1.0f)
		{
			real delta = (1.0f - grenade->projectile.arming_time) / (real)(end - tick);

			if (sw.log && (delta < grenade->projectile.arming_time_delta - 0.0001f || delta > grenade->projectile.arming_time_delta + 0.0001f))
				platform_log("h2 spec play %ld: frag %lx armed at %ld (throw %ld, contact %ld)", tick, (unsigned long)te[slot].grenade, end,
					te[slot].throw_tick, te[slot].impact_tick);
			grenade->projectile.arming_time_delta = delta;
		}
	}
}

void h2_spec_play_tick_end(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long tick = (long)game_time_get();

	h2_spec_probe_tick_end();
	if (!spec_level())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		short k;

		if (!unit || slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS)
			continue;
		if (te[slot].unit != player->unit_index || te[slot].generation != spec_generation() || te[slot].last_tick != tick - 1)
		{
			memset(&te[slot], 0, sizeof(te[slot]));
			te[slot].unit = player->unit_index;
			te[slot].throw_tick = NONE;
			te[slot].grenade = NONE;
			te[slot].ready_weapon = NONE;
			te[slot].generation = spec_generation();
			/* (a reload already running - a revert's restored state - is not timed again) */
			for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
			{
				struct weapon_datum *weapon = unit->unit.weapon_object_indices[k] != NONE ? weapon_try_and_get(unit->unit.weapon_object_indices[k]) : NULL;

				te[slot].reloading[k] = weapon && weapon->weapon.magazines[0].state == _magazine_reloading;
			}
		}
		te[slot].last_tick = tick;
		if (sw.reload)
		{
			for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
				spec_reload_check(slot, k, unit->unit.weapon_object_indices[k]);
		}
		if (sw.frag)
			spec_frag_check(slot, unit, tick);
		/* SWITCH: the new weapon's ready shown 20 updates (19 frames + the first, as measured; this
		engine's is the 19 frames): one update more, the update it is put in hand */
		if (sw.swap && unit->unit.current_weapon_index != te[slot].ready_weapon)
		{
			short slot_now = unit->unit.current_weapon_index;
			long weapon_index = slot_now >= 0 && slot_now < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot_now] : NONE;
			struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

			if (weapon && te[slot].ready_weapon != NONE && unit->object.parent_object_index == NONE && weapon->weapon.state_timer > 0 &&
				weapon->weapon.state_timer < 40)
			{
				short frames, key, interrupt = spec_ready_interrupt_frame(weapon_index, &frames, &key);

				/* (READY_INTERRUPT: Halo 2 lets the weapon fire from its first-person ready's type 4 frame event -
				15 of the Spartan's 19 to 20 -, the animation playing on; at its end without one - Kirk's Halo 2
				decompilation, a weapon readied. The tag's ready time, @13C, is read by nothing there.
				HALO_H2_READY_INTERRUPT_OLD=1: the whole animation, as before) */
				if (interrupt > 0 && interrupt < weapon->weapon.state_timer && !HALO_ENV_ONCE("HALO_H2_READY_INTERRUPT_OLD"))
				{
					if (sw.log)
						platform_log("h2 spec play %ld: %s ready: its animation's type 4 frame %d of %d", tick, spec_short_name(weapon->definition_index),
							(int)interrupt, (int)frames);
					weapon->weapon.state_timer = interrupt;
				}
				weapon->weapon.state_timer++;
				if (sw.log)
					platform_log("h2 spec play %ld: %s ready to %d", tick, spec_short_name(weapon->definition_index), (int)weapon->weapon.state_timer);
			}
			te[slot].ready_weapon = slot_now;
		}
	}
}

/* (h3_spec_rules.c, each tick of a Halo 3 level, before the objects move) its strikes' ways to their targets */
void h3_spec_melee_lunge_update(void)
{
	if (spec_h3_melee() && sw.lunge)
		spec_lunge_update();
}

/* (h2_sword.c, a player's blow on a Halo 3 level that met no object) Halo 3 strikes the one the strike went at, not
what a ray from the head meets: the target of this strike's lunge, while he lives and is still in the strike's reach
from the striker's aim. NONE: none */
long h3_spec_melee_blow_target(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct object_datum *target;
	long slot;
	real gap, yaw, pitch;

	if (!spec_h3_melee() || !unit || unit->unit.player_index == NONE)
		return NONE;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	if (slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS || spec_lunge[slot].unit != unit_index || !spec_lunge[slot].eased ||
		(long)game_time_get() < spec_lunge[slot].tick || (long)game_time_get() > spec_lunge[slot].tick + 15 ||
		!(target = object_try_and_get(spec_lunge[slot].target)) || TEST_FLAG(target->object.damage_flags, _object_dead_bit))
	{
		return NONE;
	}
	spec_melee_measure(unit_index, unit, spec_lunge[slot].target, &gap, &yaw, &pitch);
	return h3_spec_melee_reachable(gap, yaw, pitch) ? spec_lunge[slot].target : NONE;
}

/* (h2_scripts.c, each tick of a Halo 2 level, with the scripts: before the objects move) */
void h2_spec_play_update(void)
{
	h2_spec_probe_update();
	h2_sword_update();
	if (spec_level() && sw.lunge)
		spec_lunge_update();
	if (spec_level() && sw.flips && !sw.flip_rules)
		spec_flips_update();
}
