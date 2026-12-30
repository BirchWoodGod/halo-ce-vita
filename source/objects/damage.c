/*
DAMAGE.C

symbols in this file:
00125DD0 0010:
	_damage_initialize (0000)
00125DE0 0010:
	_damage_dispose (0000)
00125DF0 0010:
	_damage_initialize_for_new_map (0000)
00125E00 0010:
	_damage_dispose_from_old_map (0000)
00125E10 0010:
	_damage_render_debug (0000)
00125E20 00e0:
	_object_initialize_vitality (0000)
00125F00 0050:
	_object_get_maximum_body_vitality (0000)
00125F50 0050:
	_object_get_maximum_shield_vitality (0000)
00125FA0 0040:
	_damage_data_new (0000)
00125FE0 0050:
	_object_restore_body (0000)
00126030 0060:
	_object_double_charge_shield (0000)
00126090 0050:
	_object_destroy_notify_children (0000)
001260E0 0050:
	_get_player_index_from_object_or_parents (0000)
00126130 0050:
	_object_can_take_damage (0000)
00126180 0050:
	_object_cannot_take_damage (0000)
001261D0 0030:
	_object_set_ranged_attack_inhibited (0000)
00126200 0030:
	_object_set_melee_attack_inhibited (0000)
00126230 0020:
	_damage_effect_new_on_object (0000)
00126250 0080:
	_object_permutation_shield_regions (0000)
001262D0 0060:
	_object_get_actual_body_vitality (0000)
00126330 0060:
	_object_get_actual_shield_vitality (0000)
00126390 0080:
	_object_deplete_shield (0000)
00126410 0380:
	_object_damage_shield (0000)
00126790 0230:
	_object_damage_aftermath (0000)
001269C0 0200:
	_damage_effect_new_at_location (0000)
00126BC0 01d0:
	_render_debug_object_damage (0000)
00126D90 00e0:
	_object_deplete_body (0000)
00126E70 0070:
	_object_destroy (0000)
00126EE0 0140:
	_object_destroy_region (0000)
00127020 0550:
	_object_damage_body (0000)
00127570 07c0:
	_object_cause_damage (0000)
00127D30 0420:
	_object_damage_update (0000)
00128150 0530:
	_area_of_effect_cause_damage_to_object (0000)
00128680 0080:
	_area_of_effect_cause_damage (0000)
00289410 006f:
	??_C@_0GP@MMLJIPGP@damage_resistance?9?$DOshield_materi@ (0000)
00289480 0020:
	??_C@_0CA@CANDACNM@c?3?2halo?2SOURCE?2objects?2damage?4c?$AA@ (0000)
002894A0 0029:
	??_C@_0CJ@DEGDFOIJ@collision?4type?$DN?$DN_collision_resul@ (0000)
002894D0 0061:
	??_C@_0GB@CBCJEGGG@?$CFs?$HMnbody?5?$CF0?43f?$HMn?5?5current?5?$CF0?43f?$HM@ (0000)
00289534 002c:
	??_C@_0CM@MBIMGLAN@no?5object?5to?5debug?$HMn?$CIpoint?5and?5p@ (0000)
00289560 0009:
	??_C@_08KBLDDAKN@?$HOdamaged?$AA@ (0000)
0028956C 003b:
	??_C@_0DL@NODEPHOL@region_index?$DO?$DN0?5?$CG?$CG?5region_index?$DM@ (0000)
002895A8 004b:
	??_C@_0EL@KFMBAJDI@damage_material?9?$DOtype?$DO?$DN0?5?$CG?$CG?5dama@ (0000)
002895F4 0028:
	??_C@_0CI@HMLKKOKN@?$CFs?3?5?$CC?$CFs?$CC?5?$CC?$CFs?$CC?5k?$DN?$CF0?42f?5S?$FL?$CF3?42f?$FN?5B@ (0000)
00289620 0041:
	??_C@_0EB@BEIFMKJC@damaged_object_count?$DMsizeof?$CIdama@ (0000)
00289668 0053:
	??_C@_0FD@MEFHNJOJ@region_index?$DN?$DNNONE?5?$HM?$HM?5?$CIregion_in@ (0000)
002896BC 0004:
	__real@3a422e45 (0000)
00456E48 004c:
	?default_damage_material@?1??object_cause_damage@@9@9 (0000)
	_global_debug_damage_object_index (0048)
*/

/* ---------- headers */

#include "cseries.h"
#include "damage.h"
#include "ai/ai.h"
#include "cseries/errors.h"
#include "effects/effects.h"
#include "effects/player_effects.h"
#include "game/cheats.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/game_statistics_internal.h"
#include "game/players.h"
#if HALO_MPBOTS
#include "mpbots.h" /* port: port/common/modes/mpbots/game/mpbots.c */
#endif
#include "hs/object_lists.h"
#include "input/input.h"
#include "interface/hud_unit.h"
#include "items/items.h"
#include "items/projectiles.h"
#include "main/console.h"
#include "math/periodic_functions.h"
#include "damage_effect_definitions.h"
#include "object_definitions.h"
#include "object_types.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "physics/collisions.h"
#include "physics/collision_usage.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_files.h"
#include "text/draw_string.h"
#include "units/unit_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "mcc_damage.h" /* port: port/common/mcc/game/mcc_damage.c */
#include "mcc_ui_teams.h"
#include "mcc_skulls.h" /* port: MCC's skulls on MCC maps */
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "stubbs_regions.h" /* port: port/linux/game/stubbs_regions.c */
#include "stubbs_functions.h" /* port: port/linux/game/stubbs_functions.c */
#include "stubbs_horde.h" /* port: port/linux/game/stubbs_horde.c */
#include "game/game_modes.h" /* port: SWAT's headshots (docs/modes.md) */
#include "ragdolls.h" /* port: display.ragdolls (port/common/modes/ragdolls/game/ragdolls.c) */
#include "opensauce_transforms.h" /* port: port/common/modes/opensauce/game/opensauce_transforms.c */
#include "opensauce_units.h" /* port: port/common/modes/opensauce/game/opensauce_units.c */
#include "lua_sapp.h" /* port: the dedicated server's Lua scripts */

/* network_game_globals.c's */
boolean network_game_distributed_client(void);
/* port/linux/game/network_damage.c's */
boolean network_damage_deals(struct damage_data const *damage, long object_index, short node_index,
	short region_index, short material_index, real_vector3d const *object_normal, boolean authorized);
boolean network_damage_replaying_kill(void);
void network_damage_player_effect(long player_index, struct damage_data const *damage, real total_damage);
void network_damage_aftermath(long object_index, struct damage_data const *damage, unsigned long being_damaged_flags,
	real shield_damage, real body_damage, real body_damage_multiplier, short body_part, short node_index,
	short region_index, short material_index, long victim_player_index);

/* set while a distributed client carries out a kill it does not decide (an
act of god: the host's word, network_distributed.c, or the world's) */
static boolean distributed_damage_authorized;

/* port/linux/game/network_damage.c's: whether a client runs the object's
shields itself (a static target's, from network version 34) */
boolean network_damage_client_runs_shields(long object_index);

/* whether this machine runs the object's shields (their stun, recharge and
overcharge): not a client of the distributed netcode, which has the host's
(damage_set_network_state), but for the static targets of a host of 34 or
later, whose shields no host sends */
#define objects_update_shields(object_index) \
	(!network_game_distributed_client() || network_damage_client_runs_shields(object_index))

/* ---------- constants */

enum
{
	_object_region_lives_until_object_dies_bit = 0,
	_object_region_forces_object_to_die_bit,
	_object_region_dies_when_object_dies_bit,
	_object_region_dies_when_object_is_damaged_bit,
	_object_region_missing_when_shield_is_zero_bit,
	_object_region_inhibits_melee_attack_bit,
	_object_region_inhibits_ranged_attack_bit,
	_object_region_inhibits_walking_bit,
	_object_region_forces_drop_weapon_bit,
	_object_region_head_destroyed_scream_bit,
	NUMBER_OF_DAMAGE_REGION_FLAGS,
};

enum
{
	_damage_material_head_bit = 0,
};

enum
{
	_damage_category_none = 0,
	_damage_category_falling,
	_damage_category_bullet,
	_damage_category_grenade,
	_damage_category_highexplosive,
	_damage_category_sniper,
	_damage_category_melee,
	_damage_category_flame,
	_damage_category_mountedweapon,
	_damage_category_vehicle,
	_damage_category_plasma,
	_damage_category_needle,
	_damage_category_shotgun,
	NUMBER_OF_DAMAGE_CATEGORIES,
};

enum
{
	_effect_vector_normal = 0,
	_effect_vector_incident,
	_effect_vector_negative_incident,
	_effect_vector_reflected,
	_effect_vector_gravity,
	NUMBER_OF_EFFECT_MARKERS,
};

enum
{
	_damage_effect_dont_scale_damage_by_distance_bit = 0,
};

enum
{
	_damage_does_not_hurt_owner_bit = 0,
	_damage_can_cause_headshots_bit,
	_damage_pings_resistant_units_bit,
	_damage_does_not_hurt_friends_bit = 3,
	_damage_does_not_ping_units_bit,
	_damage_detonates_explosives_bit,
	_damage_only_hurts_shields_bit,
	_damage_causes_flaming_death_bit,
	_damage_draw_indicators_down_bit,
	_damage_skips_shields_bit,
	_damage_does_not_hurt_infection_forms_bit = 10,
	_damage_can_cause_multiplayer_headshots_bit,
	_damage_infection_form_pop_bit = 12,
};

enum
{
	_damage_resistance_takes_shield_damage_for_children_bit = 0,
	_damage_resistance_takes_body_damage_for_children_bit,
	_damage_resistance_always_shields_friendly_damage_bit,
	_damage_resistance_children_take_area_damage_bit = 3,
	_damage_resistance_parent_never_takes_body_damage_for_us_bit,
	_damage_resistance_only_hurt_by_explosives_bit,
	_damage_resistance_only_hurt_while_occupied_bit,
};

enum
{
	_damage_side_effect_none = 0,
	_damage_side_effect_harmless,
	_damage_side_effect_lethal_to_the_unsuspecting = 2,
	_damage_side_effect_emp,
};

enum
{
	_damage_area_of_effect_collision_flags =
		FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_objects_vehicles_bit) |
		FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit),
};

/* ---------- macros */

/* ---------- structures */

struct damage_region
{
	char name[TAG_STRING_LENGTH+1];
	unsigned long flags;
	long unused0;
	real damage_threshold;
	long unused1[3];
	struct tag_reference destroyed_effect;
	struct tag_block permutations;
};

struct game_globals_falling_damage
{
	long unused0[2];
	real falling_distance_lower_bound;
	real falling_distance_upper_bound;
	struct tag_reference falling_damage;
	long terminal_velocity_unused[2];
	real maximum_distance;
	struct tag_reference maximum_distance_damage;
	struct tag_reference vehicle_hit_environment_damage_effect;
	struct tag_reference vehicle_killed_unit_damage_effect;
	struct tag_reference vehicle_collision_damage;
	struct tag_reference flaming_death_damage;
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};

typedef char damage_region_size_assert[
	sizeof(struct damage_region) == 0x54 ? 1 : -1];
typedef char game_globals_falling_damage_size_assert[
	sizeof(struct game_globals_falling_damage) == 0x98 ? 1 : -1];
typedef char game_globals_falling_damage_effect_offset_assert[
	offsetof(struct game_globals_falling_damage, falling_damage) +
		offsetof(struct tag_reference, index) == 0x1C ? 1 : -1];

typedef char object_deplete_body_definition_index_offset_assert[
	offsetof(struct object_datum, definition_index) == 0x00 ? 1 : -1];
typedef char object_deplete_body_type_offset_assert[
	offsetof(struct object_datum, object) + offsetof(struct _object_datum, type) == 0x64 ? 1 : -1];
typedef char object_deplete_body_damage_flags_offset_assert[
	offsetof(struct object_datum, object) + offsetof(struct _object_datum, damage_flags) == 0xB6 ? 1 : -1];
typedef char object_deplete_body_next_object_offset_assert[
	offsetof(struct object_datum, object) + offsetof(struct _object_datum, next_object_index) == 0xC4 ? 1 : -1];
typedef char object_deplete_body_first_child_offset_assert[
	offsetof(struct object_datum, object) + offsetof(struct _object_datum, first_child_object_index) == 0xC8 ? 1 : -1];
typedef char object_deplete_body_player_index_offset_assert[
	offsetof(struct unit_datum, unit) + offsetof(struct _unit_datum, player_index) == 0x1C8 ? 1 : -1];
typedef char object_deplete_body_parent_seat_offset_assert[
	offsetof(struct unit_datum, unit) + offsetof(struct _unit_datum, parent_seat_index) == 0x2A0 ? 1 : -1];
typedef char object_deplete_body_collision_model_offset_assert[
	offsetof(struct object_definition, object) + offsetof(struct _object_definition, collision_model) + offsetof(struct tag_reference, index) == 0x7C ? 1 : -1];
typedef char object_deplete_body_effect_offset_assert[
	offsetof(struct collision_model, resistance) + offsetof(struct damage_resistance, body_depleted_effect) + offsetof(struct tag_reference, index) == 0xB4 ? 1 : -1];
typedef char object_destroy_effect_offset_assert[
	offsetof(struct collision_model, resistance) + offsetof(struct damage_resistance, body_destroyed_effect) + offsetof(struct tag_reference, index) == 0xC8 ? 1 : -1];
typedef char object_destroy_region_regions_destroyed_flags_offset_assert[
	offsetof(struct object_datum, object) + offsetof(struct _object_datum, regions_destroyed_flags) == 0x124 ? 1 : -1];
typedef char object_destroy_region_regions_block_offset_assert[
	offsetof(struct collision_model, resistance) + offsetof(struct damage_resistance, regions) == 0x240 ? 1 : -1];
typedef char object_destroy_region_flags_offset_assert[
	offsetof(struct damage_region, flags) == 0x20 ? 1 : -1];
typedef char object_destroy_region_destroyed_effect_offset_assert[
	offsetof(struct damage_region, destroyed_effect) + offsetof(struct tag_reference, index) == 0x44 ? 1 : -1];
typedef char object_damage_body_region_damage_offset_assert[
	offsetof(struct object_datum, object) + offsetof(struct _object_datum, region_damage) == 0x128 ? 1 : -1];
typedef char object_damage_body_damage_threshold_offset_assert[
	offsetof(struct damage_region, damage_threshold) == 0x28 ? 1 : -1];
typedef char object_damage_body_driver_offset_assert[
	offsetof(struct unit_datum, unit) + offsetof(struct _unit_datum, driver_object_index) == 0x2D4 ? 1 : -1];
typedef char object_damage_body_localized_effect_offset_assert[
	offsetof(struct damage_resistance, localized_damage_effect) + offsetof(struct tag_reference, index) == 0x7C ? 1 : -1];
typedef char object_damage_body_body_destroyed_threshold_offset_assert[
	offsetof(struct damage_resistance, body_destroyed_threshold) == 0xB8 ? 1 : -1];

/* ---------- prototypes */

static long get_player_index_from_object_or_parents(
	long object_index);

static void object_permutation_shield_regions(
	long object_index,
	boolean active);
static void area_of_effect_cause_damage_to_object(
	struct damage_data *damage,
	long object_index,
	boolean damage_next_object);

