/*
STUBBS_ENGINE.C

Stubbs the Zombie's engine systems, written for this engine from what the
retail game does (stubbs_engine.h). Stubbs mode only.

The special attacks: Stubbs's unit definition lists them (0x170 bytes
each, its block at 0x33C in his unit layout): flatulence, the gut grenade,
the hand and the head. Each has a cost (how many of its count one use
takes), a ready and a throw effect, a speed (world units a second) and the
object it throws. Halo's unit layout has no room for them, so each unit
definition's are noted here before stubbs_mode.c rewrites it.

The hand: black throws it. It leaves Stubbs's shoulder along his aim,
pitched up ten degrees, at the attack's speed, and the player drives it,
a small biped, while Stubbs's body (the player's origin) stands where it
was. Black again recalls it: the hand goes and the player is back in the
body. A hand that dies sends the player back the same way; the player
doesn't die.

A body the hand rides (possession, its own file: stubbs_engine_hand_rides)
is the player's for as long as it lives; black, or its death, brings the
hand home and the player back to Stubbs.

The other three, each on its own button: his flatulence (A) is its ready
effect, the gas, on Stubbs where he stands. The gut grenade (left trigger)
and the head (white) play his throw, and at its key frame the object
leaves the attack's marker: the grenade along his aim, pitched up as the
hand is, and his head rolled ahead of him with his head gone from his
shoulders. Left trigger again sets off a grenade still out. The player
rolls the head as he drives the hand; white again blows it up, and its
death (or a blow) brings him back to his body with his head grown back.
Each use takes the attack's cost from its count, as the hand's does.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "real_math.h"
#include "objects.h"
#include "model_definitions.h"
#include "units.h"
#include "biped_definitions.h"
#include "players.h"
#include "effects.h"
#include "projectiles.h"
#include "tag_files.h"
#include "saved games/game_state.h"
#include "game/game.h"
#include "stubbs_mode.h"
#include "stubbs_engine.h"
#include "../../../../linux/game/content_bytes.h"
#include "models/model_animation_definitions.h"

#ifndef HALO_CONSOLE_NO_STUBBS

/* ---------- constants */

enum
{
	/* unit_animation_start_action's actions whose slots hold Stubbs's own
	animations (stubbs_mode.c): disarm = the hand thrown, put away = the
	hand regrown */
	STUBBS_UNIT_ACTION_HAND_THROW = 1,
	STUBBS_UNIT_ACTION_HAND_BACK = 4,
	/* his head grown back: regrow-3, in Halo's unused13 slot (stubbs_mode.c) */
	STUBBS_ANIMATION_SLOT_HEAD_REGROW = 54,

	/* Stubbs's unit layout: the special attacks block */
	STUBBS_UNIT_SPECIAL_ATTACKS_OFFSET = 0x33C,
	STUBBS_SPECIAL_ATTACK_SIZE = 0x170,

	/* a special attack's fields */
	STUBBS_SPECIAL_ATTACK_COST_OFFSET = 0x06,
	STUBBS_SPECIAL_ATTACK_MAXIMUM_COUNT_OFFSET = 0x04,
	STUBBS_SPECIAL_ATTACK_INITIAL_COUNT_OFFSET = 0x08,
	STUBBS_SPECIAL_ATTACK_REGENERATION_PERIOD_OFFSET = 0x10,
	STUBBS_SPECIAL_ATTACK_REGROW_EFFECT_OFFSET = 0x2C,
	STUBBS_SPECIAL_ATTACK_READY_EFFECT_OFFSET = 0x4C,
	STUBBS_SPECIAL_ATTACK_THROW_EFFECT_OFFSET = 0x5C,
	STUBBS_SPECIAL_ATTACK_SPEED_OFFSET = 0xA8,
	STUBBS_SPECIAL_ATTACK_OBJECT_OFFSET = 0xAC,
	STUBBS_SPECIAL_ATTACK_REGION_OFFSET = 0x80,
	STUBBS_SPECIAL_ATTACK_MARKER_OFFSET = 0xBC,

	/* a thrown attack's object leaves at its animation's key frame, or
	this many ticks after the throw began when it has none */
	STUBBS_THROW_DEFAULT_TICKS = 10,

	/* where a biped's flags are: Stubbs's layout (before stubbs_mode.c's
	rewrite), Halo's (after) */
	STUBBS_BIPED_FLAGS_OFFSET = 0x464 + 0x04,
	HALO_BIPED_FLAGS_OFFSET = 0x2F0 + 0x04,
	/* units a map may have */
	MAXIMUM_STUBBS_UNITS_NOTED = 64,
	/* units with special attacks a map may have (Stubbs, his zombies) */
	MAXIMUM_STUBBS_UNIT_DEFINITIONS = 32,
	/* units whose counts differ from the full ones */
	MAXIMUM_STUBBS_UNIT_COUNTS = 16,
	MAXIMUM_STUBBS_LOCAL_PLAYERS = 4,
};

/* the hand's throw pitched up (radians: ten degrees) */
#define STUBBS_THROW_PITCH 0.17453292f
/* the head rolled by the stick: its speed (world units a second) and how
much of the way to it each tick takes */
#define STUBBS_HEAD_ROLL_SPEED 4.f
#define STUBBS_HEAD_ROLL_GRIP 0.15f

/* ---------- structures */


struct stubbs_unit_definition
{
	long definition_index;
	short special_attack_count;
	struct stubbs_special_attack special_attacks[STUBBS_MAXIMUM_SPECIAL_ATTACKS];
};

struct stubbs_unit_count
{
	long unit_index;
	char counts[STUBBS_MAXIMUM_SPECIAL_ATTACKS];
	/* brains credit toward the next one, in seconds */
	real credit[STUBBS_MAXIMUM_SPECIAL_ATTACKS];
};

struct stubbs_local_player
{
	long origin_unit_index;
	/* the unit thrown that the player drives (the hand or the head), and
	which attack it was */
	long hand_unit_index;
	short thrown_attack;
	long possessed_unit_index;
	/* a throw begun: its attack (NONE for none), the unit throwing and the
	ticks until the object leaves */
	short throw_attack;
	short throw_ticks;
	long throw_unit_index;
	/* the last gut grenade thrown, while it is out */
	long grenade_index;
};

/* a local player's buttons held at his last input (the hand's, and the
attack buttons among the unit control flags): the pad's state, not the
game's, so not in the game state */
struct stubbs_local_input
{
	boolean hand_button_down;
	unsigned long attack_buttons_down;
	/* what he pressed since the last tick, and where his stick is: read
	each frame, acted on once a tick (stubbs_engine_update), so a throw's
	timing and the head's steering are the same at any frame rate */
	boolean hand_pressed;
	unsigned long attack_pressed;
	real_vector2d throttle;
};

