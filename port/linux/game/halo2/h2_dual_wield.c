/*
H2_DUAL_WIELD.C

port (h2-build9, rewritten after the audit work/review-fable/h2-build9-review.md M-3): Halo 2's dual wielding on a
Halo 2 level. Written from the clean-room spec only:
- animation.md AN-D: RT fires the right weapon, LT the left; no grenades while dual; X reloads both at once; B drops the
  left weapon and the right one strikes (AN-M3: the drop in the same update); Y does nothing; held RT+LT, the two guns
  fire one update apart.
- data-weapons.md DW-13: the six dual-wieldable weapons (h2_weapons.c sets this engine's flag on them).
- answers.md "Initial weapon - exceptions" 4 / ai-model.md R-IW1: the same weapon as primary and secondary = dual wield.
- answers.md Round 7: R7-8 (the player: Y held 8 updates within ~0.54 wu takes a weapon; a shorter press switches on
  release with two weapons carried, else nothing; entering any seat drops the left weapon after topping up the right
  one's reserve - R8-8: the left's reserve, then its magazine, up to the right one's maximum reserve - and he gets
  out single-wielding), R7-9 / ai-model.md R-DW1 (the AI: one fire decision fires both, the
  left one update before the right, each at its own rate; the stance type stays the weapon's, e.g. dual/pr, its missing
  actions falling back to dual/any - h2_animation.c).
Every rule below that the spec does not give is this port's own minimal stand-in, marked INFERRED. No code of the
upstream 1.2.0 lineage's dual_wield.c is used.

The left weapon is held at the unit's "left hand" marker (h2_biped.c names the Halo 2 bipeds' left hand markers so)
and is in none of the unit's weapon slots. The table here is a cache of that: after a revert it is made again from
the objects (h2_dual_wield_rebuild).

HALO_H2_DUAL_WIELD=0: none of it. HALO_H2_DUAL_WIELD_LOG=1: a line per change. Tests only: HALO_H2_DUAL_WIELD_TEST=2
(the player's unit given a copy of the pairing weapon in hand, once), =3 (that and h2_ai.c's =1).
*/

#include "cseries.h"
#include "units/dual_wield.h"

#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/items.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/models.h"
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
boolean network_game_distributed_client(void);
/* (units.c, exported for this file by HALO2 hooks there) */
void unit_drop_item_h2(long unit_index, long item_index);
boolean unit_set_or_test_seat_and_weapon_label_h2(long unit_index, char const *seat_label, char const *weapon_label, boolean change_flag);

/* ---------- state */

enum
{
	DW_TABLE_SIZE = HALO_PORT_MAXIMUM_OBJECTS_PER_MAP,
	DW_PADS = 4,
	/* (R7-8: the weapon is taken 8 updates after the press; `held` counts the press's own update as 1) */
	DW_TAKE_HOLD = 9,
};

/* one entry per unit (by its absolute index) holding a left weapon */
struct dw_entry
{
	long owner;          /* the unit's datum index (NONE: free) */
	long left;           /* the left weapon's datum index */
	boolean right_was;   /* last update: the right weapon's trigger down */
	boolean left_was;    /* last update: the left weapon's trigger down (before the stagger) */
};

static struct dw_entry dw_table[DW_TABLE_SIZE];
int dual_wield_units_ever;

/* the Y button of each local pad: 0 not ours, 1 held with a dual-wieldable weapon in hand (no take yet), 2 the take
asked, 3 held while dual wielding */
static unsigned char dw_pad_state[DW_PADS];

/* ---------- small answers */

static boolean dw_switch_on(void)
{
	static int answer = -1;

	if (answer < 0)
	{
		char const *value = getenv("HALO_H2_DUAL_WIELD");

		answer = value && atoi(value) == 0 ? 0 : 1;
	}
	return answer == 1;
}

static boolean dw_logging(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_DUAL_WIELD_LOG") && atoi(getenv("HALO_H2_DUAL_WIELD_LOG")) ? 1 : 0;
	return answer == 1;
}

static int dw_test_mode(void)
{
	static int mode = -1;

	if (mode < 0)
		mode = getenv("HALO_H2_DUAL_WIELD_TEST") ? atoi(getenv("HALO_H2_DUAL_WIELD_TEST")) : 0;
	return mode;
}