static void damage_effect_new_on_object(
	long effect_definition_index,
	long object_index);

static void damage_effect_new_at_location(
	long effect_definition_index,
	long object_index,
	short node_index,
	real_point3d const *position,
	real_vector3d const *direction,
	real_vector3d const *normal);

static void object_destroy_region(
	long object_index,
	short region_index);
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
/* port: whose damage destroys a region now (stubbs_horde.c's region stun) */
static long stubbs_region_attacker_object_index = NONE;
#endif
static void damage_material_type_error(
	short material_type);

/* ---------- globals */

boolean debug_damage;

/* Name and type from the 2003 PC demo PDB ONLY (file static long); HCEX has no such static, so
   the name is singly attested. January corroborates the storage: .bss +0x48, after
   object_cause_damage's default material. Both statics are uninitialised and VC7 orders
   uninitialised statics by a hash of their names, so this name takes part in producing
   January's order; no other name was tested. */
static long global_debug_damage_object_index;

/* ---------- public code */

void damage_initialize(void)
{
	return;
}

void damage_dispose(void)
{
	return;
}

void damage_initialize_for_new_map(void)
{
	global_debug_damage_object_index = NONE;
	return;
}

void damage_dispose_from_old_map(void)
{
	return;
}

void damage_render_debug(void)
{
	return;
}

void object_initialize_vitality(
	long object_index,
	real *custom_body_vitality,
	real *custom_shield_vitality)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *definition = object_definition_get(object->definition_index);
	real maximum_body_vitality = 0.f;
	real maximum_shield_vitality = 0.f;

	if (definition->object.collision_model.index != NONE)
	{
		struct collision_model *collision_model =
			collision_model_definition_get(definition->object.collision_model.index);

		if (collision_model)
		{
			maximum_body_vitality = collision_model->resistance.maximum_body_vitality;
			maximum_shield_vitality = collision_model->resistance.maximum_shield_vitality;
		}
	}

	if (custom_body_vitality)
		maximum_body_vitality = *custom_body_vitality;

	if (custom_shield_vitality)
		maximum_shield_vitality = *custom_shield_vitality;

	object->object.maximum_body_vitality = maximum_body_vitality;
	object->object.maximum_shield_vitality = maximum_shield_vitality;
	object->object.body_vitality = maximum_body_vitality > 0.f ? 1.f : 0.f;
	object->object.shield_vitality = maximum_shield_vitality > 0.f ? 1.f : 0.f;
	return;
}

real object_get_maximum_body_vitality(
	long object_index,
	boolean ignore_difficulty)
{
	struct object_datum *object = object_get(object_index);
	real result = object->object.maximum_body_vitality;

	if (!ignore_difficulty)
		result *= game_difficulty_get_team_value(1, object->object.owner_team_index); HALO2(result *= h2_skulls_vitality_scale(object_index);)

	return result;
}

real object_get_maximum_shield_vitality(
	long object_index,
	boolean ignore_difficulty)
{
	struct object_datum *object = object_get(object_index);
	real result = object->object.maximum_shield_vitality;

	if (!ignore_difficulty)
		result *= game_difficulty_get_team_value(2, object->object.owner_team_index); HALO2(result *= h2_skulls_vitality_scale(object_index);)

	return result;
}

real object_get_actual_body_vitality(
	long object_index,
	boolean ignore_difficulty)
{
	real body_vitality = object_get(object_index)->object.body_vitality;
	real result = object_get_maximum_body_vitality(object_index, ignore_difficulty);

	result *= body_vitality;

	return result;
}

real object_get_actual_shield_vitality(
	long object_index,
	boolean ignore_difficulty)
{
	real shield_vitality = object_get(object_index)->object.shield_vitality;
	real result = object_get_maximum_shield_vitality(object_index, ignore_difficulty);

	result *= shield_vitality;

	return result;
}

void damage_data_new(
	struct damage_data *damage_data,
	long definition_index)
{
	csmemset(damage_data, 0, sizeof(*damage_data));
	damage_data->definition_index = definition_index;
	damage_data->material_type = NONE;
	damage_data->owner_player_index = NONE;
	damage_data->owner_object_index = NONE;
	damage_data->owner_team_index = NONE;
	damage_data->location.cluster_index = NONE;
	damage_data->location.bonus = NONE;
	damage_data->scale = 1.f;
	damage_data->multiplier = 1.f;
	return;
}

boolean object_restore_body(
	long object_index)
{
	struct object_datum *object = object_get(object_index);
	boolean restored = FALSE;

	if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
		object->object.body_vitality < 1.f)
	{
		object->object.body_vitality = 1.f;
		restored = TRUE;
	}

	return restored;
}

boolean object_double_charge_shield(
	long object_index)
{
	struct object_datum *object = object_get(object_index);
	boolean charged = object->object.shield_vitality <= 1.f;

	if (charged)
	{
		SET_FLAG(object->object.damage_flags, _object_shield_over_charging_bit, TRUE);
		if (object->object.shield_vitality == 0.f)
			object->object.shield_vitality = 0.01f;

		object->object.shield_stun_ticks = 0;
	}

	return charged;
}

void object_deplete_body(
	long object_index)
{
	struct object_datum *object;
	word damage_flags;

	object = object_get(object_index);
	damage_flags = object->object.damage_flags;
	if (!TEST_FLAG(damage_flags, _object_dead_bit))
	{
		struct object_definition *definition;
		long collision_model_index;

		SET_FLAG(damage_flags, _object_dead_bit, TRUE);
		object->object.damage_flags = damage_flags;

		definition = object_definition_get(object->definition_index);
		collision_model_index = definition->object.collision_model.index;
		if (collision_model_index != NONE)
		{
			struct collision_model *collision_model;

			collision_model = collision_model_definition_get(collision_model_index);
			damage_effect_new_on_object(
				collision_model->resistance.body_depleted_effect.index,
				object_index);
		}

		if (object->object.type == _object_type_vehicle)
		{
			long unit_index;

			unit_index = object->object.first_child_object_index;
			while (unit_index != NONE)
			{
				struct unit_datum *unit;

				unit = (struct unit_datum *)object_get(unit_index);
				if (unit->object.type == _object_type_biped &&
					(unit->unit.player_index == NONE || !cheat.deathless_player) &&
					unit->unit.parent_seat_index != NONE &&
					/* port: unless its seat says it lives on, OpenSauce's
					(only on an OpenSauce map: port/common/modes/opensauce/game/opensauce_units.c) */
					!opensauce_units_rider_survives(unit_index))
				{
					unit_kill(unit_index);
				}

				unit_index = unit->object.next_object_index;
			}
		}

		object_deplete_shield(object_index);
	}

	return;
}

static void object_destroy_notify_children(
	long object_index)
{
	struct object_datum *object = object_get(object_index);
	long child_object_index = object->object.first_child_object_index;

	while (child_object_index != NONE)
	{
		long next_object_index = object_get(child_object_index)->object.next_object_index;

		if (!object_type_handle_parent_destroyed(child_object_index))
			object_destroy_notify_children(child_object_index);

		child_object_index = next_object_index;
	}

	return;
}

void object_destroy(
	long object_index)
{
	struct object_datum *object;
	struct object_definition *definition;
	long collision_model_index;

	object = object_get(object_index);
	definition = object_definition_get(object->definition_index);

	object_deplete_body(object_index);

	collision_model_index = definition->object.collision_model.index;
	if (collision_model_index != NONE)
	{
		struct collision_model *collision_model;

		collision_model = collision_model_definition_get(collision_model_index);
		HALO2(extern boolean h2_explosive_blast(long object_index, long effect_index); if (!h2_explosive_blast(object_index, collision_model->resistance.body_destroyed_effect.index)))
		damage_effect_new_on_object(
			collision_model->resistance.body_destroyed_effect.index,
			object_index);
	}

	object_destroy_notify_children(object_index);
	object_delete(object_index);

	return;
}

void object_deplete_shield(
	long object_index)
{
	struct object_datum *object = object_get(object_index);

	if (!TEST_FLAG(object->object.damage_flags, _object_shield_depleted_bit))
	{
		struct object_definition *definition = object_definition_get(object->definition_index);
		long collision_model_index = definition->object.collision_model.index;

		if (collision_model_index != NONE)
		{
			struct collision_model *collision_model =
				collision_model_definition_get(collision_model_index);

			damage_effect_new_on_object(
				collision_model->resistance.shield_depleted_effect.index,
				object_index);
		}

		object->object.current_shield_damage = 0.f;
		SET_FLAG(object->object.damage_flags, _object_shield_depleted_bit, TRUE);
		object_permutation_shield_regions(object_index, FALSE); HALO2({ void object_deplete_shield_halo3_regions(long, long); object_deplete_shield_halo3_regions(object_index, collision_model_index); })
	}

	return;
}

void render_debug_object_damage(
	void)
{
	if (debug_damage)
	{
		char buffer[2048];
		struct collision_result collision;
		real_vector3d direction;
		rectangle2d bounds = render.camera.window_bounds;

		bounds.x0 += 320;
		if (global_debug_damage_object_index == NONE)
		{
			_snprintf(
				buffer,
				sizeof(buffer),
				"no object to debug|n(point and press space)");
		}
		else
		{
			struct object_datum *object =
				object_try_and_get(global_debug_damage_object_index);

			if (object)
			{
				_snprintf(
					buffer,
					sizeof(buffer),
					"%s|nbody %0.3f|n  current %0.3f|n  recent %0.3f|nshield %0.3f|n  current %0.3f|n  recent %0.3f|n",
					strrchr(tag_get_name(object->definition_index), '\\'),
					(double)object->object.body_vitality,
					(double)object->object.current_body_damage,
					(double)object->object.recent_body_damage,
					(double)object->object.shield_vitality,
					(double)object->object.current_shield_damage,
					(double)object->object.recent_shield_damage);
			}
			else
			{
				global_debug_damage_object_index = NONE;
			}
		}

		draw_string_set_format(NONE, 0, 0);
		draw_string_set_color(global_real_argb_white);
		rasterizer_draw_string(&bounds, NULL, NULL, 0, buffer);

		if (input_key_is_down(_key_space))
		{
			long unit_index = NONE;

			if (render.local_player_index != NONE)
			{
				unit_index = player_get(
					local_player_get_player_index(render.local_player_index))->unit_index;
			}

			scale_vector3d(&render.camera.forward, 50.f, &direction);
			if (collision_test_vector(
				FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit),
				&render.camera.position,
				&direction,
				unit_index,
				&collision))
			{
				match_assert(
					"c:\\halo\\SOURCE\\objects\\damage.c",
					0x794,
					collision.type==_collision_result_object);
				global_debug_damage_object_index = collision.object_index;
			}
		}
	}

	return;
}

void object_can_take_damage(
	long object_list_index)
{
	long reference_index;
	long object_index = object_list_get_first(object_list_index, &reference_index);

	while (object_index != NONE)
	{
		/* port: a listed object deleted since is passed over (#1861) */
		struct object_datum *object = object_try_and_get(object_index);

		if (object)
			SET_FLAG(object->object.damage_flags, _object_cannot_take_damage_bit, FALSE);
		object_index = object_list_get_next(object_list_index, &reference_index);
	}

	return;
}

