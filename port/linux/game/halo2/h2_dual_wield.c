/*
H2_DUAL_WIELD.C

port (rewritten after an audit): Halo 2's dual wielding on a
Halo 2 level. Written from the clean-room spec only:
- animation.md AN-D: RT fires the right weapon, LT the left; no grenades while dual; X reloads both at once; B drops the
  left weapon and the right one strikes (AN-M3: the drop in the same update); held RT+LT, the two guns fire one update
  apart. Y drops the left weapon and keeps the right one in hand, as measured on Halo 2 (it does not switch).
- data-weapons.md DW-13: the six dual-wieldable weapons (h2_weapons.c sets this engine's flag on them).
- answers.md "Initial weapon - exceptions" 4 / ai-model.md R-IW1: the same weapon as primary and secondary = dual wield.
- answers.md (the player: Y held 8 updates within ~0.54 wu takes a weapon; a shorter press switches on
  release with two weapons carried, else nothing; entering any seat drops the left weapon after topping up the right
  one's reserve - the left's reserve, then its magazine, up to the right one's maximum reserve - and he gets
  out single-wielding); the AI (one fire decision fires both, the
  left one update before the right, each at its own rate; the stance type stays the weapon's, e.g. dual/pr, its missing
  actions falling back to dual/any - h2_animation.c).
Every rule below that was not measured on the original game is this port's own minimal stand-in, marked INFERRED. No code of the
upstream 1.2.0 lineage's dual_wield.c is used.

The left weapon is held at the unit's "left hand" marker (h2_biped.c names the Halo 2 bipeds' left hand markers so)
and is in none of the unit's weapon slots. The table here is a cache of that: after a revert it is made again from
the objects (h2_dual_wield_rebuild).

In a network game the host decides, as it does every pick-up. A client's Y held over a weapon that pairs asks its host
(_distributed_message_h2_dual_wield, a take, over its machine's stream: the player's input word has no room
for the take's bit); the
host takes it as its own player's take would, and tells its clients every unit's left weapon, whenever that changes
and twice a second. A client holds the left weapons its host says, and only those: it fires them with the triggers
as the host does, and never lets one go by itself.

On a Halo 3 level made from the player's files the same table and the same rules run: the six weapons its files flag
"can be dual wielded" pair, the left one is held at the biped's "left hand" marker, and the first-person and
third-person "dual" animations are the files'. What the files do not say is not yet measured on Halo 3, so Halo 2's
measured rules stand in there, each named below (DW_H3_...); the pad's bumpers are the exception
(h3_dual_wield_bumpers).

HALO_H2_DUAL_WIELD=0: none of it. HALO_H2_DUAL_WIELD_LOG=1: a line per change. Tests only: HALO_H2_DUAL_WIELD_TEST=2
(the player's unit given a copy of the pairing weapon in hand, once), =3 (that and h2_ai.c's =1), =4 (a host: a
client's take finds a copy of its right weapon at its feet - or, with HALO_H2_DUAL_WIELD_TEST_LEFT=<part of a tag's name>,
another weapon that pairs), =5 (a network client: its players ask every 3 seconds).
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
#include "cache/cache_files.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "models/model_animation_definitions.h"
#include "h2_level_fast.h"
#include "network_distributed.h"
#include "halo_keyboard.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean network_game_distributed_client(void);
boolean h3_level_direct_loaded(void);
void h2_dual_wield_rebuild(void);
void h2_dual_wield_reload_keys(long unit_index, boolean left, boolean right);
/* (units.c, exported for this file by HALO2 hooks there) */
void unit_drop_item_h2(long unit_index, long item_index);
boolean unit_set_or_test_seat_and_weapon_label_h2(long unit_index, char const *seat_label, char const *weapon_label, boolean change_flag);

/* ---------- state */

enum
{
	DW_TABLE_SIZE = HALO_PORT_MAXIMUM_OBJECTS_PER_MAP,
	DW_PADS = 4,
	/* (the weapon is taken 8 updates after the press; `held` counts the press's own update as 1) */
	DW_TAKE_HOLD = 9,
	/* STAND-INS on a Halo 3 level, where none of these is measured yet: Halo 2's measured values and rules.
	- the hold before a take (the same 8 updates), and the reach of a take (DW_REACH below, ~0.54 wu);
	- the strike (B) drops the left weapon in the same update, then the right one strikes; no grenade is thrown while
	  two weapons are held (the grenade control is the left weapon's trigger), nor while that trigger stays held after
	  the left weapon goes (h2_dual_wield_holds_grenade);
	- a seat entered drops the left weapon after its rounds top up the right one's reserve; death drops it;
	- both triggers pressed in one update: the left fires first, the right an update later */
	DW_H3_TAKE_HOLD = DW_TAKE_HOLD,
};

/* a take's reach, origin to origin (Halo 2's, measured: ~0.54 wu; Halo 3's stand-in) */
#define DW_REACH 0.54f

/* one entry per unit (by its absolute index) holding a left weapon */
struct dw_entry
{
	long owner;          /* the unit's datum index (NONE: free) */
	long left;           /* the left weapon's datum index */
	boolean right_was;   /* last update: the right weapon's trigger down */
	boolean left_was;    /* last update: the left weapon's trigger down (before the stagger) */
	/* the player's own reload keys for the two weapons (h2_dual_wield_reload_keys), and the update they were told in:
	while they are fresh the left weapon reloads by its own key, not by the reload control (0: X reloads both) */
	unsigned char reload_keys;
	long reload_time;
#if !defined(HALO_VITA)
	/* (the log's: each hand's rounds and battery at the last update, a shot told by their change) */
	short log_rounds[2];
	real log_age[2];
	long log_weapon[2];
#endif
};

#if defined(HALO_VITA)
/* (the Vita: the log's fields in a table of their own, made when the log is first written - 160 KB less of its
static memory: an entry for every object of the map) */
struct dw_log_entry
{
	short log_rounds[2];
	real log_age[2];
	long log_weapon[2];
};
static struct dw_log_entry *dw_log_table;
#endif

enum
{
	DW_RELOAD_LEFT = 1,   /* the left weapon's reload key is down */
	DW_RELOAD_RIGHT = 2,  /* the reload key is down: the right weapon's alone */
	/* the keys told this long ago still stand (a client's come with its input, an update or two apart) */
	DW_RELOAD_FRESH_TICKS = 3,
};

static struct dw_entry dw_table[DW_TABLE_SIZE];
int dual_wield_units_ever;

/* the Y button of each local pad: 0 not ours, 1 held with a dual-wieldable weapon in hand (no take yet), 2 the take
asked, 3 held while dual wielding */
static unsigned char dw_pad_state[DW_PADS];
/* Y is down by the keyboard's left hand key alone, not by the switch weapon button or key (halo2_mode.c) */
static boolean dw_pad_key[DW_PADS];
boolean halo2_mode_controls_dual_key(short controller_index);
unsigned long halo2_mode_controls_keys_down(short controller_index);

static void dw_net_reset(void);
static void dw_rebuild_keeping_network(void);
static void dw_network_ask(long player_index, boolean drop);
static void dw_network_ask_again(long player_index);
static void dw_client_table_hold(long unit_index);
static void dw_client_hold(long unit_index, long left);
static boolean dw_take(long unit_index);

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

/* a Halo 3 level made from the player's files: its weapons carry the same "can be dual wielded" flag */
static boolean dw_halo3(void)
{
	return h3_level_direct_loaded();
}

/* only on a Halo 2 or a Halo 3 level: a CE level never sees this table */
static boolean dw_active(void)
{
	return dw_switch_on() && (h2_scripts_level_fast() || dw_halo3());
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

	/* (a biped with no such marker would hold it at its root) */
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
	dw_net_reset();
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
	/* (the weapon readied; the combat:dual:ready animation is not started here - not built) */
	weapon_ready(weapon_index);
	dw_note("holds in its left hand", unit_index, weapon_index);
	return TRUE;
}

