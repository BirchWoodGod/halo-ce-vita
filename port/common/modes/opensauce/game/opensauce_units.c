/*
OPENSAUCE_UNITS.C

OpenSauce's unit extensions (opensauce_units.h). OpenSauce 4 gives a unit's
tag a block of unit extensions (a mounted state) and each of its seats a
block of seat extensions:

- seat access: who may enter (only an enemy, only when the seat it boards
  is taken, unseen by the unit, facing it, its shield or health low, its
  actor in one of some states);
- seat boarding: a seat that boards another (the seat it targets): once in
  it, the boarder plays its seat's boarding animation, at once or once the
  target seat is empty, the unit's shield or health low or a region gone,
  and its key frames do the seat's actions (open or close the unit, an
  effect or damage on the unit or the boarded rider, the rider made to
  leave or thrown out, the boarder into the target seat);
- seat damage: what a melee from the seat hits (the unit, a region of it
  first, or the boarded rider) and what a grenade does (planted on the unit
  or the rider, some types or all not thrown);
- the rest of the seat's flags: its riders leave when the unit dies or the
  target seat empties, live on when the unit dies, are ignored by the AI in
  its other seats or by the unit's own; a unit whose seats are taken can't
  enter others;
- a mounted state: a unit with a rider in a seat that triggers it plays its
  mounted animation, can't be controlled and throws its riders off, damages
  or sets off effects on them at its key frames.

OpenSauce lets bipeds have seats too (SPV3: an Elite's shield, a Hunter's
back, the Flood wolf's rider), and the AI may be sent into them.

Ported from OpenSauce by Kornner Studios (GPL-3.0-or-later): its
units_yelo.cpp, c_unit_seat_boarding_manager.cpp,
c_unit_seat_damage_manager.cpp, unit_structures.cpp (its animation states),
ai_yelo.cpp and the hooks of Halo1_CE's Units.cpp, ObjectsYelo.cpp and
AI.cpp, to this game's own functions. Its tag layout is OpenSauce's
unit_definitions_yelo.hpp, checked against MEK's os_v4_hek unit definition
(Sigmmma, GPL-3.0). What differs here:

  - OpenSauce keeps its unit extensions in padding that Halo MCC's tools
    use for a unit's scoring type; they are read only on a map with an
    OpenSauce header, and every block's elements are checked to be in the
    loaded map's tags before they are read;
  - a boarder taken into the seat it boards is moved from its own seat
    first (OpenSauce attached it again where it sat);
  - a key frame action's taking of a powered seat gives the boarded unit's
    seat to the boarder (OpenSauce's wrote it on the boarder);
  - entering a seat stays refused for a unit's own seats and a taken seat
    whatever the other riders' teams;
  - the host decides (a local game, or a network game's host): a client
    takes the seats its host sends, with only the taken seat checked.
*/

#include "cseries.h"
#include "errors.h"
#include "opensauce_units.h"

#ifdef OPENSAUCE_UNITS

#include "opensauce.h"
#include "../../../../linux/game/ce_map_checks.h"
#include "ai/actors.h"
#include "game/game_allegiance.h"
#include "hs/hs_library_external.h"
#include "interface/first_person_weapons.h"
#include "items/projectiles.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "networking/network_game_globals.h"
#include "networking/network_server_manager.h"
#include "delta.h"
#include "game/game_globals.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "effects/effect_definitions.h"
#include "objects/objects.h"
#include "tag_files/tag_files.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* OpenSauce's animation states, past the game's (unit_structures.hpp) */
	_unit_state_opensauce_seat_boarding = NUMBER_OF_UNIT_STATES,
	_unit_state_opensauce_seat_ejecting,
	_unit_state_opensauce_unit_mounted,
	_unit_state_opensauce_unit_transforming,
	NUMBER_OF_UNIT_STATES_OPENSAUCE,

	/* and its seat animations, past the game's (model_animation_definitions.hpp) */
	_unit_seat_animation_opensauce_boarding = NUMBER_OF_UNIT_SEAT_ANIMATIONS,
	_unit_seat_animation_opensauce_ejecting,
	_unit_seat_animation_opensauce_mounted,

	/* a key frame (units_yelo.hpp) */
	_key_frame_primary = 0,
	_key_frame_secondary,
	_key_frame_final,

	/* unit_mounted_state flags, and its key frame actions' */
	_mounted_state_third_person_camera_bit = 0,
	_mounted_action_eject_mounted_units_bit = 0,
	_mounted_action_target_all_seats = 0,
	_mounted_action_target_mounted_trigger_seats,

	/* unit_seat_extensions flags */
	_seat_triggers_mounted_state_bit = 0,
	_seat_exit_on_unit_death_bit,
	_seat_exit_on_target_seat_empty_bit,
	_seat_prevent_death_when_unit_dies_bit,
	_seat_ignored_by_seated_ai_bit,
	_seat_ignored_by_mounted_ai_bit,
	_seat_cant_enter_seats_when_occupied_bit,

	/* unit_seat_access flags */
	_access_requires_target_seat_occupied_bit = 0,
	_access_enemy_access_only_bit,
	_access_restrict_by_unit_sight_bit,
	_access_restrict_by_mounting_unit_sight_bit,
	_access_restrict_by_unit_shield_bit,
	_access_restrict_by_unit_health_bit,
	_access_restrict_by_ai_state_bit,

	/* unit_seat_boarding */
	_boarding_immediate = 0,
	_boarding_delayed,
	_delay_until_empty_target_seat_bit = 0,
	_delay_until_unit_shield_threshold_bit,
	_delay_until_unit_health_threshold_bit,
	_delay_until_region_destroyed_bit,
	_vitality_source_mounted_unit = 0,
	_vitality_source_seated_unit,

	/* unit_seat_keyframe_action */
	_keyframe_action_control_powered_seat_bit = 0,
	_self_action_none = 0,
	_self_action_exit_current,
	_self_action_enter_target,
	_target_action_none = 0,
	_target_action_exit_seat,
	_target_action_eject_from_seat,
	_door_action_neither = 0,
	_door_action_open,
	_door_action_close,
	_apply_damage_none = 0,
	_apply_damage_mounted_unit,
	_apply_damage_mounted_unit_region,
	_apply_damage_seated_unit,
	_apply_effect_none = 0,
	_apply_effect_mounted_unit,
	_apply_effect_seated_unit,

	/* unit_seat_damage */
	_seat_damage_use_weapon_melee_bit = 0,
	_seat_damage_exit_after_grenade_plant_bit,
	_seat_melee_normal = 0,
	_seat_melee_mounted_unit,
	_seat_melee_target_seat_unit,
	_seat_grenade_normal = 0,
	_seat_grenade_disabled,
	_seat_grenade_plant_on_mounted_unit,
	_seat_grenade_plant_on_target_seat_unit,
	_seat_region_disable_grenades_until_destroyed_bit = 0,

	/* OpenSauce's seat flag past Halo's: the seat allows a melee */
	_unit_seat_allows_melee_bit = 20,

	/* project_yellow's gameplay flags */
	_project_yellow_prohibit_multiteam_vehicles_bit = 0,

	/* the most seats a unit has here (the game's), and riders looked at */
	MAXIMUM_OPENSAUCE_SEATS = 32,
	MAXIMUM_OPENSAUCE_BLOCK_ELEMENTS = 64,
	/* (the projectile's attached flag, projectiles.c's) */
	_projectile_attached_flag_bit = 3,
};

/* ---------- structures */