void object_cannot_take_damage(
	long object_list_index)
{
	long reference_index;
	long object_index = object_list_get_first(object_list_index, &reference_index);

	while (object_index != NONE)
	{
		/* port: a listed object deleted since is passed over (#1861) */
		struct object_datum *object = object_try_and_get(object_index);

		if (object)
			SET_FLAG(object->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
		object_index = object_list_get_next(object_list_index, &reference_index);
	}

	return;
}

void object_set_ranged_attack_inhibited(
	long object_index,
	boolean inhibited)
{
	/* port: an object deleted since the script had it is none (#1861) */
	if (object_try_and_get(object_index))
	{
		struct object_datum *object = object_get(object_index);
		SET_FLAG(object->object.damage_flags, _object_ranged_attack_inhibited_bit, inhibited);
	}

	return;
}

void object_set_melee_attack_inhibited(
	long object_index,
	boolean inhibited)
{
	/* port: an object deleted since the script had it is none (#1861) */
	if (object_try_and_get(object_index))
	{
		struct object_datum *object = object_get(object_index);
		SET_FLAG(object->object.damage_flags, _object_melee_attack_inhibited_bit, inhibited);
	}

	return;
}

/* port: a shield's stun time in ticks, as the Xbox works it out: the
product in the x87's wider precision, cut to a 64-bit integer by its _ftol
(fistp qword), of which the short keeps the low 16 bits. A cast straight to
short is undefined past 32767 ticks and differs by CPU: x86-64 gives 0, so a
shield whose stun time is "never" (SPV3's Brute bosses, 1e10 seconds)
recharged in full on the next tick and the Brute could not be hurt; arm64
gave -1. Smaller values now agree with the Xbox too: the old float product
could round a fraction of a second to one tick more (0.7 s gave 21, the Xbox
20). Every stock map's stun times are whole seconds, which give the same
ticks either way */
static short damage_shield_stun_ticks(
	real seconds)
{
	double ticks = (double)seconds * TICKS_PER_SECOND;

	if (!(ticks > -9.2e18 && ticks < 9.2e18))
		return 0;

	return (short)(long long)ticks;
}

static void object_damage_shield(
	long object_index,
	struct damage_resistance const *damage_resistance,
	struct damage_resistance_material const *damage_material,
	struct damage_definition const *damage_definition,
	struct damage_data *damage,
	unsigned long *being_damaged_flags,
	real *shield_damage_reference,
	real *total_damage_reference)
{
	struct object_datum *object = object_get(object_index);
	real total_damage = *total_damage_reference;
	boolean negligible_damage = FALSE;
	real shield_damage = total_damage;
	boolean ignore_difficulty = FALSE;
	real maximum_shield_vitality;
	real inverse_maximum_shield_vitality;

	(void)damage;

	if (!game_engine_running() &&
		damage_definition->category == _damage_category_falling &&
		object->object.owner_team_index == _game_team_player)
	{
		ignore_difficulty = TRUE;
	}

	if (object->object.shield_vitality > 0.f)
	{
		maximum_shield_vitality =
			object_get_maximum_shield_vitality(object_index, ignore_difficulty);
		inverse_maximum_shield_vitality = maximum_shield_vitality > 0.f
			? 1.f / maximum_shield_vitality
			: 0.f;

		if (!TEST_FLAG(
				*being_damaged_flags,
				_object_being_damaged_by_friendly_bit) ||
			!TEST_FLAG(
				damage_resistance->flags,
				_damage_resistance_always_shields_friendly_damage_bit))
		{
			shield_damage =
				(1.f - damage_material->shield_leak_fraction) * total_damage;
			if (object->object.shield_vitality <=
					damage_resistance->shield_failure_threshold &&
				damage_resistance->shield_failure_threshold > 0.f)
			{
				real shield_failure = transition_function_evaluate(
					damage_resistance->shield_failure_function,
					object->object.shield_vitality /
						damage_resistance->shield_failure_threshold);

				shield_damage *=
					(1.f - damage_resistance->maximum_shield_failure) *
						shield_failure +
					damage_resistance->maximum_shield_failure;
			}
		}

		if (TEST_FLAG(
				object->object.damage_flags,
				_object_shield_over_charging_bit))
		{
			shield_damage = total_damage;
			total_damage = 0.f;
		}
		else
		{
			real actual_shield_damage;
			real normalized_shield_damage;

			if (shield_damage < 0.f)
				shield_damage = 0.f;
			total_damage -= shield_damage;

			if (TEST_FLAG(
					*being_damaged_flags,
					_object_being_damaged_by_friendly_bit) &&
				TEST_FLAG(
					*being_damaged_flags,
					_object_being_damaged_multiplied_by_difficulty_bit))
			{
				real difficulty =
					game_difficulty_get_value(_game_difficulty_value_enemy_damage);

				if (difficulty > 0.f HALO2(&& !__extension__ ({ boolean h2_ai_spec_full_damage(void); h2_ai_spec_full_damage(); })))
					shield_damage /= difficulty;
			}

			actual_shield_damage =
				damage_material->shield_damage_multiplier * shield_damage;
			match_vassert(
				"c:\\halo\\SOURCE\\objects\\damage.c",
				1550,
				damage_resistance->shield_material_type >= 0 &&
					damage_resistance->shield_material_type < NUMBER_OF_MATERIAL_TYPES,
				"damage_resistance->shield_material_type>=0 && damage_resistance->shield_material_type<NUMBER_OF_MATERIAL_TYPES");
			/* port: a material the modifiers have, or no modifier (a map's type;
			retail's are 0-30) */
			HALO2(if (__extension__ ({ boolean h2_damage_class_scale(void const *definition, unsigned short armor_class, real *damage); h2_damage_class_scale(damage_definition, damage_resistance->pad0, &actual_shield_damage); })) { } else) if (VALID_INDEX(damage_resistance->shield_material_type, NUMBER_OF_MATERIAL_TYPES))
			{
				actual_shield_damage *= damage_definition->material_modifiers[
					damage_resistance->shield_material_type];
			}
			else
			{
				damage_material_type_error(damage_resistance->shield_material_type);
			}
			if (actual_shield_damage < _real_epsilon)
				negligible_damage = TRUE;

			normalized_shield_damage =
				actual_shield_damage * inverse_maximum_shield_vitality;
			if (normalized_shield_damage > object->object.shield_vitality ||
				damage_definition->side_effect == _damage_side_effect_emp)
			{
				real excess_damage =
					actual_shield_damage -
					maximum_shield_vitality * object->object.shield_vitality; HALO2({ boolean h3_spec_rules(void); boolean h3_spec_damage_stops_at_shield(long definition_index); /* port: the spill-over 1:1 at the body's rate on a Halo 3 level too; rifle/pistol melee, Banshee bomb stop at the shield */ if ((h2_damage_rules_fast() || h3_spec_rules()) && shield_damage > _real_epsilon && actual_shield_damage > _real_epsilon) excess_damage *= shield_damage / actual_shield_damage; if (h3_spec_damage_stops_at_shield(damage->definition_index)) excess_damage = 0.f; })

				if (excess_damage > 0.f)
					total_damage += excess_damage;
				object->object.shield_vitality = 0.f;
				if (!TEST_FLAG(
						object->object.damage_flags,
						_object_shield_depleted_bit))
				{
					object_deplete_shield(object_index);
					SET_FLAG(
						*being_damaged_flags,
						_object_being_damaged_shield_depleted_bit,
						TRUE);
				}
			}
			else
			{
				if (!TEST_FLAG(
						object->object.damage_flags,
						_object_cannot_take_damage_bit))
				{
					object->object.shield_vitality -= normalized_shield_damage;
				}

				if (!TEST_FLAG(
						object->object.damage_flags,
						_object_passed_shield_damage_threshold_bit) &&
					object->object.shield_vitality <
						damage_resistance->shield_damaged_effect_threshold)
				{
					damage_effect_new_on_object(
						damage_resistance->shield_damaged_effect.index,
						object_index);
					SET_FLAG(
						object->object.damage_flags,
						_object_passed_shield_damage_threshold_bit,
						TRUE);
				}
			}
		}

		if (!negligible_damage)
		{
			real normalized_damage =
				(*total_damage_reference - total_damage) *
				inverse_maximum_shield_vitality;

			object->object.shield_damage_decay_timer = 0; HALO2({ extern void h2_ai_shield_glow_damage(long object_index, real normalized_damage); h2_ai_shield_glow_damage(object_index, normalized_damage); })
			if (!TEST_FLAG(
					object->object.damage_flags,
					_object_shield_depleted_bit))
			{
				object->object.current_shield_damage = 1.f;
			}
			object->object.recent_shield_damage += normalized_damage;
			if (object->object.current_shield_damage > 1.f)
				object->object.current_shield_damage = 1.f;
			if (object->object.recent_shield_damage > 1.f)
				object->object.recent_shield_damage = 1.f;
		}
	}
	else
	{
		shield_damage = 0.f;
		object->object.shield_vitality = 0.f;
	}

	if (shield_damage >= damage_resistance->minimum_shield_stun_damage ||
		object->object.shield_vitality == 0.f)
	{
		object->object.shield_stun_ticks =
			damage_shield_stun_ticks(damage_resistance->shield_stun_time); HALO2({ extern short h2_ai_spec_shield_delay(long object_index, short ticks); object->object.shield_stun_ticks = h2_ai_spec_shield_delay(object_index, object->object.shield_stun_ticks); })
	}

	*shield_damage_reference = shield_damage;
	*total_damage_reference = total_damage;
	return;
}

/* port: damage from a player who is gone (an older checkpoint's, a grenade
still flying) keeps its object and team, but not his handle, which a new
player in his slot would get the credit of; after the network's admission
of the damage (network_damage_deals), which needs the handle */
static void damage_data_validate_owner(
	struct damage_data *damage)
{
	if (damage->owner_player_index != NONE && !player_try_and_get(damage->owner_player_index))
		damage->owner_player_index = NONE;
	/* port: nor does damage keep an owner object that is gone */
	if (damage->owner_object_index != NONE && !object_try_and_get(damage->owner_object_index))
		damage->owner_object_index = NONE;
}

#ifndef HALO_XBOX_CONSOLE
static void damage_port_hit_sound(long object_index, struct damage_data const *damage, real total_damage);
#endif

static void object_damage_aftermath(
	long object_index,
	struct damage_data *damage,
	unsigned long being_damaged_flags,
	real shield_damage,
	real body_damage,
	real body_damage_multiplier,
	short body_part)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *object_definition =
		object_definition_get(object->definition_index);
	struct damage_effect_definition *damage_effect =
		damage_effect_definition_get(damage->definition_index);

	/* port: (a client's replay of the host's nonlethal damage too) */
	damage_data_validate_owner(damage); HALO2(/* port: a blow to a Halo 2 level's physics prop (ragdolls_props.c) */ ragdolls_props_note_damage(object_index, damage);)
#ifdef HALO_PORT_RAGDOLLS
	/* port: the blow, for the ragdoll of a death it brings or one it strikes
	(port/common/modes/ragdolls/game/ragdolls.c; only the picture) */
	ragdolls_note_damage(object_index, damage);
#endif

	HALO2(real_vector3d h3_op_acceleration = { 0.f, 0.f, 0.f }; boolean h3_op_owned = __extension__ ({ boolean h3_objphys_damage(long, struct damage_data const *, unsigned long, real_vector3d *); boolean h3_objphys_owns_push(long, unsigned long); /* port: a Halo 3 crate's, corpse's or ground item's push (h3_objphys.c) */ h3_objphys_damage(object_index, damage, being_damaged_flags, &h3_op_acceleration); h3_objphys_owns_push(object_index, damage->flags); });)
	if (object_definition->object.acceleration_scale > _real_epsilon)
	{
		real_vector3d direction = damage->direction;
		real_vector3d acceleration;
		real acceleration_scale;
		boolean mcc_accelerate_unit; /* port: MCC signed/vector damage impulses */

		direction.k += 0.45f;
		normalize3d(&direction);
		acceleration_scale =
			damage_effect->damage.instantaneous_acceleration *
			object_definition->object.acceleration_scale *
			0.033333335f; HALO2(if (h2_skull_on(10 /* _h2_skull_sputnik */)) acceleration_scale *= 3.f;)
		scale_vector3d(&direction, acceleration_scale, &acceleration);
		/* port: MCC extension data cannot be represented by a scalar impulse. */
		mcc_accelerate_unit = mcc_damage_acceleration(&damage_effect->damage,
			object_definition->object.acceleration_scale, &direction, &acceleration);
		/* port: MCC's Sputnik skull, objects "more easily displaced" (mcc_skulls.c) */
		scale_vector3d(&acceleration, mcc_skulls_impulse_scale(), &acceleration);
		HALO2(if (h3_op_owned) acceleration = h3_op_acceleration;)

		switch (object->object.type)
		{
		case _object_type_projectile:
			projectile_accelerate(object_index, &acceleration);
			break;

		case _object_type_weapon:
		case _object_type_equipment:
		case _object_type_garbage:
			item_accelerate(
				object_index,
				&acceleration,
				damage->scale > 0.5f &&
					TEST_FLAG(
						damage_effect->damage.flags,
						_damage_detonates_explosives_bit));
			break;

		case _object_type_biped:
		case _object_type_vehicle:
			{
				struct unit_datum const *unit = (struct unit_datum const *)object;

				if (mcc_accelerate_unit && /* port: MCC admission, legacy scalar gate otherwise */
					!TEST_FLAG(unit->unit.flags, _unit_impervious_bit))
				{
					if (object->object.type == _object_type_biped)
					{
						HALO2({ void h3_phys_blast_push(long, struct damage_data const *, real_vector3d *); /* port: a blast's push on a Halo 3 unit (h3_spec_physics.c) */ h3_phys_blast_push(object_index, damage, &acceleration); })
						HALO2({ boolean h3_anim_bullet_push(long, unsigned long, long, real_vector3d const *); /* port: Halo 3's rounds push a living biped without turning or lifting it (h3_anim.c) */ if (h3_anim_bullet_push(object_index, damage->flags, damage->definition_index, &acceleration)) break; })
						HALO2({ void h2_spec_death_push(long); /* port: the facing before the push turns the body (h2_spec_play.c) */ h2_spec_death_push(object_index); { boolean h2_spec_bullet_push(long, unsigned long, short, real_vector3d const *); /* port: a round or a melee blow keeps a living Halo 2 biped's facing and footing (h2_spec_play.c) */ if (h2_spec_bullet_push(object_index, damage->flags, damage_effect->damage.category, &acceleration)) break; } })
						biped_accelerate(object_index, &acceleration);
					}
					else if (object->object.type == _object_type_vehicle)
					{
						if (TEST_FLAG(
								damage_effect->damage.flags,
								_damage_detonates_explosives_bit))
						{
							scale_vector3d(&acceleration, 2.f, &acceleration);
						}
						vehicle_accelerate(object_index, &acceleration);
					}
				}
			}
			break;

		default:
			break;
		}
	}

	/* port: a Halo 2 level's kill is told from the dead unit's marks
	(h2_medals.c): the killing blow's, before its kill is counted below
	(unit_damage_aftermath's come after it) */
	HALO2({ boolean h2_rules_level(void); short h2_medals_damage_marks(long, struct damage_data const *, short); if (TEST_FLAG(_object_mask_unit, object->object.type) && TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit) && h2_rules_level()) unit_get(object_index)->unit.last_damage_category = h2_medals_damage_marks(object_index, damage, damage_effect->damage.category); else if (TEST_FLAG(_object_mask_unit, object->object.type) && TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit)) { boolean h3_medals_level(void); short h3_medals_damage_marks(long, struct damage_data const *, short); if (h3_medals_level()) unit_get(object_index)->unit.last_damage_category = h3_medals_damage_marks(object_index, damage, damage_effect->damage.category); } })
	if (game_engine_can_score() &&
		!TEST_FLAG(damage->flags, _damage_no_statistics_bit))
	{
		game_statistics_record_damage(
			object_index,
			shield_damage + body_damage,
			damage->owner_player_index,
			damage->owner_object_index,
			damage->owner_team_index);
		if (TEST_FLAG(
				being_damaged_flags,
				_object_being_damaged_body_depleted_bit))
		{
#ifdef HALO_PORT_GAME_REPORTS
			/* (the damage of the kill about to be counted, for the game
			list's statistics recorder: port/linux/game/game_stats.c) */
			void game_stats_kill_damage(long definition_index);

			game_stats_kill_damage(damage->definition_index);
#endif
#ifdef HALO_GAME_BROWSER
			/* port: (and its category, for the game modes layer's kill
			rules: game_modes.c) */
			game_mode_kill_damage(damage_effect->damage.category);
#endif
			game_statistics_record_kill(
				object_index,
				damage->owner_player_index,
				damage->owner_object_index,
				damage->owner_team_index);
#ifdef HALO_GAME_BROWSER
			game_mode_kill_damage(NONE);
#endif
#ifdef HALO_PORT_GAME_REPORTS
			game_stats_kill_damage(NONE);
#endif
		}
	}
	else if (game_engine_can_score())
	{
		long player_index = player_index_from_unit_index(object_index);

		/* port: a player's unit only (a body the host has dead, killed with
		no statistics on a machine that joined after, is no player's) */
		if (player_index != NONE)
		{
			/* An MCC team-change death must come from this exact no-statistics
			 * cause, not a real suicide racing the pending unit flag. */
			mcc_ui_team_respawn_damage(player_index, object_index,
				TEST_FLAG(damage->flags, _damage_no_statistics_bit) != 0);
			game_engine_player_killed(
				player_index,
				object_index,
				player_index,
				TRUE);
			mcc_ui_team_respawn_damage(player_index, object_index, FALSE);
		}
	}

	if (TEST_FLAG(_object_mask_unit, object->object.type))
	{
#ifndef HALO_XBOX_CONSOLE
		damage_port_hit_sound(object_index, damage, shield_damage + body_damage);
#endif
		unit_damage_aftermath(
			object_index,
			damage,
			being_damaged_flags,
			shield_damage,
			body_damage,
			body_damage_multiplier,
			body_part);
		/* port: an OpenSauce map's actor may transform from the damage
		(port/common/modes/opensauce/game/opensauce_transforms.c); any other map, nothing */
		opensauce_transforms_unit_damaged(object_index, damage);
	}

	return;
}

#ifndef HALO_XBOX_CONSOLE
/* port: audio.hit_sounds, as Halo PC's multiplayer had: a short tone for
the local player whose damage hit another player's unit (the aftermath
runs on the host, and on a client as a replay of the host's, so a client
hears its own hits), once a tick however many hits land in it; off, the
Xbox's, by default; not in the Xbox's build */
static void damage_port_hit_sound(
	long object_index,
	struct damage_data const *damage,
	real total_damage)
{
	extern int config_boolean(char const *name);
	extern unsigned long config_changes(void);
	static unsigned long read_at = (unsigned long)-1;
	static boolean enabled = FALSE;
	static long played_tick = NONE;
	long player_index;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("audio.hit_sounds") != 0;
	}
	if (!enabled || total_damage <= 0.0f || damage->owner_player_index == NONE || !game_engine_running())
		return;
	player_index = player_index_from_unit_index(object_index);
	if (player_index == NONE || player_index == damage->owner_player_index ||
		player_get(damage->owner_player_index)->local_player_index == NONE)
	{
		return;
	}
	if (played_tick == game_time_get())
		return;
	played_tick = game_time_get();
	game_engine_play_hit_sound();
	return;
}
#endif