/* (h2_ai.c) the secondary is the primary's own weapon and that weapon is a dual-wieldable
one: made for the left hand. INFERRED: another weapon named twice stays in the inventory */
boolean h2_dual_wield_starting_pair(long primary_definition, long secondary_definition)
{
	return dw_active() && primary_definition != NONE && primary_definition == secondary_definition &&
		dw_definition_is_dual(secondary_definition);
}

/* (Halo 2) one hand's weapon is about to be dropped while the other hand holds one of its kind: the one kept takes
its rounds into its reserve - its reserve first, then its loaded magazine - until that reserve is full, and the fuller
of the two batteries */
static void dw_pool(long kept_index, long dropped_index)
{
	struct weapon_datum *kept = kept_index != NONE ? weapon_try_and_get(kept_index) : NULL;
	struct weapon_datum *dropped = dropped_index != NONE ? weapon_try_and_get(dropped_index) : NULL;
	struct weapon_definition *definition;
	long m;

	if (!kept || !dropped || kept == dropped || kept->definition_index != dropped->definition_index)
		return;
	definition = weapon_definition_get(kept->definition_index);
	for (m = 0; m < definition->weapon.magazines.count && m < 2; m++)
	{
		long maximum = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, m, struct weapon_magazine_definition)->rounds_total_maximum;
		long moved = MIN(maximum - kept->weapon.magazines[m].rounds_total, (long)dropped->weapon.magazines[m].rounds_total);

		if (moved > 0)
		{
			kept->weapon.magazines[m].rounds_total += (short)moved;
			dropped->weapon.magazines[m].rounds_total -= (short)moved;
		}
		moved = MIN(maximum - kept->weapon.magazines[m].rounds_total, (long)dropped->weapon.magazines[m].rounds_loaded);
		if (moved > 0)
		{
			kept->weapon.magazines[m].rounds_total += (short)moved;
			dropped->weapon.magazines[m].rounds_loaded -= (short)moved;
		}
	}
	if (kept->weapon.age > dropped->weapon.age)
	{
		real age = kept->weapon.age;

		kept->weapon.age = dropped->weapon.age;
		dropped->weapon.age = age;
	}
}

/* (Halo 2) a battery weapon with nothing left is gone once swapped out; one that only ran out of rounds stays there.
The host's: a client's copy goes when the host's does */
static void dw_worn_out(long weapon_index)
{
	if (weapon_get(weapon_index)->weapon.age >= 1.0f && !network_game_distributed_client())
	{
		dw_note("worn out: gone", NONE, weapon_index);
		object_delete(weapon_index);
	}
}

/* (units.c, a weapon swapped out) the same for a weapon of a single wielder: TRUE keeps an empty one there */
boolean h2_dual_wield_stays_dropped(long weapon_index)
{
	/* (Halo 2's own rule for a single wielder's weapon: a Halo 3 level keeps the engine's) */
	return dw_active() && !dw_halo3() && dual_wield_weapon_pairs(weapon_index) && weapon_get(weapon_index)->weapon.age < 1.0f;
}

/* the left weapon put away with the unit's other weapons; FALSE: no slot for it */
static boolean dw_holster_left(long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long left = dual_wield_left_weapon(unit_index);
	short slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != NONE; slot++)
		;
	if (left == NONE || slot == MAXIMUM_WEAPONS_PER_UNIT)
		return FALSE;
	dw_forget(unit_index);
	weapon_owner_update(left, 0, 0.0f);
	weapon_put_away(left, TRUE);
	object_detach(left);
	if (TEST_FLAG(object_get(left)->object.flags, _object_connected_to_map_bit))
		object_disconnect_from_map(left);
	object_set_visibility(left, FALSE);
	item_in_unit_inventory(left, unit_index);
	unit->unit.weapon_object_indices[slot] = left;
	unit->unit.weapon_last_used_at_game_time[slot] = game_time_get();
	dw_note("puts away its left weapon", unit_index, left);
	return TRUE;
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

/* the left weapon dropped by a living unit's own doing: the right one of its kind takes its rounds first */
static void dw_drop_left(long unit_index, char const *why)
{
	long left = dual_wield_left_weapon(unit_index);

	if (left == NONE)
		return;
	dw_pool(dw_right_weapon(unit_get(unit_index), unit_index), left);
	dw_let_go(unit_index, why);
	dw_worn_out(left);
}

/* (R7-8, R8-8 / animation.md AN-D) before the left weapon drops on seat entry: if it is the same weapon as the right,
its rounds go into the right weapon's reserve - its reserve first, then its loaded magazine - until that reserve is full
(SMG 180, magnum 36 - the magazine definition's maximum reserve); the right weapon's magazine is untouched. A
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
		/* (this engine's rounds_total is the reserve, its maximum the reserve's: SMG 180 as measured) */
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
else a label that one of them lacks would hold the unit in its seat */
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

/* (units.c unit_get_current_weapon_label) holding a left weapon: the graph's "dual <label>" (the type stays the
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

/* (tests) a copy of the unit's right weapon at its feet, if it pairs */
static void dw_test_place(long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_placement_data data;
	long right = dw_right_weapon(unit, unit_index);

	long definition_index;
	char const *other = getenv("HALO_H2_DUAL_WIELD_TEST_LEFT");

	if (right == NONE || !dual_wield_weapon_pairs(right))
		return;
	definition_index = weapon_get(right)->definition_index;
	/* (HALO_H2_DUAL_WIELD_TEST_LEFT=plasma_rifle: a weapon unlike the right one, the first that pairs whose tag's name
	has that in it) */
	if (other && other[0])
	{
		struct tag_iterator iterator;
		long index;

		tag_iterator_new(&iterator, WEAPON_DEFINITION_TAG);
		while ((index = tag_iterator_next(&iterator)) != NONE)
		{
			if (index != definition_index && dw_definition_is_dual(index) && strstr(tag_get_name(index), other))
			{
				definition_index = index;
				break;
			}
		}
	}
	object_placement_data_new(&data, definition_index, NONE);
	object_get_origin(unit_index, &data.position);
	object_new(&data);
}

/* (tests: HALO_H2_DUAL_WIELD_TEST=5, a network client) the host asked for the weapon nearby every 3 seconds, for each
of this machine's players holding a weapon that pairs and none in the left hand */
static void dw_test_ask(long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long right;

	if (unit->unit.player_index == NONE || game_time_get() % 90 != 0 || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || dual_wield_left_weapon(unit_index) != NONE ||
		(right = dw_right_weapon(unit, unit_index)) == NONE || !dual_wield_weapon_pairs(right) ||
		player_get(unit->unit.player_index)->local_player_index == NONE)
	{
		return;
	}
	dw_network_ask(unit->unit.player_index, FALSE);
}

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

/* (a Halo 3 level: each unit's update, and a message of the kind before it is read) the table kept true without the
Halo 2 level's own callers: cleared for another map - before anything is read from or put in it -, and made again from
the objects when the game's time went back (a revert, a new round; the takes' numbers and the host's last table stay,
since the other machines' did) */
static void dw_halo3_watch(void)
{
	static unsigned long seen_generation;
	static long seen_scenario = NONE, seen_time;
	long now = (long)game_time_get();

	if (seen_generation != halo_map_generation || seen_scenario != global_scenario_index)
	{
		seen_generation = halo_map_generation;
		seen_scenario = global_scenario_index;
		h2_dual_wield_rebuild();
	}
	else if (now < seen_time)
		dw_rebuild_keeping_network();
	seen_time = now;
}