/* OpenSauce's (unit_definitions_yelo.hpp), as its tools write them */
struct opensauce_unit_camera
{
	char marker_name[TAG_STRING_LENGTH + 1];
	char submerged_marker_name[TAG_STRING_LENGTH + 1];
	real pitch_autolevel;
	real pitch_minimum;
	real pitch_maximum;
	struct tag_block camera_tracks;
};

struct opensauce_mounted_state_keyframe_action
{
	short keyframe;
	word flags;
	short target;
	short pad;
	struct tag_reference damage_effect;
	struct tag_reference effect;
	char effect_marker[TAG_STRING_LENGTH + 1];
	struct tag_block pad_blocks[2];
};

struct opensauce_mounted_state
{
	word flags;
	short pad;
	struct opensauce_unit_camera unit_camera;
	struct tag_block keyframe_actions;
	struct tag_block pad_blocks[2];
};

struct opensauce_unit_extensions
{
	struct tag_block mounted_state;
	struct tag_block pad_blocks[4];
};

struct opensauce_seat_keyframe_action
{
	short keyframe;
	word flags;
	short self_seat_action;
	short target_seat_unit_action;
	short unit_door_action;
	short pad;
	short apply_damage_to;
	short region_index;
	char region_name[TAG_STRING_LENGTH + 1];
	struct tag_reference damage_effect;
	short apply_effect_to;
	short pad2;
	struct tag_reference effect;
	char effect_marker[TAG_STRING_LENGTH + 1];
	struct tag_block pad_blocks[3];
};

struct opensauce_seat_boarding
{
	short boarding_type;
	word delay_until;
	short unit_vitality_source;
	short pad;
	real unit_shield_threshold;
	real unit_health_threshold;
	short pad2;
	short region_index;
	char region_name[TAG_STRING_LENGTH + 1];
	struct tag_block pad_blocks[2];
	struct tag_block keyframe_actions;
	struct tag_block pad_blocks2[2];
};

struct opensauce_seat_damage
{
	word flags;
	short melee;
	struct tag_reference melee_damage_effect;
	short grenade;
	word disabled_grenade_types;
	real grenade_detonation_time_scale;
	char grenade_marker[TAG_STRING_LENGTH + 1];
	word region_flags;
	short region_index;
	char region_name[TAG_STRING_LENGTH + 1];
	struct tag_reference region_damage_effect;
	struct tag_block pad_blocks[2];
};

struct opensauce_seat_access
{
	word flags;
	short pad;
	real unit_sight_angle;
	char unit_sight_marker[TAG_STRING_LENGTH + 1];
	real mounting_unit_sight_angle;
	char mounting_unit_sight_marker[TAG_STRING_LENGTH + 1];
	real unit_shield_threshold;
	real unit_health_threshold;
	word permitted_ai_states;
	short pad2;
	struct tag_block pad_blocks[3];
};

struct opensauce_seat_extensions
{
	word flags;
	short target_seat_index;
	struct tag_block seat_targeting_seats;
	struct tag_block seat_access;
	struct tag_block seat_boarding;
	struct tag_block seat_damage;
	struct tag_block pad_blocks[4];
};

typedef char verify_opensauce_mounted_state_keyframe_action_size[
	sizeof(struct opensauce_mounted_state_keyframe_action) == 0x60 ? 1 : -1];
typedef char verify_opensauce_mounted_state_size[sizeof(struct opensauce_mounted_state) == 0x80 ? 1 : -1];
typedef char verify_opensauce_unit_extensions_size[sizeof(struct opensauce_unit_extensions) == 0x3C ? 1 : -1];
typedef char verify_opensauce_seat_keyframe_action_size[
	sizeof(struct opensauce_seat_keyframe_action) == 0x98 ? 1 : -1];
typedef char verify_opensauce_seat_boarding_size[sizeof(struct opensauce_seat_boarding) == 0x70 ? 1 : -1];
typedef char verify_opensauce_seat_damage_size[sizeof(struct opensauce_seat_damage) == 0x88 ? 1 : -1];
typedef char verify_opensauce_seat_access_size[sizeof(struct opensauce_seat_access) == 0x7C ? 1 : -1];
typedef char verify_opensauce_seat_extensions_size[sizeof(struct opensauce_seat_extensions) == 0x64 ? 1 : -1];
/* (the unit's extensions where Halo has 12 bytes unused after its blip type,
and a seat's where Halo has 20 after its built-in gunner) */
typedef char verify_unit_extensions_room[sizeof(((struct _unit_definition *)0)->unused) == 12 ? 1 : -1];
typedef char verify_seat_extensions_room[sizeof(((struct unit_seat *)0)->unused3) == 20 ? 1 : -1];

/* ---------- globals */

/* (what a map's units did with their extensions, said a few times a map) */
static struct
{
	long logged;
	long biped_riders;
	long no_animation_unit;
} units_globals = { 0, 0, NONE };

enum
{
	MAXIMUM_UNITS_LOGGED = 48,
};

/* ---------- private code */

static void units_log(
	char const *format,
	...)
{
	char text[256];
	va_list arguments;

	if (units_globals.logged >= MAXIMUM_UNITS_LOGGED)
		return;
	if (++units_globals.logged == MAXIMUM_UNITS_LOGGED)
	{
		error(_error_silent, "OpenSauce units: (no more said this map)");
		return;
	}
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "OpenSauce units: %s", text);
}

static char const *units_name(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	char const *name;

	if (!unit)
		return "(none)";
	name = tag_get_name(unit->definition_index);
	if (name && strrchr(name, '\\'))
		name = strrchr(name, '\\') + 1;
	return name ? name : "(unnamed)";
}

static boolean units_decide_here(
	void)
{
	return !network_game_distributed_client();
}

/* a block's elements, if it has between 1 and maximum of them and all of
them are in the loaded map's tags */
static void const *units_block_elements(
	struct tag_block const *block,
	unsigned long element_size,
	long maximum,
	long *count)
{
	void const *elements;

	*count = 0;
	if (block->count <= 0 || block->count > maximum)
		return NULL;
	elements = ce_loaded_pointer((unsigned long)(size_t)block->address, (unsigned long)block->count * element_size);
	if (elements)
		*count = block->count;
	return elements;
}

/* the one element of a block OpenSauce allows one of (a count of 1) */
static void const *units_block_single(
	struct tag_block const *block,
	unsigned long element_size)
{
	long count;

	if (block->count != 1)
		return NULL;
	return units_block_elements(block, element_size, 1, &count);
}

#define UNITS_BLOCK_SINGLE(block, type) ((type const *)units_block_single((block), sizeof(type)))

static struct unit_definition *units_definition(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);

	return unit ? unit_definition_get(unit->definition_index) : NULL;
}

static short units_seat_count(
	long unit_index)
{
	struct unit_definition *definition = units_definition(unit_index);

	return definition ? (short)MIN(definition->unit.seats.count, MAXIMUM_OPENSAUCE_SEATS) : 0;
}

/* GetUnitExtensionDefinition */
static struct opensauce_unit_extensions const *units_unit_extension(
	long unit_index)
{
	struct unit_definition *definition = units_definition(unit_index);

	if (!definition)
		return NULL;
	return UNITS_BLOCK_SINGLE((struct tag_block const *)definition->unit.unused, struct opensauce_unit_extensions);
}

/* GetSeatDefinition */
static struct unit_seat const *units_seat(
	long unit_index,
	short seat_index)
{
	struct unit_definition *definition;

	if (seat_index < 0)
		return NULL;
	definition = units_definition(unit_index);
	if (!definition || seat_index >= definition->unit.seats.count)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
}