/* (audit H-1) only on a Halo 2 level: CE and Halo 3 levels never see this table */
static boolean dw_active(void)
{
	return dw_switch_on() && h2_scripts_level_fast();
}

static struct dw_entry *dw_entry_of(long unit_index)
{
	long slot;

	if (unit_index == NONE)
		return NULL;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index);
	return slot >= 0 && slot < DW_TABLE_SIZE ? &dw_table[slot] : NULL;
}

static boolean dw_definition_is_dual(long definition_index)
{
	struct weapon_definition *definition;

	if (definition_index == NONE)
		return FALSE;
	definition = weapon_definition_get(definition_index);
	return TEST_FLAG(definition->weapon.flags, _weapon_can_be_dual_wielded_bit);
}

/* the weapon in the unit's hand (its current slot's), NONE */
static long dw_right_weapon(struct unit_datum *unit, long unit_index)
{
	if (unit->unit.current_weapon_index == NONE)
		return NONE;
	return unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
}

static boolean dw_has_left_hand(long unit_index)
{
	struct object_definition *definition = (struct object_definition *)tag_get('obje', object_get(unit_index)->definition_index);

	/* (audit L-5: a biped with no such marker would hold it at its root) */
	return definition && definition->object.model.index != NONE && model_find_marker(definition->object.model.index, "left hand") != NONE;
}

static void dw_note(char const *what, long unit_index, long weapon_index)
{
	if (dw_logging())
		platform_log("h2 dual wield %ld: unit %08lx %s %08lx (%s)", (long)game_time_get(), (unsigned long)unit_index, what,
			(unsigned long)weapon_index, weapon_index != NONE && weapon_try_and_get(weapon_index) ?
			tag_get_name(weapon_get(weapon_index)->definition_index) : "-");
}

/* ---------- the table */

void dual_wield_reset(void)
{
	long i, held = 0;

	for (i = 0; i < DW_TABLE_SIZE && dual_wield_units_ever; i++)
		held += dw_table[i].owner != NONE;
	if (dw_logging() && held)
		platform_log("h2 dual wield: the table cleared (%ld entries of the last map or the time before the revert)", held);

	for (i = 0; i < DW_TABLE_SIZE; i++)
	{
		dw_table[i].owner = NONE;
		dw_table[i].left = NONE;
		dw_table[i].right_was = dw_table[i].left_was = FALSE;
	}
	memset(dw_pad_state, 0, sizeof(dw_pad_state));
	dual_wield_units_ever = 0;
}

long dual_wield_left_weapon(long unit_index)
{
	struct dw_entry *entry;
	struct weapon_datum *weapon;
	long left;

	if (!dual_wield_units_ever || !dw_active() || !(entry = dw_entry_of(unit_index)) || entry->owner != unit_index)
		return NONE;
	/* (asked from the render thread as well: one read) */
	left = *(volatile long *)&entry->left;
	weapon = left != NONE ? weapon_try_and_get(left) : NULL;
	return weapon && weapon->object.parent_object_index == unit_index ? left : NONE;
}

boolean dual_wield_weapon_pairs(long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	return weapon ? dw_definition_is_dual(weapon->definition_index) : FALSE;
}

static void dw_forget(long unit_index)
{
	struct dw_entry *entry = dw_entry_of(unit_index);

	if (entry && entry->owner == unit_index)
	{
		entry->owner = entry->left = NONE;
		entry->right_was = entry->left_was = FALSE;
	}
}

boolean dual_wield_give_left(long unit_index, long weapon_index)
{
	struct dw_entry *entry = dw_entry_of(unit_index);

	if (!dw_active() || !entry || !unit_try_and_get(unit_index) || !weapon_try_and_get(weapon_index) ||
		dual_wield_left_weapon(unit_index) != NONE || !dw_has_left_hand(unit_index))
	{
		return FALSE;
	}
	item_in_unit_inventory(weapon_index, unit_index);
	object_attach_to_marker(unit_index, "left hand", weapon_index, "");
	object_set_visibility(weapon_index, TRUE);
	entry->owner = unit_index;
	entry->left = weapon_index;
	entry->right_was = entry->left_was = FALSE;
	dual_wield_units_ever = 1;
	/* (the weapon readied; AN-W2's combat:dual:ready animation is not started here - not built) */
	weapon_ready(weapon_index);
	dw_note("holds in its left hand", unit_index, weapon_index);
	return TRUE;
}

