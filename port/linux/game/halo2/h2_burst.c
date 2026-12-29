/*
H2_BURST.C

port: a Halo 2 weapon's burst on a Halo 2 level (items/weapons.c's three
HALO2 hooks). Derived from the retail Xbox game (measured
2026-12-08, battle rifle traces), not from any
decompilation: the battle rifle fires three rounds a pull, two ticks apart
(its trigger's 15 rounds a second); a tap fires all three, the trigger held
fires one burst and no more until it is let go (its latch); the rounds of a
burst do not wait for the trigger to be held. The rounds a burst and the
recovery after it are the barrel's own fields (h2_weapons.c writes them on
the trigger: port_burst_tag 'brst', burst_shots, burst_recovery_time - the
battle rifle's 3 and 0.26 s). A weapon without them fires as before.

The rounds still to come of a burst are kept in four bits of the trigger's
flags (bits 16..19, which this engine's trigger flags never use); bit 20
of trigger 0's marks a grenade press swallowed by a burst.

The recovery after a burst or a single shot follows Halo 2's barrel (Kirk's
Halo 2 decompilation, the weapon update): the barrel leaves its firing state
the tick after its last round, waits its hard recovery and then its soft one
(a fraction carried from one recovery to the next adds a tick to the hard
part when it reaches one; the hard part is at least a tick), and fires
again the tick after that (h2_recovery_ticks). With no soft part a new
pull fires at the earliest floor(30 x recovery) + 2 ticks after the last
round, one more when the carried fraction is due: the battle rifle's bursts
13 or 14 ticks apart (0.26 s, 7.8 ticks; the retail game's 13-14),
the magnum's shots 5 apart (0.1 s); the carbine (0.14 s, soft 0.8) 7, the
plasma pistol (0.05 s, all soft) 4. The carried fraction (tenths) is kept in bits 24..27 of the
trigger's flags and the extra tick it owes in bit 21.

A barrel that staggers its fire across its markers (its flag 12, Halo 2's
and Halo 3's: the Ghost's two guns) fires from one marker a shot, the
markers in turn (Kirk's Halo 2 decompilation, the barrel's projectiles: its
shot count modulo the markers found). The marker last fired is kept in bits
8..15 of the trigger's flags (h2_burst_stagger_marker).
*/

#include "cseries.h"
#include "items/items.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "tag_files/tag_groups.h"

#include "items/weapon_datum_flags.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "items/h2_weapon_fields.h"
#include "h2_level_fast.h"
#include "render_epoch.h" /* HALO_ENV_ONCE */

#include <math.h>
#include <stdlib.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

enum
{
	H2_BURST_LEFT_SHIFT = 16,
	H2_BURST_LEFT_MASK = 0xF,
	H2_BURST_GRENADE_HELD_BIT = 20,
	/* (the retail game: a battle rifle emptied by its last
	round starts its reload 13 ticks after that round, its rounds full 57
	later - one trace: last round 9565, full 9635; another: last round 9799,
	full 9869; 70 = 13 + 57, the reload's own 57 measured alone in
	three reload traces) */
	H2_BURST_RELOAD_WAIT_TICKS = 13,
	H2_RECOVERY_OWED_BIT = 21,
	H2_RECOVERY_PENDING_BIT = 22,
	H2_RELEASE_SEEN_BIT = 23,
	H2_RELEASE_SHIFT = 28,
	H2_RELEASE_MASK = 0xF,
	H2_RECOVERY_CARRY_SHIFT = 24,
	H2_RECOVERY_CARRY_MASK = 0xF,
	/* (a staggered gun's marker last fired) */
	H2_STAGGER_TURN_SHIFT = 8,
	H2_STAGGER_TURN_MASK = 0xFF,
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

/* a single-shot Halo 2 weapon's fire recovery, seconds (0: none, or a
weapon paced by its rounds a second): trigger 0 of a weapon whose barrel
has no rate of its own */
static real h2_recovery_single_time(long weapon_index, short trigger_index)
{
	struct h2_weapon_fields const *fields;

	if (trigger_index != 0 || !h2_player_physics_level_fast())
		return 0.0f;
	fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index);
	if (!fields || fields->paced_by_rounds_per_second || fields->fire_recovery_time <= 0.0f)
		return 0.0f;
	return fields->fire_recovery_time;
}

