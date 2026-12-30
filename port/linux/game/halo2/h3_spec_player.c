/*
H3_SPEC_PLAYER.C

port: Halo 3's player weapon timing and aim rules, as measured on the
retail Halo 3 under Xenia and written up as plain rules and numbers.
On a Halo 3 level only; HALO_H3_SPEC_RULES=0 turns them off with
the other measured rules (h3_spec_rules.c).

- the aim climbs while the SMG fires, from its 11th round on, a little more
  each round up to 0.0077 rad (0.44 deg): +0.224 rad after 46 rounds; each
  sniper-rifle shot raises it 0.0092 rad; the climb stays
  (measured);
- after a grenade throw the weapon fires again in update 37 from the press
  (measured; the busy gate 36);
- after a switch (Y) the new weapon's first round comes in update 27 from
  the press - sniper 28, shotgun 30, rocket 33 (measured; the
  switch animation's own timing agrees);
- a melee asked while zoomed leaves the zoom and strikes (not the other
  measured rules' switch: Halo 3's own order, on every Halo 3 level).
*/

#include "cseries.h"

#include "game/game.h"
#include "game/players.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "units/bipeds.h"
#include "tag_files/tag_groups.h"
#include "h3_spec_rules.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
struct player_control *player_control_get(short local_player_index);

enum
{
	SP_MAXIMUM_UNITS = 16,
};

static struct
{
	long unit[SP_MAXIMUM_UNITS];
	long weapon[SP_MAXIMUM_UNITS];
	short rounds[SP_MAXIMUM_UNITS];         /* the held weapon's magazine last tick */
	short run[SP_MAXIMUM_UNITS];            /* rounds in this burst of fire (the SMG's climb) */
	long last_round_tick[SP_MAXIMUM_UNITS];
	long throw_tick[SP_MAXIMUM_UNITS];      /* the first tick of its last throw */
	char throw_state[SP_MAXIMUM_UNITS];
	long switch_tick[SP_MAXIMUM_UNITS];     /* the tick its weapon in hand changed */
	long request_tick[SP_MAXIMUM_UNITS];    /* the tick the unit was first asked for another weapon (the press's action) */
	short desired[SP_MAXIMUM_UNITS];
	short slot[SP_MAXIMUM_UNITS];
	long next;
	short log;                              /* -1 not asked */
} sp = { .log = -1 };

static long sp_find(long unit_index, boolean create)
{
	long i;

	for (i = 0; i < SP_MAXIMUM_UNITS; i++)
	{
		if (sp.unit[i] == unit_index)
			return i;
	}
	if (!create)
		return NONE;
	i = sp.next++ % SP_MAXIMUM_UNITS;
	sp.unit[i] = unit_index;
	sp.weapon[i] = NONE;
	sp.rounds[i] = -1;
	sp.run[i] = 0;
	sp.last_round_tick[i] = NONE;
	sp.throw_tick[i] = NONE;
	sp.throw_state[i] = 0;
	sp.switch_tick[i] = NONE;
	sp.request_tick[i] = NONE;
	sp.desired[i] = -2;
	sp.slot[i] = NONE;
	return i;
}

static boolean sp_weapon_named(long weapon_index, char const *name)
{
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	char const *tag = weapon ? tag_get_name(weapon->definition_index) : NULL;
	char const *slash = tag ? strrchr(tag, '\\') : NULL;

	return slash && !strcmp(slash + 1, name);
}

/* measured: the SMG's climb a round, k rounds past the 10th:
growing from 0.00474 to 0.0077 rad over rounds 11..46 (a line - inferred -
whose sum is the measured +0.224 after 46 rounds), then 0.0077 */
#define SP_SMG_FREE_ROUNDS 10
#define SP_SMG_CLIMB_FIRST 0.00474f
#define SP_SMG_CLIMB_MOST 0.0077f
#define SP_SMG_CLIMB_ROUNDS 36
#define SP_SNIPER_KICK 0.0092f

static real sp_smg_climb(short round)
{
	short k = (short)(round - SP_SMG_FREE_ROUNDS);

	if (k <= 0)
		return 0.0f;
	if (k >= SP_SMG_CLIMB_ROUNDS)
		return SP_SMG_CLIMB_MOST;
	return SP_SMG_CLIMB_FIRST + (SP_SMG_CLIMB_MOST - SP_SMG_CLIMB_FIRST) * (real)(k - 1) / (real)(SP_SMG_CLIMB_ROUNDS - 1);
}