/* what a checkpoint or a saved game must bring back: every unit's special
attack counts (the scripts lock an attack by setting its count to none)
and each local player's body, hand and throw. In the game state, Stubbs
mode only (stubbs_engine_state_initialize) */
struct stubbs_engine_state
{
	struct stubbs_unit_count unit_counts[MAXIMUM_STUBBS_UNIT_COUNTS];
	struct stubbs_local_player local_players[MAXIMUM_STUBBS_LOCAL_PLAYERS];
};
typedef char stubbs_engine_state_size_assert[!(sizeof(struct stubbs_engine_state) & 3) ? 1 : -1];

/* ---------- globals */

static struct stubbs_unit_definition stubbs_unit_definitions[MAXIMUM_STUBBS_UNIT_DEFINITIONS];
static short stubbs_unit_definition_count;
static boolean stubbs_unit_definitions_noted;
/* (the game state's, once the game has made it; until then, and in a build
that never does, the lists outside it) */
static struct stubbs_engine_state stubbs_engine_state_outside;
static struct stubbs_unit_count *stubbs_unit_counts = stubbs_engine_state_outside.unit_counts;
static struct stubbs_local_player *stubbs_local_players = stubbs_engine_state_outside.local_players;
static struct stubbs_local_input stubbs_local_inputs[MAXIMUM_STUBBS_LOCAL_PLAYERS];
/* every biped definition noted at the map's load (already rewritten in
Halo's layout), and the thrown bipeds a player will drive */
static struct
{
	long definition_index;
	unsigned char *definition;
} stubbs_bipeds_noted[MAXIMUM_STUBBS_UNITS_NOTED];
static short stubbs_biped_noted_count;
static long stubbs_driven_bipeds[MAXIMUM_STUBBS_UNITS_NOTED];
static short stubbs_driven_biped_count;

/* ---------- private code */

static void stubbs_engine_forget_players(
	void)
{
	short index;

	for (index = 0; index < MAXIMUM_STUBBS_LOCAL_PLAYERS; index++)
	{
		stubbs_local_players[index].origin_unit_index = NONE;
		stubbs_local_players[index].hand_unit_index = NONE;
		stubbs_local_players[index].possessed_unit_index = NONE;
		stubbs_local_players[index].thrown_attack = NONE;
		stubbs_local_players[index].throw_attack = NONE;
		stubbs_local_players[index].throw_unit_index = NONE;
		stubbs_local_players[index].grenade_index = NONE;
	}
	for (index = 0; index < MAXIMUM_STUBBS_UNIT_COUNTS; index++)
		stubbs_unit_counts[index].unit_index = NONE;
}

static struct stubbs_unit_definition const *stubbs_unit_definition_get(
	long definition_index)
{
	short index;

	for (index = 0; index < stubbs_unit_definition_count; index++)
	{
		if (stubbs_unit_definitions[index].definition_index == definition_index)
			return &stubbs_unit_definitions[index];
	}
	return NULL;
}

static struct stubbs_special_attack const *stubbs_unit_special_attack_get(
	long unit_index,
	short special_attack)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct stubbs_unit_definition const *definition;

	if (!unit)
		return NULL;
	definition = stubbs_unit_definition_get(unit->definition_index);
	if (!definition || special_attack < 0 || special_attack >= definition->special_attack_count)
		return NULL;
	return &definition->special_attacks[special_attack];
}

/* the count a unit starts with for one of its special attacks, from its
definition (0 for one it hasn't) */
static short stubbs_unit_initial_count(
	long unit_index,
	short special_attack)
{
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index, special_attack);

	return attack ? attack->initial_count : 0;
}

static struct stubbs_unit_count *stubbs_unit_count_get(
	long unit_index,
	boolean add)
{
	short index;
	struct stubbs_unit_count *free_slot = NULL;

	for (index = 0; index < MAXIMUM_STUBBS_UNIT_COUNTS; index++)
	{
		struct stubbs_unit_count *count = &stubbs_unit_counts[index];

		if (count->unit_index == unit_index)
			return count;
		if (count->unit_index != NONE && !object_try_and_get(count->unit_index))
			count->unit_index = NONE;
		if (count->unit_index == NONE && !free_slot)
			free_slot = count;
	}
	if (add && free_slot)
	{
		free_slot->unit_index = unit_index;
		/* (a new unit's counts are its definition's starting ones) */
		for (index = 0; index < STUBBS_MAXIMUM_SPECIAL_ATTACKS; index++)
		{
			free_slot->counts[index] = (char)stubbs_unit_initial_count(unit_index, index);
			free_slot->credit[index] = 0.f;
		}
		return free_slot;
	}
	return NULL;
}

static boolean stubbs_unit_alive(
	long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;

	return unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
}

static long stubbs_effect_new_on_unit(
	long effect_index,
	long unit_index)
{
	if (effect_index == NONE || !object_try_and_get(unit_index))
		return NONE;
	return effect_new_from_object(effect_index, unit_index, unit_index, NONE, 1.f, 1.f, NULL, NULL);
}

static short stubbs_local_player_from_unit(
	long unit_index)
{
	short index;

	for (index = 0; index < MAXIMUM_STUBBS_LOCAL_PLAYERS; index++)
	{
		struct stubbs_local_player *local = &stubbs_local_players[index];

		if (local->origin_unit_index == unit_index || local->hand_unit_index == unit_index ||
			local->possessed_unit_index == unit_index)
		{
			return index;
		}
	}
	return NONE;
}

/* Stubbs's left arm with or without its hand, his shoulders with or
without his head: the attack's region of his model (armleft, head) has a
"~damaged" permutation, the stump, shown while that part is away */
static void stubbs_attack_region_shown(
	long unit_index,
	char const *region_name,
	boolean on_body)
{
	struct object_datum *object = object_try_and_get(unit_index);
	struct object_definition *definition;
	struct model *model;
	short region_index;

	if (!object || !region_name[0])
		return;
	definition = object_definition_get(object->definition_index);
	if (definition->object.model.index == NONE)
		return;
	model = model_definition_get(definition->object.model.index);
	for (region_index = 0; region_index < model->regions.count; region_index++)
	{
		struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);

		if (!_stricmp(region->name, region_name))
			object_permute_region(unit_index, "~damaged", region_index, !on_body);
	}
}

static void stubbs_hand_on_arm(
	long unit_index,
	boolean on_arm)
{
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index,
		_stubbs_special_attack_hand);

	stubbs_attack_region_shown(unit_index, attack && attack->region_name[0] ? attack->region_name : "armleft",
		on_arm);
}

