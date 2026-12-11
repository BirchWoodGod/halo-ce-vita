/*
H2_SPEC_PLAY.C

port: Halo 2 mode, the clean-room builder round "anim + vehicles" (h2-build4):
the player's movement, actions, weapons, deaths and the vehicles as the
written Halo 2 behaviour specs give them ("spec h2/animation.md",
"spec h2/animation-graphs.md", "spec h2/vehicles.md"). On a Halo 2 level
only. Every rule has its own switch (HALO_H2_SPEC_<NAME>=0 turns it off,
=1 on); HALO_H2_SPEC_PLAY=0 turns all of them off (this engine's behaviour
before the round). The table of rules, code and evidence:
work/h2-build4/impl.md (local).

Rules here:
- MOVE: the left stick's dead zone 25 %, then linear (spec h2/animation.md
  AN-1: speed = 2.25 x (s - 0.25) / 0.75); strafe 1.71 wu/s with a 0.27 a
  tick ramp (AN-1c); forward 2.25 / back 2.00 / crouch 0.90 and the 0.32
  ramp are Halo 2's own globals already (h2_biped.c).
- ACTION: a press acts in the update after the one it is first seen in
  (AN-0 timing convention): fire, melee, grenade, reload, a seated rider's
  exit (the action button) and the weapon switch are given to the unit one
  update late. Movement, crouch and jump are not delayed. Entering a seat is
  not delayed (spec h2/vehicles.md V-5: seated in the update after the
  request).
- SWITCH: the new weapon is in hand 3 updates after the press plus the old
  weapon's put_away (4 frames; 5 for the pistol, missile and support
  classes and the plasma rifle - spec h2/animation.md AN-W1,
  animation-graphs.md), its ready 20 updates after that (AN-W: press ->
  ready done 27, 28 from a pistol).
- RELOAD: rounds go in when the weapon's reload time ends, counted from the
  reload's start (AN-R table 2.2): BR 57, SMG 49, magnum 46, needler 43,
  carbine 61, sniper 70, brute shot 70, rocket launcher 104.
- FRAG: a player's frag grenade explodes 51 updates after the throw's
  action update when it lands early (AN-G, n = 14 on flat ground).
- BOOST_LT: a driver's left trigger is the boost of a vehicle that has one
  (spec h2/vehicles.md V-3 "LT held"): given to the vehicle as its crouch,
  the boost control (h2_vehicle_boost.c).
*/

#include "cseries.h"
#include "h2_spec_play.h"

#include "game/game.h"
#include "game/players.h"
#include "items/projectiles.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_control_data.h"
#include "units/unit_definitions.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "math/real_math.h"
#include "h2_level_fast.h"
#include "models/model_animation_definitions.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
void h2_spec_probe_update(void);
void h2_spec_probe_tick_end(void);
boolean h2_vehicle_boost_capable(long vehicle_index);

enum
{
	SPEC_MAXIMUM_PLAYERS = 16,
	/* (the delayed bits: the action button, CE's melee bit 7, reload, primary and secondary triggers, grenade,
	the keyboard's action key - UNIT_CONTROL_PORT_ACTION_ONLY_BIT) */
	SPEC_DELAYED_FLAGS = FLAG(_unit_control_action_bit) | FLAG(7) | FLAG(_unit_control_weapon_reload_bit) |
		FLAG(_unit_control_weapon_primary_trigger_bit) | FLAG(_unit_control_weapon_secondary_trigger_bit) |
		FLAG(_unit_control_throw_grenade_bit) | FLAG(15),
	SPEC_SWITCH_START = 3,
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
	int move, action, swap, reload, frag, boost_lt, melee, boost, riders, caps, deaths, log;
} sw;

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
	sw.deaths = spec_switch("DEATHS", 1);
	sw.log = getenv("HALO_H2_SPEC_PLAY_LOG") && atoi(getenv("HALO_H2_SPEC_PLAY_LOG"));
	platform_log("h2 spec play: move %d action %d switch %d reload %d frag %d boost_lt %d melee %d boost %d riders %d caps %d deaths %d",
		sw.move, sw.action, sw.swap, sw.reload, sw.frag, sw.boost_lt, sw.melee, sw.boost, sw.riders, sw.caps, sw.deaths);
}

static boolean spec_level(void)
{
	spec_switches();
	return h2_player_physics_level_fast();
}

/* ---------- names */

static char const *spec_short_name(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "";
}