static void sp_climb(long unit_index, real pitch)
{
	short local;

	/* (the local player whose unit this is: his desired pitch, the look's) */
	for (local = 0; local < 4; local++)
	{
		struct player_control *control = player_control_get(local);

		if (control && control->unit_index == unit_index)
		{
			control->desired_angles.pitch += pitch;
			if (control->pitch_maximum > control->pitch_minimum && control->desired_angles.pitch > control->pitch_maximum)
				control->desired_angles.pitch = control->pitch_maximum;
			return;
		}
	}
}

void h3_spec_player_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long tick = (long)game_time_get();

	if (!h3_spec_rules())
		return;
	if (sp.log < 0)
		sp.log = getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG"));
	/* (a new level or a revert - time going back - forgets every
	unit's state: a switch request's tick left in a checkpoint's future cut every battle rifle burst to one round) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = ~0UL;
		static long last_tick = -1;
		long i;

		if (generation != halo_map_generation || tick < last_tick)
		{
			for (i = 0; i < SP_MAXIMUM_UNITS; i++)
			{
				sp.unit[i] = NONE;
				sp.request_tick[i] = NONE;
				sp.switch_tick[i] = NONE;
			}
			sp.next = 0;
		}
		generation = halo_map_generation;
		last_tick = tick;
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = player->unit_index != NONE ? (struct unit_datum *)object_try_and_get(player->unit_index) : NULL;
		short slot;
		long weapon_index, i;
		struct weapon_datum *weapon;
		short rounds = -1;

		if (!unit || !TEST_FLAG(_object_mask_unit, unit->object.type))
			continue;
		i = sp_find(player->unit_index, TRUE);
		{
			/* a lethal fall kills in the air (h3_spec_rules.c) */
			void h3_spec_player_fall_in_air(long biped_index);

			h3_spec_player_fall_in_air(player->unit_index);
		}
		slot = unit->unit.current_weapon_index;
		weapon_index = slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot] : NONE;
		weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
		if (weapon)
			rounds = weapon->weapon.magazines[0].rounds_loaded;
		/* a throw's first tick (the throw's busy gate) */
		if (unit->unit.grenade_throw_state && !sp.throw_state[i])
		{
			sp.throw_tick[i] = tick;
			if (sp.log)
				platform_log("h3 spec: unit %lx throw starts %ld", (unsigned long)player->unit_index, tick);
		}
		sp.throw_state[i] = unit->unit.grenade_throw_state;
		/* the switch asked (the switch delay): the local player's control state's desired
		weapon changed - the press's own tick (the unit follows 1-9 ticks
		later); a remote player's: his unit's */
		{
			short desired = unit->unit.desired_weapon_index, local;

			for (local = 0; local < 4; local++)
			{
				struct player_control *control = player_control_get(local);

				if (control && control->unit_index == player->unit_index)
				{
					desired = control->desired_weapon_index;
					break;
				}
			}
			if (desired != sp.desired[i])
			{
				if (sp.desired[i] != -2)
				{
					sp.request_tick[i] = tick;
					if (sp.log)
						platform_log("h3 spec: unit %lx switch asked %ld", (unsigned long)player->unit_index, tick);
				}
				sp.desired[i] = desired;
			}
		}
		/* the weapon in hand changed (the switch delay) */
		if (weapon_index != sp.weapon[i])
		{
			if (sp.weapon[i] != NONE && weapon_index != NONE)
			{
				sp.switch_tick[i] = tick;
				if (sp.log)
					platform_log("h3 spec: unit %lx weapon changed %ld", (unsigned long)player->unit_index, tick);
			}
			sp.weapon[i] = weapon_index;
			sp.rounds[i] = rounds;
			sp.run[i] = 0;
			continue;
		}
		/* rounds fired since the last tick (the SMG's climb) */
		if (weapon && sp.rounds[i] >= 0 && rounds < sp.rounds[i])
		{
			short fired = (short)(sp.rounds[i] - rounds), k;
			real climb = 0.0f;

			/* (a pause of more than 6 ticks starts a new run) */
			if (sp.last_round_tick[i] == NONE || tick - sp.last_round_tick[i] > 6)
				sp.run[i] = 0;
			for (k = 0; k < fired; k++)
			{
				sp.run[i]++;
				if (sp_weapon_named(weapon_index, "h3_smg"))
					climb += sp_smg_climb(sp.run[i]);
				else if (sp_weapon_named(weapon_index, "h3_sniper_rifle"))
					climb += SP_SNIPER_KICK;
			}
			if (climb > 0.0f)
			{
				sp_climb(player->unit_index, climb);
				if (sp.log)
					platform_log("h3 spec: unit %lx round %d at %ld: aim climbs %.4f", (unsigned long)player->unit_index, (int)sp.run[i],
						tick, climb);
			}
			sp.last_round_tick[i] = tick;
		}
		sp.rounds[i] = rounds;
	}
}