static void object_damage_body(
	long object_index,
	short region_index,
	short node_index,
	real_vector3d const *object_normal,
	struct damage_resistance const *damage_resistance,
	struct damage_resistance_material const *damage_material,
	struct damage_definition const *damage_definition,
	struct damage_data *damage,
	unsigned long *being_damaged_flags,
	real *body_damage,
	real *body_damage_multiplier,
	real total_damage)
{
	struct object_datum *object = object_get(object_index);
	real damage_amount = damage_material->body_damage_multiplier*total_damage;
	boolean ignore_difficulty = FALSE;
	real maximum_body_vitality;
	real inverse_maximum_body_vitality;
	real actual_damage;

	if (TEST_FLAG(damage_resistance->flags, _damage_resistance_only_hurt_while_occupied_bit) &&
		object->object.type == _object_type_vehicle &&
		unit_get(object_index)->unit.driver_object_index == NONE)
	{
		damage_amount = 0.f;
	}

	if (!game_engine_running() &&
		damage_definition->category == _damage_category_falling &&
		object->object.owner_team_index == _game_team_player)
	{
		ignore_difficulty = TRUE;
	}

	maximum_body_vitality = object_get_maximum_body_vitality(object_index, ignore_difficulty);
	if (maximum_body_vitality > 0.f)
		inverse_maximum_body_vitality = 1.f/maximum_body_vitality;
	else
		inverse_maximum_body_vitality = 0.f;

	actual_damage = damage_amount;
	if (TEST_FLAG(*being_damaged_flags, _object_being_damaged_by_friendly_bit))
	{
		actual_damage = (1.f - damage_resistance->friendly_damage_resistance)*damage_amount;
		if (TEST_FLAG(*being_damaged_flags, _object_being_damaged_multiplied_by_difficulty_bit))
		{
			real difficulty = game_difficulty_get_value(_game_difficulty_value_enemy_damage);

			if (difficulty > 0.f HALO2(&& !__extension__ ({ boolean h2_ai_spec_full_damage(void); h2_ai_spec_full_damage(); })))
				actual_damage /= difficulty;
		}
	}
	actual_damage *= inverse_maximum_body_vitality; HALO2(real h3_engine_scale = (damage_amount > 0.f ? actual_damage * maximum_body_vitality / damage_amount : (damage_material->body_damage_multiplier > 0.f && total_damage > 0.f ? 0.f : 1.f)) * (inverse_maximum_body_vitality > 0.f ? object_get_maximum_body_vitality(object_index, TRUE) * inverse_maximum_body_vitality : 1.f); /* port: what the engine scales a hit by - friendly-fire resistance, difficulty, the vitality's difficulty scale, "only hurt while occupied" - kept for a Halo 3 vehicle's own points per hit */)

	match_vassert(
		"c:\\halo\\SOURCE\\objects\\damage.c",
		1295,
		damage_material->material_type>=0 && damage_material->material_type<NUMBER_OF_MATERIAL_TYPES,
		"damage_material->type>=0 && damage_material->type<NUMBER_OF_MATERIAL_TYPES");
	/* port: a material the modifiers have, or no modifier (a map's type;
	retail's are 0-32) */
		HALO2(if (__extension__ ({ boolean h3_spec_damage_class_scale(void const *definition, struct damage_resistance_material const *material, real *damage); /* port: a Halo 3 character's body armor class (h3_spec_weapons.c) */ h3_spec_damage_class_scale(damage_definition, damage_material, &actual_damage); })) { } else) HALO2(if (__extension__ ({ boolean h2_damage_class_scale(void const *definition, unsigned short armor_class, real *damage); h2_damage_class_scale(damage_definition, damage_material->pad, &actual_damage); })) { } else) if (VALID_INDEX(damage_material->material_type, NUMBER_OF_MATERIAL_TYPES))
	{
		actual_damage *= damage_definition->material_modifiers[damage_material->material_type];
	}
	else
	{
		damage_material_type_error(damage_material->material_type);
	}
	HALO2({ /* port: a Halo 3 vehicle's points per hit (h3_spec_vehicles.c) */ real h3_spec_vehicle_body_damage(long object_index, long damage_definition_index, boolean area, real spartan_points, real damage, real engine_scale); actual_damage = h3_spec_vehicle_body_damage(object_index, damage->definition_index, TEST_FLAG(damage->flags, _damage_area_of_effect_bit), total_damage, actual_damage, h3_engine_scale); })

	if (!TEST_FLAG(object->object.damage_flags, _object_cannot_take_damage_bit))
	{
		boolean headshots = TEST_FLAG(damage_definition->flags, _damage_can_cause_headshots_bit);

#ifdef HALO_GAME_BROWSER
		/* port: SWAT (game_modes.c, the host's rule): a shot (bullet,
		sniper, plasma, needle or shotgun damage; not melee, not an
		explosion) on a player's biped's head kills, as if the damage could
		cause headshots */
		if (!headshots && damage_amount > 0.f && object->object.type == _object_type_biped &&
			unit_get(object_index)->unit.player_index != NONE &&
			(damage_definition->category == _damage_category_bullet ||
				damage_definition->category == _damage_category_sniper ||
				damage_definition->category == _damage_category_plasma ||
				damage_definition->category == _damage_category_needle ||
				damage_definition->category == _damage_category_shotgun) &&
			game_mode_swat_headshot(damage_definition->category))
		{
			headshots = TRUE;
		}
#endif
		if (damage_amount > 0.f && TEST_FLAG(damage_material->flags, _damage_material_head_bit))
		{
			if (headshots)
			{
				if (game_engine_running() ||
					object->object.type != _object_type_biped ||
					unit_get(object_index)->unit.player_index == NONE)
				{
					object->object.body_vitality = 0.f;
					SET_FLAG(*being_damaged_flags, _object_being_damaged_killed_instantly_bit, TRUE);
					if (game_engine_running())
						SET_FLAG(*being_damaged_flags, _object_being_damaged_force_hard_ping_bit, TRUE);
				}
			}
			else if (TEST_FLAG(damage_definition->flags, _damage_can_cause_multiplayer_headshots_bit) &&
				game_engine_running())
			{
				actual_damage *= 2.f;
				if (actual_damage > object->object.body_vitality)
					SET_FLAG(*being_damaged_flags, _object_being_damaged_force_hard_ping_bit, TRUE);
			}
		}

		object->object.body_vitality -= actual_damage; HALO2(if (actual_damage > 0.f && object->object.body_vitality == 0.f && h2_damage_rules_fast()) object->object.body_vitality = -1.0e-6f; if (actual_damage > 0.f) h2_damage_body_damaged(object_index, actual_damage * maximum_body_vitality); if (actual_damage > 0.f && !TEST_FLAG(_object_mask_unit, object->object.type)) { extern void h2_explosive_damaged(long object_index); h2_explosive_damaged(object_index); } if (object->object.type == _object_type_vehicle) { extern void h2_vehicle_damage_body(long vehicle_index, real damage, real_point3d const *point, boolean area, long owner_player_index); extern boolean h2_vehicle_warmup_hold(long vehicle_index, real damage); h2_vehicle_warmup_hold(object_index, actual_damage); h2_damage_vehicle_hold(object_index); h2_vehicle_damage_body(object_index, actual_damage, &damage->epicenter, object_normal == NULL, damage->owner_player_index); })
	}

	/* port: only a region the resistance has and the object holds damage for
	(a map's collision node region, or a client's report; past them are the
	permutations and the change colors; retail's are 0-4) */
	if (region_index != NONE &&
		!VALID_INDEX(region_index, MIN(damage_resistance->regions.count, MAXIMUM_REGIONS_PER_OBJECT)))
	{
		static boolean region_index_reported = FALSE;

		if (!region_index_reported)
		{
			region_index_reported = TRUE;
			error(
				_error_silent,
				"### ERROR %s was damaged in region #%d, which it doesn't have; the region is left alone",
				tag_get_name(object->definition_index),
				region_index);
		}
		region_index = NONE;
	}

	if (region_index != NONE &&
		!TEST_FLAG(object->object.regions_destroyed_flags, region_index))
	{
		struct damage_region const *region = TAG_BLOCK_GET_ELEMENT(
			&damage_resistance->regions,
			region_index,
			struct damage_region);

		object->object.region_damage[region_index] = (byte)(actual_damage*255.f + object->object.region_damage[region_index]);
		if (region->damage_threshold > 0.f &&
			object->object.region_damage[region_index]*(1.f/255.f) > region->damage_threshold
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			/* port: unless Stubbs's scripts said it keeps its regions
			(Stubbs mode only: port/linux/game/stubbs_functions.c) */
			&& !(stubbs_mode_active() && stubbs_functions_object_cannot(object_index, _stubbs_object_cannot_lose_regions_bit))
#endif
			)
		{
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			/* port: the region's stun is from this damage's owner (Stubbs
			mode only: port/linux/game/stubbs_horde.c) */
			stubbs_region_attacker_object_index = damage->owner_object_index;
#endif
			object_destroy_region(object_index, region_index);
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			stubbs_region_attacker_object_index = NONE;
#endif
			SET_FLAG(*being_damaged_flags, _object_being_damaged_region_destroyed_bit, TRUE);
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			/* port: a region lost with under a second left of a region's
			stun kills (Stubbs mode only: port/linux/game/stubbs_horde.c) */
			if (stubbs_mode_active() && stubbs_horde_region_destroyed_kills(object_index))
			{
				object->object.body_vitality = 0.f;
				object_deplete_body(object_index);
				*being_damaged_flags |=
					FLAG(_object_being_damaged_body_depleted_bit) |
					FLAG(_object_being_damaged_killed_instantly_bit);
			}
#endif
		}
	}

	object->object.body_damage_decay_timer = 0;
	object->object.current_body_damage += actual_damage;
	object->object.recent_body_damage += actual_damage;
	if (object->object.current_body_damage > 1.f)
		object->object.current_body_damage = 1.f;
	if (object->object.recent_body_damage > 1.f)
		object->object.recent_body_damage = 1.f;

	if (cheat.deathless_player && object->object.body_vitality < 0.f)
	{
		if (TEST_FLAG(_object_mask_unit, object->object.type))
		{
			boolean player_controlled = unit_get(object_index)->unit.player_index != NONE;

			if (!player_controlled && object->object.type == _object_type_vehicle)
			{
				long child_object_index = object->object.first_child_object_index;

				while (child_object_index != NONE)
				{
					struct object_datum *child_object = object_get(child_object_index);

					if (TEST_FLAG(_object_mask_unit, child_object->object.type))
					{
						struct unit_datum *child_unit = (struct unit_datum *)child_object;

						if (child_unit->unit.player_index != NONE)
						{
							player_controlled = TRUE;
							break;
						}
					}

					child_object_index = child_object->object.next_object_index;
				}
			}

			if (player_controlled)
				object->object.body_vitality = 0.f;
		}
	} HALO2({ extern boolean h2_ai_object_cannot_die(long object_index); if (object->object.body_vitality < 0.f && h2_ai_object_cannot_die(object_index)) object->object.body_vitality = 0.f; })

	{
		real body_vitality = object_get_actual_body_vitality(object_index, FALSE);

		if (damage_resistance->body_destroyed_threshold < 0.f &&
			body_vitality < damage_resistance->body_destroyed_threshold)
		{
			object_destroy(object_index);
			*being_damaged_flags |=
				FLAG(_object_being_damaged_body_depleted_bit) |
				FLAG(_object_being_damaged_body_destroyed_bit);
		}
		else if (body_vitality < 0.f)
		{
			if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit)
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
				/* port: Stubbs's blows knock out instead (Stubbs mode only:
				port/linux/game/stubbs_horde.c) */
				&& !(stubbs_mode_active() &&
					stubbs_horde_knock_out(object_index, damage_definition, damage, *being_damaged_flags, damage_amount))
#endif
				)
			{
				short dying_region_index;

				/* port: no more regions than the object holds (a map's count;
				retail has up to 5) */
				for (dying_region_index = 0;
					dying_region_index < MIN(damage_resistance->regions.count, MAXIMUM_REGIONS_PER_OBJECT);
					dying_region_index++)
				{
					struct damage_region const *region = TAG_BLOCK_GET_ELEMENT(
						&damage_resistance->regions,
						dying_region_index,
						struct damage_region);

					if (TEST_FLAG(region->flags, _object_region_dies_when_object_dies_bit))
						object_destroy_region(object_index, dying_region_index);
				}

				object_deplete_body(object_index);
				SET_FLAG(*being_damaged_flags, _object_being_damaged_body_depleted_bit, TRUE);
			}
		}
		else if (body_vitality < damage_resistance->body_damaged_effect_threshold &&
			!TEST_FLAG(object->object.damage_flags, _object_passed_body_damage_threshold_bit))
		{
			damage_effect_new_on_object(
				damage_resistance->body_damaged_effect.index,
				object_index);
			SET_FLAG(object->object.damage_flags, _object_passed_body_damage_threshold_bit, TRUE);
		}
	}

	if (TEST_FLAG(damage->flags, _damage_create_localized_effect_bit) &&
		damage_resistance->localized_damage_effect.index != NONE)
	{
		damage_effect_new_at_location(
			damage_resistance->localized_damage_effect.index,
			object_index,
			node_index,
			&damage->epicenter,
			&damage->direction,
			object_normal);
	}

	if (TEST_FLAG(damage->flags, _damage_area_of_effect_bit) &&
		damage_amount > damage_resistance->area_damage_effect_threshold &&
		damage_resistance->area_damage_effect.index != NONE &&
		damage_definition->category != _damage_category_flame)
	{
		damage_effect_new_on_object(
			damage_resistance->area_damage_effect.index,
			object_index);
	}

	*body_damage = damage_amount;
	*body_damage_multiplier = damage_material->body_damage_multiplier;

	return;
}