/* ---------- MOVE (spec h2/animation.md AN-1) */

/* (input_xbox.c) the left stick's dead range on a Halo 2 level: 25 % of the
stick (8192 of 32767), the rest linear - this engine's 9000 elsewhere */
short h2_spec_left_stick_dead_range(short fallback)
{
	if (!h2_player_physics_level_fast())
		return fallback;
	spec_switches();
	return sw.move ? (short)8192 : fallback;
}

/* (bipeds.c, a player's biped's movement) strafe 1.71 standing (Halo 2's
globals say 2.0; measured 1.71, spec h2/animation.md AN-1c), its ramp 0.27
a tick where the forward ramp is 0.32: the standing sideways part scaled
1.71 / run_sideways, the acceleration by the throttle's share of it */
void h2_spec_player_move(long biped_index, real crouch, real run_sideways_speed, real *sideways_speed, real *acceleration)
{
	struct unit_datum *unit;
	real uncrouch = 1.0f - crouch, ratio, i, j;

	if (!spec_level() || !sw.move || run_sideways_speed <= 0.0f)
		return;
	unit = unit_try_and_get(biped_index);
	if (!unit || unit->unit.player_index == NONE)
		return;
	ratio = 1.71f / run_sideways_speed;
	if (ratio >= 1.0f)
		return;
	*sideways_speed -= run_sideways_speed * uncrouch * (1.0f - ratio);
	i = unit->unit.throttle.i < 0.0f ? -unit->unit.throttle.i : unit->unit.throttle.i;
	j = unit->unit.throttle.j < 0.0f ? -unit->unit.throttle.j : unit->unit.throttle.j;
	if (i + j > 0.0f)
		*acceleration *= 1.0f - uncrouch * (1.0f - ratio) * j / (i + j);
}

/* ---------- BOOST (spec h2/vehicles.md V-3) */

/* (units.c, each unit's update, before its controls are used) Halo 2's boost (h2_vehicle_boost.c: the rise,
peak, fall and dead time of a vehicle that has one, its sound, and the Banshee's hatch / the Warthog's brake
lights its update also runs) - written for Project Ark's units.c and never called in this engine before:
held, the driver's crouch (BOOST_LT: his left trigger) and the stick forward */
void h2_spec_vehicle_unit_update(long unit_index)
{
	void h2_vehicle_boost_update(long unit_index);

	if (!spec_level() || !sw.boost)
		return;
	h2_vehicle_boost_update(unit_index);
}

/* ---------- RIDERS (spec h2/vehicles.md V-6) */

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

/* ---------- DEATHS (spec h2/animation.md AN-H4, AN-H2) */

static struct { long unit; long tick; boolean area; } spec_death_cause;

/* (units.c, a unit's damage, before its ping or death animation is chosen) */
void h2_spec_death_cause(long unit_index, boolean lethal, boolean area)
{
	if (!lethal)
		return;
	if (sw.log)
		platform_log("h2 spec play %ld: %lx lethal damage (area %d)", (long)game_time_get(), (unsigned long)unit_index, (int)area);
	spec_death_cause.unit = unit_index;
	spec_death_cause.tick = (long)game_time_get();
	spec_death_cause.area = area;
}

/* (units.c, a biped killed) whether it dies "airborne" - airborne_dead, then landing_dead when it lands: on a
Halo 2 level a kill by a blast always is (the body thrown: AN-H4, ~20 seen), a death in the air is (AN-H2 - the
biped airborne three updates, as bipeds.c's dying rule counts it), and any other kill plays the s_kill / h_kill of
the hit's direction (AN-H4: Grunt s_kill:right:gut, Elite s_kill:back:gut) - this engine's airborne flag alone, set
by a bullet's push for an update, had every kill in the air */
boolean h2_spec_death_airborne(long unit_index, boolean airborne)
{
	struct object_datum *object;

	if (!spec_level() || !sw.deaths || !(object = object_try_and_get(unit_index)) || object->object.type != _object_type_biped)
		return airborne;
	if (spec_death_cause.unit == unit_index && spec_death_cause.tick == (long)game_time_get() && spec_death_cause.area)
		return TRUE;
	return airborne && ((struct biped_datum *)object)->biped.airborne_ticks >= 3;
}