/* (units.c unit_update, after the right weapon's controls) the left weapon's */
void h2_dual_wield_unit_update(long unit_index)
{
	struct unit_datum *unit;
	struct dw_entry *entry;
	long left, right;
	boolean player, right_down, left_down, fire, client;
	word flags = 0;

	if (!dw_active())
		return;
	if (dw_halo3())
		dw_halo3_watch();
	if (network_game_distributed_client())
	{
		if (unit_get(unit_index)->unit.player_index != NONE)
			dw_network_ask_again(unit_get(unit_index)->unit.player_index);
		dw_client_table_hold(unit_index);
	}
	if (dw_test_mode() == 5 && network_game_distributed_client())
		dw_test_ask(unit_index);
	else if (dw_test_mode() >= 2 && dw_test_mode() <= 3 && !network_game_distributed_client())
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
	/* (a network client: its host's word alone takes the left weapon away) */
	client = network_game_distributed_client();
	if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		if (!client)
			dw_let_go(unit_index, "dead: dropped its left weapon");
		return;
	}
	/* (entering any seat drops the left weapon, its spare rounds first filling the right weapon's reserve up to
	its maximum; he gets out with the right weapon only) */
	if (unit->object.parent_object_index != NONE)
	{
		if (client)
			return;
		dw_top_up(unit, unit_index, left);
		dw_let_go(unit_index, "in a seat: dropped its left weapon (R7-8)");
		return;
	}
	if (TEST_FLAG(object_get(left)->object.flags, _object_invisible_bit))
		object_set_visibility(left, TRUE);
	player = unit->unit.player_index != NONE;
	/* (INFERRED, not measured: the right hand no longer holding a dual-wieldable weapon - dropped, or a weapon switch
	under way - lets the left one fall) */
	right = dw_right_weapon(unit, unit_index);
	if (right == NONE || !dual_wield_weapon_pairs(right) || unit->unit.desired_weapon_index != unit->unit.current_weapon_index)
	{
		if (client)
			return;
		if (dw_logging())
			platform_log("h2 dual wield %ld: unit %08lx right %08lx (%s) slot %d desired %d body %.2f shield %.2f", (long)game_time_get(),
				(unsigned long)unit_index, (unsigned long)right, right != NONE ? tag_get_name(weapon_get(right)->definition_index) : "-",
				(int)unit->unit.current_weapon_index, (int)unit->unit.desired_weapon_index, unit->object.body_vitality, unit->object.shield_vitality);
		dw_drop_left(unit_index, "no pairing weapon in the right hand: dropped its left weapon (INFERRED)");
		dw_animation_type(unit_index, FALSE);
		return;
	}
	/* (the player's B drops the left weapon in the same update, then the right one strikes. INFERRED:
	an AI dual wielder keeps it - no AI melee was measured) */
	if (player && TEST_FLAG(unit->unit.control_flags, _unit_control_use_equipment_bit))
	{
		if (client)
			return;
		if (dw_logging())
			platform_log("h2 dual wield %ld: unit %08lx controls %04x at the strike", (long)game_time_get(), (unsigned long)unit_index,
				(unsigned)unit->unit.control_flags);
		dw_drop_left(unit_index, "B: dropped its left weapon to strike");
		dw_animation_type(unit_index, FALSE);
		return;
	}
	/* (the player's LT is the left weapon's trigger. INFERRED: the AI's one trigger fires both) */
	right_down = TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit);
	left_down = player ? TEST_FLAG(unit->unit.control_flags, _unit_control_throw_grenade_bit) : right_down;
	/* (held RT+LT, the two guns fire one update apart; the left one first, the right one update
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
	/* (AN-D: X reloads both at once. A keyboard player with a key for the left weapon's reload: that key reloads it,
	and the reload key the right weapon alone - this project's, Halo 2's keyboard has no such key) */
	if (entry && entry->reload_keys && (unsigned long)(game_time_get() - entry->reload_time) <= DW_RELOAD_FRESH_TICKS)
	{
		if (entry->reload_keys & DW_RELOAD_LEFT)
			flags |= FLAG(_weapon_control_reload_bit);
	}
	else if (TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_reload_bit))
		flags |= FLAG(_weapon_control_reload_bit);
	if (unit->object.type == _object_type_biped && ((struct biped_datum *)unit)->biped.player_melee_ticks > 0)
		flags |= FLAG(_weapon_control_user_busy_bit);
	weapon_owner_update(left, flags, fire ? 1.0f : 0.0f);
	if (dw_logging())
	{
		long hands[2];
		int hand;
#if defined(HALO_VITA)
		/* (no room for the table: one entry for every unit, the log's shots and reloads then less sure) */
		static struct dw_log_entry no_room;
		struct dw_log_entry *logged;

		if (!dw_log_table)
			dw_log_table = calloc(DW_TABLE_SIZE, sizeof(*dw_log_table));
		logged = dw_log_table && entry ? &dw_log_table[entry - dw_table] : &no_room;
#else
		struct dw_entry *logged = entry;
#endif

		hands[0] = right;
		hands[1] = left;
		for (hand = 0; hand < 2; hand++)
		{
			struct weapon_datum *w = weapon_get(hands[hand]);

			if (logged->log_weapon[hand] == hands[hand] &&
				(w->weapon.magazines[0].rounds_loaded < logged->log_rounds[hand] || w->weapon.age > logged->log_age[hand]))
			{
				platform_log("h2 dual wield %ld: unit %08lx shot: %s %s, rounds %d, battery %.3f", (long)game_time_get(),
					(unsigned long)unit_index, hand ? "left" : "right", tag_get_name(w->definition_index),
					(int)w->weapon.magazines[0].rounds_loaded, 1.0f - w->weapon.age);
			}
			else if (logged->log_weapon[hand] == hands[hand] && w->weapon.magazines[0].rounds_loaded > logged->log_rounds[hand])
			{
				platform_log("h2 dual wield %ld: unit %08lx reloaded: %s %s, rounds %d, reserve %d", (long)game_time_get(),
					(unsigned long)unit_index, hand ? "left" : "right", tag_get_name(w->definition_index),
					(int)w->weapon.magazines[0].rounds_loaded, (int)w->weapon.magazines[0].rounds_total);
			}
			logged->log_weapon[hand] = hands[hand];
			logged->log_rounds[hand] = w->weapon.magazines[0].rounds_loaded;
			logged->log_age[hand] = w->weapon.age;
		}
	}
	if (dw_logging() && (left_down || right_down) && (game_time_get() % 15) == 0)
	{
		struct weapon_datum *l = weapon_get(left), *r = weapon_get(right);

		platform_log("h2 dual wield %ld: unit %08lx triggers R%d L%d: right rounds %d heat %.2f, left rounds %d heat %.2f",
			(long)game_time_get(), (unsigned long)unit_index, right_down, left_down, (int)r->weapon.magazines[0].rounds_loaded,
			r->weapon.heat, (int)l->weapon.magazines[0].rounds_loaded, l->weapon.heat);
	}
	dw_animation_type(unit_index, TRUE);
}

/* LT_HOLD: a player who loses his left weapon with LT held (dropped, or gone) throws no grenade until he lets LT go,
Halo 2's rule (read in Kirk's Halo 2 decompilation, the gamepad's dual fire button; our own code): while dual LT is the
left weapon's trigger and its press is remembered; with one weapon again, LT is the grenade's only once released.
TRUE: LT held back this update */
boolean h2_dual_wield_lt_blocked(boolean dual, boolean down, boolean *held)
{
	if (dual)
	{
		*held = down;
		return TRUE;
	}
	if (*held && down)
		return TRUE;
	*held = FALSE;
	return FALSE;
}