#define stubbs_unit_play_class_animation stubbs_engine_unit_play_class_animation

static void stubbs_hand_return(
	short local_player_index,
	boolean delete_hand)
{
	struct stubbs_local_player *local = &stubbs_local_players[local_player_index];
	long hand_unit_index = local->hand_unit_index;
	short thrown_attack = local->thrown_attack;

	local->hand_unit_index = NONE;
	local->thrown_attack = NONE;
	local->possessed_unit_index = NONE;
	if (thrown_attack == _stubbs_special_attack_head)
	{
		/* (the head: the player back in his body, his head grown back; the
		count it took stays taken) */
		if (stubbs_unit_alive(local->origin_unit_index))
		{
			struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(local->origin_unit_index,
				_stubbs_special_attack_head);

			players_set_local_player_unit(local_player_index, local->origin_unit_index);
			player_control_set_facing(local_player_index, &object_get(local->origin_unit_index)->object.forward);
			if (attack)
			{
				stubbs_attack_region_shown(local->origin_unit_index, attack->region_name, TRUE);
				stubbs_effect_new_on_unit(attack->regrow_effect_index, local->origin_unit_index);
			}
			/* (his regrow-3 animation, the head grown back: stubbs_mode.c) */
			stubbs_unit_play_class_animation(local->origin_unit_index, STUBBS_ANIMATION_SLOT_HEAD_REGROW);
		}
		if (delete_hand && hand_unit_index != NONE && object_try_and_get(hand_unit_index))
			object_delete(hand_unit_index);
		stubbs_mode_log("the head is back on Stubbs");
		return;
	}
	if (stubbs_unit_alive(local->origin_unit_index))
	{
		struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(local->origin_unit_index,
			_stubbs_special_attack_hand);

		players_set_local_player_unit(local_player_index, local->origin_unit_index);
		player_control_set_facing(local_player_index, &object_get(local->origin_unit_index)->object.forward);
		stubbs_hand_on_arm(local->origin_unit_index, TRUE);
		/* (the hand regrown: his regrow-2 animation, in Halo's put-away slot) */
		unit_animation_start_action(local->origin_unit_index, STUBBS_UNIT_ACTION_HAND_BACK);
		if (attack)
			stubbs_effect_new_on_unit(attack->regrow_effect_index, local->origin_unit_index);
		/* (the hand back on his arm can be thrown again) */
		if (attack && stubbs_engine_special_attack_get_count(local->origin_unit_index,
			_stubbs_special_attack_hand) < attack->cost)
		{
			stubbs_engine_special_attack_set_count(local->origin_unit_index, _stubbs_special_attack_hand,
				attack->cost);
		}
	}
	if (delete_hand && hand_unit_index != NONE && object_try_and_get(hand_unit_index))
	{
		if (object_get(hand_unit_index)->object.parent_object_index != NONE)
			object_detach(hand_unit_index);
		object_delete(hand_unit_index);
	}
	stubbs_mode_log("the hand is back on Stubbs");
}

/* black with Stubbs's body: the hand thrown (special attack 2) */
static boolean stubbs_hand_throw(
	short local_player_index,
	long unit_index)
{
	struct stubbs_local_player *local = &stubbs_local_players[local_player_index];
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index,
		_stubbs_special_attack_hand);
	struct unit_datum *unit = unit_get(unit_index);
	struct object_placement_data placement;

	real_vector3d aim;
	real_vector3d forward;
	real_point3d head;
	real speed_per_tick;
	long hand_unit_index;

	if (!attack || attack->object_group != 'bipd' || attack->object_definition_index == NONE)
	{
		stubbs_mode_log("no hand for unit tag %08lX", (unsigned long)unit->definition_index);
		return FALSE;
	}
	if (unit->object.parent_object_index != NONE || !stubbs_unit_alive(unit_index))
		return FALSE;
	if (stubbs_engine_special_attack_get_count(unit_index, _stubbs_special_attack_hand) < attack->cost)
		return FALSE;

	unit_get_aiming_vector(unit_index, &aim);
	unit_get_camera_position(unit_index, &head);
	forward = aim;
	forward.k = 0.f;
	if (normalize3d(&forward) == 0.f)
		forward = unit->object.forward;
	/* pitched up: the aim turned toward the sky by the throw's angle */
	{
		real horizontal = (real)sqrt(aim.i * aim.i + aim.j * aim.j);
		real pitch = (real)atan2(aim.k, horizontal) + STUBBS_THROW_PITCH;

		aim.i = forward.i * (real)cos(pitch);
		aim.j = forward.j * (real)cos(pitch);
		aim.k = (real)sin(pitch);
	}

	object_placement_data_new(&placement, attack->object_definition_index, unit_index);
	placement.position.x = head.x + forward.i * 0.4f;
	placement.position.y = head.y + forward.j * 0.4f;
	placement.position.z = head.z - 0.15f;
	placement.forward = forward;
	placement.up.i = 0.f;
	placement.up.j = 0.f;
	placement.up.k = 1.f;
	speed_per_tick = attack->speed / (real)TICKS_PER_SECOND;
	placement.translational_velocity.i = unit->object.translational_velocity.i + aim.i * speed_per_tick;
	placement.translational_velocity.j = unit->object.translational_velocity.j + aim.j * speed_per_tick;
	placement.translational_velocity.k = unit->object.translational_velocity.k + aim.k * speed_per_tick;
	hand_unit_index = object_new(&placement);
	if (hand_unit_index == NONE)
	{
		stubbs_mode_log("the hand could not be made");
		return FALSE;
	}

	stubbs_engine_special_attack_set_count(unit_index, _stubbs_special_attack_hand,
		(short)(stubbs_engine_special_attack_get_count(unit_index, _stubbs_special_attack_hand) - attack->cost));
	stubbs_effect_new_on_unit(attack->ready_effect_index, unit_index);
	stubbs_effect_new_on_unit(attack->throw_effect_index, unit_index);
	/* (his throw: Stubbs's attack-2 animation, in Halo's disarm slot,
	stubbs_mode.c; the body plays it on while the player drives the hand) */
	unit_animation_start_action(unit_index, STUBBS_UNIT_ACTION_HAND_THROW);
	local->origin_unit_index = unit_index;
	local->hand_unit_index = hand_unit_index;
	local->thrown_attack = _stubbs_special_attack_hand;
	local->possessed_unit_index = NONE;
	players_set_local_player_unit(local_player_index, hand_unit_index);
	stubbs_hand_on_arm(unit_index, FALSE);
	/* (the hand looks where it flies, a little above the ground) */
	{
		real_vector3d look = forward;

		look.k = 0.25f;
		normalize3d(&look);
		player_control_set_facing(local_player_index, &look);
	}
	stubbs_mode_log("the hand thrown (%s)", tag_get_name(attack->object_definition_index));
	return TRUE;
}