/* measured throw: LT seen in update 0, the
held weapon's first round in update 37 (the throw state's first tick is
update 1: 36 after it). The measured switch (counted from the
tick before update 0): the new weapon's first round 28 after the Y press
(update 27), the sniper 29, the shotgun 31, the rocket launcher 34. This
engine puts the new weapon in hand 1-9 ticks after the press (Halo 3: 10-11
- measured: it waits on the old weapon's state, not on a put-away),
so the gate counts from the switch's request - the tick the local player's
desired weapon changed, the press's (update 0; logged "switch asked") -:
first round at request + ready - 1 = update ready - 1 */
#define SP_THROW_BUSY 36
#define SP_SWITCH_PUT_AWAY 1

static short sp_switch_ready(long weapon_index)
{
	if (sp_weapon_named(weapon_index, "h3_sniper_rifle"))
		return 29;
	if (sp_weapon_named(weapon_index, "h3_shotgun"))
		return 31;
	if (sp_weapon_named(weapon_index, "h3_rocket_launcher"))
		return 34;
	return 28;
}

/* (h3_spec_rules.c: a battle rifle's burst ends when a switch was asked - the press - since its last round) */
boolean h3_spec_player_switch_asked_since(long unit_index, long tick)
{
	long i = sp_find(unit_index, FALSE);

	return i != NONE && sp.request_tick[i] != NONE && sp.request_tick[i] >= tick;
}

/* (h3_spec_rules.c, a trigger about to fire: FALSE while its holder's throw or switch still keeps the weapon busy) */
boolean h3_spec_player_may_fire(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	long tick = (long)game_time_get(), i;

	if (!weapon || weapon->object.parent_object_index == NONE || !h3_spec_rules())
		return TRUE;
	i = sp_find(weapon->object.parent_object_index, FALSE);
	if (i == NONE)
		return TRUE;
	if (sp.throw_tick[i] != NONE && tick >= sp.throw_tick[i] && tick < sp.throw_tick[i] + SP_THROW_BUSY)
		return FALSE;
	/* (with h3_anim.c's switch rule on - the measured switch counted from the Y release - that
	rule times the switch and this gate stands down; the two added up to a switch 3-4 updates slow)
	*/
	{
		boolean h3_anim_switch_owns(void);

		if (h3_anim_switch_owns())
			return TRUE;
	}
	if (sp.switch_tick[i] != NONE && sp.weapon[i] == weapon_index && tick >= sp.switch_tick[i] &&
		tick < (sp.request_tick[i] != NONE && sp.request_tick[i] <= sp.switch_tick[i] ? sp.request_tick[i] : sp.switch_tick[i]) +
			sp_switch_ready(weapon_index) - SP_SWITCH_PUT_AWAY)
	{
		return FALSE;
	}
	return TRUE;
}

/* ---------- a seat's look (player_control.c's player_control_modify_desired_angles) */

boolean h3_level_direct_loaded(void);

/* whether the camera of this unit's seat is a Halo 3 seat's on a Halo 3 level, its camera's flags in *flags.
Halo 3's player_control_modify_desired_angles (player_control.cpp 0x215568) takes the camera's pitch range as it is,
in the world: Halo 1's turned the range, and the level its look settles at, by the vehicle's pitch along the look
(its "tilt"), so a Banshee whose nose was held up by a cliff dragged its pilot's look up with it, the fighter seeking
that look - and climbing the cliff (#4458) */
boolean h3_spec_player_seat_look(long unit_index, short seat_index, unsigned long *flags)
{
	struct object_datum *unit = unit_index != NONE ? object_try_and_get(unit_index) : NULL;
	struct unit_definition *definition;
	struct unit_seat const *seat;
	unsigned long stamp;

	if (!unit || seat_index == NONE || !h3_level_direct_loaded())
		return FALSE;
	definition = (struct unit_definition *)object_definition_get(unit->definition_index);
	if (!definition || seat_index < 0 || seat_index >= definition->unit.seats.count)
		return FALSE;
	seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
	stamp = (unsigned long)seat->unused2[2];
	if ((stamp & 0xFFFF0000UL) != UNIT_SEAT_H3_CAMERA_MAGIC)
		return FALSE;
	if (flags)
		*flags = stamp & 0xFFFFUL;
	return TRUE;
}