/* (h2_ai.c, spec answers.md exceptions 4) the secondary is the primary's own weapon and that weapon is a dual-wieldable
one: made for the left hand. INFERRED: another weapon named twice stays in the inventory */
boolean h2_dual_wield_starting_pair(long primary_definition, long secondary_definition)
{
	return dw_active() && primary_definition != NONE && primary_definition == secondary_definition &&
		dw_definition_is_dual(secondary_definition);
}

static void dw_let_go(long unit_index, char const *why)
{
	long left = dual_wield_left_weapon(unit_index);

	if (left == NONE)
		return;
	dw_forget(unit_index);
	weapon_owner_update(left, 0, 0.0f);
	object_set_visibility(left, TRUE);
	unit_drop_item_h2(unit_index, left);
	dw_note(why, unit_index, left);
}

/* (R7-8, R8-8 / animation.md AN-D) before the left weapon drops on seat entry: if it is the same weapon as the right,
its rounds go into the right weapon's reserve - its reserve first, then its loaded magazine - until that reserve is full
(R8-8: SMG 180, magnum 36 - the magazine definition's maximum reserve); the right weapon's magazine is untouched. A
different left weapon gives nothing and drops full */
static void dw_top_up(struct unit_datum *unit, long unit_index, long left)
{
	long right = NONE;
	struct weapon_datum *r, *l;
	struct weapon_definition *definition;
	struct weapon_magazine_definition *magazine;
	long room, from_reserve, from_loaded;
	short slot;
	int rb, rl, lb, ll;

	if (!(l = weapon_try_and_get(left)))
		return;
	/* (the weapon he holds in his right hand - in a driver's seat it is already put away: the slot's) */
	right = dw_right_weapon(unit, unit_index);
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT && (right == NONE || weapon_get(right)->definition_index != l->definition_index); slot++)
	{
		long w = unit->unit.weapon_object_indices[slot];

		if (w != NONE && w != left && weapon_try_and_get(w) && (right == NONE || weapon_get(w)->definition_index == l->definition_index))
			right = w;
	}
	if (right == NONE || !(r = weapon_try_and_get(right)))
		return;
	rb = r->weapon.magazines[0].rounds_total, rl = r->weapon.magazines[0].rounds_loaded;
	lb = l->weapon.magazines[0].rounds_total, ll = l->weapon.magazines[0].rounds_loaded;
	from_reserve = from_loaded = 0;
	definition = weapon_definition_get(r->definition_index);
	if (r->definition_index == l->definition_index && definition->weapon.magazines.count >= 1)
	{
		magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition);
		/* (this engine's rounds_total is the reserve, its maximum the reserve's: SMG 180 as R8-8) */
		room = (long)magazine->rounds_total_maximum - (long)rb;
		if (room > 0)
		{
			from_reserve = MIN(room, (long)lb);
			from_loaded = MIN(room - from_reserve, (long)ll);
			r->weapon.magazines[0].rounds_total = (short)(rb + from_reserve + from_loaded);
			l->weapon.magazines[0].rounds_total = (short)(lb - from_reserve);
			l->weapon.magazines[0].rounds_loaded = (short)(ll - from_loaded);
		}
	}
	if (dw_logging() && definition->weapon.magazines.count >= 1)
		platform_log("h2 dual wield: the right weapon's magazine definition: rounds total maximum %d, loaded maximum %d, total initial %d",
			(int)TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_total_maximum,
			(int)TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum,
			(int)TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_total_initial);
	if (dw_logging())
		platform_log("h2 dual wield %ld: unit %08lx seat top-up: right %s %d/%d, left %s %d/%d -> right %d/%d, left (dropped) %d/%d (reserve/magazine)",
			(long)game_time_get(), (unsigned long)unit_index, tag_get_name(r->definition_index), rb, rl, tag_get_name(l->definition_index), lb, ll,
			(int)r->weapon.magazines[0].rounds_total, (int)r->weapon.magazines[0].rounds_loaded,
			(int)l->weapon.magazines[0].rounds_total, (int)l->weapon.magazines[0].rounds_loaded);
}

