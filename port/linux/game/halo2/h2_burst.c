/*
H2_BURST.C

port: a Halo 2 weapon's burst on a Halo 2 level (items/weapons.c's three
HALO2 hooks). Derived from the retail Xbox game in xemu (h2-game round 1,
2026-12-08, work/h2-game/results.md, the BR rows), not from any
decompilation: the battle rifle fires three rounds a pull, two ticks apart
(its trigger's 15 rounds a second); a tap fires all three, the trigger held
fires one burst and no more until it is let go (its latch); the rounds of a
burst do not wait for the trigger to be held. The rounds a burst and the
recovery after it are the barrel's own fields (h2_weapons.c writes them on
the trigger: port_burst_tag 'brst', burst_shots, burst_recovery_time - the
battle rifle's 3 and 0.26 s). A weapon without them fires as before.

The rounds still to come of a burst are kept in four bits of the trigger's
flags (bits 16..19, which this engine's trigger flags never use).
*/

#include "cseries.h"
#include "items/items.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "tag_files/tag_groups.h"

#include "items/weapon_datum_flags.h"
#include "h2_level_fast.h"

#define H2_ALIGN __attribute__((force_align_arg_pointer))

enum
{
	H2_BURST_LEFT_SHIFT = 16,
	H2_BURST_LEFT_MASK = 0xF,
};

void h2_burst_stop(long weapon_index, short trigger_index);

static struct weapon_trigger_definition *h2_burst_definition(long weapon_index, short trigger_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
	struct weapon_trigger_definition *trigger;

	if (!h2_player_physics_level_fast() || trigger_index < 0 || trigger_index >= definition->weapon.triggers.count || trigger_index > 1)
		return NULL;
	trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, trigger_index, struct weapon_trigger_definition);
	return trigger->port_burst_tag == WEAPON_TRIGGER_BURST_TAG && trigger->burst_shots > 1 ? trigger : NULL;
}

static unsigned long h2_burst_left(struct weapon_trigger const *trigger)
{
	return (trigger->flags >> H2_BURST_LEFT_SHIFT) & H2_BURST_LEFT_MASK;
}

/* (weapon_trigger_can_fire_again) -1: no burst here, the engine's own test;
else whether the trigger may fire this tick: a burst's next round at the
trigger's rate whatever the trigger, a new burst after the recovery and,
for a player's latched trigger, only once it has been let go */
H2_ALIGN int h2_burst_can_fire(long weapon_index, short trigger_index, real required_ticks, boolean latched, boolean released)
{
	struct weapon_trigger_definition *definition = h2_burst_definition(weapon_index, trigger_index);
	struct weapon_trigger *trigger;
	real since;

	if (!definition)
		return -1;
	trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
	since = (real)trigger->idle_ticks + 1.0f;
	if (h2_burst_left(trigger))
		return since >= required_ticks;
	if (latched && !released)
		return FALSE;
	return since >= required_ticks && since >= definition->burst_recovery_time * TICKS_PER_SECOND;
}

/* (the idle trigger, every tick, before the trigger is read) a burst under
way fires on with the trigger let go - but it ends, its rounds forgotten,
once the weapon could not fire them now: no holder (dropped), the weapon's
state timer running (readied, put away), its magazine not idle (a reload
started) or overheated. Round 2 (2026-12-09, work/h2-game2/results.md, the
audit's F1/C6), the retail game in xemu: a battle rifle with 1 or 2 rounds
loaded fires them, reloads, and fires nothing more until the trigger is
pulled again (traces br-left1-1, br-left2-1) - before, the rounds left of
the burst fired by themselves after the reload; it is asked every tick,
even with the trigger held, so a held trigger cannot fire them either. A
melee or a grenade pressed inside the burst does not end it: the three
rounds go, then the melee or the throw (br-melee-d150, br-melee-d250,
br-grenade-d250) - so a busy user does not stop it. A weapon switch inside
a burst was not seen (the press did not register): put away still ends it. */
H2_ALIGN boolean h2_burst_continues(long weapon_index, short trigger_index)
{
	struct weapon_trigger_definition *definition = h2_burst_definition(weapon_index, trigger_index);
	struct weapon_datum *weapon;
	short magazine_index;

	if (!definition)
		return FALSE;
	weapon = weapon_get(weapon_index);
	if (!h2_burst_left(&weapon->weapon.triggers[trigger_index]))
		return FALSE;
	magazine_index = definition->magazine_index;
	if (weapon->object.parent_object_index == NONE ||
		weapon->weapon.state_timer > 0 ||
		TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit) ||
		(magazine_index >= 0 && magazine_index < 2 && weapon->weapon.magazines[magazine_index].state != _magazine_idle))
	{
		h2_burst_stop(weapon_index, trigger_index);
		return FALSE;
	}
	return TRUE;
}

/* (weapon_trigger_fire, a round fired) the rounds left of the burst: a new
burst's are its count less this one */
H2_ALIGN void h2_burst_fired(long weapon_index, short trigger_index)
{
	struct weapon_trigger_definition *definition = h2_burst_definition(weapon_index, trigger_index);
	struct weapon_trigger *trigger;
	unsigned long left;

	if (!definition)
		return;
	trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
	left = h2_burst_left(trigger);
	left = left ? left - 1 : (unsigned long)MIN(definition->burst_shots, H2_BURST_LEFT_MASK + 1) - 1;
	trigger->flags = (trigger->flags & ~((unsigned long)H2_BURST_LEFT_MASK << H2_BURST_LEFT_SHIFT)) | (left << H2_BURST_LEFT_SHIFT);
}

/* (weapon_trigger_fire, a shot that failed; h2_burst_continues: a burst
the weapon cannot go on with) the rounds left are forgotten */
H2_ALIGN void h2_burst_stop(long weapon_index, short trigger_index)
{
	if (h2_burst_definition(weapon_index, trigger_index))
		weapon_get(weapon_index)->weapon.triggers[trigger_index].flags &= ~((unsigned long)H2_BURST_LEFT_MASK << H2_BURST_LEFT_SHIFT);
}
