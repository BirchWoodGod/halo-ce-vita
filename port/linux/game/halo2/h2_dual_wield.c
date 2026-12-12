/*
H2_DUAL_WIELD.C

port (h2-build9): Halo 2's dual wielding on a Halo 2 level, built from the
clean-room spec only (work/spec/h2: animation.md AN-D / AN-M3 / AN-W2,
data-weapons.md DW-13, answers.md "Initial weapon - exceptions" 4, ai-model.md
R-IW1). units/dual_wield.h is the interface the HUD already asks
(dual_wield_left_weapon); before this round it was a stub here
(h2_engine_stubs.c) that answered 0, not NONE.

The left weapon is attached to the unit's "left hand" marker (the Elite's
left_hand_elite is named so by h2_biped.c) and is not one of the unit's
weapon slots. It is found again from the objects after a revert: a weapon
whose parent is a unit, held (item in that unit's inventory) but in none of
its slots, is that unit's left weapon.

Rules (spec):
- AI (answers.md exceptions 4, R-IW1): the same weapon as primary and
  secondary -> two weapon objects, the second in the left hand, the `dual`
  animation class (07a rangers, 08b councilors: 6/6). Only the six
  dual-wieldable weapons (DW-13) are paired; another weapon named twice keeps
  the second in the inventory (INFERRED: not seen).
- Player (AN-D): RT fires the right weapon, LT the left (no grenades while
  dual); X reloads both at once; B drops the left weapon in the same update
  and the right one strikes (AN-M3); Y does nothing.
- AN-W2: a weapon added to the left hand plays the dual ready.
Stand-ins (INFERRED, spec questions in work/spec/h2/questions.md):
- the player takes a left weapon by holding Y (15 updates) within 1.5 wu of a
  dual-wieldable weapon on the ground while his own pairs; a shorter press
  switches weapons on its release (the spec's tester never had a pairing
  weapon in hand: animation.md gaps);
- an AI dual wielder fires its left weapon with its trigger;
- in a vehicle seat the left weapon is hidden and its trigger let go, and
  is back when he gets out;
- a unit that dies drops it with its other weapons.

HALO_H2_DUAL_WIELD=0: none of it (the AI's second weapon goes to the
inventory as h2-fix-unarmed made it, the player's Y as before).
HALO_H2_DUAL_WIELD_LOG=1: a line per change.
*/

#define DUAL_WIELD_C
#include "cseries.h"
#include "units/dual_wield.h"

#include "game/game.h"
#include "game/players.h"
#include "items/items.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "models/model_animation_definitions.h"
#include "h2_level_fast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
/* units.c's unit_drop_item, given a name on a Halo 2 build (HALO2 hook there) */
void unit_drop_item_h2(long unit_index, long item_index);
boolean unit_set_or_test_seat_and_weapon_label_h2(long unit_index, char const *seat_label, char const *weapon_label, boolean change_flag);
#define unit_set_or_test_seat_and_weapon_label unit_set_or_test_seat_and_weapon_label_h2

/* ---------- globals */

enum
{
	H2_DUAL_MAXIMUM_UNITS = HALO_PORT_MAXIMUM_OBJECTS_PER_MAP,
	H2_DUAL_HOLD_TICKS = 15, /* (INFERRED: Y held half a second) */
};

static struct
{
	long unit_index;
	long weapon_index;
} h2_dual_units[H2_DUAL_MAXIMUM_UNITS];
int dual_wield_units_ever;

/* (a pick-up asked for by Y, done in the unit's update) */
static long h2_dual_pick_up_unit = NONE, h2_dual_pick_up_weapon = NONE;

static struct
{
	byte last;
	boolean waiting;
	boolean taken;
} h2_dual_buttons[4];

/* ---------- private code */

static int h2_dual_switch(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H2_DUAL_WIELD") && !atoi(getenv("HALO_H2_DUAL_WIELD")));
	return on;
}

static boolean h2_dual_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H2_DUAL_WIELD_LOG") && atoi(getenv("HALO_H2_DUAL_WIELD_LOG"));
	return on > 0;
}

static boolean h2_dual_level(void)
{
	return h2_dual_switch() && h2_scripts_level_fast();
}