/* (the look's auto level while moving) Halo 3 counts the camera unit's speed up to 3 wu/s (0.1 a tick), less any
early mover's under it (none on a multiplayer level): the share of Halo 1's speed it keeps */
real h3_spec_player_level_speed_scale(long unit_index, short seat_index, real speed)
{
	if (!h3_spec_player_seat_look(unit_index, seat_index, NULL) || speed <= 0.1f)
		return 1.0f;
	return 0.1f / speed;
}

/* (after the look's pitch is held to the range) Halo 3, for a seat's camera without flag 0 and with a range, turns
the look into the vehicle's frame and holds its pitch there to the range, then turns it back (player_control.cpp,
the end of player_control_modify_desired_angles). The world's range is the same one as is: a look within both is
left alone */
void h3_spec_player_seat_look_clamp(long unit_index, short seat_index, long player_unit_index, real_euler_angles2d *look)
{
	struct object_datum *unit;
	struct unit_definition *definition;
	struct unit_seat const *seat;
	unsigned long flags = 0;
	real_matrix4x3 basis;
	real_vector3d view, local;
	real_euler_angles2d angles;

	if (!h3_spec_player_seat_look(unit_index, seat_index, &flags) || (flags & 1) || unit_index == player_unit_index)
		return;
	unit = object_get(unit_index);
	definition = (struct unit_definition *)object_definition_get(unit->definition_index);
	seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
	if (seat->camera.pitch_minimum == 0.0f && seat->camera.pitch_maximum == 0.0f)
		return;
	matrix4x3_rotation_from_vectors(&basis, &unit->object.forward, &unit->object.up);
	basis.position = *global_origin3d;
	vector3d_from_euler_angles2d(&view, look);
	matrix4x3_inverse_transform_vector(&basis, &view, &local);
	euler_angles2d_from_vector3d(&angles, &local);
	if (angles.pitch <= seat->camera.pitch_maximum && angles.pitch >= seat->camera.pitch_minimum)
		return;
	angles.pitch = PIN(angles.pitch, seat->camera.pitch_minimum, seat->camera.pitch_maximum);
	vector3d_from_euler_angles2d(&local, &angles);
	matrix4x3_transform_vector(&basis, &local, &view);
	euler_angles2d_from_vector3d(look, &view);
	if (look->yaw < 0.0f)
		look->yaw += 2.0f * (real)_pi;
	look->pitch = PIN(look->pitch, -1.492256522f, 1.492256522f);
}

/* (h2_spec_play.c, a player's action before anything acts on it) A melee asked while zoomed. This engine's strike
is Halo 1's, which is refused while the unit is zoomed: the button did nothing and the scope stayed up. Halo 3 leaves
the zoom and then starts the strike, when the strike can start at all - not during another, nor with a weapon that
has none. So the unit is unzoomed here, and the action's own zoom with it (it would zoom the unit again before the
strike is looked at): the strike starts in this update as from no zoom */
boolean h3_level_direct_loaded(void);

void h3_spec_player_melee_unzoom(long unit_index, void *player_action)
{
	struct player_action *action = (struct player_action *)player_action;
	struct unit_datum *unit;

	if (!h3_level_direct_loaded() || !TEST_FLAG(action->control_flags, _unit_control_use_equipment_bit) ||
		!(unit = unit_try_and_get(unit_index)) || unit->object.type != _object_type_biped ||
		(unit->unit.current_zoom_level == NONE && action->desired_zoom_level == NONE) ||
		((struct biped_datum const *)unit)->biped.player_melee_ticks)
	{
		return;
	}
	if (!weapon_prevents_melee_attack(unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index)))
	{
		unit_unzoom(unit_index);
		action->desired_zoom_level = NONE;
	}
}