/* GetSeatExtensionDefinition */
static struct opensauce_seat_extensions const *units_seat_extension(
	long unit_index,
	short seat_index)
{
	struct unit_seat const *seat = units_seat(unit_index, seat_index);

	if (!seat)
		return NULL;
	return UNITS_BLOCK_SINGLE((struct tag_block const *)seat->unused3, struct opensauce_seat_extensions);
}

/* GetUnitInSeat: the unit riding a seat of unit_index's */
static long units_unit_in_seat(
	long unit_index,
	short seat_index)
{
	struct object_datum *object = object_try_and_get(unit_index);
	long child_index;
	short guard = 0;

	if (!object || seat_index < 0)
		return NONE;
	for (child_index = object->object.first_child_object_index;
		child_index != NONE && guard < 1024;
		child_index = object_get(child_index)->object.next_object_index, guard++)
	{
		struct unit_datum *child = unit_try_and_get(child_index);

		if (child && child->unit.parent_seat_index == seat_index)
			return child_index;
	}
	return NONE;
}

static boolean units_seated(
	struct unit_datum const *unit)
{
	return unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE;
}

/* ---------- private code: unit actions */

static void units_apply_effect(
	long unit_index,
	struct tag_reference const *effect,
	char const *effect_marker)
{
	char marker[TAG_STRING_LENGTH + 1];

	/* (a handle read from the unit tag's padding: a loaded effect, or none) */
	if (!opensauce_map_tag_is_group(effect->index, EFFECT_DEFINITION_TAG))
		return;
	snprintf(marker, sizeof(marker), "%.32s", effect_marker);
	hs_effect_new_from_object_marker(effect->index, unit_index, marker);
}

static void units_apply_damage(
	long unit_index,
	long target_unit_index,
	long damage_effect_index,
	short region_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct unit_datum *target = unit_try_and_get(target_unit_index);
	struct damage_data damage;

	/* (a handle read from the unit tag's padding: a loaded damage effect,
	or none) */
	if (!unit || !target || !opensauce_map_tag_is_group(damage_effect_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return;
	damage_data_new(&damage, damage_effect_index);
	damage.owner_player_index = unit->unit.player_index;
	damage.owner_object_index = unit_index;
	damage.owner_team_index = unit->object.owner_team_index;
	damage.location = target->object.location;
	damage.origin = target->object.position;
	damage.epicenter = target->object.position;
	/* (OpenSauce's "affect target only") */
	SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
	object_cause_damage(&damage, target_unit_index, NONE, region_index, NONE, NULL);
}

static void units_exit_from_seat(
	long unit_index,
	boolean force_state,
	boolean force_exit)
{
	if (!unit_try_and_get(unit_index))
		return;
	if (force_exit)
	{
		unit_exit_seat_end(unit_index);
		return;
	}
	if (force_state)
		unit_animation_set_state_external(unit_index, _unit_state_idle);
	if (!unit_try_and_exit_seat(unit_index))
		unit_exit_seat_end(unit_index);
}

static boolean units_start_animation(
	long unit_index,
	short seat_animation);

static void units_eject_from_seat(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);

	if (!unit)
		return;
	if (units_start_animation(unit_index, _unit_seat_animation_opensauce_ejecting))
		unit->unit.animation.state = _unit_state_opensauce_seat_ejecting;
	else
		units_exit_from_seat(unit_index, TRUE, FALSE);
}

/* the boarder into the seat it boards: whoever is in it is put out, and
the boarder leaves its own seat first */
static void units_enter_seat(
	long unit_index,
	long target_unit_index,
	short target_seat_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	long occupant_index = units_unit_in_seat(target_unit_index, target_seat_index);

	if (!unit || target_seat_index < 0)
		return;
	if (occupant_index != NONE && occupant_index != unit_index)
		units_exit_from_seat(occupant_index, FALSE, TRUE);
	/* (unit_enter_seat sees to the unit's driver and gunner) */
	if (unit->object.parent_object_index != NONE)
	{
		object_detach(unit_index);
		unit->unit.parent_seat_index = NONE;
	}
	unit_enter_seat(unit_index, target_unit_index, target_seat_index);
}

static void units_enter_powered_seat(
	long unit_index,
	long target_unit_index,
	short target_seat_index)
{
	struct unit_datum *target = unit_try_and_get(target_unit_index);
	struct unit_seat const *seat = units_seat(target_unit_index, target_seat_index);

	if (!target || !seat)
		return;
	if (TEST_FLAG(seat->flags, _unit_seat_driver_bit))
	{
		target->unit.driver_object_index = unit_index;
		target->unit.seat_power[0] = 1.0f;
	}
	if (TEST_FLAG(seat->flags, _unit_seat_gunner_bit))
	{
		target->unit.gunner_object_index = unit_index;
		target->unit.seat_power[1] = 1.0f;
	}
}

/* ---------- private code: animations */

/* StartAnimation: one of the unit's seat animations, OpenSauce's included */
static boolean units_start_animation(
	long unit_index,
	short seat_animation)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct animation_graph *animation_graph;
	struct animation_graph_unit_seat *animation_seat;
	long animation_graph_index;
	short animation_index;

	if (!unit)
		return FALSE;
	animation_graph_index = unit->object.animation.animation_graph_index;
	if (animation_graph_index == NONE)
		return FALSE;
	animation_graph = animation_graph_definition_get(animation_graph_index);
	if (unit->unit.animation.seat_index < 0 || unit->unit.animation.seat_index >= animation_graph->unit_seats.count)
		return FALSE;
	animation_seat = TAG_BLOCK_GET_ELEMENT(&animation_graph->unit_seats, unit->unit.animation.seat_index,
		struct animation_graph_unit_seat);
	if (seat_animation >= animation_seat->animations.count)
		return FALSE;
	animation_index = animation_graph_animation_index_get(&animation_seat->animations)[seat_animation].animation_index;
	if (animation_index == NONE || animation_index >= animation_graph->animations.count)
		return FALSE;
	animation_index = animation_choose_random_permutation_internal(TRUE, animation_graph_index, animation_index);
	object_start_interpolation(unit_index, 6);
	unit_set_animation_external(unit_index, animation_graph_index, animation_index);
	return TRUE;
}

static void units_boarding_keyframe_action(
	long unit_index,
	struct opensauce_seat_keyframe_action const *action)
{
	struct unit_datum *unit = unit_get(unit_index);
	long parent_index = unit->object.parent_object_index;
	struct opensauce_seat_extensions const *extension = units_seat_extension(parent_index, unit->unit.parent_seat_index);
	long target_seat_unit;

	if (!extension)
		return;
	target_seat_unit = units_unit_in_seat(parent_index, extension->target_seat_index);

	/* the unit opened or closed */
	switch (action->unit_door_action)
	{
	case _door_action_open:
		unit_open(parent_index);
		break;
	case _door_action_close:
		unit_close(parent_index);
		break;
	}

	/* an effect on the unit or the boarded rider */
	switch (action->apply_effect_to)
	{
	case _apply_effect_mounted_unit:
		units_apply_effect(parent_index, &action->effect, action->effect_marker);
		break;
	case _apply_effect_seated_unit:
		if (target_seat_unit != NONE)
			units_apply_effect(target_seat_unit, &action->effect, action->effect_marker);
		break;
	}

	/* damage to the unit, a region of it, or the boarded rider */
	switch (action->apply_damage_to)
	{
	case _apply_damage_mounted_unit:
		units_apply_damage(unit_index, parent_index, action->damage_effect.index, NONE);
		break;
	case _apply_damage_mounted_unit_region:
		units_apply_damage(unit_index, parent_index, action->damage_effect.index, action->region_index);
		break;
	case _apply_damage_seated_unit:
		if (target_seat_unit != NONE)
			units_apply_damage(unit_index, target_seat_unit, action->damage_effect.index, NONE);
		break;
	}