static boolean h2_dual_definition_pairs(long definition_index)
{
	struct weapon_definition *definition = definition_index != NONE ? weapon_definition_get(definition_index) : NULL;

	return definition && TEST_FLAG(definition->weapon.flags, _weapon_can_be_dual_wielded_bit);
}

static long h2_dual_current(long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);

	return unit->unit.current_weapon_index != NONE ? unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index) : NONE;
}

static boolean h2_dual_in_slots(struct unit_datum *unit, long weapon_index)
{
	short slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		if (unit->unit.weapon_object_indices[slot] == weapon_index)
			return TRUE;
	return FALSE;
}

static void h2_dual_set(long unit_index, long weapon_index)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index);

	if (absolute_index < 0 || absolute_index >= H2_DUAL_MAXIMUM_UNITS)
		return;
	h2_dual_units[absolute_index].unit_index = weapon_index != NONE ? unit_index : NONE;
	h2_dual_units[absolute_index].weapon_index = weapon_index;
	if (weapon_index != NONE)
		dual_wield_units_ever = 1;
}

/* ---------- public code */

void dual_wield_reset(void)
{
	long i;

	for (i = 0; i < H2_DUAL_MAXIMUM_UNITS; i++)
		h2_dual_units[i].unit_index = h2_dual_units[i].weapon_index = NONE;
	memset(h2_dual_buttons, 0, sizeof(h2_dual_buttons));
}

long dual_wield_left_weapon(long unit_index)
{
	long absolute_index, weapon_index;
	struct weapon_datum *weapon;

	if (unit_index == NONE || !dual_wield_units_ever)
		return NONE;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index);
	if (absolute_index < 0 || absolute_index >= H2_DUAL_MAXIMUM_UNITS || h2_dual_units[absolute_index].unit_index != unit_index)
		return NONE;
	/* (the render thread asks too: read once) */
	weapon_index = *(volatile long *)&h2_dual_units[absolute_index].weapon_index;
	weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	if (!weapon || weapon->object.parent_object_index != unit_index)
		return NONE;
	return weapon_index;
}

boolean dual_wield_weapon_pairs(long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	return weapon && h2_dual_definition_pairs(weapon->definition_index);
}

boolean dual_wield_weapon_is_dual(long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	return weapon && weapon->object.parent_object_index != NONE && dual_wield_left_weapon(weapon->object.parent_object_index) != NONE;
}

/* (a weapon the caller made for the unit) put in its left hand: TRUE if it was */
boolean dual_wield_give_left(long unit_index, long weapon_index)
{
	if (!h2_dual_level() || unit_index == NONE || weapon_index == NONE || !unit_try_and_get(unit_index) ||
		!weapon_try_and_get(weapon_index) || dual_wield_left_weapon(unit_index) != NONE)
	{
		return FALSE;
	}
	item_in_unit_inventory(weapon_index, unit_index);
	object_set_visibility(weapon_index, TRUE);
	object_attach_to_marker(unit_index, "left hand", weapon_index, "");
	h2_dual_set(unit_index, weapon_index);
	weapon_ready(weapon_index);
	if (h2_dual_log())
		platform_log("h2 dual wield %ld: unit %08lx holds %s in its left hand", (long)game_time_get(), (unsigned long)unit_index,
			tag_get_name(weapon_get(weapon_index)->definition_index));
	return TRUE;
}

/* (h2_ai.c, an actor's starting weapons, spec answers.md exceptions 4) the
secondary is the primary's weapon again and that weapon pairs: TRUE if the
secondary should be made for the left hand */
boolean h2_dual_wield_starting_pair(long primary_definition, long secondary_definition)
{
	return h2_dual_level() && primary_definition != NONE && primary_definition == secondary_definition &&
		h2_dual_definition_pairs(secondary_definition);
}

boolean dual_wield_can_pick_up(long unit_index, long weapon_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	long current_weapon_index;

	if (!h2_dual_level() || !unit || !weapon || unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		weapon->object.parent_object_index != NONE || !TEST_FLAG(weapon->object.flags, _object_connected_to_map_bit) ||
		dual_wield_left_weapon(unit_index) != NONE || unit->unit.current_weapon_index == NONE ||
		unit->unit.current_weapon_index != unit->unit.desired_weapon_index)
	{
		return FALSE;
	}
	current_weapon_index = h2_dual_current(unit_index);
	return current_weapon_index != NONE && current_weapon_index != weapon_index && dual_wield_weapon_pairs(current_weapon_index) &&
		dual_wield_weapon_pairs(weapon_index) && unit_can_use_weapon(unit_index, weapon_index);
}