/* a thrown biped the player drives (the hand) moves the way a player's
biped does, by the game's player speeds, not by its animations (the
hand's own crawl has no movement Halo's animation code reads): its
definition's "uses player physics" flag set, at its offset in the layout
the definition is in now */
static void stubbs_driven_biped_flag(
	unsigned char *definition,
	unsigned long flags_offset)
{
	unsigned long flags;

	csmemcpy(&flags, definition + flags_offset, 4);
	flags |= FLAG(_biped_uses_player_physics_bit);
	csmemcpy(definition + flags_offset, &flags, 4);
}

static void stubbs_driven_biped_add(
	long definition_index)
{
	short index;

	for (index = 0; index < stubbs_driven_biped_count; index++)
	{
		if (stubbs_driven_bipeds[index] == definition_index)
			return;
	}
	if (stubbs_driven_biped_count >= MAXIMUM_STUBBS_UNITS_NOTED)
		return;
	stubbs_driven_bipeds[stubbs_driven_biped_count++] = definition_index;
	for (index = 0; index < stubbs_biped_noted_count; index++)
	{
		if (stubbs_bipeds_noted[index].definition_index == definition_index)
			stubbs_driven_biped_flag(stubbs_bipeds_noted[index].definition, HALO_BIPED_FLAGS_OFFSET);
	}
}

/* one of the unit's animations by its weapon class slot (stubbs_mode.c
puts Stubbs's attacks in slots Halo's bipeds have but never play on their
own), played over his legs as unit_animation_start_action plays its own:
the ticks to its key frame, or NONE when the unit has no such animation */
short stubbs_engine_unit_play_class_animation(
	long unit_index,
	short slot)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_definition *unit_definition = unit_definition_get(unit->definition_index);
	struct animation_graph *graph;
	struct animation_graph_unit_seat *seat;
	struct animation_graph_weapon_class *weapon_class;
	struct animation const *animation;
	long graph_index = unit_definition->object.animation_graph.index;
	short animation_index;

	if (graph_index == NONE)
		return NONE;
	graph = animation_graph_definition_get(graph_index);
	if (!VALID_INDEX(unit->unit.animation.seat_index, graph->unit_seats.count))
		return NONE;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (!VALID_INDEX(unit->unit.animation.weapon_index, seat->weapon_classes.count))
		return NONE;
	weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index,
		struct animation_graph_weapon_class);
	if (slot >= weapon_class->animations.count)
		return NONE;
	animation_index = animation_graph_animation_index_get(&weapon_class->animations)[slot].animation_index;
	if (!VALID_INDEX(animation_index, graph->animations.count))
		return NONE;
	object_start_interpolation(unit_index, 6);
	unit->unit.animation.action_animation.index = animation_choose_random_permutation_internal(TRUE, graph_index,
		animation_index);
	unit->unit.animation.action_animation.frame_index = 0;
	/* (an action of unit_animation_start_action's numbers that only plays
	its animation: the disarm's) */
	unit->unit.animation.action = STUBBS_UNIT_ACTION_HAND_THROW;
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, unit->unit.animation.action_animation.index,
		struct animation);
	if (animation->private_key_frame_index > 0 && animation->private_key_frame_index < animation->frame_count)
		return animation->private_key_frame_index;
	return STUBBS_THROW_DEFAULT_TICKS;
}

/* where a thrown attack's object leaves the thrower: its marker, else just
in front of his eyes */
static void stubbs_attack_origin(
	long unit_index,
	struct stubbs_special_attack const *attack,
	real_vector3d const *forward,
	real_point3d *origin)
{
	struct object_marker marker;

	if (attack->marker_name[0] && object_get_marker_by_name(unit_index, attack->marker_name, &marker, 1) > 0)
	{
		*origin = marker.matrix.position;
		return;
	}
	unit_get_camera_position(unit_index, origin);
	origin->x += forward->i * 0.4f;
	origin->y += forward->j * 0.4f;
	origin->z -= 0.15f;
}

/* A with Stubbs's body: his flatulence, its ready effect (the gas and its
blast) on him, his attack-0 over his legs (animated) */
static boolean stubbs_flatulence(
	long unit_index,
	boolean animated)
{
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index,
		_stubbs_special_attack_flatulence);
	short count = stubbs_engine_special_attack_get_count(unit_index, _stubbs_special_attack_flatulence);

	if (!attack || attack->cost <= 0 || count < attack->cost)
		return FALSE;
	stubbs_engine_special_attack_set_count(unit_index, _stubbs_special_attack_flatulence,
		(short)(count - attack->cost));
	stubbs_effect_new_on_unit(attack->ready_effect_index, unit_index);
	if (animated)
		stubbs_unit_play_class_animation(unit_index, _unit_weapon_class_animation_melee_continuous);
	stubbs_mode_log("flatulence");
	return TRUE;
}

/* the gut grenade or the head begun: his throw plays, the ready effect,
and the object leaves at the throw's key frame (stubbs_attack_throw). Not
animated (a script's unit_special_attack): no throw played, and the caller
has it leave at once */
static boolean stubbs_attack_begin(
	short local_player_index,
	long unit_index,
	short special_attack,
	boolean animated)
{
	struct stubbs_local_player *local = &stubbs_local_players[local_player_index];
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index, special_attack);
	struct unit_datum *unit = unit_get(unit_index);
	unsigned long group = special_attack == _stubbs_special_attack_head ? 'vehi' : 'proj';
	short ticks = 0;

	if (!attack || attack->object_group != group || attack->object_definition_index == NONE ||
		local->throw_attack != NONE || unit->object.parent_object_index != NONE || !stubbs_unit_alive(unit_index))
	{
		return FALSE;
	}
	if (attack->cost <= 0 || stubbs_engine_special_attack_get_count(unit_index, special_attack) < attack->cost)
		return FALSE;
	if (animated)
	{
		ticks = stubbs_unit_play_class_animation(unit_index, special_attack == _stubbs_special_attack_head ?
			_unit_weapon_class_animation_drop : _unit_weapon_class_animation_throw_grenade);
	}
	stubbs_effect_new_on_unit(attack->ready_effect_index, unit_index);
	local->throw_attack = special_attack;
	local->throw_ticks = ticks > 0 ? ticks : STUBBS_THROW_DEFAULT_TICKS;
	local->throw_unit_index = unit_index;
	stubbs_mode_log("special attack %d begun at tick %ld: it leaves in %d ticks", special_attack,
		(long)game_time_get(), (int)local->throw_ticks);
	return TRUE;
}

