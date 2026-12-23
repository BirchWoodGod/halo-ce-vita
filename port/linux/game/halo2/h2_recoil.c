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

/* (weapons.c, weapon_trigger_fire: a round fired, misfire or not) */
H2_ALIGN void h2_recoil_fired(long weapon_index, short trigger_index, long owner_unit_index)
{
	struct h2_weapon_fields const *fields = h2_recoil_fields(weapon_index, trigger_index);
	real *fraction;
	real climb;
	short local_player_index;
	struct player_control *control;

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