/* (units.c unit_died) the left weapon falls with the others (INFERRED: not measured) */
void h2_dual_wield_unit_died(long unit_index)
{
	if (dual_wield_units_ever && dw_active())
		dw_let_go(unit_index, "died: dropped its left weapon");
}

/* ---------- the animation type */

/* whether the unit's graph has the weapon type in the seats a unit on foot moves between (its own, stand, crouch):
audit L-3, a label that one of them lacks would hold the unit in its seat */
static boolean dw_label_everywhere(long unit_index, char const *label)
{
	static char const *const seats[] = { "stand", "crouch" };
	int s;

	if (!unit_set_or_test_seat_and_weapon_label_h2(unit_index, NULL, label, FALSE))
		return FALSE;
	for (s = 0; s < 2; s++)
		if (!unit_set_or_test_seat_and_weapon_label_h2(unit_index, seats[s], label, FALSE))
			return FALSE;
	return TRUE;
}

/* (units.c unit_get_current_weapon_label) holding a left weapon: the graph's "dual <label>" (R7-9: the type stays the
weapon's; h2_animation.c fills its missing actions from the dual class's any), else the weapon's own label */
char const *h2_dual_wield_label(long unit_index, char const *weapon_label)
{
	static char label[40];

	if (!dual_wield_units_ever || !weapon_label || !weapon_label[0] || dual_wield_left_weapon(unit_index) == NONE)
		return weapon_label;
	if (strlen(weapon_label) + 6 <= sizeof(label))
	{
		snprintf(label, sizeof(label), "dual %s", weapon_label);
		if (dw_label_everywhere(unit_index, label))
			return label;
	}
	return weapon_label;
}

/* the unit's animation type moved to (or off) the dual class when its left weapon came (or went) */
static void dw_animation_type(long unit_index, boolean dual)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_definition *definition = unit_definition_get(unit->definition_index);
	struct animation_graph *graph;
	struct animation_graph_unit_seat *seat;
	struct animation_graph_weapon_class *weapon_class;
	struct animation_graph_weapon_type *type;
	long right;
	char const *wanted;

	if (definition->object.animation_graph.index == NONE || unit->unit.animation.state == _unit_state_user_animation ||
		unit->unit.animation.seat_index == NONE || unit->unit.animation.weapon_index == NONE ||
		unit->unit.animation.weapon_type_index == NONE)
	{
		return;
	}
	graph = animation_graph_definition_get(definition->object.animation_graph.index);
	if (unit->unit.animation.seat_index >= graph->unit_seats.count)
		return;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (unit->unit.animation.weapon_index >= seat->weapon_classes.count)
		return;
	weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index, struct animation_graph_weapon_class);
	if (unit->unit.animation.weapon_type_index >= weapon_class->weapon_types.count)
		return;
	type = TAG_BLOCK_GET_ELEMENT(&weapon_class->weapon_types, unit->unit.animation.weapon_type_index, struct animation_graph_weapon_type);
	if ((strncmp(type->label, "dual ", 5) == 0) == dual)
		return;
	if ((right = dw_right_weapon(unit, unit_index)) == NONE)
		return;
	wanted = h2_dual_wield_label(unit_index, weapon_get_label(right));
	if (dual && strncmp(wanted, "dual ", 5))
		return;
	unit_set_or_test_seat_and_weapon_label_h2(unit_index, seat->label, wanted, TRUE);
	if (dw_logging())
		platform_log("h2 dual wield %ld: unit %08lx's animation type now '%s'", (long)game_time_get(), (unsigned long)unit_index, wanted);
}

/* ---------- each update */

static void dw_test_gift(long unit_index)
{
	static long given = NONE;
	struct unit_datum *unit = unit_get(unit_index);
	long right;
	struct object_placement_data data;
	long copy;

	if (unit->unit.player_index == NONE || given == unit_index || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || dual_wield_left_weapon(unit_index) != NONE ||
		(right = dw_right_weapon(unit, unit_index)) == NONE || !dual_wield_weapon_pairs(right))
	{
		return;
	}
	given = unit_index;
	object_placement_data_new(&data, weapon_get(right)->definition_index, NONE);
	object_get_origin(unit_index, &data.position);
	if ((copy = object_new(&data)) != NONE && !dual_wield_give_left(unit_index, copy))
		object_delete(copy);
}