/* the ticks from a burst's or shot's last round to the first round of the
next pull, Halo 2's barrel: it sees the burst over the tick after its last
round, then waits its hard recovery, floor((1 - soft) x 30 x recovery)
ticks and the carried tick when it is owed (at least one tick), then its
soft recovery, the rest of floor(30 x recovery), and fires the tick after.
(HALO_H2_RECOVERY_OLD=1: the recovery's own ticks, as before) */
static real h2_recovery_parts(long weapon_index, struct weapon_trigger const *trigger, real recovery, long *soft_from)
{
	struct h2_weapon_fields const *fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index);
	real soft = fields ? fields->fire_soft_recovery_fraction : 0.0f;
	real total = recovery * TICKS_PER_SECOND;
	long hard, rest;

	hard = (long)floorf((1.0f - soft) * total);
	rest = (long)floorf(total) - hard;
	hard += (long)((trigger->flags >> H2_RECOVERY_OWED_BIT) & 1);
	/* (the hard part ends 1 + its ticks after the last round; from the
	tick after, a press is taken and kept - h2_burst_trigger_note) */
	if (soft_from)
		*soft_from = 2 + MAX(hard, 1);
	return (real)(2 + MAX(hard, 1) + rest);
}

static real h2_recovery_ticks(long weapon_index, struct weapon_trigger const *trigger, real recovery)
{
	if (HALO_ENV_ONCE("HALO_H2_RECOVERY_OLD"))
		return recovery * TICKS_PER_SECOND;
	return h2_recovery_parts(weapon_index, trigger, recovery, NULL);
}

/* a Halo 2 weapon paced by its rounds a second (the plasma rifle, the SMG):
its fields, NULL for any other */
static struct h2_weapon_fields const *h2_paced_fields(long weapon_index, short trigger_index)
{
	struct h2_weapon_fields const *fields;

	if (trigger_index != 0 || !h2_player_physics_level_fast() || HALO_ENV_ONCE("HALO_H2_AI_TAP_RATE_OLD"))
		return NULL;
	fields = h2_weapon_fields_get(weapon_get(weapon_index)->definition_index);
	return fields && fields->paced_by_rounds_per_second ? fields : NULL;
}

/* the trigger's fire recovery, seconds (0: none): its burst's, or a single
shot weapon's */
static real h2_recovery_time(long weapon_index, short trigger_index)
{
	struct weapon_trigger_definition *definition = h2_burst_definition(weapon_index, trigger_index);

	return definition ? definition->burst_recovery_time : h2_recovery_single_time(weapon_index, trigger_index);
}

/* (the last round before a recovery) Halo 2's carried fraction: the
recovery's part of a tick added, and a tick owed to this recovery once it
reaches one */
static void h2_recovery_carry(struct weapon_trigger *trigger, real recovery)
{
	real ticks = recovery * TICKS_PER_SECOND;
	unsigned long carry = (trigger->flags >> H2_RECOVERY_CARRY_SHIFT) & H2_RECOVERY_CARRY_MASK;
	unsigned long owed = 0;

	carry += (unsigned long)floorf((ticks - floorf(ticks)) * 10.0f + 0.5f);
	if (carry >= 10)
	{
		carry -= 10;
		owed = 1;
	}
	trigger->flags &= ~(((unsigned long)H2_RECOVERY_CARRY_MASK << H2_RECOVERY_CARRY_SHIFT) | ((unsigned long)1 << H2_RECOVERY_OWED_BIT));
	trigger->flags |= (carry << H2_RECOVERY_CARRY_SHIFT) | (owed << H2_RECOVERY_OWED_BIT);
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
	{
		real recovery = h2_recovery_single_time(weapon_index, trigger_index);
		struct h2_weapon_fields const *paced;

		/* (a weapon paced by its rounds a second, its trigger let go since
		its last round: Halo 2's barrel leaves its firing state the tick the
		trigger is let go and is idle again after its fire recovery, so a
		new pull fires then - sooner than a round's time at its rate, for a
		quick tapper: the plasma rifle's 6 to 9 rounds a second held, a pull
		every 3 ticks tapped) */
		if (recovery <= 0.0f && (paced = h2_paced_fields(weapon_index, trigger_index)) != NULL)
		{
			trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
			since = (real)trigger->idle_ticks + 1.0f;
			if (since >= required_ticks)
				return TRUE;
			if (!(trigger->flags & ((unsigned long)1 << H2_RELEASE_SEEN_BIT)))
				return FALSE;
			return since >= (real)((trigger->flags >> H2_RELEASE_SHIFT) & H2_RELEASE_MASK) - 1.0f +
				h2_recovery_parts(weapon_index, trigger, paced->fire_recovery_time, NULL);
		}
		if (recovery <= 0.0f)
			return -1;
		trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
		since = (real)trigger->idle_ticks + 1.0f;
		if (latched && !released)
			return FALSE;
		return since >= required_ticks && since >= h2_recovery_ticks(weapon_index, trigger, recovery);
	}
	trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
	since = (real)trigger->idle_ticks + 1.0f;
	/* (an emptied magazine waiting for its reload is not fired dry
	- a dry shot locks a held trigger, and a locked trigger never reloads:
	an earlier, reverted attempt showed this) */
	if (h2_burst_magazine_empty(weapon_get(weapon_index), definition))
		return FALSE;
	if (h2_burst_left(trigger))
		return since >= required_ticks;
	if (latched && !released)
		return FALSE;
	return since >= required_ticks && since >= h2_recovery_ticks(weapon_index, trigger, definition->burst_recovery_time);
}