boolean dual_wield_pick_up(long unit_index, long weapon_index)
{
	if (!dual_wield_can_pick_up(unit_index, weapon_index))
		return FALSE;
	return dual_wield_give_left(unit_index, weapon_index);
}

void dual_wield_drop_left(long unit_index)
{
	long weapon_index = dual_wield_left_weapon(unit_index);

	if (weapon_index == NONE)
		return;
	h2_dual_set(unit_index, NONE);
	object_set_visibility(weapon_index, TRUE);
	weapon_owner_update(weapon_index, 0, 0.0f);
	unit_drop_item_h2(unit_index, weapon_index);
	if (h2_dual_log())
		platform_log("h2 dual wield %ld: unit %08lx dropped its left weapon %08lx", (long)game_time_get(), (unsigned long)unit_index,
			(unsigned long)weapon_index);
}

void dual_wield_delete_left(long unit_index)
{
	long weapon_index = dual_wield_left_weapon(unit_index);

	if (weapon_index == NONE)
		return;
	h2_dual_set(unit_index, NONE);
	object_delete(weapon_index);
}

/* (units.c unit_died, with its other weapons) */
void h2_dual_wield_unit_died(long unit_index)
{
	if (dual_wield_units_ever)
		dual_wield_drop_left(unit_index);
}

/* (units.c unit_get_current_weapon_label) the unit's graph's "dual <label>"
type (h2_animation.c names the dual class's types so) while it holds a left
weapon and its graph has one */
char const *h2_dual_wield_label(long unit_index, char const *weapon_label)
{
	static char dual_label[40];

	if (!dual_wield_units_ever || !weapon_label || !weapon_label[0] || dual_wield_left_weapon(unit_index) == NONE ||
		strlen(weapon_label) + 6 > sizeof(dual_label))
	{
		return weapon_label;
	}
	snprintf(dual_label, sizeof(dual_label), "dual %s", weapon_label);
	if (unit_set_or_test_seat_and_weapon_label(unit_index, NULL, dual_label, FALSE))
		return dual_label;
	/* (no type of its own: the dual class's any - h2_animation.c's "dual any", as Halo 2 falls back to "any") */
	snprintf(dual_label, sizeof(dual_label), "dual any");
	if (unit_set_or_test_seat_and_weapon_label(unit_index, NULL, dual_label, FALSE))
		return dual_label;
	snprintf(dual_label, sizeof(dual_label), "dual %s", weapon_label);
	if (h2_dual_log())
	{
		static long said;

		if (game_time_get() - said > 300)
		{
			said = game_time_get();
			platform_log("h2 dual wield: unit %08lx's graph has no '%s'", (unsigned long)unit_index, dual_label);
		}
	}
	return weapon_label;
}

/* the unit's animation weapon type made its "dual" one as a left weapon is
taken, and its own again as it goes (as a weapon change sets it) */
static void h2_dual_label_update(long unit_index, boolean dual_wanted)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_definition *unit_definition = unit_definition_get(unit->definition_index);
	struct animation_graph *graph;
	struct animation_graph_unit_seat *seat;
	struct animation_graph_weapon_class *weapon_class;
	struct animation_graph_weapon_type *weapon_type;
	boolean dual_now;
	long weapon_index;
	char const *weapon_label;

	if (unit_definition->object.animation_graph.index == NONE || unit->unit.animation.seat_index == NONE ||
		unit->unit.animation.weapon_index == NONE || unit->unit.animation.weapon_type_index == NONE ||
		unit->unit.animation.state == _unit_state_user_animation)
	{
		return;
	}
	graph = animation_graph_definition_get(unit_definition->object.animation_graph.index);
	if (!VALID_INDEX(unit->unit.animation.seat_index, graph->unit_seats.count))
		return;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (!VALID_INDEX(unit->unit.animation.weapon_index, seat->weapon_classes.count))
		return;
	weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index, struct animation_graph_weapon_class);
	if (!VALID_INDEX(unit->unit.animation.weapon_type_index, weapon_class->weapon_types.count))
		return;
	weapon_type = TAG_BLOCK_GET_ELEMENT(&weapon_class->weapon_types, unit->unit.animation.weapon_type_index, struct animation_graph_weapon_type);
	dual_now = !strncmp(weapon_type->label, "dual ", 5);
	if (dual_now == dual_wanted)
		return;
	weapon_index = h2_dual_current(unit_index);
	if (weapon_index == NONE)
		return;
	weapon_label = h2_dual_wield_label(unit_index, weapon_get_label(weapon_index));
	if (dual_wanted && strncmp(weapon_label, "dual ", 5))
		return;
	unit_set_or_test_seat_and_weapon_label(unit_index, seat->label, weapon_label, TRUE);
	if (h2_dual_log())
		platform_log("h2 dual wield %ld: unit %08lx's animation weapon type now '%s'", (long)game_time_get(), (unsigned long)unit_index, weapon_label);
}