/* (units.c, a death's or hard ping's animation looked up by kind, direction and body part) spec h2/animation.md
AN-H1: a cell the graph does not have falls back to the gut (part 0) of the same direction; this engine had none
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
	/* (the gut of the same direction - the spec's rule -; INFERRED beyond it, for a graph that has not that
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

/* ---------- VEHICLE CAPS (spec h2/vehicles.md V-1, V-3, V-4) */

/* the measured caps a player's driving holds (wu/s along the vehicle's forward, deg/s): forward, reverse,
boosted forward (0: none), yaw rate; the Warthog has none (V-2: wheel physics, not capped) */
static struct spec_vehicle_cap { char const *name; real forward, reverse, boosted, yaw; } const spec_vehicle_caps[] = {
	{ "ghost", 5.2f, 2.51f, 0.0f, 167.0f },       /* V-1 5.0-5.2 steady, reverse 2.51; V-3 boost not capped (8.1-9.9); V-4 167 */
	{ "banshee", 4.50f, 0.0f, 11.24f, 142.0f },   /* V-1 4.50, no reverse; V-3 11.24; V-4 142 */
	{ "spectre", 4.51f, 2.00f, 0.0f, 157.0f },    /* V-1 4.51 / 2.00; V-4 157 */
	{ "wraith", 3.70f, 2.30f, 0.0f, 181.0f },     /* V-1 3.70 / 2.30; V-4 181 (V-3's dash not built) */
	{ "scorpion", 2.63f, 2.62f, 0.0f, 77.0f },    /* V-1e 2.4-2.6 (highest 0.5 s 2.63), reverse 2.62; V-4 77 */
};

/* (h2_vehicle_physics.c, a Halo 2 vehicle's force model update, its velocities set for the update's move) */
void h2_spec_vehicle_cap(long vehicle_index)
{
	real h2_vehicle_boost_value(long vehicle_index);
	struct unit_datum *vehicle, *driver;
	struct spec_vehicle_cap const *cap = NULL;
	char const *name;
	real forward, limit, rate, yaw_limit, boost;
	int k;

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
	if (!cap)
		return;
	/* (only ever slowed to the cap: a driver below it - easing, uphill - is left alone) */
	forward = dot_product3d(&vehicle->object.translational_velocity, &vehicle->object.forward) * TICKS_PER_SECOND;
	boost = h2_vehicle_boost_value(vehicle_index);
	limit = cap->forward;
	if (boost > 0.0f)
		limit = cap->boosted > 0.0f ? cap->forward + (cap->boosted - cap->forward) * boost : 0.0f;
	if (limit > 0.0f && forward > limit)
	{
		real off = (forward - limit) / TICKS_PER_SECOND;

		vehicle->object.translational_velocity.i -= vehicle->object.forward.i * off;
		vehicle->object.translational_velocity.j -= vehicle->object.forward.j * off;
		vehicle->object.translational_velocity.k -= vehicle->object.forward.k * off;
	}
	else if (cap->reverse > 0.0f && forward < -cap->reverse)
	{
		real off = (-cap->reverse - forward) / TICKS_PER_SECOND;

		vehicle->object.translational_velocity.i += vehicle->object.forward.i * off;
		vehicle->object.translational_velocity.j += vehicle->object.forward.j * off;
		vehicle->object.translational_velocity.k += vehicle->object.forward.k * off;
	}
	/* (the yaw rate the driver steers, upright only - a vehicle spun or tumbled by a blast is not held) */
	yaw_limit = cap->yaw * 0.0174532925f / TICKS_PER_SECOND;
	rate = vehicle->object.angular_velocity.k;
	if (vehicle->object.up.k > 0.5f && (rate > yaw_limit || rate < -yaw_limit))
		vehicle->object.angular_velocity.k = rate > 0.0f ? yaw_limit : -yaw_limit;
}

/* ---------- ACTION and SWITCH (spec h2/animation.md AN-0, AN-W) */

static struct
{
	long unit;
	boolean have;
	unsigned long flags;        /* last update's delayed bits */
	real trigger;
	/* (the switch) */
	short weapon_seen;          /* the desired weapon the player asked for last update */
	short weapon_given;         /* what the unit is told */
	long switch_request;        /* the update the request was first seen (NONE: none) */
	short switch_to;
	short switch_from;          /* the slot in hand when it was asked */
	long switch_current;        /* the update the new weapon is put in hand */
} pa[SPEC_MAXIMUM_PLAYERS];