	/* the boarded rider out of its seat, or thrown out (if it's still there) */
	target_seat_unit = units_unit_in_seat(parent_index, extension->target_seat_index);
	if (target_seat_unit != NONE)
	{
		switch (action->target_seat_unit_action)
		{
		case _target_action_exit_seat:
			units_exit_from_seat(target_seat_unit, FALSE, FALSE);
			break;
		case _target_action_eject_from_seat:
			units_eject_from_seat(target_seat_unit);
			break;
		}
	}

	/* the boarder out of its seat, or into the one it boards */
	switch (action->self_seat_action)
	{
	case _self_action_exit_current:
		units_exit_from_seat(unit_index, FALSE, FALSE);
		break;
	case _self_action_enter_target:
		units_enter_seat(unit_index, parent_index, extension->target_seat_index);
		units_log("%s %s %s's seat %d", units_name(unit_index),
			unit->unit.parent_seat_index == extension->target_seat_index ? "takes" : "could not take",
			units_name(parent_index), extension->target_seat_index);
		break;
	}

	if (TEST_FLAG(action->flags, _keyframe_action_control_powered_seat_bit))
		units_enter_powered_seat(unit_index, parent_index, extension->target_seat_index);
}

static void units_mounted_keyframe_action(
	long unit_index,
	struct opensauce_mounted_state_keyframe_action const *action)
{
	short seat_count = units_seat_count(unit_index);
	short seat_index;

	for (seat_index = 0; seat_index < seat_count; seat_index++)
	{
		struct opensauce_seat_extensions const *extension = units_seat_extension(unit_index, seat_index);
		long rider_index;

		if (!extension)
			continue;
		if (!TEST_FLAG(extension->flags, _seat_triggers_mounted_state_bit) &&
			action->target == _mounted_action_target_mounted_trigger_seats)
		{
			continue;
		}
		rider_index = units_unit_in_seat(unit_index, seat_index);
		if (rider_index == NONE)
			continue;
		if (TEST_FLAG(action->flags, _mounted_action_eject_mounted_units_bit))
			units_eject_from_seat(rider_index);
		if (action->damage_effect.index != NONE)
			units_apply_damage(unit_index, rider_index, action->damage_effect.index, NONE);
		if (action->effect.index != NONE)
			units_apply_effect(rider_index, &action->effect, action->effect_marker);
	}
}

static void units_boarding_keyframe(
	long unit_index,
	short keyframe)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct opensauce_seat_extensions const *extension =
		units_seat_extension(unit->object.parent_object_index, unit->unit.parent_seat_index);
	struct opensauce_seat_boarding const *boarding;
	struct opensauce_seat_keyframe_action const *actions;
	struct opensauce_seat_keyframe_action copies[MAXIMUM_OPENSAUCE_BLOCK_ELEMENTS];
	long count, index;

	if (!extension)
		return;
	boarding = UNITS_BLOCK_SINGLE(&extension->seat_boarding, struct opensauce_seat_boarding);
	if (!boarding)
		return;
	actions = units_block_elements(&boarding->keyframe_actions, sizeof(*actions), MAXIMUM_OPENSAUCE_BLOCK_ELEMENTS,
		&count);
	/* (copied: an action may take the boarder to another seat) */
	if (actions)
		memcpy(copies, actions, (size_t)count * sizeof(*actions));
	for (index = 0; index < count; index++)
	{
		if (copies[index].keyframe == keyframe)
			units_boarding_keyframe_action(unit_index, &copies[index]);
	}
}

static void units_mounted_keyframe(
	long unit_index,
	short keyframe)
{
	struct opensauce_unit_extensions const *extension = units_unit_extension(unit_index);
	struct opensauce_mounted_state const *mounted;
	struct opensauce_mounted_state_keyframe_action const *actions;
	long count, index;

	if (!extension)
		return;
	mounted = UNITS_BLOCK_SINGLE(&extension->mounted_state, struct opensauce_mounted_state);
	if (!mounted)
		return;
	actions = units_block_elements(&mounted->keyframe_actions, sizeof(*actions), MAXIMUM_OPENSAUCE_BLOCK_ELEMENTS,
		&count);
	for (index = 0; index < count; index++)
	{
		if (actions[index].keyframe == keyframe)
			units_mounted_keyframe_action(unit_index, &actions[index]);
	}
}

/* ---------- private code: the states' updates */

static void units_update_non_seated(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	short seat_count = units_seat_count(unit_index);
	short seat_index;

	if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return;
	/* (a rider in a seat that triggers the mounted state starts it) */
	for (seat_index = 0; seat_index < seat_count; seat_index++)
	{
		struct opensauce_seat_extensions const *extension = units_seat_extension(unit_index, seat_index);

		if (!extension || units_unit_in_seat(unit_index, seat_index) == NONE)
			continue;
		if (!TEST_FLAG(extension->flags, _seat_triggers_mounted_state_bit))
			continue;
		if (!unit_animation_state_interruptable_external(unit_index, _unit_state_opensauce_unit_mounted))
			continue;
		if (units_start_animation(unit_index, _unit_seat_animation_opensauce_mounted))
		{
			unit->unit.animation.state = _unit_state_opensauce_unit_mounted;
			unit_set_controllable(unit_index, FALSE);
			unit->unit.throttle = *global_zero_vector3d;
		}
	}
}

static void units_update_seated(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long parent_index = unit->object.parent_object_index;
	struct unit_datum *parent = unit_try_and_get(parent_index);
	struct opensauce_seat_extensions const *extension = units_seat_extension(parent_index, unit->unit.parent_seat_index);
	struct opensauce_seat_boarding const *boarding;
	boolean start_boarding = TRUE;

	if (!parent || !extension)
		return;

	/* the unit dead: out */
	if (TEST_FLAG(extension->flags, _seat_exit_on_unit_death_bit) &&
		TEST_FLAG(parent->object.damage_flags, _object_dead_bit))
	{
		units_exit_from_seat(unit_index, FALSE, TRUE);
		return;
	}
	/* the seat it boards empty: out */
	if (extension->target_seat_index != NONE &&
		TEST_FLAG(extension->flags, _seat_exit_on_target_seat_empty_bit) &&
		units_unit_in_seat(parent_index, extension->target_seat_index) == NONE)
	{
		units_exit_from_seat(unit_index, FALSE, FALSE);
		return;
	}

	boarding = UNITS_BLOCK_SINGLE(&extension->seat_boarding, struct opensauce_seat_boarding);
	if (!boarding)
		return;
	if (!unit_animation_state_interruptable_external(unit_index, _unit_state_opensauce_seat_boarding))
		return;

	if (boarding->boarding_type == _boarding_delayed)
	{
		long vitality_index = parent_index;
		struct unit_datum *vitality_unit;

		if (TEST_FLAG(boarding->delay_until, _delay_until_empty_target_seat_bit))
			start_boarding &= units_unit_in_seat(parent_index, extension->target_seat_index) == NONE;

		if (boarding->unit_vitality_source == _vitality_source_seated_unit)
			vitality_index = units_unit_in_seat(parent_index, extension->target_seat_index);
		vitality_unit = vitality_index == NONE ? NULL : unit_try_and_get(vitality_index);
		if (vitality_unit)
		{
			if (TEST_FLAG(boarding->delay_until, _delay_until_unit_shield_threshold_bit))
				start_boarding &= vitality_unit->object.shield_vitality <= boarding->unit_shield_threshold;
			if (TEST_FLAG(boarding->delay_until, _delay_until_unit_health_threshold_bit))
				start_boarding &= vitality_unit->object.body_vitality <= boarding->unit_health_threshold;
		}

		if (TEST_FLAG(boarding->delay_until, _delay_until_region_destroyed_bit) &&
			boarding->region_index >= 0 && boarding->region_index < 16)
		{
			start_boarding &= TEST_FLAG(parent->object.regions_destroyed_flags, boarding->region_index) != 0;
		}
	}

	if (!start_boarding)
		return;
	if (units_start_animation(unit_index, _unit_seat_animation_opensauce_boarding))
	{
		unit->unit.animation.state = _unit_state_opensauce_seat_boarding;
		units_log("%s boards %s (seat %d)", units_name(unit_index), units_name(parent_index),
			unit->unit.parent_seat_index);
	}
	else if (units_globals.no_animation_unit != unit_index)
	{
		/* (said once a rider) */
		units_globals.no_animation_unit = unit_index;
		units_log("%s in %s's boarding seat %d has no boarding animation: it stays", units_name(unit_index),
			units_name(parent_index), unit->unit.parent_seat_index);
	}
}