/* (units.c unit_update, after the right weapon's controls) the left weapon's */
void h2_dual_wield_unit_update(long unit_index)
{
	struct unit_datum *unit;
	struct dw_entry *entry;
	long left, right;
	boolean player, right_down, left_down, fire;
	word flags = 0;

	if (!dw_active())
		return;
	if (dw_test_mode() >= 2)
		dw_test_gift(unit_index);
	if (!dual_wield_units_ever)
		return;
	unit = unit_get(unit_index);
	left = dual_wield_left_weapon(unit_index);
	if (left == NONE)
	{
		if (unit->object.type == _object_type_biped)
			dw_animation_type(unit_index, FALSE);
		return;
	}
	entry = dw_entry_of(unit_index);
	if (dw_logging() && (game_time_get() % 30) == 0)
		platform_log("h2 dual wield %ld: unit %08lx (%s) holds %08lx left; seated %d, left visible %d", (long)game_time_get(),
			(unsigned long)unit_index, unit->unit.player_index != NONE ? "player" : tag_get_name(unit->definition_index), (unsigned long)left,
			unit->object.parent_object_index != NONE, !TEST_FLAG(object_get(left)->object.flags, _object_invisible_bit));
	if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		dw_let_go(unit_index, "dead: dropped its left weapon");
		return;
	}
	/* (R7-8: entering any seat drops the left weapon, its spare rounds first filling the right weapon's reserve up to
	its maximum; he gets out with the right weapon only) */
	if (unit->object.parent_object_index != NONE)
	{
		dw_top_up(unit, unit_index, left);
		dw_let_go(unit_index, "in a seat: dropped its left weapon (R7-8)");
		return;
	}
	if (TEST_FLAG(object_get(left)->object.flags, _object_invisible_bit))
		object_set_visibility(left, TRUE);
	player = unit->unit.player_index != NONE;
	/* (INFERRED, no spec rule: the right hand no longer holding a dual-wieldable weapon - dropped, or a weapon switch
	under way - lets the left one fall) */
	right = dw_right_weapon(unit, unit_index);
	if (right == NONE || !dual_wield_weapon_pairs(right) || unit->unit.desired_weapon_index != unit->unit.current_weapon_index)
	{
		if (dw_logging())
			platform_log("h2 dual wield %ld: unit %08lx right %08lx (%s) slot %d desired %d body %.2f shield %.2f", (long)game_time_get(),
				(unsigned long)unit_index, (unsigned long)right, right != NONE ? tag_get_name(weapon_get(right)->definition_index) : "-",
				(int)unit->unit.current_weapon_index, (int)unit->unit.desired_weapon_index, unit->object.body_vitality, unit->object.shield_vitality);
		dw_let_go(unit_index, "no pairing weapon in the right hand: dropped its left weapon (INFERRED)");
		dw_animation_type(unit_index, FALSE);
		return;
	}
	/* (AN-M3: the player's B drops the left weapon in the same update, then the right one strikes. INFERRED, question 9:
	an AI dual wielder keeps it - no AI melee was measured) */
	if (player && TEST_FLAG(unit->unit.control_flags, _unit_control_use_equipment_bit))
	{
		if (dw_logging())
			platform_log("h2 dual wield %ld: unit %08lx controls %04x at the strike", (long)game_time_get(), (unsigned long)unit_index,
				(unsigned)unit->unit.control_flags);
		dw_let_go(unit_index, "B: dropped its left weapon to strike");
		dw_animation_type(unit_index, FALSE);
		return;
	}
	/* (AN-D: the player's LT is the left weapon's trigger. INFERRED, question 9: the AI's one trigger fires both) */
	right_down = TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit);
	left_down = player ? TEST_FLAG(unit->unit.control_flags, _unit_control_throw_grenade_bit) : right_down;
	/* (AN-D: held RT+LT, the two guns fire one update apart; R7-9 / R-DW1: the left one first, the right one update
	later, each at its own rate after that - both pressed in the same update: the right weapon held back one update.
	The player's order is the AI's measured one: INFERRED) */
	fire = left_down;
	if (right_down && left_down && !entry->right_was && !entry->left_was && right != NONE)
	{
		word right_flags = 0;

		if (TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_reload_bit))
			right_flags |= FLAG(_weapon_control_reload_bit);
		weapon_owner_update(right, right_flags, 0.0f);
		if (dw_logging())
			platform_log("h2 dual wield %ld: unit %08lx both triggers down together: left now, right next update", (long)game_time_get(),
				(unsigned long)unit_index);
		/* (still "not down" for the next update's test, so the right trigger is given then) */
		entry->right_was = FALSE;
		entry->left_was = TRUE;
	}
	else
	{
		entry->right_was = right_down;
		entry->left_was = left_down;
	}
	if (fire)
		flags |= FLAG(_weapon_control_primary_trigger_bit);
	/* (AN-D: X reloads both at once) */
	if (TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_reload_bit))
		flags |= FLAG(_weapon_control_reload_bit);
	if (unit->object.type == _object_type_biped && ((struct biped_datum *)unit)->biped.player_melee_ticks > 0)
		flags |= FLAG(_weapon_control_user_busy_bit);
	weapon_owner_update(left, flags, fire ? 1.0f : 0.0f);
	if (dw_logging() && (left_down || right_down) && (game_time_get() % 15) == 0)
	{
		struct weapon_datum *l = weapon_get(left), *r = weapon_get(right);

		platform_log("h2 dual wield %ld: unit %08lx triggers R%d L%d: right rounds %d heat %.2f, left rounds %d heat %.2f",
			(long)game_time_get(), (unsigned long)unit_index, right_down, left_down, (int)r->weapon.magazines[0].rounds_loaded,
			r->weapon.heat, (int)l->weapon.magazines[0].rounds_loaded, l->weapon.heat);
	}
	dw_animation_type(unit_index, TRUE);
}