/* the throw's key frame: the gut grenade along his aim, or his head rolled
ahead of him and the player rolling it */
static void stubbs_attack_throw(
	short local_player_index)
{
	struct stubbs_local_player *local = &stubbs_local_players[local_player_index];
	short special_attack = local->throw_attack;
	long unit_index = local->throw_unit_index;
	struct stubbs_special_attack const *attack;
	struct unit_datum *unit;
	struct object_placement_data placement;
	real_vector3d aim, forward, velocity;
	real speed_per_tick;
	long object_index;

	local->throw_attack = NONE;
	local->throw_unit_index = NONE;
	if (!stubbs_unit_alive(unit_index) || (attack = stubbs_unit_special_attack_get(unit_index, special_attack)) == NULL)
		return;
	if (stubbs_engine_special_attack_get_count(unit_index, special_attack) < attack->cost)
		return;
	unit = unit_get(unit_index);
	unit_get_aiming_vector(unit_index, &aim);
	forward = aim;
	forward.k = 0.f;
	if (normalize3d(&forward) == 0.f)
		forward = unit->object.forward;
	speed_per_tick = attack->speed / (real)TICKS_PER_SECOND;
	if (special_attack == _stubbs_special_attack_head)
	{
		/* (rolled along the ground the way he faces) */
		velocity.i = forward.i * speed_per_tick;
		velocity.j = forward.j * speed_per_tick;
		velocity.k = 0.f;
	}
	else
	{
		/* (thrown along his aim, pitched up as the hand is) */
		real horizontal = (real)sqrt(aim.i * aim.i + aim.j * aim.j);
		real pitch = (real)atan2(aim.k, horizontal) + STUBBS_THROW_PITCH;

		velocity.i = forward.i * (real)cos(pitch) * speed_per_tick;
		velocity.j = forward.j * (real)cos(pitch) * speed_per_tick;
		velocity.k = (real)sin(pitch) * speed_per_tick;
	}
	object_placement_data_new(&placement, attack->object_definition_index, unit_index);
	stubbs_attack_origin(unit_index, attack, &forward, &placement.position);
	placement.forward = forward;
	placement.up.i = 0.f;
	placement.up.j = 0.f;
	placement.up.k = 1.f;
	placement.translational_velocity.i = unit->object.translational_velocity.i + velocity.i;
	placement.translational_velocity.j = unit->object.translational_velocity.j + velocity.j;
	placement.translational_velocity.k = unit->object.translational_velocity.k + velocity.k;
	object_index = object_new(&placement);
	if (object_index == NONE)
	{
		stubbs_mode_log("special attack %d: %s could not be made", special_attack,
			tag_get_name(attack->object_definition_index));
		return;
	}
	stubbs_engine_special_attack_set_count(unit_index, special_attack,
		(short)(stubbs_engine_special_attack_get_count(unit_index, special_attack) - attack->cost));
	stubbs_effect_new_on_unit(attack->throw_effect_index, unit_index);
	if (special_attack == _stubbs_special_attack_head)
	{
		local->origin_unit_index = unit_index;
		local->hand_unit_index = object_index;
		local->thrown_attack = _stubbs_special_attack_head;
		local->possessed_unit_index = NONE;
		stubbs_attack_region_shown(unit_index, attack->region_name, FALSE);
		players_set_local_player_unit(local_player_index, object_index);
		player_control_set_facing(local_player_index, &forward);
		stubbs_mode_log("the head rolled at tick %ld (%s)", (long)game_time_get(),
			tag_get_name(attack->object_definition_index));
	}
	else
	{
		/* (its speed the attack's, not the projectile's own) */
		object_get(object_index)->object.translational_velocity = placement.translational_velocity;
		local->origin_unit_index = unit_index;
		local->grenade_index = object_index;
		stubbs_mode_log("a gut grenade thrown at tick %ld (%s)", (long)game_time_get(),
			tag_get_name(attack->object_definition_index));
	}
}

/* the head rolled by the player: the stick pushes it the way the camera
faces, toward the roll's speed (the head is a vehicle with no driver, and
Halo's vehicles move only by a driver's power) */
static void stubbs_head_roll(
	short local_player_index,
	long head_unit_index,
	real_vector2d const *throttle)
{
	struct object_datum *head = object_get(head_unit_index);
	real yaw = player_control_get_facing_angles(local_player_index)->yaw;
	real forward_i = (real)cos(yaw), forward_j = (real)sin(yaw);
	real speed = STUBBS_HEAD_ROLL_SPEED / (real)TICKS_PER_SECOND;
	real desired_i, desired_j;

	/* (let go, it rolls on as it would) */
	if (!throttle || (throttle->i == 0.f && throttle->j == 0.f))
		return;
	desired_i = (forward_i * throttle->i - forward_j * throttle->j) * speed;
	desired_j = (forward_j * throttle->i + forward_i * throttle->j) * speed;
	head->object.translational_velocity.i += (desired_i - head->object.translational_velocity.i) * STUBBS_HEAD_ROLL_GRIP;
	head->object.translational_velocity.j += (desired_j - head->object.translational_velocity.j) * STUBBS_HEAD_ROLL_GRIP;
}

/* the last gut grenade, while it is still out */
static long stubbs_grenade_out(
	struct stubbs_local_player *local)
{
	struct object_datum *object = local->grenade_index != NONE ? object_try_and_get(local->grenade_index) : NULL;
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(local->origin_unit_index,
		_stubbs_special_attack_gut_grenade);

	if (local->grenade_index != NONE &&
		(!object || !attack || object->definition_index != attack->object_definition_index))
	{
		stubbs_mode_log("the gut grenade is gone");
		local->grenade_index = NONE;
	}
	return local->grenade_index;
}

/* ---------- public code */

boolean stubbs_engine_unit_is_thrown(
	long unit_index)
{
	struct object_datum *object = unit_index != NONE ? object_try_and_get(unit_index) : NULL;
	short index;

	if (!object)
		return FALSE;
	for (index = 0; index < stubbs_driven_biped_count; index++)
	{
		if (stubbs_driven_bipeds[index] == object->definition_index)
			return TRUE;
	}
	return FALSE;
}

long stubbs_engine_hand_unit(
	short local_player_index)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_STUBBS_LOCAL_PLAYERS ||
		stubbs_local_players[local_player_index].thrown_attack != _stubbs_special_attack_hand)
	{
		return NONE;
	}
	return stubbs_local_players[local_player_index].hand_unit_index;
}