static void units_update_boarding(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_datum *parent = unit_try_and_get(unit->object.parent_object_index);
	struct opensauce_seat_extensions const *extension =
		units_seat_extension(unit->object.parent_object_index, unit->unit.parent_seat_index);

	/* the unit dead: out */
	if (parent && extension &&
		TEST_FLAG(parent->object.damage_flags, _object_dead_bit) &&
		TEST_FLAG(extension->flags, _seat_exit_on_unit_death_bit))
	{
		units_exit_from_seat(unit_index, TRUE, FALSE);
	}
}

static void units_update_mounted(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	short seat_count = units_seat_count(unit_index);
	short seat_index;
	boolean mounted = FALSE;

	for (seat_index = 0; seat_index < seat_count && !mounted; seat_index++)
	{
		struct opensauce_seat_extensions const *extension = units_seat_extension(unit_index, seat_index);

		if (extension && TEST_FLAG(extension->flags, _seat_triggers_mounted_state_bit) &&
			units_unit_in_seat(unit_index, seat_index) != NONE)
		{
			mounted = TRUE;
		}
	}
	if (!mounted)
	{
		unit_animation_set_state_external(unit_index, _unit_state_idle);
		unit_set_controllable(unit_index, TRUE);
	}
}

static void units_unit_update(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);

	switch (unit->unit.animation.state)
	{
	case _unit_state_opensauce_seat_boarding:
		units_update_boarding(unit_index);
		return;
	case _unit_state_opensauce_seat_ejecting:
		return;
	case _unit_state_opensauce_unit_mounted:
		units_update_mounted(unit_index);
		return;
	}

	if (!units_seated(unit))
		units_update_non_seated(unit_index);
	else
		units_update_seated(unit_index);
}

/* ---------- private code: seat access */

/* CanEnterSeat: the seat's access block against the unit entering, and the
unit it boards (target_unit_index) or its rider (is_targeted_seat) */
static boolean units_seat_access_allows(
	long unit_index,
	long target_unit_index,
	short seat_index,
	boolean is_targeted_seat)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_datum *target;
	struct opensauce_seat_extensions const *extension = units_seat_extension(target_unit_index, seat_index);
	struct opensauce_seat_access const *access;

	if (is_targeted_seat)
	{
		long rider_index = units_unit_in_seat(target_unit_index, seat_index);

		if (rider_index == NONE)
			return TRUE;
		target = unit_get(rider_index);
	}
	else
	{
		target = unit_get(target_unit_index);
	}
	if (!extension)
		return TRUE;
	access = UNITS_BLOCK_SINGLE(&extension->seat_access, struct opensauce_seat_access);
	if (!access)
		return TRUE;

	/* only an enemy */
	if (TEST_FLAG(access->flags, _access_enemy_access_only_bit) &&
		!game_team_is_enemy(unit->object.owner_team_index, target->object.owner_team_index))
	{
		return FALSE;
	}

	/* not where the unit sees it (OpenSauce looks from the unit's head, as
	unit_can_see_point does: the marker it finds is not used) */
	if (TEST_FLAG(access->flags, _access_restrict_by_unit_sight_bit) &&
		unit_can_see_point(target_unit_index, &unit->object.bounding_sphere_center, access->unit_sight_angle))
	{
		return FALSE;
	}

	/* only facing the unit's marker */
	if (TEST_FLAG(access->flags, _access_restrict_by_mounting_unit_sight_bit))
	{
		real_point3d position = target->object.bounding_sphere_center;
		struct object_marker marker;
		char marker_name[TAG_STRING_LENGTH + 1];

		snprintf(marker_name, sizeof(marker_name), "%.32s", access->mounting_unit_sight_marker);
		if (object_get_marker_by_name(target_unit_index, marker_name, &marker, 1) == 1)
			position = marker.matrix.position;
		if (!unit_can_see_point(unit_index, &position, access->mounting_unit_sight_angle))
			return FALSE;
	}

	/* only once the shield or health is low */
	if (TEST_FLAG(access->flags, _access_restrict_by_unit_shield_bit) &&
		target->object.shield_vitality > access->unit_shield_threshold)
	{
		return FALSE;
	}
	if (TEST_FLAG(access->flags, _access_restrict_by_unit_health_bit) &&
		target->object.body_vitality > access->unit_health_threshold)
	{
		return FALSE;
	}

	/* only with the unit's actor in a permitted state */
	if (TEST_FLAG(access->flags, _access_restrict_by_ai_state_bit) && target->unit.actor_index != NONE)
	{
		struct actor_datum *actor = actor_get(target->unit.actor_index);

		if (actor && actor->state.mode >= 0 && actor->state.mode < 16 &&
			!TEST_FLAG(access->permitted_ai_states, actor->state.mode))
		{
			return FALSE;
		}
	}

	return TRUE;
}

static boolean units_any_rider_in(
	long target_unit_index,
	struct tag_block const *seat_indices)
{
	short const *indices;
	long count, index;

	indices = units_block_elements(seat_indices, sizeof(short), MAXIMUM_OPENSAUCE_SEATS, &count);
	for (index = 0; index < count; index++)
	{
		if (units_unit_in_seat(target_unit_index, indices[index]) != NONE)
			return TRUE;
	}
	return FALSE;
}