/* (units.c, the grenade throw) no grenades while dual (the player's, measured; an AI's the same, INFERRED), nor
while LT stays held from then (LT_HOLD; HALO_H2_SPEC_DUAL_LT_HOLD=0: a grenade as soon as the left weapon is gone) */
boolean h2_dual_wield_holds_grenade(long unit_index)
{
	static struct { long unit; boolean held; } lt[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static int on = -1;
	struct unit_datum *unit;
	boolean dual;
	long slot;

	if (!dual_wield_units_ever)
		return FALSE;
	dual = dual_wield_left_weapon(unit_index) != NONE;
	if (on < 0)
	{
		char const *own = getenv("HALO_H2_SPEC_DUAL_LT_HOLD"), *all = getenv("HALO_H2_SPEC_PLAY");

		on = own && *own ? atoi(own) != 0 : !(all && *all && !atoi(all));
	}
	if (!on || !(unit = unit_try_and_get(unit_index)) || unit->unit.player_index == NONE)
		return dual;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) % HALO_PORT_MAXIMUM_NETWORK_PLAYERS;
	if (lt[slot].unit != unit_index)
		lt[slot].unit = unit_index, lt[slot].held = FALSE;
	{
		boolean blocked = h2_dual_wield_lt_blocked(dual, TEST_FLAG(unit->unit.control_flags, _unit_control_throw_grenade_bit) != 0,
			&lt[slot].held);

		if (!dual && blocked && dw_logging() && game_time_get() % 15 == 0)
			platform_log("h2 dual wield %ld: unit %08lx: LT still held from the left weapon: no grenade until it is let go", (long)game_time_get(),
				(unsigned long)unit_index);
		return blocked;
	}
}

/* ---------- the player's pick-up: each hand's answer, as retail Halo 2's (from Kirk's Halo 2 decompilation, GPL-3,
read for the rules only) */

enum
{
	/* the four answers for a weapon on the ground: picked up into the right hand (X), into the left hand (Y, dual
	wield), or swapped for the weapon the right hand (X) or the left hand (Y) holds */
	DW_PICK_RIGHT = 0,
	DW_PICK_LEFT = 1,
	DW_SWAP_RIGHT = 2,
	DW_SWAP_LEFT = 3,
};

/* a weapon's magazines' spare rounds (its reserve), and whether it is empty: a magazine that takes rounds with none
loaded and none spare, none with rounds */
static long dw_weapon_reserve(struct weapon_datum *weapon, boolean *empty)
{
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
	boolean some_empty = FALSE, some_loaded = FALSE;
	long m, reserve = 0;

	for (m = 0; m < definition->weapon.magazines.count && m < 2; m++)
	{
		struct weapon_magazine_definition *magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, m, struct weapon_magazine_definition);

		if (weapon->weapon.magazines[m].rounds_total > 0)
			reserve += weapon->weapon.magazines[m].rounds_total;
		if (magazine->rounds_total_maximum > 0 || magazine->rounds_loaded_maximum > 0)
		{
			if (weapon->weapon.magazines[m].rounds_total == 0 && weapon->weapon.magazines[m].rounds_loaded == 0)
				some_empty = TRUE;
			else
				some_loaded = TRUE;
		}
	}
	if (empty)
		*empty = some_empty && !some_loaded;
	return reserve;
}

/* which hands may take the weapon lying there (modes: DW_...), retail's rules in this engine's terms: the right
hand's weapon is the current slot's, the left hand's the table's (in no slot). A hand that holds nothing has nothing to
swap; one whose weapon is being switched takes nothing. A dual-wieldable weapon goes to the left hand only with a
dual-wieldable weapon in the right. Carrying a weapon of its kind already, a hand swaps it only for a fresher one (its
own of that kind older: retail's age), and a hand takes it only while the other hand holds a weapon. An empty weapon is
taken only by a hand whose taking adds rounds of that kind. Seated: nothing. Carrying two weapons in the slots (the
left one not counted), no hand picks up: the right hand swaps, the left keeps swapping its own. TRUE: one of the four
is yes. Read only */
static boolean dw_hand_modes(long unit_index, long weapon_index, boolean modes[4])
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	long held[2], total = 0, count = 0;
	boolean dual_wieldable, weapon_empty = FALSE, has_rounds = FALSE, carried = FALSE, dual[2];
	short slot;
	int hand;

	modes[0] = modes[1] = modes[2] = modes[3] = FALSE;
	if (!unit || !weapon || unit->object.type != _object_type_biped || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
		!unit_can_use_weapon(unit_index, weapon_index))
	{
		return FALSE;
	}
	dw_weapon_reserve(weapon, &weapon_empty);
	dual_wieldable = dw_definition_is_dual(weapon->definition_index);
	held[0] = dw_right_weapon(unit, unit_index);
	held[1] = dual_wield_left_weapon(unit_index);
	/* (the weapons of its kind carried, in the slots or the left hand: their spare rounds) */
	for (slot = 0; slot <= MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long w = slot < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot] : held[1];
		struct weapon_datum *carried_weapon = w != NONE ? weapon_try_and_get(w) : NULL;

		if (carried_weapon && carried_weapon->definition_index == weapon->definition_index)
		{
			long reserve = dw_weapon_reserve(carried_weapon, NULL);

			carried = TRUE;
			has_rounds |= reserve > 0;
			total += reserve;
		}
	}
	for (hand = 0; hand < 2; hand++)
	{
		modes[hand] = modes[hand + 2] = TRUE;
		if (held[hand] == NONE)
			modes[hand + 2] = FALSE;
		else if (hand == 0 && unit->unit.desired_weapon_index != unit->unit.current_weapon_index)
			modes[hand] = FALSE;
	}
	if (dual_wieldable)
	{
		if (held[0] == NONE || !dual_wield_weapon_pairs(held[0]) || !dw_has_left_hand(unit_index))
			modes[DW_PICK_LEFT] = modes[DW_SWAP_LEFT] = FALSE;
		dual[0] = held[1] != NONE;
		dual[1] = held[0] != NONE;
	}
	else
	{
		modes[DW_PICK_LEFT] = modes[DW_SWAP_LEFT] = FALSE;
		dual[0] = dual[1] = FALSE;
	}
	if (carried)
	{
		for (hand = 0; hand < 2; hand++)
		{
			struct weapon_datum *in_hand;

			if (!dual[hand])
				modes[hand] = FALSE;
			if (!modes[hand + 2] || !(in_hand = weapon_try_and_get(held[hand])))
				continue;
			/* (its own of that kind older than the one lying there: the swap stays) */
			if (in_hand->definition_index == weapon->definition_index && in_hand->weapon.age > weapon->weapon.age)
				continue;
			if (in_hand->definition_index == weapon->definition_index || !dual[hand])
				modes[hand] = modes[hand + 2] = FALSE;
		}
	}
	if (weapon_empty)
	{
		for (hand = 0; hand < 2; hand++)
		{
			struct weapon_datum *in_hand = held[hand] != NONE ? weapon_try_and_get(held[hand]) : NULL;

			if (!has_rounds)
				dual[hand] = FALSE;
			else if (dual[hand] && in_hand && in_hand->definition_index == weapon->definition_index &&
				dw_weapon_reserve(in_hand, NULL) == total)
			{
				dual[hand] = FALSE;
			}
			if (!dual[hand])
				modes[hand] = modes[hand + 2] = FALSE;
		}
	}
	/* (the player's own limits) */
	if (unit->object.parent_object_index != NONE)
		modes[0] = modes[1] = modes[2] = modes[3] = FALSE;
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long w = unit->unit.weapon_object_indices[slot];

		if (w != NONE && w != held[1] && weapon_try_and_get(w) &&
			!TEST_FLAG(weapon_definition_get(weapon_get(w)->definition_index)->weapon.flags, _weapon_doesnt_count_toward_maximum_bit))
		{
			count++;
		}
	}
	/* (the left weapon counts too, against a weapon that can't share the hands) */
	if (!dual_wieldable && held[1] != NONE)
		count++;
	if (count >= 2)
	{
		if (held[1] != NONE &&
			!TEST_FLAG(weapon_definition_get(weapon_get(held[1])->definition_index)->weapon.flags, _weapon_doesnt_count_toward_maximum_bit))
		{
			modes[DW_PICK_LEFT] = FALSE;
		}
		if (!TEST_FLAG(weapon_definition_get(weapon->definition_index)->weapon.flags, _weapon_doesnt_count_toward_maximum_bit))
		{
			modes[DW_PICK_RIGHT] = FALSE;
			if (held[0] != NONE &&
				TEST_FLAG(weapon_definition_get(weapon_get(held[0])->definition_index)->weapon.flags, _weapon_doesnt_count_toward_maximum_bit))
			{
				modes[DW_SWAP_RIGHT] = FALSE;
			}
		}
	}
	return modes[0] || modes[1] || modes[2] || modes[3];
}