/* (units.c, the grenade throw) AN-D: no grenades while dual (the player's, measured; an AI's the same, INFERRED) */
boolean h2_dual_wield_holds_grenade(long unit_index)
{
	return dual_wield_units_ever && dual_wield_left_weapon(unit_index) != NONE;
}

/* ---------- the player's pick-up (INFERRED, question 8: the spec's tester never held a pairing weapon) */

/* a dual-wieldable weapon lying within ~0.54 wu of the unit's origin (R7-8) that it could hold in its left hand: a
dual-wieldable weapon in its right hand (R7-8); the unit alive, on foot, a biped with a left hand, no switch under way,
no left weapon yet (INFERRED). Read only */
static long dw_weapon_to_take(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	struct object_iterator iterator;
	struct object_datum *object;
	long right, chosen = NONE;
	real nearest = 0.54f * 0.54f; /* (R7-8: ~0.54 wu, origin to origin) */

	if (!unit || unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || dual_wield_left_weapon(unit_index) != NONE ||
		unit->unit.desired_weapon_index != unit->unit.current_weapon_index ||
		(right = dw_right_weapon(unit, unit_index)) == NONE || !dual_wield_weapon_pairs(right) || !dw_has_left_hand(unit_index))
	{
		return NONE;
	}
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real d2;

		if (object->object.parent_object_index != NONE || !TEST_FLAG(object->object.flags, _object_connected_to_map_bit) ||
			iterator.index == right)
		{
			continue;
		}
		d2 = distance_squared3d(&object->object.position, &unit->object.position);
		if (d2 < nearest && dw_definition_is_dual(object->definition_index) && unit_can_use_weapon(unit_index, iterator.index))
		{
			nearest = d2;
			chosen = iterator.index;
		}
	}
	return chosen;
}