void stubbs_engine_hand_rides(
	short local_player_index,
	long unit_index)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_STUBBS_LOCAL_PLAYERS ||
		stubbs_local_players[local_player_index].hand_unit_index == NONE ||
		stubbs_local_players[local_player_index].thrown_attack != _stubbs_special_attack_hand)
	{
		return;
	}
	stubbs_local_players[local_player_index].possessed_unit_index = unit_index;
}

void stubbs_engine_note_unit_definition(
	void const *tag_instance,
	void const *definition,
	void const *tag_cache,
	unsigned long tag_data_size)
{
	unsigned char const *instance = tag_instance;
	unsigned char const *unit = definition;
	unsigned char const *base = tag_cache;
	struct stubbs_unit_definition *noted;
	long count;
	unsigned long address, offset;
	short index;

	if (!stubbs_unit_definitions_noted)
	{
		/* (stubbs_mode.c converts a map's tags once, at its load: the last
		map's units are gone. Its players and counts go with the game state:
		stubbs_engine_state_initialize_for_new_map) */
		stubbs_unit_definition_count = 0;
		stubbs_biped_noted_count = 0;
		stubbs_driven_biped_count = 0;
	}
	stubbs_unit_definitions_noted = TRUE;
	{
		long definition_index = content_s32(instance + 0x0C);
		unsigned long group = (unsigned long)content_s32(instance);

		if (group == 'bipd' && stubbs_biped_noted_count < MAXIMUM_STUBBS_UNITS_NOTED)
		{
			/* (this one is still in Stubbs's layout: rewritten after this) */
			stubbs_bipeds_noted[stubbs_biped_noted_count].definition_index = definition_index;
			stubbs_bipeds_noted[stubbs_biped_noted_count++].definition = (unsigned char *)definition;
			for (index = 0; index < stubbs_driven_biped_count; index++)
			{
				if (stubbs_driven_bipeds[index] == definition_index)
					stubbs_driven_biped_flag((unsigned char *)definition, STUBBS_BIPED_FLAGS_OFFSET);
			}
		}
	}
	count = content_s32(unit + STUBBS_UNIT_SPECIAL_ATTACKS_OFFSET);
	address = (unsigned long)content_s32(unit + STUBBS_UNIT_SPECIAL_ATTACKS_OFFSET + 4);
	if (count <= 0 || stubbs_unit_definition_count >= MAXIMUM_STUBBS_UNIT_DEFINITIONS)
		return;
	if (count > STUBBS_MAXIMUM_SPECIAL_ATTACKS)
		count = STUBBS_MAXIMUM_SPECIAL_ATTACKS;
	offset = address - STUBBS_XBOX_TAG_CACHE_BASE;
	if (address < STUBBS_XBOX_TAG_CACHE_BASE || offset > tag_data_size ||
		(unsigned long)count * STUBBS_SPECIAL_ATTACK_SIZE > tag_data_size - offset)
	{
		return;
	}

	noted = &stubbs_unit_definitions[stubbs_unit_definition_count++];
	noted->definition_index = content_s32(instance + 0x0C);
	noted->special_attack_count = (short)count;
	for (index = 0; index < count; index++)
	{
		unsigned char const *element = base + offset + index * STUBBS_SPECIAL_ATTACK_SIZE;
		struct stubbs_special_attack *attack = &noted->special_attacks[index];
		short cost;

		/* (a tag reference: its group, name, name length and tag index) */
		attack->object_group = (unsigned long)content_s32(element + STUBBS_SPECIAL_ATTACK_OBJECT_OFFSET);
		attack->object_definition_index = content_s32(element + STUBBS_SPECIAL_ATTACK_OBJECT_OFFSET + 0x0C);
		attack->regrow_effect_index = content_s32(element + STUBBS_SPECIAL_ATTACK_REGROW_EFFECT_OFFSET + 0x0C);
		attack->ready_effect_index = content_s32(element + STUBBS_SPECIAL_ATTACK_READY_EFFECT_OFFSET + 0x0C);
		attack->throw_effect_index = content_s32(element + STUBBS_SPECIAL_ATTACK_THROW_EFFECT_OFFSET + 0x0C);
		csmemcpy(&attack->speed, element + STUBBS_SPECIAL_ATTACK_SPEED_OFFSET, 4);
		csmemcpy(&cost, element + STUBBS_SPECIAL_ATTACK_COST_OFFSET, 2);
		attack->cost = cost;
		/* (the starting and the most: a byte each) */
		attack->initial_count = element[STUBBS_SPECIAL_ATTACK_INITIAL_COUNT_OFFSET];
		attack->maximum_count = element[STUBBS_SPECIAL_ATTACK_MAXIMUM_COUNT_OFFSET];
		if (attack->initial_count > attack->maximum_count)
			attack->initial_count = attack->maximum_count;
		csmemcpy(&attack->regeneration_period, element + STUBBS_SPECIAL_ATTACK_REGENERATION_PERIOD_OFFSET, 4);
		if (!(attack->regeneration_period > 0.f && attack->regeneration_period < 3600.f))
			attack->regeneration_period = 0.f;
		/* (two names, 32 characters each) */
		csmemcpy(attack->region_name, element + STUBBS_SPECIAL_ATTACK_REGION_OFFSET, sizeof(attack->region_name));
		attack->region_name[sizeof(attack->region_name) - 1] = 0;
		csmemcpy(attack->marker_name, element + STUBBS_SPECIAL_ATTACK_MARKER_OFFSET, sizeof(attack->marker_name));
		attack->marker_name[sizeof(attack->marker_name) - 1] = 0;
		if (attack->object_group == 'bipd' && attack->object_definition_index != NONE)
			stubbs_driven_biped_add(attack->object_definition_index);
	}
	stubbs_mode_log("unit tag %08lX has %ld special attacks", (unsigned long)noted->definition_index, count);
}

void stubbs_engine_state_initialize(
	void)
{
	struct stubbs_engine_state *state;

	if (!stubbs_mode_active())
		return;
	state = game_state_malloc("stubbs special attacks", "state", sizeof(*state));
	stubbs_unit_counts = state->unit_counts;
	stubbs_local_players = state->local_players;
	stubbs_engine_state_initialize_for_new_map();
	stubbs_mode_log("the special attack counts and the players' hands: in the game state");
}

void stubbs_engine_state_initialize_for_new_map(
	void)
{
	/* (a new game of a map: nobody has thrown anything, and every unit's
	counts are its definition's until a script or a throw changes them. A
	saved game loaded puts its own back over this) */
	stubbs_engine_forget_players();
	csmemset(stubbs_local_inputs, 0, sizeof(stubbs_local_inputs));
}

