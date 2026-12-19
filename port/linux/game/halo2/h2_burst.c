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
flags (bits 16..19, which this engine's trigger flags never use); bit 20
of trigger 0's marks a grenade press swallowed by a burst (round 4).
*/

#include "cseries.h"
#include "items/items.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "tag_files/tag_groups.h"

#include "items/weapon_datum_flags.h"
#include "units/units.h"
#include "h2_level_fast.h"
#include "render_epoch.h" /* HALO_ENV_ONCE */

#define H2_ALIGN __attribute__((force_align_arg_pointer))

enum
{
	H2_BURST_LEFT_SHIFT = 16,
	H2_BURST_LEFT_MASK = 0xF,
	H2_BURST_GRENADE_HELD_BIT = 20,
	/* (the retail game in xemu, round 4: a battle rifle emptied by its last
	round starts its reload 13 ticks after that round, its rounds full 57
	later - br-left1-1: round 9565, full 9635; br-left2-1: last round 9799,
	full 9869; 70 = 13 + 57, the reload's own 57 measured alone in
	br-reload-1/2/3) */
	H2_BURST_RELOAD_WAIT_TICKS = 13,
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

/* the trigger's magazine has no round for a shot and rounds to reload from:
it waits for its reload (h2_burst_reload_waits) rather than fire dry */
static boolean h2_burst_magazine_empty(struct weapon_datum const *weapon, struct weapon_trigger_definition const *definition)
{
	struct weapon_magazine const *magazine;

	if (definition->magazine_index < 0 || definition->magazine_index > 1)
		return FALSE;
	magazine = &weapon->weapon.magazines[definition->magazine_index];
	return magazine->rounds_loaded < MAX(1, definition->rounds_per_shot) && magazine->rounds_total > 0;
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
	/* (round 4: an emptied magazine waiting for its reload is not fired dry
	- a dry shot locks a held trigger, and a locked trigger never reloads:
	round 2's reverted attempt, work/h2-game2/runs/r2-held) */
	if (h2_burst_magazine_empty(weapon_get(weapon_index), definition))
		return FALSE;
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
br-grenade-d250) - so a busy user does not stop it. (h2-r5: br-grenade-d250's
press landed after the burst; a grenade press inside it can cut its last
round - h2_burst_holds_grenade.) A weapon switch inside
a burst was not seen (the press did not register): put away still ends it.
Round 4: the magazine emptied by the burst ends it too (no dry round: see
h2_burst_can_fire). */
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
		(magazine_index >= 0 && magazine_index < 2 && weapon->weapon.magazines[magazine_index].state != _magazine_idle) ||
		h2_burst_magazine_empty(weapon, definition))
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

/* (weapons.c, the idle trigger: an empty magazine's reload) whether the
reload waits: a burst weapon's emptied magazine starts it 13 ticks after
the last round (H2_BURST_RELOAD_WAIT_TICKS), the trigger held or not (the
held trigger is not fired dry meanwhile: h2_burst_can_fire). Round 2's
attempt waited too but fired the held trigger dry, which locked it, and the
weapon never reloaded. A weapon without a burst reloads the next tick, as
before */
H2_ALIGN boolean h2_burst_reload_waits(long weapon_index, short trigger_index)
{
	struct weapon_trigger_definition *definition = h2_burst_definition(weapon_index, trigger_index);

	if (!definition)
		return FALSE;
	return (real)weapon_get(weapon_index)->weapon.triggers[trigger_index].idle_ticks + 1.0f < (real)H2_BURST_RELOAD_WAIT_TICKS;
}

/* (units.c, the unit's grenade throw, every tick) whether the throw press
is held back: a press first seen while the unit's burst weapon has rounds
of a burst still to fire is lost - it throws nothing, even held past the
burst, until it is let go and pressed again. Round 4, the retail game in
xemu (traces work/h2-game2/xemu/traces, presses in .notes.jsonl, every tick
+-1 and a row every other tick; each press reaches the game a fixed 4-6
ticks after its label, the fire press's label-to-first-round time):
- br-grenade-1: fire and grenade 30 ms apart (one frame: the same tick) -
  the throw wins, no round fires (frags 1 -> 0 at 10158, magazine 33);
- br-grenade-d150: fire 25852, grenade 25854, first round 25856 (4 after
  its press): the grenade reached the game at ~25858, the second round's
  tick - all three rounds fire (25856/58/60), the throw is lost (frags 2
  to the trace's end);
- br-grenade-d250: fire 26051, grenade 26057, first round 26057 (6 after
  its press): the grenade reached it at ~26063, after the burst's last
  round (26061) - thrown at once (frags 2 -> 1 at 26063, 6 after its
  label like the round).
A press with the pull (no round fired yet) is not held back: the throw
begins and the trigger cannot fire (the engine's busy unit), as retail's
first case. Not observed: a press inside the burst still held when it
ends (retail's 120 ms press was let go about then).
(h2-r5, R4-C12) Eleven more retail presses (xemu, Zanzibar split screen,
the map's BR, input latency 3-5 ticks; work/h2-r5/xemu/results.md section
5): in 7 the throw cut the burst - rounds 1 and 2 fired, round 3 never did,
the grenade in the hand 3 ticks after round 2 (one after round 3 was due);
in 3 the press was lost and the burst completed; one control after the
burst threw 3 ticks after round 3. With that latency round 2's d250 press
landed after the burst: it was the control's case, not one inside it. So
here: a press first seen while the burst's last round is still to come
cuts the burst (that round forgotten) and the throw goes on; one first seen
earlier in the burst is lost as before. Where retail's boundary between
the two lies is not settled (the press's arrival tick is +-2 at that
latency). HALO_H2_BURST_GRENADE_R4=1: round 4's rule (every press inside
a burst lost) */
H2_ALIGN boolean h2_burst_holds_grenade(long unit_index, boolean pressed)
{
	long weapon_index = unit_inventory_get_weapon(unit_index, unit_get(unit_index)->unit.current_weapon_index);
	struct weapon_trigger *trigger;
	unsigned long const held = (unsigned long)1 << H2_BURST_GRENADE_HELD_BIT;

	if (weapon_index == NONE || !h2_burst_definition(weapon_index, 0))
		return FALSE;
	trigger = &weapon_get(weapon_index)->weapon.triggers[0];
	if (!pressed)
	{
		trigger->flags &= ~held;
		return FALSE;
	}
	if (trigger->flags & held)
		return TRUE;
	/* (h2-r5) a press first seen with only the burst's last round to come
	cuts the burst: that round is not fired and the throw goes on */
	if (h2_burst_left(trigger) == 1 && !HALO_ENV_ONCE("HALO_H2_BURST_GRENADE_R4"))
	{
		h2_burst_stop(weapon_index, 0);
		return FALSE;
	}
	if (h2_burst_left(trigger))
		trigger->flags |= held;
	return (trigger->flags & held) != 0;
}