/* (units.c unit_approve_weapon_swap) a Halo 2 dual wielder's right hand: whether it may take the weapon (1, 0), by
retail's rules for that hand; -1 not a dual wielder on a Halo 2 level (the engine's own rule, which is retail's for one
weapon in hand) */
int h2_dual_wield_approve_swap(long unit_index, long weapon_index)
{
	boolean modes[4];

	if (!dual_wield_units_ever || !dw_active() || dual_wield_left_weapon(unit_index) == NONE)
		return -1;
	dw_hand_modes(unit_index, weapon_index, modes);
	return modes[DW_PICK_RIGHT] || modes[DW_SWAP_RIGHT];
}

/* (players.c) a dual wielder's right hand is about to take the weapon lying there: its hands made ready for it as in
Halo 2. A weapon that pairs replaces the right one alone, which is put away, or dropped if another is put away
already; the left hand keeps its own. One that does not pair takes both hands: the left weapon is dropped, then the
right one put away or dropped the same way. TRUE: ready, the caller adds the weapon; FALSE: not a dual wielder */
boolean h2_dual_wield_ready_right(long unit_index, long weapon_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	boolean modes[4], pairs = dual_wield_weapon_pairs(weapon_index);
	long right, other = NONE;
	short slot;

	if (!dual_wield_units_ever || !unit || dual_wield_left_weapon(unit_index) == NONE ||
		(right = dw_right_weapon(unit, unit_index)) == NONE || !dw_hand_modes(unit_index, weapon_index, modes) ||
		(!modes[DW_PICK_RIGHT] && !modes[DW_SWAP_RIGHT]))
	{
		return FALSE;
	}
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		if (slot != unit->unit.current_weapon_index && unit->unit.weapon_object_indices[slot] != NONE)
			other = unit->unit.weapon_object_indices[slot];
	if (!pairs)
		dw_drop_left(unit_index, "takes a two-handed weapon: dropped its left weapon");
	if (pairs ? !modes[DW_PICK_RIGHT] : other != NONE)
	{
		dw_pool(dual_wield_left_weapon(unit_index), right);
		weapon_put_away(right, TRUE);
		unit_drop_weapon(unit_index, right);
		dw_note("swaps its right weapon: dropped", unit_index, right);
		dw_worn_out(right);
	}
	return TRUE;
}

/* a dual-wieldable weapon lying within ~0.54 wu of the unit's origin (R7-8) that its left hand may take or swap for
(dw_hand_modes), the unit on foot, with a left hand, no switch under way. Read only */
static long dw_weapon_to_take(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	struct object_iterator iterator;
	struct object_datum *object;
	long right, chosen = NONE;
	real nearest = DW_REACH * DW_REACH;

	if (!unit || unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
		unit->unit.desired_weapon_index != unit->unit.current_weapon_index ||
		(right = dw_right_weapon(unit, unit_index)) == NONE || !dual_wield_weapon_pairs(right) || !dw_has_left_hand(unit_index))
	{
		return NONE;
	}
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real d2;
		boolean modes[4];

		if (object->object.parent_object_index != NONE || !TEST_FLAG(object->object.flags, _object_connected_to_map_bit) ||
			iterator.index == right)
		{
			continue;
		}
		d2 = distance_squared3d(&object->object.position, &unit->object.position);
		if (d2 < nearest && dw_definition_is_dual(object->definition_index) && dw_hand_modes(unit_index, iterator.index, modes) &&
			(modes[DW_PICK_LEFT] || modes[DW_SWAP_LEFT]))
		{
			nearest = d2;
			chosen = iterator.index;
		}
	}
	return chosen;
}

/* the weapon nearby taken in the unit's left hand, if the game type lets it pick it up (the host's, or a game with no
network). As in Halo 2, a left weapon held already is put away for it, or dropped if another is put away already */
static boolean dw_take(long unit_index)
{
	long weapon = dw_weapon_to_take(unit_index);
	boolean modes[4];

	/* (audit L-6: the game type's rules for a pick-up asked too) */
	if (weapon == NONE || !game_engine_picking_up(unit_index, weapon) || !dw_has_left_hand(unit_index))
	{
		dw_note("asked to take a left weapon: none taken", unit_index, weapon);
		return FALSE;
	}
	if (dual_wield_left_weapon(unit_index) != NONE &&
		!(dw_hand_modes(unit_index, weapon, modes) && modes[DW_PICK_LEFT] && dw_holster_left(unit_index)))
		dw_drop_left(unit_index, "swaps its left weapon: dropped");
	if (!dual_wield_give_left(unit_index, weapon))
	{
		dw_note("asked to take a left weapon: none taken", unit_index, weapon);
		return FALSE;
	}
	return TRUE;
}

/* ---------- the network (_distributed_message_h2_dual_wield, network_distributed.c)

Entries of 12 bytes, little endian: kind (1), the player's controller on its machine (1: a take's), the take's number (1),
reserved (1), the unit (4: its datum index, which a client's copy shares) and its left weapon (4). The host's: a
table (kind 1) first, then a held (kind 2) entry for each unit holding a left weapon, the whole of it each time; a
client's: a take (kind 3) for one of its players, numbered, sent once over its machine's stream, its unit and the weapon
it saw (the host finds its own, and takes each number once), or a drop of its left weapon (kind 4), numbered and sent alike;
its player's own reload keys (kind 5: the number's byte is the keys down, sent each update one is). The host takes a
client's entries from that machine's stream alone (network_distributed.c: a datagram says only the address it came
from), as it does emblems and hit reports. A kind not known is passed over. */

enum
{
	DW_NET_TABLE = 1,
	DW_NET_HELD = 2,
	DW_NET_TAKE = 3,
	DW_NET_DROP = 4,
	DW_NET_RELOAD = 5,
	DW_NET_ENTRY_SIZE = 12,
	DW_NET_ENTRIES = 32,
	/* a client's take sent again in this many updates: none, since it goes over the stream, which delivers it */
	DW_NET_ASK_UPDATES = 0,
	/* the host's table told again this often without a change */
	DW_NET_REFRESH_TICKS = 15,
	DW_NET_PLAYERS = 256,
};

struct dw_net_message
{
	struct distributed_message_header header;
	unsigned char entries[DW_NET_ENTRIES][DW_NET_ENTRY_SIZE];
};

static struct dw_net_state
{
	/* (the host) the last table's checksum, and when it went */
	unsigned long sent_checksum;
	long sent_time;
	/* (a client) its players' takes' numbers; (the host) the last taken of each player */
	unsigned char asked[DW_NET_PLAYERS];
	/* (a client) the updates each player's last take is still sent in */
	unsigned char asking[DW_NET_PLAYERS];
	/* (that ask is to drop the left weapon, not a take) */
	boolean dropping[DW_NET_PLAYERS];
	/* (a client) the host's last table: a unit whose weapon it hadn't yet is given it when it has */
	long table_units[DW_NET_ENTRIES];
	long table_lefts[DW_NET_ENTRIES];
	short table_count;
	unsigned char taken[DW_NET_PLAYERS];
	boolean taken_known[DW_NET_PLAYERS];
	/* (the host) the player those were taken from (its datum index): another player in the slot counts from its own
	first take */
	long taker[DW_NET_PLAYERS];
} dw_net;