/* the put_away frames of the weapon class in the unit's hands (animation-graphs.md: rifle 4,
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

/* (players.c, a player's action as the update queue gives it, before anything acts on it - the vehicle's
seat, the pick-up, the reload the action button falls back to) */
void h2_spec_player_action(long player_index, long unit_index, void *player_action)
{
	struct player_action *action = (struct player_action *)player_action;
	struct unit_datum *unit;
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	unsigned long now_flags;
	real now_trigger;

	if (!spec_level() || slot < 0 || slot >= SPEC_MAXIMUM_PLAYERS || !(unit = unit_try_and_get(unit_index)))
		return;
	/* BOOST_LT (spec h2/vehicles.md V-3): a driver's left trigger - his grenade - is the vehicle's boost, its crouch */
	if (sw.boost_lt && unit->object.parent_object_index != NONE && TEST_FLAG(action->control_flags, _unit_control_throw_grenade_bit))
	{
		struct unit_datum *vehicle = unit_try_and_get(unit->object.parent_object_index);

		if (vehicle && vehicle->unit.driver_object_index == unit_index && h2_vehicle_boost_capable(unit->object.parent_object_index))
			action->control_flags |= FLAG(_unit_control_crouch_modifier_bit);
	}
	if (pa[slot].unit != unit_index || !pa[slot].have)
	{
		memset(&pa[slot], 0, sizeof(pa[slot]));
		pa[slot].unit = unit_index;
		pa[slot].have = TRUE;
		pa[slot].switch_request = NONE;
		pa[slot].weapon_seen = -2;
	}
	/* ACTION: this update's presses kept for the next; last update's given now - fire, melee, grenade, reload
	and the action button (a seat entered, a rider's exit, its reload) */
	if (sw.action)
	{
		now_flags = action->control_flags & SPEC_DELAYED_FLAGS;
		now_trigger = action->primary_trigger;
		action->control_flags = (action->control_flags & ~(unsigned long)SPEC_DELAYED_FLAGS) | (pa[slot].flags & SPEC_DELAYED_FLAGS);
		action->primary_trigger = pa[slot].trigger;
		pa[slot].flags = now_flags;
		pa[slot].trigger = now_trigger;
	}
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
						FLAG(7) | FLAG(_unit_control_throw_grenade_bit) | FLAG(_unit_control_weapon_reload_bit));
					control->primary_trigger = 0.0f;
				}
			}
			else
				pa[slot].switch_request = NONE;
		}
	}
}

/* ---------- MELEE (spec h2/animation.md AN-M, AN-M1) */

/* the strike's k1 (its damage frame) by weapon and strike (melee_strike_1 / _2, chosen at random: spec
h2/animation-graphs.md, the Spartan's stances); measured (AN-M): BR 5, magnum 5, plasma pistol 5, needler 5,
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

/* (bipeds.c, a player's melee starting - the action update): its damage in update action + k1. This engine
strikes when its ticks counted down (from TICKS, once a tick from the next update) reach the attack tick:
damage at action + TICKS - ATTACK + 1 */
void h2_spec_play_melee_strike(long biped_index, long weapon_index, char *ticks, char *attack_tick)
{
	struct unit_datum *unit;
	boolean second = FALSE;
	short k1;

	if (!spec_level() || !sw.melee || !(unit = unit_try_and_get(biped_index)) || unit->unit.player_index == NONE)
		return;
	if (unit->unit.animation.action_animation.index >= 0 && unit->object.animation.animation_graph_index != NONE)
	{
		struct animation_graph *graph = animation_graph_definition_get(unit->object.animation.animation_graph_index);

		if (unit->unit.animation.action_animation.index < graph->animations.count)
			second = strstr(TAG_BLOCK_GET_ELEMENT(&graph->animations, unit->unit.animation.action_animation.index, struct animation)->name,
				"melee_strike_2") != NULL;
	}
	k1 = spec_melee_k1(weapon_index, second);
	if (k1 <= 0 || *ticks < k1)
		return;
	if (sw.log)
		platform_log("h2 spec play %ld: melee %s strike %d: damage at +%d (was +%d)", (long)game_time_get(),
			weapon_index != NONE ? spec_short_name(object_get(weapon_index)->definition_index) : "-", second ? 2 : 1, (int)k1,
			(int)(*ticks - *attack_tick + 1));
	*attack_tick = (char)(*ticks - k1 + 1);
}

/* ---------- the tick's end: RELOAD, FRAG, and the switch's ready */