/* (units.c unit_update, after the right weapon is told its controls) the
left weapon's controls */
void h2_dual_wield_unit_update(long unit_index)
{
	struct unit_datum *unit;
	long weapon_index, current_weapon_index;
	word flags = 0;
	boolean trigger, player;

	/* (tests only: HALO_H2_DUAL_WIELD_TEST=2 - a living player's unit on foot whose weapon pairs is given a second one in
	its left hand once, at its first update with that weapon in hand) */
	if (HALO_ENV_ONCE("HALO_H2_DUAL_WIELD_TEST") && atoi(HALO_ENV_ONCE("HALO_H2_DUAL_WIELD_TEST")) == 2 && h2_dual_level())
	{
		static long given_to = NONE;
		struct unit_datum *u = unit_get(unit_index);
		long held = h2_dual_current(unit_index);

		if (h2_dual_log() && u->unit.player_index != NONE && (game_time_get() % 300) == 0)
			platform_log("h2 dual wield test %ld: player unit %08lx holds %s (pairs %d), seated %d", (long)game_time_get(), (unsigned long)unit_index,
				held != NONE ? tag_get_name(weapon_get(held)->definition_index) : "-", held != NONE ? (int)dual_wield_weapon_pairs(held) : -1,
				u->object.parent_object_index != NONE);
		if (u->unit.player_index != NONE && given_to != unit_index && held != NONE && dual_wield_weapon_pairs(held) &&
			u->object.parent_object_index == NONE && !TEST_FLAG(u->object.damage_flags, _object_dead_bit) &&
			dual_wield_left_weapon(unit_index) == NONE)
		{
			struct object_placement_data data;
			long copy;

			given_to = unit_index;
			object_placement_data_new(&data, weapon_get(held)->definition_index, NONE);
			object_get_origin(unit_index, &data.position);
			copy = object_new(&data);
			if (copy != NONE && !dual_wield_give_left(unit_index, copy))
				object_delete(copy);
		}
	}
	if (h2_dual_pick_up_unit == unit_index)
	{
		long candidate = h2_dual_pick_up_weapon;

		h2_dual_pick_up_unit = h2_dual_pick_up_weapon = NONE;
		if (!dual_wield_pick_up(unit_index, candidate) && h2_dual_log())
			platform_log("h2 dual wield %ld: the weapon %08lx could not be taken in the left hand", (long)game_time_get(), (unsigned long)candidate);
	}
	if (!dual_wield_units_ever)
		return;
	unit = unit_get(unit_index);
	weapon_index = dual_wield_left_weapon(unit_index);
	if (h2_dual_log() && unit->unit.player_index != NONE && (game_time_get() % 15) == 0)
	{
		long right = h2_dual_current(unit_index);
		struct weapon_datum *l = weapon_index != NONE ? weapon_get(weapon_index) : NULL, *r = right != NONE ? weapon_get(right) : NULL;

		platform_log("h2 dual wield %ld: player unit %08lx: right %s rounds %d/%d state %d, left %s rounds %d/%d state %d; grenades %d; controls %04x",
			(long)game_time_get(), (unsigned long)unit_index, r ? tag_get_name(r->definition_index) : "-",
			r ? (int)r->weapon.magazines[0].rounds_loaded : -1, r ? (int)r->weapon.magazines[0].rounds_total : -1, r ? (int)r->weapon.state : -1,
			l ? tag_get_name(l->definition_index) : "-", l ? (int)l->weapon.magazines[0].rounds_loaded : -1,
			l ? (int)l->weapon.magazines[0].rounds_total : -1, l ? (int)l->weapon.state : -1,
			(int)unit->unit.grenade_counts[0] + (int)unit->unit.grenade_counts[1], (unsigned)unit->unit.control_flags);
	}
	if (weapon_index == NONE)
	{
		if (unit->object.type == _object_type_biped)
			h2_dual_label_update(unit_index, FALSE);
		return;
	}
	if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		dual_wield_drop_left(unit_index);
		return;
	}
	/* (in a vehicle's seat: out of sight, its trigger let go - INFERRED) */
	if (unit->object.parent_object_index != NONE)
	{
		object_set_visibility(weapon_index, FALSE);
		weapon_owner_update(weapon_index, FLAG(_weapon_control_user_switching_weapons_bit), 0.0f);
		return;
	}
	if (TEST_FLAG(object_get(weapon_index)->object.flags, _object_invisible_bit))
		object_set_visibility(weapon_index, TRUE);
	player = unit->unit.player_index != NONE;
	/* (its pair gone: the right weapon dropped, changed or put away) */
	current_weapon_index = h2_dual_current(unit_index);
	if (current_weapon_index == NONE || unit->unit.current_weapon_index != unit->unit.desired_weapon_index ||
		!dual_wield_weapon_pairs(current_weapon_index))
	{
		dual_wield_drop_left(unit_index);
		h2_dual_label_update(unit_index, FALSE);
		return;
	}
	/* (AN-M3: B - this engine's melee control - drops the left weapon in the same update; the right one strikes) */
	if (player && unit->object.type == _object_type_biped && TEST_FLAG(unit->unit.control_flags, _unit_control_use_equipment_bit))
	{
		dual_wield_drop_left(unit_index);
		h2_dual_label_update(unit_index, FALSE);
		return;
	}
	/* (AN-D: LT fires the left weapon; an AI's left weapon fires with its trigger - INFERRED) */
	trigger = player ? TEST_FLAG(unit->unit.control_flags, _unit_control_throw_grenade_bit) :
		TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit);
	if (trigger)
		SET_FLAG(flags, _weapon_control_primary_trigger_bit, TRUE);
	/* (AN-D: X reloads both at once) */
	if (TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_reload_bit))
		SET_FLAG(flags, _weapon_control_reload_bit, TRUE);
	if (unit->object.type == _object_type_biped && ((struct biped_datum *)unit)->biped.player_melee_ticks > 0)
		SET_FLAG(flags, _weapon_control_user_busy_bit, TRUE);
	weapon_owner_update(weapon_index, flags, trigger ? 1.0f : 0.0f);
	if (h2_dual_log() && trigger && (game_time_get() % 30) == 0)
	{
		struct weapon_datum *left = weapon_get(weapon_index), *right = weapon_get(current_weapon_index);

		platform_log("h2 dual wield %ld: unit %08lx left trigger: left heat %.2f age %.3f, right heat %.2f age %.3f", (long)game_time_get(),
			(unsigned long)unit_index, left->weapon.heat, left->weapon.age, right->weapon.heat, right->weapon.age);
	}
	h2_dual_label_update(unit_index, TRUE);
}