static void dw_net_reset(void)
{
	memset(&dw_net, 0, sizeof(dw_net));
}

/* the table made again from the objects, the network's numbers and the host's last table kept: a rebuild on this
machine alone must not start its takes' numbers again (the host takes each number once) */
static void dw_rebuild_keeping_network(void)
{
	static struct dw_net_state kept;

	kept = dw_net;
	h2_dual_wield_rebuild();
	dw_net = kept;
}

unsigned short h2_dual_wield_network_entry_size(void)
{
	return DW_NET_ENTRY_SIZE;
}

static void dw_net_put(unsigned char *entry, int kind, int player, int number, long unit, long left)
{
	unsigned long u = (unsigned long)unit, l = (unsigned long)left;
	int i;

	memset(entry, 0, DW_NET_ENTRY_SIZE);
	entry[0] = (unsigned char)kind;
	entry[1] = (unsigned char)player;
	entry[2] = (unsigned char)number;
	for (i = 0; i < 4; i++)
	{
		entry[4 + i] = (unsigned char)(u >> (8 * i));
		entry[8 + i] = (unsigned char)(l >> (8 * i));
	}
}

static long dw_net_long(unsigned char const *bytes)
{
	return (long)(int)((unsigned long)bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 |
		(unsigned long)bytes[3] << 24);
}

/* the machine's player at the controller (NONE: none) */
static long dw_net_player_index(long machine_index, long controller_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!player_data)
		return NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->network_player_data.machine_index == machine_index &&
			player->network_player_data.controller_index == controller_index)
		{
			return iterator.datum_index;
		}
	}
	return NONE;
}

/* (halo2/h2_net_kinds.c: a game of Halo 2 or Halo 3 mode) */
boolean h2_net_kinds_on(void);

static void dw_net_send(struct dw_net_message *message, short count, short destination)
{
	if (!h2_net_kinds_on())
		return;
	distributed_send(message, _distributed_message_h2_dual_wield, count,
		(word)(sizeof(message->header) + (size_t)count * DW_NET_ENTRY_SIZE), destination);
}

/* (a client) the host asked to give the player's unit the weapon nearby, or to let its left weapon drop */
static void dw_network_ask(long player_index, boolean drop)
{
	struct dw_net_message message;
	struct player_datum *player;
	long absolute;

	if (player_index == NONE || !(player = (struct player_datum *)datum_try_and_get(player_data, player_index)) ||
		(absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)) < 0 || absolute >= DW_NET_PLAYERS)
	{
		return;
	}
	dw_net.asked[absolute]++;
	dw_net.asking[absolute] = DW_NET_ASK_UPDATES;
	dw_net.dropping[absolute] = drop;
	dw_net_put(message.entries[0], drop ? DW_NET_DROP : DW_NET_TAKE, player->network_player_data.controller_index, dw_net.asked[absolute],
		player->unit_index, drop ? NONE : dw_weapon_to_take(player->unit_index));
	dw_net_send(&message, 1, _distributed_to_host_reliably);
	if (dw_logging())
		platform_log("h2 dual wield %ld: player %ld asks the host %s (ask %d)", (long)game_time_get(),
			absolute, drop ? "to drop its left weapon" : "for the weapon nearby", (int)dw_net.asked[absolute]);
}

/* (halo2_mode.c, a keyboard player with a key for the left weapon's reload, while he holds two weapons and a reload key is
down) the keys down: the left weapon's reload key, and the reload key, which is then the right weapon's alone. The
host's and a lone game's players' go to their unit's entry; a network client's are told to its host once an update,
over its machine's stream like its takes (the host knows the machine only from that) */
void h2_dual_wield_reload_keys(long unit_index, boolean left, boolean right)
{
	static long told_time[DW_PADS];
	unsigned char keys = (unsigned char)((left ? DW_RELOAD_LEFT : 0) | (right ? DW_RELOAD_RIGHT : 0));
	struct dw_entry *entry;
	struct unit_datum *unit;

	if (!dw_active() || !keys || unit_index == NONE || !(entry = dw_entry_of(unit_index)) || entry->owner != unit_index || entry->left == NONE)
		return;
	if ((entry->reload_keys != keys || entry->reload_time != game_time_get()) && dw_logging())
		platform_log("h2 dual wield %ld: unit %08lx reload keys:%s%s", (long)game_time_get(), (unsigned long)unit_index,
			left ? " left" : "", right ? " right alone" : "");
	entry->reload_keys = keys;
	entry->reload_time = game_time_get();
	unit = unit_get(unit_index);
	if (network_game_distributed_client() && unit->unit.player_index != NONE)
	{
		struct player_datum *player = (struct player_datum *)datum_try_and_get(player_data, unit->unit.player_index);
		struct dw_net_message message;
		long pad = player ? player->network_player_data.controller_index : NONE;

		if (pad < 0 || pad >= DW_PADS || told_time[pad] == game_time_get())
			return;
		told_time[pad] = game_time_get();
		dw_net_put(message.entries[0], DW_NET_RELOAD, (int)pad, keys, unit_index, NONE);
		dw_net_send(&message, 1, _distributed_to_host_reliably);
	}
}

/* (a client, each update of its player's unit) the player's last take again, while it is still sent */
static void dw_network_ask_again(long player_index)
{
	struct dw_net_message message;
	struct player_datum *player;
	long absolute;

	if (player_index == NONE || (absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)) < 0 || absolute >= DW_NET_PLAYERS ||
		!dw_net.asking[absolute] || !(player = (struct player_datum *)datum_try_and_get(player_data, player_index)))
	{
		return;
	}
	dw_net.asking[absolute]--;
	dw_net_put(message.entries[0], dw_net.dropping[absolute] ? DW_NET_DROP : DW_NET_TAKE, player->network_player_data.controller_index,
		dw_net.asked[absolute], player->unit_index, NONE);
	dw_net_send(&message, 1, _distributed_to_host_reliably);
}

/* (a client, each update of a unit) the left weapon its host's last table gives it, once this machine has it */
static void dw_client_table_hold(long unit_index)
{
	short i;

	for (i = 0; i < dw_net.table_count; i++)
	{
		if (dw_net.table_units[i] == unit_index)
		{
			if (dual_wield_left_weapon(unit_index) != dw_net.table_lefts[i])
				dw_client_hold(unit_index, dw_net.table_lefts[i]);
			return;
		}
	}
}

/* (the host, network_distributed.c's tick) every unit's left weapon to the clients, when it changed and twice a
second */
void h2_dual_wield_network_host_tick(void)
{
	struct dw_net_message message;
	unsigned long checksum = 0;
	short count = 1;
	long i;

	if (!dw_active() || game_connection() != _game_connection_network_server)
		return;
	dw_net_put(message.entries[0], DW_NET_TABLE, 0, 0, NONE, NONE);
	for (i = 0; i < DW_TABLE_SIZE && dual_wield_units_ever && count < DW_NET_ENTRIES; i++)
	{
		long owner = dw_table[i].owner;
		long left = owner != NONE ? dual_wield_left_weapon(owner) : NONE;

		if (left == NONE)
			continue;
		dw_net_put(message.entries[count++], DW_NET_HELD, 0, 0, owner, left);
		checksum = (checksum * 31u + (unsigned long)owner) * 31u + (unsigned long)left;
	}
	checksum = checksum * 31u + (unsigned long)count;
	if (checksum == dw_net.sent_checksum && game_time_get() - dw_net.sent_time < DW_NET_REFRESH_TICKS &&
		game_time_get() >= dw_net.sent_time)
	{
		return;
	}
	/* (a change reliably; the same again unreliably, for a client that joined since) */
	dw_net_send(&message, count, checksum != dw_net.sent_checksum ? _distributed_to_clients_reliably : _distributed_to_clients);
	dw_net.sent_checksum = checksum;
	dw_net.sent_time = game_time_get();
}