void object_cause_damage(
	struct damage_data *damage,
	long object_index,
	short node_index,
	short region_index,
	short material_index,
	real_vector3d const *object_normal)
{
	/* Name and function scope from the 2003 PC demo PDB and the HCEX PDB (static local of
	   object_cause_damage; their type is named damage_material). Neither PDB records the block:
	   placing it at the top of the function is unattested. January corroborates: .bss +0, and only
	   this function takes its address. */
	static struct damage_resistance_material default_damage_material;
	struct damage_effect_definition *damage_effect;
	struct damage_definition const *damage_definition;
	boolean damage_was_modified;
	boolean parent_takes_body_damage;
	boolean material_effect_recorded;
	short damaged_object_count;
	real total_damage;
	struct object_datum *current_object;
	struct damage_resistance_material const *damage_material;
	long current_object_index;
	long victim_player_index;
	unsigned long being_damaged_flags;
	real shield_damage;
	real body_damage;
	real body_damage_multiplier;
	short body_part;
	short object_number;
	long damaged_object_indices[16]; HALO2(real h2_shield_before = 0.f, h2_body_before = 0.f; boolean h2_child_hit = FALSE;)
	/* port: the gametype's friendly fire (game_engine_friendly_damage) */
	short friendly_damage;

	/* the distributed netcode (port/linux/NETCODE.md): the host deals
	damage; a client reports its own players' hits instead, and the host
	deals those (port/linux/game/network_damage.c) */
	HALO2({ extern short h3_spec_head_material(struct damage_data const *damage, long object_index, short node_index, short material_index); material_index = h3_spec_head_material(damage, object_index, node_index, material_index); /* port: Halo 3's Spartan, how far down its head takes a hit (h3_spec_weapons.c) */ }) if (!network_damage_deals(damage, object_index, node_index, region_index, material_index, object_normal,
		distributed_damage_authorized))
	{
		return;
	}
	HALO2({ boolean h3_ai3_damage_blocked(struct damage_data const *, long); /* port: spec h3/ai-jackal.md J-8, ai-hunter.md H-7: rounds a Jackal's arm shield or a Hunter's armour stop */ if (h3_ai3_damage_blocked(damage, object_index)) return; })
	HALO2({ void h3_vehicle_stall_damage(long, struct damage_data const *); /* port: a Halo 3 vehicle an EMP damage effect reaches is stalled (h3_vehicle_stall.c) */ h3_vehicle_stall_damage(object_index, damage); })

	/* port: a player who is gone is credited with nothing */
	damage_data_validate_owner(damage); HALO2(/* port: the node a direct blow to a Halo 2 prop is on (ragdolls_props.c) */ ragdolls_props_note_struck_node(object_index, node_index);) HALO2(if (node_index != NONE && !TEST_FLAG(damage->flags, _damage_area_of_effect_bit) && h2_damage_rules_fast() && object_get(object_index)->object.type == _object_type_vehicle) { h2_child_hit = h2_vehicle_physics_child_part(object_index, node_index); })

	damage_effect = damage_effect_definition_get(damage->definition_index);
	damage_definition = &damage_effect->damage;
	damage_was_modified = FALSE;
	parent_takes_body_damage = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\objects\\damage.c",
		0x338,
		region_index==NONE ||
			(region_index>=0 && region_index<MAXIMUM_REGIONS_PER_OBJECT));

	if (damage->owner_player_index != NONE)
		global_debug_damage_object_index = object_index;

	{
		real random_damage = real_random_range(
			damage_definition->damage_lower_bound,
			damage_definition->damage_upper_bound); HALO2({ extern boolean h2_spec_player_melee(struct damage_data const *damage, struct damage_definition const *definition); if (damage_definition->category == _damage_category_melee && h2_spec_player_melee(damage, damage_definition)) random_damage = damage_definition->damage_minimum; })

		total_damage =
			((1.f - damage->scale) * damage_definition->damage_minimum +
				random_damage * damage->scale) *
			damage->multiplier; HALO2({ extern real h2_spec_rider_direct_scale(long definition_index, long object_index); total_damage *= h2_spec_rider_direct_scale(damage->definition_index, object_index); }) HALO2({ extern void h2_spec_stuck_damage(long object_index, long definition_index, unsigned long damage_flags, real *total_damage); /* port: a stuck plasma's attached effect 400 raw on a biped, 0 on a vehicle (h2_damage.c) */ h2_spec_stuck_damage(object_index, damage->definition_index, damage->flags, &total_damage); })
	}

	if (damage->owner_object_index != NONE)
	{
		struct unit_datum *attacker =
			unit_try_and_get(damage->owner_object_index);

		if (attacker)
		{
			long actor_index;

			if (attacker->unit.gunner_object_index != NONE)
			{
				attacker = unit_get(attacker->unit.gunner_object_index);
			}

			actor_index = attacker->unit.swarm_actor_index != NONE ?
				attacker->unit.swarm_actor_index :
				attacker->unit.actor_index;

			if (actor_index != NONE)
				ai_adjust_damage(actor_index, damage, &total_damage);
			/* port: MCC's Black Eye skull: a player's melee hit on an enemy
			recharges their shields (mcc_skulls.c) */
			if (damage_definition->category == _damage_category_melee)
				mcc_skulls_melee_hit(damage->owner_object_index, object_index);
		}
	}

	if (game_engine_running())
	{
		total_damage *= game_engine_get_damage_multiplier(
			get_player_index_from_object_or_parents(damage->owner_object_index),
			get_player_index_from_object_or_parents(object_index));
#ifdef HALO_GAME_BROWSER
		/* port: a mode's scale of a melee blow (Infection's zombie with its
		skull: game_modes.c), the host's own */
		if (damage_definition->category == _damage_category_melee)
			total_damage *= game_mode_melee_damage_multiplier(
				get_player_index_from_object_or_parents(damage->owner_object_index));
#endif
#if HALO_MPBOTS
		/* port: the multiplayer bots (port/common/modes/mpbots/game/mpbots.c): a bot's damage
		to an enemy player and a player's to an enemy bot scaled by the bots'
		skill, as Halo CE's difficulty scales an enemy's damage to the player
		and its vitality (Normal: x1) */
		mpbots_damage_dealt(
			damage->owner_player_index != NONE ? damage->owner_player_index :
				get_player_index_from_object_or_parents(damage->owner_object_index),
			get_player_index_from_object_or_parents(object_index),
			&total_damage);
#endif
	}
	else if (damage->owner_team_index != NONE &&
		game_team_is_enemy(damage->owner_team_index, _game_team_player))
	{
		total_damage *= game_difficulty_get_value(_game_difficulty_value_enemy_damage);
		damage_was_modified = TRUE;
	}

	/* port: the dedicated server's Lua scripts' EVENT_DAMAGE_APPLICATION
	(port/linux/game/lua_sapp.c), on a player's unit: the damage changed, or
	none done; nothing in any other build */
	if (!lua_sapp_damage(object_index, damage->definition_index, damage->owner_player_index,
		damage->owner_object_index, &total_damage, NULL, FALSE))
	{
		return;
	}

	damaged_object_count = 0;
	material_effect_recorded = FALSE;
	if (TEST_FLAG(damage->flags, _damage_area_of_effect_bit) ||
		TEST_FLAG(damage->flags, _damage_kill_instantly_bit))
	{
		damaged_object_count = 1;
		damaged_object_indices[0] = object_index;
	}
	else
	{
		long damaged_object_index = object_index;

		/* port: no more of the object and its parents than the list holds
		(objects attached deeper, by a map's attachments or its scripts,
		wrote past it); the outermost ones aren't damaged */
		while (damaged_object_index != NONE &&
			damaged_object_count<(short)NUMBEROF(damaged_object_indices))
		{
			match_assert(
				"c:\\halo\\SOURCE\\objects\\damage.c",
				0x37E,
				damaged_object_count<sizeof(damaged_object_indices)/sizeof(long));
			damaged_object_indices[damaged_object_count] = damaged_object_index;
			damaged_object_count++;
			damaged_object_index =
				object_get(damaged_object_index)->object.parent_object_index;
		}
		if (damaged_object_index != NONE)
		{
			static boolean parents_reported = FALSE;

			if (!parents_reported)
			{
				parents_reported = TRUE;
				error(
					_error_silent,
					"### ERROR %s is attached more than %d deep; its outer parents aren't damaged",
					tag_get_name(object_get(object_index)->definition_index),
					(int)NUMBEROF(damaged_object_indices));
			}
		}
	}

	{
		struct object_datum *object = object_get(object_index);
		struct object_definition const *object_definition =
			object_definition_get(object->definition_index);

		if (object_definition->object.collision_model.index != NONE)
		{
			struct collision_model const *collision_model =
				collision_model_definition_get(
					object_definition->object.collision_model.index);

			parent_takes_body_damage = !TEST_FLAG(
				collision_model->resistance.flags,
				_damage_resistance_parent_never_takes_body_damage_for_us_bit);
		}

		/* port: and the umbrella shield if the list has room left for it */
		if (object->object.umbrella_shield_object_index != NONE &&
			damaged_object_count<(short)NUMBEROF(damaged_object_indices))
		{
			match_assert(
				"c:\\halo\\SOURCE\\objects\\damage.c",
				0x397,
				damaged_object_count<sizeof(damaged_object_indices)/sizeof(long));
			damaged_object_indices[damaged_object_count] =
				object->object.umbrella_shield_object_index;
			damaged_object_count++;
		}

		if (!TEST_FLAG(damage->flags, _damage_area_of_effect_bit) &&
			object->object.type == _object_type_vehicle)
		{
			struct unit_datum *vehicle = unit_get(object_index);
			struct unit_definition const *vehicle_definition =
				unit_definition_get(vehicle->definition_index);
			long child_object_index = vehicle->object.first_child_object_index; HALO2(if (h2_damage_rules_fast()) { h2_damage_transferring(TRUE); while (child_object_index != NONE) { struct object_datum *child_object = object_get(child_object_index); long next_object_index = child_object->object.next_object_index; real scale = TEST_FLAG(_object_mask_unit, child_object->object.type) && damage_definition->damage_upper_bound > 0.f && (!h2_child_hit || h2_damage_rider_child_seat(child_object_index)) ? h2_damage_rider_transfer_scale(damage->definition_index, child_object_index, &damage->origin) : 0.f; if (scale > 0.f) { damage->multiplier = scale; if (HALO_ENV_ONCE("HALO_H2_DAMAGE_LOG")) platform_log("h2 damage: %08lx's rider %08lx takes x%.2f of %s", (unsigned long)object_index, (unsigned long)child_object_index, scale, tag_get_name(damage->definition_index)); object_cause_damage(damage, child_object_index, NONE, NONE, NONE, NULL); } child_object_index = next_object_index; } h2_damage_transferring(FALSE); child_object_index = NONE; }) HALO2({ extern boolean h3_spec_turret_rider_hit(struct damage_data *damage, long vehicle_index); /* port: a Halo 3 turret's gunner (h3_spec_vehicles.c) */ if (h3_spec_turret_rider_hit(damage, object_index)) child_object_index = NONE; })

			damage->multiplier =
				(1.f - damage_definition->vehicle_passthrough_penalty) *
				vehicle_definition->unit.child_damage_fraction;
			while (child_object_index != NONE)
			{
				struct object_datum *child_object = object_get(child_object_index);

				match_assert(
					"c:\\halo\\SOURCE\\objects\\damage.c",
					0x3AB,
					damaged_object_count<sizeof(damaged_object_indices)/sizeof(long));
				if (child_object->object.type == _object_type_biped)
				{
					long player_index = unit_get(child_object_index)->unit.player_index;

					if (player_index != NONE ||
						child_object_index == vehicle->unit.driver_object_index)
					{
						SET_FLAG(
							damage->flags,
							_damage_bypasses_shields_bit,
							player_index == NONE);
						object_cause_damage(
							damage,
							child_object_index,
							NONE,
							NONE,
							NONE,
							NULL);
						SET_FLAG(
							damage->flags,
							_damage_bypasses_shields_bit,
							FALSE);
					}
				}

				child_object_index = child_object->object.next_object_index;
			}

			damage->multiplier = 1.f;
		}
	}

	for (object_number = 0;
		object_number < damaged_object_count;
		object_number++)
	{
		struct unit_datum *unit = unit_try_and_get(damaged_object_indices[object_number]);

		if (unit)
		{
			long player_index = unit->unit.player_index;

			if (player_index != NONE)
			{
				/* (the host's, for its clients; a client replaying the host's
				killing blow has had its player effect already) */
				network_damage_player_effect(player_index, damage, total_damage);
				if (!network_damage_replaying_kill())
				player_effect_start(
					player_index,
					damage,
					&damage->direction,
					damage->scale,
					total_damage);
			}
			else if (cheat.reflexive_damage_effects)
			{
				player_effect_start(
					local_player_get_player_index(0),
					damage,
					&damage->direction,
					damage->scale,
					total_damage);
			}
		}
	}

	if (total_damage > 0.f)
	{
		do
		{
			struct object_definition const *current_definition;
			long collision_model_index;

			if (damaged_object_count-- <= 0)
				return;

			current_object_index = damaged_object_indices[damaged_object_count];
			current_object = object_get(current_object_index);
			current_definition = object_definition_get(current_object->definition_index);
			collision_model_index = current_definition->object.collision_model.index;
			shield_damage = 0.f;
			body_damage = 0.f;
			body_damage_multiplier = 0.f;
			being_damaged_flags = 0;
			body_part = NONE;
			friendly_damage = _friendly_damage_all;
			/* port: none for an object without a collision model, which
			Delta Stats' recorder asks about below */
			damage_material = NULL;

			if (collision_model_index != NONE)
			{
				struct collision_model const *collision_model =
					collision_model_definition_get(collision_model_index);
				boolean force_kill = TEST_FLAG(
					damage->flags,
					_damage_kill_instantly_bit);

				if (node_index >= 0 && node_index < collision_model->nodes.count)
				{
					struct collision_node const *collision_node =
						TAG_BLOCK_GET_ELEMENT(
							&collision_model->nodes,
							node_index,
							struct collision_node);

					body_part = collision_node->runtime_damage_part;
				}

				if (damage_was_modified)
				{
					SET_FLAG(
						being_damaged_flags,
						_object_being_damaged_multiplied_by_difficulty_bit,
						TRUE);
				}

				if (damage->owner_team_index != NONE &&
					!game_team_is_enemy(
						current_object->object.owner_team_index,
						damage->owner_team_index))
				{
					SET_FLAG(
						being_damaged_flags,
						_object_being_damaged_by_friendly_bit,
						TRUE);
					friendly_damage = game_engine_friendly_damage(damage->owner_player_index, current_object_index,
						TEST_FLAG(damage->flags, _damage_area_of_effect_bit) ||
						damage_definition->category == _damage_category_grenade ||
						damage_definition->category == _damage_category_highexplosive);
				}

				if (damaged_object_count == 0 &&
					material_index >= 0 &&
					material_index < collision_model->resistance.materials.count)
				{
					damage_material = TAG_BLOCK_GET_ELEMENT(
						&collision_model->resistance.materials,
						material_index,
						struct damage_resistance_material);
				}
				else if (collision_model->resistance.indirect_damage_material_index >= 0 &&
					collision_model->resistance.indirect_damage_material_index <
						collision_model->resistance.materials.count)
				{
					damage_material = TAG_BLOCK_GET_ELEMENT(
						&collision_model->resistance.materials,
						collision_model->resistance.indirect_damage_material_index,
						struct damage_resistance_material);
				}
				else
				{
					damage_material = &default_damage_material;
				}

				damage->material_type = damage_material->material_type;

				if (cheat.omnipotent && damage->owner_player_index != NONE)
					force_kill = TRUE;

				if (damage_definition->side_effect ==
						_damage_side_effect_lethal_to_the_unsuspecting &&
					HALO2_ELSE((__extension__ ({ boolean h2_damage_rules(void); boolean h2_ai_object_cannot_die(long object_index); boolean unit_unsuspecting_h2(long unit_index, real_vector3d const *direction); h2_damage_rules() ? current_object->object.parent_object_index == NONE && !(h2_ai_object_cannot_die(current_object_index) || (cheat.deathless_player && TEST_FLAG(_object_mask_unit, current_object->object.type) && unit_get(current_object_index)->unit.player_index != NONE)) && unit_unsuspecting_h2(current_object_index, &damage->direction) && (!TEST_FLAG(_object_mask_unit, current_object->object.type) || damage->owner_team_index == NONE || current_object->object.owner_team_index == NONE || game_team_is_enemy(current_object->object.owner_team_index, damage->owner_team_index)) : __extension__ ({ boolean h3_level_direct_loaded(void); boolean h3_spec_unit_can_be_assassinated(long unit_index, real_point3d const *point, short owner_team_index); /* port: on a Halo 3 level Halo 3's assassination test (h2_spec_play.c) */ h3_level_direct_loaded() ? h3_spec_unit_can_be_assassinated(current_object_index, &damage->epicenter, damage->owner_team_index) : unit_unsuspecting(current_object_index, &damage->epicenter); }); })), unit_unsuspecting(current_object_index, &damage->epicenter)) &&
					!TEST_FLAG(
						current_object->object.damage_flags,
						_object_cannot_take_damage_bit))
				{
					force_kill = TRUE;
				}

				/* port: nor does a teammate's hit kill outright (a melee from
				behind, an instant kill) where the gametype's friendly fire
				spares the body; a killing blow the host dealt (a client's
				replay of it) is dealt as the host dealt it */
				if (HALO2_ELSE(force_kill && !__extension__ ({ boolean h2_ai_object_cannot_die(long object_index); h2_ai_object_cannot_die(current_object_index); }), force_kill) &&
					(friendly_damage == _friendly_damage_all || distributed_damage_authorized) &&
					!TEST_FLAG(current_object->object.damage_flags, _object_dead_bit))
				{
					HALO2({ extern boolean h2_spec_damage_on(void); if (h2_spec_damage_on() && damage_definition->side_effect == _damage_side_effect_lethal_to_the_unsuspecting) current_object->object.shield_vitality = 0.f; })
					current_object->object.body_vitality = 0.f;
					object_deplete_body(current_object_index);
					SET_FLAG(
						being_damaged_flags,
						_object_being_damaged_body_depleted_bit,
						TRUE);
					SET_FLAG(
						being_damaged_flags,
						_object_being_damaged_killed_instantly_bit,
						TRUE);
				}

				HALO2(h2_shield_before = current_object->object.shield_vitality; h2_body_before = current_object->object.body_vitality;) if (friendly_damage != _friendly_damage_none &&
					!TEST_FLAG(damage->flags, _damage_bypasses_shields_bit) &&
					!TEST_FLAG(damage_definition->flags, _damage_skips_shields_bit) &&
					current_object->object.maximum_shield_vitality > 0.f &&
					(damaged_object_count == 0 ||
						TEST_FLAG(
							collision_model->resistance.flags,
							_damage_resistance_takes_shield_damage_for_children_bit)))
				{
					object_damage_shield(
						current_object_index,
						&collision_model->resistance,
						damage_material,
						damage_definition,
						damage,
						&being_damaged_flags,
						&shield_damage,
						&total_damage);
				}

				if (friendly_damage == _friendly_damage_all &&
					(damaged_object_count == 0 ||
						(parent_takes_body_damage &&
							TEST_FLAG(
								collision_model->resistance.flags,
								_damage_resistance_takes_body_damage_for_children_bit))) &&
					!TEST_FLAG(
						damage_definition->flags,
						_damage_only_hurts_shields_bit))
				{
					if (TEST_FLAG(
							collision_model->resistance.flags,
							_damage_resistance_only_hurt_by_explosives_bit) &&
						!TEST_FLAG(
							damage_definition->flags,
							_damage_detonates_explosives_bit))
					{
						total_damage = 0.f;
					}

					object_damage_body(
						current_object_index,
						damaged_object_count == 0 ? region_index : NONE,
						damaged_object_count == 0 ? node_index : NONE,
						damaged_object_count == 0 ? object_normal : NULL,
						&collision_model->resistance,
						damage_material,
						damage_definition,
						damage,
						&being_damaged_flags,
						&body_damage,
						&body_damage_multiplier,
						total_damage);
					damaged_object_count = 0;
				}

				if (!material_effect_recorded &&
					(shield_damage > _real_epsilon || body_damage > _real_epsilon))
				{
					if (shield_damage > body_damage)
					{
						damage->material_type =
							collision_model->resistance.shield_material_type;
						damage->material_effect_scale =
							current_object->object.shield_vitality;
					}
					else
					{
						damage->material_effect_scale = PIN(
							current_object->object.body_vitality,
							0.f,
							1.f);
					}

					if (debug_damage &&
						current_object_index == global_debug_damage_object_index)
					{
						console_printf(
							FALSE,
							"%s: \"%s\" \"%s\" k=%0.2f S[%3.2f] B[%3.2f]",
							strrchr(tag_get_name(damage->definition_index), '\\') + 1,
							material_get_name(damage_material->material_type),
							damage_material->name,
							(double)damage->scale,
							(double)shield_damage,
							(double)body_damage);
					}

					material_effect_recorded = TRUE;
				}
			}

			/* (the player of the unit, which a killing blow's aftermath
			takes from it, unit_died) */
			{
				struct unit_datum *victim = unit_try_and_get(current_object_index);

				victim_player_index = victim ? victim->unit.player_index : NONE;
			}
#ifdef HALO_GAME_BROWSER
			{
				/* port: Delta Stats' recorder, on the host (port/linux/game/
				game_events.c): who hurt whom with what, before the aftermath
				counts a kill */
				void game_events_damage(long object_index, long definition_index, long owner_player_index,
					long owner_object_index, short category, boolean area_of_effect, boolean headshot, real amount,
					boolean killing);

				game_events_damage(current_object_index, damage->definition_index, damage->owner_player_index,
					damage->owner_object_index, damage_definition->category,
					TEST_FLAG(damage->flags, _damage_area_of_effect_bit),
					damage_material && TEST_FLAG(damage_material->flags, _damage_material_head_bit) &&
						(TEST_FLAG(damage_definition->flags, _damage_can_cause_headshots_bit) ||
							TEST_FLAG(damage_definition->flags, _damage_can_cause_multiplayer_headshots_bit)),
					shield_damage + body_damage,
					TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit));
			}
#endif
			/* port (Halo 2 mode): a player killed by a shot to the head - the
			carnage report's Head Shots (h2_medals.c) */
			HALO2(if (TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit) && damage_material && TEST_FLAG(damage_material->flags, _damage_material_head_bit) && (TEST_FLAG(damage_definition->flags, _damage_can_cause_headshots_bit) || TEST_FLAG(damage_definition->flags, _damage_can_cause_multiplayer_headshots_bit)) && damage->owner_player_index != NONE && victim_player_index != NONE) { extern void h2_medals_head_shot(long killing_player_index, long dead_player_index); h2_medals_head_shot(damage->owner_player_index, victim_player_index); })
			object_damage_aftermath(
				current_object_index,
				damage,
				being_damaged_flags,
				shield_damage,
				body_damage,
				body_damage_multiplier,
				body_part);
			/* (the host's, for its clients) */
			network_damage_aftermath(
				current_object_index,
				damage,
				being_damaged_flags,
				shield_damage,
				body_damage,
				body_damage_multiplier,
				body_part,
				current_object_index == object_index ? node_index : NONE,
				current_object_index == object_index ? region_index : NONE,
				current_object_index == object_index ? material_index : NONE,
				victim_player_index); HALO2({ void h2_damage_log(long object_index, long definition_index, real shield_before, real body_before); extern void h2_ai_fire_log_hit(long object_index, long owner_object_index, long definition_index, real shield_before, real body_before); h2_damage_log(current_object_index, damage->definition_index, h2_shield_before, h2_body_before); { void h3_spec_hit_log(long, long, real, real, short); void h3_spec_hit_point_log(long, struct damage_data const *, short, short, short); h3_spec_hit_log(current_object_index, damage->definition_index, h2_shield_before, h2_body_before, material_index); h3_spec_hit_point_log(current_object_index, damage, node_index, region_index, material_index); } h2_ai_fire_log_hit(current_object_index, damage->owner_object_index, damage->definition_index, h2_shield_before, h2_body_before); }) HALO2_RANGE({ extern void h2_range_damage(long object_index, struct damage_data const *damage, real shield_before, real body_before, short node_index, short region_index, short material_index, boolean direct); h2_range_damage(current_object_index, damage, h2_shield_before, h2_body_before, node_index, region_index, material_index, current_object_index == object_index); })
			if (TEST_FLAG(
				being_damaged_flags,
				_object_being_damaged_body_destroyed_bit))
			{
				object_delete(current_object_index);
			}
		}
		while (total_damage > 0.f);
	}

	return;
}