/* UnitCanEnterBoardingSeat */
static boolean units_can_enter_boarding_seat(
	long unit_index,
	long target_unit_index,
	short seat_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct opensauce_seat_extensions const *extension;
	short own_seat_count = units_seat_count(unit_index);
	short own_seat;

	/* the seat taken, or the unit mounted */
	if (units_unit_in_seat(target_unit_index, seat_index) != NONE)
		return FALSE;
	if (unit->unit.animation.state == _unit_state_opensauce_unit_mounted)
		return FALSE;

	/* a taken seat of its own says it can't enter others */
	for (own_seat = 0; own_seat < own_seat_count; own_seat++)
	{
		struct opensauce_seat_extensions const *own = units_seat_extension(unit_index, own_seat);

		if (own && TEST_FLAG(own->flags, _seat_cant_enter_seats_when_occupied_bit) &&
			units_unit_in_seat(unit_index, own_seat) != NONE)
		{
			return FALSE;
		}
	}

	extension = units_seat_extension(target_unit_index, seat_index);
	if (!extension)
		return TRUE;

	/* someone already boarding this seat */
	if (units_any_rider_in(target_unit_index, &extension->seat_targeting_seats))
		return FALSE;
	if (!units_seat_access_allows(unit_index, target_unit_index, seat_index, FALSE))
		return FALSE;

	if (extension->target_seat_index != NONE)
	{
		struct opensauce_seat_extensions const *target_extension =
			units_seat_extension(target_unit_index, extension->target_seat_index);
		struct opensauce_seat_access const *access;

		if (!target_extension)
			return FALSE;
		/* someone already boarding the seat it boards */
		if (units_any_rider_in(target_unit_index, &target_extension->seat_targeting_seats))
			return FALSE;
		access = UNITS_BLOCK_SINGLE(&extension->seat_access, struct opensauce_seat_access);
		if (access && TEST_FLAG(access->flags, _access_requires_target_seat_occupied_bit) &&
			units_unit_in_seat(target_unit_index, extension->target_seat_index) == NONE)
		{
			return FALSE;
		}
		if (!units_seat_access_allows(unit_index, target_unit_index, extension->target_seat_index, TRUE))
			return FALSE;
	}

	return TRUE;
}

/* ---------- private code: seat damage */

static void units_seat_melee_damage(
	long unit_index,
	long target_unit_index,
	struct opensauce_seat_damage const *seat_damage,
	short region_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	boolean use_weapon_melee = TEST_FLAG(seat_damage->flags, _seat_damage_use_weapon_melee_bit);
	long damage_effect_index = NONE;

	if (use_weapon_melee && weapon_index == NONE)
		return;
	/* (OpenSauce compares the region with NULL, so the region's damage is
	the one even for no region: kept) */
	if (region_index != 0 && seat_damage->region_damage_effect.index != NONE)
		damage_effect_index = seat_damage->region_damage_effect.index;
	else if (use_weapon_melee)
	{
		struct weapon_definition *definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);

		if (!weapon_prevents_melee_attack(weapon_index))
			damage_effect_index = definition->weapon.melee_attack_damage.index;
	}
	else
		damage_effect_index = seat_damage->melee_damage_effect.index;

	units_apply_damage(unit_index, target_unit_index, damage_effect_index, region_index);
}

/* UnitCauseSeatedPlayerMelee */
static void units_seated_melee_damage(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long parent_index = unit->object.parent_object_index;
	struct unit_datum *parent = unit_try_and_get(parent_index);
	struct opensauce_seat_extensions const *extension = units_seat_extension(parent_index, unit->unit.parent_seat_index);
	struct opensauce_seat_damage const *seat_damage = extension ?
		UNITS_BLOCK_SINGLE(&extension->seat_damage, struct opensauce_seat_damage) : NULL;

	if (!parent || !seat_damage)
	{
		unit_cause_player_melee_damage(unit_index);
		return;
	}
	/* a region first, until it is gone */
	if (seat_damage->region_index >= 0 && seat_damage->region_index < 16 &&
		!TEST_FLAG(parent->object.regions_destroyed_flags, seat_damage->region_index))
	{
		units_seat_melee_damage(unit_index, parent_index, seat_damage, seat_damage->region_index);
		return;
	}
	switch (seat_damage->melee)
	{
	case _seat_melee_normal:
		unit_cause_player_melee_damage(unit_index);
		break;
	case _seat_melee_mounted_unit:
		units_seat_melee_damage(unit_index, parent_index, seat_damage, NONE);
		break;
	case _seat_melee_target_seat_unit:
	{
		long rider_index = units_unit_in_seat(parent_index, extension->target_seat_index);

		if (rider_index != NONE)
			units_seat_melee_damage(unit_index, rider_index, seat_damage, NONE);
		break;
	}
	}
}

/* ---------- public code */

boolean opensauce_units_active(
	void)
{
	return opensauce_map_active();
}

boolean opensauce_units_biped_seats_allowed(
	void)
{
	return opensauce_map_active() && network_game_server_machines_lacking(_delta_capability_biped_seats) == 0;
}

void opensauce_units_update(
	void)
{
	struct object_iterator iterator;
	struct unit_datum *unit;

	long biped_riders = 0;

	if (!opensauce_map_active())
	{
		units_globals.logged = 0;
		units_globals.no_animation_unit = NONE;
		units_globals.biped_riders = 0;
		return;
	}
	if (!units_decide_here())
		return;
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((unit = object_iterator_next(&iterator)) != NULL)
	{
		long unit_index = iterator.index;
		struct object_datum *parent;

		units_unit_update(unit_index);
		/* (the riders of bipeds' seats counted, and said when they change) */
		unit = unit_try_and_get(unit_index);
		parent = unit && units_seated(unit) ? object_try_and_get(unit->object.parent_object_index) : NULL;
		if (parent && parent->object.type == _object_type_biped)
		{
			if (biped_riders == units_globals.biped_riders)
			{
				units_log("%s rides %s (seat %d)", units_name(unit_index), units_name(unit->object.parent_object_index),
					unit->unit.parent_seat_index);
			}
			biped_riders++;
		}
	}
	if (biped_riders != units_globals.biped_riders)
	{
		if (biped_riders < units_globals.biped_riders)
			units_log("%ld units ride bipeds' seats", biped_riders);
		units_globals.biped_riders = biped_riders;
	}
}

boolean opensauce_units_can_enter_seat(
	long unit_index,
	long target_unit_index,
	short seat_index,
	long *occupant_unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_datum *target = unit_get(target_unit_index);
	long occupant_index = NONE;
	boolean result = unit_index != target_unit_index;
	boolean refused = !result;
	boolean prohibit_multiteam = TEST_FLAG(opensauce_map_gameplay_flags(),
		_project_yellow_prohibit_multiteam_vehicles_bit) != 0;
	long child_index;
	short guard = 0;

	/* UnitCanEnterSeatMultiteam: the seat's rider; the other riders' teams
	only when the map prohibits multiteam vehicles */
	for (child_index = target->object.first_child_object_index;
		child_index != NONE && guard < 1024;
		child_index = object_get(child_index)->object.next_object_index, guard++)
	{
		struct unit_datum *child = unit_try_and_get(child_index);

		if (!child)
			continue;
		if (child->unit.parent_seat_index == seat_index)
		{
			occupant_index = child_index;
			refused = TRUE;
		}
		else if (prohibit_multiteam)
		{
			/* (each other rider's answer replaces the last, as OpenSauce's
			UnitCanEnterSeatMultiteam assigns it per child: kept so a map
			plays as it does there) */
			result = unit->unit.player_index == NONE ||
				!game_team_is_enemy(child->object.owner_team_index, unit->object.owner_team_index);
		}
	}
	if (occupant_unit_index)
		*occupant_unit_index = occupant_index;
	if (refused)
		result = FALSE;

	/* a network client takes the seats its host gives (only the seat's
	rider checked, as above) */
	if (!units_decide_here())
		return result;
	/* a biped's seats only while every machine in the game takes them
	(Delta's biped_seats: docs/delta/peer.md, Biped seats) */
	if (target->object.type == _object_type_biped && !opensauce_units_biped_seats_allowed())
		return FALSE;

	/* UnitCanEnterBoardingSeat */
	if (result && !units_can_enter_boarding_seat(unit_index, target_unit_index, seat_index))
		result = FALSE;
	/* UnitCanEnterTargetSeat: a boarder takes the seat it boards if it is
	empty */
	if (unit->unit.animation.state == _unit_state_opensauce_seat_boarding)
		result = unit_index != target_unit_index && units_unit_in_seat(target_unit_index, seat_index) == NONE;

	return result;
}