void stubbs_engine_tags_new_map(void)
{
	/* (the map's tags noted afresh: stubbs_mode_convert_tags) */
	stubbs_unit_definitions_noted = FALSE;
}

void stubbs_engine_player_input(
	short local_player_index,
	unsigned long *player_control_flags,
	unsigned long hand_button,
	unsigned long flatulence_button,
	unsigned long *unit_control_flags,
	real_vector2d const *throttle)
{
	struct stubbs_local_input *held;
	long player_index;
	unsigned long attack_buttons = *unit_control_flags &
		(FLAG(_unit_control_throw_grenade_bit) | FLAG(_unit_control_integrated_light_bit));

	if (local_player_index < 0 || local_player_index >= MAXIMUM_STUBBS_LOCAL_PLAYERS)
		return;
	/* (a frame only notes the presses; the tick acts on them) */
	held = &stubbs_local_inputs[local_player_index];
	if ((*player_control_flags & hand_button) && !held->hand_button_down)
		held->hand_pressed = TRUE;
	held->hand_button_down = (*player_control_flags & hand_button) != 0;
	*player_control_flags &= ~hand_button;

	/* (his flatulence is on Halo's switch weapon (B), in a body that has
	it, which has no weapons to switch; a possessed human's B is Halo's
	switch weapon still. Noted as the jump bit among the attacks, which
	the tick reads so: his own jump is Halo's, on A) */
	player_index = local_player_get_player_index(local_player_index);
	if (player_index != NONE && player_get(player_index)->unit_index != NONE &&
		stubbs_unit_special_attack_get(player_get(player_index)->unit_index, _stubbs_special_attack_flatulence))
	{
		if (*player_control_flags & flatulence_button)
			attack_buttons |= FLAG(_unit_control_jump_bit);
		*player_control_flags &= ~flatulence_button;
	}
	held->attack_pressed |= attack_buttons & ~held->attack_buttons_down;
	held->attack_buttons_down = attack_buttons;
	if (throttle)
		held->throttle = *throttle;
	else
		held->throttle.i = held->throttle.j = 0.f;
}

/* a local player's tick: what he pressed since the last one */
static void stubbs_engine_player_update(
	short local_player_index)
{
	struct stubbs_local_player *local = &stubbs_local_players[local_player_index];
	struct stubbs_local_input *held = &stubbs_local_inputs[local_player_index];
	boolean hand_pressed = held->hand_pressed;
	unsigned long attack_pressed = held->attack_pressed;
	long player_index;
	long unit_index;

	held->hand_pressed = FALSE;
	held->attack_pressed = 0;
	player_index = local_player_get_player_index(local_player_index);
	if (player_index == NONE)
		return;
	unit_index = player_get(player_index)->unit_index;

	/* a throw begun leaves at its key frame */
	if (local->throw_attack != NONE && --local->throw_ticks <= 0)
		stubbs_attack_throw(local_player_index);

	/* the hand, the head or the human gone from under the player (deleted
	by a script, a revert): back to the body */
	if (local->hand_unit_index != NONE)
	{
		if (!object_try_and_get(local->hand_unit_index) ||
			(local->possessed_unit_index != NONE && !stubbs_unit_alive(local->possessed_unit_index)))
		{
			if (unit_index == local->hand_unit_index || unit_index == local->possessed_unit_index ||
				unit_index == NONE)
			{
				stubbs_hand_return(local_player_index, TRUE);
			}
			else
			{
				local->hand_unit_index = NONE;
				local->thrown_attack = NONE;
				local->possessed_unit_index = NONE;
			}
			return;
		}
	}
	if (unit_index == NONE)
		return;

	if (local->hand_unit_index == NONE)
	{
		if (hand_pressed)
			stubbs_hand_throw(local_player_index, unit_index);
		else if (TEST_FLAG(attack_pressed, _unit_control_jump_bit))
			stubbs_flatulence(unit_index, TRUE);
		else if (TEST_FLAG(attack_pressed, _unit_control_throw_grenade_bit))
		{
			/* (again with one out: it goes off) */
			if (stubbs_grenade_out(local) != NONE)
			{
				projectile_detonate_soon(local->grenade_index);
				local->grenade_index = NONE;
				stubbs_mode_log("the gut grenade set off");
			}
			else
				stubbs_attack_begin(local_player_index, unit_index, _stubbs_special_attack_gut_grenade, TRUE);
		}
		else if (TEST_FLAG(attack_pressed, _unit_control_integrated_light_bit))
			stubbs_attack_begin(local_player_index, unit_index, _stubbs_special_attack_head, TRUE);
		return;
	}
	if (local->thrown_attack == _stubbs_special_attack_head)
	{
		if (unit_index == local->hand_unit_index)
			stubbs_head_roll(local_player_index, unit_index, &held->throttle);
		/* white or left trigger with the head rolling: it blows up (its
		death brings the player home, stubbs_engine_player_unit_died) */
		if (unit_index == local->hand_unit_index && stubbs_unit_alive(unit_index) &&
			(attack_pressed & (FLAG(_unit_control_integrated_light_bit) | FLAG(_unit_control_throw_grenade_bit))))
		{
			stubbs_mode_log("the head blown up");
			unit_kill(unit_index);
		}
		return;
	}
	/* black with the hand out, or with a body it rides: the hand home */
	if (hand_pressed && (unit_index == local->hand_unit_index || unit_index == local->possessed_unit_index))
		stubbs_hand_return(local_player_index, TRUE);
}

void stubbs_engine_update(
	void)
{
	short local_player_index;

	if (!stubbs_mode_active())
		return;
	for (local_player_index = 0; local_player_index < MAXIMUM_STUBBS_LOCAL_PLAYERS; local_player_index++)
		stubbs_engine_player_update(local_player_index);
}

boolean stubbs_engine_player_unit_died(
	long unit_index,
	long player_index)
{
	struct player_datum *player = player_get(player_index);
	short local_player_index = player->local_player_index;
	struct stubbs_local_player *local;

	if (local_player_index < 0 || local_player_index >= MAXIMUM_STUBBS_LOCAL_PLAYERS)
		return FALSE;
	local = &stubbs_local_players[local_player_index];
	if (local->hand_unit_index == NONE || unit_index == local->origin_unit_index)
		return FALSE;
	if (unit_index != local->hand_unit_index && unit_index != local->possessed_unit_index)
		return FALSE;
	if (!stubbs_unit_alive(local->origin_unit_index))
		return FALSE;
	/* (the hand killed stays where it fell, the head blown up where it
	went off; a dead human's hand comes home) */
	{
		char const *what = unit_index == local->possessed_unit_index ? "human" :
			local->thrown_attack == _stubbs_special_attack_head ? "head" : "hand";

		stubbs_hand_return(local_player_index, unit_index != local->hand_unit_index);
		stubbs_mode_log("the player's %s died: back in Stubbs's body", what);
	}
	return TRUE;
}