/* (a client) the unit holds the weapon in its left hand, as its host says */
static void dw_client_hold(long unit_index, long left)
{
	struct dw_entry *entry = dw_entry_of(unit_index);
	struct weapon_datum *weapon;

	if (!entry || !unit_try_and_get(unit_index) || !(weapon = weapon_try_and_get(left)) ||
		(entry->owner == unit_index && entry->left == left && weapon->object.parent_object_index == unit_index))
	{
		if (getenv("HALO_H2_DUAL_WIELD_LOG") && game_time_get() % 150 == 0)
			platform_log("h2 dual wield: client hold of %08lx by %08lx: entry %d unit %d weapon %d", (unsigned long)left,
				(unsigned long)unit_index, entry != NULL, unit_try_and_get(unit_index) != NULL, weapon_try_and_get(left) != NULL);
		return;
	}
	/* (a left-hand swap: the weapon it held goes back to the host's objects) */
	if (entry->owner == unit_index && entry->left != left)
	{
		long old_left = entry->left;

		dw_forget(unit_index);
		if (old_left != NONE && weapon_try_and_get(old_left) && object_get(old_left)->object.parent_object_index == unit_index)
			object_detach(old_left);
		dw_note("let go of its left weapon for another (its host's word)", unit_index, old_left);
	}
	/* (attached already, as the host's objects said. The host's objects give an item in a unit's inventory with no
	parent and out of the map: the attach takes it out of the map, so it goes back in first. One another unit
	holds waits for the next table) */
	if (weapon->object.parent_object_index != unit_index)
	{
		if (weapon->object.parent_object_index != NONE)
			return;
		if (!TEST_FLAG(weapon->object.flags, _object_connected_to_map_bit))
			object_reconnect_to_map(left, NULL);
		item_in_unit_inventory(left, unit_index);
		object_attach_to_marker(unit_index, "left hand", left, "");
	}
	object_set_visibility(left, TRUE);
	entry->owner = unit_index;
	entry->left = left;
	entry->right_was = entry->left_was = FALSE;
	dual_wield_units_ever = 1;
	dw_note("holds in its left hand (its host's word)", unit_index, left);
}

/* a message of the kind: the host's table on a client, a client's take on the host */
void h2_dual_wield_network_handle(void const *entries, short count, long machine_index)
{
	unsigned char const *bytes = (unsigned char const *)entries;
	short index;

	if (dw_logging() && machine_index != NONE)
		platform_log("h2 dual wield: %d entries from machine %ld (active %d, connection %d)", (int)count, machine_index,
			(int)dw_active(), (int)game_connection());
	if (!dw_active() || !h2_net_kinds_on())
		return;
	if (dw_halo3())
		dw_halo3_watch();
	if (machine_index == NONE)
	{
		boolean held[DW_TABLE_SIZE];
		boolean table = FALSE;
		long i;

		if (!network_game_distributed_client())
			return;
		memset(held, 0, sizeof(held));
		for (index = 0; index < count; index++)
		{
			unsigned char const *entry = bytes + (size_t)index * DW_NET_ENTRY_SIZE;
			long unit = dw_net_long(entry + 4), left = dw_net_long(entry + 8);
			struct dw_entry *slot;

			if (entry[0] == DW_NET_TABLE)
			{
				table = TRUE;
				dw_net.table_count = 0;
			}
			if (entry[0] != DW_NET_HELD || !table || !(slot = dw_entry_of(unit)))
				continue;
			if (dw_net.table_count < DW_NET_ENTRIES)
			{
				dw_net.table_units[dw_net.table_count] = unit;
				dw_net.table_lefts[dw_net.table_count++] = left;
			}
			dw_client_hold(unit, left);
			held[slot - dw_table] = TRUE;
		}
		/* (the units the host no longer says: their left weapons go back to the host's objects) */
		for (i = 0; table && i < DW_TABLE_SIZE && dual_wield_units_ever; i++)
		{
			long owner = dw_table[i].owner, left = dw_table[i].left;

			if (owner == NONE || held[i])
				continue;
			dw_forget(owner);
			if (left != NONE && weapon_try_and_get(left) && object_get(left)->object.parent_object_index == owner)
				object_detach(left);
			dw_note("let go of its left weapon (its host's word)", owner, left);
		}
		return;
	}
	if (game_connection() != _game_connection_network_server)
		return;
	for (index = 0; index < count; index++)
	{
		unsigned char const *entry = bytes + (size_t)index * DW_NET_ENTRY_SIZE;
		long absolute;
		long player_index;
		struct player_datum *player;

		/* (a client's player's own reload keys, for its unit's entry: the machine's own player's only) */
		if (entry[0] == DW_NET_RELOAD)
		{
			struct dw_entry *slot;

			player_index = dw_net_player_index(machine_index, entry[1]);
			player = player_index != NONE ? (struct player_datum *)datum_try_and_get(player_data, player_index) : NULL;
			if (player && player->unit_index != NONE && (slot = dw_entry_of(player->unit_index)) != NULL &&
				slot->owner == player->unit_index && slot->left != NONE)
			{
				slot->reload_keys = (unsigned char)(entry[2] & (DW_RELOAD_LEFT | DW_RELOAD_RIGHT));
				slot->reload_time = game_time_get();
			}
			continue;
		}
		if (entry[0] != DW_NET_TAKE && entry[0] != DW_NET_DROP)
			continue;
		player_index = dw_net_player_index(machine_index, entry[1]);
		absolute = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;
		if (dw_logging())
			platform_log("h2 dual wield %ld: machine %ld's take %d for its controller %d (%s)", (long)game_time_get(),
				machine_index, (int)entry[2], (int)entry[1], player_index != NONE ? "found" : "none");
		/* (a player new to its slot - the last one left, this one joined: its takes are numbered from its own first,
		not on from the last player's) */
		if (player_index != NONE && absolute >= 0 && absolute < DW_NET_PLAYERS && dw_net.taker[absolute] != player_index)
		{
			if (dw_logging() && dw_net.taken_known[absolute])
				platform_log("h2 dual wield %ld: player %ld is new to its slot: its takes count from its first", (long)game_time_get(),
					absolute);
			dw_net.taker[absolute] = player_index;
			dw_net.taken_known[absolute] = FALSE;
		}
		/* (the machine's own player only, each take once) */
		if (player_index == NONE || !(player = (struct player_datum *)datum_try_and_get(player_data, player_index)) ||
			absolute < 0 || absolute >= DW_NET_PLAYERS || player->unit_index == NONE ||
			(dw_net.taken_known[absolute] && (unsigned char)(entry[2] - dw_net.taken[absolute]) - 1u >= 127u))
		{
			continue;
		}
		dw_net.taken[absolute] = entry[2];
		dw_net.taken_known[absolute] = TRUE;
		if (dw_logging())
			platform_log("h2 dual wield %ld: machine %ld's player %ld asks for the weapon nearby (take %d)", (long)game_time_get(),
				machine_index, absolute, (int)entry[2]);
		if (entry[0] == DW_NET_DROP)
		{
			dw_drop_left(player->unit_index, "Y: dropped its left weapon");
			continue;
		}
		/* (tests: HALO_H2_DUAL_WIELD_TEST=4, a copy of its right weapon at its feet first) */
		if (dw_test_mode() == 4 && dual_wield_left_weapon(player->unit_index) == NONE && dw_weapon_to_take(player->unit_index) == NONE)
			dw_test_place(player->unit_index);
		/* (with a left weapon held: the left-hand swap) */
		dw_take(player->unit_index);
	}
}

