/*
H2_RECOIL.C

port: a Halo 2 weapon's recoil on a Halo 2 level (items/weapons.c's two
HALO2 hooks): the view's climb a shot. The values are the weapon's own
barrel's (h2_weapons.c reads @B0..@C0 into h2_weapon_fields: the climb a
shot at the recoil fraction's 0 and 1, the fraction's rise and fall times,
its curve); the rule follows Halo 2's barrel (Kirk's Halo 2 decompilation,
the barrel fire and the weapon update), restated here:

- each round fired raises the owner's look (a local player's) by
  lower + (upper - lower) x curve(fraction), the fraction as it was before
  this tick's change; the look's pitch limits hold;
- each tick the barrel is firing the fraction rises by a tick of its rise
  time (to 1); a tick it is not, it falls by a tick of its fall time (to 0),
  but only while the barrel's error is above 0.

The MCC maps' SMG: 0 to 0.7 degrees a round, 1.1 s to rise, 0.3 s to fall,
curve 3 (late); the silenced SMG 0 to 0.75, 1.0 s, 0.2 s; every other
weapon of the multiplayer maps none (a turret's 0.5 a round flat). A
weapon without the fields (every Halo CE level's) is not touched.
HALO_H2_RECOIL_OLD=1: none, as before. HALO_H2_RECOIL_LOG=1: a line a
round (the fraction and the climb).
*/

#include "cseries.h"
#include "items/items.h"
#include "items/weapons.h"
#include "math/periodic_functions.h"
#include "objects/objects.h"
#include "units/units.h"
#include "game/game.h"
#include "game/players.h"
#include "items/h2_weapon_fields.h"
#include "h2_level_fast.h"
#include "render_epoch.h" /* HALO_ENV_ONCE */

#include <stdio.h>
#include <stdlib.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

struct player_control *player_control_get(short local_player_index);

/* the fraction of each weapon object's first trigger, by its object slot
(the full index kept, so a slot used again starts at 0) */
#define H2_RECOIL_SLOTS 2048

static struct
{
	long weapon_index;
	real fraction;
} h2_recoil[H2_RECOIL_SLOTS];

static struct h2_weapon_fields const *h2_recoil_fields(long weapon_index, short trigger_index)
{
	struct h2_weapon_fields const *fields;

	if (trigger_index != 0 || !h2_player_physics_level_fast() || HALO_ENV_ONCE("HALO_H2_RECOIL_OLD"))
		return NULL;
	fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index);
	if (!fields || (fields->recoil_lower == 0.0f && fields->recoil_upper == 0.0f))
		return NULL;
	return fields;
}

static real *h2_recoil_fraction(long weapon_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(weapon_index);

	if (slot < 0 || slot >= H2_RECOIL_SLOTS)
		return NULL;
	if (h2_recoil[slot].weapon_index != weapon_index)
	{
		h2_recoil[slot].weapon_index = weapon_index;
		h2_recoil[slot].fraction = 0.0f;
	}
	return &h2_recoil[slot].fraction;
}

/* the tick each weapon object's trigger last fired a round (h2_spread_update), by its object slot */
static struct
{
	long weapon_index;
	long tick[2];
	long interval[2];
} h2_spread_fired[H2_RECOIL_SLOTS];

/* (weapons.c, weapon_trigger_fire: a round fired, misfire or not) */
H2_ALIGN void h2_recoil_fired(long weapon_index, short trigger_index, long owner_unit_index)
{
	struct h2_weapon_fields const *fields = h2_recoil_fields(weapon_index, trigger_index);
	real *fraction;
	real climb;
	short local_player_index;
	struct player_control *control;

	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(weapon_index);

		if (slot >= 0 && slot < H2_RECOIL_SLOTS && trigger_index >= 0 && trigger_index < 2)
		{
			if (h2_spread_fired[slot].weapon_index != weapon_index)
			{
				h2_spread_fired[slot].weapon_index = weapon_index;
				h2_spread_fired[slot].tick[0] = h2_spread_fired[slot].tick[1] = -1;
				h2_spread_fired[slot].interval[0] = h2_spread_fired[slot].interval[1] = 0;
			}
			h2_spread_fired[slot].interval[trigger_index] = h2_spread_fired[slot].tick[trigger_index] >= 0 ?
				(long)game_time_get() - h2_spread_fired[slot].tick[trigger_index] : 0;
			h2_spread_fired[slot].tick[trigger_index] = (long)game_time_get();
		}
	}
	if (!fields || owner_unit_index == NONE || !(fraction = h2_recoil_fraction(weapon_index)))
		return;
	local_player_index = unit_get_local_player_index(owner_unit_index);
	if (local_player_index == NONE || !(control = player_control_get(local_player_index)) || control->unit_index != owner_unit_index)
		return;
	climb = fields->recoil_lower + (fields->recoil_upper - fields->recoil_lower) *
		transition_function_evaluate(fields->recoil_function, PIN(*fraction, 0.0f, 1.0f));
	control->desired_angles.pitch = PIN(control->desired_angles.pitch + climb, -DEGREES_TO_RADIANS(85.5f), DEGREES_TO_RADIANS(85.5f));
	if (control->pitch_maximum > control->pitch_minimum)
		control->desired_angles.pitch = PIN(control->desired_angles.pitch, control->pitch_minimum, control->pitch_maximum);
	if (HALO_ENV_ONCE("HALO_H2_RECOIL_LOG"))
		fprintf(stderr, "h2 recoil: tick %ld fraction %.4f climb %.4f deg pitch %.4f deg\n", (long)game_time_get(), *fraction,
			climb * 57.29578f, control->desired_angles.pitch * 57.29578f);
}