/* (units.c, the grenade throw) no grenades while dual (AN-D) */
boolean h2_dual_wield_holds_grenade(long unit_index)
{
	return dual_wield_units_ever && dual_wield_left_weapon(unit_index) != NONE;
}

/* a dual-wieldable weapon on the ground within 1.5 wu of the unit's origin (INFERRED reach) that it could take in its left hand */
static long h2_dual_candidate(long unit_index)
{
	struct object_iterator iterator;
	struct object_datum *object;
	real_point3d at;
	long best = NONE;
	real best_d = 1.5f;

	if (unit_index == NONE || !unit_try_and_get(unit_index))
		return NONE;
	object_get_origin(unit_index, &at);
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real d;

		if (object->object.parent_object_index != NONE)
			continue;
		d = sqrtf(distance_squared3d(&object->object.position, &at));
		if (d < best_d && dual_wield_can_pick_up(unit_index, iterator.index))
			best_d = d, best = iterator.index;
	}
	return best;
}

/* (player_control.c, the switch button Y each update: its held ticks) TRUE
if this decides Y's switch (*rotate): holding a left weapon, Y does nothing
(AN-D); a pairing weapon on the ground within reach - held 15 updates it is
taken in the left hand, let go sooner it switches (INFERRED) */
boolean h2_dual_wield_switch_button(long unit_index, short gamepad_index, byte held, boolean *rotate)
{
	byte before;

	if (gamepad_index < 0 || gamepad_index >= 4 || !h2_dual_level())
		return FALSE;
	before = h2_dual_buttons[gamepad_index].last;
	h2_dual_buttons[gamepad_index].last = held;
	*rotate = FALSE;
	if (unit_index == NONE)
		return FALSE;
	if (dual_wield_left_weapon(unit_index) != NONE)
	{
		h2_dual_buttons[gamepad_index].waiting = FALSE;
		return TRUE;
	}
	if (held == 0)
	{
		boolean was_waiting = h2_dual_buttons[gamepad_index].waiting && !h2_dual_buttons[gamepad_index].taken && before > 0;

		h2_dual_buttons[gamepad_index].waiting = FALSE;
		h2_dual_buttons[gamepad_index].taken = FALSE;
		if (!was_waiting)
			return FALSE;
		*rotate = TRUE;
		return TRUE;
	}
	if (held == 1 || before == 0)
	{
		h2_dual_buttons[gamepad_index].taken = FALSE;
		h2_dual_buttons[gamepad_index].waiting = h2_dual_candidate(unit_index) != NONE;
		if (h2_dual_log())
			platform_log("h2 dual wield %ld: Y pressed, a weapon to take in the left hand within reach: %s", (long)game_time_get(),
				h2_dual_buttons[gamepad_index].waiting ? "yes (held 15 updates takes it)" : "no (Y switches as before)");
		return h2_dual_buttons[gamepad_index].waiting;
	}
	if (!h2_dual_buttons[gamepad_index].waiting)
		return FALSE;
	if (h2_dual_log() && !h2_dual_buttons[gamepad_index].taken && (held % 5) == 0)
		platform_log("h2 dual wield %ld: Y held %d", (long)game_time_get(), (int)held);
	if (!h2_dual_buttons[gamepad_index].taken && held >= H2_DUAL_HOLD_TICKS)
	{
		long candidate = h2_dual_candidate(unit_index);

		h2_dual_buttons[gamepad_index].taken = TRUE;
		/* (taken in the unit's own update - h2_dual_wield_unit_update -, not here in the controls' reading) */
		if (candidate != NONE)
		{
			h2_dual_pick_up_unit = unit_index;
			h2_dual_pick_up_weapon = candidate;
			return TRUE;
		}
		if (h2_dual_log())
			platform_log("h2 dual wield %ld: Y held: no weapon to take - Y switches", (long)game_time_get());
		*rotate = TRUE;
	}
	return TRUE;
}

/* (h2_ai.c, after a revert or a load) the table made again from the
objects: a weapon held by a unit in none of its slots is its left weapon */
void h2_dual_wield_rebuild(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long found = 0;

	dual_wield_reset();
	h2_dual_pick_up_unit = h2_dual_pick_up_weapon = NONE;
	if (!h2_dual_level())
		return;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long parent = object->object.parent_object_index;
		struct unit_datum *unit = parent != NONE ? (struct unit_datum *)object_try_and_get_and_verify_type(parent, _object_mask_unit) : NULL;

		if (!unit || h2_dual_in_slots(unit, iterator.index) || unit->unit.equipment_object_index == iterator.index ||
			!TEST_FLAG(((struct item_datum *)object)->item.flags, _item_attached_to_unit_bit))
		{
			continue;
		}
		h2_dual_set(parent, iterator.index);
		found++;
	}
	if (h2_dual_log())
		platform_log("h2 dual wield %ld: %ld left weapons found again", (long)game_time_get(), found);
}