boolean opensauce_units_state_property(
	short state,
	short property,
	short desired_state)
{
	switch (property)
	{
	case _opensauce_unit_state_interruptable:
		/* (boarding, ejecting and transforming: never; mounted: only to be
		transformed) */
		if (state == _unit_state_opensauce_unit_mounted)
			return desired_state == _unit_state_opensauce_unit_transforming;
		return state >= NUMBER_OF_UNIT_STATES_OPENSAUCE;
	case _opensauce_unit_state_loops:
		return state == _unit_state_opensauce_unit_mounted || state >= NUMBER_OF_UNIT_STATES_OPENSAUCE;
	case _opensauce_unit_state_weapon_ik:
	case _opensauce_unit_state_vehicle_ik:
		return state >= NUMBER_OF_UNIT_STATES_OPENSAUCE;
	case _opensauce_unit_state_busy:
		return state < NUMBER_OF_UNIT_STATES_OPENSAUCE;
	default:
		return FALSE;
	}
}

void opensauce_units_animation_key_frame(
	long unit_index,
	boolean final)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	short keyframe = _key_frame_final;

	if (!unit || !opensauce_map_active() || !units_decide_here())
		return;
	if (!final)
	{
		struct animation_graph *animation_graph;
		struct animation *animation;

		if (unit->object.animation.animation_graph_index == NONE || unit->object.animation.state.index == NONE)
			return;
		animation_graph = animation_graph_definition_get(unit->object.animation.animation_graph_index);
		if (unit->object.animation.state.index >= animation_graph->animations.count)
			return;
		animation = TAG_BLOCK_GET_ELEMENT(&animation_graph->animations, unit->object.animation.state.index,
			struct animation);
		if (unit->object.animation.state.frame_index == animation->private_key_frame_index)
			keyframe = _key_frame_primary;
		else if (unit->object.animation.state.frame_index == animation->private_second_key_frame_index)
			keyframe = _key_frame_secondary;
		else
			return;
	}

	switch (unit->unit.animation.state)
	{
	case _unit_state_opensauce_seat_boarding:
		if (units_seated(unit))
			units_boarding_keyframe(unit_index, keyframe);
		break;
	case _unit_state_opensauce_seat_ejecting:
		if (keyframe == _key_frame_final)
			units_exit_from_seat(unit_index, TRUE, FALSE);
		break;
	case _unit_state_opensauce_unit_mounted:
		units_mounted_keyframe(unit_index, keyframe);
		break;
	}
}

boolean opensauce_units_seated_grenade_release(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct opensauce_seat_extensions const *extension;
	struct opensauce_seat_damage const *seat_damage;
	long target_index = NONE;
	struct projectile_datum *projectile;
	char marker[TAG_STRING_LENGTH + 1];

	if (!unit || !opensauce_map_active() || !units_seated(unit) || !units_decide_here())
		return FALSE;
	extension = units_seat_extension(unit->object.parent_object_index, unit->unit.parent_seat_index);
	seat_damage = extension ? UNITS_BLOCK_SINGLE(&extension->seat_damage, struct opensauce_seat_damage) : NULL;
	if (!seat_damage || unit->unit.grenade_throw_state != _unit_grenade_throw_in_hand ||
		unit->unit.grenade_object_index == NONE)
	{
		return FALSE;
	}

	switch (seat_damage->grenade)
	{
	case _seat_grenade_plant_on_mounted_unit:
		target_index = unit->object.parent_object_index;
		break;
	case _seat_grenade_plant_on_target_seat_unit:
		target_index = units_unit_in_seat(unit->object.parent_object_index, extension->target_seat_index);
		break;
	default:
		/* (normal: the game's throw; disabled never got here) */
		return FALSE;
	}
	/* (no one to plant it on: the grenade stays in hand, as OpenSauce's) */
	if (target_index == NONE)
		return TRUE;

	/* AttachGrenadeToUnit: its count down reset to the seat's time */
	projectile = (struct projectile_datum *)object_try_and_get_and_verify_type(unit->unit.grenade_object_index,
		_object_mask_projectile);
	if (!projectile)
		return TRUE;
	projectile->projectile.detonation_timer = 0.0f;
	projectile->projectile.detonation_timer_delta = seat_damage->grenade_detonation_time_scale > 0.0f ?
		(1.0f / 30.0f) / seat_damage->grenade_detonation_time_scale : 1.0f;
	object_detach(unit->unit.grenade_object_index);
	snprintf(marker, sizeof(marker), "%.32s", seat_damage->grenade_marker);
	object_attach_to_marker(target_index, marker, unit->unit.grenade_object_index, "");
	SET_FLAG(projectile->projectile.flags, _projectile_attached_flag_bit, TRUE);
	unit->unit.grenade_throw_state = _unit_grenade_throw_ending;

	/* and the rider out after it, if the seat says so */
	if (TEST_FLAG(seat_damage->flags, _seat_damage_exit_after_grenade_plant_bit))
	{
		unit_animation_set_state_external(unit_index, _unit_state_idle);
		unit_try_and_exit_seat(unit_index);
	}
	return TRUE;
}

short opensauce_units_seat_prevents_grenade(
	long unit_index,
	long weapon_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct unit_datum *parent;
	struct opensauce_seat_extensions const *extension;
	struct opensauce_seat_damage const *seat_damage;

	(void)weapon_index;
	if (!unit || !opensauce_map_active() || !units_seated(unit))
		return NONE;
	/* PreventSeatedPlayerGrenade */
	if (!unit_animation_state_interruptable_external(unit_index, _unit_state_throw_grenade))
		return TRUE;
	parent = unit_try_and_get(unit->object.parent_object_index);
	extension = units_seat_extension(unit->object.parent_object_index, unit->unit.parent_seat_index);
	seat_damage = extension ? UNITS_BLOCK_SINGLE(&extension->seat_damage, struct opensauce_seat_damage) : NULL;
	if (!parent || !seat_damage)
		return NONE;
	if (seat_damage->region_index >= 0 && seat_damage->region_index < 16 &&
		!TEST_FLAG(parent->object.regions_destroyed_flags, seat_damage->region_index) &&
		TEST_FLAG(seat_damage->region_flags, _seat_region_disable_grenades_until_destroyed_bit))
	{
		return TRUE;
	}
	if (unit->unit.current_grenade_index < 0 || unit->unit.current_grenade_index >= OPENSAUCE_NUMBER_OF_GRENADE_TYPES)
		return TRUE;
	if (TEST_FLAG(seat_damage->disabled_grenade_types, unit->unit.current_grenade_index))
		return TRUE;
	switch (seat_damage->grenade)
	{
	case _seat_grenade_plant_on_mounted_unit:
	case _seat_grenade_plant_on_target_seat_unit:
		return FALSE;
	case _seat_grenade_disabled:
		return TRUE;
	default:
		return NONE;
	}
}