/* (weapons.c, the trigger's update, before its error's: firing - the
trigger held and able to fire - or not; the error as it is before this
tick's change) */
H2_ALIGN void h2_recoil_update(long weapon_index, short trigger_index, boolean firing, real error)
{
	struct h2_weapon_fields const *fields = h2_recoil_fields(weapon_index, trigger_index);
	real *fraction;

	if (!fields || !(fraction = h2_recoil_fraction(weapon_index)))
		return;
	if (firing)
		*fraction = MIN(*fraction + fields->recoil_rise, 1.0f);
	else if (error > 0.0f)
		*fraction = MAX(*fraction - fields->recoil_fall, 0.0f);
}

/* (weapons.c, each trigger's tick, in place of its error's change) a Halo 2
weapon's spread (this engine's trigger error, 0 to 1 between the barrel's two
angles) and its recoil fraction, as Halo 2's barrel moves them: both rise only
while the barrel fires - a tick it shoots, and a tick it is in its burst or its
automatic fire (this engine's spewing trigger, or an automatic trigger
held no longer since its last round than the time between its last two) -
and fall every other tick,
recovery included, the recoil only while the spread is above 0. The spread's
rise and fall rates are blended toward the barrel's dual wield ones by the
weapon's dual blend (h2_spec_play.c: 1 just after the other hand fired, 0 once
it has been quiet 0.3 s; a weapon with Halo 2's "uses dual wield spread" flag,
bit 27, takes them whole whenever it is dual wielded). This engine's spread
also rose while the trigger was held and through recovery - between a battle
rifle's bursts it grew where Halo 2's shrinks - and a dual wielded weapon's
moved at the single rates. TRUE: done (a Halo 2 level).
Halo 2: kirklandsig/halo2-decompiled weapons/weapons.cpp:4398-4422 (the barrel's
update in weapon_tick @0xfdfb0: "if (active)" - a barrel in its firing state, taking a shot or
waiting for its burst's next one, :4312-4337 - rises spread and kick, else
both decay while spread > 0), :3683-3688 (the barrel blend and
uses_dual_wield_spread), characters/unit_accessors.cpp:275
unit_weapon_get_barrel_blend @0xd1490; the same code in the title updates (TU1
@0xfdf60 / @0xd14a0, TU2 @0xfe220 / @0xd1780, TU3 @0x1021d0 / @0xd2940; the rates are
tag values, the last title update's by h2_xbox_tags.c) */
H2_ALIGN boolean h2_spread_update(long weapon_index, short trigger_index, boolean spewing, boolean held_automatic, real rise, real fall, real *error)
{
	extern real h2_spec_dual_blend(long weapon_index);
	struct h2_weapon_fields const *fields;
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(weapon_index);
	boolean active;
	real blend, before = *error;

	if (!h2_player_physics_level_fast())
		return FALSE;
	{
		extern boolean h2_burst_continues(long weapon_index, short trigger_index);

		/* (Halo 2's barrel in its firing state: a shot this tick, or between a burst's rounds) */
		active = spewing || h2_burst_continues(weapon_index, trigger_index);
	}
	if (held_automatic && slot >= 0 && slot < H2_RECOIL_SLOTS && trigger_index >= 0 && trigger_index < 2 &&
		h2_spread_fired[slot].weapon_index == weapon_index && h2_spread_fired[slot].tick[trigger_index] >= 0)
	{
		/* (held between its rounds: no longer since the last than the last gap, a second at most) */
		long since = (long)game_time_get() - h2_spread_fired[slot].tick[trigger_index];
		long gap = h2_spread_fired[slot].interval[trigger_index];

		if (gap > 0 && gap <= TICKS_PER_SECOND && since <= gap)
			active = TRUE;
	}
	if (slot >= 0 && slot < H2_RECOIL_SLOTS && trigger_index >= 0 && trigger_index < 2 &&
		h2_spread_fired[slot].weapon_index == weapon_index && h2_spread_fired[slot].tick[trigger_index] == (long)game_time_get())
	{
		active = TRUE;
	}
	fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index);
	blend = fields ? h2_spec_dual_blend(weapon_index) : 0.0f;
	if (fields)
	{
		rise = (1.0f - blend) * rise + blend * fields->dual_error_rise;
		fall = (1.0f - blend) * fall + blend * fields->dual_error_fall;
	}
	h2_recoil_update(weapon_index, trigger_index, active, before);
	if (active)
		*error = MIN(*error + rise, 1.0f);
	else if (*error > 0.0f)
		*error = MAX(*error - fall, 0.0f);
	if (HALO_ENV_ONCE("HALO_H2_SPREAD_LOG"))
		fprintf(stderr, "h2 spread: tick %ld weapon %08lx trigger %d %s blend %.2f error %.4f -> %.4f\n", (long)game_time_get(),
			(unsigned long)weapon_index, (int)trigger_index, active ? "firing" : "not firing", blend, before, *error);
	return TRUE;
}