/* (the idle trigger, every tick, before the trigger is read) a burst under
way fires on with the trigger let go - but it ends, its rounds forgotten,
once the weapon could not fire them now: no holder (dropped), the weapon's
state timer running (readied, put away), its magazine not idle (a reload
started) or overheated. Measured in
the retail game: a battle rifle with 1 or 2 rounds
loaded fires them, reloads, and fires nothing more until the trigger is
pulled again (two traces) - before, the rounds left of
the burst fired by themselves after the reload; it is asked every tick,
even with the trigger held, so a held trigger cannot fire them either. A
melee or a grenade pressed inside the burst does not end it: the three
rounds go, then the melee or the throw (melee 150 and 250 ms in,
grenade 250 ms in) - so a busy user does not stop it. (Later traces: that grenade's
press landed after the burst; a grenade press inside it can cut its last
round - h2_burst_holds_grenade.) A weapon switch inside
a burst was not seen (the press did not register): put away still ends it.
The magazine emptied by the burst ends it too (no dry round: see
h2_burst_can_fire). */
H2_ALIGN boolean h2_burst_continues(long weapon_index, short trigger_index)
{
	struct weapon_trigger_definition *definition = h2_burst_definition(weapon_index, trigger_index);
	struct weapon_datum *weapon;
	short magazine_index;

	/* (a press kept from the soft recovery: fired once the recovery is
	over, the trigger let go or not - h2_burst_trigger_note) */
	if (trigger_index >= 0 && trigger_index < 2 && h2_player_physics_level_fast())
	{
		struct weapon_trigger *trigger;

		weapon = weapon_get(weapon_index);
		trigger = &weapon->weapon.triggers[trigger_index];
		if (trigger->flags & ((unsigned long)1 << H2_RECOVERY_PENDING_BIT))
		{
			if (weapon->object.parent_object_index == NONE || weapon->weapon.state_timer > 0 ||
				TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit))
			{
				trigger->flags &= ~((unsigned long)1 << H2_RECOVERY_PENDING_BIT);
			}
			else if (!definition || !h2_burst_left(trigger))
				return TRUE;
		}
	}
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

	if (trigger_index >= 0 && trigger_index < 2 && h2_player_physics_level_fast())
	{
		weapon_get(weapon_index)->weapon.triggers[trigger_index].flags &= ~(((unsigned long)1 << H2_RECOVERY_PENDING_BIT) |
			((unsigned long)1 << H2_RELEASE_SEEN_BIT) | ((unsigned long)H2_RELEASE_MASK << H2_RELEASE_SHIFT));
	}
	if (!definition)
	{
		real recovery = h2_recovery_single_time(weapon_index, trigger_index);

		if (recovery > 0.0f)
			h2_recovery_carry(&weapon_get(weapon_index)->weapon.triggers[trigger_index], recovery);
		return;
	}
	trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
	left = h2_burst_left(trigger);
	left = left ? left - 1 : (unsigned long)MIN(definition->burst_shots, H2_BURST_LEFT_MASK + 1) - 1;
	trigger->flags = (trigger->flags & ~((unsigned long)H2_BURST_LEFT_MASK << H2_BURST_LEFT_SHIFT)) | (left << H2_BURST_LEFT_SHIFT);
	/* (the burst's last round: its recovery's carried tick) */
	if (!left)
		h2_recovery_carry(trigger, definition->burst_recovery_time);
}