/* (player_control.c, each update's reading of Y: `held` its updates down, 0 up) TRUE if this decides Y (*rotate,
*take). With a dual-wieldable weapon in the right hand, Y held 8 updates within reach of a dual-wieldable weapon on
the ground takes it (*take: the action's _unit_control_dual_wield_bit, recorded and replayed with the other buttons,
done in players.c's update); walking up with Y held works. A press that took nothing switches on its release (with one
weapon carried this engine's switch does nothing, as R7-8). Holding a left weapon, Y held within reach of a weapon the left hand
may take swaps the left weapon for it (Halo 2's left-hand swap); any other press drops the left weapon on its
release and keeps the right one in hand (*drop, passed on as the take is), whatever is holstered. Another
weapon in the right hand: Y as before (AN-W1, the switch from the press). Reads the game only. Not on a network client
(audit M-2: the host decides; its remote players' actions carry a word of buttons, so they cannot ask - not handled) */
boolean h2_dual_wield_switch_button(long unit_index, short pad, byte held, boolean *rotate, boolean *take, boolean *drop)
{
	struct unit_datum *unit;
	long right;
	unsigned char state;
	boolean key;

	*rotate = FALSE;
	*take = FALSE;
	*drop = FALSE;
	if (pad < 0 || pad >= DW_PADS)
		return FALSE;
	/* (the keyboard's own left hand key, halo2_mode.c: Y's takes and drops without its switch, so it decides Y every
	update it is down and the one it comes up) */
	if (held)
		dw_pad_key[pad] = halo2_mode_controls_dual_key(pad);
	key = dw_pad_key[pad];
	if (!dw_active())
	{
		if (held == 0)
			dw_pad_key[pad] = FALSE;
		return key;
	}
	state = dw_pad_state[pad];
	if (held == 0)
	{
		dw_pad_state[pad] = 0;
		dw_pad_key[pad] = FALSE;
		/* (released without a take: the switch now; dual wielding, the left weapon dropped and the right one kept) */
		*rotate = state == 1 && !key;
		if (state == 3 && dual_wield_left_weapon(unit_index) != NONE)
		{
			if (network_game_distributed_client())
				dw_network_ask(unit_get(unit_index)->unit.player_index, TRUE);
			else
				*drop = TRUE;
			if (dw_logging())
				platform_log("h2 dual wield %ld: Y while dual wielding: the left weapon's drop asked", (long)game_time_get());
		}
		return state != 0 || key;
	}
	if (unit_index == NONE || !(unit = unit_try_and_get(unit_index)))
		return key;
	if (dual_wield_left_weapon(unit_index) != NONE)
	{
		if (state == 0 || state == 3)
			dw_pad_state[pad] = state = 3;
		/* (retail's left-hand swap: Y held over a weapon the left hand may take swaps it for the left weapon; a
		shorter press drops the left weapon on its release) */
		if (state == 3 && held >= DW_TAKE_HOLD && dw_weapon_to_take(unit_index) != NONE)
		{
			dw_pad_state[pad] = 2;
			if (network_game_distributed_client())
				dw_network_ask(unit->unit.player_index, FALSE);
			else
				*take = TRUE;
			if (dw_logging())
				platform_log("h2 dual wield %ld: Y held %d updates while dual wielding: the left swap asked", (long)game_time_get(), (int)held);
		}
		return TRUE;
	}
	if (state == 0)
	{
		/* (a press: ours only with a dual-wieldable weapon in hand) */
		right = dw_right_weapon(unit, unit_index);
		if (held > 1 || right == NONE || !dual_wield_weapon_pairs(right))
			return key;
		dw_pad_state[pad] = state = 1;
	}
	if (state == 1 && held >= DW_TAKE_HOLD && dw_weapon_to_take(unit_index) != NONE)
	{
		dw_pad_state[pad] = 2;
		/* (a network client asks its host: the action's word has no room for the bit) */
		if (network_game_distributed_client())
			dw_network_ask(unit->unit.player_index, FALSE);
		else
			*take = TRUE;
		if (dw_logging())
			platform_log("h2 dual wield %ld: Y held %d updates within reach: the take asked", (long)game_time_get(), (int)held);
	}
	return TRUE;
}

/* (player_control.c, each update's reading of a pad on a Halo 3 level) Halo 3's pad has a bumper for each hand: the
left one (the grenade switch) and the right one (action and reload). With a weapon that pairs in the right hand and one
in reach on the ground, the left bumper held takes it into the left hand (*take, as Y's take); while two weapons are
held the left bumper reloads the left weapon alone and the right bumper the right one alone (h2_dual_wield_reload_keys).
STAND-IN: the bumpers' roles are Halo 3's printed controls', not measured; the hold is DW_H3_TAKE_HOLD. TRUE: the left
bumper is the left hand's this update, and switches no grenade. Not on a Halo 2 level */
boolean h3_dual_wield_bumpers(long unit_index, short pad, byte left_bumper, byte right_bumper, boolean *take)
{
	static boolean asked[DW_PADS];
	struct unit_datum *unit;
	unsigned long keys;

	*take = FALSE;
	if (pad < 0 || pad >= DW_PADS)
		return FALSE;
	/* (the keyboard's keys for the same controls are not bumpers: its reload key reloads both weapons unless the
	left one's has a key, and its left hand has its own key - halo2_mode.c) */
	keys = halo2_mode_controls_keys_down(pad);
	if (keys & (1UL << HALO_KEYBOARD_SWITCH_GRENADE))
		left_bumper = 0;
	if (keys & (1UL << HALO_KEYBOARD_RELOAD | 1UL << HALO_KEYBOARD_ACTION))
		right_bumper = 0;
	if (!left_bumper)
		asked[pad] = FALSE;
	if (!dw_active() || !dw_halo3() || unit_index == NONE || !(unit = unit_try_and_get(unit_index)))
		return FALSE;
	if (dual_wield_left_weapon(unit_index) != NONE)
	{
		/* (the hold that took the weapon is not yet a reload: the bumper let go first) */
		boolean left = left_bumper != 0 && !asked[pad];

		if (left || right_bumper)
			h2_dual_wield_reload_keys(unit_index, left, right_bumper != 0);
		return left_bumper != 0;
	}
	if (!left_bumper || dw_weapon_to_take(unit_index) == NONE)
		return FALSE;
	if (!asked[pad] && left_bumper >= DW_H3_TAKE_HOLD)
	{
		asked[pad] = TRUE;
		if (network_game_distributed_client())
			dw_network_ask(unit->unit.player_index, FALSE);
		else
			*take = TRUE;
		if (dw_logging())
			platform_log("h2 dual wield %ld: the left bumper held %d updates within reach: the take asked", (long)game_time_get(),
				(int)left_bumper);
	}
	return TRUE;
}

/* (h2_hud.c, the dual wield prompt) the weapon on the ground Y would take into the unit's left hand now, NONE none.
A network client's too: its Y asks its host for the take (h2_dual_wield_switch_button). Read only */
long h2_dual_wield_candidate(long unit_index)
{
	if (!dw_active() || unit_index == NONE)
		return NONE;
	return dw_weapon_to_take(unit_index);
}

/* (players.c, a player's action applied in the game's update) the take or the drop of the left weapon the action asks */
void h2_dual_wield_player_action(long player_index, long unit_index, unsigned long control_flags)
{
	(void)player_index;
	if (!dw_active() || network_game_distributed_client())
		return;
	if (control_flags & FLAG(_unit_control_drop_left_bit))
		dw_drop_left(unit_index, "Y: dropped its left weapon");
	if (control_flags & FLAG(_unit_control_dual_wield_bit))
		dw_take(unit_index);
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