/* (spec h2/animation.md AN-R, table 2.2) updates from the reload's start to the rounds in */
static short spec_reload_ticks(long definition_index)
{
	static struct { char const *name; short ticks; } const table[] = {
		{ "battle_rifle", 57 }, { "smg", 49 }, { "magnum", 46 }, { "needler", 43 }, { "covenant_carbine", 61 }, { "carbine", 61 },
		{ "sniper_rifle", 70 }, { "brute_shot", 70 }, { "rocket_launcher", 104 } };
	char const *name = spec_short_name(definition_index);
	int k;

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
	short ready_weapon;         /* the slot whose ready was set */
	boolean reloading[MAXIMUM_WEAPONS_PER_UNIT];
	boolean grenade_done;
} te[SPEC_MAXIMUM_PLAYERS];

static void spec_reload_check(long slot, short k, long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	struct weapon_magazine *magazine;
	short ticks, counted;

	if (!weapon)
	{
		te[slot].reloading[k] = FALSE;
		return;
	}
	magazine = &weapon->weapon.magazines[0];
	if (magazine->state != _magazine_reloading)
	{
		te[slot].reloading[k] = FALSE;
		return;
	}
	if (te[slot].reloading[k])
		return;
	/* (the reload's first update, seen at its end: this engine's rounds go in the update the timer seen now
	minus 1 later - measured, BR 57 -> +56, SMG 49 -> +48 - so the timer now is the spec's count + 1) */
	te[slot].reloading[k] = TRUE;
	ticks = spec_reload_ticks(weapon->definition_index);
	counted = (short)(magazine->original_time - magazine->state_timer);
	if (ticks > 0)
	{
		if (sw.log)
			platform_log("h2 spec play %ld: %s reload %d (timer %d) -> rounds in at +%d", (long)game_time_get(),
				spec_short_name(weapon->definition_index), (int)magazine->original_time, (int)magazine->state_timer, (int)ticks);
		magazine->state_timer = (short)(ticks + 1);
		magazine->original_time = (short)(ticks + 1 + counted);
	}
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
	/* (its arming counts from its release - out of the hand -: from then stretched to end at the throw's action
	update + 51, when it goes off if it landed early; calibrated in this engine: it is gone the update after its
	arming ends) */
	if (grenade->object.parent_object_index != NONE)
		return;
	te[slot].grenade_done = TRUE;
	{
		long left = te[slot].throw_tick + 51 - tick;

		if (left > 1)
		{
			grenade->projectile.arming_time = 0.0f;
			grenade->projectile.arming_time_delta = 1.0f / (real)left;
			if (sw.log)
				platform_log("h2 spec play %ld: frag %lx released, armed in %ld (throw %ld)", tick, (unsigned long)te[slot].grenade, left,
					te[slot].throw_tick);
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
		if (te[slot].unit != player->unit_index)
		{
			memset(&te[slot], 0, sizeof(te[slot]));
			te[slot].unit = player->unit_index;
			te[slot].throw_tick = NONE;
			te[slot].grenade = NONE;
			te[slot].ready_weapon = NONE;
		}
		if (sw.reload)
		{
			for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
				spec_reload_check(slot, k, unit->unit.weapon_object_indices[k]);
		}
		if (sw.frag)
			spec_frag_check(slot, unit, tick);
		/* SWITCH: the new weapon's ready shown 20 updates (19 frames + the first, spec h2/animation.md AN-W; this
		engine's is the 19 frames): one update more, the update it is put in hand */
		if (sw.swap && unit->unit.current_weapon_index != te[slot].ready_weapon)
		{
			short slot_now = unit->unit.current_weapon_index;
			long weapon_index = slot_now >= 0 && slot_now < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot_now] : NONE;
			struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

			if (weapon && te[slot].ready_weapon != NONE && unit->object.parent_object_index == NONE && weapon->weapon.state_timer > 0 &&
				weapon->weapon.state_timer < 40)
			{
				weapon->weapon.state_timer++;
				if (sw.log)
					platform_log("h2 spec play %ld: %s ready to %d", tick, spec_short_name(weapon->definition_index), (int)weapon->weapon.state_timer);
			}
			te[slot].ready_weapon = slot_now;
		}
	}
}

/* (h2_scripts.c, each tick of a Halo 2 level, with the scripts: before the objects move) */
void h2_spec_play_update(void)
{
	h2_spec_probe_update();
}