/* (player_control.c, each update's reading of Y: `held` its updates down, 0 up) TRUE if this decides Y (*rotate,
*take). R7-8: with a dual-wieldable weapon in the right hand, Y held 8 updates within reach of a dual-wieldable weapon on
the ground takes it (*take: the action's _unit_control_dual_wield_bit, recorded and replayed with the other buttons,
done in players.c's update); walking up with Y held works. A press that took nothing switches on its release (with one
weapon carried this engine's switch does nothing, as R7-8). Holding a left weapon, Y does nothing (AN-D). Another
weapon in the right hand: Y as before (AN-W1, the switch from the press). Reads the game only. Not on a network client
(audit M-2: the host decides; its remote players' actions carry a word of buttons, so they cannot ask - not handled) */
boolean h2_dual_wield_switch_button(long unit_index, short pad, byte held, boolean *rotate, boolean *take)
{
	struct unit_datum *unit;
	long right;
	unsigned char state;

	*rotate = FALSE;
	*take = FALSE;
	if (pad < 0 || pad >= DW_PADS || !dw_active() || network_game_distributed_client())
		return FALSE;
	state = dw_pad_state[pad];
	if (held == 0)
	{
		dw_pad_state[pad] = 0;
		/* (released without a take: the switch now) */
		*rotate = state == 1;
		return state != 0;
	}
	if (unit_index == NONE || !(unit = unit_try_and_get(unit_index)))
		return FALSE;
	if (dual_wield_left_weapon(unit_index) != NONE)
	{
		dw_pad_state[pad] = 3;
		return TRUE;
	}
	if (state == 0)
	{
		/* (a press: ours only with a dual-wieldable weapon in hand) */
		right = dw_right_weapon(unit, unit_index);
		if (held > 1 || right == NONE || !dual_wield_weapon_pairs(right))
			return FALSE;
		dw_pad_state[pad] = state = 1;
	}
	if (state == 1 && held >= DW_TAKE_HOLD && dw_weapon_to_take(unit_index) != NONE)
	{
		dw_pad_state[pad] = 2;
		*take = TRUE;
		if (dw_logging())
			platform_log("h2 dual wield %ld: Y held %d updates within reach: the take asked", (long)game_time_get(), (int)held);
	}
	return TRUE;
}

/* (h2_hud.c, the dual wield prompt) the weapon on the ground Y would take into the unit's left hand now, NONE none.
Not on a network client, which cannot ask for the take (h2_dual_wield_switch_button). Read only */
long h2_dual_wield_candidate(long unit_index)
{
	if (!dw_active() || network_game_distributed_client() || unit_index == NONE)
		return NONE;
	return dw_weapon_to_take(unit_index);
}

/* (players.c, a player's action applied in the game's update) the take asked by the action's dual wield bit */
void h2_dual_wield_player_action(long player_index, long unit_index, unsigned long control_flags)
{
	long weapon;

	(void)player_index;
	if (!(control_flags & FLAG(_unit_control_dual_wield_bit)) || !dw_active() || network_game_distributed_client())
		return;
	weapon = dw_weapon_to_take(unit_index);
	/* (audit L-6: the game type's rules for a pick-up asked too) */
	if (weapon == NONE || !game_engine_picking_up(unit_index, weapon) || !dual_wield_give_left(unit_index, weapon))
	{
		dw_note("asked to take a left weapon: none taken", unit_index, weapon);
		return;
	}
}

/* ---------- after a load or a revert */

/* the table made again from the objects: a dual-wieldable weapon held by a biped (in its inventory, attached to it)
that is in none of its slots and is not its equipment is its left weapon */
void h2_dual_wield_rebuild(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long found = 0;

	dual_wield_reset();
	if (!dw_active())
		return;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long holder = object->object.parent_object_index;
		struct unit_datum *unit;
		struct dw_entry *entry;
		short slot;
		boolean in_slot = FALSE;

		if (holder == NONE || !(unit = (struct unit_datum *)object_try_and_get_and_verify_type(holder, _object_mask_biped)) ||
			!TEST_FLAG(((struct item_datum *)object)->item.flags, _item_attached_to_unit_bit) ||
			!dw_definition_is_dual(object->definition_index) || unit->unit.equipment_object_index == iterator.index ||
			!(entry = dw_entry_of(holder)))
		{
			continue;
		}
		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			in_slot |= unit->unit.weapon_object_indices[slot] == iterator.index;
		if (in_slot)
			continue;
		entry->owner = holder;
		entry->left = iterator.index;
		entry->right_was = entry->left_was = FALSE;
		dual_wield_units_ever = 1;
		found++;
	}
	if (dw_logging())
		platform_log("h2 dual wield %ld: %ld left weapons found again", (long)game_time_get(), found);
}