/* (weapon_trigger_fire, a shot that failed; h2_burst_continues: a burst
the weapon cannot go on with) the rounds left are forgotten */
H2_ALIGN void h2_burst_stop(long weapon_index, short trigger_index)
{
	if (trigger_index >= 0 && trigger_index < 2 && h2_player_physics_level_fast())
		weapon_get(weapon_index)->weapon.triggers[trigger_index].flags &= ~((unsigned long)1 << H2_RECOVERY_PENDING_BIT);
	if (h2_burst_definition(weapon_index, trigger_index))
		weapon_get(weapon_index)->weapon.triggers[trigger_index].flags &= ~((unsigned long)H2_BURST_LEFT_MASK << H2_BURST_LEFT_SHIFT);
}

/* (weapons.c, every tick, the trigger read) a press during the soft part
of the recovery is kept and fired once the recovery is over, however short
the press: Halo 2's trigger hands its press to the barrel whenever the
barrel is not in its hard recovery (state 2), and the barrel fires it the
tick after it is idle again (Kirk's Halo 2 decompilation, the weapon
update). A press in the hard part is not kept: a held one fires when the
recovery is over, as before. The carbine (soft 0.8) and the plasma pistol
(all soft) have such a part; the battle rifle, magnum and sniper rifle
none. HALO_H2_RECOVERY_OLD=1: no press kept */
H2_ALIGN void h2_burst_trigger_note(long weapon_index, short trigger_index, boolean down)
{
	struct weapon_trigger *trigger;
	real recovery, interval, since;
	long soft_from;

	if (!down && h2_paced_fields(weapon_index, trigger_index))
	{
		/* (a paced weapon's trigger let go: the tick after its last round
		it was let go, kept for its recovery - h2_burst_can_fire) */
		trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
		if (!(trigger->flags & ((unsigned long)1 << H2_RELEASE_SEEN_BIT)))
		{
			unsigned long at = (unsigned long)MIN((long)trigger->idle_ticks + 1, (long)H2_RELEASE_MASK);

			trigger->flags = (trigger->flags & ~((unsigned long)H2_RELEASE_MASK << H2_RELEASE_SHIFT)) |
				((unsigned long)1 << H2_RELEASE_SEEN_BIT) | (at << H2_RELEASE_SHIFT);
		}
		return;
	}
	if (!down || trigger_index < 0 || trigger_index > 1 || !h2_player_physics_level_fast() || HALO_ENV_ONCE("HALO_H2_RECOVERY_OLD"))
		return;
	recovery = h2_recovery_time(weapon_index, trigger_index);
	if (recovery <= 0.0f)
		return;
	trigger = &weapon_get(weapon_index)->weapon.triggers[trigger_index];
	if (trigger->state != 0 || !(trigger->flags & 1) /* (released since its last shot: weapons.c's bit 0) */ ||
		(trigger->flags & ((unsigned long)1 << H2_RECOVERY_PENDING_BIT)) || h2_burst_left(trigger))
	{
		return;
	}
	interval = h2_recovery_parts(weapon_index, trigger, recovery, &soft_from);
	since = (real)trigger->idle_ticks + 1.0f;
	if (since >= (real)soft_from && since < interval)
		trigger->flags |= (unsigned long)1 << H2_RECOVERY_PENDING_BIT;
}