/* port: an explosion damages what is around it, each object it damages can
make an effect of its own (its area damage effect, or its destruction's),
and that effect's explosion damages what is around it in turn, all in one
call: a chain of explosions nests as deep as it runs. On the Xbox it ran
out where the effects did (256 at once); the native builds have room for
many more effects (halo_port_capacity.h), and a long enough chain ran out
of stack instead (crash reports from 0.8.0e and 0.8.0f). A chain stops
where the Xbox's would have at the latest. */
#define MAXIMUM_AREA_OF_EFFECT_NESTING 256

void area_of_effect_cause_damage(
	struct damage_data *damage,
	long unused_object_index)
{
	static short area_of_effect_nesting = 0;
	struct damage_effect_definition *definition =
		damage_effect_definition_get(damage->definition_index);
	/* the native builds damage more objects per explosion
	(halo_port_capacity.h): 64 runs out in a crowd of 128 players */
	long object_indices[HALO_PORT_MAXIMUM_AREA_OF_EFFECT_OBJECTS];
	short object_count;

	if (area_of_effect_nesting >= MAXIMUM_AREA_OF_EFFECT_NESTING)
		return;
	area_of_effect_nesting++;

	/* port: MCC's Boom skull doubles an explosion's radius (mcc_skulls.c) */
	object_count = objects_in_sphere(
		0,
		0,
		&damage->location,
		&damage->origin,
		definition->cutoff_radius * mcc_skulls_blast_scale(),
		object_indices,
		NUMBEROF(object_indices));
	if (object_count > 0)
	{
		short object_number;

		for (object_number = 0; object_number < object_count; object_number++)
		{ HALO2(if (__extension__ ({ boolean h3_equipment_shields(real_point3d const *, long); boolean halo3_mode_active(void); halo3_mode_active() && h3_equipment_shields(&damage->epicenter, object_indices[object_number]); })) continue;)
			/* port: MCC's flag 15 spares a player's unit in campaign and
			co-op on an MCC map (mcc_damage.c) */
			if (mcc_damage_spares_player(&definition->damage, object_indices[object_number]))
				continue;
			area_of_effect_cause_damage_to_object(
				damage,
				object_indices[object_number],
				FALSE);
		}
	} HALO2({ void h3_objphys_area(struct damage_data const *); /* port: a Halo 3 blast's push on the crates in its reach (h3_objphys.c) */ h3_objphys_area(damage); }) HALO2(if (h2_damage_rules_fast()) { void h2_crates_area_of_effect(struct damage_data const *); h2_crates_area_of_effect(damage); } if (h2_damage_rules_fast()) { struct h2_area_shake const *area = (struct h2_area_shake const *)definition->area_of_effect_unused; if (area->magic == H2_AREA_SHAKE_MAGIC && area->shake_radius > definition->cutoff_radius) { long player_index; for (player_index = data_next_index(player_data, NONE); player_index != NONE; player_index = data_next_index(player_data, player_index)) { struct player_datum *player = player_get(player_index); struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL; struct object_datum *root; real distance, inner, outer, shake_scale; struct damage_data shake_damage; if (!unit) continue; root = object_get(object_get_ultimate_parent(player->unit_index)); distance = distance3d(&root->object.bounding_sphere_center, &damage->origin); inner = definition->cutoff_radius + root->object.bounding_sphere_radius; outer = area->shake_radius + root->object.bounding_sphere_radius; if (distance <= inner || distance > outer) continue; shake_scale = 1.0f - PIN(distance / area->shake_radius, 0.0f, 1.0f); if (shake_scale <= 0.0f) continue; shake_damage = *damage; shake_damage.scale = shake_scale; vector_from_points3d(&damage->origin, &root->object.bounding_sphere_center, &shake_damage.direction); if (normalize3d(&shake_damage.direction) <= 0.0f) shake_damage.direction = damage->direction; network_damage_player_effect(player_index, &shake_damage, -1.0f); if (!network_damage_replaying_kill()) player_effect_start(player_index, &shake_damage, &shake_damage.direction, shake_scale, -1.0f); if (HALO_ENV_ONCE("HALO_H2_SHAKE_LOG")) { void platform_log(char const *format, ...); platform_log("h2 damage: %s shakes player %ld at %.2f (%.2f of its shake radius %.2f, damage radius %.2f)", tag_get_name(damage->definition_index), player_index & 0xFFFF, shake_scale, distance, area->shake_radius, definition->cutoff_radius); } } } })

	breakable_surface_damage_area_of_effect(damage);
	area_of_effect_nesting--;
	return;
}