long stubbs_engine_player_origin_unit(
	long player_index)
{
	struct player_datum *player = player_try_and_get(player_index);
	short local_player_index;

	if (!player)
		return NONE;
	local_player_index = player->local_player_index;
	if (local_player_index >= 0 && local_player_index < MAXIMUM_STUBBS_LOCAL_PLAYERS &&
		stubbs_local_players[local_player_index].hand_unit_index != NONE &&
		object_try_and_get(stubbs_local_players[local_player_index].origin_unit_index))
	{
		return stubbs_local_players[local_player_index].origin_unit_index;
	}
	return player->unit_index;
}

boolean stubbs_engine_special_attack(
	long unit_index,
	short special_attack,
	boolean animated)
{
	short local_player_index = stubbs_local_player_from_unit(unit_index);
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index, special_attack);
	struct stubbs_local_player *local;

	if (!unit || !attack)
		return FALSE;
	if (local_player_index == NONE && unit->unit.player_index != NONE)
		local_player_index = player_get(unit->unit.player_index)->local_player_index;
	/* (a script's attack is not held back by the count: a unit with fewer
	than one use takes is given that many, and the use takes them) */
	if (attack->cost > 0 && stubbs_engine_special_attack_get_count(unit_index, special_attack) < attack->cost)
		stubbs_engine_special_attack_set_count(unit_index, special_attack, attack->cost);
	if (special_attack == _stubbs_special_attack_flatulence)
		return stubbs_flatulence(unit_index, animated);
	/* (the thrown ones are a player's: the throw and what is out are kept
	by local player) */
	if (local_player_index < 0 || local_player_index >= MAXIMUM_STUBBS_LOCAL_PLAYERS)
	{
		stubbs_mode_log("special attack %d by a script: unit 0x%04lX is no player's", special_attack,
			unit_index & 0xFFFF);
		return FALSE;
	}
	local = &stubbs_local_players[local_player_index];
	if (local->hand_unit_index != NONE || local->throw_attack != NONE)
		return FALSE;
	if (special_attack == _stubbs_special_attack_hand)
		return stubbs_hand_throw(local_player_index, unit_index);
	if (special_attack != _stubbs_special_attack_gut_grenade && special_attack != _stubbs_special_attack_head)
		return FALSE;
	if (!stubbs_attack_begin(local_player_index, unit_index, special_attack, animated))
		return FALSE;
	if (!animated)
		stubbs_attack_throw(local_player_index);
	return TRUE;
}

short stubbs_engine_special_attack_get_count(
	long unit_index,
	short special_attack)
{
	struct stubbs_unit_count *count = stubbs_unit_count_get(unit_index, FALSE);

	if (special_attack < 0 || special_attack >= STUBBS_MAXIMUM_SPECIAL_ATTACKS)
		return 0;
	/* (until a script or a throw changes them, a unit's counts are its
	definition's starting ones) */
	return count ? count->counts[special_attack] : stubbs_unit_initial_count(unit_index, special_attack);
}

short stubbs_engine_special_attack_get_maximum(
	long unit_index,
	short special_attack)
{
	struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index, special_attack);

	return attack ? attack->maximum_count : 0;
}

void stubbs_engine_special_attack_credit(
	long unit_index,
	real credit)
{
	struct stubbs_unit_count *counts = stubbs_unit_count_get(unit_index, TRUE);
	short index;

	if (!counts || !(credit > 0.f))
		return;
	for (index = 0; index < STUBBS_MAXIMUM_SPECIAL_ATTACKS; index++)
	{
		struct stubbs_special_attack const *attack = stubbs_unit_special_attack_get(unit_index, index);

		if (!attack || !(attack->regeneration_period > 0.f))
			continue;
		counts->credit[index] += credit;
		while (counts->credit[index] >= attack->regeneration_period && counts->counts[index] < attack->maximum_count)
		{
			counts->credit[index] -= attack->regeneration_period;
			counts->counts[index]++;
		}
		if (counts->counts[index] >= attack->maximum_count)
			counts->credit[index] = 0.f;
	}
}

void stubbs_engine_special_attack_set_count(
	long unit_index,
	short special_attack,
	short count)
{
	struct stubbs_unit_count *counts = stubbs_unit_count_get(unit_index, TRUE);
	short maximum = stubbs_engine_special_attack_get_maximum(unit_index, special_attack);

	if (!counts || special_attack < 0 || special_attack >= STUBBS_MAXIMUM_SPECIAL_ATTACKS)
		return;
	/* (never more than the unit can hold, as the retail game keeps it) */
	if (count > maximum)
		count = maximum;
	counts->counts[special_attack] = (char)(count < 0 ? 0 : count > 127 ? 127 : count);
}

void stubbs_engine_player_move_origin(
	long from_unit_index,
	long to_unit_index)
{
	short local_player_index = stubbs_local_player_from_unit(from_unit_index);

	if (local_player_index != NONE)
		stubbs_local_players[local_player_index].origin_unit_index = to_unit_index;
}

/* an animation graph's sound reference as Stubbs mode leaves it: Halo's
element (model_animations.c's), its unused long the effect a Stubbs graph
names in its place, or NONE (stubbs_mode.c) */
struct stubbs_animation_sound_reference
{
	struct tag_reference sound;
	long effect;
};
typedef char stubbs_animation_sound_reference_size_assert[
	sizeof(struct stubbs_animation_sound_reference) == 0x14 ? 1 : -1];

void stubbs_engine_animation_effect(
	long object_index,
	long animation_graph_index,
	struct animation_state const *state)
{
	struct animation_graph const *graph;
	struct animation const *animation;
	struct stubbs_animation_sound_reference const *reference;

	if (!stubbs_mode_active() || animation_graph_index == NONE || !state ||
		(graph = animation_graph_definition_get(animation_graph_index)) == NULL ||
		!VALID_INDEX(state->index, graph->animations.count))
	{
		return;
	}
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, state->index, struct animation);
	if (animation->sound_index == NONE || animation->private_sound_frame_index != state->frame_index ||
		!VALID_INDEX(animation->sound_index, graph->sound_references.count))
	{
		return;
	}
	reference = TAG_BLOCK_GET_ELEMENT(&graph->sound_references, animation->sound_index,
		struct stubbs_animation_sound_reference);
	if (reference->sound.index == NONE && reference->effect != NONE && reference->effect != 0)
		effect_new_from_object(reference->effect, object_index, object_index, NONE, 0.f, 0.f, NULL, NULL);
}

#endif