/* (weapons.c, the idle trigger: an empty magazine's reload) whether the
reload waits: a burst weapon's emptied magazine starts it 13 ticks after
the last round (H2_BURST_RELOAD_WAIT_TICKS), the trigger held or not (the
held trigger is not fired dry meanwhile: h2_burst_can_fire). An earlier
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
burst, until it is let go and pressed again. Measured in the retail game
(presses logged beside the traces, every tick
+-1 and a row every other tick; each press reaches the game a fixed 4-6
ticks after its label, the fire press's label-to-first-round time):
- fire and grenade 30 ms apart (one frame: the same tick) -
  the throw wins, no round fires (frags 1 -> 0 at 10158, magazine 33);
- grenade 150 ms after fire: fire 25852, grenade 25854, first round 25856 (4 after
  its press): the grenade reached the game at ~25858, the second round's
  tick - all three rounds fire (25856/58/60), the throw is lost (frags 2
  to the trace's end);
- grenade 250 ms after fire: fire 26051, grenade 26057, first round 26057 (6 after
  its press): the grenade reached it at ~26063, after the burst's last
  round (26061) - thrown at once (frags 2 -> 1 at 26063, 6 after its
  label like the round).
A press with the pull (no round fired yet) is not held back: the throw
begins and the trigger cannot fire (the engine's busy unit), as retail's
first case. Not observed: a press inside the burst still held when it
ends (retail's 120 ms press was let go about then).
Eleven more retail presses (Zanzibar split screen,
the map's BR, input latency 3-5 ticks):
in 7 of them the throw cut the burst - rounds 1 and 2 fired, round 3 never did,
the grenade in the hand 3 ticks after round 2 (one after round 3 was due);
in 3 the press was lost and the burst completed; one control after the
burst threw 3 ticks after round 3. With that latency the earlier 250 ms press
landed after the burst: it was the control's case, not one inside it. So
here: a press first seen while the burst's last round is still to come
cuts the burst (that round forgotten) and the throw goes on; one first seen
earlier in the burst is lost as before. Where retail's boundary between
the two lies is not settled (the press's arrival tick is +-2 at that
latency). HALO_H2_BURST_GRENADE_R4=1: the older rule (every press inside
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
	/* a press first seen with only the burst's last round to come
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

/* (weapons.c, the heat lost this tick) Halo 2's weapon loses its heat at its
overheated rate while overheated (weap @168, where it has one: the plasma
rifle's and the Sentinel Beam's 0.35 a second against their 0.85), its
heat loss a second otherwise (Kirk's Halo 2 decompilation, the weapon
update). Halo 3's weapon does the same with its own overheated rate - its
plasma rifle's 0.35 against 0.85 again: 2.6 seconds from overheated to usable
where the heat loss a second made it 1.1.
HALO_H2_OVERHEAT_LOSS_OLD=1: always the heat loss a second */
H2_ALIGN real h2_weapon_heat_loss(long weapon_index, real heat_loss)
{
	boolean h3_level_direct_loaded(void);
	real h2_weapon_overheated_heat_loss(long definition_index);
	struct weapon_datum *weapon;
	struct h2_weapon_fields const *fields;
	real overheated;

	if (!(h2_player_physics_level_fast() || h3_level_direct_loaded()) || HALO_ENV_ONCE("HALO_H2_OVERHEAT_LOSS_OLD"))
		return heat_loss;
	weapon = weapon_get(weapon_index);
	if (!TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit))
		return heat_loss;
	/* (a Halo 3 level's weapon: its made value alone - the fields' reader is a Halo 2 level's) */
	if (h3_level_direct_loaded())
	{
		overheated = h2_weapon_overheated_heat_loss(weapon->definition_index);
		return overheated > 0.0f ? overheated / TICKS_PER_SECOND : heat_loss;
	}
	fields = h2_weapon_fields_get(weapon->definition_index);
	return fields && fields->overheated_heat_loss > 0.0f ? fields->overheated_heat_loss / TICKS_PER_SECOND : heat_loss;
}

/* (weapons.c, a shot's projectiles) the one marker of marker_count a
staggered gun fires this shot, the next in turn - its vehicle's unit flag,
h2_vehicles.c, set from its barrel's flag 12 -; NONE: every marker, as
before (a Halo 1 level, a gun that does not stagger, one marker;
HALO_H2_STAGGER_FIRE=0: as before) */
H2_ALIGN short h2_burst_stagger_marker(long weapon_index, short trigger_index, long owner_object_index, short marker_count)
{
	boolean h2_rules_level(void);
	boolean h3_level_direct_loaded(void);
	struct weapon_datum *weapon;
	struct unit_datum *owner;
	struct weapon_trigger *trigger;
	unsigned long turn;

	if (marker_count < 2 || trigger_index != 0 || owner_object_index == NONE || !(h2_rules_level() || h3_level_direct_loaded()))
		return NONE;
	{
		char const *off = HALO_ENV_ONCE("HALO_H2_STAGGER_FIRE");

		if (off && !atoi(off))
			return NONE;
	}
	owner = unit_try_and_get(owner_object_index);
	if (!owner || !TEST_FLAG(unit_definition_get(owner->definition_index)->unit.flags, H2_UNIT_GUN_STAGGERED_BIT))
		return NONE;
	weapon = weapon_get(weapon_index);
	trigger = &weapon->weapon.triggers[trigger_index];
	turn = (((trigger->flags >> H2_STAGGER_TURN_SHIFT) & H2_STAGGER_TURN_MASK) + 1) % (unsigned long)marker_count;
	trigger->flags = (trigger->flags & ~((unsigned long)H2_STAGGER_TURN_MASK << H2_STAGGER_TURN_SHIFT)) | (turn << H2_STAGGER_TURN_SHIFT);
	return (short)turn;
}