void opensauce_units_biped_seated_melee(
	long biped_index)
{
	struct biped_datum *biped;
	struct unit_datum *parent;
	struct unit_seat const *seat;
	long weapon_index;
	short melee_ticks, melee_damage_frame;

	if (!opensauce_map_active() || !units_decide_here())
		return;
	biped = (struct biped_datum *)object_try_and_get_and_verify_type(biped_index, _object_mask_biped);
	if (!biped || biped->unit.parent_seat_index == NONE)
		return;
	parent = unit_try_and_get(biped->object.parent_object_index);
	seat = parent ? units_seat(biped->object.parent_object_index, biped->unit.parent_seat_index) : NULL;
	if (!seat || !TEST_FLAG(seat->flags, _unit_seat_allows_melee_bit))
		return;

	/* a melee under way: its damage at its frame */
	if (biped->biped.player_melee_ticks > 0)
	{
		if (biped->biped.player_melee_ticks == biped->biped.player_melee_attack_tick)
			units_seated_melee_damage(biped_index);
		biped->biped.player_melee_ticks--;
		return;
	}
	if (biped->unit.player_index == NONE || !TEST_FLAG(biped->unit.control_flags, _unit_control_use_equipment_bit))
		return;
	if (!unit_animation_state_interruptable_external(biped_index, _unit_state_melee_attack))
		return;

	weapon_index = unit_inventory_get_weapon(biped_index, biped->unit.current_weapon_index);
	if (weapon_index == NONE)
	{
		/* unarmed: the seat's own melee animation */
		struct unit_definition *definition = unit_definition_get(biped->definition_index);
		long animation_graph_index = definition->object.animation_graph.index;
		struct animation_graph *animation_graph;
		struct animation_graph_unit_seat *animation_seat;
		struct animation_graph_weapon_class *weapon_class;
		struct animation *animation;
		short animation_index;

		if (animation_graph_index == NONE)
			return;
		animation_graph = animation_graph_definition_get(animation_graph_index);
		if (biped->unit.animation.seat_index < 0 || biped->unit.animation.seat_index >= animation_graph->unit_seats.count)
			return;
		animation_seat = TAG_BLOCK_GET_ELEMENT(&animation_graph->unit_seats, biped->unit.animation.seat_index,
			struct animation_graph_unit_seat);
		if (biped->unit.animation.weapon_index < 0 || biped->unit.animation.weapon_index >= animation_seat->weapon_classes.count)
			return;
		weapon_class = TAG_BLOCK_GET_ELEMENT(&animation_seat->weapon_classes, biped->unit.animation.weapon_index,
			struct animation_graph_weapon_class);
		if (weapon_class->animations.count <= _unit_weapon_class_animation_melee_attack)
			return;
		animation_index = animation_graph_animation_index_get(&weapon_class->animations)
			[_unit_weapon_class_animation_melee_attack].animation_index;
		if (animation_index == NONE || animation_index >= animation_graph->animations.count)
			return;
		object_start_interpolation(biped_index, 6);
		animation_index = animation_choose_random_permutation_internal(TRUE, animation_graph_index, animation_index);
		animation = TAG_BLOCK_GET_ELEMENT(&animation_graph->animations, animation_index, struct animation);
		melee_ticks = animation->frame_count;
		melee_damage_frame = animation->private_key_frame_index;
		biped->unit.animation.action_animation.index = animation_index;
		biped->unit.animation.action_animation.frame_index = 0;
		biped->unit.animation.action = 7; /* (the melee, unit_animation_start_action's) */
	}
	else
	{
		if (weapon_prevents_melee_attack(weapon_index))
			return;
		unit_animation_start_action(biped_index, 7); /* (the melee) */
		weapon_stop_reload(weapon_index);
		melee_ticks = weapon_get_first_person_animation_time(weapon_index, _weapon_first_person_animation_time_frame_count,
			_first_person_weapon_animation_melee, NONE);
		melee_damage_frame = weapon_get_first_person_animation_time(weapon_index,
			_weapon_first_person_animation_time_private_key_frame, _first_person_weapon_animation_melee, NONE);
	}
	first_person_weapon_message_from_unit(biped_index, _first_person_weapon_message_melee);
	biped->biped.player_melee_ticks = (char)melee_ticks;
	biped->biped.player_melee_attack_tick = (char)(melee_ticks - melee_damage_frame);
}

boolean opensauce_units_rides_biped(
	long biped_index)
{
	struct unit_datum *rider;
	struct object_datum *parent;

	if (!opensauce_map_active())
		return FALSE;
	rider = (struct unit_datum *)object_try_and_get_and_verify_type(biped_index, _object_mask_biped);
	if (!rider || !units_seated(rider))
		return FALSE;
	parent = object_try_and_get(rider->object.parent_object_index);
	return parent && parent->object.type == _object_type_biped &&
		rider->unit.parent_seat_index < units_seat_count(rider->object.parent_object_index);
}

struct unit_datum *opensauce_units_seat_parent(
	long object_index)
{
	struct unit_datum *unit;

	if (!opensauce_map_active())
		return NULL;
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_biped);
	return unit && units_seat_count(object_index) > 0 ? unit : NULL;
}

boolean opensauce_units_rider_survives(
	long unit_index)
{
	struct unit_datum *unit;
	struct opensauce_seat_extensions const *extension;

	if (!opensauce_map_active())
		return FALSE;
	unit = unit_try_and_get(unit_index);
	if (!unit || unit->unit.parent_seat_index == NONE)
		return FALSE;
	extension = units_seat_extension(unit->object.parent_object_index, unit->unit.parent_seat_index);
	return extension && TEST_FLAG(extension->flags, _seat_prevent_death_when_unit_dies_bit);
}

boolean opensauce_units_boarder_of(
	long unit_index,
	long other_unit_index)
{
	struct unit_datum *unit;
	struct opensauce_seat_extensions const *extension;
	short const *indices;
	long count, index;

	if (!opensauce_map_active())
		return FALSE;
	unit = unit_try_and_get(unit_index);
	if (!unit || !units_seated(unit))
		return FALSE;
	/* ActorPropShouldCauseExitVehicle: an enemy in a seat that boards the
	actor's doesn't make it leave */
	extension = units_seat_extension(unit->object.parent_object_index, unit->unit.parent_seat_index);
	if (!extension)
		return FALSE;
	indices = units_block_elements(&extension->seat_targeting_seats, sizeof(short), MAXIMUM_OPENSAUCE_SEATS, &count);
	for (index = 0; index < count; index++)
	{
		if (units_unit_in_seat(unit->object.parent_object_index, indices[index]) == other_unit_index)
			return TRUE;
	}
	return FALSE;
}

boolean opensauce_units_ignores_seated(
	long unit_index,
	long other_unit_index)
{
	struct unit_datum *unit, *other;
	struct opensauce_seat_extensions const *extension;

	if (!opensauce_map_active() || unit_index == NONE)
		return FALSE;
	unit = unit_try_and_get(unit_index);
	other = unit_try_and_get(other_unit_index);
	/* ActorShouldIgnoreSeatedProp: another rider of the same parent, in a
	seat the seated AI ignores */
	if (!unit || !other || unit->object.parent_object_index == NONE || other->unit.parent_seat_index == NONE ||
		unit->object.parent_object_index != other->object.parent_object_index)
	{
		return FALSE;
	}
	extension = units_seat_extension(unit->object.parent_object_index, other->unit.parent_seat_index);
	return extension && TEST_FLAG(extension->flags, _seat_ignored_by_seated_ai_bit);
}

boolean opensauce_units_rider_alarms(
	long rider_index)
{
	struct unit_datum *rider;
	struct opensauce_seat_extensions const *extension;

	if (!opensauce_map_active())
		return TRUE;
	rider = unit_try_and_get(rider_index);
	/* ActorShouldPanicAboutMountedUnit */
	if (!rider || rider->unit.parent_seat_index == NONE)
		return TRUE;
	extension = units_seat_extension(rider->object.parent_object_index, rider->unit.parent_seat_index);
	return !extension || !TEST_FLAG(extension->flags, _seat_ignored_by_mounted_ai_bit);
}

#endif