void object_damage_update(
	long object_index)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *object_definition =
		object_definition_get(object->definition_index);
	long collision_model_index = object_definition->object.collision_model.index;
	struct collision_model *collision_model;
	word damage_flags;

	if (collision_model_index == NONE)
		return;

	collision_model = collision_model_definition_get(collision_model_index);
	if (!collision_model)
		return;

	damage_flags = object->object.damage_flags;
	if (TEST_FLAG(damage_flags, _object_die_act_of_god_no_statistics_bit) ||
		(damage_flags &
			(FLAG(_object_die_act_of_god_bit) |
				FLAG(_object_die_act_of_god_silent_bit))) != 0)
	{
		if (!TEST_FLAG(damage_flags, _object_dead_bit))
		{
			struct game_globals_falling_damage *falling_damage =
				TAG_BLOCK_GET_ELEMENT(
					&scenario_get_game_globals()->falling_damage,
					0,
					struct game_globals_falling_damage);
			long damage_effect_index = falling_damage->falling_damage.index;

			if (damage_effect_index != NONE)
			{
				struct damage_data damage;

				damage_data_new(&damage, damage_effect_index);
				damage.scale = 1.f;
				SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE);
				if (TEST_FLAG(
					object->object.damage_flags,
					_object_die_act_of_god_silent_bit))
				{
					SET_FLAG(damage.flags, _damage_silent_bit, TRUE);
				}

				if (TEST_FLAG(
					object->object.damage_flags,
					_object_die_act_of_god_no_statistics_bit))
				{
					SET_FLAG(damage.flags, _damage_no_statistics_bit, TRUE);
				}

				distributed_damage_authorized = TRUE;
				object_cause_damage(
					&damage,
					object_index,
					NONE,
					NONE,
					NONE,
					NULL);
				distributed_damage_authorized = FALSE;
			}
		}

		object->object.damage_flags &=
			~(FLAG(_object_die_act_of_god_bit) |
				FLAG(_object_die_act_of_god_silent_bit) |
				FLAG(_object_die_act_of_god_no_statistics_bit));
	}

	if (objects_update_shields(object_index))
		SET_FLAG(object->object.damage_flags, _object_shield_charging_bit, FALSE);
	damage_flags = object->object.damage_flags;
	if (objects_update_shields(object_index) &&
		object->object.maximum_shield_vitality > 0.f &&
		!TEST_FLAG(damage_flags, _object_dead_bit))
	{
		if (TEST_FLAG(damage_flags, _object_shield_over_charging_bit))
		{
			real shield_vitality = object->object.shield_vitality + 0.033333335f;

			object->object.shield_vitality = shield_vitality;
			if (shield_vitality >= 3.f)
			{
				object->object.shield_vitality = 3.f;
				SET_FLAG(
					object->object.damage_flags,
					_object_shield_over_charging_bit,
					FALSE);
			}
			else
			{
				SET_FLAG(
					object->object.damage_flags,
					_object_shield_charging_bit,
					TRUE);
			}
		}
		else if (object->object.shield_vitality > 1.f && game_engine_running())
		{
			long player_index = player_index_from_unit_index(object_index);
			real overcharge = object->object.shield_vitality - 1.f;

			if (0.00074074074f > overcharge)
			{
				object->object.shield_vitality = 1.f;
				hud_tick_shield(player_index, overcharge);
			}
			else
			{
				object->object.shield_vitality -= 0.00074074074f;
				hud_tick_shield(player_index, 0.00074074074f);
			}
		}
		else if (object->object.shield_vitality < 1.f)
		{
			/* port: not a player's under MCC's Black Eye skull: their melee
			hits recharge them instead (mcc_skulls_melee_hit) */
			if (object->object.shield_stun_ticks == 0 && mcc_skulls_shields_recharge(object_index))
			{
				real shield_recharge =
					collision_model->resistance.runtime_shield_recharge_velocity;

				shield_recharge *= game_difficulty_get_team_value(
						_game_difficulty_value_enemy_recharge,
						object->object.owner_team_index); HALO2({ extern real h2_ai_spec_shield_recharge(long object_index, real base, real velocity); shield_recharge = h2_ai_spec_shield_recharge(object_index, collision_model->resistance.runtime_shield_recharge_velocity, shield_recharge); })

				if (TEST_FLAG(
					object->object.damage_flags,
					_object_shield_depleted_bit))
				{
					damage_effect_new_on_object(
						collision_model->resistance.shield_recharging_effect.index,
						object_index);
					SET_FLAG(
						object->object.damage_flags,
						_object_shield_depleted_bit,
						FALSE);
					object_permutation_shield_regions(object_index, TRUE);
				}

				SET_FLAG(
					object->object.damage_flags,
					_object_shield_charging_bit,
					TRUE);
				shield_recharge += object->object.shield_vitality;
				damage_flags = object->object.damage_flags;
				object->object.shield_vitality = shield_recharge;
				if (shield_recharge > 1.f)
				{
					SET_FLAG(
						damage_flags,
						_object_shield_charging_bit,
						FALSE);
					object->object.shield_vitality = 1.f;
					object->object.damage_flags = damage_flags;
				}
			}
			else
			{
				object->object.shield_stun_ticks--;
			}
		}
	} HALO2(if (objects_update_shields(object_index) && h2_damage_rules_fast()) h2_damage_body_update(object_index);)

	if (object->object.body_damage_decay_timer != NONE)
	{
		long decay_timer = ++object->object.body_damage_decay_timer;

		if (decay_timer >= 0)
			object->object.current_body_damage -= 0.016666668f;
		if (decay_timer >= TICKS_PER_SECOND * 2)
			object->object.recent_body_damage -= 0.016666668f;

		object->object.current_body_damage =
			MAX(0.f, object->object.current_body_damage);
		object->object.recent_body_damage =
			MAX(0.f, object->object.recent_body_damage);
		if (object->object.current_body_damage == 0.f &&
			object->object.recent_body_damage == 0.f)
		{
			object->object.body_damage_decay_timer = NONE;
		}
	}

	if (object->object.shield_damage_decay_timer != NONE)
	{
		long decay_timer = ++object->object.shield_damage_decay_timer;

		if (decay_timer >= 0)
			object->object.current_shield_damage -= 0.016666668f;
		if (decay_timer >= TICKS_PER_SECOND * 2)
			object->object.recent_shield_damage -= 0.016666668f;

		object->object.current_shield_damage =
			MAX(0.f, object->object.current_shield_damage);
		object->object.recent_shield_damage =
			MAX(0.f, object->object.recent_shield_damage);
		if (object->object.current_shield_damage == 0.f &&
			object->object.recent_shield_damage == 0.f)
		{
			object->object.shield_damage_decay_timer = NONE;
		}
	}

	return;
}

/* ---------- private code */

/* port: a map's collision model with a material type past the damage
modifiers, reported once */
static void damage_material_type_error(
	short material_type)
{
	static boolean material_type_reported = FALSE;

	if (!material_type_reported)
	{
		material_type_reported = TRUE;
		error(
			_error_silent,
			"### ERROR a collision model has material type #%d; its damage isn't modified",
			material_type);
	}

	return;
}

static long get_player_index_from_object_or_parents(
	long object_index)
{
	long player_index = NONE;

	while (object_index != NONE)
	{
		if (unit_try_and_get(object_index))
		{
			player_index = player_index_from_unit_index(object_index);
			break;
		}

		{
			// the parent may be gone already (a projectile can outlive its owner)
			struct object_datum *object = object_try_and_get(object_index);

			if (!object)
				break;

			object_index = object->object.parent_object_index;
		}
	}

	return player_index;
}

static void damage_effect_new_on_object(
	long effect_definition_index,
	long object_index)
{
	effect_new_from_object(
		effect_definition_index,
		object_index,
		object_index,
		NONE,
		0.f,
		0.f,
		NULL,
		NULL);
	return;
}

static void damage_effect_new_at_location(
	long effect_definition_index,
	long object_index,
	short node_index,
	real_point3d const *position,
	real_vector3d const *direction,
	real_vector3d const *normal)
{
	char const *marker_names[NUMBER_OF_EFFECT_MARKERS];
	real_point3d marker_points[NUMBER_OF_EFFECT_MARKERS];
	real_vector3d marker_forwards[NUMBER_OF_EFFECT_MARKERS];
	real_vector3d incident;
	short marker_index;

	marker_names[_effect_vector_normal] = "normal";
	marker_names[_effect_vector_incident] = "incident";
	marker_names[_effect_vector_negative_incident] = "negative incident";
	marker_names[_effect_vector_reflected] = "reflection";
	marker_names[_effect_vector_gravity] = "gravity";

	marker_forwards[_effect_vector_gravity] = *global_down3d;

	incident = *direction;
	if (normalize3d(&incident) == 0.f)
		incident = *global_forward3d;
	scale_vector3d(&incident, -1.f, &marker_forwards[_effect_vector_incident]);
	marker_forwards[_effect_vector_negative_incident] = incident;

	if (!normal)
	{
		real_point3d origin;
		real_vector3d position_normal;

		object_get_origin(object_index, &origin);
		vector_from_points3d(&origin, position, &position_normal);
		if (normalize3d(&position_normal) == 0.f)
			position_normal = object_get(object_index)->object.forward;

		marker_forwards[_effect_vector_normal] = position_normal;
		reflect_vector3d(
			&incident,
			&position_normal,
			&marker_forwards[_effect_vector_reflected]);
	}
	else
	{
		marker_forwards[_effect_vector_normal] = *normal;
		reflect_vector3d(
			&incident,
			normal,
			&marker_forwards[_effect_vector_reflected]);
	}

	for (marker_index = 0; marker_index < NUMBER_OF_EFFECT_MARKERS; marker_index++)
		marker_points[marker_index] = *position;

	if (object_index != NONE && node_index != NONE)
	{
		effect_new_attached_from_markers(
			effect_definition_index,
			object_index,
			object_index,
			node_index,
			NUMBER_OF_EFFECT_MARKERS,
			marker_names,
			marker_points,
			marker_forwards,
			1.f,
			0.f,
			NULL,
			NULL);
	}
	else
	{
		effect_new_unattached_from_markers(
			effect_definition_index,
			object_index,
			global_zero_vector3d,
			NUMBER_OF_EFFECT_MARKERS,
			marker_names,
			marker_points,
			marker_forwards,
			1.f,
			0.f,
			NULL,
			NULL,
			FALSE);
	}

	return;
}

static void object_destroy_region(
	long object_index,
	short region_index)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *definition = object_definition_get(object->definition_index);
	long collision_model_index = definition->object.collision_model.index;

	if (collision_model_index != NONE)
	{
		struct collision_model *collision_model =
			collision_model_definition_get(collision_model_index);

		match_assert(
			"c:\\halo\\SOURCE\\objects\\damage.c",
			1818,
			region_index>=0 && region_index<MAXIMUM_REGIONS_PER_OBJECT);

		if (!TEST_FLAG(object->object.regions_destroyed_flags, region_index))
		{
			struct damage_region *region = TAG_BLOCK_GET_ELEMENT(
				&collision_model->resistance.regions,
				region_index,
				struct damage_region);

			damage_effect_new_on_object(
				region->destroyed_effect.index,
				object_index);
			object_permute_region(object_index, "~damaged", region_index, TRUE);

			if (TEST_FLAG(region->flags, _object_region_inhibits_melee_attack_bit))
				SET_FLAG(object->object.damage_flags, _object_melee_attack_inhibited_bit, TRUE);
			if (TEST_FLAG(region->flags, _object_region_inhibits_ranged_attack_bit))
				SET_FLAG(object->object.damage_flags, _object_ranged_attack_inhibited_bit, TRUE);
			if (TEST_FLAG(region->flags, _object_region_inhibits_walking_bit))
				SET_FLAG(object->object.damage_flags, _object_walking_inhibited_bit, TRUE);
			if (TEST_FLAG(region->flags, _object_region_forces_drop_weapon_bit))
				SET_FLAG(object->object.damage_flags, _object_cannot_hold_weapon_bit, TRUE);
			if (TEST_FLAG(region->flags, _object_region_forces_object_to_die_bit))
				object_deplete_body(object_index);

			SET_FLAG(object->object.regions_destroyed_flags, region_index, TRUE);
			object_type_handle_region_destroyed(object_index, region_index, region->flags); HALO2({ extern void h2_bipeds_children_region_destroyed(long object_index, char const *region_name); h2_bipeds_children_region_destroyed(object_index, region->name); })
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			/* port: its stun (Stubbs mode only: port/linux/game/stubbs_horde.c) */
			if (stubbs_mode_active())
				stubbs_horde_region_destroyed(object_index, region_index, stubbs_region_attacker_object_index);
#endif
		}
	}

	return;
}

#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
/* port: a region torn off by Stubbs's limb tear, as one destroyed by damage
(Stubbs mode only: port/linux/game/stubbs_horde.c) */
void stubbs_object_destroy_region(
	long object_index,
	short region_index,
	long attacker_object_index)
{
	stubbs_region_attacker_object_index = attacker_object_index;
	object_destroy_region(object_index, region_index);
	stubbs_region_attacker_object_index = NONE;
}
#endif

static void area_of_effect_cause_damage_to_object(
	struct damage_data *damage,
	long object_index,
	boolean damage_next_object)
{
	boolean did_damage;
	boolean collision_blocked;
	boolean infection_form;
	struct object_datum *object;
	struct object_definition *object_definition;
	struct damage_effect_definition *damage_effect;
	real_point3d const *epicenter;
	real_vector3d to_object;
	real_vector3d perpendicular;
	real_vector3d cross;
	real_vector3d collision_vector;
	real_vector3d offset_vector;
	real_vector3d direct_vector;
	real_point3d offset_point;
	struct collision_result spread_collision;
	struct collision_result direct_collision;
	boolean can_damage;

	object = object_get(object_index);
	object_definition = object_definition_get(object->definition_index);
	damage_effect = damage_effect_definition_get(damage->definition_index);
	can_damage = !TEST_FLAG(object->object.flags, _object_invisible_bit);
	did_damage = FALSE;
	infection_form = FALSE;

	match_assert(
		"c:\\halo\\SOURCE\\objects\\damage.c",
		601,
		global_current_collision_user_depth < MAXIMUM_COLLISION_USER_STACK_DEPTH);
	global_current_collision_users[global_current_collision_user_depth++] =
		_collision_user_area_damage;

	if (can_damage &&
		TEST_FLAG(_object_mask_unit, object->object.type) &&
		damage_effect->damage.area_of_effect_core_radius > _real_epsilon HALO2(&& !(h2_damage_rules_fast() && __extension__ ({ boolean h2_damage_aoe_direct(void); h2_damage_aoe_direct(); }))))
	{
		long ray_index;
		long rays_remaining;

		epicenter = &damage->epicenter;
		collision_blocked = TRUE;
		vector_from_points3d(
			epicenter,
			&object->object.bounding_sphere_center,
			&to_object);
		normalize3d(perpendicular3d(&to_object, &perpendicular));
		normalize3d(cross_product3d(&to_object, &perpendicular, &cross));

		for (ray_index = 0, rays_remaining = 4;
			rays_remaining;
			ray_index++, rays_remaining--)
		{
			long ultimate_parent_index;

			switch (ray_index)
			{
			case 0:
				scale_vector3d(
					&perpendicular,
					damage_effect->damage.area_of_effect_core_radius,
					&collision_vector);
				break;

			case 1:
				scale_vector3d(
					&perpendicular,
					-damage_effect->damage.area_of_effect_core_radius,
					&collision_vector);
				break;

			case 2:
				scale_vector3d(
					&cross,
					damage_effect->damage.area_of_effect_core_radius,
					&collision_vector);
				break;

			case 3:
				scale_vector3d(
					&cross,
					-damage_effect->damage.area_of_effect_core_radius,
					&collision_vector);
				break;
			}

			collision_test_vector(
				_damage_area_of_effect_collision_flags HALO2(| (h2_damage_rules_fast() ? __extension__ ({ unsigned long h2_damage_aoe_flags(void); h2_damage_aoe_flags(); }) : 0)),
				epicenter,
				&collision_vector,
				object_get_ultimate_parent(object_index),
				&spread_collision);
			offset_point = spread_collision.point;
			ultimate_parent_index = object_get_ultimate_parent(object_index);
			if (!collision_test_vector(
				_damage_area_of_effect_collision_flags HALO2(| (h2_damage_rules_fast() ? __extension__ ({ unsigned long h2_damage_aoe_flags(void); h2_damage_aoe_flags(); }) : 0)),
				&offset_point,
				vector_from_points3d(
					&offset_point,
					&object->object.bounding_sphere_center,
					&offset_vector),
				ultimate_parent_index,
				&spread_collision))
			{
				collision_blocked = FALSE;
			}
		}
	}
	else
	{
		long ultimate_parent_index;

		ultimate_parent_index = object_get_ultimate_parent(object_index);
		epicenter = &damage->epicenter;
		collision_blocked = collision_test_vector(
			_damage_area_of_effect_collision_flags HALO2(| (h2_damage_rules_fast() ? __extension__ ({ unsigned long h2_damage_aoe_flags(void); h2_damage_aoe_flags(); }) : 0)),
			epicenter,
			vector_from_points3d(
				epicenter,
				&object->object.bounding_sphere_center,
				&direct_vector),
			ultimate_parent_index,
			&direct_collision);
	}

	HALO2(if (h2_damage_rules_fast()) { void h2_damage_aoe_note(struct damage_data const *, long, boolean); h2_damage_aoe_note(damage, object_index, collision_blocked); }) if (collision_blocked)
		can_damage = FALSE;

	match_assert(
		"c:\\halo\\SOURCE\\objects\\damage.c",
		660,
		global_current_collision_user_depth > 1);
	--global_current_collision_user_depth;

	if (TEST_FLAG(damage_effect->damage.flags, _damage_does_not_hurt_owner_bit) &&
		object_index == damage->owner_object_index)
	{
		can_damage = FALSE;
	}

	if (TEST_FLAG(damage_effect->damage.flags, _damage_does_not_hurt_friends_bit) &&
		!game_team_is_enemy(object->object.owner_team_index, damage->owner_team_index))
	{
		can_damage = FALSE;
	}

	if (can_damage &&
		TEST_FLAG(damage_effect->damage.flags, _damage_infection_form_pop_bit))
	{
		can_damage = FALSE;
		if (TEST_FLAG(_object_mask_unit, object->object.type) &&
			TEST_FLAG(
				unit_definition_get(object->definition_index)->unit.flags,
				_unit_is_inconsequential_bit) &&
			object_index != damage->owner_object_index)
		{
			real infection_form_toughness = game_difficulty_get_value(
				_game_difficulty_value_infection_forms);

			can_damage = TRUE;
			if (infection_form_toughness > 0.f ||
				TEST_FLAG(
					damage_effect->damage.flags,
					_damage_does_not_hurt_infection_forms_bit))
			{
				if (TEST_FLAG(damage->flags, _damage_damaged_one_object_bit))
					can_damage = FALSE;
			}

			if (infection_form_toughness > 0.f &&
				real_seed_random(get_global_random_seed_address()) <
					infection_form_toughness * 0.25f)
			{
				can_damage = FALSE;
			}

			infection_form = TRUE;
		}
	}

	SET_FLAG(damage->flags, _damage_area_of_effect_bit, TRUE); HALO2(/* port: a Halo 2 prop held by a section: its indirect damage measured from its parts (ragdolls_props.c) */ ragdolls_props_note_area_damage(object_index, damage);)
	if (can_damage)
	{
		real distance;
		real radius_delta;
		real scale;

		vector_from_points3d(
			epicenter,
			&object->object.bounding_sphere_center,
			&damage->direction);
		distance = normalize3d(&damage->direction); HALO2({ extern real h2_spec_area_distance(long object_index, real_point3d const *epicenter, real distance); distance = h2_spec_area_distance(object_index, epicenter, distance); }) HALO2({ boolean h3_spec_rules(void); real h3_spec_explosion_capsule(long object_index, real_point3d const *epicenter, real_point3d *point); /* port: a biped's distance to the surface of its body capsule */ if (h3_spec_rules()) { real_point3d h3_point; real h3_radius = h3_spec_explosion_capsule(object_index, epicenter, &h3_point); vector_from_points3d(epicenter, &h3_point, &damage->direction); distance = normalize3d(&damage->direction); distance = h3_radius > 0.f ? (real)fabs(distance - h3_radius) : distance; /* (from inside, to the surface too) */ if (distance < _real_epsilon) vector_from_points3d(epicenter, &object->object.bounding_sphere_center, &damage->direction), normalize3d(&damage->direction); } })
		/* port: MCC's Boom skull doubles an explosion's radii (mcc_skulls.c) */
		radius_delta = (damage_effect->cutoff_radius - damage_effect->falloff_radius) * mcc_skulls_blast_scale();
		if (radius_delta > 0.f)
		{
			scale = PIN(
				1.f -
					(distance - damage_effect->falloff_radius * mcc_skulls_blast_scale()) /
					radius_delta,
				0.f,
				1.f);
		}
		else
		{
			scale = 1.f;
		}

		if (!TEST_FLAG(
			damage_effect->flags,
			_damage_effect_dont_scale_damage_by_distance_bit))
		{
			damage->scale = scale;
		}

		HALO2({ void h3_spec_log_explosion(long object_index, long definition_index, real distance, real scale); h3_spec_log_explosion(object_index, damage->definition_index, distance, scale); })
		if (scale > 0.f)
		{ HALO2(real h3_multiplier = damage->multiplier; { real h3_spec_explosion_spike_object(long object_index, long definition_index, real distance); /* port: spec h3/grenades.md X-4c: the spike zone's fixed extra (a Spartan only) */ damage->multiplier *= h3_spec_explosion_spike_object(object_index, damage->definition_index, distance); } { real h3_spec_laser_beam(long object_index, struct damage_data const *damage); /* port: spec h3/weapons.md section 1: the Halo 3 laser's beam, 57 a Spartan an update (h3_spec_weapons.c) */ damage->multiplier *= h3_spec_laser_beam(object_index, damage);  { extern void h3_spec_vehicle_blast_begin(long object_index, real_point3d const *epicenter); /* port: whether the blast burst on a Halo 3 vehicle itself (h3_spec_vehicles.c) */ h3_spec_vehicle_blast_begin(object_index, epicenter); } })
			object_cause_damage(
				damage,
				object_index,
				NONE,
				NONE,
				NONE,
				NULL);
				did_damage = TRUE; HALO2(damage->multiplier = h3_multiplier; { void h3_spec_explosion_spike_done(void); h3_spec_explosion_spike_done(); } { extern void h3_spec_vehicle_blast_end(void); h3_spec_vehicle_blast_end(); })
		}

		if (object_definition->object.collision_model.index != NONE)
		{
			struct collision_model *collision_model =
				collision_model_definition_get(
					object_definition->object.collision_model.index);

			if (TEST_FLAG(
				collision_model->resistance.flags,
				_damage_resistance_children_take_area_damage_bit))
			{
				long child_object_index =
					object->object.first_child_object_index;

				if (child_object_index != NONE)
				{
					area_of_effect_cause_damage_to_object(
						damage,
						child_object_index,
						TRUE);
				}
			}
		}
	}

	if (infection_form && (!can_damage || did_damage))
	{
		SET_FLAG(damage->flags, _damage_damaged_one_object_bit, TRUE);
	}

	if (damage_next_object)
	{
		long next_object_index = object->object.next_object_index;

		if (next_object_index != NONE)
		{
			area_of_effect_cause_damage_to_object(
				damage,
				next_object_index,
				TRUE);
		}
	}

	return;
}

static void object_permutation_shield_regions(
	long object_index,
	boolean active)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *definition = object_definition_get(object->definition_index);
	struct collision_model *collision_model =
		collision_model_definition_get(definition->object.collision_model.index);
	short region_index;
	short region_count;
	byte *region_permutations = object_get_region_permutations(object_index, &region_count);

	/* port: no more regions than the object's region_permutations holds (a
	map's count; past them are the change colors and the node blocks; retail
	has up to 5) */
	for (region_index = 0;
		region_index < MIN(collision_model->resistance.regions.count, region_count);
		region_index++)
	{
		struct damage_region *region = TAG_BLOCK_GET_ELEMENT(
			&collision_model->resistance.regions,
			region_index,
			struct damage_region);

		if (TEST_FLAG(region->flags, _object_region_missing_when_shield_is_zero_bit) &&
			region->permutations.count > 1)
		{
			region_permutations[region_index] = !active;
		}
	}
	stubbs_regions_changed(object_index); /* port: Stubbs mode only */

	return;
}

/* the distributed netcode (port/linux/game/network_distributed.c): a
client's copy of an object takes the host's vitality and recent damage
(what the shields' and the HUD's effects show), with the effects of its
shields going down and coming back up as the host's do */
void damage_set_network_state(
	long object_index,
	struct damage_network_state const *state)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *object_definition =
		object_definition_get(object->definition_index);
	long collision_model_index = object_definition->object.collision_model.index;

	if (state->shield_depleted && !TEST_FLAG(object->object.damage_flags, _object_shield_depleted_bit))
	{
		object_deplete_shield(object_index);
	}
	else if (!state->shield_depleted && TEST_FLAG(object->object.damage_flags, _object_shield_depleted_bit))
	{
		/* (as object_damage_update's recharge begins) */
		if (collision_model_index != NONE)
		{
			damage_effect_new_on_object(
				collision_model_definition_get(collision_model_index)->resistance.shield_recharging_effect.index,
				object_index);
		}
		SET_FLAG(object->object.damage_flags, _object_shield_depleted_bit, FALSE);
		object_permutation_shield_regions(object_index, TRUE);
	}
	SET_FLAG(object->object.damage_flags, _object_shield_charging_bit, state->shield_charging);
	SET_FLAG(object->object.damage_flags, _object_shield_over_charging_bit, state->shield_over_charging);
	object->object.body_vitality = state->body_vitality;
	object->object.shield_vitality = state->shield_vitality;
	object->object.current_body_damage = state->current_body_damage;
	object->object.recent_body_damage = state->recent_body_damage;
	object->object.current_shield_damage = state->current_shield_damage;
	object->object.recent_shield_damage = state->recent_shield_damage;
}

/* the distributed netcode's client, replaying the damage its host dealt
(port/linux/game/network_damage.c): a player's screen shaken and flashed */
void damage_replay_player_effect(
	long player_index,
	struct damage_data *damage,
	real total_damage)
{
	player_effect_start(player_index, damage, &damage->direction, damage->scale, total_damage);
}

/* ... what the damage did to the object, but for the harm (the host's
vitality comes with its state): knockback, a unit's flinch, pain sound,
stun and unzooming, and whom it was hit by */
void damage_replay_aftermath(
	long object_index,
	struct damage_data *damage,
	unsigned long being_damaged_flags,
	real shield_damage,
	real body_damage,
	real body_damage_multiplier,
	short body_part)
{
	/* (not the no-statistics bit, with which object_damage_aftermath counts
	the player's suicide: the damage it records the host's statistics
	overwrite, and no kill, without the body depleted) */
	SET_FLAG(damage->flags, _damage_no_statistics_bit, FALSE);
	HALO2({ void h3_vehicle_stall_damage(long, struct damage_data const *); /* port: the host's EMP damage to a Halo 3 vehicle stalls it here too (h3_vehicle_stall.c) */ h3_vehicle_stall_damage(object_index, damage); })
	object_damage_aftermath(object_index, damage, being_damaged_flags & ~FLAG(_object_being_damaged_body_depleted_bit),
		shield_damage, body_damage, body_damage_multiplier, body_part);
}

/* ... a player's killing blow, dealt as the host dealt it */
void damage_replay_kill(
	long object_index,
	struct damage_data *damage,
	short node_index,
	short region_index,
	short material_index)
{
	SET_FLAG(damage->flags, _damage_kill_instantly_bit, TRUE);
	distributed_damage_authorized = TRUE;
	object_cause_damage(damage, object_index, node_index, region_index, material_index, NULL);
	distributed_damage_authorized = FALSE;
}

/* port: an instant kill marks the client's vehicle dead before
object_damage_body can destroy the regions that die with it */
void damage_replay_dying_regions(
	long object_index)
{
	struct object_datum *object = object_get(object_index);
	long collision_model_index =
		object_definition_get(object->definition_index)->object.collision_model.index;
	struct damage_resistance const *damage_resistance;
	short region_index;

	if (collision_model_index == NONE || !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		return;
	damage_resistance = &collision_model_definition_get(collision_model_index)->resistance;
	for (region_index = 0;
		region_index < MIN(damage_resistance->regions.count, MAXIMUM_REGIONS_PER_OBJECT);
		region_index++)
	{
		struct damage_region const *region = TAG_BLOCK_GET_ELEMENT(
			&damage_resistance->regions,
			region_index,
			struct damage_region);

		if (TEST_FLAG(region->flags, _object_region_dies_when_object_dies_bit))
			object_destroy_region(object_index, region_index);
	}
}

/* ... damage to scenery or a device, dealt as the host dealt it: the copy
breaks, plays its effects and is destroyed as the host's was */
void damage_replay_static(
	long object_index,
	struct damage_data *damage,
	short node_index,
	short region_index,
	short material_index)
{
	distributed_damage_authorized = TRUE;
	object_cause_damage(damage, object_index, node_index, region_index, material_index, NULL);
	distributed_damage_authorized = FALSE;
}

/* the host's: what damage_set_network_state takes */
void damage_get_network_state(
	long object_index,
	struct damage_network_state *state)
{
	struct object_datum *object = object_get(object_index);

	state->shield_depleted = TEST_FLAG(object->object.damage_flags, _object_shield_depleted_bit);
	state->shield_charging = TEST_FLAG(object->object.damage_flags, _object_shield_charging_bit);
	state->shield_over_charging = TEST_FLAG(object->object.damage_flags, _object_shield_over_charging_bit);
	state->body_vitality = object->object.body_vitality;
	state->shield_vitality = object->object.shield_vitality;
	state->current_body_damage = object->object.current_body_damage;
	state->recent_body_damage = object->object.recent_body_damage;
	state->current_shield_damage = object->object.current_shield_damage;
	state->recent_shield_damage = object->object.recent_shield_damage;
}

/* kills the object as falling damage does (an act of god), but credited to a
player, so that the kill counts in the game's scores: the network tests'
(port/linux/game/network_test.c) and, in every build, the host's kills for
a player (network_damage_host_kill_for_player: Bomb's goal blast) */
void damage_kill_object_for_player(
	long object_index,
	long player_index)
{
	struct game_globals_falling_damage *falling_damage = TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->falling_damage,
		0,
		struct game_globals_falling_damage);
	struct player_datum *player = player_get(player_index);
	struct damage_data damage;

	if (falling_damage->falling_damage.index == NONE)
		return;
	damage_data_new(&damage, falling_damage->falling_damage.index);
	damage.scale = 1.f;
	SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE);
	damage.owner_player_index = player_index;
	damage.owner_object_index = player->unit_index;
	damage.owner_team_index = (short)player->team_index;
	object_cause_damage(&damage, object_index, NONE, NONE, NONE, NULL);
}

/* port: the object killed now, counting nothing (no death, no kill, no
statistics), as unit_kill_no_statistics has it at its next update: Bomb's
blast (game_engine_bomb.c); damage_kill_object_for_player, above, is the
kill that credits a player */
void damage_kill_object_no_statistics(
	long object_index)
{
	struct game_globals_falling_damage *falling_damage = TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->falling_damage,
		0,
		struct game_globals_falling_damage);
	struct damage_data damage;

	if (falling_damage->falling_damage.index == NONE)
		return;
	damage_data_new(&damage, falling_damage->falling_damage.index);
	damage.scale = 1.f;
	SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE);
	SET_FLAG(damage.flags, _damage_no_statistics_bit, TRUE);
	object_cause_damage(&damage, object_index, NONE, NONE, NONE, NULL);
}

#ifdef HALO_HALO2
/* (port, Halo 3 mode: Project Ark's damage.c) a Halo 3 character's regions
whose damage sections take full damage when its shield is depleted
(h3_characters.c flags them, bit 16): destroyed with it - a Brute's power
armor and helmet come off as the armor's shield goes. Only a Halo 3 level's
tags have the bit */
void object_deplete_shield_halo3_regions(
	long object_index,
	long collision_model_index)
{
	boolean h3_level_direct_loaded(void);
	void platform_log(char const *format, ...);
	struct object_datum *object = object_get(object_index);
	struct collision_model *collision_model;
	short region_index;

	if (collision_model_index == NONE || !h3_level_direct_loaded())
		return;
	collision_model = collision_model_definition_get(collision_model_index);
	for (region_index = 0; region_index < MIN(collision_model->resistance.regions.count, OBJECT_REGIONS_WITH_STATE);
		region_index++)
	{
		struct damage_region *region = TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.regions, region_index,
			struct damage_region);

		if (TEST_FLAG(region->flags, 16) && !TEST_FLAG(object->object.regions_destroyed_flags, region_index))
		{
			static unsigned long logged;

			object_destroy_region(object_index, region_index);
			if (logged++ < 64)
				platform_log("h3 armor: %s %08lx: its %s gone with its shield", tag_get_name(object->definition_index),
					(unsigned long)object_index, region->name);
		}
	}
}
#endif
