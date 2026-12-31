/*
H3_CAMPAIGN.C

port: a Halo 3 mission's squads placed as its own scripts place them
(h3_campaign.h says what is walked and what is not).

What is read of the scenario (MCC's layout, 12-byte blocks; read against
the retail 010_jungle.map, the field names Assembly's Halo 3 plugin's - a
reference, no code):
- script strings 0x3D8 (a data field: size, then its address at 0xC);
- scripts 0x3EC (0x34: name, type 0x20 - 0 startup, 1 dormant, 2
  continuous, 3 static, 4 command script -, root expression 0x24);
- globals 0x3F8 (0x28: name, type 0x20, initial expression 0x24);
- expressions 0x49C (0x18: salt, opcode 2, value type 4, expression type 6
  - 8 a group, 9 a value, 10 a script's call, 13 a global -, next 8, its
  source text's offset 0xC, value 0x10): a group's value is its first
  child, the function's name (its text names it: no opcode table is
  needed), the arguments after it;
- trigger volumes 0x258 (0x44: name, forward 0xC, up 0x18, corner 0x24,
  extents 0x30);
- squad groups 0x378 (0x28: name, parent 0x20), squads 0x384 (0x40: name,
  parent group 0x26, cells 0x30 - 0x60 each: a vehicle at 0x12);
- zone sets 0x58 (0x28: name, the structure BSPs it loads a mask at 0xC) and
  the trigger volumes that switch to one 0x270 (8: the volume at 4, the set
  at 6 - NONE where it only readies one).
An AI value: its kind in the top three bits (1 a squad, 2 a squad group, 4
a starting location of the squad in bits 16..28), the index below.
*/

#include "cseries.h"
#include "h3_campaign.h"
#include "h3_survival.h"
#include "h3_coop.h"
#include "h3_auto_turret.h"
#include "h3_vehicle_stall.h"
#include "h2_make_state.h"
#include "halo2_mode.h"
boolean h3_spec_rules(void);
boolean network_coop_active(void);

/* (the Vita compiles the kill triggers' section alone - the scenario's kill volumes, the floor below the world, the
recycling volume -: the rest is the campaign's, which it does not play) */
#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "h3_cache.h"
#include "h3_sound1.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "physics/collision_model_definitions.h"
#include "ai/ai_scenario_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "game/game_allegiance.h"
#include "units/units.h"
#include "objects/damage.h"
#include "units/bipeds.h"
#include "hs/hs.h"
#include "game/cheats.h"
#include "structures/structure_bsp_definitions.h"
#include "cutscene/cinematics.h"
#include "devices/devices.h"
#include "math/real_math.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/encounters.h"
#include "cache/cache_files.h"
#include "units/unit_definitions.h"
#include "items/projectile_definitions.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "h3_gameplay.h"
#include "h3_equipment.h"
#include "../forge.h"
#include "tag_files/tag_files.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "objects/object_definitions.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef malloc
#undef free
#undef realloc
#undef calloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */
#undef fopen

void platform_log(char const *format, ...);
#if !defined(HALO_VITA)
/* (ai_script.c's, not in its header) */
short ai_scripting_living_count(long ai_reference);
short ai_scripting_status(long ai_reference);
void ai_scripting_place(long ai_reference);
void ai_scripting_force_active(long ai_reference, boolean force);
void ai_scripting_magically_see_players(long ai_reference);
void ai_scripting_follow_target_players(long ai_reference);
void ai_scripting_erase(long ai_reference);
void ai_scripting_kill(long ai_reference);
void ai_scripting_allegiance(short team_index0, short team_index1);
void ai_globals_grenades_enabled(boolean enabled);
boolean h3_level_direct_loaded(void);
long h3_level_point_bsp(float const *point, unsigned long mask);
long h3_level_made_bsp(void);
void h3_level_segment_request(char const *name, long bsp, float const *position, float facing);
void h3_level_segment_arrived(void);
void main_set_map_name(char const *map_name);
void main_save_map_safe(void);
void main_goto_main_menu(void);
void h3_memory_report(char const *when);
void main_save_map_no_timeout(void);
unsigned long game_state_port_checkpoints_saved(void);
unsigned long game_state_port_revert_count(void);

/* Halo 3: ODST: its scenario's blocks lie higher (h3_level.c's
H3_SCNR), a trigger volume is 0x7C bytes (forward 0x10, up 0x1C, corner
0x28, extents 0x34), a zone set's trigger volume 0xC, a squad 0x6C (its
cells at 0x54 and 0x60, 0x84 each, a vehicle at 0x46; spawn points 0x3C,
0x90 each, a vehicle at 0x3A). Scripts, globals, expressions, groups and
zone sets are laid out as Halo 3's. HALO_ODST_AI=0: nothing of an ODST map */
boolean h3_level_odst(void);
static boolean h3s_odst;
boolean h3_survival_asked(void);
/* (ODST: its scenario's named objects, machines and device groups read at its own places - H3S_AT - in its
campaign as in Firefight. Before, in Firefight alone: the campaign knew no device group, so h100's
(device_group_get dg_beacon_sc100) was not known, its wait passed at once and the level went to its
first scene before the drop pod opened. HALO_ODST_CAMPAIGN_OBJECTS=0: Firefight alone, as before) */
static boolean h3s_odst_objects(void)
{
	return h3s_odst && (h3_survival_asked() || !(HALO_ENV_TICK("HALO_ODST_CAMPAIGN_OBJECTS") && !atoi(HALO_ENV_TICK("HALO_ODST_CAMPAIGN_OBJECTS"))));
}
#define H3S_AT(h3) ((unsigned long)(h3) + (!h3s_odst || (h3) < 0x34 ? 0 : (h3) < 0x168 ? 0x1C : (h3) < 0x39C ? 0x34 : 0x40))

/* ---------- constants */

#endif
/* (the Vita too: the scripts' sizes, the kill triggers' volume's among them) */
enum
{
	H3S_SCNR_ZONE_SETS = 0x58,
	H3S_ZONE_SET_SIZE = 0x28,
	H3S_SCNR_ZONE_SET_VOLUMES = 0x270,
	H3S_MAXIMUM_ZONE_SETS = 32,
	H3S_MAXIMUM_ZONE_SET_VOLUMES = 64,
	H3S_SCNR_TRIGGER_VOLUMES = 0x258,
	H3S_SCNR_GROUPS = 0x378,
	H3S_SCNR_SQUADS = 0x384,
	H3S_SCNR_STRINGS = 0x3D8,
	H3S_SCNR_SCRIPTS = 0x3EC,
	H3S_SCNR_GLOBALS = 0x3F8,
	H3S_SCNR_EXPRESSIONS = 0x49C,
	H3S_SCRIPT_SIZE = 0x34,
	H3S_GLOBAL_SIZE = 0x28,
	H3S_EXPRESSION_SIZE = 0x18,
	H3S_VOLUME_SIZE = 0x44,
	H3S_GROUP_SIZE = 0x28,
	H3S_SQUAD_SIZE = 0x40,

	H3S_MAXIMUM_SCRIPTS = 1024,
	H3S_MAXIMUM_GLOBALS = 512,
	H3S_MAXIMUM_VOLUMES = 512,
	H3S_MAXIMUM_SQUADS = 512,
	H3S_MAXIMUM_GROUPS = 256,
	H3S_MAXIMUM_EXPRESSIONS = 120000,
	H3S_MAXIMUM_STEPS = 60000,
	H3S_MAXIMUM_DEVICES = 2048,
	H3S_MAXIMUM_PLACES = 16384,
	H3S_SCNR_ZONES = 0x390,         /* (0x40: firing positions 0x28 - 0x28 each, the position first, its area 0x14 -) */
	H3S_ZONE_SIZE = 0x40,
	H3S_FIRING_POSITION_SIZE = 0x28,
	H3S_SCNR_OBJECTIVES = 0x6D8,    /* (0x14: name 0, zone 4, tasks 8 - 0xCC each, their areas 0xB4: 0xA each, zone 6, area 8 -) */
	H3S_OBJECTIVE_SIZE = 0x14,
	H3S_TASK_SIZE = 0xCC,
	H3S_TASK_AREA_SIZE = 0xA,
	H3S_MAXIMUM_OPCODES = 2048,
	H3S_CALL_DEPTH = 8,
	H3S_EVALUATE_DEPTH = 24,
	H3S_STEPS_A_TICK = 400,

	/* an expression's kinds */
	H3S_EXPRESSION_GROUP = 8,
	H3S_EXPRESSION_VALUE = 9,
	H3S_EXPRESSION_SCRIPT = 10,
	H3S_EXPRESSION_GLOBAL = 13,
	/* a reference to a parameter of the static script it is in -
	its index the value's low 16 bits (ai_trickle_via_phantom's
	vehicle_starting_location 0, spawned_squad 1 on 100_citadel) */
	H3S_EXPRESSION_PARAMETER = 0x1D,
	H3S_MAXIMUM_PARAMETERS = 8,

	/* value types read as numbers */
	H3S_TYPE_BOOLEAN = 5,
	H3S_TYPE_REAL = 6,
	H3S_TYPE_SHORT = 7,
	H3S_TYPE_LONG = 8,

	/* this engine's teams */
	CE_TEAM_PLAYER = 1,
	CE_TEAM_HUMAN = 2,
};
#if !defined(HALO_VITA)

/* the functions known, by name */
enum
{
	_h3s_unknown = 0,
	_h3s_begin,
	_h3s_if,
	_h3s_set,
	_h3s_and,
	_h3s_or,
	_h3s_not,
	_h3s_equal,
	_h3s_not_equal,
	_h3s_less,
	_h3s_greater,
	_h3s_less_equal,
	_h3s_greater_equal,
	_h3s_add,
	_h3s_subtract,
	_h3s_multiply,
	_h3s_divide,
	_h3s_min,
	_h3s_max,
	_h3s_sleep,
	_h3s_sleep_until,
	_h3s_sleep_forever,
	_h3s_wake,
	_h3s_volume_test_players,
	_h3s_ai_place,
	_h3s_ai_erase,
	_h3s_ai_kill,
	_h3s_ai_living_count,
	_h3s_ai_spawn_count,
	_h3s_ai_living_fraction,
	_h3s_game_difficulty,
	_h3s_zero,              /* (a function whose answer here is 0: no co-op) */
	_h3s_insertion_point,
	_h3s_switch_zone_set,
	_h3s_ai_allegiance,
	_h3s_ai_grenades,       /* (ai_grenades - the AI's grenades on or off) */
	_h3s_current_zone_set,   /* (the mission's insertion point: the first, HALO_H3_INSERTION=n another) */
	_h3s_one,
	_h3s_ai_task_count,
	_h3s_ai_set_objective,
	_h3s_game_won,
	_h3s_bink_on,           /* (play_credits_unskippable / play_bink_movie - a movie this port does not play) */
	_h3s_zone_volume_enable, /* (zone_set_trigger_volume_enable) */
	_h3s_bink_off,          /* (stop_bink_movie) */
	_h3s_camera_set,        /* (camera_set: the camera to a cutscene camera point over some ticks) */
	_h3s_camera_control,    /* (camera_control: the scripted camera on or off) */
	_h3s_text_title,        /* (cinematic_set_title: a chapter title, h3_campaign_text.c) */
	_h3s_text_line,         /* (cinematic_set_chud_objective: the HUD's objective line) */
	_h3s_objectives_show,   /* (objectives_show_up_to) */
	_h3s_objectives_finish, /* (objectives_finish_up_to) */
	_h3s_objectives_clear,  /* (objectives_clear) */
	_h3s_nav_point_on,      /* (hud_activate_team_nav_point_flag: a navigation point over a cutscene flag) */
	_h3s_nav_point_off,     /* (hud_deactivate_team_nav_point_flag) */
	_h3s_ai_combat_status,
	_h3s_vignette_running,  /* (vs_running_atom..: no vignette runs here - none is running) */
	_h3s_game_save,         /* (game_save and its kinds: the engine's checkpoint, the scripts' state with it) */
	_h3s_random_range,      /* (random_range, real_random_range: a number between its two) */
	_h3s_volume_test_object, /* (volume_test_object(s) of a player: as volume_test_players; of another object: not known) */
	_h3s_unit_in_vehicle,   /* (the player in a vehicle - any: this engine does not name Halo 3's vehicles -; NOT in one: false) */
	_h3s_vehicle_test_seat, /* (its unit, the third argument: as unit_in_vehicle) */
	_h3s_vehicle_test_seat_unit, /* (ODST's files alone: vehicle_test_seat's) */
	_h3s_device_set_position, /* (device_set_position(_immediate): the device's position as the scripts set it, kept here) */
	_h3s_device_get_position, /* (a device's position the scripts set: known; one they never set - the player's switch -: not known) */
	_h3s_script_finished,   /* (script_finished, script_started: a dormant script woken - and ended -) */
	_h3s_objects_distance,  /* (objects_distance_to_object of the player and an AI's object - ai_get_object/ai_get_unit -, or of two such) */
	_h3s_object_create,     /* (object_create(_anew), object_destroy, their _containing kinds: the named objects' state kept here) */
	_h3s_object_destroy,
	_h3s_object_create_containing,
	_h3s_object_destroy_containing,
	_h3s_object_get_health, /* (object_get_health, object_get_shield: the player's, an AI's, a named object's that is not there: -1) */
	_h3s_object_teleport,   /* (object_teleport of the player to a cutscene flag in the structure BSP he is in) */
	_h3s_vignette,          /* (custom_animation_relative of a dropship or a flown aircraft: flown to the animation's anchor flag) */
	_h3s_device_flag,       /* (device_set_power, device_operates_automatically_set, device_closes_automatically_set: the machine's state, h3_campaign_devices.inc) */
	_h3s_device_get_power,  /* (a machine's power as the scripts set it, else 1) */
	_h3s_reserve_seat,      /* (ai_vehicle_reserve_seat - a vehicle's seat kept from its crew: the player's) */
	_h3s_playing_vignette,  /* (unit_is_playing_custom_animation: a vehicle flown so - still on its way -, else 0) */
	_h3s_vignette_loop,     /* (custom_animation_relative_loop of a dropship: its loop's root path, h3_campaign_vehicles.inc) */
	_h3s_vignette_time,     /* (unit_get_custom_animation_time: a vehicle's vignette's ticks left, else 0) */
	_h3s_objects_distance_to_flag, /* (objects_distance_to_flag of the player or an AI's object) */
	_h3s_list_count,        /* (list_count (players): one) */
	_h3s_device_group_set,  /* (device_group_set(_immediate): the group's value as the scripts set it) */
	_h3s_device_group_get,  /* (a group's value the scripts set: known; one they never set: not known) */
	_h3s_any_players_in_vehicle, /* (the player in a vehicle, any) */
	_h3s_object_create_folder, /* (object_create_folder, object_destroy_folder: the named objects placed in that editor folder) */
	_h3s_object_destroy_folder,
	_h3s_vehicle_get,       /* (ai_vehicle_get_from_starting_location, ai_vehicle_get: the squad's vehicle made here - h3_campaign_vehicles.inc -, a handle) */
	_h3s_cs_fly,            /* (cs_fly_to, cs_fly_by, cs_go_to, ...: the command script's dropship flown to a point) */
	_h3s_cs_speed,          /* (cs_vehicle_speed) */
	_h3s_vehicle_unload,
	_h3s_vehicle_load_magic,
	_h3s_ai_vehicle_enter,  /* (ai_vehicle_enter_immediate, ai_vehicle_enter: a squad aboard a vehicle) */
	_h3s_cs_run,            /* (cs_run_command_script, cs_queue_command_script) */
	/* statements handled as no-ops */
	_h3s_noop,              /* (a statement that does nothing here on purpose - damage immunity, device power, lipsync, flashlights: h3s_noop_names) */
	_h3s_unit_kill,         /* (unit_kill, unit_kill_silent: an AI's unit, a vehicle made here) */
	_h3s_unit_has_weapon,   /* (unit_has_weapon(_readied) of the player: a weapon of that name held) */
	_h3s_answer_zero,       /* (unit_is_playing_custom_animation, scenery_get_animation_time: no custom animation plays here - 0, known) */
	_h3s_can_see,           /* (objects_can_see_flag, objects_can_see_object of the player: within its angle and 100 units) */
	_h3s_unit_exit_vehicle, /* (unit_exit_vehicle of the player) */
	_h3s_volume_teleport,   /* (volume_teleport_players_not_inside: the player outside the volume to the flag) */
	_h3s_teleport_ai_point, /* (object_teleport_to_ai_point of the player: to a point of a point set) */
	_h3s_ai_vehicle_exit,   /* (ai_vehicle_exit: the squads aboard a vehicle set down) */
	_h3s_target_destroyed,  /* (object_model_target(s)_destroyed of a giant: h3_campaign_vehicles.inc's boarding; else not known) */
	_h3s_kill_volume,       /* (kill_volume_enable / kill_volume_disable: the scenario's kill trigger volume on or off) */
	_h3s_unit_add_equipment, /* (unit_add_equipment of the player: a starting profile's weapons and grenades) */
	_h3s_object_set_shield, /* (object_set_shield of a machine the scripts made that this engine does not make: its stand-in shield) */
	_h3s_gp_get,            /* (ODST: gp_boolean_get, gp_integer_get - the campaign's progress, h3s_gp) */
	_h3s_gp_set,            /* (ODST: gp_boolean_set, gp_integer_set) */
	_h3s_survival_enabled,  /* (ODST: campaign_survival_enabled - Firefight asked for, h3_survival.c) */
	_h3s_coop,              /* (game_is_cooperative: a co-op mission - h3_coop.c -, alone 0) */
	_h3s_coop_count,        /* (game_coop_player_count, player_count: the players in it, alone 1) */
	_h3s_cannot_die,        /* (ai_cannot_die, object_cannot_die: the units' vitality pinned - hurt, never killed) */
	_h3s_take_damage,       /* (object_can_take_damage, object_cannot_take_damage: the objects' damage on or off) */
	NUMBER_OF_H3S_FUNCTIONS,
};

static struct
{
	char const *name;
	short function;
} const h3s_names[] =
{
	{ "begin", _h3s_begin }, { "begin_random", _h3s_begin }, { "if", _h3s_if }, { "set", _h3s_set },
	{ "and", _h3s_and }, { "or", _h3s_or }, { "not", _h3s_not },
	{ "=", _h3s_equal }, { "!=", _h3s_not_equal }, { "<", _h3s_less }, { ">", _h3s_greater },
	{ "<=", _h3s_less_equal }, { ">=", _h3s_greater_equal },
	{ "+", _h3s_add }, { "-", _h3s_subtract }, { "*", _h3s_multiply }, { "/", _h3s_divide },
	{ "min", _h3s_min }, { "max", _h3s_max },
	{ "sleep", _h3s_sleep }, { "sleep_until", _h3s_sleep_until }, { "sleep_forever", _h3s_sleep_forever }, { "wake", _h3s_wake },
	{ "volume_test_players", _h3s_volume_test_players }, { "volume_test_players_all", _h3s_volume_test_players },
	{ "ai_place", _h3s_ai_place }, { "ai_erase", _h3s_ai_erase }, { "ai_kill", _h3s_ai_kill }, { "ai_kill_silent", _h3s_ai_kill },
	{ "ai_living_count", _h3s_ai_living_count }, { "ai_nonswarm_count", _h3s_ai_living_count },
	{ "ai_spawn_count", _h3s_ai_spawn_count }, { "ai_living_fraction", _h3s_ai_living_fraction }, { "ai_strength", _h3s_ai_living_fraction },
	{ "game_difficulty_get", _h3s_game_difficulty }, { "game_difficulty_get_real", _h3s_game_difficulty },
	{ "game_is_cooperative", _h3s_coop }, { "ai_allegiance_broken", _h3s_zero }, { "game_insertion_point_get", _h3s_insertion_point }, { "game_coop_player_count", _h3s_coop_count },
	{ "player_count", _h3s_coop_count },
	{ "ai_allegiance", _h3s_ai_allegiance }, { "ai_grenades", _h3s_ai_grenades },
	{ "switch_zone_set", _h3s_switch_zone_set }, { "current_zone_set", _h3s_current_zone_set },
	{ "current_zone_set_fully_active", _h3s_current_zone_set },
	{ "ai_combat_status", _h3s_ai_combat_status }, { "vs_running_atom", _h3s_vignette_running },
	{ "vs_running_atom_movement", _h3s_vignette_running }, { "vs_running_atom_action", _h3s_vignette_running },
	{ "vs_running_atom_dialogue", _h3s_vignette_running },
	{ "ai_task_count", _h3s_ai_task_count }, { "ai_set_objective", _h3s_ai_set_objective }, { "game_won", _h3s_game_won }, { "play_credits_unskippable", _h3s_bink_on }, { "play_bink_movie", _h3s_bink_on }, { "stop_bink_movie", _h3s_bink_off }, { "camera_set", _h3s_camera_set }, { "camera_control", _h3s_camera_control }, { "zone_set_trigger_volume_enable", _h3s_zone_volume_enable },
	{ "cinematic_set_title", _h3s_text_title }, { "cinematic_set_chud_objective", _h3s_text_line }, { "objectives_show_up_to", _h3s_objectives_show },
	{ "objectives_finish_up_to", _h3s_objectives_finish }, { "objectives_clear", _h3s_objectives_clear },
	{ "hud_activate_team_nav_point_flag", _h3s_nav_point_on }, { "hud_deactivate_team_nav_point_flag", _h3s_nav_point_off },
	{ "game_save", _h3s_game_save }, { "game_save_immediate", _h3s_game_save }, { "game_save_no_timeout", _h3s_game_save },
	{ "game_save_unsafe", _h3s_game_save },
	{ "game_saving", _h3s_zero }, { "game_reverted", _h3s_zero },
	{ "game_safe_to_save", _h3s_one }, { "game_safe_to_respawn", _h3s_one }, { "game_all_quiet", _h3s_one },
	{ "random_range", _h3s_random_range }, { "real_random_range", _h3s_random_range },
	{ "volume_test_object", _h3s_volume_test_object }, { "volume_test_objects", _h3s_volume_test_object },
	{ "volume_test_objects_all", _h3s_volume_test_object },
	{ "unit_in_vehicle", _h3s_unit_in_vehicle }, { "vehicle_test_seat", _h3s_vehicle_test_seat },
	{ "vehicle_test_seat_list", _h3s_vehicle_test_seat }, { "vehicle_test_seat_unit", _h3s_vehicle_test_seat_unit },
	{ "device_set_position", _h3s_device_set_position }, { "device_set_position_immediate", _h3s_device_set_position },
	{ "device_get_position", _h3s_device_get_position },
	{ "kill_volume_enable", _h3s_kill_volume }, { "kill_volume_disable", _h3s_kill_volume },
	{ "objects_distance_to_object", _h3s_objects_distance },
	{ "script_finished", _h3s_script_finished }, { "script_started", _h3s_script_finished },
	{ "object_create", _h3s_object_create }, { "object_create_anew", _h3s_object_create }, { "object_destroy", _h3s_object_destroy },
	{ "object_create_containing", _h3s_object_create_containing }, { "object_create_anew_containing", _h3s_object_create_containing },
	{ "object_destroy_containing", _h3s_object_destroy_containing },
	{ "object_get_health", _h3s_object_get_health }, { "object_get_shield", _h3s_object_get_health },
	{ "object_teleport", _h3s_object_teleport }, { "custom_animation_relative", _h3s_vignette }, { "custom_animation_relative_loop", _h3s_vignette_loop }, { "objects_distance_to_flag", _h3s_objects_distance_to_flag },
	{ "list_count", _h3s_list_count },
	{ "device_group_set", _h3s_device_group_set }, { "device_group_set_immediate", _h3s_device_group_set },
	{ "device_group_get", _h3s_device_group_get },
	{ "object_create_folder", _h3s_object_create_folder }, { "object_create_folder_anew", _h3s_object_create_folder },
	{ "object_destroy_folder", _h3s_object_destroy_folder },
	{ "any_players_in_vehicle", _h3s_any_players_in_vehicle },
	{ "ai_vehicle_get_from_starting_location", _h3s_vehicle_get }, { "ai_vehicle_get", _h3s_vehicle_get },
	{ "cs_fly_to", _h3s_cs_fly }, { "cs_fly_by", _h3s_cs_fly }, { "cs_go_to", _h3s_cs_fly }, { "cs_go_by", _h3s_cs_fly },
	{ "cs_fly_to_and_face", _h3s_cs_fly }, { "cs_go_to_and_face", _h3s_cs_fly }, { "cs_vehicle_speed", _h3s_cs_speed },
	{ "vehicle_unload", _h3s_vehicle_unload }, { "vehicle_load_magic", _h3s_vehicle_load_magic },
	{ "ai_vehicle_enter_immediate", _h3s_ai_vehicle_enter }, { "ai_vehicle_reserve_seat", _h3s_reserve_seat }, { "ai_vehicle_enter", _h3s_ai_vehicle_enter },
	{ "cs_run_command_script", _h3s_cs_run }, { "cs_queue_command_script", _h3s_cs_run },
	{ "unit_kill", _h3s_unit_kill }, { "unit_kill_silent", _h3s_unit_kill },
	{ "unit_has_weapon", _h3s_unit_has_weapon }, { "unit_has_weapon_readied", _h3s_unit_has_weapon },
	{ "unit_is_playing_custom_animation", _h3s_playing_vignette }, { "scenery_get_animation_time", _h3s_answer_zero },
	{ "objects_can_see_flag", _h3s_can_see }, { "objects_can_see_object", _h3s_can_see },
	{ "player_in_vehicle", _h3s_any_players_in_vehicle },
	{ "unit_exit_vehicle", _h3s_unit_exit_vehicle }, { "volume_teleport_players_not_inside", _h3s_volume_teleport },
	{ "object_teleport_to_ai_point", _h3s_teleport_ai_point }, { "ai_vehicle_exit", _h3s_ai_vehicle_exit },
	{ "unit_get_health", _h3s_object_get_health }, { "unit_get_shield", _h3s_object_get_health },
	{ "unit_get_custom_animation_time", _h3s_vignette_time }, { "device_get_power", _h3s_device_get_power }, { "device_set_power", _h3s_device_flag }, { "device_operates_automatically_set", _h3s_device_flag }, { "device_closes_automatically_set", _h3s_device_flag }, { "device_animate_position", _h3s_device_set_position },
	{ "object_model_target_destroyed", _h3s_target_destroyed }, { "object_model_targets_destroyed", _h3s_target_destroyed },
	{ "object_buckling_magnitude_get", _h3s_answer_zero },
	{ "object_set_shield", _h3s_object_set_shield }, { "unit_add_equipment", _h3s_unit_add_equipment },
	{ "gp_boolean_get", _h3s_gp_get }, { "gp_integer_get", _h3s_gp_get }, { "gp_boolean_set", _h3s_gp_set }, { "gp_integer_set", _h3s_gp_set },
	{ "campaign_survival_enabled", _h3s_survival_enabled },
	{ "ai_cannot_die", _h3s_cannot_die }, { "object_cannot_die", _h3s_cannot_die },
	{ "object_can_take_damage", _h3s_take_damage }, { "object_cannot_take_damage", _h3s_take_damage },
};

/* statements that do nothing here on purpose: this engine's
objects are not Halo 3's named ones (shields, device power and tracks,
scenery animations), and lipsync, flashlights, active camo,
phantom power and kill volumes the scripts switch are not modelled. Walked
as no-ops so the to-do list shows what is left */
static char const *const h3s_noop_names[] =
{
	"object_can_die", "unit_open", "unit_close",
	"device_group_change_only_once_more_set", "object_set_phantom_power",
	"unit_set_integrated_flashlight", "object_set_always_active", "object_set_persistent", "unit_set_active_camo",
	"unit_only_takes_damage_from_players_team", "damage_players",
	"game_save_cancel", "unit_falling_damage_disable", "object_damage_damage_section", "object_set_custom_animation_speed",
	"unit_limit_lipsync_to_mouth_only", "vehicle_auto_turret", "object_set_collision_damage_armor_scale", "object_clear_function_variable",
	"units_set_current_vitality", "units_set_maximum_vitality", "biped_morph", "scenery_animation_start", "scenery_animation_start_loop",
	"scenery_animation_start_at_frame", "device_animate_overlay", "device_set_position_track", "device_set_overlay_track", "custom_animation",
	"custom_animation_loop", "unit_drop_support_weapon", "player2_set_pitch", "player3_set_pitch", "object_set_vision_mode_render_default",
	"unit_doesnt_drop_items", "units_set_desired_flashlight_state", "unit_set_maximum_vitality", "object_set_shield_stun_infinite",
	"prepare_to_switch_to_zone_set", "unit_set_enterable_by_player", "device_set_never_appears_locked",
	"object_function_set", "object_dynamic_simulation_disable", "damage_object_effect", "motion_blur", "scenery_animation_start_relative",
	"scenery_animation_start_at_frame_loop", "player_training_activate_flashlight",
	NULL
};

/* a script's steps */
enum
{
	_step_end = 0,
	_step_wait,             /* a: the expression that must hold */
	_step_sleep,            /* a: the expression of its ticks */
	_step_place,            /* a: the AI value */
	_step_erase,
	_step_kill,
	_step_wake,             /* a: the script */
	_step_call,             /* a: the script (a static one: its steps, then back) */
	_step_set,              /* a: the global, b: the expression */
	_step_jump,             /* a: the step */
	_step_jump_unless,      /* a: the step, b: the expression */
	_step_zone_set,         /* a: the zone set */
	_step_allegiance,       /* a, b: the teams */
	_step_objective,        /* a: the AI value, b: the objective */
	_step_won,              /* (game_won: the mission's end) */
	_step_bink,             /* (a: 1 a movie begins, 0 it ends) */
	_step_text,             /* (a: the function - a title, the objective line, the objectives known, done or cleared; b: its argument) */
	_step_zone_volume,      /* (a: the volume name's expression, b: the value's) */
	_step_save,             /* (game_save: a: 1 game_save_no_timeout/immediate, 0 the safe kind) */
	_step_device,           /* (device_set_position: a: the object name's index, b: the expression of its position) */
	_step_object,           /* (object_create/destroy: a: the object name's index - or the _containing kinds' text expression -, b: H3S_OBJECT_*) */
	_step_teleport,         /* (object_teleport of the player: a: the cutscene flag) */
	_step_device_group,     /* (device_group_set: a: the group, b: the expression of its value) */
	_step_fly,              /* (cs_fly_to ..: a: the point, b: the expression of its tolerance) */
	_step_speed,            /* (cs_vehicle_speed: a: its expression) */
	_step_unload,           /* (vehicle_unload: a: the vehicle's expression, b: the seat's) */
	_step_load,             /* (vehicle_load_magic: a: the vehicle's expression, b: the seat's - the AI's after it) */
	_step_enter,            /* (ai_vehicle_enter(_immediate): a: the AI's expression - the vehicle's and the seat's after it) */
	_step_cs_run,           /* (cs_run_command_script: a: the AI value, b: the script) */
	_step_erase_current,    /* (ai_erase / ai_kill of ai_current_squad: the command script's squad and its vehicles) */
	_step_unit_kill,        /* (unit_kill: a: the unit's expression) */
	_step_player_exit,      /* (unit_exit_vehicle of the player) */
	_step_volume_teleport,  /* (volume_teleport_players_not_inside: a: the volume, b: the flag) */
	_step_ai_point_teleport, /* (object_teleport_to_ai_point of the player: a: the point) */
	_step_ai_vehicle_exit,  /* (ai_vehicle_exit: a: the AI value) */
	_step_vignette,         /* (custom_animation_relative: a: the object's expression, b: the anchor flag) */
	_step_reserve_seat,     /* (h3-play: ai_vehicle_reserve_seat: a: the vehicle's expression, b: the seat's - the flag's after it) */
	_step_device_flag,      /* (h3-play: a: the object name's index | which << 16 - 1 power, 2 operates automatically, 3 closes automatically -, b: the value's expression) */
	_step_kill_volume,      /* (a: the trigger volume, b: 1 enable, 0 disable) */
	_step_ai_grenades,      /* (h3-ai: ai_grenades: a: the expression of the boolean) */
	_step_sleep_other,      /* (h3-camp3: sleep_forever of a named script: a: the script) */
	_step_shield,           /* (h3-camp7: object_set_shield: a: the object name's index, b: the expression of its value) */
	_step_equipment,        /* (h3-camp7: unit_add_equipment of the player: a: the starting profile, b: the expression of its reset) */
	_step_sound,            /* (h3-sound1: a sound call - sound_*, ai_play_line*, vs_play_line, cs_play_line -: a: the call, h3_sound1.c) */
	_step_disregard,        /* (h3-ai2: ai_disregard of AI - not the players -: a: the AI's expression, b: the boolean's) */
	_step_migrate,          /* (h3-ai3: ai_migrate: a: the source AI's expression, b: the target AI's) */
	_step_survival,         /* (Firefight, h3_survival.c: a: the call's expression) */
	_step_wave,             /* (Firefight: ai_place_wave(_in_limbo): a: the call's expression) */
	_step_objective_reset,  /* (Firefight: ai_reset_objective: a: the call's expression) */
	_step_gp,               /* (ODST: gp_boolean_set / gp_integer_set: a: the progress value's slot, b: the expression of its value) */
	_step_camera,           /* (camera_set: a: the camera point, b: the expression of its ticks; camera_control: a: NONE, b: its value's) */
	_step_cannot_die,       /* (ai_cannot_die, object_cannot_die: a: the AI's or object's expression, b: the boolean's) */
	_step_take_damage,      /* (object_can/cannot_take_damage: a: the objects' expression, b: 1 can, 0 cannot) */
	NUMBER_OF_STEP_KINDS,
};

/* ---------- structures */

struct h3s_step
{
	short kind;
	long a, b;
};

struct h3s_script
{
	char name[32];
	short type;
	unsigned long root;
	long first_step;        /* NONE: not flattened yet */
	/* its thread */
	boolean running;
	long pc;
	long wake_tick;
	long stack[H3S_CALL_DEPTH];
	short depth;
	long waiting_since;     /* (the log) */
	long wait_deadline;     /* (a sleep_until's own timeout: 0 none) */
	boolean ever;           /* woken at least once (a beat of the mission) */
	long resume_pc;         /* (a continuous script's step after its sleep_forever, 0 none) */
	boolean woken_by_scripts; /* (some script's wake names it) */
	/* (a command script: the vehicle and squad it runs for - NONE none -, h3_campaign_vehicles.inc) */
	long cs_vehicle;
	short cs_squad;
	/* its parameters (a static script's), and the arguments each
	call on its stack passed (their expressions, the caller's parameters
	already put in) */
	short parameter_count;
	unsigned long arguments[H3S_CALL_DEPTH][H3S_MAXIMUM_PARAMETERS];
};

#endif
/* (the Vita too: a kill trigger's volume) */
struct h3s_volume
{
	char name[48];
	float forward[3], left[3], up[3], corner[3], extents[3];
	short object;           /* (the named object it is attached to - Assembly's Object Name at +4 -, NONE: the world's) */
	char node[32];          /* (its node's name, +8) */
	short node_index;       /* (its node's index, +6 - used when the name is not among the model's nodes) */
};
#if !defined(HALO_VITA)

struct h3s_squad
{
	char name[32];
	short parent;
	short encounter;        /* this engine's (NONE: not made in this level) */
	boolean vehicles;       /* (every cell of it rides a vehicle - a dropship, its crew: never made here) */
	boolean wanted;         /* the scripts placed it */
	boolean deferred;       /* (a mission made in parts: placed by the scripts, its places in a BSP not in yet - placed as it comes in) */
	boolean placed;         /* its encounter was created */
	short spawned;          /* how many it was placed with */
	short exited;           /* (its actors let out of their vehicle one by one so far) */
	short objective;        /* Halo 3's objective it is under (NONE), as the scripts last set it */
	short first_objective;  /* (the scenario's) */
	boolean named;          /* (some script's ai_place names it) */
	boolean created;        /* its encounter was created at least once in the mission */
	boolean migrate_pending; /* (its objective's places not on the loaded BSP's ground: tried again as another comes in) */
	short riding;           /* (aboard a vehicle - h3_campaign_vehicles.inc -: its index + 1, 0 none) */
	/* (a spare - past the encounters' limit -: its places, placed in
	a finished squad's encounter; NULL not one) */
	struct h3s_spare { short team, count; float positions[24][4]; short variants[24]; } *spare;
	boolean retired;        /* (its encounter given to a spare: not placed again) */
	long placed_clock;      /* the tick it was last placed */
	short lent_from;        /* the squad whose encounter it took (NONE) */
	char riding_seat[24];
	long template_tag;      /* (ODST: the squad template it names, 0x50 - a Firefight wave's makeup -: a tag index, NONE none) */
	/* (ODST Firefight: each starting location's round and set ranges, h3_campaign_squad_conditions; NULL: every one always) */
	short (*conditions)[4];
	short conditions_count;
	void *made_locations;   /* (its encounter's starting locations as made, squad_locations_for_now; NULL not yet kept) */
};

enum
{
	H3S_MAXIMUM_OBJECTIVES = 256,
	H3S_MAXIMUM_UNKNOWN_NAMES = 96,
	H3S_MAXIMUM_DEVICE_GROUPS = 256,
	H3S_MAXIMUM_FLAGS = 2048,

	/* (a named object's state as the scripts left it) */
	H3S_OBJECT_AS_PLACED = 0,
	H3S_OBJECT_CREATED,
	H3S_OBJECT_DESTROYED,
	/* (_step_object's b: what is done) */
	H3S_OBJECT_DO_DESTROY = 0,
	H3S_OBJECT_DO_CREATE,
	H3S_OBJECT_DO_DESTROY_CONTAINING,
	H3S_OBJECT_DO_CREATE_CONTAINING,
	H3S_OBJECT_DO_DESTROY_FOLDER,
	H3S_OBJECT_DO_CREATE_FOLDER,
};

/* a named object (the scenario's Object Names, 0xA8: 0x24 each - the name,
its kind at 0x20, its placement at 0x22 - and that placement's palette at 0,
its flags at 4 - not automatically 1, never placed 8 -, its position at 8:
Assembly's Halo3MCC scnr plugin) */
struct h3s_object
{
	char name[32];
	short type;
	boolean placed;         /* (it has a placement the level places by itself) */
	boolean has_position;
	float position[3];
	short folder;           /* (its placement's editor folder at 0x42: NONE none) */
	short palette;          /* (its placement's palette index, 0) */
	float facing;           /* (its placement's yaw, 0x14) */
	float pitch, roll;      /* (its placement's pitch 0x18 and roll 0x1C) */
	short placement;        /* (its placement's index in its kind's block, NONE none - a giant's squad location names its body by it) */
};

static struct
{
	boolean gathered;
	/* (a level without scripts - a multiplayer level: its machines alone are run, h3_campaign_devices.inc) */
	boolean devices_alone;
	boolean other_map_said;  /* (campaign_other_map logged) */
	boolean started;
	long last_tick;
	/* (its own clock: the game's time begins again with each structure BSP) */
	long clock;
	char map[64], scenario_path[128];
	/* (a structure BSP's change: asked - the map loading again -, and the
	level made for it not yet ticked in) */
	boolean switching, arriving;
	short outside_checks;
	long outside_bsp;
	/* (Halo 3's zone sets: the structure BSPs each loads, the trigger volumes
	that switch to one, the set now - NONE until the scripts or a volume say) */
	unsigned long zone_set_bsps[H3S_MAXIMUM_ZONE_SETS];
	char zone_set_names[H3S_MAXIMUM_ZONE_SETS][32];
	long zone_set_count;
	struct { short volume, zone_set; boolean inside, ever; long entered_clock; boolean disabled; } zone_set_volumes[H3S_MAXIMUM_ZONE_SET_VOLUMES];
	long zone_set_volume_count;
	long zone_set;
	/* (the scripts as they were when the player came into this structure
	BSP: a death there begins the level made for it again, not the mission) */
	struct
	{
		boolean taken;
		struct h3s_script *scripts;
		void *globals;
		struct h3s_squad *squads;
		long zone_set, clock;
	} arrival;
	/* (Halo 3's checkpoints: the scripts as they were when the engine last
	saved the game - its game_save, or the level's own first -, put back when
	it reverts to that save: a death goes back to the last checkpoint with
	the mission's scripts where they were then, not to the BSP's start) */
	struct
	{
		boolean taken;
		struct h3s_script *scripts;
		void *globals;
		struct h3s_squad *squads;
		long zone_set, clock, segments, tick, remakes, bsp;
		unsigned char kill_volume_off[H3S_MAXIMUM_VOLUMES];
		float device_position[H3S_MAXIMUM_DEVICES];
		unsigned char device_known[H3S_MAXIMUM_DEVICES];
		unsigned char object_state[H3S_MAXIMUM_DEVICES];
		float group_value[H3S_MAXIMUM_DEVICE_GROUPS];
		unsigned char group_known[H3S_MAXIMUM_DEVICE_GROUPS];
		unsigned char zone_volume_disabled[H3S_MAXIMUM_ZONE_SET_VOLUMES];   /* (zone-set switch volumes the scripts disabled) */
		unsigned long saves_seen, reverts_seen;
		long asked, saved, restored;
		/* the encounters' tag data as it was: what a migration
		(firing positions) and a lent encounter (its name, team, first
		squad and starting locations) write again - encounters_keep */
		unsigned char *encounters;
		unsigned long encounters_size;
	} checkpoint;
	float outside_point[3];
	long segments;
	long parts_trimmed_for;         /* (the zone set + 1 the parts were last let go for) */
	unsigned char *expressions;
	long expression_count;
	boolean parameters_on;          /* (a static script's parameters bound to its call's arguments; HALO_H3_PARAMETERS=0 not) */
	char *strings;
	unsigned long strings_size;
	struct h3s_script *scripts;
	long script_count;
	struct { char name[32]; boolean known; float value; float initial; boolean initial_known; boolean unknowable; unsigned long ai_value; } *globals;
	long global_count;
	struct h3s_volume *volumes;
	long volume_count;
	struct h3s_squad *squads;
	long squad_count;
	long spare_count, spares_placed, encounters_lent, spares_given_back, spare_teams_set;
	long part_save_at;      /* (a checkpoint asked at this clock after a walked part switch, 0 none) */
	boolean remake_ground;  /* (the player of a level made again on another BSP put on its ground next tick) */
	long remake_ground_since;
	long remake_fallback_at, remake_saves_at;  /* (the not-safe save's clock after a remake, the saves seen then) */
	/* the last remake: its clock, the BSP made before it; the start left with no ground
	(no checkpoint asked while he stands there); the remakes back refused */
	long remake_clock, remake_from, remakes_back_refused;
	real_point3d remake_no_ground;
	boolean remake_no_ground_valid;
	long remake_holds;      /* (ticks the made BSP was kept at another's bounds, segment_check) */
	boolean remake_rider;   /* (the level made again with him standing on a stopped platform - its lift held under him) */
	long remake_deaths;     /* (deaths since the level was made again with no checkpoint after it) */  /* (squads past the encounters' limit kept, placed in a finished squad's encounter) */
	short group_parent[H3S_MAXIMUM_GROUPS];
	long group_count;
	struct h3s_step *steps;
	long step_count;
	short function_of[H3S_MAXIMUM_OPCODES];
	long unknown_waits, placed_total;
	boolean log;
	/* (Halo 3's objectives by name, as the scripts' task values name them:
	"obj_dam_covenant/gate" holds the objective's index) */
	char objective_names[H3S_MAXIMUM_OBJECTIVES][32];
	/* (what moved: a wake, a squad placed, a wait passed - the harness's "nothing happens") */
	unsigned long progress;
	long beats, beats_total, squads_named, waits_passed, waits_timed_out;
	boolean won;
	long won_at;
	boolean next_asked;     /* (the next mission's load asked for) */
	/* (Halo 3's objectives' places: each objective's tasks' areas' firing
	positions - a squad the scripts put under another objective migrates to
	them) */
	struct { long first, count; } objective_places[H3S_MAXIMUM_OBJECTIVES];
	float (*places)[3];
	long place_count;
	long migrations;
	/* (the scripts' devices: this engine does not name Halo 3's objects, so a
	device's position is the one the scripts last set - a door they open, a
	lift they send -, by its object name's index) */
	float device_position[H3S_MAXIMUM_DEVICES];
	unsigned char device_known[H3S_MAXIMUM_DEVICES];
	struct { char name[40]; long count; } unknown_names[H3S_MAXIMUM_UNKNOWN_NAMES];
	/* (the scenario's named objects, what the scripts did to them, its
	cutscene flags, the device groups' values the scripts set) */
	struct h3s_object *objects;
	long object_count;
	unsigned char object_state[H3S_MAXIMUM_DEVICES];
	float (*flags)[4];
	long flag_count;
	float group_value[H3S_MAXIMUM_DEVICE_GROUPS];
	unsigned char group_known[H3S_MAXIMUM_DEVICE_GROUPS];
	long teleports, object_changes;
	/* each scripted device_set_position / device_group_set counted (a machine takes a new one once and
	its automatic operation goes on - h3_campaign_devices.inc), whether it was _immediate (jumps), and device_animate_position's
	time in seconds (0: the machine's own) */
	unsigned short device_serial[H3S_MAXIMUM_DEVICES];
	unsigned char device_immediate[H3S_MAXIMUM_DEVICES];
	float device_time[H3S_MAXIMUM_DEVICES];
	unsigned short group_serial[H3S_MAXIMUM_DEVICE_GROUPS];
	unsigned char group_immediate[H3S_MAXIMUM_DEVICE_GROUPS];
	/* the level made again on another BSP (not a part switch): a checkpoint made before it cannot be
	gone back to; a part switch can (the engine's revert switches back - scenario_reload_structure_bsp_if_necessary) */
	long remakes;
	/* part switches refused at a place: the target BSP had no floor under the player there */
	struct { long bsp; real_point3d at; } refused[8];
	long refused_next, switches_refused, switches_back, last_switch_clock, last_switch_from, put_back, lifted;
	real_point3d inside;            /* (where the player last stood on a floor inside a cluster of the BSP in) */
	boolean inside_valid;
	long inside_bsp;                /* (the structure BSP in when it was) */
	/* a seam sealer held shut after a refused switch through it while the player stays near: its
	breakable index (0 none), where, in which BSP */
	short held_seam;
	long held_seam_bsp;
	real_point3d held_seam_at;
	/* the scenario's kill trigger volumes the scripts enabled/disabled (campaign: on unless disabled) */
	unsigned char kill_volume_off[H3S_MAXIMUM_VOLUMES];
	float device_logged[H3S_MAXIMUM_DEVICES];      /* (the last value logged + 1000, 0 none) */
	/* a machine the scripts made that this engine does not make, tested by its shield
	(120's monitor_boss_device): its stand-in shield, the boss it stands for, the player's damage on that boss when the
	shield was last set */
	struct { long name, boss; float shield, base, scale, logged; } stand_in[4];
	long stand_in_count;
	/* each device group's initial value - the scenario's Device Groups (0x12C, 0x28 each: the name, the initial
	value at 0x20) - answered by device_group_get until the scripts or a control set it */
	float group_initial[H3S_MAXIMUM_DEVICE_GROUPS];
	unsigned char group_initial_known[H3S_MAXIMUM_DEVICE_GROUPS];
	long group_initial_count;
	/* a starting profile the scripts gave the player before his unit was there: its index + 1, its reset */
	short equipment_pending;
	boolean equipment_pending_reset;
	long equipment_given;
} h3s;

/* (h3_campaign_vehicles.inc: its types, then its code below) */
#define H3SV_PART_TYPES
#include "h3_campaign_vehicles.inc"
#undef H3SV_PART_TYPES
struct h3s_script;
static long vehicle_of_expression(unsigned long datum, struct h3s_script const *thread);
static boolean vehicle_there(struct h3sv_vehicle const *v);
static boolean vehicle_of_ai(unsigned long ai, float *value);
static long vehicles_living(long squad);
static long vehicles_crewed(long squad);
static boolean crews_counted(void);
static long vehicles_squad_count(long squad);
static boolean vehicles_squad_known(long squad);
static long point_named(char const *text);
static unsigned long ai_value_of(unsigned char const *e);
static void vehicles_clear(void);
static void squad_migrate(long squad, short objective, char const *who);
static void encounter_prepare(short encounter_index);

/* ---------- private code: bytes */

#endif
/* (the Vita too: the bytes' readers) */
static unsigned long get32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static unsigned short get16(unsigned char const *p)
{
	return (unsigned short)(p[0] | (p[1] << 8));
}

static float getf(unsigned char const *p)
{
	float f;

	memcpy(&f, p, 4);
	return f;
}
#if !defined(HALO_VITA)

/* ---------- private code: expressions */

/* the thread whose static script's parameters an expression's
parameter references name (script_run's, the harness's for a thread it
looks at): NONE none */
static long h3s_frame_script = NONE;
/* (a command script's actor, h3_ai_round2.c's thread - its squad answers ai_current_actor / ai_current_squad /
(ai_get_squad ai_current_actor) while it evaluates; NONE none, as before) */
static long h3s_current_squad = NONE;
static unsigned char h3s_parameter_nodes[256][H3S_EXPRESSION_SIZE];
static unsigned h3s_parameter_node_next;
static long h3s_parameters_bound, h3s_parameters_unbound;

static unsigned char const *expression_at(unsigned long datum);

/* a parameter reference's argument (its expression, the frame's), NONE */
static unsigned long parameter_argument(unsigned char const *e, long script)
{
	struct h3s_script const *s;
	unsigned long index = get32(e + 0x10) & 0xFFFF;

	if (script == NONE || script >= h3s.script_count)
		return 0xFFFFFFFFUL;
	s = &h3s.scripts[script];
	if (s->depth < 1 || s->depth > H3S_CALL_DEPTH || index >= H3S_MAXIMUM_PARAMETERS)
		return 0xFFFFFFFFUL;
	return s->arguments[s->depth - 1][index];
}

static unsigned char const *expression_at(unsigned long datum)
{
	long index = (long)(datum & 0xFFFF);
	unsigned char const *e;

	if (datum == 0xFFFFFFFFUL || index >= h3s.expression_count)
		return NULL;
	e = h3s.expressions + H3S_EXPRESSION_SIZE * index;
	/* (a parameter reference: the argument the call passed, as if it stood
	here - a copy of its expression with this one's next, so that the
	arguments after it are this call's own. HALO_H3_PARAMETERS=0: as before,
	a value not known) */
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_PARAMETER && h3s_frame_script != NONE && h3s.parameters_on)
	{
		unsigned long argument = parameter_argument(e, h3s_frame_script);
		long at = (long)(argument & 0xFFFF);

		if (argument != 0xFFFFFFFFUL && at < h3s.expression_count && (unsigned long)at != (unsigned long)index)
		{
			unsigned char *copy = h3s_parameter_nodes[h3s_parameter_node_next++ & 255];
			unsigned long next = get32(e + 8);

			memcpy(copy, h3s.expressions + H3S_EXPRESSION_SIZE * at, H3S_EXPRESSION_SIZE);
			/* (its next: this one's, as the expressions hold it) */
			memcpy(copy + 8, e + 8, 4);
			(void)next;
			h3s_parameters_bound++;
			return copy;
		}
		h3s_parameters_unbound++;
	}
	return e;
}

static char const *expression_text(unsigned char const *e)
{
	unsigned long offset = get32(e + 0xC);

	return offset < h3s.strings_size ? h3s.strings + offset : "";
}

static unsigned long expression_next(unsigned char const *e)
{
	return get32(e + 8);
}

/* a group's function (its first child's text) and its first argument */
static short group_function(unsigned char const *e, unsigned long *first_argument)
{
	unsigned char const *name = expression_at(get32(e + 0x10));
	unsigned short opcode = get16(e + 2);
	short function = _h3s_unknown;

	*first_argument = name ? expression_next(name) : 0xFFFFFFFFUL;
	if (!name)
		return _h3s_unknown;
	if (opcode < H3S_MAXIMUM_OPCODES && h3s.function_of[opcode] != NONE)
		return h3s.function_of[opcode];
	{
		char const *text = expression_text(name);
		unsigned long k;

		for (k = 0; k < sizeof(h3s_names) / sizeof(h3s_names[0]); k++)
		{
			if (!strcmp(text, h3s_names[k].name))
				function = h3s_names[k].function;
		}
		for (k = 0; function == _h3s_unknown && h3s_noop_names[k]; k++)
		{
			if (!strcmp(text, h3s_noop_names[k]))
				function = _h3s_noop;
		}
	}
	if (opcode < H3S_MAXIMUM_OPCODES)
		h3s.function_of[opcode] = function;
	return function;
}

static boolean expression_is_group(unsigned char const *e)
{
	return (get16(e + 6) & 0xFF) == H3S_EXPRESSION_GROUP;
}

/* an expression that calls a script (its kind 10, its opcode the script):
the script, NONE if it is not one */
static long expression_script(unsigned char const *e)
{
	long script = (long)get16(e + 2);

	if ((get16(e + 6) & 0xFF) != H3S_EXPRESSION_SCRIPT)
		return NONE;
	return script < h3s.script_count ? script : NONE;
}

/* a value node's number, by its type (FALSE: not a number) */
static boolean literal_number(unsigned char const *e, float *value)
{
	unsigned long v = get32(e + 0x10);

	switch (get16(e + 4))
	{
	case H3S_TYPE_BOOLEAN:
		*value = (float)(v & 0xFF ? 1 : 0);
		return TRUE;
	case H3S_TYPE_REAL:
		*value = getf(e + 0x10);
		return *value == *value;
	case H3S_TYPE_SHORT:
		*value = (float)(short)(v & 0xFFFF);
		return TRUE;
	case H3S_TYPE_LONG:
		*value = (float)(long)v;
		return TRUE;
	default:
		/* (an enumeration - the difficulty, a team -: its index) */
		if (get16(e + 4) >= 40 && get16(e + 4) < 80)
		{
			*value = (float)(short)(v & 0xFFFF);
			return TRUE;
		}
		return FALSE;
	}
}

/* an expression as text (the log's): "(>= g_insertion_index 1)" */
static long expression_print(unsigned long datum, char *out, long size, int depth)
{
	unsigned char const *e = expression_at(datum);
	long length = 0;

	if (size < 8)
		return 0;
	out[0] = 0;
	if (!e || depth > 6)
		return snprintf(out, (size_t)size, "..");
	switch (get16(e + 6) & 0xFF)
	{
	case H3S_EXPRESSION_GROUP:
	case H3S_EXPRESSION_SCRIPT:
	{
		unsigned char const *name = expression_at(get32(e + 0x10));
		unsigned long argument = name ? expression_next(name) : 0xFFFFFFFFUL;
		long script = expression_script(e);
		int count = 0;

		length += snprintf(out + length, (size_t)(size - length), "(%s", script != NONE ? h3s.scripts[script].name : name ? expression_text(name) : "?");
		for (; argument != 0xFFFFFFFFUL && expression_at(argument) && length < size - 8 && count < 6; argument = expression_next(expression_at(argument)), count++)
		{
			out[length++] = ' ';
			length += expression_print(argument, out + length, size - length, depth + 1);
		}
		if (length < size - 2)
			out[length++] = ')', out[length] = 0;
		return length;
	}
	default:
	{
		float value;
		char const *text = expression_text(e);

		if (text[0])
			return snprintf(out, (size_t)size, "%.40s", text);
		if (literal_number(e, &value))
			return snprintf(out, (size_t)size, "%g", (double)value);
		return snprintf(out, (size_t)size, "?");
	}
	}
}

/* (HALO_H3_SCRIPT_DUMP_FILE=path) every script's tree as text, a line a
top-level statement: what the walker has to answer, read offline */
static void dump_expression(FILE *file, unsigned long datum, int depth)
{
	unsigned char const *e = expression_at(datum);

	if (!e || depth > 40)
	{
		fputs("..", file);
		return;
	}
	switch (get16(e + 6) & 0xFF)
	{
	case H3S_EXPRESSION_GROUP:
	case H3S_EXPRESSION_SCRIPT:
	{
		unsigned char const *name = expression_at(get32(e + 0x10));
		unsigned long argument = name ? expression_next(name) : 0xFFFFFFFFUL;
		long script = expression_script(e);

		fprintf(file, "(%s", script != NONE ? h3s.scripts[script].name : name ? expression_text(name) : "?");
		for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
		{
			fputc(' ', file);
			dump_expression(file, argument, depth + 1);
		}
		fputc(')', file);
		break;
	}
	default:
	{
		float value;
		char const *text = expression_text(e);

		/* (a number's source text is not kept: its value; HALO_H3_SCRIPT_DUMP_RAW:
		every other value's type and bits after its text) */
		if (get16(e + 4) >= H3S_TYPE_BOOLEAN && get16(e + 4) <= H3S_TYPE_LONG && (get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE &&
			literal_number(e, &value))
			fprintf(file, "%g", (double)value);
		else if (text[0])
			fputs(text, file);
		else if (literal_number(e, &value))
			fprintf(file, "%g", (double)value);
		else
			fputc('?', file);
		if (getenv("HALO_H3_SCRIPT_DUMP_RAW") && (get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE &&
			!(get16(e + 4) >= H3S_TYPE_BOOLEAN && get16(e + 4) <= H3S_TYPE_LONG))
			fprintf(file, "{%d:%08lx}", (int)get16(e + 4), get32(e + 0x10));
		break;
	}
	}
}

static void scripts_dump(struct h3_cache *cache, unsigned long scenario)
{
	static char const *const types[] = { "startup", "dormant", "continuous", "static", "command_script", "stub" };
	char const *path = getenv("HALO_H3_SCRIPT_DUMP_FILE");
	FILE *file = path ? fopen(path, "w") : NULL;
	long i;

	if (!file)
		return;
	for (i = 0; i < h3s.global_count; i++)
	{
		fprintf(file, "(global %s ", h3s.globals[i].name);
		if (h3s.globals[i].initial_known)
			fprintf(file, "%g)\n", (double)h3s.globals[i].initial);
		else
			fputs("?)\n", file);
	}
	for (i = 0; i < h3s.volume_count; i++)
		fprintf(file, "(volume %ld %s)\n", i, h3s.volumes[i].name);
	{
		/* (the character palette, 0x3A8, 0x10 an entry: each one's unit) */
		long count = 0;
		unsigned long elements = 0;

		if (h3_cache_block(cache, scenario + 0x3A8, 0x10, &count, &elements))
		{
			for (i = 0; i < count; i++)
			{
				long character = h3_cache_reference(cache, elements + 0x10 * (unsigned long)i);
				struct h3_cache_tag t;
				long unit = NONE, at = character;
				int guard = 0;

				/* (its unit, 0x14, up its parents, 4) */
				while (at != NONE && unit == NONE && guard++ < 8 && h3_cache_tag_get(cache, at, &t) && t.address)
				{
					unit = h3_cache_reference(cache, t.address + 0x14);
					at = h3_cache_reference(cache, t.address + 4);
				}
				fprintf(file, "(character %ld %s unit %s)\n", i, character != NONE ? h3_cache_tag_name(cache, character) : "none",
					unit != NONE ? h3_cache_tag_name(cache, unit) : "none");
			}
		}
		if (h3_cache_block(cache, scenario + H3S_SCNR_SQUADS, H3S_SQUAD_SIZE, &count, &elements))
		{
			for (i = 0; i < count && i < h3s.squad_count; i++)
			{
				long cell_count = 0, k;
				unsigned long cells = 0;

				fprintf(file, "(squad %ld %s group %d objective %d%s cells", i, h3s.squads[i].name, (int)h3s.squads[i].parent,
					(int)h3s.squads[i].first_objective, h3s.squads[i].vehicles ? " vehicles" : "");
				if (h3_cache_block(cache, elements + H3S_SQUAD_SIZE * (unsigned long)i + 0x30, 0x60, &cell_count, &cells))
				{
					for (k = 0; k < cell_count; k++)
					{
						unsigned long cell = cells + 0x60 * (unsigned long)k;

						fprintf(file, " [count %d character %d weapon %d vehicle %d]", (int)h3_cache_read16(cache, cell + 4),
							(int)h3_cache_read16(cache, cell + 8), (int)h3_cache_read16(cache, cell + 0xA), (int)h3_cache_read16(cache, cell + 0x12));
					}
				}
				fputs(")\n", file);
			}
		}
	}
	for (i = 0; i < h3s.script_count; i++)
	{
		unsigned char const *e = expression_at(h3s.scripts[i].root);
		unsigned long argument = 0xFFFFFFFFUL;

		fprintf(file, "(script %s %s\n", h3s.scripts[i].type >= 0 && h3s.scripts[i].type < 6 ? types[h3s.scripts[i].type] : "?", h3s.scripts[i].name);
		if (e && expression_is_group(e) && group_function(e, &argument) == _h3s_begin)
		{
			for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
			{
				fputc('\t', file);
				dump_expression(file, argument, 0);
				fputc('\n', file);
			}
		}
		else
		{
			fputc('\t', file);
			dump_expression(file, h3s.scripts[i].root, 0);
			fputc('\n', file);
		}
		fputs(")\n", file);
	}
	fclose(file);
}

static void point_resolve(real_point3d const *point, short *cluster_index, long *surface_index);
static void run_event(char const *kind, char const *format, ...);
static boolean devices_bound(long name);
static void stand_in_shield_set(long name, float value, char const *who);
static void equipment_give(short profile, boolean reset, char const *who);
static void equipment_step(long packed, boolean reset, char const *who);
static long player_slot_unit(short slot);
static void equipment_spawn_check(void);
static boolean group_initial_on(void);
static void groups_gather(struct h3_cache *cache, unsigned long scenario);
static boolean stand_in_shield_get(long name, float *value);
static boolean begin_sets(unsigned long datum);
static boolean devices_position(long name, float *value);
static boolean devices_platform_position(long name, float *value);
static void devices_flag(long name, long which, float value, char const *who);
static void vehicle_reserve_seat(unsigned long vehicle_datum, unsigned long seat_datum, struct h3s_script const *thread);
static boolean dropship_aboard_is(long vehicle);

/* the units whose vitality the scripts pinned (ai_cannot_die,
object_cannot_die): hurt to nothing, never killed - the damage code asks
h3_campaign_object_pinned through h2_ai_object_cannot_die. Kept with each
checkpoint; emptied with the level */
enum { H3S_MAXIMUM_PINNED = 96 };
static struct { long objects[H3S_MAXIMUM_PINNED]; short count; unsigned char squads[H3S_MAXIMUM_SQUADS]; short squad_count; } h3s_pinned, h3s_pinned_saved;

static void pinned_set(long object_index, boolean on)
{
	short i;

	for (i = 0; i < h3s_pinned.count && h3s_pinned.objects[i] != object_index; i++)
		;
	/* (full: the units gone since - deleted, or their datum reused - let go first) */
	if (on && i == h3s_pinned.count && h3s_pinned.count == H3S_MAXIMUM_PINNED)
	{
		short kept = 0, k;

		for (k = 0; k < h3s_pinned.count; k++)
		{
			if (object_try_and_get(h3s_pinned.objects[k]))
				h3s_pinned.objects[kept++] = h3s_pinned.objects[k];
		}
		h3s_pinned.count = kept;
		i = kept;
	}
	if (on && i == h3s_pinned.count && h3s_pinned.count < H3S_MAXIMUM_PINNED)
		h3s_pinned.objects[h3s_pinned.count++] = object_index;
	else if (!on && i < h3s_pinned.count)
		h3s_pinned.objects[i] = h3s_pinned.objects[--h3s_pinned.count];
}

boolean h3_campaign_object_pinned(long object_index)
{
	struct unit_datum *unit;
	struct actor_datum *actor;
	short i;
	long squad, encounter;

	for (i = 0; i < h3s_pinned.count; i++)
	{
		if (h3s_pinned.objects[i] == object_index)
			return TRUE;
	}
	/* (an AI value's squads pinned: their actors' units, those placed since too - this engine places a squad whose
	BSP has not come in when it does, later than the original) */
	if (!h3s_pinned.squad_count || !(unit = (struct unit_datum *)object_try_and_get(object_index)) ||
		!TEST_FLAG(_object_mask_unit, unit->object.type) || unit->unit.actor_index == NONE ||
		!(actor = (struct actor_datum *)actor_try_and_get(unit->unit.actor_index)) || actor->meta.encounter_index == NONE)
	{
		return FALSE;
	}
	encounter = (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index);
	for (squad = 0; squad < h3s.squad_count && squad < H3S_MAXIMUM_SQUADS; squad++)
	{
		if (h3s_pinned.squads[squad] && h3s.squads[squad].encounter == encounter)
			return TRUE;
	}
	return FALSE;
}

static long damage_targets(unsigned long datum, long *objects, long maximum, unsigned long *ai_value);

/* whether ai_cannot_die, object_cannot_die and object_can(not)_take_damage are walked (HALO_H3_CANNOT_DIE=0: not) */
static boolean cannot_die_walked(void)
{
	return !(HALO_ENV_TICK("HALO_H3_CANNOT_DIE") && !atoi(HALO_ENV_TICK("HALO_H3_CANNOT_DIE")));
}
static void dropship_board_update(void);
static void giants_checkpoint(boolean restore);
static boolean giants_standing(void);
static long giant_of_name(long name);
static boolean giant_node_frame(long object, char const *node, real_matrix4x3 *frame);
static boolean expression_is_other_player(unsigned char const *e, int depth);
static boolean vehicle_seat_is(struct unit_seat const *seat, char const *h3_label);
static float devices_power(long name);
static void devices_checkpoint(boolean restore);
struct collision_result;
static boolean floor_probe(real_point3d const *point, float depth, boolean objects, boolean seams, struct collision_result *hit);
boolean h3_campaign_point_killed(real_point3d const *point);
static void devices_control_set(long name, float value);
static boolean devices_automatic_position(long name, float *value);

/* ---------- private code: objectives' places (migration)

Halo 3 moves a squad by its objective: the scripts' ai_set_objective puts
it under another objective, whose tasks' areas are where it fights. Here a
squad is this engine's encounter with firing positions of its own (made
near its starting locations, h3_characters.c); when the scripts put it
under another objective its encounter's firing positions are written again
from that objective's areas' (as many as it has, the nearest to the
objective's middle first), so its actors move there. Read from the
scenario (MCC's layout, Assembly's Halo3MCC scnr plugin names the fields:
AI Objectives 0x6D8, their Tasks and the tasks' Areas, Zones 0x390 and
their Firing Positions' area index). HALO_H3_MIGRATE=0: none (as before) */

/* (the objectives' task trees read whole - h3_ai_round1.c) */
void h3_ai1_objectives_load(struct h3_cache *cache, unsigned long scenario);
/* (the squads' starting locations' command scripts - h3_ai_round2.c) */
void h3_ai2_load(struct h3_cache *cache, unsigned long scenario);

static void objective_places_gather(struct h3_cache *cache, unsigned long scenario)
{
	long objective_count = 0, zone_count = 0, o, t, a, f;
	unsigned long objectives = 0, zones = 0;

	/* (ODST: in Firefight alone, by its own layout - h3_ai_round1.c's h3_ai1_objectives_load names the offsets) */
	boolean odst = h3s_odst && h3_survival_asked();
	unsigned long objective_size = odst ? 0x24UL : (unsigned long)H3S_OBJECTIVE_SIZE, task_size = odst ? 0xE8UL : (unsigned long)H3S_TASK_SIZE;
	unsigned long zone_size = odst ? 0x3CUL : (unsigned long)H3S_ZONE_SIZE;

	if ((h3s_odst && !odst) || (getenv("HALO_H3_MIGRATE") && !atoi(getenv("HALO_H3_MIGRATE"))))
		return;
	if (!h3_cache_block(cache, scenario + (odst ? 0x718UL : (unsigned long)H3S_SCNR_OBJECTIVES), objective_size, &objective_count, &objectives) || objective_count < 1 ||
		!h3_cache_block(cache, scenario + (odst ? 0x3C4UL : (unsigned long)H3S_SCNR_ZONES), zone_size, &zone_count, &zones) || zone_count < 1 ||
		!(h3s.places = malloc(sizeof(*h3s.places) * H3S_MAXIMUM_PLACES)))
	{
		return;
	}
	for (o = 0; o < objective_count && o < H3S_MAXIMUM_OBJECTIVES; o++)
	{
		unsigned long objective = objectives + objective_size * (unsigned long)o, tasks = 0;
		long task_count = 0;

		h3s.objective_places[o].first = h3s.place_count;
		snprintf(h3s.objective_names[o], sizeof(h3s.objective_names[o]), "%s", h3_cache_string(cache, h3_cache_read32(cache, objective)));
		if (!h3_cache_block(cache, objective + (odst ? 0x18UL : 8UL), task_size, &task_count, &tasks))
			continue;
		for (t = 0; t < task_count; t++)
		{
			unsigned long areas = 0;
			long area_count = 0;

			if (!h3_cache_block(cache, tasks + task_size * (unsigned long)t + (odst ? 0xD0UL : 0xB4UL), H3S_TASK_AREA_SIZE, &area_count, &areas))
				continue;
			for (a = 0; a < area_count; a++)
			{
				short zone = h3_cache_read16(cache, areas + H3S_TASK_AREA_SIZE * (unsigned long)a + 6);
				short area = h3_cache_read16(cache, areas + H3S_TASK_AREA_SIZE * (unsigned long)a + 8);
				unsigned long positions = 0;
				long position_count = 0;

				if (zone < 0 || zone >= zone_count || area < 0 ||
					!h3_cache_block(cache, zones + zone_size * (unsigned long)zone + (odst ? 0x24UL : 0x28UL), H3S_FIRING_POSITION_SIZE, &position_count, &positions))
				{
					continue;
				}
				for (f = 0; f < position_count && h3s.place_count < H3S_MAXIMUM_PLACES; f++)
				{
					unsigned long position = positions + H3S_FIRING_POSITION_SIZE * (unsigned long)f;

					if (h3_cache_read16(cache, position + 0x14) == area && h3_cache_read(cache, position, 12, h3s.places[h3s.place_count]))
						h3s.place_count++;
				}
			}
		}
		h3s.objective_places[o].count = h3s.place_count - h3s.objective_places[o].first;
	}
	if (h3s.log)
		platform_log("h3 campaign: %ld objectives' places read: %ld firing positions", objective_count, h3s.place_count);
}

/* a squad put under another objective: its encounter's firing positions
written again from the objective's places in this BSP */
static void squad_migrate(long squad, short objective, char const *who)
{
	struct h3s_squad *q = &h3s.squads[squad];
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *encounter;
	long first, count, k, written = 0, i;
	float centre[3] = { 0.0f, 0.0f, 0.0f };

	if (!h3s.places || objective < 0 || objective >= H3S_MAXIMUM_OBJECTIVES || !q->placed || q->encounter == NONE || !scenario ||
		q->encounter >= scenario->ai_encounters.count)
	{
		return;
	}
	/* (a squad's firing positions are its tasks' areas', written by h3_ai_round1.c) */
	{
		boolean h3_ai1_writes_positions(void);

		if (h3_ai1_writes_positions())
			return;
	}
	first = h3s.objective_places[objective].first;
	count = h3s.objective_places[objective].count;
	encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, q->encounter, struct encounter_definition);
	if (count < 1 || encounter->firing_positions.count < 1)
		return;
	/* (the places on this BSP's ground; spread over them: every n-th) */
	{
		long room = encounter->firing_positions.count, on_ground = 0, step;

		for (i = 0; i < count; i++)
		{
			struct location where;
			real_point3d p;

			p.x = h3s.places[first + i][0], p.y = h3s.places[first + i][1], p.z = h3s.places[first + i][2] + 0.3f;
			scenario_location_from_point(&where, &p);
			on_ground += where.cluster_index != NONE;
		}
		if (on_ground < 1)
		{
			if (!q->migrate_pending)
				run_event("migrate", "%s to %s (%s): none of its %ld places in this BSP (tried again as another comes in)", q->name,
					h3s.objective_names[objective], who, count);
			q->migrate_pending = TRUE;
			return;
		}
		step = on_ground > room ? on_ground / room : 1;
		for (i = 0, k = 0; i < count && written < room; i++)
		{
			struct location where;
			real_point3d p;
			struct firing_position_definition *fp;

			p.x = h3s.places[first + i][0], p.y = h3s.places[first + i][1], p.z = h3s.places[first + i][2] + 0.3f;
			scenario_location_from_point(&where, &p);
			if (where.cluster_index == NONE || (k++ % step) != 0)
				continue;
			fp = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, written, struct firing_position_definition);
			fp->position.x = h3s.places[first + i][0];
			fp->position.y = h3s.places[first + i][1];
			fp->position.z = h3s.places[first + i][2];
			point_resolve(&fp->position, &fp->cluster_index, &fp->surface_index);
			centre[0] += fp->position.x, centre[1] += fp->position.y, centre[2] += fp->position.z;
			written++;
		}
		/* (the rest: the first ones again) */
		for (i = written; i < room && written > 0; i++)
		{
			struct firing_position_definition *to = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, i, struct firing_position_definition);

			*to = *TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, i % written, struct firing_position_definition);
		}
	}
	if (written < 1)
		return;
	q->migrate_pending = FALSE;
	h3s.migrations++;
	run_event("migrate", "%s to %s (%s): %ld firing positions about %.1f %.1f %.1f", q->name, h3s.objective_names[objective], who, written,
		centre[0] / written, centre[1] / written, centre[2] / written);
	if (h3s.log)
		platform_log("h3 campaign: %s migrates to %s (%s): %ld of its %ld places, about %.1f %.1f %.1f", q->name, h3s.objective_names[objective], who,
			written, count, centre[0] / written, centre[1] / written, centre[2] / written);
}

/* ---------- private code: the to-do list of a mission's script functions

Every function the mission's scripts call (its groups' first child's text),
counted and sorted into what this walker does with it:
- "walked": its own case here (h3s_names);
- "presentation": cinematics, sound, music, camera, fades, the HUD, prints,
  data mining - nothing a squad or a wait depends on, skipped on purpose;
- "AI order": command scripts (cs_), vignettes (vs_) and the ai_ calls not
  walked - this engine's actors fight on their own;
- "missing": everything else - the list to work through (objects, devices,
  vehicles, players' state...).
The log has the counts and the missing ones most called; HALO_H3_HS_TODO=path
(or 1: h3_hs_todo_<mission>.txt) writes the whole list. */

enum { H3S_TODO_MAXIMUM = 1200 };

static char const *todo_kind(char const *name, short function)
{
	static char const *const presentation[] = { "print", "sound_", "music", "cinematic_", "camera_", "fade_", "chud_", "hud_",
		"render_", "data_mine_", "player_control_", "objectives_", "campaign_metagame_", "ai_dialogue_enable", "ai_play_line",
		"game_award_", "object_set_function_variable", "effect_", "interpolator_", "texture_camera_", "soft_ceiling_", "unit_lower_weapon",
		"unit_raise_weapon", "object_hide", "biped_force_ground_fitting", "player0_set_pitch", "player1_set_pitch", "game_save_cinematic_skip",
		"game_saving", "game_reverted", "predict", "pvs_", "sleep_random", "player_action_test_", "cls", "debug_", "screen_effect_",
		"player_effect_", "fog_", "weather_", "time_code_", "cortana_", "rasterizer_", "physics_set_", "game_can_use_flashlights",
		"player_enable_input", "player_disable_movement", "player_camera_control", "player_set_profile", "bink_", "hud_", "chapter_", "unit_set_emotion",
		"object_set_shadowless", "ai_set_active_camo", "set_global_sound_environment", "add_recycling_volume", "garbage_collect", "objects_attach",
		"objects_detach", "object_set_scale", "unit_set_actively_controlled", "object_set_velocity", "lightmap_", "object_set_permutation",
		"object_set_region_state", "unit_set_current_vitality", "object_cinematic_", "flock_", "survival_", "bring_", "object_uses_cinematic_lighting",
		"game_insertion_point_unlock", "game_insertion_point_lock", "insertion_", "zone_set_trigger_volume_enable", "radio", "whisper", NULL };
	int k;

	if (function != _h3s_unknown || !strcmp(name, "players") || !strcmp(name, "unit") || !strcmp(name, "list_get"))
		return "walked";
	for (k = 0; presentation[k]; k++)
	{
		if (!strncmp(name, presentation[k], strlen(presentation[k])))
			return "presentation";
	}
	if (!strncmp(name, "cs_", 3) || !strncmp(name, "vs_", 3) || !strncmp(name, "ai_", 3))
		return "AI order";
	return "missing";
}

static void functions_inventory(void)
{
	struct todo { char name[48]; long count; short function; } *list = calloc(H3S_TODO_MAXIMUM, sizeof(struct todo));
	long count = 0, i, k, calls[4] = { 0, 0, 0, 0 }, kinds[4] = { 0, 0, 0, 0 };
	static char const *const kind_names[4] = { "walked", "presentation", "AI order", "missing" };
	char line[700];
	long length = 0;
	char const *setting = getenv("HALO_H3_HS_TODO");
	FILE *file = NULL;

	if (!list)
		return;
	for (i = 0; i < h3s.expression_count; i++)
	{
		unsigned char const *e = h3s.expressions + H3S_EXPRESSION_SIZE * i;
		unsigned char const *name;
		unsigned long argument;
		char const *text;

		if (get16(e) == 0 || !expression_is_group(e) || !(name = expression_at(get32(e + 0x10))))
			continue;
		text = expression_text(name);
		if (!text[0])
			continue;
		for (k = 0; k < count && strcmp(list[k].name, text); k++)
			;
		if (k == count)
		{
			if (count >= H3S_TODO_MAXIMUM)
				continue;
			snprintf(list[k].name, sizeof(list[k].name), "%s", text);
			list[k].function = group_function(e, &argument);
			count++;
		}
		list[k].count++;
	}
	/* (most called first) */
	for (i = 1; i < count; i++)
	{
		struct todo t = list[i];

		for (k = i; k > 0 && list[k - 1].count < t.count; k--)
			list[k] = list[k - 1];
		list[k] = t;
	}
	if (setting && setting[0])
	{
		char path[160];

		if (!strcmp(setting, "1"))
			snprintf(path, sizeof(path), "h3_hs_todo_%s.txt", h3s.map);
		else
			snprintf(path, sizeof(path), "%s", setting);
		file = fopen(path, "w");
	}
	for (i = 0; i < count; i++)
	{
		char const *kind = todo_kind(list[i].name, list[i].function);

		for (k = 0; k < 4 && strcmp(kind, kind_names[k]); k++)
			;
		calls[k] += list[i].count;
		kinds[k]++;
		if (file)
			fprintf(file, "%-14s %5ld  %s\n", kind, list[i].count, list[i].name);
		if (k == 3 && length < 560)
			length += snprintf(line + length, sizeof(line) - (size_t)length, " %s:%ld", list[i].name, list[i].count);
	}
	if (file)
		fclose(file);
	platform_log("h3 campaign: %s's script functions: %ld; walked %ld (%ld calls), presentation %ld (%ld), AI orders %ld (%ld), missing %ld (%ld)",
		h3s.map, count, kinds[0], calls[0], kinds[1], calls[1], kinds[2], calls[2], kinds[3], calls[3]);
	platform_log("h3 campaign: %s's missing script functions, most called first:%s", h3s.map, line);
	free(list);
}

/* (HALO_H3_WAIT_AUDIT=1) every sleep_until in the mission's
scripts whose condition holds something this walker has no answer for (a
function not walked, a global no script sets, an engine global): in play
such a wait passes at once (it may skip what it waits for), under a
harness it stands until forced - the "unimplemented script function
or value" class, counted by the first unknown thing in each ("h3 wait
audit: ..") */
static char const *unknown_name(unsigned long datum, int depth);
static boolean evaluate(unsigned long datum, float *value, int depth);
struct h3s_script;
static boolean run_thread_counts(struct h3s_script const *t);
struct wait_audit_entry { char name[48]; long count; char example[40]; };

static void wait_audit_walk(unsigned long datum, char const *script, int depth, long *waits, long *unknown,
	struct wait_audit_entry *list, long *count)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	unsigned char const *head;

	if (!e || depth > 40 || !expression_is_group(e))
		return;
	group_function(e, &argument);
	head = expression_at(get32(e + 0x10));
	if (head && !strcmp(expression_text(head), "sleep_until") && expression_at(argument))
	{
		float ignored;
		char const *what = evaluate(argument, &ignored, 0) ? NULL : unknown_name(argument, 0);

		(*waits)++;
		/* (evaluated now, as the mission starts: known - the walker answers it, whatever its value -, else the first
		thing in it not known; one unknown only for its own children's names - unit_in_vehicle's (unit (player0)) -
		counts as "a value") */
		if (!what && !evaluate(argument, &ignored, 0))
			what = "a value";
		if (what)
		{
			long k;

			(*unknown)++;
			for (k = 0; k < *count && strcmp(list[k].name, what); k++)
				;
			if (k == *count && *count < 400)
			{
				snprintf(list[k].name, sizeof(list[k].name), "%s", what);
				snprintf(list[k].example, sizeof(list[k].example), "%s", script);
				(*count)++;
			}
			if (k < *count)
				list[k].count++;
		}
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
		wait_audit_walk(argument, script, depth + 1, waits, unknown, list, count);
}

static void wait_audit(void)
{
	struct wait_audit_entry *list;
	long i, count = 0, waits = 0, unknown = 0, length = 0;
	char line[900];

	if (!HALO_ENV_TICK("HALO_H3_WAIT_AUDIT") || !atoi(HALO_ENV_TICK("HALO_H3_WAIT_AUDIT")) || !(list = calloc(400, sizeof(*list))))
		return;
	/* (globals as the mission starts: those of a plain initial value known) */
	for (i = 0; i < h3s.global_count; i++)
		h3s.globals[i].known = h3s.globals[i].initial_known;
	for (i = 0; i < h3s.script_count; i++)
	{
		unsigned char const *root = expression_at(h3s.scripts[i].root);
		unsigned long body;

		/* (the script's body: its statements after its name; a static script with parameters - 050's shut_door_forever
		(door) - is left out: its waits are known only as it is called) */
		if (!root || h3s.scripts[i].parameter_count > 0)
			continue;
		/* (the encounters' own threads, as the harnesses count them: not music, dialogue, nav points, housekeeping) */
		if (!run_thread_counts(&h3s.scripts[i]))
			continue;
		if (expression_is_group(root))
		{
			group_function(root, &body);
			for (; body != 0xFFFFFFFFUL && expression_at(body); body = expression_next(expression_at(body)))
				wait_audit_walk(body, h3s.scripts[i].name, 0, &waits, &unknown, list, &count);
		}
		wait_audit_walk(h3s.scripts[i].root, h3s.scripts[i].name, 0, &waits, &unknown, list, &count);
	}
	for (i = 1; i < count; i++)
	{
		struct wait_audit_entry t = list[i];
		long k;

		for (k = i; k > 0 && list[k - 1].count < t.count; k--)
			list[k] = list[k - 1];
		list[k] = t;
	}
	platform_log("h3 wait audit: %s: %ld sleep_until in the encounters' threads (music, dialogue, nav points, housekeeping left out; a script's root counted twice where it is its body), %ld with something not known here, %ld kinds",
		h3s.map, waits, unknown, count);
	for (i = 0; i < count; i++)
	{
		length += snprintf(line + length, sizeof(line) - (size_t)length, " %s:%ld(%s)", list[i].name, list[i].count, list[i].example);
		if (length > 700 || i == count - 1)
		{
			platform_log("h3 wait audit: %s:%s", h3s.map, line);
			length = 0;
		}
	}
	free(list);
}

/* ---------- private code: the squads an AI value names */

/* (Firefight) the wave placed last: the group it was placed for (ai_place_wave's second argument: NONE none yet), and which squads
it was placed as */
static long h3s_wave_group = NONE;
static unsigned char *h3s_wave_member;

static boolean squad_in_group(long squad, long group)
{
	short at = h3s.squads[squad].parent;
	int guard = 0;

	while (at >= 0 && at < h3s.group_count && guard++ < 64)
	{
		if (at == group)
			return TRUE;
		at = h3s.group_parent[at];
	}
	return FALSE;
}

/* whether squad is one the AI value names */
static boolean ai_value_names(unsigned long value, long squad)
{
	switch (value >> 29)
	{
	case 1:
		return (long)(value & 0xFFFF) == squad;
	case 2:
		/* (Firefight: the squads a wave was placed as count under the group it was placed for) */
		return squad_in_group(squad, (long)(value & 0xFFFF)) || (h3s_wave_group != NONE && h3s_wave_group == (long)(value & 0xFFFF) &&
			h3s_wave_member && h3s_wave_member[squad]);
	case 4:
		return (long)((value >> 16) & 0x1FFF) == squad;
	case 5:
		/* (an objective's task - the objective below, the task in bits 16..28:
		the squads under that objective; HALO_H3_TASK_COUNT=0: as before, a
		squad's starting location) */
		if (HALO_ENV_TICK("HALO_H3_TASK_COUNT") && !atoi(HALO_ENV_TICK("HALO_H3_TASK_COUNT")))
			return (long)((value >> 16) & 0x1FFF) == squad;
		return h3s.squads[squad].objective != NONE && (long)(value & 0xFFFF) == (long)h3s.squads[squad].objective;
	default:
		return FALSE;
	}
}

static long objective_by_name(char const *name)
{
	long i;

	for (i = 0; i < H3S_MAXIMUM_OBJECTIVES; i++)
	{
		if (h3s.objective_names[i][0] && !strcmp(h3s.objective_names[i], name))
			return i;
	}
	return NONE;
}

static long squad_living(long squad)
{
	struct h3s_squad const *s = &h3s.squads[squad];

	return s->placed && s->encounter != NONE ? (long)ai_scripting_living_count((long)s->encounter) : 0;
}

/* whether a vehicles' squad is counted by its actors (HALO_H3_TASK_COUNT_CREWS, read once) */
static boolean crews_counted(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_TASK_COUNT_CREWS") && !atoi(getenv("HALO_H3_TASK_COUNT_CREWS")));
	return on != 0;
}

/* a vehicles' squad's count, the one every AI count and the play log's forced-wait line use */
static long vehicles_squad_count(long squad)
{
	return crews_counted() ? vehicles_crewed(squad) : vehicles_living(squad);
}

/* ---------- private code: an encounter made ready

(as h2_ai.c's encounter_prepare) its starting locations' and firing
positions' clusters and the walkable surfaces under them the loaded BSP's:
the level's make leaves them unresolved, and an actor moves only between
positions that have a surface */

static void point_resolve(real_point3d const *point, short *cluster_index, long *surface_index)
{
	struct location location;
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -1.5f };
	int pass;

	start.z += 0.5f;
	scenario_location_from_point(&location, point);
	*cluster_index = location.cluster_index;
	*surface_index = NONE;
	for (pass = 0; pass < 2; pass++)
	{
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &start, &down,
			NONE, &collision))
		{
			*surface_index = collision.surface_index;
			if (*cluster_index == NONE)
				*cluster_index = collision.location.cluster_index;
			return;
		}
		/* (a point on instanced geometry - an object here: the structure's floor under it) */
		down.k = -4.0f;
	}
	/* (no surface of the level's under it: the navigation's added floor there, an instanced floor's) */
	{
		long h3_nav_actor_ground_surface(real_point3d const *origin, real_point3d *point);
		real_point3d ground;

		*surface_index = h3_nav_actor_ground_surface(point, &ground);
	}
}

static void encounter_prepare(short encounter_index)
{
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *encounter;
	long k, unresolved = 0;
	short q;

	if (!scenario || encounter_index < 0 || encounter_index >= scenario->ai_encounters.count)
		return;
	encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter_index, struct encounter_definition);
	encounter->runtime_structure_bsp_reference_index = global_structure_bsp_index;
	encounter->manual_structure_bsp_reference_index = global_structure_bsp_index;
	for (k = 0; k < encounter->firing_positions.count; k++)
	{
		struct firing_position_definition *f = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, k, struct firing_position_definition);

		point_resolve(&f->position, &f->cluster_index, &f->surface_index);
		unresolved += f->cluster_index == NONE || f->surface_index == NONE;
	}
	for (q = 0; q < encounter->squads.count; q++)
	{
		struct squad_definition *squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, q, struct squad_definition);

		for (k = 0; k < squad->starting_locations.count; k++)
		{
			struct actor_starting_location *l = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, k, struct actor_starting_location);
			long surface;

			point_resolve(&l->position, &l->cluster_index, &surface);
			/* (Firefight: ODST's squads stand in rows behind one formation place (h3_characters.c), and a survival squad's place is
			a walkway a little over two units wide: a row's outer places are off it, over nothing. One with no ground under it
			stands on the nearest free spot about the squad's first place that has ground at its height) */
			if (h3s_odst && h3_survival_state()->on && k > 0 && (l->cluster_index == NONE || surface == NONE))
			{
				struct actor_starting_location const *first = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, 0, struct actor_starting_location);
				long ring, step, other;
				boolean found = FALSE;

				for (ring = 1; ring <= 6 && !found; ring++)
				{
					for (step = 0; step < 8 && !found; step++)
					{
						real_point3d spot = first->position;
						float angle = 0.7853982f * (float)step + 0.39f * (float)(ring & 1), radius = 0.7f * (float)ring;
						short cluster;
						long ground;

						spot.x += radius * cosf(angle);
						spot.y += radius * sinf(angle);
						point_resolve(&spot, &cluster, &ground);
						if (cluster == NONE || ground == NONE)
							continue;
						for (other = 0; other < squad->starting_locations.count; other++)
						{
							struct actor_starting_location const *o = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, other, struct actor_starting_location);

							if (other != k && (o->position.x - spot.x) * (o->position.x - spot.x) + (o->position.y - spot.y) * (o->position.y - spot.y) < 0.6f * 0.6f)
								break;
						}
						if (other < squad->starting_locations.count)
							continue;
						l->position = spot;
						l->cluster_index = cluster;
						found = TRUE;
					}
				}
				if (!found)
					l->position = first->position, l->cluster_index = first->cluster_index;
			}
		}
	}
	if (h3s.log)
		platform_log("h3 campaign: %s: %ld firing positions, %ld of them not on this BSP's ground", encounter->name,
			(long)encounter->firing_positions.count, unresolved);
}

/* ---------- private code: values */

/* a trigger volume attached to a named object - Halo 3's at +4 (the object name) and +8 (its node): 040's
vol_scarab and vol_scarab_top on the Scarab's hull, which scarab_saves and the Scarab fight wait for -: its corner and axes
are in that node's frame and move with it. Before, they were read as the world's: boxes about 0 0 0 by the crane, which the
walker was assisted into again and again on 040. The node's matrix of the object made now (NULL: none made - then
the volume holds nothing, as an attached volume with no object). HALO_H3_ATTACHED_VOLUMES=0: the world's, as before */
static long volume_attached_object(short name);

static boolean object_there(long name);
static boolean volume_attached(long volume, real_matrix4x3 const **frame)
{
	static int on = -1;
	static void const *scenario_seen;
	static short node_of[H3S_MAXIMUM_VOLUMES];
	struct h3s_volume const *v = &h3s.volumes[volume];
	long object;

	*frame = NULL;
	if (on < 0)
		on = !(getenv("HALO_H3_ATTACHED_VOLUMES") && !atoi(getenv("HALO_H3_ATTACHED_VOLUMES")));
	if (!on || v->object < 0 || volume >= H3S_MAXIMUM_VOLUMES)
		return FALSE;
	if (scenario_seen != global_scenario_get())
	{
		long k;

		scenario_seen = global_scenario_get();
		for (k = 0; k < H3S_MAXIMUM_VOLUMES; k++)
			node_of[k] = -2;
	}
	object = volume_attached_object(v->object);
	/* (a volume on a crate, scenery, a biped or a sound scenery the level places - 110's vol_pylon_01..04 on
	the crates pylon_0Nx, node constraint_core -: no made object of it is known here, so the frame is its placement's (its
	place and turn) while the scripts have it there; the node is taken as its root - a STAND-IN until the props are tied to
	their names) */
	if ((object == NONE || !object_try_and_get(object)) && v->object < h3s.object_count && h3s.objects[v->object].has_position &&
		(h3s.objects[v->object].type == 0 || h3s.objects[v->object].type == 6 || h3s.objects[v->object].type == 9 ||
		h3s.objects[v->object].type == 10 || h3s.objects[v->object].type == 13) && object_there(v->object) &&
		!(HALO_ENV_TICK("HALO_H3_ATTACHED_PLACEMENT") && !atoi(HALO_ENV_TICK("HALO_H3_ATTACHED_PLACEMENT"))))
	{
		static real_matrix4x3 placed[H3S_MAXIMUM_VOLUMES];
		struct h3s_object const *o = &h3s.objects[v->object];
		real_matrix4x3 *m = &placed[volume];
		float cy = cosf(o->facing), sy = sinf(o->facing), cp = cosf(o->pitch), sp = sinf(o->pitch), cr = cosf(o->roll), sr = sinf(o->roll);
		real_vector3d l0, u0;

		memset(m, 0, sizeof(*m));
		m->scale = 1.0f;
		m->forward.i = cy * cp, m->forward.j = sy * cp, m->forward.k = sp;
		l0.i = -sy, l0.j = cy, l0.k = 0.0f;
		u0.i = -cy * sp, u0.j = -sy * sp, u0.k = cp;
		m->left.i = l0.i * cr + u0.i * sr, m->left.j = l0.j * cr + u0.j * sr, m->left.k = l0.k * cr + u0.k * sr;
		m->up.i = u0.i * cr - l0.i * sr, m->up.j = u0.j * cr - l0.j * sr, m->up.k = u0.k * cr - l0.k * sr;
		m->position.x = o->position[0], m->position.y = o->position[1], m->position.z = o->position[2];
		if (node_of[volume] != -4)
		{
			node_of[volume] = -4;
			run_event("volume", "%s is attached to %s (kind %d): its placement's frame at %.1f %.1f %.1f (no made object of it known; node %s taken as "
				"its root - a stand-in)", v->name, o->name, (int)o->type, o->position[0], o->position[1], o->position[2], v->node);
		}
		*frame = m;
		return TRUE;
	}
	if (object == NONE || !object_try_and_get(object))
	{
		/* (said once a level: an attached volume whose object is not made here holds nothing) */
		if (node_of[volume] == -2)
		{
			node_of[volume] = -3;
			run_event("volume", "%s is attached to %s (kind %d), which is not made here (now): it holds nothing", v->name,
				h3s.objects && v->object < h3s.object_count ? h3s.objects[v->object].name : "?", h3s.objects && v->object < h3s.object_count ?
				(int)h3s.objects[v->object].type : -1);
		}
		return TRUE;
	}
	if (node_of[volume] < 0)
	{
		struct object_definition *definition = object_definition_get(object_get(object)->definition_index);
		struct model *model = definition->object.model.index != NONE ? model_definition_get(definition->object.model.index) : NULL;
		short n;
		boolean found = FALSE;

		node_of[volume] = 0;
		for (n = 0; model && v->node[0] && n < model->nodes.count; n++)
			if (!_stricmp(TAG_BLOCK_GET_ELEMENT(&model->nodes, n, struct model_node)->name, v->node))
				node_of[volume] = n, found = TRUE;
		/* (a node name not found: its index (+6) when the model has it, said so) */
		if (!found && model && v->node_index >= 0 && v->node_index < model->nodes.count)
			node_of[volume] = v->node_index;
		run_event("volume", "%s is attached to %s's node %s (%d%s)", v->name, h3s.objects && v->object < h3s.object_count ? h3s.objects[v->object].name : "?",
			v->node, (int)node_of[volume], found || !v->node[0] ? "" : v->node_index >= 0 && model && v->node_index < model->nodes.count ?
			", the name not found: its index" : ", the name not found: the root");
	}
	/* (a giant's node: its frame at rest in the model, as the giant stands now - giant_node_frame) */
	{
		static real_matrix4x3 giant_frames[H3S_MAXIMUM_VOLUMES];

		if (giant_node_frame(object, v->node, &giant_frames[volume]))
		{
			*frame = &giant_frames[volume];
			return TRUE;
		}
	}
	*frame = object_get_node_matrix(object, node_of[volume]);
	return TRUE;
}

static boolean volume_holds(long volume, real_point3d const *point)
{
	struct h3s_volume const *v;
	float d[3], along;
	int k;
	real_matrix4x3 const *frame;
	real_point3d local;

	if (volume < 0 || volume >= h3s.volume_count)
		return FALSE;
	v = &h3s.volumes[volume];
	if (volume_attached(volume, &frame))
	{
		if (!frame)
			return FALSE;
		matrix4x3_inverse_transform_point(frame, point, &local);
		point = &local;
	}
	d[0] = point->x - v->corner[0];
	d[1] = point->y - v->corner[1];
	d[2] = point->z - v->corner[2];
	for (k = 0; k < 3; k++)
	{
		float const *axis = k == 0 ? v->forward : k == 1 ? v->left : v->up;

		along = d[0] * axis[0] + d[1] * axis[1] + d[2] * axis[2];
		if (along < 0.0f || along > v->extents[k])
			return FALSE;
	}
	return TRUE;
}

static boolean player_position(real_point3d *point)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;

	if (unit == NONE || !object_try_and_get(unit))
		return FALSE;
	object_get_origin(unit, point);
	return TRUE;
}

/* the unit of the player the scripts call player<slot>: the first local
player's for 0 (as player_position), co-op's for the rest (h3_coop.c) */
static long player_slot_unit(short slot)
{
	long player, unit;

	if (slot > 0)
		return h3_coop_player_unit(slot);
	player = local_player_get_player_index(0);
	unit = player != NONE ? player_get(player)->unit_index : NONE;
	return unit != NONE && object_try_and_get(unit) ? unit : NONE;
}

/* whether the player is in a trigger volume: his origin (the
feet) or his middle (the bounding sphere's centre, as Halo 3 tests an
object) - 020's cave_a_start_trig starts a little over the floor, and the
player stood in its middle with his feet under it: before, his origin
alone, and the mission waited. HALO_H3_VOLUME_FEET=1: the origin alone */
static boolean unit_in_volume(long unit, long volume);

static boolean player_in_volume(long volume)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;

	return unit_in_volume(unit, volume);
}

/* (co-op) the players in a trigger volume: any of them - volume_test_players
-, or all those alive - volume_test_players_all; alone, the player's
(player_in_volume) */
static boolean players_in_volume(long volume, boolean all)
{
	short slot, alive = 0;

	if (!h3_coop_active())
		return player_in_volume(volume);
	for (slot = 0; slot < H3_COOP_MAXIMUM_PLAYERS; slot++)
	{
		long unit = player_slot_unit(slot);

		if (unit == NONE || TEST_FLAG(object_get(unit)->object.damage_flags, _object_dead_bit))
			continue;
		alive++;
		if (unit_in_volume(unit, volume))
		{
			if (!all)
				return TRUE;
		}
		else if (all)
			return FALSE;
	}
	return all && alive > 0;
}

static boolean unit_in_volume(long unit, long volume)
{
	real_point3d point;

	if (unit == NONE || !object_try_and_get(unit))
		return FALSE;
	object_get_origin(unit, &point);
	if (volume_holds(volume, &point))
		return TRUE;
	if (HALO_ENV_TICK("HALO_H3_VOLUME_FEET") && atoi(HALO_ENV_TICK("HALO_H3_VOLUME_FEET")))
		return FALSE;
	return volume_holds(volume, &object_get(object_get(unit)->object.parent_object_index != NONE ? object_get(unit)->object.parent_object_index : unit)->object.bounding_sphere_center) ||
		volume_holds(volume, &object_get(unit)->object.bounding_sphere_center);
}

/* an expression's value: FALSE if it is not known here */

/* ---------- Halo 3's cinematics

A mission's cutscenes are its scenario's cinematics (scnr 0x708 in MCC's
maps: the kit's 0x6F0 and the 0x18 MCC adds before it), each a 'cine' tag
naming its scenes ('cisc', 0x7C: references) and, per scene, the shots it
plays (0x04: a long's flags each). A scene has its anchor (0x04: a cutscene
flag's name - scnr 0x428, 0x1C each in MCC's maps: name, position, facing), its objects
and its shots (0x48, 0xA4 each): a shot's frames (0x94 its count, 0x98 the
block: 0x44 each - camera position, forward, up in the anchor's space, the
horizontal field of view in radians) and its dialogue (0x38, 0x24 each: the
sound, its frame, the subtitle's string id). The mission's script calls the
cinematic by its name (the 'cine' tag's string id at 0x24: 070la_waypoint_
arrival, 010la_jungle_intro_01) where its cinematic_skip_start answers yes.
Played here: the camera along every shot's frames, a frame a tick (Halo 3's
30 a second), the letterbox and the HUD hidden (cinematic_start), the
subtitles as each line's frame comes, skip (the accept button or START, as
the engine's own cutscenes - cinematic_skip_start): the calling script waits
until it ends. Not played yet: the scene's objects and their animations, the
dialogue's and music's sounds, the effects. HALO_H3_CINEMATICS=0: none (the
scripts told the cutscene is skipped, as before); the harness skips them
unless HALO_H3_RUN_CINEMATICS=1 */

enum
{
	H3CIN_SCNR_CUTSCENE_FLAGS = 0x428,
	H3CIN_SCNR_CAMERA_POINTS = 0x434,
	H3CIN_SCNR_CINEMATICS = 0x708,
	H3CIN_MAXIMUM = 32,
	H3CIN_SCENES = 24,
	H3CIN_SHOTS = 48
};

struct h3cin_frame
{
	float position[3], forward[3], up[3], fov;
};

struct h3cin_line
{
	long frame;
	char subtitle[64];
};

struct h3cin_shot
{
	long frame_count;
	struct h3cin_frame *frames;
	long line_count;
	struct h3cin_line *lines;
};

struct h3cin_scene
{
	char name[64];
	float anchor[3], anchor_yaw;
	boolean anchored;
	long bsp;                       /* (the structure BSP its anchor is in: switched to as it plays; NONE not known yet, -2 none) */
	long shot_count;
	struct h3cin_shot shots[H3CIN_SHOTS];
};

struct h3cin_cinematic
{
	char name[64];
	long scene_count;
	struct h3cin_scene *scenes[H3CIN_SCENES];
	long frames;                    /* (every played shot's) */
};

static struct
{
	long count;
	struct h3cin_cinematic list[H3CIN_MAXIMUM];
	long playing;                   /* NONE */
	long started, thread;
	long return_bsp;                /* (the structure BSP in as it began: switched back to at its end; NONE) */
	long frame;                     /* (the frame shown) */
	char subtitle[64];
	long subtitle_until;
	long played, skipped;
} h3cin = { 0, { { { 0 } } }, NONE };

/* the scripts' own camera - camera_control and camera_set to the scenario's cutscene camera points (130's credits:
epilogue_camera moves among credits_background..4) -, and a skippable block of a script that is not one of the
cinematics played here: (if (cinematic_skip_start) ...) - 130's credits are one. The player's skip ends the block as
its revert to the skip's checkpoint would: (cinematic_skip_start) answers no, the thread goes on after it */
enum { H3CAM_POINTS = 64 };
static struct
{
	long point_count;
	struct { char name[32]; float position[3], yaw, pitch; } points[H3CAM_POINTS];
	boolean control, set;
	long from_clock, ticks;
	float from_position[3], from_yaw, from_pitch, position[3], yaw, pitch;
	long block_thread, block_begin, block_end, block_depth;   /* (NONE: no block) */
	boolean bink;                                             /* (a movie's black screen up) */
} h3cam = { 0 };

boolean h3_level_parts_on(void);
int h3_level_part_request(long bsp);
int h3_level_part_request_urgent(long bsp);
long h3_level_part_scenario_index(long bsp);
void h3_level_parts_stop(void);
long h3_level_parts_installed(void);
unsigned long long vita_host_time_us(void);
long h3_level_point_bsp(float const *point, unsigned long mask);
void __stdcall Sleep(unsigned long milliseconds);

static boolean h3cin_enabled(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_CINEMATICS"), *run = HALO_ENV_TICK("HALO_H3_RUN"), *run_cinematics = HALO_ENV_TICK("HALO_H3_RUN_CINEMATICS");

	if (setting && !atoi(setting))
		return FALSE;
	/* (Halo 3: ODST's, read now, are not played unless asked: the camera stays where it is through them -
	nothing here moves it yet -, and a level would open on a still, letterboxed minute.
	HALO_ODST_CINEMATICS=1: played as Halo 3's) */
	if (h3s_odst && !(HALO_ENV_TICK("HALO_ODST_CINEMATICS") && atoi(HALO_ENV_TICK("HALO_ODST_CINEMATICS"))))
		return FALSE;
	if (run && !strncmp(run, "fast", 4) && !(run_cinematics && atoi(run_cinematics)))
		return FALSE;
	return h3cin.count > 0;
}

static void h3cin_clear(void)
{
	long c, k, n;

	for (c = 0; c < h3cin.count; c++)
	{
		for (k = 0; k < h3cin.list[c].scene_count; k++)
		{
			struct h3cin_scene *scene = h3cin.list[c].scenes[k];

			for (n = 0; scene && n < scene->shot_count; n++)
			{
				free(scene->shots[n].frames);
				free(scene->shots[n].lines);
			}
			free(scene);
		}
	}
	memset(&h3cin, 0, sizeof(h3cin));
	h3cin.playing = NONE;
	memset(&h3cam, 0, sizeof(h3cam));
	h3cam.block_thread = NONE;
}

/* (h3_campaign_gather) the scenario's cinematics read */
static void h3cin_gather(struct h3_cache *cache, unsigned long scenario)
{
	long count = 0, flag_count = 0, i;
	unsigned long elements = 0, flags = 0;

	h3cin_clear();
	/* (the cutscene camera points: name 0x4, position 0x24, yaw and pitch 0x30) */
	{
		long point_count = 0;
		unsigned long points = 0;

		if (h3_cache_block(cache, scenario + H3S_AT(H3CIN_SCNR_CAMERA_POINTS), 0x3C, &point_count, &points))
		{
			for (i = 0; i < point_count && h3cam.point_count < H3CAM_POINTS; i++)
			{
				unsigned long at = points + 0x3C * (unsigned long)i;

				memset(h3cam.points[h3cam.point_count].name, 0, 32);
				if (!h3_cache_read(cache, at + 4, 31, h3cam.points[h3cam.point_count].name) ||
					!h3_cache_read(cache, at + 0x24, 12, h3cam.points[h3cam.point_count].position))
					break;
				h3cam.points[h3cam.point_count].yaw = h3_cache_readf(cache, at + 0x30);
				h3cam.points[h3cam.point_count].pitch = h3_cache_readf(cache, at + 0x34);
				h3cam.point_count++;
			}
			if (h3cam.point_count)
				platform_log("h3 cinematics: %ld cutscene camera points (camera_set)", h3cam.point_count);
		}
	}
	/* (H3S_AT: in Halo 3: ODST's scenarios both 0x40 later) */
	if (!h3_cache_block(cache, scenario + H3S_AT(H3CIN_SCNR_CINEMATICS), 0x10, &count, &elements) || count < 1)
		return;
	h3_cache_block(cache, scenario + H3S_AT(H3CIN_SCNR_CUTSCENE_FLAGS), 0x1C, &flag_count, &flags);
	for (i = 0; i < count && h3cin.count < H3CIN_MAXIMUM; i++)
	{
		long tag = h3_cache_reference(cache, elements + 0x10 * i), scene_count = 0, k;
		struct h3_cache_tag t;
		struct h3cin_cinematic *c;
		unsigned long scenes = 0;
		char const *name;

		if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'cine' || !t.address)
			continue;
		c = &h3cin.list[h3cin.count];
		memset(c, 0, sizeof(*c));
		/* (Halo 3: ODST's 'cine': 4 bytes more before its name - the name 0x28, the scenes 0x80) */
		name = h3_cache_string(cache, h3_cache_read32(cache, t.address + (h3s_odst ? 0x28 : 0x24)));
		snprintf(c->name, sizeof(c->name), "%s", name ? name : "");
		if (!h3_cache_block(cache, t.address + (h3s_odst ? 0x80 : 0x7C), 0x10, &scene_count, &scenes))
			scene_count = 0;
		for (k = 0; k < scene_count && c->scene_count < H3CIN_SCENES; k++)
		{
			long scene_tag = h3_cache_reference(cache, scenes + 0x10 * k), shots_n = 0, f, n;
			struct h3_cache_tag st;
			struct h3cin_scene *scene;
			unsigned long shots = 0, shot_size;
			char anchor[33];

			if (scene_tag == NONE || !h3_cache_tag_get(cache, scene_tag, &st) || st.group_tag != 'cisc' || !st.address)
				continue;
			scene = calloc(1, sizeof(*scene));
			if (!scene)
				break;
			scene->bsp = NONE;
			snprintf(scene->name, sizeof(scene->name), "%s", h3_cache_tag_name(cache, scene_tag));
			memset(anchor, 0, sizeof(anchor));
			h3_cache_read(cache, st.address + 0x04, 32, anchor);
			for (f = 0; anchor[0] && f < flag_count; f++)
			{
				char const *flag_name = h3_cache_string(cache, h3_cache_read32(cache, flags + 0x1C * f));

				if (flag_name && !strcmp(flag_name, anchor))
				{
					h3_cache_read(cache, flags + 0x1C * f + 4, 12, scene->anchor);
					scene->anchor_yaw = h3_cache_readf(cache, flags + 0x1C * f + 0x10);
					scene->anchored = TRUE;
					break;
				}
			}
			/* (Halo 3: ODST's shots: 0xBC each, the frames 0x18 later - 0xB0 -, the dialogue not read) */
			shot_size = h3s_odst ? 0xBC : 0xA4;
			if (!h3_cache_block(cache, st.address + 0x48, shot_size, &shots_n, &shots))
				shots_n = 0;
			for (n = 0; n < shots_n && scene->shot_count < H3CIN_SHOTS; n++)
			{
				struct h3cin_shot *shot = &scene->shots[scene->shot_count];
				long frame_count = 0, line_count = 0, j;
				unsigned long frames = 0, lines = 0;

				if (!h3_cache_block(cache, shots + shot_size * n + (h3s_odst ? 0xB0 : 0x98), 0x44, &frame_count, &frames) || frame_count < 1 || frame_count > 20000)
				{
					scene->shot_count++;
					continue;
				}
				shot->frames = calloc((size_t)frame_count, sizeof(*shot->frames));
				if (!shot->frames)
					break;
				for (j = 0; j < frame_count; j++)
				{
					unsigned char e[0x28];

					if (!h3_cache_read(cache, frames + 0x44 * j, sizeof(e), e))
						break;
					memcpy(shot->frames[j].position, e, 12);
					memcpy(shot->frames[j].forward, e + 0x0C, 12);
					memcpy(shot->frames[j].up, e + 0x18, 12);
					memcpy(&shot->frames[j].fov, e + 0x24, 4);
				}
				shot->frame_count = j;
				if (!h3s_odst && h3_cache_block(cache, shots + shot_size * n + 0x38, 0x24, &line_count, &lines) && line_count > 0 && line_count < 512)
				{
					shot->lines = calloc((size_t)line_count, sizeof(*shot->lines));
					for (j = 0; shot->lines && j < line_count; j++)
					{
						/* (its subtitle's text is the map's language pack's, under the
						string id at 0x20: not read yet - nothing shown) */
						shot->lines[j].frame = (long)h3_cache_read32(cache, lines + 0x24 * j + 0x10);
						shot->lines[j].subtitle[0] = 0;
					}
					shot->line_count = shot->lines ? line_count : 0;
				}
				/* (every shot is played, one after another. The cinematic's own lists of scenes and shots - its
				"custom playback" - choose what an editor's preview plays, not the game: they are left as they were last
				used there, empty for 030la_highway and 120la_halo_arrival, part of the shots for 050lb_hanger_scene) */
				c->frames += shot->frame_count;
				scene->shot_count++;
			}
			c->scenes[c->scene_count++] = scene;
		}
		platform_log("h3 cinematics: %s: %ld scenes, %ld frames (%.1f s)%s", c->name, c->scene_count, c->frames, c->frames / 30.0f,
			c->scene_count && !c->scenes[0]->anchored ? ", its first scene's anchor not found" : "");
		h3cin.count++;
	}
}

/* the cinematic a script's call names (NONE) */
static long h3cin_named(char const *name)
{
	long c;

	for (c = 0; name && c < h3cin.count; c++)
		if (h3cin.list[c].name[0] && !strcmp(h3cin.list[c].name, name))
			return c;
	return NONE;
}

static void h3cin_end(boolean skipped)
{
	if (h3cin.playing == NONE)
		return;
	platform_log("h3 cinematics: %s %s at its frame %ld of %ld", h3cin.list[h3cin.playing].name, skipped ? "skipped" : "ended", h3cin.frame,
		h3cin.list[h3cin.playing].frames);
	if (skipped)
		h3cin.skipped++;
	if (h3cin.thread >= 0 && h3cin.thread < h3s.script_count)
		h3s.scripts[h3cin.thread].wake_tick = h3s.clock;
	h3cin.playing = NONE;
	h3cin.subtitle[0] = 0;
	cinematic_skip_stop();
	hs_compile_and_evaluate("camera_control 0");
	hs_compile_and_evaluate("cinematic_stop");
	hs_compile_and_evaluate("cinematic_show_letterbox 0");
	/* (its scenes' structure BSP left: the one it began in, back - its part
	waited for if it had been let go) */
	if (h3cin.return_bsp >= 0 && h3cin.return_bsp != h3_level_parts_installed())
	{
		unsigned long long began = vita_host_time_us();
		int state;

		while ((state = h3_level_part_request(h3cin.return_bsp)) != 2 && state != 3 && vita_host_time_us() - began < 60000000ULL)
			Sleep(5);
		if (state == 2)
			scenario_switch_structure_bsp((short)h3_level_part_scenario_index(h3cin.return_bsp));
		platform_log("h3 cinematics: back in structure BSP %ld (%.0f ms)", h3cin.return_bsp, (vita_host_time_us() - began) / 1e3);
	}
	h3cin.return_bsp = NONE;
}

/* (for h3_ai.c's range probe) whether a cinematic plays now */
boolean h3_campaign_cinematic_playing(void)
{
	return h3cin.playing != NONE;
}

/* a cinematic's kind by its name - the mission's number, then 'l' a
cutscene (letterbox bars, the player hidden), 'p' a perspective (a shot the
mission cuts to while the level runs), 'c' or 'g' a Cortana or Gravemind
moment (the player keeps control); 0 where the name is not of that pattern */
static char h3cin_kind(char const *name)
{
	while (name && *name >= '0' && *name <= '9')
		name++;
	while (name && *name == '_')
		name++;
	return name && (*name == 'l' || *name == 'p' || *name == 'c' || *name == 'g') ? *name : 0;
}

/* (a script's call of a cinematic) played: the calling thread sleeps until it ends.
Cutscenes alone: a perspective or a moment has frames as well, and is not played as a cutscene */
static boolean h3cin_start(long c, long thread)
{
	if (!h3cin_enabled() || c < 0 || c >= h3cin.count || !h3cin.list[c].frames || h3cin.playing != NONE)
		return FALSE;
	if (h3cin_kind(h3cin.list[c].name) != 'l' && h3cin_kind(h3cin.list[c].name) != 0)
		return FALSE;
	h3cin.playing = c;
	h3cin.started = h3s.clock;
	h3cin.return_bsp = h3_level_parts_installed();
	h3cin.thread = thread;
	h3cin.frame = 0;
	h3cin.played++;
	hs_compile_and_evaluate("cinematic_start");
	hs_compile_and_evaluate("cinematic_show_letterbox 1");
	hs_compile_and_evaluate("camera_control 1");
	cinematic_skip_start();
	platform_log("h3 cinematics: %s plays: %ld scenes, %ld frames (tick %ld)", h3cin.list[c].name, h3cin.list[c].scene_count, h3cin.list[c].frames,
		(long)game_time_get());
	return TRUE;
}

/* the frame now: its shot's frame (NULL: none), its scene */
static struct h3cin_frame const *h3cin_frame_now(struct h3cin_scene const **scene_out)
{
	struct h3cin_cinematic const *c;
	long left, k, n;

	if (h3cin.playing == NONE)
		return NULL;
	c = &h3cin.list[h3cin.playing];
	/* (held before its first frame while the first scene's structure BSP is made - h3cin_update -: the first frame) */
	left = h3cin.frame > 0 ? h3cin.frame : 0;
	for (k = 0; k < c->scene_count; k++)
	{
		struct h3cin_scene const *scene = c->scenes[k];

		for (n = 0; n < scene->shot_count; n++)
		{
			struct h3cin_shot const *shot = &scene->shots[n];

			if (!shot->frame_count)
				continue;
			if (left < shot->frame_count)
			{
				long j;

				*scene_out = scene;
				/* (its subtitle as its line's frame comes) */
				for (j = 0; j < shot->line_count; j++)
				{
					if (shot->lines[j].frame == left && shot->lines[j].subtitle[0])
					{
						snprintf(h3cin.subtitle, sizeof(h3cin.subtitle), "%s", shot->lines[j].subtitle);
						h3cin.subtitle_until = h3s.clock + 90;
					}
				}
				return &shot->frames[left];
			}
			left -= shot->frame_count;
		}
	}
	return NULL;
}

/* (each tick) the playing cinematic's frame, its end; a scene set in
another structure BSP of the map (a frigate's bridge, the sky over the
level) switched to as it comes - in a mission made in parts -, the
cinematic's clock held while that BSP's part is made */
/* a perspective waited here (its frames not read: no camera, a timed
wait): the skip button - A, the jump button - ends it at the next update, as the mission's skip test does */
static long perspective_thread = NONE, perspective_end;

static void perspective_skip_update(void)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;

	if (perspective_thread == NONE || perspective_thread >= h3s.script_count)
		return;
	if (h3s.scripts[perspective_thread].wake_tick != perspective_end || h3s.clock >= perspective_end)
	{
		perspective_thread = NONE;
		return;
	}
	if (object && (((struct unit_datum *)object)->unit.control_flags & FLAG(_unit_control_jump_bit)))
	{
		run_event("cinematic", "the perspective skipped by the jump button (%s)", h3s.scripts[perspective_thread].name);
		h3s.scripts[perspective_thread].wake_tick = h3s.clock + 1;
		perspective_thread = NONE;
	}
}

static void h3cin_update(void)
{
	struct h3cin_scene const *scene = NULL;

	perspective_skip_update();
	if (h3cin.playing == NONE)
		return;
	h3cin.frame = h3s.clock - h3cin.started;
	if (!h3cin_frame_now(&scene))
	{
		h3cin_end(FALSE);
		return;
	}
	/* (a test's: HALO_H3_CINEMATIC_BURST=frame:count - a frame burst, main.c's
	@shots, from that frame of the first cinematic played) */
	{
		char const *burst = HALO_ENV_TICK("HALO_H3_CINEMATIC_BURST");
		static boolean burst_done;

		if (burst && !burst_done && h3cin.played == 1 && h3cin.frame >= atol(burst) && strchr(burst, ':'))
		{
			extern char halo_screenshot_burst_prefix[48];
			extern volatile long halo_screenshot_burst_left, halo_screenshot_burst_index;

			burst_done = TRUE;
			snprintf(halo_screenshot_burst_prefix, sizeof(halo_screenshot_burst_prefix), "burst");
			halo_screenshot_burst_index = 0;
			halo_screenshot_burst_left = atol(strchr(burst, ':') + 1);
		}
	}
	if (scene && h3_level_parts_on() && !(HALO_ENV_TICK("HALO_H3_CINEMATIC_BSP") && !atoi(HALO_ENV_TICK("HALO_H3_CINEMATIC_BSP"))))
	{
		struct h3cin_scene *s = (struct h3cin_scene *)scene;

		if (s->bsp == NONE)
		{
			float p[3], camera[3] = { 0.0f, 0.0f, 0.0f };
			long n, camera_bsp = NONE;

			memcpy(p, s->anchor, sizeof(p));
			s->bsp = s->anchored ? h3_level_point_bsp(p, 0xFFFFFFFFUL) : -2;
			if (s->bsp == NONE)
				s->bsp = -2;
			/* (the structure BSP the scene's camera shows - it is in, else the first it looks into along its view, else
			the one under it, up to 1000 units -: a scene's anchor need not be where it is filmed. The Ark's first scene, 070la01_estab, is
			anchored at the scenario's origin, inside the ship's BSP, and its camera is over the desert: that BSP put in,
			the picture was black. HALO_H3_CINEMATIC_CAMERA_BSP=0: the anchor's alone, as before) */
			for (n = 0; s->anchored && n < s->shot_count; n++)
			{
				struct h3cin_frame const *f;
				float c = cosf(s->anchor_yaw), sn = sinf(s->anchor_yaw), look[3], at[3];
				long step;

				if (!s->shots[n].frame_count || !s->shots[n].frames)
					continue;
				f = &s->shots[n].frames[0];
				camera[0] = s->anchor[0] + c * f->position[0] - sn * f->position[1];
				camera[1] = s->anchor[1] + sn * f->position[0] + c * f->position[1];
				camera[2] = s->anchor[2] + f->position[2];
				look[0] = c * f->forward[0] - sn * f->forward[1];
				look[1] = sn * f->forward[0] + c * f->forward[1];
				look[2] = f->forward[2];
				for (step = 0; step <= 125 && camera_bsp == NONE; step++)
				{
					at[0] = camera[0] + look[0] * 8.0f * (float)step;
					at[1] = camera[1] + look[1] * 8.0f * (float)step;
					at[2] = camera[2] + look[2] * 8.0f * (float)step;
					camera_bsp = h3_level_point_bsp(at, 0xFFFFFFFFUL);
				}
				/* (a camera in the open looking at the sky: the ground under it) */
				for (step = 1; step <= 125 && camera_bsp == NONE; step++)
				{
					at[0] = camera[0];
					at[1] = camera[1];
					at[2] = camera[2] - 8.0f * (float)step;
					camera_bsp = h3_level_point_bsp(at, 0xFFFFFFFFUL);
				}
				break;
			}
			platform_log("h3 cinematics: scene %s: its anchor %.1f %.1f %.1f in structure BSP %ld; its first camera at %.1f %.1f %.1f shows BSP %ld",
				s->name, s->anchor[0], s->anchor[1], s->anchor[2], s->bsp, camera[0], camera[1], camera[2], camera_bsp);
			/* (a camera in none - out over the sky's own scenery, as 070la01_estab's and 070la03_load_'s -: the
			structure BSP the cinematic began in, the level's own ground under its sky) */
			if (s->anchored && camera_bsp == NONE && h3cin.return_bsp >= 0)
				camera_bsp = h3cin.return_bsp;
			if (camera_bsp != NONE && camera_bsp != s->bsp && !(HALO_ENV_TICK("HALO_H3_CINEMATIC_CAMERA_BSP") &&
				!atoi(HALO_ENV_TICK("HALO_H3_CINEMATIC_CAMERA_BSP"))))
			{
				platform_log("h3 cinematics: scene %s: structure BSP %ld put in for its camera", s->name, camera_bsp);
				s->bsp = camera_bsp;
			}
		}
		if (s->bsp >= 0 && s->bsp != h3_level_parts_installed())
		{
			long h3_film_cinematic_part_switch(void);
			void h3_film_cinematic_part_switched(void);
			int state = h3_level_part_request_urgent(s->bsp);

			/* (the tick the scene's part was published at depended on
			the worker's wall-clock time (54-80 on The Ark), so a recorded campaign could not replay exactly. Under the
			determinism check - HALO_DETERMINISM, or HALO_H3_PARTS_WAIT=1 - the game waits for the part here, as a
			teleport's switch and the return switch do: the switch at the tick the scene asks, every run. Play
			otherwise holds the frame while the game ticks, as before; HALO_H3_SPEC_RULES=0 too) */
			/* (a mission's film played back: at the film's tick, h3_film_campaign.inc) */
			long film = h3_film_cinematic_part_switch();

			if (state != 2 && state != 3 && h3_spec_rules() && ((HALO_ENV_TICK("HALO_DETERMINISM") && *HALO_ENV_TICK("HALO_DETERMINISM")) ||
				(HALO_ENV_TICK("HALO_H3_PARTS_WAIT") && atoi(HALO_ENV_TICK("HALO_H3_PARTS_WAIT"))) || film == 1))
			{
				unsigned long long waited = vita_host_time_us();

				while ((state = h3_level_part_request_urgent(s->bsp)) != 2 && state != 3 && vita_host_time_us() - waited < 120000000ULL)
					Sleep(5);
				platform_log("h3 cinematics: scene %s: waited %.0f ms for structure BSP %ld's part (deterministic switch)", s->name,
					(vita_host_time_us() - waited) / 1e3, s->bsp);
			}

			/* (the film's game switched later: the frame held until then) */
			if (film == 0 && state == 2)
				state = 1;
			if (state == 2)
			{
				unsigned long long began = vita_host_time_us();

				scenario_switch_structure_bsp((short)h3_level_part_scenario_index(s->bsp));
				h3_film_cinematic_part_switched();
				platform_log("h3 cinematics: scene %s: switched to its structure BSP %ld in %.0f ms (tick %ld, the cinematic's frame %ld)", s->name, s->bsp,
					(vita_host_time_us() - began) / 1e3, (long)game_time_get(), h3cin.frame);
			}
			else if (state != 3)
			{
				/* (its part being made: the frame held) */
				h3cin.started++;
				h3cin.frame = h3s.clock - h3cin.started;
				if (h3s.scripts[h3cin.thread].wake_tick <= h3s.clock + 1)
					h3s.scripts[h3cin.thread].wake_tick = h3s.clock + 2;
				h3s.scripts[h3cin.thread].wake_tick++;
			}
		}
	}
}

/* (h2_cinematics.c's camera hook, the scripted camera each frame) the
cinematic's camera: its shot's frame from its anchor's place and facing */
boolean h3_cinematics_camera_frame(real_point3d *position, real_vector3d *forward, real_vector3d *up, real *field_of_view)
{
	struct h3cin_scene const *scene = NULL;
	struct h3cin_frame const *f = h3cin_frame_now(&scene);
	float c, s, ox = 0.0f, oy = 0.0f, oz = 0.0f;

	if (!f || !scene)
		return FALSE;
	c = scene->anchored ? cosf(scene->anchor_yaw) : 1.0f;
	s = scene->anchored ? sinf(scene->anchor_yaw) : 0.0f;
	if (scene->anchored)
	{
		ox = scene->anchor[0];
		oy = scene->anchor[1];
		oz = scene->anchor[2];
	}
	position->x = ox + c * f->position[0] - s * f->position[1];
	position->y = oy + s * f->position[0] + c * f->position[1];
	position->z = oz + f->position[2];
	forward->i = c * f->forward[0] - s * f->forward[1];
	forward->j = s * f->forward[0] + c * f->forward[1];
	forward->k = f->forward[2];
	up->i = c * f->up[0] - s * f->up[1];
	up->j = s * f->up[0] + c * f->up[1];
	up->k = f->up[2];
	/* (the camera takes unit axes at right angles - an invalid camera command halts the game -: the shot's as
	stored, made exact; a frame without two such axes is not used) */
	{
		real length = magnitude3d(forward), along;

		if (!(length > 0.001f))
			return FALSE;
		scale_vector3d(forward, 1.0f / length, forward);
		along = dot_product3d(forward, up);
		up->i -= forward->i * along;
		up->j -= forward->j * along;
		up->k -= forward->k * along;
		length = magnitude3d(up);
		if (!(length > 0.001f))
			return FALSE;
		scale_vector3d(up, 1.0f / length, up);
	}
	*field_of_view = f->fov > 0.05f && f->fov < 3.0f ? f->fov : 70.0f * 3.14159265f / 180.0f;
	return fabsf(position->x) < 5000.0f && fabsf(position->y) < 5000.0f && fabsf(position->z) < 5000.0f;
}

/* (main.c's cutscene skip: the accept button, START) the cinematic ended
there, not the engine's revert to its checkpoint: TRUE if one played */
static boolean skip_block_skip(void);

boolean h3_cinematic_skip(void)
{
	if (h3cin.playing == NONE)
		return skip_block_skip();
	h3cin_end(TRUE);
	return TRUE;
}

/* (h2_cinematics.c's camera hook, Halo 3 mode) the scripts' camera_set camera, while they hold the camera and no
cinematic of ours plays: from where it was to the point, eased over the ticks */
boolean h3_campaign_camera_frame(real_point3d *position, real_vector3d *forward, real_vector3d *up, real *field_of_view)
{
	float f, yaw, pitch;

	if (!h3cam.set || !h3cam.control || h3cin.playing != NONE)
		return FALSE;
	f = h3cam.ticks > 0 ? (float)(h3s.clock - h3cam.from_clock) / (float)h3cam.ticks : 1.0f;
	f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
	f = f * f * (3.0f - 2.0f * f);
	position->x = h3cam.from_position[0] + (h3cam.position[0] - h3cam.from_position[0]) * f;
	position->y = h3cam.from_position[1] + (h3cam.position[1] - h3cam.from_position[1]) * f;
	position->z = h3cam.from_position[2] + (h3cam.position[2] - h3cam.from_position[2]) * f;
	yaw = h3cam.from_yaw + (h3cam.yaw - h3cam.from_yaw) * f;
	pitch = h3cam.from_pitch + (h3cam.pitch - h3cam.from_pitch) * f;
	forward->i = cosf(pitch) * cosf(yaw);
	forward->j = cosf(pitch) * sinf(yaw);
	forward->k = sinf(pitch);
	up->i = -sinf(pitch) * cosf(yaw);
	up->j = -sinf(pitch) * sinf(yaw);
	up->k = cosf(pitch);
	*field_of_view = 70.0f * 3.14159265f / 180.0f;
	return TRUE;
}

/* (the HUD) the cinematic's subtitle now, NULL none */
char const *h3_cinematic_subtitle(void)
{
	/* (the display settings' SUBTITLES - h3_menu.c -: none when disabled) */
	if (!h3_menu_subtitles_shown())
		return NULL;
	return h3cin.playing != NONE && h3cin.subtitle[0] && h3s.clock < h3cin.subtitle_until ? h3cin.subtitle : NULL;
}

/* ---------- Halo 3: ODST's campaign progress

ODST's scripts keep the campaign's progress in named values across its
levels - gp_boolean_get / gp_integer_get / their _set, the name an
argument (gp_l100_complete, gp_sc100_complete, gp_current_scene...). A new
campaign has them all 0, the game's own start: h100 then wakes l100_mission,
the Rookie's drop pod. Kept here for the session (a level's next one reads
what the last set), not saved. HALO_ODST_GP=0: not known, as before */
enum { H3S_GP_MAXIMUM = 96 };
static struct { char name[48]; float value; } h3s_gp[H3S_GP_MAXIMUM];
static long h3s_gp_count;

static boolean gp_on(void)
{
	return h3s_odst && !(HALO_ENV_TICK("HALO_ODST_GP") && !atoi(HALO_ENV_TICK("HALO_ODST_GP")));
}

/* the slot of a progress value named by an expression (NONE: none) */
static long gp_slot(unsigned char const *e)
{
	char const *name = e ? expression_text(e) : "";
	long k;

	if (!name[0] || strlen(name) >= sizeof(h3s_gp[0].name))
		return NONE;
	for (k = 0; k < h3s_gp_count; k++)
	{
		if (!strcmp(h3s_gp[k].name, name))
			return k;
	}
	if (h3s_gp_count >= H3S_GP_MAXIMUM)
		return NONE;
	snprintf(h3s_gp[h3s_gp_count].name, sizeof(h3s_gp[0].name), "%s", name);
	h3s_gp[h3s_gp_count].value = 0.0f;
	return h3s_gp_count++;
}

/* (ODST) (player_get n): the player n's unit; n a number, a global or a
static script's parameter - one not known yet (a step being made) is taken
as the first player's: the co-op players' calls stand behind coop_players_2.. */
static boolean player_get_index(unsigned char const *e, long *index)
{
	unsigned char const *name;
	float value;

	if (!e || !expression_is_group(e) || !(name = expression_at(get32(e + 0x10))) || strcmp(expression_text(name), "player_get"))
		return FALSE;
	*index = evaluate(expression_next(name), &value, 0) ? (long)value : 0;
	return TRUE;
}

/* which player an object expression names: the missions' static scripts
player0..player3 ((unit (list_get (players) n))) - ODST's player_00.. -,
(player_get n) on ODST's, (unit ..) or (object_get_parent ..) of one of those:
0 to 3; (players): H3S_PLAYERS_ALL; NONE no player */
#define H3S_PLAYERS_ALL 4

static short expression_player_slot(unsigned char const *e, int depth)
{
	long script;

	if (!e || depth > 4)
		return NONE;
	script = expression_script(e);
	if (script != NONE)
	{
		char const *n = h3s.scripts[script].name;

		if (!strncmp(n, "player_0", 8) && n[8] >= '0' && n[8] <= '3' && !n[9])
			return (short)(n[8] - '0');
		if (!strncmp(n, "player", 6) && n[6] >= '0' && n[6] <= '3' && !n[7])
			return (short)(n[6] - '0');
		return NONE;
	}
	if (expression_is_group(e))
	{
		unsigned char const *name = expression_at(get32(e + 0x10));
		char const *text = name ? expression_text(name) : "";

		if (!strcmp(text, "players"))
			return H3S_PLAYERS_ALL;
		if (!strcmp(text, "unit") || !strcmp(text, "object_get_parent"))
			return expression_player_slot(expression_at(expression_next(name)), depth + 1);
		if (h3s_odst && !strcmp(text, "player_get"))
		{
			long index;

			return player_get_index(e, &index) && index >= 0 && index < 4 ? (short)index : NONE;
		}
	}
	return NONE;
}

/* whether an object expression is the player's: player0, (players), or (unit
..) of one of those; in co-op (h3_coop.c) player1..player3 too, each the
player of that number. Alone this engine has one player, player0 */
static boolean expression_is_player(unsigned char const *e, int depth)
{
	short slot = expression_player_slot(e, depth);

	return slot == 0 || slot == H3S_PLAYERS_ALL || (slot > 0 && slot < H3S_PLAYERS_ALL && h3_coop_active());
}

/* a co-op player's - player1..player3 (player_01..), (unit ..) of one - when
there is no co-op: players this engine does not have */
static boolean expression_is_other_player(unsigned char const *e, int depth)
{
	short slot = expression_player_slot(e, depth);

	return slot > 0 && slot < H3S_PLAYERS_ALL && !h3_coop_active();
}

/* the player number of an object expression that is the player's
(expression_is_player): 0 for player0 and (players), else its own */
static short expression_player_number(unsigned char const *e)
{
	short slot = expression_player_slot(e, 0);

	return slot > 0 && slot < H3S_PLAYERS_ALL ? slot : 0;
}

/* the unit of the player an expression that is the player's names (NONE: none) */
static long expression_player_unit(unsigned char const *e)
{
	short number = expression_player_number(e);
	long player = number > 0 ? h3_coop_player_index(number) : local_player_get_player_index(0);

	return player != NONE ? player_get(player)->unit_index : NONE;
}

static long squad_living(long squad);
static boolean spare_encounter(long squad, char const *who);

/* where an object expression stands: the player's (expression_is_player),
or an AI's - (ai_get_object ai), (ai_get_unit ai): the first living actor
of the squads the AI value names - FALSE if not known */
static long expression_object_unit(unsigned char const *e)
{
	unsigned char const *name, *ai;
	char const *text;
	long squad;

	if (!e)
		return NONE;
	if (expression_is_player(e, 0))
		return expression_player_unit(e);
	if (!expression_is_group(e) || !(name = expression_at(get32(e + 0x10))))
		return NONE;
	text = expression_text(name);
	ai = expression_at(expression_next(name));
	if ((strcmp(text, "ai_get_object") && strcmp(text, "ai_get_unit")) || !ai || (get16(ai + 6) & 0xFF) != H3S_EXPRESSION_VALUE)
		return NONE;
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad const *q = &h3s.squads[squad];
		struct data_iterator iterator;
		struct actor_datum *actor;

		if (!ai_value_names(get32(ai + 0x10), squad) || !q->placed || q->encounter == NONE)
			continue;
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct object_datum *unit;

			if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != q->encounter || actor->meta.unit_index == NONE ||
				!(unit = object_try_and_get(actor->meta.unit_index)) || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			{
				continue;
			}
			return actor->meta.unit_index;
		}
	}
	return NONE;
}

static boolean expression_object_position(unsigned char const *e, real_point3d *point)
{
	long unit;

	if (e && expression_is_player(e, 0) && expression_player_number(e) == 0)
		return player_position(point);
	if ((unit = expression_object_unit(e)) == NONE || !object_try_and_get(unit))
		return FALSE;
	object_get_origin(unit, point);
	return TRUE;
}

/* (an expression's value that names an object or a flag: its index - NONE if not a value) */
static long expression_index(unsigned char const *e)
{
	if (!e || (get16(e + 6) & 0xFF) != H3S_EXPRESSION_VALUE)
		return NONE;
	return (long)(short)(get32(e + 0x10) & 0xFFFF);
}

/* (device_get_position of a device the scripts never set: a door that opens
as one comes near it, a switch the player uses - this engine does not make
Halo 3's named devices, so its position is the player's being at its
placement: within 5 world units of a machine, 2.5 of a control; FALSE when
it has no placement here. HALO_H3_DEVICE_NEAR=0: not known, as before) */
static boolean device_near_position(long name, float *value)
{
	struct h3s_object const *o;
	real_point3d here;
	float dx, dy, dz, reach;

	if (name < 0 || name >= h3s.object_count || (HALO_ENV_TICK("HALO_H3_DEVICE_NEAR") && !atoi(HALO_ENV_TICK("HALO_H3_DEVICE_NEAR"))))
		return FALSE;
	o = &h3s.objects[name];
	if (!o->has_position || (o->type != 7 && o->type != 8) || !player_position(&here))
		return FALSE;
	reach = o->type == 8 ? 2.5f : 5.0f;
	dx = here.x - o->position[0], dy = here.y - o->position[1], dz = here.z - o->position[2];
	*value = dx * dx + dy * dy + dz * dz < reach * reach ? 1.0f : 0.0f;
	return TRUE;
}

/* (a named object there now: as the scripts left it, else as the level places it) */
static boolean object_there(long name)
{
	if (name < 0 || name >= h3s.object_count)
		return TRUE;
	if (h3s.object_state[name] == H3S_OBJECT_AS_PLACED)
		return h3s.objects[name].placed;
	return h3s.object_state[name] == H3S_OBJECT_CREATED;
}

/* (Firefight) how many expressions a begin holds (0: not a begin) */
static long begin_statements(unsigned long datum)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	long count = 0;

	if (!e || !expression_is_group(e) || group_function(e, &argument) != _h3s_begin)
		return 0;
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
		count++;
	return count;
}

/* (Firefight) the insertion point the mission's start wakes its survival script on: the number an (if (= (game_insertion_point_get)
N) ..) whose branch names a survival script compares with; 0 when none is found */
/* whether any expression from datum on (its siblings, their children) has word in its text - a function's name, a script's, a
squad's */
static boolean text_mentions(unsigned long datum, char const *word, int depth)
{
	int guard = 0;

	for (; datum != 0xFFFFFFFFUL && depth < 24 && guard < 4096; guard++)
	{
		unsigned char const *e = expression_at(datum);

		if (!e)
			return FALSE;
		if (expression_is_group(e))
		{
			if (text_mentions(get32(e + 0x10), word, depth + 1))
				return TRUE;
		}
		else if (strstr(expression_text(e), word))
			return TRUE;
		datum = expression_next(e);
	}
	return FALSE;
}

static long survival_insertion(void)
{
	static long found = NONE;
	static char found_for[64];
	long i;

	if (found != NONE && !strcmp(found_for, h3s.map))
		return found;
	snprintf(found_for, sizeof(found_for), "%s", h3s.map);
	found = 0;
	for (i = 0; i < h3s.expression_count; i++)
	{
		unsigned char const *e = h3s.expressions + H3S_EXPRESSION_SIZE * i, *condition, *left, *right, *head;
		unsigned long argument, inner;
		float number;

		if (get16(e) == 0 || !expression_is_group(e) || group_function(e, &argument) != _h3s_if || !(condition = expression_at(argument)) ||
			!expression_is_group(condition) || group_function(condition, &inner) != _h3s_equal || !(left = expression_at(inner)) ||
			!expression_is_group(left) || !(head = expression_at(get32(left + 0x10))) || strcmp(expression_text(head), "game_insertion_point_get") ||
			!(right = expression_at(expression_next(left))) || !literal_number(right, &number))
			continue;
		if (expression_at(expression_next(condition)) && get32(condition + 8) != 0xFFFFFFFFUL)
		{
			/* (its then branch alone: the else holds the later insertion points' tests) */
			unsigned char const *then_expression = expression_at(expression_next(condition));
			unsigned long then_first;

			if (expression_is_group(then_expression) && (then_first = get32(then_expression + 0x10)) != 0xFFFFFFFFUL &&
				text_mentions(then_first, "survival", 0))
			{
				found = (long)number;
				platform_log("h3 survival: %s's survival script is woken on insertion point %ld", h3s.map, found);
				break;
			}
		}
	}
	return found;
}

/* (h3-camp3) whether a begin holds a (set ..) or an (if C (set ..)) among its statements */
static boolean begin_sets(unsigned long datum)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;

	if (!e || !expression_is_group(e) || group_function(e, &argument) != _h3s_begin)
		return FALSE;
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		unsigned char const *c = expression_at(argument);
		unsigned long inner;
		short f;

		if (!expression_is_group(c))
			continue;
		f = group_function(c, &inner);
		if (f == _h3s_set)
			return TRUE;
		if (f == _h3s_if && expression_at(inner))
		{
			unsigned char const *then_expression = expression_at(expression_next(expression_at(inner)));
			unsigned long x;

			if (then_expression && expression_is_group(then_expression) && group_function(then_expression, &x) == _h3s_set)
				return TRUE;
		}
	}
	return FALSE;
}

/* (Firefight) a survival call's arguments as numbers (one not known: a player's number where its text names one - player0 ..
player3 -, else 0); how many */
enum { H3S_SURVIVAL_ARGUMENTS = 4 };

/* (Firefight: a skull's number from its name in a script - skull_iron .. skull_mythic, Halo 3's primary skulls in their order,
then the secondary ones from 9 -: -1 not known) */
static long survival_skull_named(char const *name)
{
	static char const *const names[] = { "iron", "black_eye", "tough_luck", "catch", "fog", "famine", "thunderstorm", "tilt", "mythic",
		"assassin", "blind", "superman", "birthday_party", "daddy", "third_person", "directors_cut" };
	long k;

	for (k = 0; k < (long)NUMBEROF(names); k++)
		if (!strcmp(name, names[k]))
			return k;
	platform_log("h3 survival: a skull not known: skull_%s", name);
	return -1;
}

static long survival_arguments(unsigned long argument, float *arguments, int depth)
{
	long count = 0;

	for (; count < H3S_SURVIVAL_ARGUMENTS && argument != 0xFFFFFFFFUL && expression_at(argument);
		argument = expression_next(expression_at(argument)))
	{
		unsigned char const *a = expression_at(argument);

		if (!evaluate(argument, &arguments[count], depth + 1))
		{
			unsigned char const *head = expression_is_group(a) ? expression_at(get32(a + 0x10)) : a;
			char const *text = head ? expression_text(head) : "";

			arguments[count] = !strncmp(text, "player", 6) && text[6] >= '0' && text[6] <= '3' && !text[7] ? (float)(text[6] - '0') :
				!strncmp(text, "skull_", 6) ? (float)survival_skull_named(text + 6) : 0.0f;
		}
		count++;
	}
	return count;
}

static boolean evaluate(unsigned long datum, float *value, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;
	float a = 0.0f, b = 0.0f;
	boolean a_known, b_known;

	*value = 0.0f;
	if (!e || depth > H3S_EVALUATE_DEPTH)
		return FALSE;
	switch (get16(e + 6) & 0xFF)
	{
	case H3S_EXPRESSION_VALUE:
		return literal_number(e, value);
	case H3S_EXPRESSION_GLOBAL:
	{
		unsigned long index = get32(e + 0x10);

		/* (one only the AI's command scripts set - "the Pelican has landed" -
		is never set here: not known, so nothing waits on it for ever) */
		/* (the engine's own globals a mission reads - the playtest
		mode's questionnaire in 030's end_mission waited on a button, the
		editor's - are off in a game) */
		if (index >= (unsigned long)h3s.global_count && (!strcmp(expression_text(e), "global_playtest_mode") ||
			!strcmp(expression_text(e), "editor") || !strcmp(expression_text(e), "game_is_playtest")))
		{
			*value = 0.0f;
			return TRUE;
		}
		/* (the engine's combat status constants - asleep 0 .. dangerous 9, as _h3s_ai_combat_status answers;
		010's ai_gc_activate_grunts waits for (>= (ai_combat_status gr_marines) ai_combat_status_dangerous)) */
		if (index >= (unsigned long)h3s.global_count && !strncmp(expression_text(e), "ai_combat_status_", 17))
		{
			static char const *const names[] = { "asleep", "idle", "alert", "active", "uninspected", "definite", "certain", "visible", "clear_los",
				"dangerous" };
			int k;

			for (k = 0; k < 10; k++)
			{
				if (!strcmp(expression_text(e) + 17, names[k]))
				{
					*value = (float)k;
					return TRUE;
				}
			}
		}
		/* (ai_task_status_exhausted - the value h3_ai1_task_value answers for an exhausted task, inferred numbering:
		0 inactive, 1 active, 3 exhausted) */
		/* (confirmed numbering: never 0, occupied 1, empty 2, inactive 3, exhausted 4) */
		if (index >= (unsigned long)h3s.global_count && !strncmp(expression_text(e), "ai_task_status_", 15) &&
			__extension__ ({ boolean h3_ai1_step(int step); boolean h3_ai2_task_status_numbering(void); h3_ai1_step(2) && h3_ai2_task_status_numbering(); }))
		{
			static char const *const names[5] = { "never", "occupied", "empty", "inactive", "exhausted" };
			long k;

			for (k = 0; k < 5; k++)
			{
				if (!strcmp(expression_text(e) + 15, names[k]))
				{
					*value = (float)k;
					return TRUE;
				}
			}
		}
		if (index >= (unsigned long)h3s.global_count && !strcmp(expression_text(e), "ai_task_status_exhausted") &&
			__extension__ ({ boolean h3_ai1_step(int step); h3_ai1_step(2); }))
		{
			*value = 3.0f;
			return TRUE;
		}
		if (index >= (unsigned long)h3s.global_count || !h3s.globals[index].known || h3s.globals[index].unknowable)
			return FALSE;
		*value = h3s.globals[index].value;
		return TRUE;
	}
	case H3S_EXPRESSION_SCRIPT:
	{
		/* (a static script that answers: its last expression's value. The
		missions' own "is the cutscene to be played" scripts answer no: no
		cutscene is played here, and their bodies are only its timing) */
		long script = expression_script(e);

		if (script != NONE && (!strcmp(h3s.scripts[script].name, "cinematic_skip_start") ||
			!strcmp(h3s.scripts[script].name, "perspective_skip_start")))
		{
			/* (a mission's cinematics played here: the cutscene "is to be played") */
			*value = !strcmp(h3s.scripts[script].name, "cinematic_skip_start") && h3cin_enabled() ? 1.0f : 0.0f;
			return TRUE;
		}
		return script != NONE && evaluate(h3s.scripts[script].root, value, depth + 1);
	}
	case H3S_EXPRESSION_GROUP:
		break;
	default:
		return FALSE;
	}
	function = group_function(e, &argument);
	/* (ai_task_status of a task value - h3_ai_round1.c's run; compared with ai_task_status_exhausted,
	the only constant the missions use, below) */
	if (function == _h3s_unknown && expression_at(get32(e + 0x10)) && !strcmp(expression_text(expression_at(get32(e + 0x10))), "ai_task_status"))
	{
		unsigned char const *ai = expression_at(argument);
		boolean h3_ai1_task_value(unsigned long ai_value, int what, float *value);

		boolean h3_ai2_task_status_numbering(void);
		boolean h3_ai1_step(int step);

		if (ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE && (get32(ai + 0x10) >> 29) == 5 && h3_ai1_task_value(get32(ai + 0x10), 3, value))
			return TRUE;
		/* (a bad task reference -1 - only a plain task value, not one held in a global
		or an expression, nor when the objectives did not load) */
		if (h3_ai2_task_status_numbering() && h3_ai1_step(2) && (!__extension__ ({ boolean h3_ai_round3_on(void); h3_ai_round3_on(); }) ||
			(ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE && (get32(ai + 0x10) >> 29) == 5 &&
			__extension__ ({ boolean h3_ai1_objectives_loaded(void); h3_ai1_objectives_loaded(); }))))
		{
			*value = -1.0f;
			return TRUE;
		}
		return FALSE;
	}
	/* (Firefight: the survival functions that answer - h3_survival.c; only when it is asked for) */
	if (function == _h3s_unknown && h3_survival_asked() && expression_at(get32(e + 0x10)) &&
		h3_survival_names(expression_text(expression_at(get32(e + 0x10)))))
	{
		float arguments[H3S_SURVIVAL_ARGUMENTS];
		long count = survival_arguments(argument, arguments, depth);

		return h3_survival_value(expression_text(expression_at(get32(e + 0x10))), arguments, count, value);
	}
	switch (function)
	{
	case _h3s_begin:
	{
		/* (its last expression's) */
		unsigned long last = 0xFFFFFFFFUL;

		/* (evaluate has no side effects - doing a begin's sets here made 040's truth_flicker
		counted once per evaluation, from the wait step, the harness's goal search and its stall dump alike. A sleep_until on a
		begin that sets is now steps of its thread: flatten's _h3s_sleep_until) */
		while (argument != 0xFFFFFFFFUL && expression_at(argument))
		{
			last = argument;
			argument = expression_next(expression_at(argument));
		}
		return last != 0xFFFFFFFFUL && evaluate(last, value, depth + 1);
	}
	case _h3s_if:
	{
		unsigned char const *condition = expression_at(argument);
		unsigned long then_datum = condition ? expression_next(condition) : 0xFFFFFFFFUL;
		unsigned char const *then_expression = expression_at(then_datum);

		if (!condition || !then_expression)
			return FALSE;
		if (!evaluate(argument, &a, depth + 1))
		{
			float other;

			/* (Firefight: a condition not known whose branches answer the same - wave_dropship_enabled's
			(if (or .. (!= ai_sur_bonus_phantom none) ..) (survival_mode_current_wave_uses_dropship) 0), no dropship here -: that) */
			return h3_survival_asked() && expression_at(expression_next(then_expression)) && evaluate(then_datum, value, depth + 1) &&
				evaluate(expression_next(then_expression), &other, depth + 1) && other == *value;
		}
		if (a != 0.0f)
			return evaluate(then_datum, value, depth + 1);
		return evaluate(expression_next(then_expression), value, depth + 1);
	}
	case _h3s_and:
	case _h3s_or:
	{
		boolean all_known = TRUE;

		*value = function == _h3s_and ? 1.0f : 0.0f;
		for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
		{
			if (!evaluate(argument, &a, depth + 1))
			{
				all_known = FALSE;
				continue;
			}
			/* (one false ends an and, one true an or, whatever the rest are) */
			if ((function == _h3s_and) == (a == 0.0f))
			{
				*value = function == _h3s_and ? 0.0f : 1.0f;
				return TRUE;
			}
		}
		return all_known;
	}
	case _h3s_not:
		if (!evaluate(argument, &a, depth + 1))
			return FALSE;
		*value = a == 0.0f ? 1.0f : 0.0f;
		return TRUE;
	case _h3s_equal:
	case _h3s_not_equal:
	case _h3s_less:
	case _h3s_greater:
	case _h3s_less_equal:
	case _h3s_greater_equal:
	case _h3s_add:
	case _h3s_subtract:
	case _h3s_multiply:
	case _h3s_divide:
	case _h3s_min:
	case _h3s_max:
	{
		unsigned char const *first = expression_at(argument);

		if (!first)
			return FALSE;
		a_known = evaluate(argument, &a, depth + 1);
		b_known = evaluate(expression_next(first), &b, depth + 1);
		if (!a_known || !b_known)
			return FALSE;
		/* ((= (current_zone_set_fully_active) n): also true when the zone set
		now loads every structure BSP set n loads - 020's hangar waited for
		set 2 for ever, the player standing in set 2's and set 10's trigger
		volumes at once and set 10 the one taken) */
		if (function == _h3s_equal && b >= 0.0f && b < (float)h3s.zone_set_count && h3s.zone_set >= 0 && h3s.zone_set < h3s.zone_set_count &&
			expression_is_group(first))
		{
			unsigned long inner;

			/* (STAND-IN: which zone set the original game's current_zone_set[_fully_active] answers when two
			zone-set volumes overlap is not known. The subset answer holds only for a zone set whose trigger volume he stands in or
			entered in the last 300 ticks (10 s, an invented window) - the 020 case. The earlier rule took any zone set whose BSPs the current
			one holds. Logged once per zone-set pair where it is used or refused. HALO_H3_ZONE_SUBSET_RECENT=0:
			any, as before) */
			static int any = -1;
			static unsigned char told[64][64];

			/* (the original game keeps one current zone set, compared exactly - the scripts' zone_set_trigger_volume_enable keeps
			overlapping volumes apart. The stand-in only with HALO_H3_ZONE_SUBSET=1 (the 10 s rule) or =2 (the earlier "any")) */
			static int mode = -1;

			if (mode < 0)
				mode = getenv("HALO_H3_ZONE_SUBSET") ? atoi(getenv("HALO_H3_ZONE_SUBSET")) : 0;
			if (any < 0)
				any = mode == 2;
			if (mode && group_function(first, &inner) == _h3s_current_zone_set && (long)b != h3s.zone_set &&
				(h3s.zone_set_bsps[(long)b] & ~h3s.zone_set_bsps[h3s.zone_set]) == 0)
			{
				boolean recent = any;
				long k;

				for (k = 0; k < h3s.zone_set_volume_count && !recent; k++)
					recent = h3s.zone_set_volumes[k].zone_set == (long)b && (h3s.zone_set_volumes[k].inside ||
						(h3s.zone_set_volumes[k].ever && h3s.clock >= h3s.zone_set_volumes[k].entered_clock &&
						h3s.clock - h3s.zone_set_volumes[k].entered_clock < 300));
				if ((long)b < 64 && h3s.zone_set < 64 && !(told[(long)b][h3s.zone_set] & (recent ? 1 : 2)))
				{
					told[(long)b][h3s.zone_set] |= recent ? 1 : 2;
					run_event("zone", "(= (current zone set) %ld) in zone set %ld, whose BSPs hold set %ld's: %s (STAND-IN, Q10-7)", (long)b,
						h3s.zone_set, (long)b, recent ? "true - its trigger volume stood in or entered in the last 10 s" :
						"false - its trigger volume not entered in the last 10 s");
				}
				if (recent)
					a = b;
			}
		}
		switch (function)
		{
		case _h3s_equal: *value = a == b ? 1.0f : 0.0f; break;
		case _h3s_not_equal: *value = a != b ? 1.0f : 0.0f; break;
		case _h3s_less: *value = a < b ? 1.0f : 0.0f; break;
		case _h3s_greater: *value = a > b ? 1.0f : 0.0f; break;
		case _h3s_less_equal: *value = a <= b ? 1.0f : 0.0f; break;
		case _h3s_greater_equal: *value = a >= b ? 1.0f : 0.0f; break;
		case _h3s_add: *value = a + b; break;
		case _h3s_subtract: *value = a - b; break;
		case _h3s_multiply: *value = a * b; break;
		case _h3s_divide: *value = b != 0.0f ? a / b : 0.0f; break;
		case _h3s_min: *value = a < b ? a : b; break;
		default: *value = a > b ? a : b; break;
		}
		return TRUE;
	}
	case _h3s_volume_test_players:
	{
		unsigned char const *volume = expression_at(argument);
		real_point3d point;

		if (!volume)
			return FALSE;
		/* (co-op: any player in it, or with volume_test_players_all every one alive) */
		if (h3_coop_active())
		{
			unsigned char const *head = expression_at(get32(e + 0x10));

			*value = players_in_volume((long)(short)(get32(volume + 0x10) & 0xFFFF), head && !strcmp(expression_text(head),
				"volume_test_players_all")) ? 1.0f : 0.0f;
			return TRUE;
		}
		*value = player_position(&point) && player_in_volume((long)(short)(get32(volume + 0x10) & 0xFFFF)) ? 1.0f : 0.0f;
		return TRUE;
	}
	case _h3s_random_range:
	{
		/* (a whole number from the first to below the second; real_random_range's real) */
		unsigned char const *first = expression_at(argument);

		if (!first || !evaluate(argument, &a, depth + 1) || !evaluate(expression_next(first), &b, depth + 1))
			return FALSE;
		*value = b > a ? a + (b - a) * (float)(rand() % 10000) / 10000.0f : a;
		if (get16(e + 4) != H3S_TYPE_REAL)
			*value = (float)(long)*value;
		return TRUE;
	}
	case _h3s_volume_test_object:
	{
		/* (the object a player - player0..3, (players), (unit (player0)) -: as
		volume_test_players; any other object not known here) */
		unsigned char const *volume = expression_at(argument);
		unsigned char const *object = volume ? expression_at(expression_next(volume)) : NULL;
		real_point3d point;

		if (!volume || !object)
			return FALSE;
		if (!expression_is_player(object, 0))
		{
			/* (an AI's unit - (ai_get_object ..) - or a vehicle made here -
			(ai_vehicle_get_from_starting_location ..): where it is; 040's
			gauss_nav_intro waits for the intro Warthog in vol_intro_start.
			HALO_H3_VOLUME_OBJECTS=0: not known, as before) */
			long vehicle;

			if (HALO_ENV_TICK("HALO_H3_VOLUME_OBJECTS") && !atoi(HALO_ENV_TICK("HALO_H3_VOLUME_OBJECTS")))
				return FALSE;
			if (expression_object_position(object, &point))
				;
			else if ((vehicle = vehicle_of_expression(expression_next(volume), NULL)) != NONE && vehicle_there(&h3sv.vehicles[vehicle]))
				object_get_origin(h3sv.vehicles[vehicle].object, &point);
			else
				return FALSE;
			*value = volume_holds((long)(short)(get32(volume + 0x10) & 0xFFFF), &point) ? 1.0f : 0.0f;
			return TRUE;
		}
		/* (co-op: (players) any player in it - every one alive for volume_test_objects_all -, player1..3 that one) */
		if (h3_coop_active())
		{
			unsigned char const *head = expression_at(get32(e + 0x10));
			long v = (long)(short)(get32(volume + 0x10) & 0xFFFF);

			*value = expression_player_slot(object, 0) == H3S_PLAYERS_ALL ? (players_in_volume(v, head && !strcmp(expression_text(head),
				"volume_test_objects_all")) ? 1.0f : 0.0f) : unit_in_volume(player_slot_unit(expression_player_number(object)), v) ? 1.0f : 0.0f;
			return TRUE;
		}
		*value = player_position(&point) && player_in_volume((long)(short)(get32(volume + 0x10) & 0xFFFF)) ? 1.0f : 0.0f;
		return TRUE;
	}
	case _h3s_script_finished:
	{
		unsigned char const *script = expression_at(argument);
		unsigned char const *name = expression_is_group(e) ? expression_at(get32(e + 0x10)) : NULL;
		unsigned long index = script ? get32(script + 0x10) & 0xFFFF : 0xFFFF;

		/* (a value that is not the script's index: the script by its name) */
		if (script && index >= (unsigned long)h3s.script_count)
		{
			long k;

			for (k = 0; k < h3s.script_count && strcmp(h3s.scripts[k].name, expression_text(script)); k++)
				;
			index = (unsigned long)k;
		}
		if (!script || !name || index >= (unsigned long)h3s.script_count)
			return FALSE;
		*value = h3s.scripts[index].ever && (strcmp(expression_text(name), "script_finished") || !h3s.scripts[index].running) ? 1.0f : 0.0f;
		return TRUE;
	}
	case _h3s_objects_distance:
	{
		unsigned char const *first = expression_at(argument);
		real_point3d p, q;

		if (!first || !expression_object_position(first, &p) || !expression_object_position(expression_at(expression_next(first)), &q))
			return FALSE;
		*value = (float)sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z));
		return TRUE;
	}
	case _h3s_device_get_power:
	{
		unsigned char const *device = expression_at(argument);

		*value = devices_power(expression_index(device));
		return TRUE;
	}
	case _h3s_device_get_position:
	{
		unsigned char const *device = expression_at(argument);
		unsigned long name = device ? get32(device + 0x10) & 0xFFFF : 0xFFFF;

		if (!device || (get16(device + 6) & 0xFF) != H3S_EXPRESSION_VALUE || name >= H3S_MAXIMUM_DEVICES)
			return FALSE;
		/* (h3_campaign_devices.inc: a machine of the level moved as the scripts
		set it, or an automatic door: its moved position) */
		if (h3s.device_known[name])
		{
			if (!devices_position((long)name, value))
				*value = h3s.device_position[name];
			return TRUE;
		}
		if (devices_automatic_position((long)name, value))
			return TRUE;
		/* (a platform of the level this file moves - 100's tower1_elevator, "does not operate automatically" - is
		where it is, never "near the player": device_near_position answered 1 for the lift while the walker stood within
		5 units of its place, so lock_a_elevator_control took it for risen with no press and sent it back down (on 100 at
		370 s: the "lift going up and down by itself" seen in earlier runs; in the original game only the bottom control
		sends it up). Platforms only: a door keeps the nearness stand-in - the rule for all machines held 040's lakebed_a_start
		on lakebed_a_entry_door for 520 s. HALO_H3_DEVICE_MACHINE_NEAR=1: as before) */
		if (!(HALO_ENV_TICK("HALO_H3_DEVICE_MACHINE_NEAR") && atoi(HALO_ENV_TICK("HALO_H3_DEVICE_MACHINE_NEAR"))) && devices_platform_position((long)name, value))
			return TRUE;
		return device_near_position((long)name, value);
	}
	case _h3s_object_get_health:
	{
		/* (the player's or an AI's unit: its own; a named object not there -
		never created, or destroyed -: -1, as Halo 3 answers for an object that
		does not exist (H3EK's hs_doc); one there: not known - this engine does
		not make Halo 3's named objects) */
		unsigned char const *object = expression_at(argument);
		unsigned char const *name = expression_at(get32(e + 0x10));
		long unit = expression_object_unit(object), index = expression_index(object);
		struct object_datum *o;

		if (unit != NONE && (o = object_try_and_get(unit)) != NULL)
		{
			boolean shield = name && !strcmp(expression_text(name), "object_get_shield");

			*value = TEST_FLAG(o->object.damage_flags, _object_dead_bit) ? 0.0f : shield ? o->object.shield_vitality : o->object.body_vitality;
			return TRUE;
		}
		/* (Firefight: a player who is not in the game, or whose body is gone: -1, an object that does not exist - the
		scripts' survival_players_dead asks all four players before it ends a game with no lives left) */
		if (unit == NONE && h3_survival_state()->on && (expression_is_player(object, 0) || expression_is_other_player(object, 0)))
		{
			*value = -1.0f;
			return TRUE;
		}
		/* (a vehicle made here - a handle the scripts keep -: its body's, a
		dropship whole while it is there; one gone -1) */
		if (index == NONE)
		{
			long vehicle = vehicle_of_expression(argument, NULL);

			if (vehicle != NONE)
			{
				struct h3sv_vehicle const *v = &h3sv.vehicles[vehicle];

				*value = !vehicle_there(v) ? -1.0f : v->dropship ? 1.0f : TEST_FLAG(object_get(v->object)->object.damage_flags, _object_dead_bit) ? 0.0f :
					object_get(v->object)->object.body_vitality;
				return TRUE;
			}
		}
		/* (Firefight: an object global with no object in it - the scripts' v_sur_phantom_01..04 start as none and are set
		only when a Phantom brings a wave, which none does here (a vehicle made for one was answered above): -1, an object
		that does not exist. Not known before, so each wave's end waited for ever on the four dropships' health being under 0
		and the second wave never came) */
		if (index == NONE && object && (get16(object + 6) & 0xFF) == H3S_EXPRESSION_GLOBAL && h3_survival_state()->on)
		{
			float handle;

			if (!evaluate(argument, &handle, 1) || handle < 0.0f)
			{
				*value = -1.0f;
				return TRUE;
			}
		}
		/* (STAND-IN: a machine the scripts made that this engine does not
		make - 120's monitor_boss_device, 343 Guilty Spark's shield in the control room, tested with (< (object_get_shield
		monitor_boss_device) 0.2) in each of the fight's three phases - answers its own stand-in shield: 1 when made and what
		object_set_shield sets, lowered only by the damage the player deals the boss (the nearest living actor not on the
		player's side within 25 units of it) since then. The boss's own shield is under 0.2 from the start: read, every
		phase passed with no shot. HALO_H3_DEVICE_SHIELD_ACTOR=0: not known, as before - the fight never ends) */
		if (name && !strcmp(expression_text(name), "object_get_shield") && stand_in_shield_get(index, value))
			return TRUE;
		if (index == NONE || index >= h3s.object_count || object_there(index))
			return FALSE;
		*value = -1.0f;
		return TRUE;
	}
	case _h3s_objects_distance_to_flag:
	{
		unsigned char const *first = expression_at(argument);
		long flag = first ? expression_index(expression_at(expression_next(first))) : NONE;
		real_point3d p;

		if (flag < 0 || flag >= h3s.flag_count || !expression_object_position(first, &p))
			return FALSE;
		*value = (float)sqrt((p.x - h3s.flags[flag][0]) * (p.x - h3s.flags[flag][0]) + (p.y - h3s.flags[flag][1]) * (p.y - h3s.flags[flag][1]) +
			(p.z - h3s.flags[flag][2]) * (p.z - h3s.flags[flag][2]));
		return TRUE;
	}
	case _h3s_list_count:
	{
		unsigned char const *list = expression_at(argument);

		if (!list || !expression_is_player(list, 0))
			return FALSE;
		/* ((players): the players in the mission - co-op's, alone one; player0..3: one) */
		*value = expression_player_slot(list, 0) == H3S_PLAYERS_ALL ? (float)h3_coop_player_count() : 1.0f;
		return TRUE;
	}
	case _h3s_any_players_in_vehicle:
	{
		long player = local_player_get_player_index(0);
		long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *object = player_unit != NONE ? object_try_and_get(player_unit) : NULL;
		short slot;

		if (!object)
			return FALSE;
		*value = object->object.parent_object_index != NONE ? 1.0f : 0.0f;
		/* (co-op: any of the players) */
		for (slot = 1; slot < H3_COOP_MAXIMUM_PLAYERS && *value == 0.0f && h3_coop_active(); slot++)
		{
			long unit = player_slot_unit(slot);

			if (unit != NONE && object_get(unit)->object.parent_object_index != NONE)
				*value = 1.0f;
		}
		return TRUE;
	}
	case _h3s_device_group_get:
	{
		long group = expression_index(expression_at(argument));

		if (group < 0 || group >= H3S_MAXIMUM_DEVICE_GROUPS)
			return FALSE;
		/* (one the scripts never set - 010's dg_cov_dam_generator, which the player turns off at the dam's
		control: its initial value. A run on 010 waited on (<= (device_group_get dg_cov_dam_generator) 0) from 819 s to the end,
		"not known", and the pressed control toggled it from 0 to 1. HALO_H3_GROUP_INITIAL=0: not known, as before) */
		if (!h3s.group_known[group])
		{
			if (!group_initial_on() || !h3s.group_initial_known[group])
				return FALSE;
			*value = h3s.group_initial[group];
			return TRUE;
		}
		*value = h3s.group_value[group];
		return TRUE;
	}
	case _h3s_vehicle_test_seat_unit:
	case _h3s_unit_in_vehicle:
	case _h3s_vehicle_test_seat:
	{
		/* (h3 campaign: Sierra 117's end waits for the player in the dam's
		Pelican - a dropship, not made here -: a wait not known passes at once
		in play, and the mission was won as the dam's fight began. The player
		in no vehicle: false; in one: true, whichever it is) */
		unsigned char const *unit = expression_at(argument);
		long player = local_player_get_player_index(0);
		long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *object;

		/* (ODST: vehicle_test_seat_unit - its vehicle, seat and unit as vehicle_test_seat's. Not known, Oni Alpha
		Site's (sc130's) level_exit took the player to the Pelican and ended the level at its tick 8. Halo 3's
		files: not known, as before. HALO_ODST_SEAT_UNIT=0: not known) */
		if (function == _h3s_vehicle_test_seat_unit)
		{
			if (!h3s_odst || (HALO_ENV_TICK("HALO_ODST_SEAT_UNIT") && !atoi(HALO_ENV_TICK("HALO_ODST_SEAT_UNIT"))))
				return FALSE;
			function = _h3s_vehicle_test_seat;
		}
		if (function == _h3s_vehicle_test_seat)
		{
			unit = unit ? expression_at(expression_next(unit)) : NULL;
			unit = unit ? expression_at(expression_next(unit)) : NULL;
		}
		/* (player1..3 - co-op players this engine does not have -: in no seat; HALO_H3_COOP_SEATS=0: not known, as before) */
		if (unit && expression_is_other_player(unit, 0) && !(HALO_ENV_TICK("HALO_H3_COOP_SEATS") && !atoi(HALO_ENV_TICK("HALO_H3_COOP_SEATS"))))
		{
			*value = 0.0f;
			return TRUE;
		}
		/* (co-op: player1..3's own unit) */
		if (unit && expression_player_number(unit) > 0 && expression_is_player(unit, 0))
			player_unit = expression_player_unit(unit);
		if (!unit || !expression_is_player(unit, 0) || player_unit == NONE || !(object = object_try_and_get(player_unit)))
			return FALSE;
		*value = object->object.parent_object_index != NONE ? 1.0f : 0.0f;
		/* (aboard a Pelican stand-in - dropship_board_update -: in it. vehicle_test_seat yes for that
		Pelican only - not for a vehicle not known here -; unit_in_vehicle yes while aboard) */
		if (*value == 0.0f && dropship_aboard_is(NONE))
		{
			long vehicle = function == _h3s_vehicle_test_seat ? vehicle_of_expression(argument, NULL) : NONE;

			if (function == _h3s_unit_in_vehicle || (vehicle != NONE && dropship_aboard_is(vehicle)))
				*value = 1.0f;
			return TRUE;
		}
		/* (vehicle_test_seat(_list) of a vehicle made here: that vehicle, and the seat's kind - 040's
		factory_a_start waits for the player in intro_hog's gunner's seat; before, any vehicle passed.
		HALO_H3_SEAT_TEST_ANY=1: any vehicle, as before) */
		if (function == _h3s_vehicle_test_seat && *value != 0.0f && !(HALO_ENV_TICK("HALO_H3_SEAT_TEST_ANY") && atoi(HALO_ENV_TICK("HALO_H3_SEAT_TEST_ANY"))))
		{
			long vehicle = vehicle_of_expression(argument, NULL);
			unsigned char const *vehicle_e = expression_at(argument);
			unsigned char const *seat_e = vehicle_e ? expression_at(expression_next(vehicle_e)) : NULL;

			if (vehicle != NONE && vehicle_there(&h3sv.vehicles[vehicle]))
			{
				long parent = object->object.parent_object_index;

				if (parent != h3sv.vehicles[vehicle].object)
					*value = 0.0f;
				else if (seat_e && (get16(seat_e + 6) & 0xFF) == H3S_EXPRESSION_VALUE && expression_text(seat_e)[0] &&
					strcmp(expression_text(seat_e), "?"))
				{
					struct unit_definition *definition = unit_definition_get(object_get(parent)->definition_index);
					short seat = ((struct unit_datum *)object)->unit.parent_seat_index;

					if (seat >= 0 && seat < definition->unit.seats.count &&
						!vehicle_seat_is(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat), expression_text(seat_e)))
						*value = 0.0f;
				}
			}
		}
		return TRUE;
	}
	case _h3s_ai_combat_status:
	{
		/* (Halo 3's ai_combat_status - asleep 0, idle 1, alert 2, active 3,
		uninspected 4, definite 5, certain 6, visible 7, clear_los 8, dangerous 9 -
		from this engine's ai_status of the squads' actors: inactive 0,
		noncombat 1, guarding 2, searching 3, a definite target 4, a visible
		one 5, shooting 6. HALO_H3_COMBAT_STATUS=0: not known, as before) */
		static short const status_of[7] = { 0, 1, 2, 3, 5, 7, 8 };
		unsigned char const *ai = expression_at(argument);
		long squad;
		short best = 0;

		if ((HALO_ENV_TICK("HALO_H3_COMBAT_STATUS") && !atoi(HALO_ENV_TICK("HALO_H3_COMBAT_STATUS"))) || !ai ||
			(get16(ai + 6) & 0xFF) != H3S_EXPRESSION_VALUE)
			return FALSE;
		for (squad = 0; squad < h3s.squad_count; squad++)
		{
			struct h3s_squad const *q = &h3s.squads[squad];
			short status;

			if (!ai_value_names(get32(ai + 0x10), squad) || !q->placed || q->encounter == NONE || squad_living(squad) < 1)
				continue;
			status = ai_scripting_status((long)q->encounter);
			status = status_of[status < 0 ? 0 : status > 6 ? 6 : status];
			if (status > best)
				best = status;
		}
		*value = (float)best;
		return TRUE;
	}
	case _h3s_vignette_running:
		if (HALO_ENV_TICK("HALO_H3_COMBAT_STATUS") && !atoi(HALO_ENV_TICK("HALO_H3_COMBAT_STATUS")))
			return FALSE;
		*value = 0.0f;
		return TRUE;
	case _h3s_ai_task_count:
		/* (HALO_H3_TASK_COUNT=0: not known, as before) */
		if (HALO_ENV_TICK("HALO_H3_TASK_COUNT") && !atoi(HALO_ENV_TICK("HALO_H3_TASK_COUNT")))
			return FALSE;
		/* fall through */
	case _h3s_ai_living_count:
	case _h3s_ai_spawn_count:
	case _h3s_ai_living_fraction:
	{
		unsigned char const *ai = expression_at(argument);
		unsigned long ai_value;
		long squad, living = 0, spawned = 0;

		/* (a command script's (ai_get_squad ai_current_actor) and the like - only while its thread evaluates) */
		if (ai && h3s_current_squad != NONE && (get16(ai + 6) & 0xFF) != H3S_EXPRESSION_VALUE && (ai_value = ai_value_of(ai)) != 0)
			;
		/* (Firefight: a global holding an AI value - the scripts' ai_sur_wave_spawns, ai_sur_bonus_wave -: its value's count) */
		else if (ai && h3_survival_asked() && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_GLOBAL && (ai_value = ai_value_of(ai)) != 0)
			;
		else if (!ai || (get16(ai + 6) & 0xFF) != H3S_EXPRESSION_VALUE)
			return FALSE;
		else
			ai_value = get32(ai + 0x10);
		if (h3s_current_squad != NONE && !strcmp(expression_text(ai), "ai_current_actor"))
			ai_value = (1UL << 29) | (unsigned long)h3s_current_squad;
		/* (a task's value - its actors, the whole subtree's, as h3_ai_round1.c's task tree holds them) */
		{
			boolean h3_ai1_task_value(unsigned long ai_value, int what, float *value);

			if ((ai_value >> 29) == 5 && h3_ai1_task_value(ai_value, function == _h3s_ai_living_fraction ? 2 : function == _h3s_ai_spawn_count ? 1 : 0, value))
				return TRUE;
		}
		{
			long named = 0, real = 0;

			for (squad = 0; squad < h3s.squad_count; squad++)
			{
				if (ai_value_names(ai_value, squad))
				{
					named++;
					/* (a squad that is all vehicles': its vehicles made here - h3_campaign_vehicles.inc -, else not known) */
					if (h3s.squads[squad].vehicles && vehicles_squad_known(squad))
					{
						/* (a task count counts the crews - an empty Ghost is no actor. Counted: the squad's
						own living actors (vehicles_crewed), for ai_living_count, ai_living_fraction and ai_spawn_count too.
						HALO_H3_TASK_COUNT_CREWS=0: the vehicles, as before) */
						long n = vehicles_squad_count(squad);

						real++;
						living += n;
						spawned += crews_counted() && h3s.squads[squad].spawned > 0 ? h3s.squads[squad].spawned :
							n > 0 || h3s.squads[squad].created ? (n > 0 ? n : 1) : 0;
						continue;
					}
					if (h3s.squads[squad].vehicles)
						continue;
					real++;
					living += squad_living(squad);
					spawned += h3s.squads[squad].spawned;
				}
			}
			/* (squads that are all vehicles' - never made here -: not known) */
			if (named > 0 && real == 0)
				return FALSE;
		}
		*value = function == _h3s_ai_living_count || function == _h3s_ai_task_count ? (float)living : function == _h3s_ai_spawn_count ? (float)spawned :
			spawned > 0 ? (float)living / (float)spawned : 0.0f;
		return TRUE;
	}
	case _h3s_target_destroyed:
		/* (a giant made here: its engine destroyed. That giant's - the object named is a giant's body (100's
		cin_scarab_a / cin_scarab_b are crater_cov_scarab01's / 02's by their starting locations' giant body) -; a giant body
		not made yet: not destroyed; a name not a giant's: not known) */
		if (!h3sv.giant_count || !h3sv.on)
			return FALSE;
		{
			unsigned char const *object = expression_at(argument);
			char const *text = object ? expression_text(object) : "";
			long i, name = NONE, giant;

			for (i = 0; i < h3s.object_count && name == NONE; i++)
				if (!strcmp(h3s.objects[i].name, text))
					name = i;
			giant = giant_of_name(name);
			if (giant == NONE)
			{
				if (name != NONE && h3s.objects[name].type == 12)
				{
					*value = 0.0f;
					return TRUE;
				}
				for (i = 0; i < h3sv.giant_count && giant == NONE; i++)
					if (strstr(text, h3sv.giants[i].name) || strstr(text, "giant"))
						giant = -2;
				if (giant == NONE)
					return FALSE;
				/* (a giant's name not tied to a body: not destroyed - the earlier "any giant
				destroyed" answered for the wrong giant on a two-giant level. HALO_H3_GIANT_NAME_FALLBACK=1: as before) */
				*value = 0.0f;
				for (i = 0; i < h3sv.vehicle_count && HALO_ENV_TICK("HALO_H3_GIANT_NAME_FALLBACK") && atoi(HALO_ENV_TICK("HALO_H3_GIANT_NAME_FALLBACK")); i++)
					if (h3sv.vehicles[i].live && h3sv.vehicles[i].palette >= H3SV_GIANT_FIRST && h3sv.vehicles[i].gs.destroyed)
						*value = 1.0f;
				return TRUE;
			}
			*value = h3sv.vehicles[giant].gs.destroyed ? 1.0f : 0.0f;
		}
		return TRUE;
	case _h3s_noop:
	case _h3s_answer_zero:
		*value = 0.0f;
		return TRUE;
	case _h3s_vignette_time:
		*value = (float)vehicle_vignette_time(vehicle_of_expression(argument, NULL));
		return TRUE;
	case _h3s_playing_vignette:
	{
		/* (a vehicle flown to its vignette's anchor: playing while on its
		way; anything else plays none here) */
		long vehicle = vehicle_of_expression(argument, NULL);

		*value = vehicle != NONE && h3sv.vehicles[vehicle].live && h3sv.vehicles[vehicle].vignette && h3sv.vehicles[vehicle].flying ? 1.0f : 0.0f;
		return TRUE;
	}
	case _h3s_unit_has_weapon:
	{
		/* (the player's: a weapon he holds whose tag's last part is the
		weapon named's - this engine's made weapons keep Halo 3's names) */
		unsigned char const *unit = expression_at(argument);
		unsigned char const *weapon = unit ? expression_at(expression_next(unit)) : NULL;
		long player = local_player_get_player_index(0), u;
		char const *want, *slash;
		struct unit_datum *datum;
		short k;

		(void)player;
		if (!unit || !weapon || !expression_is_player(unit, 0) || (u = expression_player_unit(unit)) == NONE || !object_try_and_get(u))
			return FALSE;
		want = expression_text(weapon);
		slash = strrchr(want, '\\');
		want = slash ? slash + 1 : want;
		datum = unit_get(u);
		*value = 0.0f;
		for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT && want[0]; k++)
		{
			long w = datum->unit.weapon_object_indices[k];
			char const *name = w != NONE && object_try_and_get(w) ? tag_get_name(object_get(w)->definition_index) : NULL;

			if (name && strstr(name, want))
				*value = 1.0f;
		}
		return TRUE;
	}
	case _h3s_can_see:
	{
		/* (the player's sight: the flag or object within the angle of where
		he faces and 100 units; other objects not known) */
		unsigned char const *viewer = expression_at(argument);
		unsigned char const *target = viewer ? expression_at(expression_next(viewer)) : NULL;
		unsigned char const *angle = target ? expression_at(expression_next(target)) : NULL;
		unsigned char const *name = expression_at(get32(e + 0x10));
		long player = local_player_get_player_index(0), u;
		real_point3d eye, there;
		real_vector3d facing;
		float degrees = 30.0f, d[3], length;

		(void)player;
		if (!viewer || !target || !expression_is_player(viewer, 0) || (u = expression_player_unit(viewer)) == NONE || !object_try_and_get(u))
			return FALSE;
		/* (player1..3 in co-op: from where that one stands) */
		if (expression_player_number(viewer) > 0)
			object_get_origin(u, &eye);
		else if (!player_position(&eye))
			return FALSE;
		if (name && !strcmp(expression_text(name), "objects_can_see_flag"))
		{
			long flag = expression_index(target);

			if (flag < 0 || flag >= h3s.flag_count)
				return FALSE;
			there.x = h3s.flags[flag][0], there.y = h3s.flags[flag][1], there.z = h3s.flags[flag][2];
		}
		else if (!expression_object_position(target, &there))
			return FALSE;
		if (angle)
			evaluate(expression_next(target), &degrees, depth + 1);
		unit_get_aiming_vector(u, &facing);
		d[0] = there.x - eye.x, d[1] = there.y - eye.y, d[2] = there.z - eye.z;
		length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		*value = length < 100.0f && (length < 1.0f || (d[0] * facing.i + d[1] * facing.j + d[2] * facing.k) / length >=
			(float)cos(degrees * 0.0174533f)) ? 1.0f : 0.0f;
		return TRUE;
	}
	case _h3s_vehicle_get:
	{
		unsigned char const *ai = expression_at(argument);

		return ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE && vehicle_of_ai(get32(ai + 0x10), value);
	}
	case _h3s_game_difficulty:
	{
		/* (Halo 3's: easy 0, normal 1, heroic 2, legendary 3 - this engine's levels) */
		*value = (float)game_difficulty_level_get();
		return TRUE;
	}
	case _h3s_zero:
		*value = 0.0f;
		return TRUE;
	case _h3s_survival_enabled:
		/* (not known before: taken as true, so a campaign level's start went its Firefight way - h100's
		start woke h100_mission, never the drop pod's l100_mission. HALO_ODST_GP=0: as before) */
		if (!gp_on())
			return FALSE;
		*value = h3_survival_asked() ? 1.0f : 0.0f;
		return TRUE;
	case _h3s_gp_get:
	{
		long slot = gp_on() ? gp_slot(expression_at(argument)) : NONE;

		if (slot == NONE)
			return FALSE;
		*value = h3s_gp[slot].value;
		return TRUE;
	}
	case _h3s_current_zone_set:
		*value = (float)h3s.zone_set;
		return h3s.zone_set != NONE;
	case _h3s_insertion_point:
		*value = h3_insertion_asked() != NONE ? (float)h3_insertion_asked() : h3_survival_asked() ? (float)survival_insertion() : 0.0f;
		return TRUE;
	case _h3s_one:
		*value = 1.0f;
		return TRUE;
	case _h3s_coop:
		*value = h3_coop_active() ? 1.0f : 0.0f;
		return TRUE;
	case _h3s_coop_count:
		*value = (float)h3_coop_player_count();
		return TRUE;
	default:
		return FALSE;
	}
}

/* ---------- private code: the playthrough harness's state and log

HALO_H3_RUN=fast (tools/h3run.sh): a mission played with no one at the
pad, as Halo 2's "@h2run fast" plays its own - see run_update */

static struct
{
	int mode;               /* 0 off, 1 fast */
	boolean began, shots, passive;
	boolean hold;           /* a wait on what is not known here stands until the harness passes it */
	long limit;             /* the mission's ticks before the run gives up */
	long last_step, last_move, last_progress_clock, enemies_since, fight_shot_for, last_cheat;
	unsigned long last_progress;
	long moves, kills, squad_kills, forced, forced_unknown, zone_assists, rescues, fights, shot_count;
	long pending_volume, pending_made;  /* (a move into another structure BSP: stood on its ground on arrival) */
	boolean chained_for_won;            /* (HALO_H3_RUN_CHAIN: this mission's summary written, the next to come) */
	long in_vehicle_since;              /* (1b: the player put in a vehicle, NONE not) */
	char chained_map[64];
	real_point3d target;
	long target_volume;
	unsigned char visited[H3S_MAXIMUM_VOLUMES];
	long tried[64];
	int tried_next;
} h3r;

/* a script's unit_kill of the play harness's deathless player, put back by campaign_kills_update (the script's name) */
static char const *campaign_script_kill;

static boolean run_thread_counts(struct h3s_script const *t);
/* (the fork: the falls from the last move's place rescued so far) */
static long h3r_rescue_volume = NONE;
static int h3r_rescues_here;

/* a line of the run's timeline (the game's log: "h3 run: <seconds> <kind>: ..") */
static void run_event(char const *kind, char const *format, ...)
{
	char text[1000];
	va_list arguments;

	/* (before the harness's first tick - the scripts run first on tick 1 - events were dropped: 050's
	gs_door_positions set the warehouse doors at tick 1 (gs_wt_doors, gs_wh_doors: HALO_H3_CALL_LOG shows both called with
	their steps), the set was not logged, and its "once per value" mark kept every later set of the same value silent - the
	doors looked never set. Now written whenever HALO_H3_RUN asks for a harness) */
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_RUN") && (!strncmp(getenv("HALO_H3_RUN"), "fast", 4) || !strncmp(getenv("HALO_H3_RUN"), "play", 4));
	if (!h3r.mode && !wanted)
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	platform_log("h3 run: %7.1f %s: %s", (double)h3s.clock / 30.0, kind, text);
}

/* the first thing in an expression the walker has no answer for: a
function's or a global's name (NULL: none found) */
static char const *unknown_name(unsigned long datum, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;

	if (!e || depth > 12)
		return NULL;
	switch (get16(e + 6) & 0xFF)
	{
	case H3S_EXPRESSION_GLOBAL:
	{
		unsigned long index = get32(e + 0x10);

		float ignored;

		if (index >= (unsigned long)h3s.global_count && evaluate(datum, &ignored, 0))
			return NULL;
		return index < (unsigned long)h3s.global_count && (!h3s.globals[index].known || h3s.globals[index].unknowable) ?
			h3s.globals[index].name : index >= (unsigned long)h3s.global_count ? (expression_text(e)[0] ? expression_text(e) : "(an engine global)") : NULL;
	}
	case H3S_EXPRESSION_SCRIPT:
	{
		long script = expression_script(e);

		return script != NONE ? unknown_name(h3s.scripts[script].root, depth + 1) : NULL;
	}
	case H3S_EXPRESSION_GROUP:
		break;
	default:
		return NULL;
	}
	{
		short function = group_function(e, &argument);
		unsigned char const *name = expression_at(get32(e + 0x10));

		if (function == _h3s_unknown)
			return name ? expression_text(name) : "?";
		if (function == _h3s_volume_test_players || function == _h3s_game_difficulty)
			return NULL;
		for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
		{
			char const *found = unknown_name(argument, depth + 1);

			if (found)
				return found;
		}
	}
	return NULL;
}

/* a wait passed because its value is not known here: counted by what was not known */
static void unknown_tally(unsigned long datum)
{
	char const *name = unknown_name(datum, 0);
	long i;

	h3s.unknown_waits++;
	if (!name)
		name = "(a value)";
	for (i = 0; i < H3S_MAXIMUM_UNKNOWN_NAMES; i++)
	{
		if (!h3s.unknown_names[i].name[0])
			snprintf(h3s.unknown_names[i].name, sizeof(h3s.unknown_names[i].name), "%s", name);
		if (!strcmp(h3s.unknown_names[i].name, name))
		{
			h3s.unknown_names[i].count++;
			return;
		}
	}
}

/* ---------- private code: a script's steps */

static long step_add(short kind, long a, long b)
{
	if (h3s.step_count >= H3S_MAXIMUM_STEPS)
		return H3S_MAXIMUM_STEPS - 1;
	h3s.steps[h3s.step_count].kind = kind;
	h3s.steps[h3s.step_count].a = a;
	h3s.steps[h3s.step_count].b = b;
	return h3s.step_count++;
}

/* a statement's steps appended */
static void flatten(unsigned long datum, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 64)
		return;
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_SCRIPT)
	{
		long script = expression_script(e);

		/* (b: the call, its arguments the script's parameters) */
		if (script != NONE && h3s.scripts[script].type == 3)
			step_add(_step_call, script, (long)datum);
		return;
	}
	if (!expression_is_group(e))
		return;
	function = group_function(e, &argument);
	switch (function)
	{
	case _h3s_begin:
		for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
			flatten(argument, depth + 1);
		break;
	case _h3s_if:
	{
		unsigned char const *condition = expression_at(argument);
		unsigned long then_datum = condition ? expression_next(condition) : 0xFFFFFFFFUL;
		unsigned char const *then_expression = expression_at(then_datum);
		long skip, over;

		if (!condition || !then_expression)
			break;
		skip = step_add(_step_jump_unless, 0, (long)argument);
		flatten(then_datum, depth + 1);
		if (expression_at(expression_next(then_expression)))
		{
			over = step_add(_step_jump, 0, 0);
			h3s.steps[skip].a = h3s.step_count;
			flatten(expression_next(then_expression), depth + 1);
			h3s.steps[over].a = h3s.step_count;
		}
		else
			h3s.steps[skip].a = h3s.step_count;
		break;
	}
	case _h3s_sleep_until:
	{
		/* (a condition that is a begin: its statements once, its last
		expression the condition - a loop's body runs once here) */
		unsigned char const *condition = expression_at(argument);
		unsigned long inner;
		/* (its period, then its timeout: ticks after which it passes anyway) */
		unsigned char const *period = condition ? expression_at(expression_next(condition)) : NULL;
		unsigned long timeout = period ? expression_next(period) : 0xFFFFFFFFUL;

		if (!condition)
			break;
		if (!expression_at(timeout) || (getenv("HALO_H3_WAIT_TIMEOUTS") && !atoi(getenv("HALO_H3_WAIT_TIMEOUTS"))))
			timeout = 0xFFFFFFFFUL;
		/* (a begin that sets a global - 040's truth_flicker counts its flickers in g_truth_count until it sets
		g_truth - is the condition whole: evaluate does its sets at each test; flattened, they ran once and the wait never
		passed. HALO_H3_WAIT_SETS=0: flattened, as before) */
		/* (a begin that sets a global - 040's truth_flicker: show, sleep 4-15 ticks, hide, count, set
		g_truth at the limit, test g_truth - is a loop of the waiting thread: its statements as steps, its last expression
		tested, then the sleep_until's period (30 ticks when none: "checking once per second unless a different number of
		ticks is specified") and again. Evaluating the begin whole at every test ran its sets each time. A timeout of such a
		wait is not kept (none of the nine missions' begins with sets has one: logged if met). HALO_H3_WAIT_SETS=0: flattened
		once) */
		/* (Firefight: its scripts' loops are sleep_untils on a begin of calls - a set, a wave, the bonus round's refills -: every
		such begin is a loop of its thread there, whatever its statements are) */
		if (expression_is_group(condition) && group_function(condition, &inner) == _h3s_begin &&
			(begin_sets(argument) || (h3_survival_asked() && begin_statements(argument) > 1)) &&
			!(getenv("HALO_H3_WAIT_SETS") && !atoi(getenv("HALO_H3_WAIT_SETS"))))
		{
			long top = h3s.step_count, skip, over;
			unsigned long last = 0xFFFFFFFFUL;

			for (; inner != 0xFFFFFFFFUL && expression_at(inner); inner = expression_next(expression_at(inner)))
			{
				if (last != 0xFFFFFFFFUL)
					flatten(last, depth + 1);
				last = inner;
			}
			if (last == 0xFFFFFFFFUL)
				break;
			if (timeout != 0xFFFFFFFFUL)
				platform_log("h3 campaign: a sleep_until on a begin that sets has a timeout: not kept");
			skip = step_add(_step_jump_unless, 0, (long)last);
			over = step_add(_step_jump, 0, 0);
			if (skip >= 0)
				h3s.steps[skip].a = h3s.step_count;
			step_add(_step_sleep, period ? (long)expression_next(condition) : (long)0xFFFFFFFFUL, 30);
			step_add(_step_jump, top, 0);
			if (over >= 0)
				h3s.steps[over].a = h3s.step_count;
			break;
		}
		while (expression_is_group(condition) && group_function(condition, &inner) == _h3s_begin)
		{
			unsigned long last = 0xFFFFFFFFUL;

			for (; inner != 0xFFFFFFFFUL && expression_at(inner); inner = expression_next(expression_at(inner)))
			{
				if (last != 0xFFFFFFFFUL)
					flatten(last, depth + 1);
				last = inner;
			}
			if (last == 0xFFFFFFFFUL)
				break;
			argument = last;
			condition = expression_at(argument);
		}
		step_add(_step_wait, (long)argument, (long)timeout);
		break;
	}
	case _h3s_game_won:
		step_add(_step_won, 0, 0);
		break;
	case _h3s_zone_volume_enable:
	{
		unsigned char const *name = expression_at(argument);

		if (name && expression_at(expression_next(name)))
			step_add(_step_zone_volume, (long)argument, (long)expression_next(name));
		break;
	}
	case _h3s_bink_on:
	case _h3s_bink_off:
		step_add(_step_bink, function == _h3s_bink_on, 0);
		break;
	case _h3s_camera_set:
	{
		unsigned char const *point = expression_at(argument);
		long index = expression_index(point);

		if (point && index >= 0 && index < h3cam.point_count)
			step_add(_step_camera, index, (long)expression_next(point));
		break;
	}
	case _h3s_camera_control:
		if (expression_at(argument))
			step_add(_step_camera, NONE, (long)argument);
		break;
	case _h3s_text_title:
	case _h3s_text_line:
	case _h3s_objectives_show:
	case _h3s_objectives_finish:
	case _h3s_objectives_clear:
	case _h3s_nav_point_on:
	case _h3s_nav_point_off:
		step_add(_step_text, function, (long)argument);
		break;
	case _h3s_device_set_position:
	{
		unsigned char const *device = expression_at(argument);
		unsigned char const *head = expression_at(get32(e + 0x10));
		char const *text = head ? expression_text(head) : "";
		/* (_immediate jumps - bit 16 -; device_animate_position's third argument is its time - bit 17) */
		long kind = strstr(text, "_immediate") ? (1L << 16) : strstr(text, "animate") ? (1L << 17) : 0;

		if (device && (get16(device + 6) & 0xFF) == H3S_EXPRESSION_VALUE && expression_at(expression_next(device)))
			step_add(_step_device, (long)(get32(device + 0x10) & 0xFFFF) | kind, (long)expression_next(device));
		/* (a device set with no step was silent) */
		else
			platform_log("h3 campaign: %s %s: no step (its device is %s, kind %d)", text, device ? expression_text(device) : "?",
				device ? "not a value" : "missing", device ? (int)(get16(device + 6) & 0xFF) : -1);
		break;
	}
	case _h3s_object_create:
	case _h3s_object_destroy:
	{
		long index = expression_index(expression_at(argument));

		if (index >= 0 && index < h3s.object_count)
			step_add(_step_object, index, function == _h3s_object_create ? H3S_OBJECT_DO_CREATE : H3S_OBJECT_DO_DESTROY);
		break;
	}
	case _h3s_unit_add_equipment:
	{
		/* ((unit_add_equipment UNIT PROFILE RESET ..) - 020's Crow's Nest starts the player unarmed and gives him
		chief_insertion; 040, 050, 120 the same way. The player's only: the profile's index is the scenario's, and this
		level's starting profiles are Halo 3's in its order (h3_level.c). Another unit's (070's Guilty Spark): nothing, as
		before. HALO_H3_ADD_EQUIPMENT=0: nothing, as before) */
		unsigned char const *unit = expression_at(argument);
		unsigned char const *profile = unit ? expression_at(expression_next(unit)) : NULL;
		long index = profile ? expression_index(profile) : NONE;

		/* (co-op: player1..3's - and (players) every player's -, the player's number over the profile's: equipment_step) */
		if (unit && expression_is_player(unit, 0) && index >= 0 && index < 0x10000 && !(getenv("HALO_H3_ADD_EQUIPMENT") && !atoi(getenv("HALO_H3_ADD_EQUIPMENT"))))
			step_add(_step_equipment, index | (h3_coop_active() ? (long)expression_player_slot(unit, 0) << 16 : 0L),
				expression_at(expression_next(profile)) ? (long)expression_next(profile) : (long)0xFFFFFFFFUL);
		break;
	}
	case _h3s_object_set_shield:
	{
		unsigned char const *object = expression_at(argument);
		long index = expression_index(object);

		if (object && index >= 0 && index < h3s.object_count && expression_at(expression_next(object)))
			step_add(_step_shield, index, (long)expression_next(object));
		break;
	}
	case _h3s_object_create_folder:
	case _h3s_object_destroy_folder:
	{
		long folder = expression_index(expression_at(argument));

		if (folder >= 0)
			step_add(_step_object, folder, function == _h3s_object_create_folder ? H3S_OBJECT_DO_CREATE_FOLDER : H3S_OBJECT_DO_DESTROY_FOLDER);
		break;
	}
	case _h3s_object_create_containing:
	case _h3s_object_destroy_containing:
		if (expression_at(argument))
			step_add(_step_object, (long)argument, function == _h3s_object_create_containing ? H3S_OBJECT_DO_CREATE_CONTAINING :
				H3S_OBJECT_DO_DESTROY_CONTAINING);
		break;
	case _h3s_vignette:
	case _h3s_vignette_loop:
	{
		/* (its object, its graph, its animation, interpolation, its anchor:
		a cutscene flag) */
		unsigned char const *object = expression_at(argument);
		unsigned long at = object ? expression_next(object) : 0xFFFFFFFFUL;
		int k;
		long flag;

		for (k = 0; k < 3 && at != 0xFFFFFFFFUL && expression_at(at); k++)
			at = expression_next(expression_at(at));
		flag = expression_index(expression_at(at));
		if (object && flag >= 0 && flag < h3s.flag_count && !(getenv("HALO_H3_VIGNETTES") && !atoi(getenv("HALO_H3_VIGNETTES"))))
			step_add(_step_vignette, (long)argument, flag | (function == _h3s_vignette_loop ? H3SV_VIGNETTE_LOOP : 0));
		break;
	}
	case _h3s_object_teleport:
	{
		/* (the player only - (player0), (unit (player0)): the other players'
		are co-op's, and other objects are not made here) */
		unsigned char const *object = expression_at(argument);
		long flag = object ? expression_index(expression_at(expression_next(object))) : NONE;
		unsigned char const *name = object && expression_is_group(object) ? expression_at(get32(object + 0x10)) : NULL;
		long script = object ? expression_script(object) : NONE;
		boolean player0 = script != NONE ? expression_is_player(object, 0) :
			name && !strcmp(expression_text(name), "unit") && expression_is_player(object, 0) &&
			expression_script(expression_at(expression_next(name))) != NONE;

		/* (co-op: player1..3 too, each to its own flag) */
		if (player0 && flag >= 0 && flag < h3s.flag_count)
			step_add(_step_teleport, flag, expression_player_number(object));
		break;
	}
	case _h3s_reserve_seat:
	{
		unsigned char const *vehicle = expression_at(argument);

		if (vehicle && expression_at(expression_next(vehicle)))
			step_add(_step_reserve_seat, (long)argument, (long)expression_next(vehicle));
		break;
	}
	case _h3s_device_flag:
	{
		unsigned char const *head = expression_at(get32(e + 0x10));
		unsigned char const *device = expression_at(argument);
		char const *text = head ? expression_text(head) : "";
		long index = expression_index(device), which = strstr(text, "power") ? 1 : strstr(text, "operates") ? 2 : 3;
		unsigned char const *raw = (argument & 0xFFFF) < (unsigned long)h3s.expression_count ?
			h3s.expressions + H3S_EXPRESSION_SIZE * (argument & 0xFFFF) : NULL;

		/* (the device a static script's parameter - 070's reactivate_door machine_door -: the parameter's
		expression kept and bound when the step runs, in the call's frame. A static script's steps are made once, at its first
		call, before that call's frame is entered, so the device was never bound and no step was made: 070_load_zone_set's
		(reactivate_door bb_player_door) did nothing, the door stayed unpowered and 070vd_scarab_over_wall_intro waited on it
		for good (t11b-070). HALO_H3_DEVICE_FLAG_PARAMETER=0: as before) */
		if (raw && (get16(raw + 6) & 0xFF) == H3S_EXPRESSION_PARAMETER && device && expression_at(expression_next(device)) &&
			!(getenv("HALO_H3_DEVICE_FLAG_PARAMETER") && !atoi(getenv("HALO_H3_DEVICE_FLAG_PARAMETER"))))
		{
			step_add(_step_device_flag, (long)(argument & 0xFFFF) | (which << 16) | (1L << 20), (long)expression_next(device));
			break;
		}
		if (index >= 0 && index < H3S_MAXIMUM_DEVICES && expression_at(expression_next(device)))
			step_add(_step_device_flag, index | (which << 16), (long)expression_next(device));
		break;
	}
	case _h3s_gp_set:
	{
		unsigned char const *name = expression_at(argument);
		long slot = gp_on() ? gp_slot(name) : NONE;

		if (slot != NONE && expression_at(expression_next(name)))
			step_add(_step_gp, slot, (long)expression_next(name));
		break;
	}
	case _h3s_kill_volume:
	{
		unsigned char const *head = expression_at(get32(e + 0x10));
		long index = expression_index(expression_at(argument));

		if (index >= 0 && index < H3S_MAXIMUM_VOLUMES)
			step_add(_step_kill_volume, index, head && strstr(expression_text(head), "enable") ? 1 : 0);
		break;
	}
	case _h3s_device_group_set:
	{
		unsigned char const *device = expression_at(argument);
		unsigned char const *group = device ? expression_at(expression_next(device)) : NULL;
		long index = expression_index(group);

		unsigned char const *head = expression_at(get32(e + 0x10));

		if (index >= 0 && index < H3S_MAXIMUM_DEVICE_GROUPS && expression_at(expression_next(group)))
			step_add(_step_device_group, index | (head && strstr(expression_text(head), "_immediate") ? (1L << 16) : 0), (long)expression_next(group));
		break;
	}
	case _h3s_game_save:
	{
		unsigned char const *name = expression_at(get32(e + 0x10));

		step_add(_step_save, name && strcmp(expression_text(name), "game_save") ? 1 : 0, 0);
		break;
	}
	case _h3s_ai_grenades:
		/* Sierra 117 turns the AI's grenades off on easy and normal
		as it starts ("(if (<= (game_difficulty_get) normal) .. (ai_grenades 0))")
		and on again at the substation; not walked, they were always on */
		step_add(_step_ai_grenades, (long)argument, 0);
		break;
	case _h3s_ai_set_objective:
	{
		/* (the squads an AI value names put under another objective: what a
		task's count is taken over) */
		unsigned char const *ai = expression_at(argument);
		unsigned char const *objective = ai ? expression_at(expression_next(ai)) : NULL;
		long index = objective ? objective_by_name(expression_text(objective)) : NONE;

		if (ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE && objective)
			step_add(_step_objective, (long)get32(ai + 0x10), index);
		break;
	}
	case _h3s_sleep:
		step_add(_step_sleep, (long)argument, 0);
		break;
	case _h3s_sleep_forever:
		/* (alone: this one ends - a continuous one dormant until a wake. With a script named, that
		script is put to sleep for ever - it was not walked, so a continuous script the mission stops, a kill watcher, ran on) */
		if (!expression_at(argument))
			step_add(_step_end, 0, 1);
		else
		{
			unsigned char const *script = expression_at(argument);

			if ((get16(script + 6) & 0xFF) != H3S_EXPRESSION_GLOBAL && !(getenv("HALO_H3_SLEEP_NAMED") && !atoi(getenv("HALO_H3_SLEEP_NAMED"))))
				step_add(_step_sleep_other, (long)(get32(script + 0x10) & 0xFFFF), 0);
		}
		break;
	case _h3s_wake:
	{
		unsigned char const *script = expression_at(argument);

		if (script)
			step_add(_step_wake, (long)(get32(script + 0x10) & 0xFFFF), 0);
		break;
	}
	case _h3s_set:
	{
		unsigned char const *global = expression_at(argument);

		if (global && (get16(global + 6) & 0xFF) == H3S_EXPRESSION_GLOBAL)
			step_add(_step_set, (long)get32(global + 0x10), (long)expression_next(global));
		break;
	}
	case _h3s_ai_allegiance:
	{
		/* (Halo 3's teams are this engine's by number: player 1, human 2,
		covenant 3, flood 4, sentinel 5 - those past its ten left out) */
		unsigned char const *first = expression_at(argument);
		unsigned char const *second = first ? expression_at(expression_next(first)) : NULL;
		float a, b;

		/* (Halo 3's covenant team is the Elites' - the Arbiter's -,
		its prophet team the Brutes' Covenant; this engine has the Arbiter and
		his Elites on the human team and the Brutes' on the covenant team
		(h3_characters.c): a script's covenant the human team, its prophet the
		covenant. Sierra 117's "ai_allegiance covenant player" made the Brutes'
		Covenant the player's allies, hidden until now by the level made again
		on each BSP, which let it go. HALO_H3_ALLEGIANCE_MAP=0: by number, as before) */
		if (first && second && literal_number(first, &a) && literal_number(second, &b) && a >= 0.0f && a < 10.0f && b >= 0.0f && b < 10.0f)
		{
			long ta = (long)a, tb = (long)b;

			if (!(getenv("HALO_H3_ALLEGIANCE_MAP") && !atoi(getenv("HALO_H3_ALLEGIANCE_MAP"))))
			{
				ta = ta == 3 ? 2 : ta == 7 ? 3 : ta;
				tb = tb == 3 ? 2 : tb == 7 ? 3 : tb;
			}
			if (ta != tb)
				step_add(_step_allegiance, ta, tb);
		}
		break;
	}
	case _h3s_switch_zone_set:
	{
		unsigned char const *set = expression_at(argument);

		if (set && (get16(set + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
			step_add(_step_zone_set, (long)(short)(get32(set + 0x10) & 0xFFFF), 0);
		break;
	}
	case _h3s_cs_fly:
	{
		unsigned char const *point = expression_at(argument);
		long index = point && (get16(point + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? point_named(expression_text(point)) : NONE;
		unsigned char const *tolerance = point ? expression_at(expression_next(point)) : NULL;
		unsigned char const *name = expression_at(get32(e + 0x10));

		/* (cs_fly_to_and_face's second is where it faces: no tolerance) */
		if (name && strstr(expression_text(name), "_and_face"))
			tolerance = NULL;
		if (index != NONE)
			step_add(_step_fly, index, tolerance && (get16(tolerance + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? (long)expression_next(point) : -1);
		break;
	}
	case _h3s_cs_speed:
		if (expression_at(argument))
			step_add(_step_speed, (long)argument, 0);
		break;
	case _h3s_ai_vehicle_exit:
		/* (its AI resolved as it runs: a global the scripts set) */
		if (expression_at(argument))
			step_add(_step_ai_vehicle_exit, (long)argument, 0);
		break;
	case _h3s_unit_kill:
		if (expression_at(argument))
			step_add(_step_unit_kill, (long)argument, 0);
		break;
	case _h3s_unit_exit_vehicle:
		if (expression_at(argument) && expression_is_player(expression_at(argument), 0))
			step_add(_step_player_exit, expression_player_number(expression_at(argument)), 0);
		break;
	case _h3s_volume_teleport:
	{
		unsigned char const *volume = expression_at(argument);
		long v = expression_index(volume), flag = volume ? expression_index(expression_at(expression_next(volume))) : NONE;

		if (v >= 0 && v < h3s.volume_count && flag >= 0 && flag < h3s.flag_count)
			step_add(_step_volume_teleport, v, flag);
		break;
	}
	case _h3s_teleport_ai_point:
	{
		unsigned char const *object = expression_at(argument);
		unsigned char const *point = object ? expression_at(expression_next(object)) : NULL;
		long index = point && (get16(point + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? point_named(expression_text(point)) : NONE;

		if (object && expression_is_player(object, 0) && index != NONE)
			step_add(_step_ai_point_teleport, index, expression_player_number(object));
		break;
	}
	case _h3s_vehicle_unload:
	case _h3s_vehicle_load_magic:
	{
		unsigned char const *vehicle = expression_at(argument);

		if (vehicle && expression_at(expression_next(vehicle)))
			step_add(function == _h3s_vehicle_unload ? _step_unload : _step_load, (long)argument, (long)expression_next(vehicle));
		break;
	}
	case _h3s_ai_vehicle_enter:
		if (expression_at(argument))
			step_add(_step_enter, (long)argument, 0);
		break;
	case _h3s_cannot_die:
		if (expression_at(argument) && cannot_die_walked())
			step_add(_step_cannot_die, (long)argument, (long)expression_next(expression_at(argument)));
		break;
	case _h3s_take_damage:
		if (expression_at(argument) && cannot_die_walked())
			step_add(_step_take_damage, (long)argument, strcmp(expression_text(expression_at(get32(e + 0x10))), "object_can_take_damage") ? 0 : 1);
		break;
	case _h3s_cs_run:
	{
		unsigned char const *ai = expression_at(argument);
		unsigned char const *script = ai ? expression_at(expression_next(ai)) : NULL;
		long index = script ? (long)(get32(script + 0x10) & 0xFFFF) : NONE;

		if (script && (index < 0 || index >= h3s.script_count || h3s.scripts[index].type != 4))
		{
			long k;

			for (k = 0, index = NONE; k < h3s.script_count && index == NONE; k++)
				if (!strcmp(h3s.scripts[k].name, expression_text(script)))
					index = k;
		}
		if (ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE && index != NONE)
			step_add(_step_cs_run, (long)get32(ai + 0x10), index);
		break;
	}
	case _h3s_ai_place:
	case _h3s_ai_erase:
	case _h3s_ai_kill:
	{
		unsigned char const *ai = expression_at(argument);
		unsigned char const *current = ai && expression_is_group(ai) ? expression_at(get32(ai + 0x10)) : NULL;

		/* (ai_erase ai_current_squad: the command script's squad) */
		if (current && function != _h3s_ai_place && (!strcmp(expression_text(current), "ai_current_squad") ||
			!strcmp(expression_text(current), "ai_current_actor") || (!strcmp(expression_text(current), "ai_get_squad") &&
			expression_at(expression_next(current)) && expression_is_group(expression_at(expression_next(current))))))
		{
			step_add(_step_erase_current, function == _h3s_ai_kill, 0);
		}
		if (ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
		{
			step_add(function == _h3s_ai_place ? _step_place : function == _h3s_ai_erase ? _step_erase : _step_kill,
				(long)get32(ai + 0x10), 0);
		}
		break;
	}
	default:
	{
		/* (the sound calls played - h3_sound1.c; a step that takes no time) */
		unsigned char const *name = expression_at(get32(e + 0x10));

		if (function == _h3s_unknown && name && h3_sound1_script_function(expression_text(name)))
			step_add(_step_sound, (long)datum, 0);
		/* (Firefight: the survival functions that do something - h3_survival.c) */
		else if (function == _h3s_unknown && name && h3_survival_asked() && h3_survival_names(expression_text(name)))
			step_add(_step_survival, (long)datum, 0);
		else if (function == _h3s_unknown && name && h3_survival_asked() && !strncmp(expression_text(name), "ai_place_wave", 13))
			step_add(_step_wave, (long)datum, 0);
		else if (function == _h3s_unknown && name && h3_survival_asked() && !strcmp(expression_text(name), "ai_reset_objective"))
			step_add(_step_objective_reset, (long)datum, 0);
		/* (h3-ai2 step 5, spec h3/ai-perception.md P-6: ai_disregard of AI - The Ark's camp ignoring the player's allies;
		walked only with HALO_H3_AI2_TARGETS on, else passed over as before) */
		else if (function == _h3s_unknown && expression_at(get32(e + 0x10)) && !strcmp(expression_text(expression_at(get32(e + 0x10))), "ai_disregard") &&
			__extension__ ({ boolean h3_ai2_switch(int step); h3_ai2_switch(4); }) && argument != 0xFFFFFFFFUL && expression_at(argument))
		{
			step_add(_step_disregard, (long)argument, (long)expression_next(expression_at(argument)));
		}
		/* (ai_migrate - the source squad goes under the target squad's objective (The
		Ark's LZ ODSTs into obj_b1_allies, whose tasks take them to the bowl edge); walked only with HALO_H3_AI3_EXIT on) */
		else if (function == _h3s_unknown && expression_at(get32(e + 0x10)) && !strcmp(expression_text(expression_at(get32(e + 0x10))), "ai_migrate") &&
			__extension__ ({ boolean h3_ai2_switch(int step); h3_ai2_switch(12); }) && argument != 0xFFFFFFFFUL && expression_at(argument))
		{
			step_add(_step_migrate, (long)argument, (long)expression_next(expression_at(argument)));
		}
		break;
	}
	}
}

/* every global a script's tree sets counted (counts: one a global) */
static void sets_count(unsigned long datum, long *counts, int depth)
{
	unsigned char const *e = expression_at(datum);

	for (; e && depth < 80; datum = expression_next(e), e = expression_at(datum))
	{
		unsigned long argument;
		unsigned char const *name, *global;

		if ((get16(e + 6) & 0xFF) != H3S_EXPRESSION_GROUP && (get16(e + 6) & 0xFF) != H3S_EXPRESSION_SCRIPT)
		{
			if (depth == 0)
				break;
			continue;
		}
		name = expression_at(get32(e + 0x10));
		argument = name ? expression_next(name) : 0xFFFFFFFFUL;
		if (expression_is_group(e) && group_function(e, &argument) == _h3s_set && (global = expression_at(argument)) != NULL &&
			(get16(global + 6) & 0xFF) == H3S_EXPRESSION_GLOBAL && get32(global + 0x10) < (unsigned long)h3s.global_count)
		{
			counts[get32(global + 0x10)]++;
		}
		sets_count(argument, counts, depth + 1);
		if (depth == 0)
			break;
	}
}

static void script_flatten(long script)
{
	struct h3s_script *s = &h3s.scripts[script];

	if (s->first_step != NONE)
		return;
	s->first_step = h3s.step_count;
	flatten(s->root, 0);
	step_add(_step_end, 0, 0);
}

/* a static script with parameters made into steps for this call: its call site and the arguments the call passed
(already bound through the caller's frames) - the steps made once per such set and kept; NONE when the script has no parameters
(made once, script_flatten) or the table is full */
enum { H3S_CALL_STEP_SETS = 1024 };
static struct { long script; unsigned long call; unsigned long arguments[H3S_MAXIMUM_PARAMETERS]; long first; } h3s_call_steps[H3S_CALL_STEP_SETS];
static long h3s_call_step_count;

static long static_call_steps(struct h3s_script *thread, long script, unsigned long call)
{
	static int off = -1;
	struct h3s_script const *callee;
	long k, first;

	if (off < 0)
		off = getenv("HALO_H3_PARAMETER_STEPS") && !atoi(getenv("HALO_H3_PARAMETER_STEPS"));
	if (off || script < 0 || script >= h3s.script_count || thread->depth >= H3S_CALL_DEPTH)
		return NONE;
	callee = &h3s.scripts[script];
	if (callee->parameter_count <= 0 || callee->type != 3)
		return NONE;
	for (k = 0; k < h3s_call_step_count; k++)
		if (h3s_call_steps[k].script == script && h3s_call_steps[k].call == call &&
			!memcmp(h3s_call_steps[k].arguments, thread->arguments[thread->depth], sizeof(h3s_call_steps[k].arguments)))
			return h3s_call_steps[k].first;
	if (h3s_call_step_count >= H3S_CALL_STEP_SETS)
		return NONE;
	/* (made inside the call's frame: its parameters read this call's arguments) */
	thread->depth++;
	first = h3s.step_count;
	flatten(callee->root, 0);
	step_add(_step_end, 0, 0);
	thread->depth--;
	k = h3s_call_step_count++;
	h3s_call_steps[k].script = script;
	h3s_call_steps[k].call = call;
	memcpy(h3s_call_steps[k].arguments, thread->arguments[thread->depth], sizeof(h3s_call_steps[k].arguments));
	h3s_call_steps[k].first = first;
	return first;
}

/* a "when safe" checkpoint's wait: each half second it is pending, which of the engine's own
safety tests (game_safe_to_save's, in its order) says no, counted; logged when the save is made, when another is asked, or every
8 s while none is - so a run shows why a checkpoint did not come (one run on 010: none for 92 s with six asked) */
static struct { boolean pending; long since, checks, reasons[9]; char who[32]; } h3s_safe_wait;
static char const *const h3s_safe_reason_names[9] = { "enemies see him", "dangerous projectiles near", "dangerous items near",
	"dangerous effects near", "a unit dangerous", "a player in the air", "a player dead", "a vehicle moving near", "safe" };

static void safe_wait_report(char const *how)
{
	char text[400];
	int used = 0, k;

	if (!h3s_safe_wait.pending)
		return;
	text[0] = 0;
	for (k = 0; k < 9; k++)
		if (h3s_safe_wait.reasons[k])
			used += snprintf(text + used, sizeof(text) - used, "%s%s %ld", used ? ", " : "", h3s_safe_reason_names[k], h3s_safe_wait.reasons[k]);
	/* (a revert puts the clock back: "asked before the revert") */
	if (h3s.clock >= h3s_safe_wait.since)
		run_event("save", "the safe checkpoint %s asked %.1f s ago: %s; of %ld checks: %s", h3s_safe_wait.who,
			(h3s.clock - h3s_safe_wait.since) / 30.0f, how, h3s_safe_wait.checks, used ? text : "none made");
	else
		run_event("save", "the safe checkpoint %s asked before the revert: %s; of %ld checks: %s", h3s_safe_wait.who, how,
			h3s_safe_wait.checks, used ? text : "none made");
	memset(h3s_safe_wait.reasons, 0, sizeof(h3s_safe_wait.reasons));
	h3s_safe_wait.checks = 0;
}

static void safe_wait_update(void)
{
	boolean ai_enemies_can_see_player(void), dangerous_projectiles_near_player(void), dangerous_items_near_player(void),
		dangerous_effects_near_player(void), any_unit_is_dangerous(void), any_player_is_in_the_air(void), any_player_is_dead(void),
		vehicle_moving_near_any_player(void);
	int r;

	if (!h3s_safe_wait.pending || h3s.clock % 15)
		return;
	r = ai_enemies_can_see_player() ? 0 : dangerous_projectiles_near_player() ? 1 : dangerous_items_near_player() ? 2 :
		dangerous_effects_near_player() ? 3 : any_unit_is_dangerous() ? 4 : any_player_is_in_the_air() ? 5 : any_player_is_dead() ? 6 :
		vehicle_moving_near_any_player() ? 7 : 8;
	h3s_safe_wait.reasons[r]++;
	h3s_safe_wait.checks++;
	if (h3s.clock - h3s_safe_wait.since >= 240 && (h3s.clock - h3s_safe_wait.since) % 240 == 0)
		safe_wait_report("not saved yet");
}

/* ---------- private code: running */

static void script_start(long script)
{
	struct h3s_script *s = &h3s.scripts[script];

	if (s->running)
		return;
	script_flatten(script);
	s->running = TRUE;
	s->pc = s->first_step;
	s->depth = 0;
	s->wake_tick = 0;
	s->waiting_since = NONE;
}

static void run_event(char const *kind, char const *format, ...);
#include "h3_campaign_vehicles.inc"


long h3_level_parts_installed(void);
long h3_level_point_bsp(float const *point, unsigned long mask);
boolean h3_level_parts_on(void);

/* (a mission made in parts) the structure BSP a squad's encounter's first
starting location is in: NONE not known */
static long squad_bsp(struct h3s_squad const *s)
{
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *encounter;
	struct squad_definition *squad;
	struct actor_starting_location *location;
	float p[3];

	if (!scenario || s->encounter == NONE || s->encounter >= scenario->ai_encounters.count)
		return NONE;
	encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, s->encounter, struct encounter_definition);
	if (encounter->squads.count < 1)
		return NONE;
	squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, 0, struct squad_definition);
	if (squad->starting_locations.count < 1)
		return NONE;
	location = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, 0, struct actor_starting_location);
	p[0] = location->position.x;
	p[1] = location->position.y;
	p[2] = location->position.z + 0.3f;
	return h3_level_point_bsp(p, 0xFFFFFFFFUL);
}

/* (a mission made in parts) whether the BSP loaded holds a squad's first
starting location in one of its clusters */
static boolean squad_location_loaded(struct h3s_squad const *s)
{
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *encounter;
	struct squad_definition *squad;
	struct actor_starting_location *location;
	struct location where;
	real_point3d p;

	if (!scenario || s->encounter == NONE || s->encounter >= scenario->ai_encounters.count)
		return FALSE;
	encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, s->encounter, struct encounter_definition);
	if (encounter->squads.count < 1)
		return FALSE;
	squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, 0, struct squad_definition);
	if (squad->starting_locations.count < 1)
		return FALSE;
	location = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, 0, struct actor_starting_location);
	p = location->position;
	p.z += 0.3f;
	scenario_location_from_point(&where, &p);
	return where.cluster_index != NONE;
}

/* (a mission made in parts) a squad the scripts place whose places are in a
structure BSP not in: its actors would be made outside the BSP loaded and
lost - it waits, placed as its BSP's part comes in (parts_deferred_place).
HALO_H3_DEFERRED_PLACE=0: placed at once, as before */
static boolean squad_deferred(struct h3s_squad *s)
{
	long bsp, installed;

	if (!h3_level_parts_on() || (HALO_ENV_TICK("HALO_H3_DEFERRED_PLACE") && !atoi(HALO_ENV_TICK("HALO_H3_DEFERRED_PLACE"))))
		return FALSE;
	installed = h3_level_parts_installed();
	bsp = squad_bsp(s);
	/* (its places held by the BSP loaded - in its clusters -: placed now;
	Halo 3's BSPs overlap, a squad of the next one's may stand on this one's ground) */
	return bsp != NONE && installed != NONE && bsp != installed && !squad_location_loaded(s);
}

/* (each tick, a mission made in parts) the squads that waited for the BSP
now in, placed */
static void parts_deferred_place(void)
{
	static long last_installed = -100;
	long installed = h3_level_parts_installed(), i;

	/* (on each BSP put in, and once a second: a squad's places come into the
	BSP loaded's clusters) */
	if (installed == last_installed && (h3s.clock % 30) != 0)
		return;
	/* (a structure BSP put in - every encounter's firing positions
	resolved again on it: the actors carried over from the BSP before keep
	their encounters, whose clusters were that BSP's, and 040's chained run
	halted in ai_test_line_of_sight's PVS test, "cluster_index <
	clusters.count", when BSP 4 came back in after 7. A place the new BSP
	does not hold gets no cluster. HALO_H3_RESOLVE_ON_SWITCH=0: as before) */
	if (installed != last_installed && installed != NONE &&
		!(HALO_ENV_TICK("HALO_H3_RESOLVE_ON_SWITCH") && !atoi(HALO_ENV_TICK("HALO_H3_RESOLVE_ON_SWITCH"))))
	{
		struct scenario *scenario = global_scenario_get();
		long e, k, resolved = 0;

		for (e = 0; scenario && e < scenario->ai_encounters.count; e++)
		{
			struct encounter_definition *encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, e, struct encounter_definition);

			for (k = 0; k < encounter->firing_positions.count; k++)
			{
				struct firing_position_definition *fp = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, k, struct firing_position_definition);

				point_resolve(&fp->position, &fp->cluster_index, &fp->surface_index);
				resolved++;
			}
		}
		run_event("zone", "structure BSP %ld in: %ld firing positions resolved on it", installed, resolved);
	}
	last_installed = installed;
	for (i = 0; installed != NONE && i < h3s.squad_count; i++)
	{
		if (h3s.squads[i].migrate_pending && h3s.squads[i].placed)
			squad_migrate(i, h3s.squads[i].objective, "its places came in");
	}
	/* (a spare the scripts placed while its places' BSP was not in
	- spare_waits_for_bsp - takes an encounter now that its BSP is: before,
	nothing came back to it, and 120's boss squads (Johnson's, Guilty
	Spark's) were never made. HALO_H3_SPARE_ARRIVAL=0: not) */
	for (i = 0; installed != NONE && i < h3s.squad_count && !(HALO_ENV_TICK("HALO_H3_SPARE_ARRIVAL") && !atoi(HALO_ENV_TICK("HALO_H3_SPARE_ARRIVAL"))); i++)
	{
		struct h3s_squad *s = &h3s.squads[i];
		float p[3];

		if (!s->spare || !s->wanted || s->encounter != NONE || s->placed || s->created || s->spare->count < 1)
			continue;
		p[0] = s->spare->positions[0][0];
		p[1] = s->spare->positions[0][1];
		p[2] = s->spare->positions[0][2] + 0.3f;
		if (h3_level_point_bsp(p, 0xFFFFFFFFUL) != installed || !spare_encounter(i, "its BSP came in") || s->encounter == NONE)
			continue;
		s->deferred = TRUE;     /* (placed just below, as a deferred squad) */
	}
	for (i = 0; installed != NONE && i < h3s.squad_count; i++)
	{
		struct h3s_squad *s = &h3s.squads[i];

		if (!s->deferred || !s->wanted || s->encounter == NONE || s->placed || (squad_bsp(s) != installed && !squad_location_loaded(s)))
			continue;
		encounter_prepare(s->encounter);
		ai_scripting_place((long)s->encounter);
		s->placed = TRUE;
		s->created = TRUE;
		s->placed_clock = h3s.clock;
		s->deferred = FALSE;
		s->spawned = ai_scripting_living_count((long)s->encounter);
		h3s.placed_total += s->spawned;
		run_event("place", "%s (placed before) is in this BSP: %d", s->name, (int)s->spawned);
		if (s->objective != s->first_objective)
			squad_migrate(s - h3s.squads, s->objective, "placed under it");
		platform_log("h3 campaign: %s, placed by the scripts before its BSP %ld came in, placed: %d of them (encounter %d)", s->name,
			installed, (int)s->spawned, (int)s->encounter);
	}
}

/* (a mission made in parts) whether a squad without an encounter
has its first place on a structure BSP other than the one loaded (its part
gives it one) */
static boolean spare_waits_for_bsp(struct h3s_squad const *s)
{
	float p[3];
	long bsp, installed;

	if (!s->spare || s->spare->count < 1 || !h3_level_parts_on() ||
		(HALO_ENV_TICK("HALO_H3_SPARE_WAIT") && !atoi(HALO_ENV_TICK("HALO_H3_SPARE_WAIT"))))
		return FALSE;
	p[0] = s->spare->positions[0][0];
	p[1] = s->spare->positions[0][1];
	p[2] = s->spare->positions[0][2] + 0.3f;
	/* (the BSP its place is in by Halo 3's own BSPs, not the loaded one's
	clusters: they overlap, and 100's cell c squads put in cell b's BSP
	made none of their actors) */
	bsp = h3_level_point_bsp(p, 0xFFFFFFFFUL);
	installed = h3_level_parts_installed();
	if (bsp == NONE || installed == NONE || bsp == installed)
		return FALSE;
	run_event("place", "%s: its places are on a BSP not in - placed as its part comes in", s->name);
	return TRUE;
}

/* an encounter's squad written again with a squad's kept places
(as many as it has room for), variants, team and name; how many */
/* (ODST Firefight) whether a squad's starting location k plays now: its fire team's round and set ranges hold ({0, 0} any). ODST's
rounds and sets count from 1 - sc100's Bugger squads: four Buggers for round 1, a captain and three for rounds 2 to 4. As the ODST
decomp ee05873 (squads.cpp squad_spawn_conditions_met) tests them: a round range with neither bound above 0, or a set range of
{0, 0}, holds always */
static boolean squad_location_plays(struct h3s_squad const *s, long k)
{
	struct h3_survival_state const *state = h3_survival_state();
	short const *c;
	long round, set;

	if (!s->conditions || k < 0 || k >= s->conditions_count || !state->on)
		return TRUE;
	c = s->conditions[k];
	round = state->round >= 0 ? state->round + 1 : 1;
	set = state->set >= 0 ? state->set + 1 : 1;
	return (!(c[0] > 0 || c[1] > 0) || (round >= c[0] && round <= c[1])) && ((c[2] == 0 && c[3] == 0) || (set >= c[2] && set <= c[3]));
}

/* (ODST Firefight, a squad with its own encounter, as it is placed) its starting locations those whose ranges hold now
(squad_location_plays), from the places it was made with; FALSE: none of them plays - not placed */
static boolean squad_locations_for_now(struct h3s_squad *s, char const *who)
{
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *e;
	struct squad_definition *d;
	long k, n = 0;

	if (!s->conditions || s->encounter == NONE || s->lent_from != NONE || !h3_survival_state()->on || !scenario ||
		s->encounter >= scenario->ai_encounters.count)
		return TRUE;
	e = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, s->encounter, struct encounter_definition);
	if (e->squads.count < 1)
		return TRUE;
	d = TAG_BLOCK_GET_ELEMENT(&e->squads, 0, struct squad_definition);
	/* (the places as made, first: the block holds every one, those that play now moved to its front each time) */
	if (!s->made_locations)
	{
		s->made_locations = malloc(sizeof(struct actor_starting_location) * (size_t)s->conditions_count);
		if (!s->made_locations || d->starting_locations.count != s->conditions_count)
		{
			free(s->made_locations);
			s->made_locations = NULL;
			return TRUE;
		}
		memcpy(s->made_locations, TAG_BLOCK_GET_ELEMENT(&d->starting_locations, 0, struct actor_starting_location),
			sizeof(struct actor_starting_location) * (size_t)s->conditions_count);
	}
	d->starting_locations.count = s->conditions_count;
	for (k = 0; k < s->conditions_count; k++)
	{
		if (squad_location_plays(s, k))
			*TAG_BLOCK_GET_ELEMENT(&d->starting_locations, n++, struct actor_starting_location) =
				((struct actor_starting_location *)s->made_locations)[k];
	}
	d->starting_locations.count = n;
	d->min_count = d->max_count = (short)n;
	if (n > 0)
		d->actor_palette_index = TAG_BLOCK_GET_ELEMENT(&d->starting_locations, 0, struct actor_starting_location)->actor_variant_index;
	if (n < s->conditions_count)
		run_event("place", "%s: %s: %ld of its %d places play in set %d round %d", who, s->name, n, (int)s->conditions_count,
			(int)h3_survival_state()->set + 1, (int)h3_survival_state()->round + 1);
	return n > 0;
}

static long encounter_write(short encounter, struct h3s_squad const *s, long room)
{
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *e = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter, struct encounter_definition);
	struct squad_definition *d = TAG_BLOCK_GET_ELEMENT(&e->squads, 0, struct squad_definition);
	long n = 0, k, first = 0;

	ai_scripting_erase((long)encounter);
	/* (ODST Firefight: those of its places that play now alone, squad_location_plays) */
	for (k = 0; k < s->spare->count && n < room; k++)
	{
		struct actor_starting_location *l;

		if (!squad_location_plays(s, k))
			continue;
		if (!n)
			first = k;
		l = TAG_BLOCK_GET_ELEMENT(&d->starting_locations, n, struct actor_starting_location);
		l->position.x = s->spare->positions[k][0];
		l->position.y = s->spare->positions[k][1];
		l->position.z = s->spare->positions[k][2];
		l->facing = s->spare->positions[k][3];
		l->cluster_index = NONE;
		l->actor_variant_index = s->spare->variants[k];
		n++;
	}
	d->starting_locations.count = n;
	d->actor_palette_index = s->spare->variants[first];
	d->min_count = d->max_count = (short)n;
	e->team_index = s->spare->team;
	/* (the encounter's own record too - made with the lender's team as the level began, it gave the spare's
	actors that team: 070's Covenant grunts placed in Johnson's encounter fought on the player's side.
	HALO_H3_SPARE_TEAM=0: as before) */
	if (!(getenv("HALO_H3_SPARE_TEAM") && !atoi(getenv("HALO_H3_SPARE_TEAM"))))
	{
		struct data_iterator iterator;
		struct encounter_datum *runtime;

		data_iterator_new(&iterator, encounter_data);
		while ((runtime = (struct encounter_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (iterator.absolute_index == encounter && runtime->team_index != s->spare->team)
			{
				runtime->team_index = s->spare->team;
				ai_update_team_status();
				break;
			}
		}
	}
	snprintf(d->name, sizeof(d->name), "%s", s->name);
	snprintf(e->name, sizeof(e->name), "%s", s->name);
	return n;
}

/* (a mission made in parts) a spare placed in another's
encounter with none of its actors made (its places are on a BSP not in,
though the loaded BSP's clusters hold them): the encounter given back to
the squad it came from, and the spare left to its part (arrival_place
places it as that comes in). HALO_H3_SPARE_GIVE_BACK=0: kept */
static void spare_give_back(long squad, char const *who)
{
	struct h3s_squad *s = &h3s.squads[squad];
	struct h3s_squad *q;
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *e;
	long room;

	if (s->lent_from < 0 || s->lent_from >= h3s.squad_count || s->encounter == NONE || !h3_level_parts_on() || !scenario ||
		(HALO_ENV_TICK("HALO_H3_SPARE_GIVE_BACK") && !atoi(HALO_ENV_TICK("HALO_H3_SPARE_GIVE_BACK"))))
		return;
	q = &h3s.squads[s->lent_from];
	if (q->encounter != NONE || !q->spare)
		return;
	e = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, s->encounter, struct encounter_definition);
	room = e->squads.count > 0 ? TAG_BLOCK_GET_ELEMENT(&e->squads, 0, struct squad_definition)->starting_locations.count : 0;
	if (room < 1)
		return;
	encounter_write(s->encounter, q, room);
	q->encounter = s->encounter;
	q->placed = FALSE;
	q->retired = FALSE;
	run_event("place", "%s: %s made none of its actors in %s's encounter %d: given back, %s placed as its part comes in", who, s->name,
		q->name, (int)s->encounter, s->name);
	s->encounter = NONE;
	s->placed = FALSE;
	s->lent_from = NONE;
	h3s.spares_given_back++;
}

/* a spare squad - past the encounters' limit - given the
encounter of a finished one (placed before, none of it alive, aboard
nothing, not the one asking): its squad's starting locations written again
with the spare's places and variants (as many as it has room for), its
team, the finished squad retired. FALSE: none free */
static boolean spare_encounter(long squad, char const *who)
{
	struct h3s_squad *s = &h3s.squads[squad];
	struct scenario *scenario = global_scenario_get();
	long i, best = NONE, best_room = -1;

	if (!s->spare || s->encounter != NONE || !scenario || (HALO_ENV_TICK("HALO_H3_SPARE_SQUADS") && !atoi(HALO_ENV_TICK("HALO_H3_SPARE_SQUADS"))))
		return FALSE;
	for (i = 0; i < h3s.squad_count; i++)
	{
		struct h3s_squad const *q = &h3s.squads[i];
		struct encounter_definition *e;
		long room;

		/* (finished - its actors came and are gone, or it has been
		placed for 30 s and none is there: one placed this tick whose actors
		are still to come is not) */
		if (i == squad || q->encounter == NONE || q->encounter >= scenario->ai_encounters.count || !q->created || q->riding ||
			q->deferred || squad_living(i) > 0 || (q->spawned <= 0 && h3s.clock - q->placed_clock < 30 * 30))
			continue;
		e = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, q->encounter, struct encounter_definition);
		if (e->squads.count < 1)
			continue;
		room = TAG_BLOCK_GET_ELEMENT(&e->squads, 0, struct squad_definition)->starting_locations.count;
		/* (the roomiest, enough for all of it best) */
		if (room > best_room && best_room < s->spare->count)
			best = i, best_room = room;
	}
	/* (none finished - an encounter lent by a squad not in play:
	made, never placed nor wanted by the scripts yet, aboard nothing, no
	vehicles of its own, its places kept (h3_campaign_squad_places) - one
	whose places are on a structure BSP not loaded first, else the farthest
	from the player, roomy enough for the spare first. It becomes a spare
	itself and takes an encounter back the same way when the scripts place
	it: the level's sections share the encounters. HALO_H3_LEND_ENCOUNTERS=0:
	none lent) */
	if ((best == NONE || best_room < 1) && !(HALO_ENV_TICK("HALO_H3_LEND_ENCOUNTERS") && !atoi(HALO_ENV_TICK("HALO_H3_LEND_ENCOUNTERS"))))
	{
		real_point3d here;
		boolean have_here = player_position(&here);
		long installed = h3_level_parts_on() ? h3_level_parts_installed() : NONE;
		float best_score = -1.0f;
		long why[7] = { 0, 0, 0, 0, 0, 0, 0 };

		for (i = 0; i < h3s.squad_count; i++)
		{
			struct h3s_squad const *q = &h3s.squads[i];
			struct encounter_definition *e;
			struct squad_definition *d;
			struct actor_starting_location *l;
			long room, bsp;
			float score, dx, dy, dz;

			if (i == squad || q->encounter == NONE || q->encounter >= scenario->ai_encounters.count)
				continue;
			if (!q->spare || q->wanted || q->created || q->placed || q->deferred)
			{
				why[!q->spare ? 0 : q->wanted ? 1 : q->created ? 2 : q->placed ? 3 : 4]++;
				continue;
			}
			if (q->riding || q->vehicles || vehicles_living(i) > 0)
			{
				why[5]++;
				continue;
			}
			/* (an encounter lent before whose borrower still has living actors in it is not
			lent again - the spare-team fixer would turn them to the new borrower's team) */
			if (q->retired && ai_scripting_living_count((long)q->encounter) > 0)
			{
				why[3]++;
				continue;
			}
			{
				long v;
				boolean crew = FALSE;

				for (v = 0; v < h3sv.location_count && !crew; v++)
					crew = h3sv.locations[v].squad == i;
				if (crew)
				{
					why[6]++;
					continue;
				}
			}
			e = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, q->encounter, struct encounter_definition);
			if (e->squads.count < 1)
				continue;
			d = TAG_BLOCK_GET_ELEMENT(&e->squads, 0, struct squad_definition);
			room = d->starting_locations.count;
			if (room < 1)
				continue;
			l = TAG_BLOCK_GET_ELEMENT(&d->starting_locations, 0, struct actor_starting_location);
			dx = have_here ? l->position.x - here.x : 0.0f;
			dy = have_here ? l->position.y - here.y : 0.0f;
			dz = have_here ? l->position.z - here.z : 0.0f;
			score = sqrtf(dx * dx + dy * dy + dz * dz);
			bsp = squad_bsp(q);
			if (installed != NONE && bsp != NONE && bsp != installed)
				score += 100000.0f;
			if (room >= s->spare->count)
				score += 1000000.0f;
			if (score > best_score)
				best = i, best_room = room, best_score = score;
		}
		if (best != NONE && best_room > 0)
		{
			h3s.encounters_lent++;
			run_event("place", "%s: %s borrows %s's encounter %d (%s not in play)", who, s->name, h3s.squads[best].name,
				(int)h3s.squads[best].encounter, h3s.squads[best].name);
		}
		else
			run_event("place", "%s: %s finds no encounter to borrow: of the squads with one, %ld keep no places, %ld wanted, %ld made before, "
				"%ld placed, %ld waiting for their BSP, %ld riding or with vehicles, %ld crews", who, s->name, why[0], why[1], why[2], why[3], why[4],
				why[5], why[6]);
	}
	if (best == NONE || best_room < 1)
	{
		run_event("place", "%s: %s (past the encounters' limit) finds no finished squad's encounter free: not placed", who, s->name);
		return FALSE;
	}
	{
		struct h3s_squad *q = &h3s.squads[best];
		short encounter = q->encounter;
		long n = encounter_write(encounter, s, best_room);

		q->encounter = NONE;
		q->placed = FALSE;
		q->retired = TRUE;
		s->encounter = encounter;
		s->placed = FALSE;
		s->lent_from = (short)best;
		h3s.spares_placed++;
		run_event("place", "%s: %s (past the encounters' limit) takes %s's encounter %d: %ld of its %d places", who, s->name, q->name,
			(int)encounter, n, (int)s->spare->count);
		/* (its own objective's places, not the finished squad's) */
		if (s->objective != NONE)
			s->first_objective = NONE;
	}
	return TRUE;
}

static void ai_act(short kind, unsigned long value, char const *script_name)
{
	long squad;

	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];

		if (!ai_value_names(value, squad))
			continue;
		if (kind == _step_place)
		{
			s->wanted = TRUE;
			vehicles_place_ai(squad, value, script_name);
			/* (one past the encounters' limit: a finished squad's.
			A mission made in parts makes each part's squads with
			encounters of their own - one whose places are on a BSP not in
			gets its encounter as that part comes in and is placed then
			(arrival_place): it takes none here, where its actors would stand
			outside the BSP loaded. A dropship's unload sets them down where
			it is: vehicle_unload takes one at once) */
			if (s->encounter == NONE && s->spare && !spare_waits_for_bsp(s))
				spare_encounter(squad, script_name);
			if (s->encounter == NONE || s->placed)
				continue;
			if (!squad_locations_for_now(s, script_name))
				continue;
			if (squad_deferred(s))
			{
				if (!s->deferred)
				{
					s->deferred = TRUE;
					h3s.progress++;
					run_event("place", "%s places %s: its BSP %ld not in yet - placed as it comes in", script_name, s->name, squad_bsp(s));
				}
				continue;
			}
			encounter_prepare(s->encounter);
			ai_scripting_place((long)s->encounter);
			s->placed = TRUE;
			s->created = TRUE;
			s->placed_clock = h3s.clock;
			h3s.progress++;
			s->spawned = ai_scripting_living_count((long)s->encounter);
			h3s.placed_total += s->spawned;
			run_event("place", "%s places %s: %d", script_name, s->name, (int)s->spawned);
			if (s->spawned <= 0 && s->lent_from != NONE)
			{
				spare_give_back(squad, script_name);
				if (s->encounter == NONE)
					continue;
			}
			if (s->objective != s->first_objective)
				squad_migrate(s - h3s.squads, s->objective, "placed under it");
			platform_log("h3 campaign: %s places %s: %d of them (encounter %d) at tick %ld", script_name, s->name, (int)s->spawned,
				(int)s->encounter, h3s.clock);
		}
		else if (kind != _step_place && h3sv.on && vehicles_living(squad) > 0 && (s->encounter == NONE || !s->placed))
			vehicles_remove_squad(squad, script_name);
		if (kind != _step_place && s->encounter != NONE && s->placed)
		{
			vehicles_remove_squad(squad, script_name);
			if (kind == _step_erase)
				ai_scripting_erase((long)s->encounter);
			else
				ai_scripting_kill((long)s->encounter);
			if (h3s.log)
				platform_log("h3 campaign: %s %s %s", script_name, kind == _step_erase ? "erases" : "kills", s->name);
		}
	}
}

static void zone_set_switch(long zone_set, char const *who)
{
	if (zone_set < 0 || zone_set >= h3s.zone_set_count || zone_set == h3s.zone_set)
		return;
	h3s.zone_set = zone_set;
	h3s.progress++;
	run_event("zone", "zone set %ld (%s) by %s", zone_set, h3s.zone_set_names[zone_set], who);
	platform_log("h3 campaign: zone set %ld (%s, structure BSPs %lx) by %s", zone_set, h3s.zone_set_names[zone_set],
		h3s.zone_set_bsps[zone_set], who);
}

/* a script's thread run until it waits or ends */
/* (object_create/destroy and their _containing kinds) the named objects' state */
static void object_step(long a, long b, char const *who)
{
	long i, changed = 0;

	if (b == H3S_OBJECT_DO_CREATE || b == H3S_OBJECT_DO_DESTROY)
	{
		if (a >= 0 && a < h3s.object_count)
		{
			h3s.object_state[a] = b == H3S_OBJECT_DO_CREATE ? H3S_OBJECT_CREATED : H3S_OBJECT_DESTROYED, changed = 1;
			h3_level_effects_scripted(a, NONE, b == H3S_OBJECT_DO_CREATE);
			vehicle_named(a, b == H3S_OBJECT_DO_CREATE, who);
			if (b == H3S_OBJECT_DO_CREATE)
				stand_in_shield_set(a, 1.0f, who);
		}
	}
	else if (b == H3S_OBJECT_DO_CREATE_FOLDER || b == H3S_OBJECT_DO_DESTROY_FOLDER)
	{
		for (i = 0; i < h3s.object_count; i++)
		{
			if (h3s.objects[i].has_position && h3s.objects[i].folder == a)
			{
				h3s.object_state[i] = b == H3S_OBJECT_DO_CREATE_FOLDER ? H3S_OBJECT_CREATED : H3S_OBJECT_DESTROYED;
				changed++;
			}
		}
		/* (the folder's effect scenery, named or not: h3_equipment.c plays the level's) */
		h3_level_effects_scripted(NONE, a, b == H3S_OBJECT_DO_CREATE_FOLDER);
		b = b == H3S_OBJECT_DO_CREATE_FOLDER ? H3S_OBJECT_DO_CREATE : H3S_OBJECT_DO_DESTROY;
	}
	else
	{
		unsigned char const *text = expression_at((unsigned long)a);
		char const *part = text ? expression_text(text) : "";

		for (i = 0; part[0] && i < h3s.object_count; i++)
		{
			if (strstr(h3s.objects[i].name, part))
			{
				h3s.object_state[i] = b == H3S_OBJECT_DO_CREATE_CONTAINING ? H3S_OBJECT_CREATED : H3S_OBJECT_DESTROYED;
				h3_level_effects_scripted(i, NONE, b == H3S_OBJECT_DO_CREATE_CONTAINING);
				changed++;
			}
		}
	}
	h3s.object_changes += changed;
	if (h3s.log && changed)
		platform_log("h3 campaign: %s: %ld named objects %s", who, changed, b == H3S_OBJECT_DO_CREATE || b == H3S_OBJECT_DO_CREATE_CONTAINING ?
			"created" : "destroyed");
}

static boolean teleport_switch(long bsp);

/* (object_teleport of the player) to the cutscene flag, facing its way,
when the flag is in the structure BSP made now (an insertion point's,
after a cutscene: a flag in another BSP waits for the harness or the
player - he is not put outside the level). HALO_H3_TELEPORT=0: none */
static void h3s_player_teleport(long flag, char const *who, short slot, short behind)
{
	long player = local_player_get_player_index(0);
	long unit = slot > 0 ? player_slot_unit(slot) : player != NONE ? player_get(player)->unit_index : NONE;
	float p[3];
	long bsp;
	real_point3d place;
	real_vector3d forward, up;

	if (flag < 0 || flag >= h3s.flag_count || unit == NONE || (HALO_ENV_TICK("HALO_H3_TELEPORT") && !atoi(HALO_ENV_TICK("HALO_H3_TELEPORT"))))
		return;
	p[0] = h3s.flags[flag][0], p[1] = h3s.flags[flag][1], p[2] = h3s.flags[flag][2];
	/* (of the zone set's BSPs first - a flag in a part of it is switched to, then the player
	placed: 120's intro and Johnson, 100's beach Pelican, 110 and 010 after a restart stood where they were) */
	bsp = h3s.zone_set >= 0 && h3s.zone_set < h3s.zone_set_count ? h3_level_point_bsp(p, h3s.zone_set_bsps[h3s.zone_set]) : NONE;
	if (bsp == NONE)
		bsp = h3_level_point_bsp(p, 0xFFFFFFFFUL);
	/* (the first player's teleport alone switches the level's part: co-op's others follow into the one made) */
	if (slot == 0 && bsp != NONE && h3_level_parts_on() && bsp != h3_level_parts_installed() && !h3s.switching &&
		!(HALO_ENV_TICK("HALO_H3_TELEPORT_SWITCH") && !atoi(HALO_ENV_TICK("HALO_H3_TELEPORT_SWITCH"))))
	{
		long from = h3_level_parts_installed();

		if (teleport_switch(bsp))
			run_event("zone", "structure BSP %ld switched to (from %ld) for %s's teleport of the player", bsp, from, who);
		/* (a part that cannot be made - 100's BSP 0: "117 MB of the virtual file are more than its window" -: the level
		made again on that BSP with the player at the flag, as a walk into it does (segment_check's way)) */
		else if (h3_level_part_scenario_index(bsp) == NONE || h3_level_part_request(bsp) == 3)
		{
			float facing = h3s.flags[flag][3];

			run_event("zone", "%s's teleport into structure BSP %ld, whose part cannot be made: the level made again on it with the player at "
				"the flag", who, bsp);
			h3_level_parts_stop();
			h3_level_segment_request(h3s.map, bsp, p, facing);
			h3s.switching = TRUE;
			h3s.segments++;
			h3s.remakes++;
			main_set_map_name(h3s.scenario_path);
			h3s.teleports++;
			return;
		}
	}
	if (bsp == NONE || bsp != (h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp()))
	{
		run_event("teleport", "%s: the flag (%.1f %.1f %.1f) is in structure BSP %ld, not the one made (%ld): the player stays", who,
			p[0], p[1], p[2], bsp, h3_level_made_bsp());
		return;
	}
	place.x = p[0], place.y = p[1], place.z = p[2] + 0.1f;
	forward.i = (float)cos(h3s.flags[flag][3]), forward.j = (float)sin(h3s.flags[flag][3]), forward.k = 0.0f;
	up.i = 0.0f, up.j = 0.0f, up.k = 1.0f;
	/* (co-op: several players sent to one flag stand in a row behind it, where the level is) */
	if (behind > 0)
	{
		real_point3d back;

		point_from_line3d(&place, &forward, -0.6f * (float)behind, &back);
		if (scenario_leaf_index_from_point(&back) != NONE)
			place = back;
	}
	object_set_position(unit, &place, &forward, &up);
	h3s.teleports++;
	if (slot > 0)
		run_event("teleport", "%s: co-op player %d to the flag at %.1f %.1f %.1f", who, (int)slot, p[0], p[1], p[2]);
	else
		run_event("teleport", "%s: the player to the flag at %.1f %.1f %.1f", who, p[0], p[1], p[2]);
}

/* ---------- private code: the scripts' sound calls (h3_sound1.c plays them) */

/* (an AI value's first living actor's unit, NONE none: expression_object_unit's walk) */
static long ai_value_unit(unsigned long value)
{
	long squad;

	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad const *q = &h3s.squads[squad];
		struct data_iterator iterator;
		struct actor_datum *actor;

		if (!ai_value_names(value, squad) || !q->placed || q->encounter == NONE)
			continue;
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct object_datum *unit;

			if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != q->encounter || actor->meta.unit_index == NONE ||
				!(unit = object_try_and_get(actor->meta.unit_index)) || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			{
				continue;
			}
			return actor->meta.unit_index;
		}
	}
	return NONE;
}

/* (a speaker not known here - a vignette's role -: the living actor nearest the player, inferred) */
static long speaker_nearest(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	real_point3d here, there;
	long best = NONE;
	float best_d = 1.0e9f;

	if (!player_position(&here))
		return NONE;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit;
		float d;

		if (actor->meta.unit_index == NONE || !(unit = object_try_and_get(actor->meta.unit_index)) ||
			TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		{
			continue;
		}
		object_get_origin(actor->meta.unit_index, &there);
		d = (there.x - here.x) * (there.x - here.x) + (there.y - here.y) * (there.y - here.y) + (there.z - here.z) * (there.z - here.z);
		if (d < best_d)
			best_d = d, best = actor->meta.unit_index;
	}
	return best;
}

/* a call's function name's expression (a group's first), NULL none */
static unsigned char const *call_name(unsigned long datum)
{
	unsigned char const *e = expression_at(datum);

	return e && expression_is_group(e) ? expression_at(get32(e + 0x10)) : NULL;
}

/* (a line's length paces its script, as in Halo 3: a blocking vs_play_line or cs_play_line holds the
thread for it, and (sleep (ai_play_line ..)) sleeps it. Without it 020's command centre ran its four
conversations in 300 ticks, the original's in 1200, and Johnson's reminder came 420 ticks early.
HALO_H3_SOUND1_WAITS=0: no line waited, as before) */
static boolean sound_waits(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = !(getenv("HALO_H3_SOUND1_WAITS") && !atoi(getenv("HALO_H3_SOUND1_WAITS")));
	return wanted > 0;
}

/* whether a sound call holds its thread for the line: cs_play_line always, vs_play_line when its
second argument (blocking) is true - Halo 3's ai_scripting_play_sound_internal gives the command
script the line's ticks, and a blocking call waits for them */
static boolean sound_call_blocking(unsigned long datum)
{
	unsigned char const *name = call_name(datum);
	char const *function = name ? expression_text(name) : NULL;
	unsigned long argument;
	float value;

	if (!function)
		return FALSE;
	if (!strcmp(function, "cs_play_line"))
		return TRUE;
	if (strcmp(function, "vs_play_line"))
		return FALSE;
	argument = expression_next(name);
	if (argument == 0xFFFFFFFFUL || !expression_at(argument))
		return FALSE;
	argument = expression_next(expression_at(argument));
	return argument != 0xFFFFFFFFUL && expression_at(argument) && evaluate(argument, &value, 0) && value != 0.0f;
}

/* a sound call's (a group naming one) function and arguments, as the host plays it (units: those of the mission's
actors and players it names; a co-op joiner, which has no actors, takes the host's units instead - with_units FALSE);
the argument count, -1 none */
static long sound_arguments(unsigned long datum, struct h3_sound1_argument *a, char const **function_out, boolean with_units)
{
	unsigned char const *name = call_name(datum);
	unsigned long argument;
	char const *function;
	long n = 0;
	boolean line;

	*function_out = NULL;
	if (!name)
		return -1;
	function = expression_text(name);
	*function_out = function;
	if (!h3_sound1_script_function(function))
		return -1;
	line = strstr(function, "play_line") != NULL;
	for (argument = expression_next(name); argument != 0xFFFFFFFFUL && expression_at(argument) && n < H3_SOUND1_ARGUMENTS;
		argument = expression_next(expression_at(argument)), n++)
	{
		unsigned char const *x = expression_at(argument);
		struct h3_sound1_argument *p = &a[n];
		char const *text = expression_text(x);
		float number;
		long unit;

		memset(p, 0, sizeof(*p));
		p->object = NONE;
		snprintf(p->text, sizeof(p->text), "%s", text ? text : "");
		if (text && !strcmp(text, "none"))
			p->kind = H3_SOUND1_ARGUMENT_NONE;
		else if (text && strchr(text, '\\') && (get16(x + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
		{
			p->kind = H3_SOUND1_ARGUMENT_TAG;
			p->datum = get32(x + 0x10);
		}
		else if ((get16(x + 6) & 0xFF) == H3S_EXPRESSION_VALUE && literal_number(x, &number))
		{
			p->kind = H3_SOUND1_ARGUMENT_NUMBER;
			p->number = number;
		}
		else if (text && !strcmp(text, "none"))
			p->kind = H3_SOUND1_ARGUMENT_NONE;
		else if (with_units && (unit = expression_object_unit(x)) != NONE)
		{
			p->kind = H3_SOUND1_ARGUMENT_OBJECT;
			p->object = unit;
		}
		else if (with_units && line && n == 0 && (get16(x + 6) & 0xFF) == H3S_EXPRESSION_VALUE &&
			(unit = ai_value_unit(get32(x + 0x10))) != NONE)
		{
			p->kind = H3_SOUND1_ARGUMENT_OBJECT;
			p->object = unit;
		}
		else if (line && n == 0 && !strcmp(function, "ai_play_line_on_object"))
		{
			/* (a named object: where the level places it) */
			long index = expression_index(x);

			if (index >= 0 && index < h3s.object_count && h3s.objects[index].has_position)
			{
				p->kind = H3_SOUND1_ARGUMENT_POINT;
				memcpy(p->point, h3s.objects[index].position, sizeof(p->point));
				p->point[2] += 0.6f;
			}
		}
		else if (line && n == 0 && strcmp(function, "cs_play_line"))
		{
			/* (a vignette's role, an AI not placed: the nearest actor - inferred) */
			if (with_units && (unit = speaker_nearest()) != NONE)
			{
				p->kind = H3_SOUND1_ARGUMENT_OBJECT;
				p->object = unit;
			}
		}
		else
			p->kind = H3_SOUND1_ARGUMENT_TEXT;
	}
	/* (the line's name: the last argument, a text - a string id) */
	if (line && n > 0 && a[n - 1].kind != H3_SOUND1_ARGUMENT_TEXT)
		a[n - 1].kind = H3_SOUND1_ARGUMENT_TEXT;
	return n;
}

/* ---------- the network: a co-op joiner hears the host's scripted sounds

Only the host runs the scripts, so each sound call it plays (dialogue, music, a mission's cues) is told to its
joiners, which play the same call: entries of the Halo 3 equipment's message (h3_equipment.c), 44 bytes each, kind 8,
byte 1 the slot (of H3S_NET_SOUNDS, in turn), 4 the call's number (counting up from 1 each level), 8 the host's tick,
12 the call's expression (the same in every machine's copy of the map), 16 the arguments' kinds (3 bits each), 20
the units the arguments name (6 datum indices: a unit is at the same index on every machine). A joiner works the
arguments out of the call as the host does and takes the kinds and units from the host. Sent reliably once, never
again: a joiner plays a call newer than the last it played, at most H3S_NET_SOUND_LATE ticks late.
HALO_H3_SOUND_NET=0: none told or played. */

enum
{
	H3S_NET_SOUND = 8,
	H3S_NET_SOUNDS = 16,
	H3S_NET_SOUND_LATE = 3 * 30
};

static struct
{
	unsigned char entries[H3S_NET_SOUNDS][44];
	unsigned long count;             /* (the host) the calls told this level */
	unsigned long played;            /* (a joiner) the newest call played */
	void const *scenario;
} h3s_net_sounds;

static boolean sound_net_on(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_SOUND_NET") && !atoi(getenv("HALO_H3_SOUND_NET")) ? 0 : 1;
	return wanted > 0;
}

static void sound_net_level(void)
{
	if (h3s_net_sounds.scenario != global_scenario_get())
	{
		memset(&h3s_net_sounds, 0, sizeof(h3s_net_sounds));
		h3s_net_sounds.scenario = global_scenario_get();
	}
}

static void sound_net_put32(unsigned char *bytes, unsigned long value)
{
	bytes[0] = (unsigned char)value, bytes[1] = (unsigned char)(value >> 8);
	bytes[2] = (unsigned char)(value >> 16), bytes[3] = (unsigned char)(value >> 24);
}

static unsigned long sound_net_get32(unsigned char const *bytes)
{
	return (unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) | ((unsigned long)bytes[2] << 16) | ((unsigned long)bytes[3] << 24);
}

/* (the host of a co-op game) a call played, kept for its joiners */
static void sound_net_note(unsigned long datum, struct h3_sound1_argument const *a, long n)
{
	unsigned char *entry;
	unsigned long kinds = 0;
	long i;

	if (!sound_net_on() || !network_coop_active() || game_connection() != _game_connection_network_server)
		return;
	sound_net_level();
	entry = h3s_net_sounds.entries[h3s_net_sounds.count % H3S_NET_SOUNDS];
	h3s_net_sounds.count++;
	memset(entry, 0, 44);
	entry[0] = H3S_NET_SOUND;
	entry[1] = (unsigned char)((h3s_net_sounds.count - 1) % H3S_NET_SOUNDS);
	sound_net_put32(entry + 4, h3s_net_sounds.count);
	sound_net_put32(entry + 8, (unsigned long)game_time_get());
	sound_net_put32(entry + 12, datum);
	for (i = 0; i < n && i < H3_SOUND1_ARGUMENTS; i++)
	{
		kinds |= (unsigned long)(a[i].kind & 7) << (3 * i);
		sound_net_put32(entry + 20 + 4 * i, a[i].kind == H3_SOUND1_ARGUMENT_OBJECT ? (unsigned long)a[i].object : (unsigned long)NONE);
	}
	sound_net_put32(entry + 16, kinds);
}

/* (the network, h3_equipment.c) the host's call kept in slot 'which', as an entry (FALSE: none) */
boolean h3_campaign_net_sound_entry(int which, unsigned char *entry)
{
	if (!sound_net_on() || which < 0 || which >= H3S_NET_SOUNDS || game_connection() != _game_connection_network_server)
		return FALSE;
	sound_net_level();
	if (h3s_net_sounds.entries[which][0] != H3S_NET_SOUND)
		return FALSE;
	memcpy(entry, h3s_net_sounds.entries[which], 44);
	return TRUE;
}

/* (a co-op joiner) the host's word on a call: played here, once */
void h3_campaign_net_sound_told(unsigned char const *entry)
{
	struct h3_sound1_argument a[H3_SOUND1_ARGUMENTS];
	unsigned long number = sound_net_get32(entry + 4), kinds = sound_net_get32(entry + 16);
	long tick = (long)sound_net_get32(entry + 8), n, i, length;
	char const *function;

	if (!sound_net_on() || entry[0] != H3S_NET_SOUND || game_connection() != _game_connection_network_client || !h3s.gathered)
		return;
	sound_net_level();
	if (number <= h3s_net_sounds.played)
		return;
	h3s_net_sounds.played = number;
	if (game_time_get() - tick > H3S_NET_SOUND_LATE || (n = sound_arguments(sound_net_get32(entry + 12), a, &function, FALSE)) < 0)
		return;
	for (i = 0; i < n; i++)
	{
		short kind = (short)((kinds >> (3 * i)) & 7);

		if (kind == H3_SOUND1_ARGUMENT_OBJECT)
		{
			long unit = (long)sound_net_get32(entry + 20 + 4 * i);

			a[i].object = unit != NONE && object_try_and_get(unit) ? unit : NONE;
			kind = a[i].object != NONE ? H3_SOUND1_ARGUMENT_OBJECT : H3_SOUND1_ARGUMENT_NONE;
		}
		/* (a place the host worked out from the level's own placement: worked out here the same way) */
		else if (kind == H3_SOUND1_ARGUMENT_POINT && a[i].kind != H3_SOUND1_ARGUMENT_POINT)
			kind = H3_SOUND1_ARGUMENT_NONE;
		a[i].kind = kind;
	}
	length = h3_sound1_script_call(function, a, n);
	/* (the first of a level logged; each with HALO_H3_SOUND_NET_LOG=1) */
	if (number == 1 || (HALO_ENV_TICK("HALO_H3_SOUND_NET_LOG") && atoi(HALO_ENV_TICK("HALO_H3_SOUND_NET_LOG"))))
		platform_log("h3 campaign: tick %ld: the host's sound call %lu played here: %s (%ld ticks)", game_time_get(), number, function, length);
}

/* ---------- the network: the scripts' looping sounds (music, ambience) on a co-op joiner

A loop is state, not an event: a joiner that came in after it began, or a revert on the host that stopped it, must
see the host's loops as they are. The host keeps the loops its scripts started (each: the call that started it, by
its sound tag's argument) - kept with a checkpoint, put back by a revert, all stopped as the scripts begin again - and
tells them as entries of the Halo 3 equipment's message, 44 bytes each: kind 11, byte 1 the slot (of H3S_NET_LOOPS),
byte 2 bit 0 a loop is there, 8 its sound tag's argument, 12 the call that started it, 16 the arguments' kinds, 20 the
units they name (as kind 8's). Reliably when one changes, all of them once a second, and to a machine that has
loaded. A joiner stops the loop it started in a slot that changed and starts the host's. Loop starts and stops are
not told as kind 8's calls. */

enum
{
	H3S_NET_LOOP = 11,
	H3S_NET_LOOPS = 16
};

struct h3s_net_loop
{
	boolean on;
	unsigned long key, datum, kinds;
	long units[H3_SOUND1_ARGUMENTS];
};

static struct
{
	void const *scenario;
	struct h3s_net_loop now[H3S_NET_LOOPS], kept[H3S_NET_LOOPS];  /* (the host's) */
	struct h3s_net_loop here[H3S_NET_LOOPS];                      /* (a joiner's: what it started from each slot) */
} h3s_net_loops;

static void loop_net_level(void)
{
	if (h3s_net_loops.scenario != global_scenario_get())
	{
		memset(&h3s_net_loops, 0, sizeof(h3s_net_loops));
		h3s_net_loops.scenario = global_scenario_get();
	}
}

static boolean loop_function(char const *function, boolean *start)
{
	*start = !strcmp(function, "sound_looping_start");
	return *start || !strcmp(function, "sound_looping_stop") || !strcmp(function, "sound_looping_stop_immediately");
}

/* (the host) a loop started or stopped by the scripts, kept for the joiners */
static void loop_net_note(unsigned long datum, char const *function, struct h3_sound1_argument const *a, long n)
{
	boolean start;
	long k, slot = NONE, i;

	if (!sound_net_on() || n < 1 || a[0].kind != H3_SOUND1_ARGUMENT_TAG || !loop_function(function, &start))
		return;
	loop_net_level();
	for (k = 0; k < H3S_NET_LOOPS; k++)
	{
		if (h3s_net_loops.now[k].on && h3s_net_loops.now[k].key == a[0].datum)
			slot = k;
	}
	if (!start)
	{
		if (slot != NONE)
			h3s_net_loops.now[slot].on = FALSE;
		return;
	}
	for (k = 0; slot == NONE && k < H3S_NET_LOOPS; k++)
	{
		if (!h3s_net_loops.now[k].on)
			slot = k;
	}
	if (slot == NONE)
		return;
	memset(&h3s_net_loops.now[slot], 0, sizeof(h3s_net_loops.now[slot]));
	h3s_net_loops.now[slot].on = TRUE;
	h3s_net_loops.now[slot].key = a[0].datum;
	h3s_net_loops.now[slot].datum = datum;
	for (i = 0; i < n && i < H3_SOUND1_ARGUMENTS; i++)
	{
		h3s_net_loops.now[slot].kinds |= (unsigned long)(a[i].kind & 7) << (3 * i);
		h3s_net_loops.now[slot].units[i] = a[i].kind == H3_SOUND1_ARGUMENT_OBJECT ? a[i].object : NONE;
	}
}

/* (the host's checkpoint_take / checkpoint_restore / campaign_start) its loops as h3_sound1_checkpoint keeps them */
static void loop_net_checkpoint(int what)
{
	loop_net_level();
	if (what == H3_SOUND1_CHECKPOINT_TAKE)
		memcpy(h3s_net_loops.kept, h3s_net_loops.now, sizeof(h3s_net_loops.kept));
	else if (what == H3_SOUND1_CHECKPOINT_RESTORE)
		memcpy(h3s_net_loops.now, h3s_net_loops.kept, sizeof(h3s_net_loops.now));
	else
		memset(h3s_net_loops.now, 0, sizeof(h3s_net_loops.now));
}

/* (the network, h3_equipment.c) the host's loop in slot 'which', as an entry (FALSE: none to tell - not a campaign
level's host) */
boolean h3_campaign_net_loop_entry(int which, unsigned char *entry)
{
	struct h3s_net_loop const *l;
	long i;

	if (!sound_net_on() || which < 0 || which >= H3S_NET_LOOPS || game_connection() != _game_connection_network_server ||
		!h3s.gathered || !h3s.script_count)
	{
		return FALSE;
	}
	loop_net_level();
	l = &h3s_net_loops.now[which];
	memset(entry, 0, 44);
	entry[0] = H3S_NET_LOOP;
	entry[1] = (unsigned char)which;
	entry[2] = l->on ? 1 : 0;
	if (l->on)
	{
		sound_net_put32(entry + 8, l->key);
		sound_net_put32(entry + 12, l->datum);
		sound_net_put32(entry + 16, l->kinds);
		for (i = 0; i < H3_SOUND1_ARGUMENTS; i++)
			sound_net_put32(entry + 20 + 4 * i, (unsigned long)l->units[i]);
	}
	return TRUE;
}

/* (a joiner) a call of the host's played here as the host played it: its kinds and units */
static long sound_net_play(unsigned long datum, unsigned long kinds, long const *units, char const *as)
{
	struct h3_sound1_argument a[H3_SOUND1_ARGUMENTS];
	char const *function;
	long n = sound_arguments(datum, a, &function, FALSE), i;

	if (n < 0)
		return -1;
	for (i = 0; i < n; i++)
	{
		short kind = (short)((kinds >> (3 * i)) & 7);

		if (kind == H3_SOUND1_ARGUMENT_OBJECT)
		{
			a[i].object = units[i] != NONE && object_try_and_get(units[i]) ? units[i] : NONE;
			kind = a[i].object != NONE ? H3_SOUND1_ARGUMENT_OBJECT : H3_SOUND1_ARGUMENT_NONE;
		}
		/* (a place the host worked out from the level's own placement: worked out here the same way) */
		else if (kind == H3_SOUND1_ARGUMENT_POINT && a[i].kind != H3_SOUND1_ARGUMENT_POINT)
			kind = H3_SOUND1_ARGUMENT_NONE;
		a[i].kind = kind;
	}
	/* (a loop's stop: the call that started it, its sound tag alone) */
	if (as)
		return h3_sound1_script_call(as, a, 1);
	return h3_sound1_script_call(function, a, n);
}

/* (a co-op joiner) the host's word on a loop slot: the loop this machine started from it stopped, the host's started */
void h3_campaign_net_loop_told(unsigned char const *entry)
{
	struct h3s_net_loop told, *here;
	long i;

	if (!sound_net_on() || entry[0] != H3S_NET_LOOP || entry[1] >= H3S_NET_LOOPS ||
		game_connection() != _game_connection_network_client || !h3s.gathered)
	{
		return;
	}
	loop_net_level();
	memset(&told, 0, sizeof(told));
	told.on = (entry[2] & 1) != 0;
	if (told.on)
	{
		told.key = sound_net_get32(entry + 8);
		told.datum = sound_net_get32(entry + 12);
		told.kinds = sound_net_get32(entry + 16);
		for (i = 0; i < H3_SOUND1_ARGUMENTS; i++)
			told.units[i] = (long)sound_net_get32(entry + 20 + 4 * i);
	}
	here = &h3s_net_loops.here[entry[1]];
	if (here->on == told.on && (!told.on || (here->datum == told.datum && here->key == told.key)))
		return;
	if (here->on)
	{
		sound_net_play(here->datum, here->kinds, here->units, "sound_looping_stop");
		platform_log("h3 campaign: tick %ld: the host's loop %d stopped here", game_time_get(), (int)entry[1]);
	}
	if (told.on && sound_net_play(told.datum, told.kinds, told.units, NULL) >= 0)
		platform_log("h3 campaign: tick %ld: the host's loop %d started here", game_time_get(), (int)entry[1]);
	*here = told;
}

/* a sound call (a group naming one) played: its length in ticks, -1 none */
static long sound_call(unsigned long datum)
{
	struct h3_sound1_argument a[H3_SOUND1_ARGUMENTS];
	char const *function;
	long n = sound_arguments(datum, a, &function, TRUE);
	boolean start;

	if (n < 0)
		return -1;
	/* (a loop's start or stop: its slot's state told, not the call) */
	if (loop_function(function, &start))
		loop_net_note(datum, function, a, n);
	else
		sound_net_note(datum, a, n);
	return h3_sound1_script_call(function, a, n);
}

static void script_run_steps(long script, long tick);

/* ---------- private code: Firefight's waves

ai_place_wave (and its _in_limbo kind: no dropship carries a wave here yet, so both place it where it stands) of a wave for a
group, count squads of it. The wave's makeup: the scenario's own survival squads, as ODST's levels author them - a family of
squads for each kind of wave, one squad a spawn place: sq_sur_initial_<x>_NN (a round's first wave), sq_sur_waveNN_NN (the
waves between: one family at random, none twice in a round while others are left), sq_sur_final_<x>_NN (a round's last),
sq_sur_bonus_round_NN (the bonus round). count of a family's squads are placed, chosen at random. With MCC's game variant the
wave's squad type picks them instead, by the squad templates the squads name (survival_wave_typed); the families are what is
left for a type none of the level's squads plays, and for games with no variant. */

enum { H3S_WAVE_FAMILIES = 48, H3S_WAVE_FAMILY_SQUADS = 16, H3S_WAVE_MEMBERS = 64 };

static struct
{
	char used[H3S_WAVE_FAMILIES][32];   /* (the families the round's waves took) */
	long used_count;
	short round;
} h3s_waves;

/* a squad's family for a wave kind: its name less its last _NN (FALSE: not of that kind) */
/* (l200: no families at all, only its bare spawn places sq_sur_wave_NN - given a squad template's makeup at the gather,
h3_characters.c -: those are every kind's one family, "sq_sur_wave") */
static boolean h3s_wave_bare;

static boolean wave_family(char const *name, short kind, char *family, size_t size)
{
	static char const *const prefixes[NUMBER_OF_H3_SURVIVAL_WAVE_KINDS] = { "initial", "wave", "final", "bonus_round" };
	size_t prefix = strlen(prefixes[kind]);
	char const *tail = strrchr(name, '_'), *kind_at = name + 7;

	if (strncmp(name, "sq_sur_", 7))
		return FALSE;
	if (h3s_wave_bare)
	{
		if (strncmp(name, "sq_sur_wave_", 12) || !name[12] || strspn(name + 12, "0123456789") != strlen(name + 12))
			return FALSE;
		snprintf(family, size, "sq_sur_wave");
		return TRUE;
	}
	/* (a level's arenas: h100's sq_sur_a_.., sq_sur_b_..; sc130's a_, a2_, b_, b2_ - the wave's group picks between them) */
	if (kind_at[0] >= 'a' && kind_at[0] <= 'z' && kind_at[1] == '_')
		kind_at += 2;
	else if (kind_at[0] >= 'a' && kind_at[0] <= 'z' && kind_at[1] >= '0' && kind_at[1] <= '9' && kind_at[2] == '_')
		kind_at += 3;
	/* (sc140's waves between: sq_sur_randomNN_..) */
	if (kind == _h3_survival_wave_main && !strncmp(kind_at, "random", 6) && kind_at[6] >= '0' && kind_at[6] <= '9')
		prefix = 6;
	else if (strncmp(kind_at, prefixes[kind], prefix))
		return FALSE;
	prefix += (size_t)(kind_at - name);
	if (!tail || tail <= name + prefix - 1 || !tail[1] || strspn(tail + 1, "0123456789") != strlen(tail + 1))
		return FALSE;
	/* (the waves between: sq_sur_waveNN_.., not the bare spawn places sq_sur_wave_NN) */
	if (kind == _h3_survival_wave_main && !(name[prefix] >= '0' && name[prefix] <= '9'))
		return FALSE;
	snprintf(family, size, "%.*s", (int)(tail - name), name);
	return TRUE;
}

/* a wave's squad sent at the players: awake wherever it stands, knowing where they are, coming to them. An earlier STAND-IN
for the survival objective's tasks, from before an ODST level's objectives were read; off now - the level's own tasks move
a wave through the arena, and it fights from their areas (sc100: with it the wave closed to 3-5 wu before it fired, without
it it fired from 11-12 wu). HALO_H3_SURVIVAL_ADVANCE=1: on, as before */
static void survival_wave_advance(long squad)
{
	struct h3s_squad const *q = &h3s.squads[squad];

	if (q->encounter == NONE || !q->placed || !(HALO_ENV_TICK("HALO_H3_SURVIVAL_ADVANCE") && atoi(HALO_ENV_TICK("HALO_H3_SURVIVAL_ADVANCE"))))
		return;
	ai_scripting_force_active((long)q->encounter, TRUE);
	ai_scripting_magically_see_players((long)q->encounter);
	ai_scripting_follow_target_players((long)q->encounter);
}

/* (each tick) the wave's living squads told where the players are again, every three seconds */
static void survival_wave_update(void)
{
	long squad;

	if (!h3s_wave_member || !h3_survival_state()->on || (h3s.clock % 90) != 0)
		return;
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		if (h3s_wave_member[squad] && squad_living(squad) > 0)
			survival_wave_advance(squad);
	}
}

/* (ai_place_wave) the wave's squads by its squad type: those of the group whose squad template the type lists (ODST's squads name
their template, which the tool also wrote out as their fire teams); none in the group: the level's. Returns how many were found */
static long survival_wave_typed(short type, unsigned long group_value, long *members, long most_out)
{
	long i, count = 0, found[H3S_WAVE_MEMBERS], found_count = 0, templates = h3_survival_type_templates(type), j, k;
	int pass;
	short taken[16], most[16], fewest[16];
	long tags[16];

	for (pass = (group_value >> 29) == 2 ? 0 : 1; pass < 2 && !found_count; pass++)
	{
		for (i = 0; i < h3s.squad_count && found_count < H3S_WAVE_MEMBERS; i++)
		{
			if ((h3s.squads[i].encounter != NONE || h3s.squads[i].spare) && h3s.squads[i].template_tag != NONE &&
				h3_survival_type_lists_template(type, h3s.squads[i].template_tag) && (pass || squad_in_group(i, (long)(group_value & 0xFFFF))))
				found[found_count++] = i;
		}
	}
	/* (in the order they are to be placed: each template's fewest first, in the type's order, then one at a time from a template
	still under its most, then the rest - each a random squad of its template) */
	if (templates > 16)
		templates = 16;
	for (j = 0; j < templates; j++)
		tags[j] = h3_survival_type_template(type, j, &most[j], &fewest[j]), taken[j] = 0;
	for (pass = 0; pass < 3; pass++)
	{
		for (;;)
		{
			long candidates[16], candidate_count = 0, pick, left;

			for (j = 0; j < templates; j++)
			{
				if (pass == 0 ? taken[j] >= fewest[j] : pass == 1 ? taken[j] >= most[j] : FALSE)
					continue;
				for (k = 0; k < found_count && h3s.squads[found[k]].template_tag != tags[j]; k++)
					;
				if (k < found_count)
					candidates[candidate_count++] = j;
			}
			if (!candidate_count || count >= most_out)
				break;
			j = pass == 0 ? candidates[0] : candidates[rand() % candidate_count];
			for (k = 0, left = 0; k < found_count; k++)
				left += h3s.squads[found[k]].template_tag == tags[j];
			pick = rand() % left;
			for (k = 0; k < found_count; k++)
			{
				if (h3s.squads[found[k]].template_tag == tags[j] && pick-- == 0)
					break;
			}
			members[count++] = found[k];
			found[k] = found[--found_count];
			taken[j]++;
		}
	}
	return count;
}

static void survival_wave_place(short type, unsigned long group_value, long count, char const *who)
{
	short kind = h3_survival_wave_kind();
	struct h3_survival_state const *state = h3_survival_state();
	char families[H3S_WAVE_FAMILIES][32], family[32];
	long family_count = 0, fresh = 0, members[H3S_WAVE_MEMBERS], member_count = 0, i, k, pick, placed = 0, actors = 0;
	boolean in_group = FALSE, ordered = FALSE;
	/* (the arena's letter - sc130's sq_sur_a_.., sq_sur_a2_.. against sq_sur_b_..: that of most of the group's squads, 0 none):
	where the group holds none of the kind, the families of its arena before every one) */
	char arena = 0;

	h3s_wave_bare = FALSE;
	if (!h3s_wave_member)
		h3s_wave_member = calloc((size_t)(h3s.squad_count > 0 ? h3s.squad_count : 1), 1);
	if (!h3s_wave_member)
		return;
	if (h3s_waves.round != state->round || kind == _h3_survival_wave_initial)
		h3s_waves.used_count = 0, h3s_waves.round = state->round;
	/* (the families of the wave's group alone - h100's arena's - where the group holds any of the kind; else every one) */
	in_group = (group_value >> 29) == 2;
	if (in_group)
	{
		long letters[26];

		memset(letters, 0, sizeof(letters));
		for (i = 0; i < h3s.squad_count; i++)
		{
			char const *n = h3s.squads[i].name;

			if (!strncmp(n, "sq_sur_", 7) && n[7] >= 'a' && n[7] <= 'z' && (n[8] == '_' || (n[8] >= '0' && n[8] <= '9')) &&
				squad_in_group(i, (long)(group_value & 0xFFFF)))
				letters[n[7] - 'a']++;
		}
		for (k = 0; k < 26; k++)
			if (letters[k] > (arena ? letters[arena - 'a'] : 0))
				arena = (char)('a' + k);
	}
	/* (the game variant's squad type for the wave, as the scripts give it: the squads whose template it lists - sc100's
	sq_sur_wave01_01 names sq_sur_grunt, which the type "grunts" lists. How many of each of a type's templates: survival_wave_typed's
	order, from the wave tag's first two bytes for each template read as most and fewest (a STAND-IN reading). No such squad: by
	family, below, as before. HALO_H3_SURVIVAL_TYPED=0: by family always) */
	if (type != NONE && !(HALO_ENV_TICK("HALO_H3_SURVIVAL_TYPED") && !atoi(HALO_ENV_TICK("HALO_H3_SURVIVAL_TYPED"))))
	{
		member_count = survival_wave_typed(type, group_value, members, H3S_WAVE_MEMBERS);
		if (member_count > 0)
		{
			char const *name = h3_survival_type_name(type);

			snprintf(family, sizeof(family), "type %d %s", (int)type, name ? name : "?");
			ordered = TRUE;
			goto place;
		}
	}
families:
	for (i = 0; i < h3s.squad_count; i++)
	{
		/* (one made in this level, or a spare that can take a finished squad's encounter) */
		if ((h3s.squads[i].encounter == NONE && !h3s.squads[i].spare) || !wave_family(h3s.squads[i].name, kind, family, sizeof(family)) ||
			(in_group && !squad_in_group(i, (long)(group_value & 0xFFFF))))
			continue;
		if (!in_group && arena && !(!strncmp(h3s.squads[i].name, "sq_sur_", 7) && h3s.squads[i].name[7] == arena &&
			(h3s.squads[i].name[8] == '_' || (h3s.squads[i].name[8] >= '0' && h3s.squads[i].name[8] <= '9'))))
			continue;
		for (k = 0; k < family_count && strcmp(families[k], family); k++)
			;
		if (k == family_count && family_count < H3S_WAVE_FAMILIES)
			snprintf(families[family_count++], sizeof(families[0]), "%s", family);
	}
	/* (the bonus round: ODST's levels have no scenario squads of it - its makeup is the squad template
	sq_sur_bonus_round_01, Grunt Ultras, which the variant's wave names and this file does not make yet -: the waves between's
	squads stand in, so the round has enemies to score on. STAND-IN) */
	if (!family_count && in_group)
	{
		in_group = FALSE;
		goto families;
	}
	/* (an arena with no families of the kind but its first wave's - h100's arena a: sq_sur_a_initial_NN alone, the variant's
	templates making each wave there -: that family, before the other arenas'. STAND-IN until the variant's templates are read) */
	if (!family_count && arena && (kind == _h3_survival_wave_main || kind == _h3_survival_wave_boss))
	{
		kind = _h3_survival_wave_initial;
		goto families;
	}
	if (!family_count && arena)
	{
		arena = 0;
		kind = h3_survival_wave_kind();
		goto families;
	}
	if (!family_count && !h3s_wave_bare)
	{
		h3s_wave_bare = TRUE;
		in_group = (group_value >> 29) == 2;
		goto families;
	}
	if (!family_count && kind == _h3_survival_wave_bonus)
	{
		in_group = (group_value >> 29) == 2;
		kind = _h3_survival_wave_main;
		goto families;
	}
	if (!family_count)
	{
		long named = 0, made = 0;

		for (i = 0; i < h3s.squad_count; i++)
			if (wave_family(h3s.squads[i].name, kind, family, sizeof(family)))
				named++, made += h3s.squads[i].encounter != NONE || h3s.squads[i].spare;
		h3s_wave_bare = FALSE;
		platform_log("h3 survival: %s: no squads for this wave's kind (%d) in %s: nothing placed (%ld of the kind by name, %ld of them made%s)",
			who, (int)kind, h3s.map, named, made, in_group ? ", the wave's group's alone" : "");
		return;
	}
	/* (one not taken this round, while there is one) */
	for (k = 0; k < family_count; k++)
	{
		for (i = 0; i < h3s_waves.used_count && strcmp(h3s_waves.used[i], families[k]); i++)
			;
		if (i == h3s_waves.used_count)
			fresh++;
	}
	if (!fresh)
		h3s_waves.used_count = 0, fresh = family_count;
	pick = rand() % fresh;
	for (k = 0; k < family_count; k++)
	{
		for (i = 0; i < h3s_waves.used_count && strcmp(h3s_waves.used[i], families[k]); i++)
			;
		if (i == h3s_waves.used_count && pick-- == 0)
			break;
	}
	if (k >= family_count)
		k = 0;
	snprintf(family, sizeof(family), "%s", families[k]);
	if (h3s_waves.used_count < H3S_WAVE_FAMILIES)
		snprintf(h3s_waves.used[h3s_waves.used_count++], sizeof(h3s_waves.used[0]), "%s", family);
	for (i = 0; i < h3s.squad_count && member_count < H3S_WAVE_FAMILY_SQUADS; i++)
	{
		char other[32];

		if ((h3s.squads[i].encounter != NONE || h3s.squads[i].spare) && wave_family(h3s.squads[i].name, kind, other, sizeof(other)) &&
			!strcmp(other, family) && (!in_group || squad_in_group(i, (long)(group_value & 0xFFFF))))
			members[member_count++] = i;
	}
place:
	/* (the group's count is this wave's alone) */
	if ((group_value >> 29) == 2)
	{
		if (h3s_wave_group != (long)(group_value & 0xFFFF) || kind != _h3_survival_wave_bonus)
			memset(h3s_wave_member, 0, (size_t)h3s.squad_count);
		h3s_wave_group = (long)(group_value & 0xFFFF);
	}
	if (count < 1)
		count = 1;
	for (; placed < count && member_count > 0; placed++)
	{
		long at = ordered ? 0 : rand() % member_count, squad = members[at];
		struct h3s_squad *q = &h3s.squads[squad];

		/* (the typed wave's in its order: survival_wave_typed) */
		if (ordered)
			memmove(members, members + 1, sizeof(*members) * (size_t)--member_count);
		else
			members[at] = members[--member_count];
		/* (one of an earlier wave, all of it dead: placed again) */
		if (q->placed && squad_living(squad) <= 0)
			q->placed = FALSE;
		if (q->placed)
		{
			placed--;
			continue;
		}
		ai_act(_step_place, (1UL << 29) | (unsigned long)squad, who);
		h3s_wave_member[squad] = 1;
		actors += squad_living(squad);
		survival_wave_advance(squad);
	}
	/* (the bonus round asks each tick while its squads are all up: those that place none not logged) */
	if (placed > 0 || kind != _h3_survival_wave_bonus)
		platform_log("h3 survival: %s places a wave: %s, %ld squads of %ld asked, %ld enemies", who, family, placed, count, actors);
	h3s_wave_bare = FALSE;
}

static boolean continuous_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_CONTINUOUS") && !atoi(getenv("HALO_H3_CONTINUOUS")));
	return on != 0;
}

/* a thread's steps this tick, its static scripts' parameters its own */
static void script_run(long script, long tick)
{
	long before = h3s_frame_script;

	h3s_frame_script = script;
	script_run_steps(script, tick);
	h3s_frame_script = before;
}

/* (a (if (cinematic_skip_start) ...) taken, not one of the cinematics played here - those skip themselves) the
block skippable: the engine's skip window open, the block's end kept for the player's skip */
static void skip_block_begun(long script, struct h3s_script const *s, struct h3s_step const *step)
{
	unsigned char const *e = expression_at((unsigned long)step->b);
	long called = e ? expression_script(e) : NONE;

	if (called == NONE || strcmp(h3s.scripts[called].name, "cinematic_skip_start") || step->a <= s->pc || h3cin.playing != NONE)
		return;
	h3cam.block_thread = script;
	h3cam.block_begin = s->pc;
	h3cam.block_end = step->a;
	h3cam.block_depth = s->depth;
	cinematic_skip_start();
	run_event("cinematic", "%s: a skippable block begins (steps %ld to %ld)", s->name, s->pc, step->a);
}

static void skip_block_over(char const *why)
{
	if (h3cam.block_thread == NONE)
		return;
	run_event("cinematic", "%s: the skippable block is over (%s)", h3s.scripts[h3cam.block_thread].name, why);
	h3cam.block_thread = NONE;
	if (h3cin.playing == NONE)
		cinematic_skip_stop();
}

/* (h3_cinematic_skip, the player's skip with no cinematic of ours playing) a skippable block ended as the revert to
its checkpoint would end it: its thread on after the block, a movie's screen and the scripts' camera let go */
static boolean skip_block_skip(void)
{
	struct h3s_script *s;

	if (h3cam.block_thread == NONE || h3cam.block_thread >= h3s.script_count)
		return FALSE;
	s = &h3s.scripts[h3cam.block_thread];
	if (!s->running || s->depth < h3cam.block_depth)
	{
		skip_block_over("its thread gone");
		return FALSE;
	}
	s->depth = h3cam.block_depth;
	s->pc = h3cam.block_end;
	s->wake_tick = h3s.clock;
	s->wait_deadline = 0;
	if (h3cam.bink)
	{
		h3cam.bink = FALSE;
		hs_compile_and_evaluate("cinematic_stop");
	}
	h3cam.set = FALSE;
	h3cam.control = FALSE;
	hs_compile_and_evaluate("camera_control 0");
	hs_compile_and_evaluate("fade_in 0 0 0 15");
	run_event("cinematic", "%s: the skippable block skipped by the player (on at step %ld)", s->name, h3cam.block_end);
	skip_block_over("skipped");
	return TRUE;
}

static void script_run_steps(long script, long tick)
{
	struct h3s_script *s = &h3s.scripts[script];
	long budget = H3S_STEPS_A_TICK;

	if (!s->running || s->wake_tick > tick)
		return;
	while (budget-- > 0)
	{
		struct h3s_step const *step = &h3s.steps[s->pc];
		float value;

		/* (a skippable block's thread past its end, or out of it: the block over) */
		if (script == h3cam.block_thread && s->depth == h3cam.block_depth && (s->pc >= h3cam.block_end || s->pc < h3cam.block_begin))
			skip_block_over("its end");
		switch (step->kind)
		{
		case _step_end:
			if (s->depth > 0)
			{
				s->pc = s->stack[--s->depth];
				continue;
			}
			/* (a continuous script runs again from its start next tick, as HaloScript's do - they never
			ran before: 050's gs_door_positions (the warehouse doors), 070's zone set loads, 030's tethers, 020/050/120's
			kill volumes. HALO_H3_CONTINUOUS=0: as before) */
			if (s->type == 2 && continuous_on() && step->b == 1)
			{
				/* (sleep_forever: dormant until a wake, which goes on after it) */
				s->running = FALSE;
				s->resume_pc = s->pc + 1;
				return;
			}
			if (s->type == 2 && continuous_on())
			{
				s->pc = s->first_step;
				s->wake_tick = tick + 1;
				return;
			}
			s->running = FALSE;
			return;
		case _step_wait:
		{
			boolean known = evaluate((unsigned long)step->a, &value, 0);

			/* (the harness: a wait on what is not known here - the player in a
			vehicle's seat, a door's position, a global a command script sets -
			stands like a false one until its own timeout or the harness passes it) */
			boolean held = !known && h3r.mode && h3r.hold && run_thread_counts(s);

			if (!known && s->waiting_since == NONE)
				unknown_tally((unsigned long)step->a);
			if (held)
				known = TRUE, value = 0.0f;
			if (known && value == 0.0f && s->waiting_since != NONE && s->wait_deadline && tick >= s->wait_deadline)
			{
				h3s.waits_timed_out++;
				if (h3s.log)
					platform_log("h3 campaign: %s: its wait's own timeout passed at tick %ld", s->name, tick);
			}
			else if (known && value == 0.0f)
			{
				if (s->waiting_since == NONE)
				{
					float timeout;

					s->wait_deadline = (unsigned long)step->b != 0xFFFFFFFFUL && evaluate((unsigned long)step->b, &timeout, 0) &&
						timeout > 0.0f ? tick + (long)timeout : 0;
					s->waiting_since = tick;
					if (h3s.log)
					{
						unsigned char const *e = expression_at((unsigned long)step->a);
						unsigned long argument = 0xFFFFFFFFUL;
						unsigned char const *name = e && expression_is_group(e) ? expression_at(get32(e + 0x10)) : NULL;
						unsigned char const *first = NULL;
						long volume = NONE;

						if (e && expression_is_group(e) && group_function(e, &argument) == _h3s_volume_test_players &&
							(first = expression_at(argument)) != NULL)
						{
							volume = (long)(short)(get32(first + 0x10) & 0xFFFF);
						}
						if (volume >= 0 && volume < h3s.volume_count)
						{
							struct h3s_volume const *v = &h3s.volumes[volume];

							platform_log("h3 campaign: %s waits for the player in %s (corner %.1f %.1f %.1f, forward %.2f %.2f, extents %.1f %.1f %.1f) "
								"from tick %ld", s->name, v->name, v->corner[0], v->corner[1], v->corner[2], v->forward[0], v->forward[1],
								v->extents[0], v->extents[1], v->extents[2], tick);
						}
						else
							platform_log("h3 campaign: %s waits (%s) from tick %ld", s->name, name ? expression_text(name) : "a value", tick);
					}
				}
				return;
			}
			if (s->waiting_since != NONE)
				h3s.waits_passed++, h3s.progress++;
			s->waiting_since = NONE;
			s->wait_deadline = 0;
			s->pc++;
			break;
		}
		case _step_sound:
		{
			long length = sound_call((unsigned long)step->a);

			s->pc++;
			if (length > 0 && sound_waits() && sound_call_blocking((unsigned long)step->a))
			{
				s->wake_tick = tick + length;
				return;
			}
			break;
		}
		case _step_sleep:
			s->pc++;
			/* (a line or sound slept on - (sleep (ai_play_line ..)) - played, and its length waited;
			HALO_H3_SOUND1_WAITS=0: not waited, as before) */
			{
				long length = sound_call((unsigned long)step->a);

				if (length > 0 && sound_waits())
				{
					s->wake_tick = tick + length;
					return;
				}
			}
			if (evaluate((unsigned long)step->a, &value, 0) && value > 0.0f)
			{
				s->wake_tick = tick + (long)value;
				return;
			}
			/* (a waited begin's period - b ticks when it has none, or one not known here: never no sleep in its loop) */
			if (step->b > 0)
			{
				s->wake_tick = tick + step->b;
				return;
			}
			break;
		case _step_place:
		case _step_erase:
		case _step_kill:
			ai_act(step->kind, (unsigned long)step->a, s->name);
			s->pc++;
			break;
		case _step_sleep_other:
			/* (another script asleep for ever - a continuous one goes on where it was when woken; it, or this
			one, stops here) */
			if (step->a >= 0 && step->a < h3s.script_count)
			{
				struct h3s_script *w = &h3s.scripts[step->a];

				s->pc++;
				if (w == s)
				{
					s->running = FALSE;
					s->resume_pc = s->type == 2 ? s->pc : 0;
					run_event("beat", "%s puts itself to sleep for ever (named)", s->name);
					return;
				}
				if (w->running)
				{
					w->running = FALSE;
					w->resume_pc = w->type == 2 && w->pc > 0 ? w->pc : 0;
					run_event("beat", "%s puts %s to sleep for ever (type %d)", s->name, w->name, (int)w->type);
				}
				break;
			}
			s->pc++;
			break;
		case _step_wake:
			if (step->a >= 0 && step->a < h3s.script_count && h3s.scripts[step->a].type == 1)
			{
				if (!h3s.scripts[step->a].ever)
				{
					h3s.scripts[step->a].ever = TRUE;
					h3s.beats++;
					h3s.progress++;
					run_event("beat", "%s wakes %s (%ld of %ld)", s->name, h3s.scripts[step->a].name, h3s.beats, h3s.beats_total);
				}
				script_start(step->a);
			}
			/* (a continuous script asleep for ever - sleep_forever - goes on after it) */
			else if (step->a >= 0 && step->a < h3s.script_count && h3s.scripts[step->a].type == 2 && continuous_on() &&
				!h3s.scripts[step->a].running && h3s.scripts[step->a].resume_pc > 0)
			{
				struct h3s_script *w = &h3s.scripts[step->a];

				w->running = TRUE;
				w->pc = w->resume_pc;
				w->depth = 0;
				w->wake_tick = 0;
				w->waiting_since = NONE;
				run_event("beat", "%s wakes %s (continuous)", s->name, w->name);
			}
			s->pc++;
			break;
		case _step_objective:
		{
			long squad;

			for (squad = 0; squad < h3s.squad_count; squad++)
			{
				if (ai_value_names((unsigned long)step->a, squad))
				{
					boolean changed = h3s.squads[squad].objective != (short)step->b;

					h3s.squads[squad].objective = (short)step->b;
					if (changed)
						squad_migrate(squad, (short)step->b, s->name);
				}
			}
			s->pc++;
			break;
		}
		case _step_zone_volume:
			/* (a zone-set switch volume - "zone_set:<set>" commit, "begin_zone_set:<set>" begin, a
			trailing ":*" every one of that set's - turned on or off; only enabled volumes switch the zone set (segment_check).
			020: sets 1, 3, 4, 8, 9, 10 switched off at the start, set 10's on only after set 9 is active. HALO_H3_ZONE_VOLUME_ENABLE=0:
			ignored, as before) */
			if (!(HALO_ENV_TICK("HALO_H3_ZONE_VOLUME_ENABLE") && !atoi(HALO_ENV_TICK("HALO_H3_ZONE_VOLUME_ENABLE"))) && evaluate((unsigned long)step->b, &value, 0))
			{
				char const *pattern = expression_text(expression_at((unsigned long)step->a));
				size_t length = strlen(pattern);
				boolean any = length >= 2 && !strcmp(pattern + length - 2, ":*");
				long k, changed = 0;

				for (k = 0; k < h3s.zone_set_volume_count; k++)
				{
					long v = h3s.zone_set_volumes[k].volume;
					char const *name = v >= 0 && v < h3s.volume_count ? h3s.volumes[v].name : "";
					boolean match = any ? (!strncmp(name, pattern, length - 1) || (strlen(name) == length - 2 && !strncmp(name, pattern, length - 2))) :
						!strcmp(name, pattern);

					if (match && h3s.zone_set_volumes[k].disabled != (value == 0.0f))
					{
						h3s.zone_set_volumes[k].disabled = value == 0.0f;
						changed++;
					}
				}
				if (changed || h3s.log)
					run_event("zone", "%s turns %s the zone-set volume%s %s (%ld changed)", s->name, value != 0.0f ? "on" : "off", any ? "s" : "", pattern,
						changed);
			}
			s->pc++;
			break;
		case _step_bink:
			/* (130's ending credits are a Bink movie (play_credits_unskippable, then a sleep of its
			length, about 351 s, then stop_bink_movie and 130lc_epilogue). Movies are not played here: the player stood in the
			level with his HUD and gun for its length. Now the screen is black and the HUD hidden for it (cinematic_start, a fade
			to black), as the movie's screen would be. A known gap: the credits themselves are not shown. HALO_H3_BINK_BLACK=0:
			as before) */
			/* (now the scenario's own view under it, not black: the scripts move the camera through its
			credits_background points (epilogue_camera) with the credits' music, and only the movie's frames are
			missing. HALO_H3_BINK_BLACK=1: the black screen, as before) */
			if (!(HALO_ENV_TICK("HALO_H3_BINK_BLACK") && !atoi(HALO_ENV_TICK("HALO_H3_BINK_BLACK"))))
			{
				boolean black = HALO_ENV_TICK("HALO_H3_BINK_BLACK") && atoi(HALO_ENV_TICK("HALO_H3_BINK_BLACK"));

				if (step->a)
				{
					hs_compile_and_evaluate("cinematic_start");
					if (black)
						hs_compile_and_evaluate("fade_out 0 0 0 0");
				}
				else
				{
					hs_compile_and_evaluate("cinematic_stop");
					if (black)
						hs_compile_and_evaluate("fade_in 0 0 0 15");
				}
				h3cam.bink = step->a != 0;
				run_event("cinematic", "%s: a Bink movie %s (not played here: the scenario's view under it, the HUD hidden - a known gap)",
					s->name, step->a ? "begins" : "ends");
			}
			s->pc++;
			break;
		case _step_camera:
			if (step->a == NONE)
			{
				/* (camera_control) */
				if (evaluate((unsigned long)step->b, &value, 0))
				{
					h3cam.control = value != 0.0f;
					if (!h3cam.control)
						h3cam.set = FALSE;
					hs_compile_and_evaluate(h3cam.control ? "camera_control 1" : "camera_control 0");
				}
			}
			else
			{
				/* (camera_set point ticks: from where the camera is to the point, over the ticks) */
				float ticks = 0.0f;

				if (!evaluate((unsigned long)step->b, &ticks, 0))
					ticks = 0.0f;
				if (h3cam.set && ticks > 0.0f)
				{
					float f = h3cam.ticks > 0 ? (float)(h3s.clock - h3cam.from_clock) / (float)h3cam.ticks : 1.0f;

					f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
					h3cam.from_position[0] += (h3cam.position[0] - h3cam.from_position[0]) * f;
					h3cam.from_position[1] += (h3cam.position[1] - h3cam.from_position[1]) * f;
					h3cam.from_position[2] += (h3cam.position[2] - h3cam.from_position[2]) * f;
					h3cam.from_yaw += (h3cam.yaw - h3cam.from_yaw) * f;
					h3cam.from_pitch += (h3cam.pitch - h3cam.from_pitch) * f;
				}
				memcpy(h3cam.position, h3cam.points[step->a].position, sizeof(h3cam.position));
				h3cam.yaw = h3cam.points[step->a].yaw;
				h3cam.pitch = h3cam.points[step->a].pitch;
				if (!h3cam.set || ticks <= 0.0f)
				{
					memcpy(h3cam.from_position, h3cam.position, sizeof(h3cam.position));
					h3cam.from_yaw = h3cam.yaw;
					h3cam.from_pitch = h3cam.pitch;
				}
				/* (the shorter way round) */
				while (h3cam.yaw - h3cam.from_yaw > 3.14159265f)
					h3cam.from_yaw += 6.2831853f;
				while (h3cam.from_yaw - h3cam.yaw > 3.14159265f)
					h3cam.from_yaw -= 6.2831853f;
				h3cam.from_clock = h3s.clock;
				h3cam.ticks = (long)ticks;
				h3cam.set = TRUE;
				if (!h3cam.control)
				{
					h3cam.control = TRUE;
					hs_compile_and_evaluate("camera_control 1");
				}
				run_event("camera", "%s: the camera to %s over %ld ticks", s->name, h3cam.points[step->a].name, h3cam.ticks);
			}
			s->pc++;
			break;
		case _step_text:
		{
			unsigned char const *e = expression_at((unsigned long)step->b);

			if (step->a == _h3s_text_title || step->a == _h3s_text_line)
			{
				/* (the argument is a cutscene title: its name the expression's text, its index the value) */
				long title = e ? h3_campaign_text_title_named(expression_text(e), (long)(short)(get32(e + 0x10) & 0xFFFF)) : NONE;
				boolean shown = step->a == _h3s_text_title ? h3_campaign_text_title_show(title) : h3_campaign_text_line_show(title);

				run_event("text", "%s: %s %s: %s\"%s\"", s->name, step->a == _h3s_text_title ? "chapter title" : "the HUD's objective line",
					e ? expression_text(e) : "?", shown ? "" : "no such title ", h3_campaign_text_title_words(title));
			}
			else if (step->a == _h3s_nav_point_on || step->a == _h3s_nav_point_off)
			{
				/* (a team, a cutscene flag and - raising it - how far over the flag the point sits) */
				unsigned char const *flag_expression = e ? expression_at(expression_next(e)) : NULL;
				long flag = expression_index(flag_expression);
				float offset = 0.0f;

				if (flag_expression && step->a == _h3s_nav_point_on)
					evaluate(expression_next(flag_expression), &offset, 0);
				if (flag >= 0 && flag < h3s.flag_count)
				{
					h3_campaign_text_nav_point(step->a == _h3s_nav_point_on, flag, h3s.flags[flag], offset);
					run_event("text", "%s: the navigation point at flag %s (%.1f %.1f %.1f, %.2f over it) %s", s->name, expression_text(flag_expression),
						(double)h3s.flags[flag][0], (double)h3s.flags[flag][1], (double)h3s.flags[flag][2], (double)offset,
						step->a == _h3s_nav_point_on ? "raised" : "taken down");
				}
			}
			else if (step->a == _h3s_objectives_clear)
			{
				h3_campaign_text_objectives(H3_CAMPAIGN_TEXT_OBJECTIVES_CLEAR, NONE);
				run_event("text", "%s: the objectives cleared", s->name);
			}
			else if (evaluate((unsigned long)step->b, &value, 0))
			{
				h3_campaign_text_objectives(step->a == _h3s_objectives_show ? H3_CAMPAIGN_TEXT_OBJECTIVES_SHOW : H3_CAMPAIGN_TEXT_OBJECTIVES_FINISH,
					(long)value);
				run_event("text", "%s: objectives %s up to %ld: \"%s\"", s->name, step->a == _h3s_objectives_show ? "shown" : "done", (long)value,
					h3_campaign_text_objective_words((long)value));
			}
			s->pc++;
			break;
		}
		case _step_won:
			if (!h3s.won)
			{
				h3s.won = TRUE;
				h3s.won_at = tick;
				h3s.progress++;
				platform_log("h3 campaign: %s calls game_won at tick %ld: the mission's scripts have reached its end", s->name, tick);
				run_event("won", "%s calls game_won", s->name);
			}
			s->pc++;
			break;
		case _step_device:
		{
			long name = step->a & 0xFFFF;

			if (!(name >= 0 && name < H3S_MAXIMUM_DEVICES && evaluate((unsigned long)step->b, &value, 0)) && HALO_ENV_TICK("HALO_H3_CALL_LOG"))
				platform_log("h3 campaign: tick %ld: %s: a device set of name %ld skipped (%s)", tick, s->name, name,
					name >= H3S_MAXIMUM_DEVICES ? "name past the table" : "its value not known here");
			if (name >= 0 && name < H3S_MAXIMUM_DEVICES && evaluate((unsigned long)step->b, &value, 0))
			{
				float time = 0.0f;

				h3s.device_position[name] = value;
				h3s.device_known[name] = TRUE;
				h3s.device_serial[name]++;
				h3s.device_immediate[name] = (step->a & (1L << 16)) != 0;
				devices_control_set(name, value);
				/* (device_animate_position DEVICE POSITION TIME ACCELERATION DECELERATION ..: the time it takes) */
				if (step->a & (1L << 17))
				{
					unsigned char const *position = expression_at((unsigned long)step->b);
					unsigned long next = position ? expression_next(position) : 0;

					if (!(next && expression_at(next) && evaluate(next, &time, 0) && time > 0.0f && time < 600.0f))
						time = 0.0f;
				}
				h3s.device_time[name] = time;
				/* (every scripted set logged once per change of value, bound to a machine or not - 050's
				warehouse doors door_sm_wh06/07 left no line) */
				if (h3s.device_logged[name] != value + 1000.0f)
				{
					h3s.device_logged[name] = value + 1000.0f;
					run_event("device", "%s sets %s to %.2f%s%s", s->name, name < h3s.object_count ? h3s.objects[name].name : "?", value,
						h3s.device_immediate[name] ? " (immediate)" : "", devices_bound(name) ? "" : "; no machine of the level bound to it now");
				}
			}
			s->pc++;
			break;
		}
		case _step_object:
			object_step(step->a, step->b, s->name);
			s->pc++;
			break;
		case _step_equipment:
		{
			float reset = 1.0f;

			if ((unsigned long)step->b != 0xFFFFFFFFUL && !evaluate((unsigned long)step->b, &reset, 0))
				reset = 1.0f;
			equipment_step(step->a, reset != 0.0f, s->name);
			s->pc++;
			break;
		}
		case _step_shield:
			if (evaluate((unsigned long)step->b, &value, 0))
				stand_in_shield_set(step->a, value, s->name);
			s->pc++;
			break;
		case _step_teleport:
			h3s_player_teleport(step->a, s->name, (short)step->b, 0);
			s->pc++;
			break;
		case _step_vignette:
			vehicle_vignette((unsigned long)step->a, step->b, s);
			s->pc++;
			break;
		case _step_reserve_seat:
			vehicle_reserve_seat((unsigned long)step->a, (unsigned long)step->b, s);
			s->pc++;
			break;
		case _step_device_flag:
			if (step->a & (1L << 20))
			{
				/* (a parameter's device: bound now, in this call's frame) */
				long name = expression_index(expression_at((unsigned long)(step->a & 0xFFFF)));

				if (name >= 0 && name < H3S_MAXIMUM_DEVICES && evaluate((unsigned long)step->b, &value, 0))
					devices_flag(name, (step->a >> 16) & 0xF, value, s->name);
			}
			else if (evaluate((unsigned long)step->b, &value, 0))
				devices_flag(step->a & 0xFFFF, step->a >> 16, value, s->name);
			else if (HALO_ENV_TICK("HALO_H3_SET_LOG"))
				run_event("set", "%s: a device flag of %s with a value not known", s->name,
					(step->a & 0xFFFF) < h3s.object_count ? h3s.objects[step->a & 0xFFFF].name : "?");
			s->pc++;
			break;
		case _step_gp:
			if (step->a >= 0 && step->a < h3s_gp_count && evaluate((unsigned long)step->b, &value, 0))
			{
				if (h3s_gp[step->a].value != value)
					platform_log("h3 campaign: tick %ld: %s: progress %s = %g", tick, s->name, h3s_gp[step->a].name, (double)value);
				h3s_gp[step->a].value = value;
			}
			s->pc++;
			break;
		case _step_kill_volume:
			h3s.kill_volume_off[step->a] = step->b ? 0 : 1;
			if (h3s.log || HALO_ENV_TICK("HALO_H3_KILL_LOG"))
				run_event("kill", "%s: kill volume %s %s", s->name, step->a < h3s.volume_count ? h3s.volumes[step->a].name : "?", step->b ? "enabled" : "disabled");
			s->pc++;
			break;
		case _step_device_group:
			if ((step->a & 0xFFFF) < H3S_MAXIMUM_DEVICE_GROUPS && evaluate((unsigned long)step->b, &value, 0))
			{
				long group = step->a & 0xFFFF;

				h3s.group_value[group] = value;
				h3s.group_known[group] = TRUE;
				h3s.group_serial[group]++;
				h3s.group_immediate[group] = (step->a & (1L << 16)) != 0;
			}
			s->pc++;
			break;
		case _step_fly:
		{
			float tolerance = 0.5f;

			if (step->b != -1)
				evaluate((unsigned long)step->b, &tolerance, 0);
			if (!vehicle_fly(s, step->a, tolerance, tick))
				return;
			s->pc++;
			break;
		}
		case _step_speed:
			if (s->cs_vehicle != NONE && s->cs_vehicle < h3sv.vehicle_count && evaluate((unsigned long)step->a, &value, 0))
				h3sv.vehicles[s->cs_vehicle].speed = value;
			s->pc++;
			break;
		case _step_unload:
		case _step_load:
		{
			unsigned char const *seat = expression_at((unsigned long)step->b);
			long vehicle = vehicle_of_expression((unsigned long)step->a, s);
			char const *seat_name = seat && (get16(seat + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? expression_text(seat) : "";

			unsigned char const *loaded = seat ? expression_at(expression_next(seat)) : NULL;

			if (step->kind == _step_unload)
				vehicle_unload(vehicle, seat_name, s->name);
			/* (the player loaded - 040's start, the Chief in Johnson's Warthog -: put in its seat) */
			else if (loaded && expression_is_player(loaded, 0) && vehicle != NONE && !h3sv.vehicles[vehicle].dropship &&
				vehicle_there(&h3sv.vehicles[vehicle]))
			{
				long player = local_player_get_player_index(0);
				long unit = player != NONE ? player_get(player)->unit_index : NONE;

				if (unit != NONE && object_try_and_get(unit) && object_get(unit)->object.parent_object_index == NONE)
				{
					/* (the made vehicle's seat of that kind - Halo 3's warthog_p is the kit Warthog's W-passenger:
					by its label alone the enter failed and he was put in the driver's seat, and 040's intro Warthog,
					Johnson's to drive, was his. HALO_H3_SEAT_KINDS=0: as before) */
					char const *label = seat_name;

					if (!(HALO_ENV_TICK("HALO_H3_SEAT_KINDS") && !atoi(HALO_ENV_TICK("HALO_H3_SEAT_KINDS"))))
					{
						struct unit_definition *definition = unit_definition_get(object_get(h3sv.vehicles[vehicle].object)->definition_index);
						short k;

						for (k = 0; k < definition->unit.seats.count; k++)
						{
							struct unit_seat const *candidate = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat);

							if (!unit_seat_filled(h3sv.vehicles[vehicle].object, k) && vehicle_seat_is(candidate, seat_name))
							{
								label = candidate->label;
								break;
							}
						}
					}
					unit_scripting_enter_vehicle(unit, h3sv.vehicles[vehicle].object, label);
					if (object_get(unit)->object.parent_object_index == NONE)
						player_enter_vehicle(unit, h3sv.vehicles[vehicle].object);
					run_event("vehicle", "%s: the player into the %s (%s): %s", s->name, vehicle_short_name(h3sv.vehicles[vehicle].palette), seat_name,
						object_get(unit)->object.parent_object_index != NONE ? "seated" : "not seated");
				}
			}
			else
				vehicle_load(vehicle, loaded ? ai_value_of(loaded) : 0, seat_name, s->name);
			s->pc++;
			break;
		}
		case _step_enter:
		{
			unsigned char const *ai = expression_at((unsigned long)step->a);
			unsigned char const *vehicle = ai ? expression_at(expression_next(ai)) : NULL;
			unsigned char const *seat = vehicle ? expression_at(expression_next(vehicle)) : NULL;

			if (vehicle)
				vehicle_load(vehicle_of_expression(expression_next(ai), s), ai_value_of(ai),
					seat && (get16(seat + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? expression_text(seat) : "", s->name);
			s->pc++;
			break;
		}
		case _step_cs_run:
		{
			long squad;

			for (squad = 0; squad < h3s.squad_count && step->b >= 0 && step->b < h3s.script_count; squad++)
			{
				struct h3s_script *t = &h3s.scripts[step->b];
				long vehicle = NONE;

				if (!ai_value_names((unsigned long)step->a, squad))
					continue;
				vehicle = vehicle_for_command((unsigned long)step->a, squad);
				if (t->running && t->cs_squad == squad)
					break;
				t->cs_vehicle = vehicle;
				t->cs_squad = (short)squad;
				t->running = FALSE;
				script_start(step->b);
				run_event("vehicle", "%s runs %s on %s%s", s->name, t->name, h3s.squads[squad].name, vehicle != NONE ? " (its vehicle)" : "");
				break;
			}
			s->pc++;
			break;
		}
		case _step_ai_vehicle_exit:
			vehicles_exit(ai_value_of(expression_at((unsigned long)step->a)), s->name);
			s->pc++;
			break;
		case _step_unit_kill:
		{
			long unit = expression_object_unit(expression_at((unsigned long)step->a)), vehicle = NONE;
			long player = local_player_get_player_index(0);

			/* (a vehicle made here - a handle -: it dies. The player too - 020's evac_hangar_kill_player,
			050's lakebed and 120's ziggurat kill volumes are continuous scripts that unit_kill him (they never ran before);
			HALO_H3_SCRIPT_KILL_PLAYER=0: the player never, as before) */
			if (unit == NONE && (vehicle = vehicle_of_expression((unsigned long)step->a, NULL)) != NONE && vehicle_there(&h3sv.vehicles[vehicle]))
				unit = h3sv.vehicles[vehicle].object;
			if (unit == NONE && expression_is_player(expression_at((unsigned long)step->a), 0) && player != NONE &&
				!(HALO_ENV_TICK("HALO_H3_SCRIPT_KILL_PLAYER") && !atoi(HALO_ENV_TICK("HALO_H3_SCRIPT_KILL_PLAYER"))))
				unit = player_get(player)->unit_index;
			if (unit != NONE && object_try_and_get(unit) && player != NONE && unit == player_get(player)->unit_index)
			{
				if (!(HALO_ENV_TICK("HALO_H3_SCRIPT_KILL_PLAYER") && !atoi(HALO_ENV_TICK("HALO_H3_SCRIPT_KILL_PLAYER"))))
				{
					/* (the play harness's deathless player - cheat_deathless_player - is put back where he last
					stood clear, as from a kill trigger volume, not killed: 050's gs_lb_kill_player (the lakebed floor,
					volume_lakebed_b, z under about -6.6) ended deathless runs in a death loop. A mortal run and a
					person playing: killed, as the scripts say. HALO_H3_PLAY_SCRIPT_KILL_PUT_BACK=0: killed, as before) */
					if (h3r.mode == 2 && cheat.deathless_player &&
						!(HALO_ENV_TICK("HALO_H3_PLAY_SCRIPT_KILL_PUT_BACK") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SCRIPT_KILL_PUT_BACK"))))
					{
						if (!campaign_script_kill)
							run_event("death", "%s would kill the player (unit_kill): deathless - put back as from a kill volume", s->name);
						campaign_script_kill = s->name;
					}
					else
					{
						run_event("death", "%s kills the player (unit_kill)", s->name);
						unit_kill(unit);
					}
				}
			}
			else if (unit != NONE && object_try_and_get(unit))
				unit_kill(unit);
			s->pc++;
			break;
		}
		case _step_player_exit:
		{
			long player = local_player_get_player_index(0);
			long unit = step->a > 0 ? player_slot_unit((short)step->a) : player != NONE ? player_get(player)->unit_index : NONE;

			if (unit != NONE && object_try_and_get(unit) && object_get(unit)->object.parent_object_index != NONE)
			{
				unit_scripting_exit_vehicle(unit);
				run_event("vehicle", "%s: the player out of his vehicle", s->name);
			}
			s->pc++;
			break;
		}
		case _step_volume_teleport:
		{
			real_point3d here;

			short slot, behind = 0;

			if (player_position(&here) && !volume_holds(step->a, &here))
				h3s_player_teleport(step->b, s->name, 0, behind++);
			/* (co-op: each other player outside it too, a step behind the one before) */
			for (slot = 1; slot < H3_COOP_MAXIMUM_PLAYERS && h3_coop_active(); slot++)
			{
				long unit = player_slot_unit(slot);

				if (unit == NONE)
					continue;
				object_get_origin(unit, &here);
				if (!volume_holds(step->a, &here))
					h3s_player_teleport(step->b, s->name, slot, behind++);
			}
			s->pc++;
			break;
		}
		case _step_ai_point_teleport:
		{
			long player = local_player_get_player_index(0);
			long unit = step->b > 0 ? player_slot_unit((short)step->b) : player != NONE ? player_get(player)->unit_index : NONE;
			float const *p = h3sv.points[step->a].position;

			if (unit != NONE && object_try_and_get(unit) && h3_level_point_bsp(p, 0xFFFFFFFFUL) ==
				(h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp()))
			{
				real_point3d place;

				place.x = p[0], place.y = p[1], place.z = p[2] + 0.1f;
				object_set_position(unit, &place, NULL, NULL);
				h3s.teleports++;
				run_event("teleport", "%s: the player to the point %s at %.1f %.1f %.1f", s->name, h3sv.points[step->a].name, p[0], p[1], p[2]);
			}
			s->pc++;
			break;
		}
		case _step_erase_current:
			if (s->cs_squad != NONE && s->cs_squad < h3s.squad_count)
			{
				struct h3s_squad *q = &h3s.squads[s->cs_squad];

				vehicles_remove_squad(s->cs_squad, s->name);
				if (q->placed && q->encounter != NONE)
				{
					if (step->a)
						ai_scripting_kill((long)q->encounter);
					else
						ai_scripting_erase((long)q->encounter);
				}
			}
			s->pc++;
			break;
		case _step_save:
			/* (HALO_H3_CHECKPOINTS=0: none asked, as before) */
			if (!(HALO_ENV_TICK("HALO_H3_CHECKPOINTS") && !atoi(HALO_ENV_TICK("HALO_H3_CHECKPOINTS"))))
			{
				if (step->a)
					main_save_map_no_timeout();
				else
				{
					safe_wait_report("another asked");
					main_save_map_safe();
					h3s_safe_wait.pending = TRUE;
					h3s_safe_wait.since = h3s.clock;
					snprintf(h3s_safe_wait.who, sizeof(h3s_safe_wait.who), "%s", s->name);
				}
				h3s.checkpoint.asked++;
				run_event("save", "%s asks for a checkpoint (%s)", s->name, step->a ? "at once" : "when safe");
				if (h3s.log)
					platform_log("h3 campaign: %s asks for a checkpoint (%s) at tick %ld", s->name, step->a ? "at once" : "when safe", tick);
			}
			s->pc++;
			break;
		case _step_call:
			/* (a mission's cinematic: played, the thread waits for its end) */
			if (step->a >= 0 && step->a < h3s.script_count && h3cin_named(h3s.scripts[step->a].name) != NONE &&
				h3cin_start(h3cin_named(h3s.scripts[step->a].name), script))
			{
				s->pc++;
				s->wake_tick = tick + h3cin.list[h3cin.playing].frames + 2;
				return;
			}
			/* (a cinematic with no frames here - 120la_halo_arrival: 3 scenes, 0 frames - is skipped, as a player who
			skips it: before, its script's body (the cutscene's timing, about 70 s of sleeps) ran while the player was free,
			and 120's walker went from the crash site down to the valley floor before cin_halo_intro teleported him back to
			player0_start at 72.8 s (the "climb" blocker after it). cinematic_skip_start answered yes, so the
			skip is here. HALO_H3_CINEMATIC_EMPTY_SKIP=0: its body run, as before) */
			if (step->a >= 0 && step->a < h3s.script_count && h3cin_named(h3s.scripts[step->a].name) != NONE && h3cin_enabled() &&
				(!h3cin.list[h3cin_named(h3s.scripts[step->a].name)].frames ||
					(h3cin_kind(h3s.scripts[step->a].name) != 'l' && h3cin_kind(h3s.scripts[step->a].name) != 0)) &&
				!(HALO_ENV_TICK("HALO_H3_CINEMATIC_EMPTY_SKIP") && !atoi(HALO_ENV_TICK("HALO_H3_CINEMATIC_EMPTY_SKIP"))))
			{
				/* (one with scenes is a real cutscene whose frames this port does not read - 120la,
				120lc, 030la, 050lb, 110lc -: a known gap for the rendering/animation side, said so, not an empty cinematic) */
				long c = h3cin_named(h3s.scripts[step->a].name), k;
				/* (a perspective - the level running, the mission waiting for its end - lasts its
				length in the original game; a 0-update one is wrong, the allies and enemies keep moving through it. The retail frame counts of
				the perspectives, held here while their frames are not read. HALO_H3_PERSPECTIVE_LENGTH=0: passed
				over at once, as before) */
				static struct { char const *name; long frames; } const perspectives[] = {
					{ "010pa_jail_bait", 445 }, { "040pb_scarab_intro", 441 }, { "050pb_elite_fleet", 390 }, { "100pa_first_tower", 460 },
					{ "120pa_ziggurat_reveal", 193 },
				};

				for (k = 0; k < (long)(sizeof(perspectives) / sizeof(perspectives[0])); k++)
				{
					if (strcmp(h3s.scripts[step->a].name, perspectives[k].name) ||
						(HALO_ENV_TICK("HALO_H3_PERSPECTIVE_LENGTH") && !atoi(HALO_ENV_TICK("HALO_H3_PERSPECTIVE_LENGTH"))))
						continue;
					{
						/* (its length: its shots' frames as read; the table's where none were) */
						long frames = h3cin.list[c].frames > 0 ? h3cin.list[c].frames : perspectives[k].frames;

						run_event("cinematic", "%s calls the perspective %s: its camera not shown here; the mission waits its length, %ld updates "
							"(%.1f s), the level running", s->name, h3s.scripts[step->a].name, frames, frames / 30.0);
						s->pc++;
						s->wake_tick = tick + frames;
					}
					perspective_thread = (long)(s - h3s.scripts);
					perspective_end = s->wake_tick;
					return;
				}
				if (h3cin.list[c].frames > 0)
					run_event("cinematic", "%s calls %s: %ld frames, not a cutscene (the player keeps control): its camera not shown here - passed over",
						s->name, h3s.scripts[step->a].name, h3cin.list[c].frames);
				else if (h3cin.list[c].scene_count > 0)
					run_event("cinematic", "%s calls %s: %ld scenes, no frames in them - passed over",
						s->name, h3s.scripts[step->a].name, (long)h3cin.list[c].scene_count);
				else
					run_event("cinematic", "%s calls %s: no scenes or frames in it - passed over", s->name, h3s.scripts[step->a].name);
				s->pc++;
				break;
			}
			if (s->depth < H3S_CALL_DEPTH && step->a >= 0 && step->a < h3s.script_count)
			{
				/* (its arguments: each the call's expression, or - the
				caller's own parameter - the caller's argument) */
				{
					unsigned long call = (unsigned long)step->b, argument = 0xFFFFFFFFUL;
					long k = (long)(call & 0xFFFF);

					memset(s->arguments[s->depth], 0xFF, sizeof(s->arguments[s->depth]));
					if (call != 0 && call != 0xFFFFFFFFUL && k < h3s.expression_count)
					{
						unsigned char const *e = h3s.expressions + H3S_EXPRESSION_SIZE * k;
						unsigned long name = get32(e + 0x10);
						long n;

						if ((name & 0xFFFF) < (unsigned long)h3s.expression_count)
							argument = get32(h3s.expressions + H3S_EXPRESSION_SIZE * (name & 0xFFFF) + 8);
						for (n = 0; n < H3S_MAXIMUM_PARAMETERS && argument != 0xFFFFFFFFUL && (argument & 0xFFFF) < (unsigned long)h3s.expression_count; n++)
						{
							unsigned char const *a = h3s.expressions + H3S_EXPRESSION_SIZE * (argument & 0xFFFF);

							s->arguments[s->depth][n] = (get16(a + 6) & 0xFF) == H3S_EXPRESSION_PARAMETER ? parameter_argument(a, script) : argument;
							argument = get32(a + 8);
						}
					}
				}
				/* (a static script WITH PARAMETERS is made into steps per call site and argument
				set, inside the call's own frame. Made once at its first call, before the frame was entered, every step that
				takes a name at making time (device_set_position, object_create, teleports, kill volumes, device groups, script
				names...) took it unbound at depth 0 (070's reactivate_door made no step) or from the CALLER's frame at depth 1+.
				HALO_H3_PARAMETER_STEPS=0: made once, as before) */
				{
					long first = static_call_steps(s, step->a, (unsigned long)step->b);

					if (first != NONE)
					{
						s->stack[s->depth++] = s->pc + 1;
						s->pc = first;
						break;
					}
				}
				script_flatten(step->a);
				/* (each call - its callee's first step and steps - when HALO_H3_CALL_LOG is set) */
				if (HALO_ENV_TICK("HALO_H3_CALL_LOG"))
				{
					long last = h3s.scripts[step->a].first_step;

					while (last >= 0 && last < h3s.step_count && h3s.steps[last].kind != _step_end)
						last++;
					platform_log("h3 campaign: tick %ld: %s calls %s: first step %ld, %ld steps", tick, s->name, h3s.scripts[step->a].name,
						h3s.scripts[step->a].first_step, last - h3s.scripts[step->a].first_step);
				}
				/* (the steps table may have moved nothing: it is one block) */
				s->stack[s->depth++] = s->pc + 1;
				s->pc = h3s.scripts[step->a].first_step;
			}
			else
				s->pc++;
			break;
		case _step_set:
			if (step->a >= 0 && step->a < h3s.global_count)
			{
				h3s.globals[step->a].known = evaluate((unsigned long)step->b, &value, 0);
				h3s.globals[step->a].value = value;
				/* (an AI value it holds - (object_get_ai (ai_get_object sq/0)) -: kept whole, h3_campaign_vehicles.inc) */
				h3s.globals[step->a].ai_value = ai_value_of(expression_at((unsigned long)step->b));
				/* (test aid: HALO_H3_SET_LOG=NAME - each set of that global, its value and who) */
				if (HALO_ENV_TICK("HALO_H3_SET_LOG") && strstr(HALO_ENV_TICK("HALO_H3_SET_LOG"), h3s.globals[step->a].name))
					run_event("set", "%s sets %s to %.2f (%s)", s->name, h3s.globals[step->a].name, value,
						h3s.globals[step->a].known ? "known" : "not known");
				/* (a command script run here - a dropship's -: what it sets is known) */
				if (s->type == 4 && h3s.globals[step->a].known)
					h3s.globals[step->a].unknowable = FALSE;
			}
			s->pc++;
			break;
		case _step_zone_set:
			zone_set_switch(step->a, s->name);
			s->pc++;
			break;
		case _step_allegiance:
			ai_scripting_allegiance((short)step->a, (short)step->b);
			s->pc++;
			break;
		case _step_wave:
		{
			unsigned char const *call = expression_at((unsigned long)step->a);
			unsigned char const *head = call ? expression_at(get32(call + 0x10)) : NULL;
			unsigned char const *which = head ? expression_at(expression_next(head)) : NULL;
			unsigned char const *group = which ? expression_at(expression_next(which)) : NULL;
			float count = 0.0f, type = -1.0f;

			if (group && expression_at(expression_next(group)))
				evaluate(expression_next(group), &count, 0);
			/* (the wave's squad type - survival_mode_get_wave_squad's, or a number the scripts give) */
			if (which && !evaluate(expression_next(head), &type, 0))
				type = -1.0f;
			if (group)
				survival_wave_place(type >= 0.0f && type < 256.0f ? (short)type : NONE, ai_value_of(group), (long)count, s->name);
			s->pc++;
			break;
		}
		case _step_objective_reset:
		{
			/* (an objective, or one of its tasks: objective in the low 16 bits, the task in bits 16..28 of a task value) */
			unsigned char const *call = expression_at((unsigned long)step->a);
			unsigned char const *head = call ? expression_at(get32(call + 0x10)) : NULL;
			unsigned char const *which = head ? expression_at(expression_next(head)) : NULL;
			unsigned long value_of = which ? ai_value_of(which) : 0xFFFFFFFFUL;
			void h3_ai1_objective_reset(long objective, long task);

			if (value_of != 0xFFFFFFFFUL)
			{
				if (h3s.log)
					platform_log("h3 campaign: %s resets objective value %08lx", s->name, value_of);
				h3_ai1_objective_reset((long)(value_of & 0xFFFF), (value_of >> 29) == 5 ? (long)((value_of >> 16) & 0x1FFF) : NONE);
			}
			s->pc++;
			break;
		}
		case _step_survival:
		{
			unsigned char const *call = expression_at((unsigned long)step->a);
			unsigned char const *head = call ? expression_at(get32(call + 0x10)) : NULL;

			if (head)
			{
				float arguments[H3S_SURVIVAL_ARGUMENTS];
				long count = survival_arguments(expression_next(head), arguments, 0);

				h3_survival_statement(expression_text(head), arguments, count);
				/* (an announcement: its event's name, the argument's text) */
				if (!strcmp(expression_text(head), "survival_mode_event_new") && expression_at(expression_next(head)))
					h3_survival_event(expression_text(expression_at(expression_next(head))));
				h3s.progress++;
			}
			s->pc++;
			break;
		}
		case _step_migrate:
		{
			unsigned char const *from = expression_at((unsigned long)step->a), *to = expression_at((unsigned long)step->b);
			unsigned long source = from ? ai_value_of(from) : 0, target = to ? ai_value_of(to) : 0;
			long squad, into = NONE, moved = 0;

			if (!source && from && (get16(from + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
				source = get32(from + 0x10);
			if (!target && to && (get16(to + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
				target = get32(to + 0x10);
			for (squad = 0; target && squad < h3s.squad_count && into == NONE; squad++)
				if (ai_value_names(target, squad))
					into = squad;
			for (squad = 0; source && into != NONE && squad < h3s.squad_count; squad++)
			{
				if (!ai_value_names(source, squad) || squad == into || h3s.squads[into].objective == NONE)
					continue;
				h3s.squads[squad].objective = h3s.squads[into].objective;
				squad_migrate(squad, h3s.squads[squad].objective, "ai_migrate");
				moved++;
				/* (its actors may be put in their new task's areas if their walk does not get them there: h3_ai_round2.c) */
				if (h3s.squads[squad].encounter != NONE)
				{
					struct data_iterator iterator;
					struct actor_datum *actor;
					void h3_ai3_mark_unloaded(long actor_index);

					data_iterator_new(&iterator, actor_data);
					while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
						if (actor->meta.encounter_index != NONE &&
							(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) == h3s.squads[squad].encounter)
							h3_ai3_mark_unloaded(iterator.datum_index);
				}
			}
			platform_log("h3 campaign: %s: ai_migrate: %ld squads under %s's objective (%d)", s->name, moved, into != NONE ? h3s.squads[into].name : "-",
				into != NONE ? (int)h3s.squads[into].objective : -1);
			s->pc++;
			break;
		}
		case _step_disregard:
		{
			unsigned char const *who = expression_at((unsigned long)step->a);
			unsigned long ai = who ? ai_value_of(who) : 0;
			long squad, units = 0;

			value = 1.0f;
			if ((unsigned long)step->b != 0xFFFFFFFFUL && !evaluate((unsigned long)step->b, &value, 0))
			{
				/* (an unknowable boolean leaves the flags as they are) */
				if (__extension__ ({ boolean h3_ai_round3_on(void); h3_ai_round3_on(); }))
				{
					s->pc++;
					break;
				}
				value = 1.0f;
			}
			for (squad = 0; ai && squad < h3s.squad_count; squad++)
			{
				struct data_iterator iterator;
				struct actor_datum *actor;

				if (!ai_value_names(ai, squad) || h3s.squads[squad].encounter == NONE || !h3s.squads[squad].placed)
					continue;
				data_iterator_new(&iterator, actor_data);
				while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
				{
					struct unit_datum *unit;

					if (actor->meta.encounter_index == NONE || (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != h3s.squads[squad].encounter ||
						actor->meta.unit_index == NONE || !(unit = (struct unit_datum *)object_try_and_get(actor->meta.unit_index)))
					{
						continue;
					}
					/* (retail's disregard did not stop a woken Grunt noticing an ODST 10.4 wu away (3310),
					which started the fight - the flag kept here does not hide the units; inferred: it hides them from
					nothing we model. HALO_H3_AI_ROUND3=0: hidden from every actor, as before) */
					if (!__extension__ ({ boolean h3_ai_round3_on(void); h3_ai_round3_on(); }))
						SET_FLAG(unit->unit.flags, _unit_ignored_by_actors_bit, value != 0.0f);
					units++;
				}
			}
			run_event("disregard", "%s: ai_disregard %s: %ld units", s->name, value != 0.0f ? "on" : "off", units);
			s->pc++;
			break;
		}
		case _step_cannot_die:
		case _step_take_damage:
		{
			long objects[H3S_MAXIMUM_PINNED], count, k, squads = 0;
			unsigned long ai_value;
			boolean on;

			value = 1.0f;
			if (step->kind == _step_cannot_die && (unsigned long)step->b != 0xFFFFFFFFUL && !evaluate((unsigned long)step->b, &value, 0))
			{
				/* (an unknowable boolean leaves the flags as they are) */
				s->pc++;
				break;
			}
			on = step->kind == _step_cannot_die ? value != 0.0f : step->b == 0;
			count = damage_targets((unsigned long)step->a, objects, H3S_MAXIMUM_PINNED, &ai_value);
			if (step->kind == _step_cannot_die && ai_value)
			{
				/* (an AI value: its squads pinned, their actors now and placed later) */
				for (k = 0; k < h3s.squad_count && k < H3S_MAXIMUM_SQUADS; k++)
				{
					if (!ai_value_names(ai_value, k))
						continue;
					h3s_pinned.squad_count += on && !h3s_pinned.squads[k] ? 1 : !on && h3s_pinned.squads[k] ? -1 : 0;
					h3s_pinned.squads[k] = (unsigned char)on;
					squads++;
				}
			}
			for (k = 0; k < count; k++)
			{
				if (step->kind == _step_cannot_die && !ai_value)
					pinned_set(objects[k], on);
				else if (step->kind == _step_take_damage)
					SET_FLAG(object_get(objects[k])->object.damage_flags, _object_cannot_take_damage_bit, on);
			}
			run_event("damage", "%s: %s %s: %ld objects", s->name, step->kind == _step_cannot_die ? "cannot die" : "cannot take damage",
				on ? "on" : "off", count);
			if (h3s.log)
				platform_log("h3 campaign: %s: %s %s for %ld objects (%ld squads) at tick %ld", s->name, step->kind == _step_cannot_die ? "cannot die" : "cannot take damage",
					on ? "on" : "off", count, squads, (long)h3s.clock);
			s->pc++;
			break;
		}
		case _step_ai_grenades:
			/* (a value not known here leaves them as they are; HALO_H3_AI_GRENADES_SCRIPT=0: not walked, as before) */
			if (!(HALO_ENV_TICK("HALO_H3_AI_GRENADES_SCRIPT") && !atoi(HALO_ENV_TICK("HALO_H3_AI_GRENADES_SCRIPT"))) &&
				evaluate((unsigned long)step->a, &value, 0))
			{
				ai_globals_grenades_enabled(value != 0.0f);
				/* (the mission's switch held - h3_ai_round1.c) */
				{
					void h3_ai1_grenades_set(boolean on);

					h3_ai1_grenades_set(value != 0.0f);
				}
				platform_log("h3 campaign: %s: the AI's grenades %s (ai_grenades)", s->name, value != 0.0f ? "on" : "off");
			}
			s->pc++;
			break;
		case _step_jump:
			s->pc = step->a;
			break;
		case _step_jump_unless:
			/* (a condition not known here is taken as true) */
			if (evaluate((unsigned long)step->b, &value, 0))
			{
				if (h3_survival_asked() && HALO_ENV_TICK("HALO_H3_SURVIVAL_IF_LOG"))
				{
					char text[200];

					expression_print((unsigned long)step->b, text, sizeof(text), 0);
					if (strstr(text, HALO_ENV_TICK("HALO_H3_SURVIVAL_IF_LOG")))
						platform_log("h3 campaign: %s: if %s -> %g", s->name, text, value);
				}
				if (value == 0.0f)
					s->pc = step->a;
				else
				{
					skip_block_begun(script, s, step);
					s->pc++;
				}
				break;
			}
			/* (Firefight's log: which conditions are not known, a few) */
			if (h3_survival_asked() && HALO_ENV_TICK("HALO_H3_SURVIVAL_LOG"))
			{
				static int unknown_logged;
				char text[200];

				if (unknown_logged++ < 40)
				{
					expression_print((unsigned long)step->b, text, sizeof(text), 0);
					platform_log("h3 campaign: %s: an if's condition not known here, taken as true: %s", s->name, text);
				}
			}
			s->pc++;
			break;
		default:
			s->pc++;
			break;
		}
		if (s->pc < 0 || s->pc >= h3s.step_count)
		{
			s->running = FALSE;
			return;
		}
	}
}

static void arrival_free(void)
{
	free(h3s.arrival.scripts);
	free(h3s.arrival.globals);
	free(h3s.arrival.squads);
	memset(&h3s.arrival, 0, sizeof(h3s.arrival));
}

static void arrival_take(void)
{
	arrival_free();
	h3s.arrival.scripts = malloc(sizeof(*h3s.scripts) * (size_t)(h3s.script_count + 1));
	h3s.arrival.globals = malloc(sizeof(*h3s.globals) * (size_t)(h3s.global_count + 1));
	h3s.arrival.squads = malloc(sizeof(*h3s.squads) * (size_t)(h3s.squad_count + 1));
	if (!h3s.arrival.scripts || !h3s.arrival.globals || !h3s.arrival.squads)
	{
		arrival_free();
		return;
	}
	memcpy(h3s.arrival.scripts, h3s.scripts, sizeof(*h3s.scripts) * (size_t)h3s.script_count);
	if (h3s.global_count)
		memcpy(h3s.arrival.globals, h3s.globals, sizeof(*h3s.globals) * (size_t)h3s.global_count);
	/* (a mission of no squads - 130_epilogue -: none to keep) */
	if (h3s.squad_count)
		memcpy(h3s.arrival.squads, h3s.squads, sizeof(*h3s.squads) * (size_t)h3s.squad_count);
	h3s.arrival.zone_set = h3s.zone_set;
	h3s.arrival.clock = h3s.clock;
	h3s.arrival.taken = TRUE;
}

/* the squads the scripts placed whose places are in this BSP, not created in it yet */
static void arrival_place(void)
{
	long i;

	ai_scripting_allegiance(CE_TEAM_PLAYER, CE_TEAM_HUMAN);
	for (i = 0; i < h3s.squad_count; i++)
	{
		struct h3s_squad *s = &h3s.squads[i];

		if (s->wanted && s->encounter != NONE && !s->placed)
		{
			encounter_prepare(s->encounter);
			ai_scripting_place((long)s->encounter);
			s->placed = TRUE;
			s->created = TRUE;
			s->placed_clock = h3s.clock;
			s->spawned = ai_scripting_living_count((long)s->encounter);
			run_event("place", "%s (placed before) is in this BSP: %d", s->name, (int)s->spawned);
			if (s->objective != s->first_objective)
				squad_migrate(s - h3s.squads, s->objective, "placed under it");
			platform_log("h3 campaign: %s, placed by the scripts before, is in this BSP: %d of them (encounter %d)", s->name,
				(int)s->spawned, (int)s->encounter);
		}
	}
}

/* (a death in a later structure BSP) the scripts as the player came into it */
static void arrival_restore(void)
{
	long i;

	memcpy(h3s.scripts, h3s.arrival.scripts, sizeof(*h3s.scripts) * (size_t)h3s.script_count);
	if (h3s.global_count)
		memcpy(h3s.globals, h3s.arrival.globals, sizeof(*h3s.globals) * (size_t)h3s.global_count);
	for (i = 0; i < h3s.squad_count; i++)
	{
		short encounter = h3s.squads[i].encounter;

		h3s.squads[i] = h3s.arrival.squads[i];
		h3s.squads[i].encounter = encounter;
		h3s.squads[i].placed = FALSE;
	}
	h3s.zone_set = h3s.arrival.zone_set;
	h3s.clock = h3s.arrival.clock;
	h3s.outside_checks = 0;
	platform_log("h3 campaign: begun again in this structure BSP: the scripts as the player came into it");
	arrival_place();
}

/* Halo 3's missions in order (the game's maps/): the one after a mission, NULL the last */
static char const *mission_next(char const *map)
{
	static char const *const order[] = { "005_intro", "010_jungle", "020_base", "030_outskirts", "040_voi", "050_floodvoi",
		"070_waste", "100_citadel", "110_hc", "120_halo", "130_epilogue" };
	unsigned long i;

	for (i = 0; i + 1 < sizeof(order) / sizeof(order[0]); i++)
	{
		if (!strcmp(map, order[i]))
			return order[i + 1];
	}
	return NULL;
}

/* (game_won, 3 s on) the next mission loaded, as Halo 3 goes on to it; after
the last, this engine's main menu. HALO_H3_NEXT_MISSION=0: the mission stays
(as before) */
void h3_level_parts_stop(void);

static void mission_won_update(void)
{
	char const *next;
	char level[128];

	if (!h3s.won || h3s.next_asked || h3s.clock - h3s.won_at < 90 ||
		(HALO_ENV_TICK("HALO_H3_NEXT_MISSION") && !atoi(HALO_ENV_TICK("HALO_H3_NEXT_MISSION"))))
	{
		return;
	}
	h3s.next_asked = TRUE;
	/* (Firefight: its scripts' game_won is the game's end - no next mission) */
	if (h3_survival_state()->on)
	{
		struct h3_survival_state const *state = h3_survival_state();

		platform_log("h3 survival: the game ended by its scripts: set %d, round %d, wave %d, score %ld, %ld deaths; back to the main menu",
			(int)state->set + 1, (int)state->round + 1, (int)state->wave + 1, state->score, state->deaths);
		main_goto_main_menu();
		return;
	}
	next = mission_next(h3s.map);
	if (!next)
	{
		platform_log("h3 campaign: %s won: the campaign's end, back to the main menu", h3s.map);
		main_goto_main_menu();
		return;
	}
	snprintf(level, sizeof(level), "levels\\solo\\%s\\%s", next, next);
	/* (the parts' worker stopped and its queue emptied first - it
	went on making this mission's queued BSPs under the next one's name, into
	the tag cache the next level was loading in: "020_base is damaged: its
	tag header's signature is wrong", every chain from 010.
	HALO_H3_NEXT_STOP_PARTS=0: as before) */
	if (!(HALO_ENV_TICK("HALO_H3_NEXT_STOP_PARTS") && !atoi(HALO_ENV_TICK("HALO_H3_NEXT_STOP_PARTS"))))
		h3_level_parts_stop();
	run_event("next", "%s won: the next mission, %s", h3s.map, next);
	platform_log("h3 campaign: %s won: the next mission, %s, is loaded", h3s.map, next);
	h3_memory_report("the mission won, the next asked for");
	/* (a network co-op game's host: every machine back to the lobby with the next mission set there, as this
	engine's co-op round won does - a level change here alone would leave the joiners on the old one) */
	if (network_coop_active() && game_connection() == _game_connection_network_server)
	{
		void network_game_server_port_cooperative_won(char const *next_map);

		platform_log("h3 campaign: network co-op: %s won: the lobby with %s next", h3s.map, level);
		network_game_server_port_cooperative_won(level);
		return;
	}
	main_set_map_name(level);
}

/* (a test: HALO_H3_TEST_DIE=s[,s..]) the player killed at those seconds of
the mission's clock, to see a death go back to the last checkpoint. In co-op
s:n kills player n (0 to 3) and s:a every player: a death beside living
teammates, and all of them dead */
static void test_death(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_TEST_DIE");
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	char const *at;

	if (!setting || unit == NONE || !object_try_and_get(unit))
		return;
	for (at = setting; at && *at; at = strchr(at, ','), at = at ? at + 1 : NULL)
	{
		/* (each once: after the revert the clock passes it again) */
		static long fired_through = -1;
		char const *colon = strchr(at, ':'), *comma = strchr(at, ',');

		if (atol(at) * 30 == h3s.clock && h3s.clock > fired_through)
		{
			fired_through = h3s.clock;
			hs_compile_and_evaluate("cheat_deathless_player 0");
			if (colon && (!comma || colon < comma))
			{
				short slot;

				for (slot = 0; slot < H3_COOP_MAXIMUM_PLAYERS; slot++)
				{
					long u = player_slot_unit(slot);

					if (u == NONE || (colon[1] != 'a' && colon[1] - '0' != slot))
						continue;
					platform_log("h3 campaign: test: player %d killed at %ld s (last checkpoint: tick %ld)", (int)slot, h3s.clock / 30, h3s.checkpoint.tick);
					run_event("test", "player %d killed", (int)slot);
					unit_kill(u);
				}
				continue;
			}
			platform_log("h3 campaign: test: the player killed at %ld s (last checkpoint: tick %ld)", h3s.clock / 30, h3s.checkpoint.tick);
			run_event("test", "the player killed");
			unit_kill(unit);
		}
	}
}

/* (a memory test: HALO_H3_TEST_TOUR=s) the mission walked through without
its scripts: every s seconds of its clock the next (zone set, structure BSP)
of the zone sets in order, the player put at a named object's place in that
BSP - the level's own part switch (or whole-level make) follows him -, and
after the last the mission won, so that HALO_H3_RUN_CHAIN goes on to the
next one: each mission's every BSP loaded, as a play through would, in a
few minutes (h3_memory.c logs the address space at each load) */
static boolean test_tour_on(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_TEST_TOUR");

	return setting && atol(setting) > 0;
}

static void test_tour(void)
{
	static char map[64];
	static long step = -1, last_clock = -1, stops, stop_zone[256], stop_bsp[256];
	long period, now, i;

	if (!test_tour_on() || h3s.won || !h3s.zone_set_count)
		return;
	period = atol(getenv("HALO_H3_TEST_TOUR")) * 30;
	if (strcmp(map, h3s.map) || h3s.clock < last_clock)
	{
		long z;

		snprintf(map, sizeof(map), "%s", h3s.map);
		step = -1;
		stops = 0;
		for (z = 0; z < h3s.zone_set_count; z++)
		{
			long b;

			for (b = 0; b < 32 && stops < 256; b++)
			{
				if (!(h3s.zone_set_bsps[z] & (1UL << b)))
					continue;
				/* (a BSP the last stop was in, in the zone set before: not again) */
				if (stops && stop_bsp[stops - 1] == b)
					continue;
				stop_zone[stops] = z;
				stop_bsp[stops] = b;
				stops++;
			}
		}
		platform_log("h3 campaign: test tour of %s: %ld stops (zone set, structure BSP) of %ld zone sets, one each %ld s", map, stops,
			h3s.zone_set_count, period / 30);
	}
	last_clock = h3s.clock;
	now = h3s.clock / period;
	if (now == step)
		return;
	step = now;
	if (step >= stops)
	{
		h3s.won = TRUE;
		h3s.won_at = h3s.clock;
		h3s.progress++;
		platform_log("h3 campaign: test tour of %s: every stop made: won", map);
		run_event("won", "test tour");
		return;
	}
	zone_set_switch(stop_zone[step], "the test tour");
	{
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		unsigned long mask = h3s.zone_set_bsps[stop_zone[step]];
		char when[96];

		snprintf(when, sizeof(when), "%s: test tour stop %ld (zone set %ld, structure BSP %ld)", map, step, stop_zone[step], stop_bsp[step]);
		h3_memory_report(when);
		for (i = 0; unit != NONE && i < h3s.object_count; i++)
		{
			float p[3];

			if (!h3s.objects[i].has_position)
				continue;
			memcpy(p, h3s.objects[i].position, sizeof(p));
			p[2] += 0.3f;
			if (h3_level_point_bsp(p, mask) == stop_bsp[step])
			{
				real_point3d place;
				real_vector3d forward = { 1.0f, 0.0f, 0.0f }, up = { 0.0f, 0.0f, 1.0f };

				place.x = p[0], place.y = p[1], place.z = p[2] + 0.5f;
				object_set_position(unit, &place, &forward, &up);
				platform_log("h3 campaign: test tour: the player to %s at %.1f %.1f %.1f (structure BSP %ld)", h3s.objects[i].name, p[0], p[1],
					p[2], stop_bsp[step]);
				return;
			}
		}
		platform_log("h3 campaign: test tour: no named object's place in structure BSP %ld: the player stays", stop_bsp[step]);
	}
}

static void checkpoint_free(void)
{
	free(h3s.checkpoint.scripts);
	free(h3s.checkpoint.globals);
	free(h3s.checkpoint.squads);
	free(h3s.checkpoint.encounters);
	h3s.checkpoint.scripts = NULL;
	h3s.checkpoint.globals = NULL;
	h3s.checkpoint.squads = NULL;
	h3s.checkpoint.encounters = NULL;
	h3s.checkpoint.encounters_size = 0;
	h3s.checkpoint.taken = FALSE;
}

/* the encounters' tag data this file writes again in play kept
with a checkpoint, or put back (restore): each encounter's definition, its
first squad's, that squad's starting locations and the encounter's firing
positions, as many as their blocks count then (a lent encounter's count
only ever goes down: encounter_write). The engine's own revert puts the
actors back in the encounters as they were saved; before this the tag data
stayed as it was last written - a squad migrated after the checkpoint kept
its later places, and an encounter lent after it kept the borrower's name,
team and places with the lender's actors back in it.
HALO_H3_CHECKPOINT_ENCOUNTERS=0: not kept */
static unsigned long encounters_keep(unsigned char *out, boolean restore, unsigned long limit)
{
	struct scenario *scenario = global_scenario_get();
	unsigned long at = 0;
	long i, k;

	if (!scenario)
		return 0;
#define KEEP(pointer, size) do { if (restore && at + (unsigned long)(size) > limit) return 0; if (out) { if (restore) memcpy((pointer), out + at, (size)); else memcpy(out + at, (pointer), (size)); } \
	at += (unsigned long)(size); } while (0)
	for (i = 0; i < scenario->ai_encounters.count; i++)
	{
		struct encounter_definition *e = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition);
		struct squad_definition *d = e->squads.count > 0 ? TAG_BLOCK_GET_ELEMENT(&e->squads, 0, struct squad_definition) : NULL;
		long locations, positions;

		KEEP(e, sizeof(*e));
		if (d)
			KEEP(d, sizeof(*d));
		/* (counts as kept: put back first, they say how many follow) */
		locations = d ? d->starting_locations.count : 0;
		positions = e->firing_positions.count;
		for (k = 0; k < locations; k++)
			KEEP(TAG_BLOCK_GET_ELEMENT(&d->starting_locations, k, struct actor_starting_location), sizeof(struct actor_starting_location));
		for (k = 0; k < positions; k++)
			KEEP(TAG_BLOCK_GET_ELEMENT(&e->firing_positions, k, struct firing_position_definition), sizeof(struct firing_position_definition));
	}
#undef KEEP
	return at;
}

/* the cinematic playing at the last save (NONE: none) and where it stood, kept with the checkpoint */
static struct
{
	long playing, started, thread, return_bsp;
} h3cin_saved = { NONE, 0, NONE, NONE };

/* (the engine has saved the game) the scripts' state kept with it */
static void checkpoint_take(void)
{
	h3s.remake_deaths = 0;
	checkpoint_free();
	h3_campaign_text_checkpoint(FALSE);
	h3s.checkpoint.scripts = malloc(sizeof(*h3s.scripts) * (size_t)(h3s.script_count + 1));
	h3s.checkpoint.globals = malloc(sizeof(*h3s.globals) * (size_t)(h3s.global_count + 1));
	h3s.checkpoint.squads = malloc(sizeof(*h3s.squads) * (size_t)(h3s.squad_count + 1));
	if (!h3s.checkpoint.scripts || !h3s.checkpoint.globals || !h3s.checkpoint.squads)
	{
		checkpoint_free();
		return;
	}
	memcpy(h3s.checkpoint.scripts, h3s.scripts, sizeof(*h3s.scripts) * (size_t)h3s.script_count);
	if (h3s.global_count)
		memcpy(h3s.checkpoint.globals, h3s.globals, sizeof(*h3s.globals) * (size_t)h3s.global_count);
	if (!(HALO_ENV_TICK("HALO_H3_CHECKPOINT_ENCOUNTERS") && !atoi(HALO_ENV_TICK("HALO_H3_CHECKPOINT_ENCOUNTERS"))))
	{
		unsigned long size = encounters_keep(NULL, FALSE, 0);

		h3s.checkpoint.encounters = size ? malloc(size) : NULL;
		if (h3s.checkpoint.encounters)
		{
			h3s.checkpoint.encounters_size = size;
			encounters_keep(h3s.checkpoint.encounters, FALSE, size);
		}
	}
	/* (a mission of no squads - 130_epilogue -: none to keep) */
	if (h3s.squad_count)
		memcpy(h3s.checkpoint.squads, h3s.squads, sizeof(*h3s.squads) * (size_t)h3s.squad_count);
	h3s.checkpoint.zone_set = h3s.zone_set;
	h3s.checkpoint.clock = h3s.clock;
	h3s.checkpoint.segments = h3s.segments;
	h3s.checkpoint.remakes = h3s.remakes;
	h3s.checkpoint.bsp = h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp();
	h3s.checkpoint.tick = (long)game_time_get();
	memcpy(h3s.checkpoint.kill_volume_off, h3s.kill_volume_off, sizeof(h3s.kill_volume_off));
	devices_checkpoint(FALSE);
	memcpy(h3s.checkpoint.device_position, h3s.device_position, sizeof(h3s.device_position));
	memcpy(h3s.checkpoint.device_known, h3s.device_known, sizeof(h3s.device_known));
	memcpy(h3s.checkpoint.object_state, h3s.object_state, sizeof(h3s.object_state));
	memcpy(h3s.checkpoint.group_value, h3s.group_value, sizeof(h3s.group_value));
	memcpy(h3s.checkpoint.group_known, h3s.group_known, sizeof(h3s.group_known));
	{
		long k;

		for (k = 0; k < H3S_MAXIMUM_ZONE_SET_VOLUMES; k++)
			h3s.checkpoint.zone_volume_disabled[k] = (unsigned char)h3s.zone_set_volumes[k].disabled;
	}
	giants_checkpoint(FALSE);
	h3s_pinned_saved = h3s_pinned;
	h3cin_saved.playing = h3cin.playing;
	h3cin_saved.started = h3cin.started;
	h3cin_saved.thread = h3cin.thread;
	h3cin_saved.return_bsp = h3cin.return_bsp;
	/* (the scripts' music, cues and class gains kept with it) */
	h3_sound1_checkpoint(H3_SOUND1_CHECKPOINT_TAKE);
	loop_net_checkpoint(H3_SOUND1_CHECKPOINT_TAKE);
	{
		void h3_ai1_checkpoint(boolean restore);

		/* (the AI tasks' run state kept with the checkpoint) */
		h3_ai1_checkpoint(FALSE);
		{
			void h3_ai2_checkpoint(boolean restore);

			h3_ai2_checkpoint(FALSE);
		}
	}
	h3s.checkpoint.taken = TRUE;
	h3s.checkpoint.saved++;
	run_event("save", "checkpoint saved (game tick %ld, %ld beats)", h3s.checkpoint.tick, h3s.beats);
	safe_wait_report("saved");
	h3s_safe_wait.pending = FALSE;
	platform_log("h3 campaign: checkpoint: the game saved at tick %ld; the scripts kept with it (clock %ld, zone set %ld, structure BSP %ld, "
		"structure BSP change %ld)", h3s.checkpoint.tick, h3s.clock, h3s.zone_set, h3s.checkpoint.bsp, h3s.segments);
}

/* (the engine reverted to its last save) the scripts as they were then -
the squads' encounters are this level's and were saved with it, so a squad
placed then is still placed; one wanted and not placed is placed now */
static boolean checkpoint_restore(void)
{
	long i;

	/* (a part switch since the save no longer voids it - the engine's revert switches back to the
	saved BSP itself (scenario_reload_structure_bsp_if_necessary, the part made again if it was let go); only the level made
	again on another BSP (the way without parts) does. Comparing the count of switches meant: any switch, a walk back or a
	flap at a seam, threw the checkpoint away and a death began the mission's scripts again) */
	if (!h3s.checkpoint.taken)
		return FALSE;
	if (h3s.checkpoint.remakes != h3s.remakes ||
		(HALO_ENV_TICK("HALO_H3_CHECKPOINT_ANY_SWITCH") && atoi(HALO_ENV_TICK("HALO_H3_CHECKPOINT_ANY_SWITCH")) && h3s.checkpoint.segments != h3s.segments))
	{
		run_event("revert", "the checkpoint of game tick %ld was made before the level was made again (on another BSP): not gone back to",
			h3s.checkpoint.tick);
		return FALSE;
	}
	h3_campaign_text_checkpoint(TRUE);
	memcpy(h3s.scripts, h3s.checkpoint.scripts, sizeof(*h3s.scripts) * (size_t)h3s.script_count);
	if (h3s.global_count)
		memcpy(h3s.globals, h3s.checkpoint.globals, sizeof(*h3s.globals) * (size_t)h3s.global_count);
	/* (with the encounters' tag data kept, the squads' as they
	were too - their encounters, lent or not, those the actors the engine
	put back are in; without it, as before: the encounters they have now) */
	{
		/* (each encounter's and squad's definition put back first: their
		counts, as kept, say how many places follow) */
		boolean tags = h3s.checkpoint.encounters &&
			encounters_keep(h3s.checkpoint.encounters, TRUE, h3s.checkpoint.encounters_size) == h3s.checkpoint.encounters_size;

		for (i = 0; i < h3s.squad_count; i++)
		{
			short encounter = h3s.squads[i].encounter;

			h3s.squads[i] = h3s.checkpoint.squads[i];
			if (!tags)
				h3s.squads[i].encounter = encounter;
		}
		if (tags)
			run_event("revert", "the encounters' tag data as it was (%lu bytes)", h3s.checkpoint.encounters_size);
	}
	h3s.zone_set = h3s.checkpoint.zone_set;
	h3s.clock = h3s.checkpoint.clock;
	memcpy(h3s.device_position, h3s.checkpoint.device_position, sizeof(h3s.device_position));
	memcpy(h3s.device_known, h3s.checkpoint.device_known, sizeof(h3s.device_known));
	memcpy(h3s.object_state, h3s.checkpoint.object_state, sizeof(h3s.object_state));
	memcpy(h3s.group_value, h3s.checkpoint.group_value, sizeof(h3s.group_value));
	memcpy(h3s.group_known, h3s.checkpoint.group_known, sizeof(h3s.group_known));
	{
		long k;

		for (k = 0; k < H3S_MAXIMUM_ZONE_SET_VOLUMES; k++)
			h3s.zone_set_volumes[k].disabled = h3s.checkpoint.zone_volume_disabled[k] != 0;
	}
	h3s.outside_checks = 0;
	memcpy(h3s.kill_volume_off, h3s.checkpoint.kill_volume_off, sizeof(h3s.kill_volume_off));
	/* (the objects may be the saved game's or made again by the switch back: the machines found again and set to their
	saved positions once - devices_checkpoint) */
	h3s.segments++;
	devices_checkpoint(TRUE);
	giants_checkpoint(TRUE);
	h3s_pinned = h3s_pinned_saved;
	/* (the cinematic as it was at the save: the save its skip test makes is taken while it plays. Skipped since - and a death
	before the next save -, the scripts came back waiting for it with nothing playing: the scripts' camera on an empty view
	until its length ran out, and no button ended it. HALO_H3_CHECKPOINT_CINEMATIC=0: left as it is now, as before) */
	if (!(HALO_ENV_TICK("HALO_H3_CHECKPOINT_CINEMATIC") && !atoi(HALO_ENV_TICK("HALO_H3_CHECKPOINT_CINEMATIC"))))
	{
		if (h3cin_saved.playing != NONE && h3cin_saved.playing < h3cin.count)
		{
			h3cin.playing = h3cin_saved.playing;
			h3cin.started = h3cin_saved.started;
			h3cin.thread = h3cin_saved.thread;
			h3cin.return_bsp = h3cin_saved.return_bsp;
			h3cin.frame = h3s.clock - h3cin.started;
			run_event("revert", "%s plays again from its frame %ld, as at the save", h3cin.list[h3cin.playing].name, h3cin.frame);
		}
		else
			h3cin.playing = NONE;
		h3cin.subtitle[0] = 0;
	}
	{
		void h3_ai1_checkpoint(boolean restore);

		h3_ai1_checkpoint(TRUE);
		{
			void h3_ai2_checkpoint(boolean restore);

			h3_ai2_checkpoint(TRUE);
		}
	}
	/* (a revert ends a pending safe save's watch and a lift rider's hold) */
	safe_wait_report("a revert");
	h3s_safe_wait.pending = FALSE;
	h3s.remake_rider = FALSE;
	h3s.part_save_at = 0;
	h3s.checkpoint.restored++;
	/* (the scripts' sound as it was then, the lines asked for since dropped) */
	h3_sound1_checkpoint(H3_SOUND1_CHECKPOINT_RESTORE);
	loop_net_checkpoint(H3_SOUND1_CHECKPOINT_RESTORE);
	run_event("revert", "back to the checkpoint of game tick %ld: the scripts as they were then (saved in structure BSP %ld, made now %ld)",
		h3s.checkpoint.tick, h3s.checkpoint.bsp, h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp());
	platform_log("h3 campaign: reverted to the checkpoint of tick %ld: the scripts as they were then (clock %ld)", h3s.checkpoint.tick, h3s.clock);
	arrival_place();
	return TRUE;
}

/* (a campaign mission begun) the front end's RESUME SOLO GAME set to it: a mission the game went on to by
itself - Arrival's end loads Sierra 117 - is the one resumed, as one started from the lobby is. Not for a film
played back, a network co-op joiner's copy or a level outside Halo 3's campaign (Firefight, ODST) */
void h3_menu_campaign_saved(char const *mission, short difficulty);

static void resume_point_note(void)
{
	if (h3s_odst || h3_survival_state()->on || game_connection() == _game_connection_film_playback ||
		game_connection() == _game_connection_network_client)
	{
		return;
	}
	/* (a mission of Halo 3's list: one with a next, or the last) */
	if (mission_next(h3s.map) || !strcmp(h3s.map, "130_epilogue"))
		h3_menu_campaign_saved(h3s.map, (short)game_difficulty_level_get());
}

static void campaign_start(void)
{
	long i;

	arrival_free();
	/* (the scripts begin again - their loops stopped, the classes' gains whole) */
	h3_sound1_checkpoint(H3_SOUND1_CHECKPOINT_BEGIN);
	loop_net_checkpoint(H3_SOUND1_CHECKPOINT_BEGIN);

	for (i = 0; i < h3s.script_count; i++)
	{
		h3s.scripts[i].running = FALSE;
		h3s.scripts[i].depth = 0;
		h3s.scripts[i].wake_tick = 0;
		h3s.scripts[i].ever = FALSE;
		h3s.scripts[i].wait_deadline = 0;
		h3s.scripts[i].resume_pc = 0;
	}
	h3s.beats = h3s.waits_passed = h3s.waits_timed_out = 0;
	h3s.won = FALSE;
	h3s.next_asked = FALSE;
	memset(h3s.device_known, 0, sizeof(h3s.device_known));
	memset(h3s.device_logged, 0, sizeof(h3s.device_logged));
	memset(h3s.device_immediate, 0, sizeof(h3s.device_immediate));
	memset(h3s.device_time, 0, sizeof(h3s.device_time));
	memset(h3s.kill_volume_off, 0, sizeof(h3s.kill_volume_off));
	memset(h3s.refused, 0, sizeof(h3s.refused));
	h3s.refused_next = 0;
	memset(h3s.unknown_names, 0, sizeof(h3s.unknown_names));
	for (i = 0; i < h3s.global_count; i++)
	{
		h3s.globals[i].known = h3s.globals[i].initial_known;
		h3s.globals[i].value = h3s.globals[i].initial;
	}
	for (i = 0; i < h3s.squad_count; i++)
	{
		h3s.squads[i].wanted = h3s.squads[i].placed = h3s.squads[i].created = FALSE;
		h3s.squads[i].spawned = 0;
		h3s.squads[i].objective = h3s.squads[i].first_objective;
	}
	h3s.placed_total = 0;
	h3s.zone_set = NONE;
	h3s.clock = 0;
	h3s.segments = 0;
	h3_survival_begin();
	/* (the Marines and the Arbiter are the player's: the mission's own
	ai_allegiance calls say so; said here once for all of them) */
	ai_scripting_allegiance(CE_TEAM_PLAYER, CE_TEAM_HUMAN);
	for (i = 0; i < h3s.script_count; i++)
	{
		if (h3s.scripts[i].type == 0 || (h3s.scripts[i].type == 2 && continuous_on()))
			script_start(i);
	}
	h3s.started = TRUE;
	resume_point_note();
}

/* (the level's make) what the mission's scripts name, counted once: the
dormant scripts some wake names (the mission's beats), the squads some
ai_place names, the objectives' names from the task values */
static void totals_gather(void)
{
	long i, squad;

	h3s.beats_total = h3s.squads_named = 0;
	for (i = 0; i < h3s.expression_count; i++)
	{
		unsigned char const *e = h3s.expressions + H3S_EXPRESSION_SIZE * i;
		unsigned long argument;
		unsigned char const *first;
		short function;

		if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE && get16(e + 4) == 19 && (get32(e + 0x10) >> 29) == 5)
		{
			char const *text = expression_text(e);
			char const *slash = strchr(text, '/');
			unsigned long index = get32(e + 0x10) & 0xFFFF;

			if (slash && index < H3S_MAXIMUM_OBJECTIVES && slash - text < 32 && !h3s.objective_names[index][0])
			{
				memcpy(h3s.objective_names[index], text, (size_t)(slash - text));
				h3s.objective_names[index][slash - text] = 0;
			}
			continue;
		}
		/* (a static script's call - an AI value among its arguments
		names that squad as ai_place does: 100's (ai_trickle_via_phantom
		cell_c_elite_phantoms/driver02 cell_c_elites_left) places it through
		its parameter, and past the encounters' limit it was never made) */
		if (get16(e) != 0 && (get16(e + 6) & 0xFF) == H3S_EXPRESSION_SCRIPT && expression_at(get32(e + 0x10)))
		{
			unsigned long at = expression_next(expression_at(get32(e + 0x10)));
			int n;

			for (n = 0; n < H3S_MAXIMUM_PARAMETERS && at != 0xFFFFFFFFUL && (at & 0xFFFF) < (unsigned long)h3s.expression_count; n++)
			{
				unsigned char const *a = h3s.expressions + H3S_EXPRESSION_SIZE * (at & 0xFFFF);

				if ((get16(a + 6) & 0xFF) == H3S_EXPRESSION_VALUE && get16(a + 4) == 19)
				{
					for (squad = 0; squad < h3s.squad_count; squad++)
					{
						if (ai_value_names(get32(a + 0x10), squad))
							h3s.squads[squad].named = TRUE;
					}
				}
				at = get32(a + 8);
			}
			continue;
		}
		if (get16(e) == 0 || !expression_is_group(e) || !expression_at(get32(e + 0x10)))
			continue;
		function = group_function(e, &argument);
		first = expression_at(argument);
		if (!first)
			continue;
		if (function == _h3s_wake)
		{
			unsigned long script = get32(first + 0x10) & 0xFFFF;

			if (script < (unsigned long)h3s.script_count && h3s.scripts[script].type == 1)
				h3s.scripts[script].woken_by_scripts = TRUE;
		}
		else if (function == _h3s_ai_place && (get16(first + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
		{
			for (squad = 0; squad < h3s.squad_count; squad++)
			{
				if (ai_value_names(get32(first + 0x10), squad))
					h3s.squads[squad].named = TRUE;
			}
		}
	}
	for (i = 0; i < h3s.script_count; i++)
		h3s.beats_total += h3s.scripts[i].woken_by_scripts;
	for (squad = 0; squad < h3s.squad_count; squad++)
		h3s.squads_named += h3s.squads[squad].named;
}

/* ---------- public code */

/* ---------- private code: the scenario's named objects and cutscene flags */

/* the objects an expression of ai_cannot_die, object_cannot_die or
object_can(not)_take_damage names: an AI value's living actors' units (a
squad, a group; a starting location's squad, as this engine places it),
the players, a vehicle made here, an AI's unit (ai_get_object/ai_get_unit).
A named object this engine does not make, nothing */
static long damage_targets(unsigned long datum, long *objects, long maximum, unsigned long *ai_value)
{
	unsigned char const *e = expression_at(datum);
	unsigned long ai = 0;
	long count = 0, squad, vehicle, unit;

	*ai_value = 0;
	if (!e)
		return 0;
	if (expression_is_player(e, 0))
	{
		short slot = expression_player_slot(e, 0), k;

		for (k = 0; k < 4 && count < maximum; k++)
		{
			if (slot != H3S_PLAYERS_ALL && k != expression_player_number(e))
				continue;
			if ((unit = player_slot_unit(k)) != NONE && object_try_and_get(unit))
				objects[count++] = unit;
		}
		return count;
	}
	/* (a command script's ai_current_actor / ai_current_squad: its squad, as the walker answers them elsewhere - the
	actor alone is not known here) */
	if (h3s_current_squad != NONE && expression_text(e) &&
		(!strcmp(expression_text(e), "ai_current_actor") || !strcmp(expression_text(e), "ai_current_squad")))
	{
		ai = (1UL << 29) | (unsigned long)h3s_current_squad;
	}
	if (ai || ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE && (ai = ai_value_of(e)) != 0))
	{
		*ai_value = ai;
		for (squad = 0; squad < h3s.squad_count; squad++)
		{
			struct data_iterator iterator;
			struct actor_datum *actor;

			if (!ai_value_names(ai, squad) || h3s.squads[squad].encounter == NONE || !h3s.squads[squad].placed)
				continue;
			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL && count < maximum)
			{
				struct object_datum *object;

				if (actor->meta.encounter_index == NONE || (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != h3s.squads[squad].encounter ||
					actor->meta.unit_index == NONE || !(object = object_try_and_get(actor->meta.unit_index)) ||
					TEST_FLAG(object->object.damage_flags, _object_dead_bit))
				{
					continue;
				}
				objects[count++] = actor->meta.unit_index;
			}
		}
		return count;
	}
	if ((unit = expression_object_unit(e)) != NONE && object_try_and_get(unit))
	{
		objects[count++] = unit;
		return count;
	}
	if ((vehicle = vehicle_of_expression(datum, NULL)) != NONE && vehicle_there(&h3sv.vehicles[vehicle]) && object_try_and_get(h3sv.vehicles[vehicle].object))
		objects[count++] = h3sv.vehicles[vehicle].object;
	return count;
}

#include "h3_campaign_devices.inc"

static void objects_gather(struct h3_cache *cache, unsigned long scenario)
{
	/* (each kind's placements: Object Names' kind -> its block, element size) */
	static struct { short type; unsigned long block, size; } const kinds[] = {
		{ 0, 0xCC, 0x74 }, { 1, 0xE4, 0xA8 }, { 2, 0x114, 0xA8 }, { 3, 0xFC, 0x8C }, { 4, 0x150, 0x78 },
		{ 6, 0xB4, 0xB4 }, { 7, 0x138, 0x88 }, { 8, 0x168, 0x78 }, { 9, 0x180, 0x70 }, { 10, 0x5BC, 0xB0 },
		{ 12, 0x198, 0x84 }, { 13, 0x1B0, 0x54 },
	};
	long count, i, placed = 0, positioned = 0;
	unsigned long elements;

	if (h3_cache_block(cache, scenario + H3S_AT(0xA8), 0x24, &count, &elements) && count > 0 &&
		(h3s.objects = calloc((size_t)(count < H3S_MAXIMUM_DEVICES ? count : H3S_MAXIMUM_DEVICES), sizeof(*h3s.objects))) != NULL)
	{
		h3s.object_count = count < H3S_MAXIMUM_DEVICES ? count : H3S_MAXIMUM_DEVICES;
		for (i = 0; i < h3s.object_count; i++)
		{
			unsigned char const *n = h3_cache_at(cache, elements + 0x24 * (unsigned long)i, 0x24);
			struct h3s_object *o = &h3s.objects[i];
			short placement;
			unsigned k;

			if (!n)
				continue;
			memcpy(o->name, n, 31);
			o->type = (short)get16(n + 0x20);
			o->folder = NONE;
			placement = (short)get16(n + 0x22);
			o->placement = placement;
			for (k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
			{
				long placement_count;
				unsigned long placements;
				unsigned char const *e;

				if (kinds[k].type != o->type || placement < 0 ||
					!h3_cache_block(cache, scenario + H3S_AT(kinds[k].block), kinds[k].size, &placement_count, &placements) ||
					placement >= placement_count || !(e = h3_cache_at(cache, placements + kinds[k].size * (unsigned long)placement, 0x44)))
				{
					continue;
				}
				o->has_position = TRUE;
				o->position[0] = getf(e + 8);
				o->position[1] = getf(e + 12);
				o->position[2] = getf(e + 16);
				o->placed = (get32(e + 4) & 0x9) == 0;
				o->folder = (short)get16(e + 0x42);
				o->palette = (short)get16(e);
				o->facing = getf(e + 0x14);
				o->pitch = getf(e + 0x18);
				o->roll = getf(e + 0x1C);
				positioned++;
				placed += o->placed;
			}
		}
	}
	if (h3_cache_block(cache, scenario + H3S_AT(0x428), 0x1C, &count, &elements) && count > 0 &&
		(h3s.flags = calloc((size_t)(count < H3S_MAXIMUM_FLAGS ? count : H3S_MAXIMUM_FLAGS), sizeof(*h3s.flags))) != NULL)
	{
		h3s.flag_count = count < H3S_MAXIMUM_FLAGS ? count : H3S_MAXIMUM_FLAGS;
		for (i = 0; i < h3s.flag_count; i++)
		{
			unsigned char const *f = h3_cache_at(cache, elements + 0x1C * (unsigned long)i, 0x1C);

			if (!f)
				continue;
			h3s.flags[i][0] = getf(f + 4);
			h3s.flags[i][1] = getf(f + 8);
			h3s.flags[i][2] = getf(f + 12);
			h3s.flags[i][3] = getf(f + 0x10);
		}
	}
	platform_log("h3 campaign: %ld named objects (%ld with a placement, %ld of those placed by the level), %ld cutscene flags",
		h3s.object_count, positioned, placed, h3s.flag_count);
	devices_gather(cache, scenario);
	groups_gather(cache, scenario);
}

void h3_campaign_clear(void)
{
	h3cin_clear();
	h3_campaign_text_clear();
	arrival_free();
	checkpoint_free();
	free(h3s.expressions);
	free(h3s.strings);
	free(h3s.scripts);
	free(h3s.globals);
	free(h3s.volumes);
	{
		long k;

		for (k = 0; h3s.squads && k < h3s.squad_count; k++)
			free(h3s.squads[k].spare), free(h3s.squads[k].conditions), free(h3s.squads[k].made_locations);
	}
	free(h3s.squads);
	free(h3s.steps);
	free(h3s.places);
	free(h3s.objects);
	free(h3s.flags);
	memset(&h3s, 0, sizeof(h3s));
	memset(&h3s_pinned, 0, sizeof(h3s_pinned));
	memset(&h3s_pinned_saved, 0, sizeof(h3s_pinned_saved));
	vehicles_clear();
}

/* whether an expression is numbers under sums, differences, products,
quotients, min and max alone: a value known before the game begins */
static boolean initial_is_arithmetic(unsigned long datum, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument = 0xFFFFFFFFUL;
	float ignored;
	short function;

	if (!e || depth > 8)
		return FALSE;
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
		return literal_number(e, &ignored);
	if ((get16(e + 6) & 0xFF) != H3S_EXPRESSION_GROUP)
		return FALSE;
	function = group_function(e, &argument);
	if (function != _h3s_add && function != _h3s_subtract && function != _h3s_multiply && function != _h3s_divide && function != _h3s_min &&
		function != _h3s_max)
	{
		return FALSE;
	}
	while (argument != 0xFFFFFFFFUL)
	{
		unsigned char const *a = expression_at(argument);

		if (!a || !initial_is_arithmetic(argument, depth + 1))
			return FALSE;
		argument = expression_next(a);
	}
	return TRUE;
}

/* a level without scripts - a multiplayer level - still places machines: they are gathered alone and stand as the level
says they start - a machine open at the start (its own flag, or its position group's initial value) is open, where
every machine of such a level was shut (Orbital's two hallway doors and two gates in the middle, open on the disc, shut
both long hallways and the ring). An automatic door opens for whoever comes near, as a mission's does.
HALO_H3_DEVICES_ALONE=0: not, as before */
static void devices_alone_gather(struct h3_cache *cache, unsigned long scenario)
{
	long i, open = 0;

	h3_campaign_clear();
	if (getenv("HALO_H3_DEVICES_ALONE") && !atoi(getenv("HALO_H3_DEVICES_ALONE")))
		return;
	h3s_odst = h3_level_odst();
	devices_gather(cache, scenario);
	groups_gather(cache, scenario);
	for (i = 0; i < h3d.count; i++)
	{
		devices_alone_start(&h3d.machines[i]);
		open += h3d.machines[i].position > 0.5f;
	}
	h3s.devices_alone = h3d.on && h3d.count > 0;
	/* (found and stood at once, not two seconds in: the game's first tick has the ways open) */
	h3d.bind_clock = -60;
	if (h3d.count)
		platform_log("h3 devices: a level without scripts: %ld machines stand as the level starts them, %ld of them open", h3d.count, open);
}

/* (h3_characters.c, a multiplayer level being made: it has no mission) its machines gathered alone */
void h3_campaign_gather_machines(struct h3_cache *cache)
{
	long scenario = cache ? h3_cache_find_tag(cache, 'scnr', NULL) : NONE;
	struct h3_cache_tag tag;

	if (scenario != NONE && h3_cache_tag_get(cache, scenario, &tag) && tag.address)
		devices_alone_gather(cache, tag.address);
}

void h3_campaign_gather(
	struct h3_cache *cache,
	unsigned long scenario)
{
	long count, i;
	unsigned long elements, size, bytes;
	char const *setting = getenv("HALO_H3_SCRIPTS");

	/* (the same mission's next structure BSP: its scripts go on where they
	were - the squads' encounters are the new level's, given again) */
	if (h3s.gathered && h3s.switching && cache && !strcmp(h3s.map, h3_cache_name(cache)))
	{
		for (i = 0; i < h3s.squad_count; i++)
		{
			h3s.squads[i].encounter = NONE;
			h3s.squads[i].lent_from = NONE;
			h3s.squads[i].placed = FALSE;
		}
		h3s.arriving = TRUE;
		return;
	}
	h3_campaign_clear();
	if (!cache || !scenario || (setting && !atoi(setting)))
		return;
	h3s_odst = h3_level_odst();
	if (h3s_odst && getenv("HALO_ODST_AI") && !atoi(getenv("HALO_ODST_AI")))
		return;
	h3s.log = getenv("HALO_H3_AI_DEBUG") != NULL;
	snprintf(h3s.map, sizeof(h3s.map), "%s", h3_cache_name(cache));
	snprintf(h3s.scenario_path, sizeof(h3s.scenario_path), "%s", h3_cache_scenario_path(cache));
	for (i = 0; i < H3S_MAXIMUM_OPCODES; i++)
		h3s.function_of[i] = NONE;
	/* the expressions and their text */
	if (!h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_EXPRESSIONS), H3S_EXPRESSION_SIZE, &count, &elements) || count < 1 ||
		count > H3S_MAXIMUM_EXPRESSIONS || !(h3s.expressions = malloc((size_t)count * H3S_EXPRESSION_SIZE)) ||
		!h3_cache_read(cache, elements, (unsigned long)count * H3S_EXPRESSION_SIZE, h3s.expressions))
	{
		h3_campaign_clear();
		return;
	}
	h3s.expression_count = count;
	if (!h3_cache_data(cache, scenario + H3S_AT(H3S_SCNR_STRINGS), &size, &bytes) || size < 1 || size > 0x400000 ||
		!(h3s.strings = malloc(size + 1)) || !h3_cache_read(cache, bytes, size, h3s.strings))
	{
		h3_campaign_clear();
		return;
	}
	h3s.strings[size] = 0;
	h3s.strings_size = size;
	/* the scripts */
	if (!h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_SCRIPTS), H3S_SCRIPT_SIZE, &count, &elements) || count < 1 ||
		count > H3S_MAXIMUM_SCRIPTS || !(h3s.scripts = calloc((size_t)count, sizeof(*h3s.scripts))))
	{
		h3_campaign_clear();
		return;
	}
	h3s.script_count = count;
	for (i = 0; i < count; i++)
	{
		unsigned char const *s = h3_cache_at(cache, elements + H3S_SCRIPT_SIZE * (unsigned long)i, H3S_SCRIPT_SIZE);

		if (!s)
			continue;
		memcpy(h3s.scripts[i].name, s, 31);
		h3s.scripts[i].type = (short)get16(s + 0x20);
		h3s.scripts[i].root = get32(s + 0x24);
		h3s.scripts[i].first_step = NONE;
		h3s_call_step_count = 0;   /* (the per-call steps go with the steps table) */
		h3s.scripts[i].cs_vehicle = NONE;
		h3s.scripts[i].cs_squad = NONE;
		h3s.scripts[i].parameter_count = (short)get32(s + 0x28);
	}
	h3s.parameters_on = !getenv("HALO_H3_PARAMETERS") || atoi(getenv("HALO_H3_PARAMETERS")) != 0;
	/* the trigger volumes */
	if (h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_TRIGGER_VOLUMES), h3s_odst ? 0x7CUL : (unsigned long)H3S_VOLUME_SIZE, &count, &elements) && count > 0 &&
		count <= H3S_MAXIMUM_VOLUMES && (h3s.volumes = calloc((size_t)count, sizeof(*h3s.volumes))))
	{
		h3s.volume_count = count;
		for (i = 0; i < count; i++)
		{
			unsigned char const *v = h3_cache_at(cache, elements + (h3s_odst ? 0x7CUL : (unsigned long)H3S_VOLUME_SIZE) * (unsigned long)i, H3S_VOLUME_SIZE);
			struct h3s_volume *o = &h3s.volumes[i];
			int k;

			if (!v)
				continue;
			snprintf(o->name, sizeof(o->name), "%s", h3_cache_string(cache, get32(v)));
			if (h3s_odst)
				v += 4;
			for (k = 0; k < 3; k++)
			{
				o->forward[k] = getf(v + 0xC + 4 * k);
				o->up[k] = getf(v + 0x18 + 4 * k);
				o->corner[k] = getf(v + 0x24 + 4 * k);
				o->extents[k] = getf(v + 0x30 + 4 * k);
			}
			o->object = h3s_odst ? NONE : (short)get16(v + 4);
			o->node_index = h3s_odst ? NONE : (short)get16(v + 6);
			snprintf(o->node, sizeof(o->node), "%s", h3s_odst ? "" : h3_cache_string(cache, get32(v + 8)));
			/* (left: up x forward) */
			o->left[0] = o->up[1] * o->forward[2] - o->up[2] * o->forward[1];
			o->left[1] = o->up[2] * o->forward[0] - o->up[0] * o->forward[2];
			o->left[2] = o->up[0] * o->forward[1] - o->up[1] * o->forward[0];
			/* (a test's: HALO_H3_VOLUME_DUMP=1 lists every volume's middle) */
			if (getenv("HALO_H3_VOLUME_DUMP") && atoi(getenv("HALO_H3_VOLUME_DUMP")))
				platform_log("h3 volume: %ld %s object %d node '%s' middle %.2f %.2f %.2f extents %.1f %.1f %.1f", i, o->name, (int)o->object, o->node,
					o->corner[0] + 0.5f * (o->extents[0] * o->forward[0] + o->extents[1] * o->left[0] + o->extents[2] * o->up[0]),
					o->corner[1] + 0.5f * (o->extents[0] * o->forward[1] + o->extents[1] * o->left[1] + o->extents[2] * o->up[1]),
					o->corner[2] + 0.5f * (o->extents[0] * o->forward[2] + o->extents[1] * o->left[2] + o->extents[2] * o->up[2]),
					o->extents[0], o->extents[1], o->extents[2]);
		}
	}
	/* the named objects and their placements, the cutscene flags (Halo 3's
	layout, not ODST's: Assembly's Halo3MCC scnr plugin - Object Names 0xA8,
	the placements' blocks by kind, Cutscene Flags 0x428: 0x1C each, the name,
	the position at 4, the facing at 0x10) */
	/* (ODST: read at its own places - H3S_AT - in Firefight alone: its scripts take the campaign's doors and scenery out of
	the arena and make the survival ones, and a wave's closets open by their doors; ODST's campaign is left as it was) */
	if (!h3s_odst || h3s_odst_objects())
		objects_gather(cache, scenario);
	/* (HALO_H3_VOLUME_DUMP=1 also lists each volume attached to an object - the object's name, kind, placement) */
	if (getenv("HALO_H3_VOLUME_DUMP") && atoi(getenv("HALO_H3_VOLUME_DUMP")))
	{
		static char const *const kinds[] = { "biped", "vehicle", "weapon", "equipment", "terminal", "projectile", "scenery", "machine", "control",
			"sound scenery", "crate", "creature", "giant", "effect scenery" };

		for (i = 0; i < h3s.volume_count; i++)
		{
			struct h3s_volume const *o = &h3s.volumes[i];
			struct h3s_object const *n = o->object >= 0 && o->object < h3s.object_count ? &h3s.objects[o->object] : NULL;

			if (o->object == NONE && !o->node[0])
				continue;
			platform_log("h3 volume attached: %ld %s object %d %s (%s, placed %d, at %.1f %.1f %.1f) node '%s' index %d", i, o->name, (int)o->object,
				n ? n->name : "-", n && n->type >= 0 && n->type < 14 ? kinds[n->type] : "-", n ? (int)n->placed : -1, n ? n->position[0] : 0.0f,
				n ? n->position[1] : 0.0f, n ? n->position[2] : 0.0f, o->node, (int)o->node_index);
		}
	}
	/* the zone sets and the volumes that switch to them (0x270, 8 each: the
	trigger volume at 4, the set it switches to at 6 - NONE: it only readies one) */
	if (h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_ZONE_SETS), H3S_ZONE_SET_SIZE, &count, &elements) && count > 0)
	{
		h3s.zone_set_count = count < H3S_MAXIMUM_ZONE_SETS ? count : H3S_MAXIMUM_ZONE_SETS;
		for (i = 0; i < h3s.zone_set_count; i++)
		{
			h3s.zone_set_bsps[i] = h3_cache_read32(cache, elements + H3S_ZONE_SET_SIZE * (unsigned long)i + 0xC);
			snprintf(h3s.zone_set_names[i], sizeof(h3s.zone_set_names[i]), "%s",
				h3_cache_string(cache, h3_cache_read32(cache, elements + H3S_ZONE_SET_SIZE * (unsigned long)i)));
		}
	}
	if (h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_ZONE_SET_VOLUMES), h3s_odst ? 0xCUL : 8UL, &count, &elements) && count > 0)
	{
		for (i = 0; i < count && h3s.zone_set_volume_count < H3S_MAXIMUM_ZONE_SET_VOLUMES; i++)
		{
			short volume = h3_cache_read16(cache, elements + (h3s_odst ? 0xCUL : 8UL) * (unsigned long)i + 4);
			short zone_set = h3_cache_read16(cache, elements + (h3s_odst ? 0xCUL : 8UL) * (unsigned long)i + 6);

			if (volume < 0 || zone_set < 0)
				continue;
			h3s.zone_set_volumes[h3s.zone_set_volume_count].volume = volume;
			h3s.zone_set_volumes[h3s.zone_set_volume_count].zone_set = zone_set;
			h3s.zone_set_volumes[h3s.zone_set_volume_count].inside = FALSE;
			h3s.zone_set_volumes[h3s.zone_set_volume_count].disabled = FALSE;
			h3s.zone_set_volume_count++;
		}
	}
	h3s.zone_set = NONE;
	/* the squads and their groups */
	if (h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_GROUPS), H3S_GROUP_SIZE, &count, &elements) && count > 0)
	{
		h3s.group_count = count < H3S_MAXIMUM_GROUPS ? count : H3S_MAXIMUM_GROUPS;
		for (i = 0; i < h3s.group_count; i++)
			h3s.group_parent[i] = h3_cache_read16(cache, elements + H3S_GROUP_SIZE * (unsigned long)i + 0x20);
	}
	if (h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_SQUADS), h3s_odst ? 0x6CUL : (unsigned long)H3S_SQUAD_SIZE, &count, &elements) && count > 0 &&
		count <= H3S_MAXIMUM_SQUADS && (h3s.squads = calloc((size_t)count, sizeof(*h3s.squads))))
	{
		h3s.squad_count = count;
		for (i = 0; i < count; i++)
		{
			unsigned char const *s = h3_cache_at(cache, elements + (h3s_odst ? 0x6CUL : (unsigned long)H3S_SQUAD_SIZE) * (unsigned long)i, H3S_SQUAD_SIZE);

			h3s.squads[i].encounter = NONE;
			h3s.squads[i].lent_from = NONE;
			h3s.squads[i].template_tag = NONE;
			if (!s)
				continue;
			memcpy(h3s.squads[i].name, s, 31);
			h3s.squads[i].parent = (short)get16(s + 0x26);
			/* (ODST's squad keeps its objective at 0x2A; read in Firefight alone - its campaign is left as it was) */
			h3s.squads[i].objective = h3s.squads[i].first_objective = (short)get16(s + (h3s_odst && h3_survival_asked() ? 0x2A : 0x2C));
			/* (its cells, 0x30, 0x60 each: a vehicle at 0x12) */
			if (h3s_odst)
			{
				unsigned long squad = elements + 0x6CUL * (unsigned long)i, cells = 0, points = 0;
				long cell_count = 0, point_count = 0, k, riding = 0, on_foot = 0;

				if (!h3_cache_block(cache, squad + 0x54, 0x84, &cell_count, &cells) || cell_count < 1)
				{
					cell_count = 0;
					if (!h3_cache_block(cache, squad + 0x60, 0x84, &cell_count, &cells))
						cell_count = 0;
				}
				for (k = 0; k < cell_count; k++)
				{
					if (h3_cache_read16(cache, cells + 0x84UL * (unsigned long)k + 0x46) != NONE)
						riding++;
					else
						on_foot++;
				}
				if (h3_cache_block(cache, squad + 0x3C, 0x90, &point_count, &points))
				{
					for (k = 0; k < point_count; k++)
					{
						if (h3_cache_read16(cache, points + 0x90UL * (unsigned long)k + 0x3A) != NONE)
							riding++;
						else if (!cell_count)
							on_foot++;
					}
				}
				h3s.squads[i].vehicles = riding > 0 && !on_foot;
				h3s.squads[i].template_tag = h3_cache_tag_from_datum(cache, h3_cache_read32(cache, squad + 0x50));
			}
			else
			{
				long cell_count = 0, k, riding = 0;
				unsigned long cells = 0;

				if (h3_cache_block(cache, elements + H3S_SQUAD_SIZE * (unsigned long)i + 0x30, 0x60, &cell_count, &cells))
				{
					for (k = 0; k < cell_count; k++)
						riding += h3_cache_read16(cache, cells + 0x60 * (unsigned long)k + 0x12) != NONE;
				}
				h3s.squads[i].vehicles = cell_count > 0 && riding == cell_count;
			}
		}
	}
	h3s.steps = calloc(H3S_MAXIMUM_STEPS, sizeof(*h3s.steps));
	if (!h3s.steps)
	{
		h3_campaign_clear();
		return;
	}
	/* the globals: each one's first value */
	if (h3_cache_block(cache, scenario + H3S_AT(H3S_SCNR_GLOBALS), H3S_GLOBAL_SIZE, &count, &elements) && count > 0 &&
		count <= H3S_MAXIMUM_GLOBALS && (h3s.globals = calloc((size_t)count, sizeof(*h3s.globals))))
	{
		h3s.global_count = count;
		for (i = 0; i < count; i++)
		{
			unsigned char const *g = h3_cache_at(cache, elements + H3S_GLOBAL_SIZE * (unsigned long)i, H3S_GLOBAL_SIZE);
			unsigned char const *e;

			if (!g)
				continue;
			memcpy(h3s.globals[i].name, g, 31);
			/* (a plain value, or sums and products of plain values - a wait's
			length written (* 30 60 2): 010's g_nav_sleep, the time before a
			navigation point is raised, was not known and the wait was none.
			The rest are worked out by the game. HALO_H3_GLOBAL_ARITHMETIC=0: plain values alone) */
			e = expression_at(get32(g + 0x24));
			if (e && (get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
				h3s.globals[i].initial_known = literal_number(e, &h3s.globals[i].initial);
			else if (e && initial_is_arithmetic(get32(g + 0x24), 0) && !(getenv("HALO_H3_GLOBAL_ARITHMETIC") && !atoi(getenv("HALO_H3_GLOBAL_ARITHMETIC"))))
			{
				h3s.globals[i].initial_known = evaluate(get32(g + 0x24), &h3s.globals[i].initial, 0);
				if (h3s.globals[i].initial_known)
					platform_log("h3 campaign: the global %s begins at %g (worked out from its numbers)", h3s.globals[i].name,
						(double)h3s.globals[i].initial);
			}
		}
	}
	/* (a global only command scripts set: not known here) */
	if (h3s.global_count)
	{
		long *by_commands = calloc((size_t)h3s.global_count, sizeof(long)), *by_others = calloc((size_t)h3s.global_count, sizeof(long));
		long unknowable = 0;

		if (by_commands && by_others)
		{
			for (i = 0; i < h3s.script_count; i++)
				sets_count(h3s.scripts[i].root, h3s.scripts[i].type == 4 ? by_commands : by_others, 0);
			for (i = 0; i < h3s.global_count; i++)
			{
				h3s.globals[i].unknowable = by_commands[i] > 0 && by_others[i] == 0;
				unknowable += h3s.globals[i].unknowable;
			}
			if (h3s.log)
				platform_log("h3 campaign: %ld globals are set only by command scripts: not known here", unknowable);
		}
		free(by_commands);
		free(by_others);
	}
	totals_gather();
	objective_places_gather(cache, scenario);
	h3_ai1_objectives_load(cache, scenario);
	h3_ai2_load(cache, scenario);
	h3_campaign_text_load(cache, scenario);
	vehicles_gather(cache, scenario);
	h3s.gathered = TRUE;
	functions_inventory();
	wait_audit();
	scripts_dump(cache, scenario);
	h3cin_gather(cache, scenario);
	platform_log("h3 campaign: %s: %ld scripts, %ld expressions, %ld globals, %ld trigger volumes, %ld squads in %ld groups read",
		h3_cache_name(cache), h3s.script_count, h3s.expression_count, h3s.global_count, h3s.volume_count, h3s.squad_count, h3s.group_count);
}

/* (the level's make) whether the mission's scripts ever place Halo 3's
squad h3_squad (an ai_place naming it, its group or a parent group);
TRUE when nothing was gathered */
boolean h3_campaign_squad_named(
	long h3_squad)
{
	if (!h3s.gathered || h3_squad < 0 || h3_squad >= h3s.squad_count)
		return TRUE;
	/* (Firefight: the level's survival squads are the ones made - its waves are placed by family, not by name) */
	if (h3_survival_asked())
		return !strncmp(h3s.squads[h3_squad].name, "sq_sur_", 7);
	return h3s.squads[h3_squad].named;
}

void h3_campaign_squad_encounter(
	long h3_squad,
	short encounter)
{
	if (h3s.gathered && h3_squad >= 0 && h3_squad < h3s.squad_count)
		h3s.squads[h3_squad].encounter = encounter;
}

void h3_campaign_spare_squad(
	long h3_squad,
	short team,
	long count,
	float const (*positions)[4],
	short const *variants)
{
	struct h3s_spare *spare;
	long k;

	if (!h3s.gathered || h3_squad < 0 || h3_squad >= h3s.squad_count || count < 1)
		return;
	free(h3s.squads[h3_squad].spare);
	spare = h3s.squads[h3_squad].spare = calloc(1, sizeof(*spare));
	if (!spare)
		return;
	spare->team = team;
	spare->count = (short)(count > 24 ? 24 : count);
	for (k = 0; k < spare->count; k++)
	{
		memcpy(spare->positions[k], positions[k], sizeof(spare->positions[k]));
		spare->variants[k] = variants[k];
	}
	h3s.spare_count++;
}

void h3_campaign_squad_conditions(
	long h3_squad,
	long count,
	short const (*conditions)[4])
{
	struct h3s_squad *q;

	if (!h3s.gathered || h3_squad < 0 || h3_squad >= h3s.squad_count || count < 1)
		return;
	q = &h3s.squads[h3_squad];
	free(q->conditions);
	free(q->made_locations);
	q->made_locations = NULL;
	q->conditions_count = 0;
	q->conditions = malloc(sizeof(*q->conditions) * (size_t)count);
	if (!q->conditions)
		return;
	memcpy(q->conditions, conditions, sizeof(*q->conditions) * (size_t)count);
	q->conditions_count = (short)count;
}

void h3_campaign_squad_places(
	long h3_squad,
	short team,
	long count,
	float const (*positions)[4],
	short const *variants)
{
	struct h3s_spare *spare;
	long k;

	if (!h3s.gathered || h3_squad < 0 || h3_squad >= h3s.squad_count || count < 1)
		return;
	free(h3s.squads[h3_squad].spare);
	spare = h3s.squads[h3_squad].spare = calloc(1, sizeof(*spare));
	if (!spare)
		return;
	spare->team = team;
	spare->count = (short)(count > 24 ? 24 : count);
	for (k = 0; k < spare->count; k++)
	{
		memcpy(spare->positions[k], positions[k], sizeof(spare->positions[k]));
		spare->variants[k] = variants[k];
	}
}

boolean h3_level_parts_on(void);
int h3_level_part_request(long bsp);
long h3_level_part_scenario_index(long bsp);
void h3_level_parts_trim(unsigned long keep_mask);
void h3_level_parts_stop(void);
long h3_level_parts_installed(void);
void __stdcall Sleep(unsigned long milliseconds);
unsigned long long vita_host_time_us(void);

/* the floor under a point in the structure BSP made now
(and, objects, its instanced geometry, scenery and machines): a ray down from
0.5 over the point of depth units. seams: the seam sealers' surfaces count
as floor too (they are kept broken in play - h3_campaign_update) */
static boolean floor_probe(real_point3d const *point, float depth, boolean objects, boolean seams, struct collision_result *hit)
{
	extern unsigned char *breakable_surface_flags_get(void);
	real_point3d from = *point;
	real_vector3d down = { 0.0f, 0.0f, -depth };
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit);
	boolean found;
	long was[2] = { 0, 0 };
	long *bits = global_structure_bsp_index >= 0 ? (long *)breakable_surface_flags_get() : NULL;

	if (objects)
		flags |= FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit);
	from.z += 0.5f;
	/* (the seam sealers' breakable indices 200..254: bits 192..255, the bit vector's last two longs) */
	if (seams && bits)
	{
		was[0] = bits[6], was[1] = bits[7];
		bits[6] = bits[7] = -1L;
	}
	found = collision_test_vector(flags, &from, &down, NONE, hit);
	if (seams && bits)
		bits[6] = was[0], bits[7] = was[1];
	return found;
}

/* (a run on 100 died 13 times in lock A's fight after a walked crossing into BSP 3 with no
checkpoint in the new segment - each death began the segment again at its start (12 restarts, a death loop): the safe save
asked 1 s on was refused while enemies fought near him, the fallback 11 s on never ran. Now a save that does not wait for
the engine's safety rule is asked as soon as the remade level's start is on ground - before its enemies wake, as Halo 3
saves at its zone loads - and a death goes back to it with the scripts as they were. The safe save and the fallback stay.
HALO_H3_REMAKE_SAVE_AT_ONCE=0: as before) */
static void remake_save_now(void)
{
	if (HALO_ENV_TICK("HALO_H3_REMAKE_SAVE_AT_ONCE") && !atoi(HALO_ENV_TICK("HALO_H3_REMAKE_SAVE_AT_ONCE")))
		return;
	main_save_map_nonsafe();
	h3s.checkpoint.asked++;
	run_event("save", "a checkpoint asked at once (not safe) as the level was made again on structure BSP %ld, its start on ground", h3_level_made_bsp());
}

/* one line on the floor under a point in the BSP made now: the seam diagnosis */
static void floor_describe(real_point3d const *point, char *text, size_t size)
{
	struct collision_result hit, seam_hit;
	struct location location;
	boolean found = floor_probe(point, 10.0f, TRUE, FALSE, &hit);
	boolean seam = floor_probe(point, 10.0f, TRUE, TRUE, &seam_hit);
	real_point3d from = *point;

	from.z += 0.5f;
	scenario_location_from_point(&location, &from);
	if (found)
		snprintf(text, size, "BSP %ld: cluster %d, floor at z %.2f (%s %ld, material %d)%s", h3_level_parts_installed(), (int)location.cluster_index,
			hit.point.z, hit.type == _collision_result_object ? "object" : "surface", hit.type == _collision_result_object ? hit.object_index : hit.surface_index,
			(int)hit.material_index, seam && seam_hit.point.z > hit.point.z + 0.05f ? "; a seam sealer over it" : "");
	else if (seam)
		snprintf(text, size, "BSP %ld: cluster %d, no floor within 10 units; a seam sealer's surface (kept open) at z %.2f", h3_level_parts_installed(),
			(int)location.cluster_index, seam_hit.point.z);
	else
		snprintf(text, size, "BSP %ld: cluster %d, no floor within 10 units", h3_level_parts_installed(), (int)location.cluster_index);
}

static boolean parts_switch_refused_here(long bsp, real_point3d const *point)
{
	long k;

	/* (only the entries written - the ring was zeroed, so eight "BSP 0 at 0 0 0" refused a walked
	switch to BSP 0 near the origin until it filled) */
	for (k = 0; k < (long)NUMBEROF(h3s.refused) && k < h3s.refused_next; k++)
	{
		real_point3d const *at = &h3s.refused[k].at;
		float dx = point->x - at->x, dy = point->y - at->y, dz = point->z - at->z;

		if (h3s.refused[k].bsp == bsp && dx * dx + dy * dy < 2.5f * 2.5f && fabsf(dz) < 3.0f)
			return TRUE;
	}
	return FALSE;
}

static void parts_objects_make(void);

/* the engine's structure BSP switch to a part made, its objects made at once (a part's instanced
geometry and machines are objects: before, they came at the next tick); FALSE: not made */
static boolean parts_switch_to(long bsp)
{
	short index = (short)h3_level_part_scenario_index(bsp);

	if (index < 0 || index == global_structure_bsp_index)
		return index >= 0;
	scenario_switch_structure_bsp(index);
	h3s.segments++;
	parts_objects_make();
	return h3_level_parts_installed() == bsp;
}

/* a script's teleport into another BSP's part: that part asked for, waited for (the game stops for it,
as a walked switch does) and switched to */
static boolean teleport_switch(long bsp)
{
	enum { PART_READY_STATE = 2, PART_FAILED_STATE = 3 };
	unsigned long long began = vita_host_time_us() / 1000ULL;
	int state;

	h3_level_part_request_urgent(bsp);
	while ((state = h3_level_part_request(bsp)) != PART_READY_STATE && state != PART_FAILED_STATE && vita_host_time_us() / 1000ULL - began < 120000)
		Sleep(5);
	if (state != PART_READY_STATE)
		return FALSE;
	h3s.outside_checks = 0;
	return parts_switch_to(bsp);
}

/* ---------- a network co-op joiner's level parts

A joiner runs none of the campaign's update (the scripts and the switches are
the host's): the host's structure BSP and the BSPs of its zone set come in the
engine's co-op structure BSP message (network_distributed.c), and here the
joiner makes the parts of that zone set on its worker, switches to the host's
part once it is made, and makes each part's objects (its instanced geometry,
props and machines), which the campaign's update makes on the host */
static struct
{
	void const *scenario;          /* (the level the host's word is for) */
	short wanted;                  /* the host's structure BSP (the scenario's index) */
	unsigned short zone_mask;      /* the BSPs of the host's zone set (0: not told) */
	unsigned short trimmed_for;
	unsigned long long waited_since;
} h3cj = { NULL, NONE, 0, 0, 0 };

boolean halo3_mode_active(void);

/* (the host, network_distributed.c) the BSPs of its zone set, for its joiners: 0 when this is no level made in
parts, or one of more BSPs than the message holds */
unsigned short h3_campaign_coop_zone_mask(void)
{
	unsigned long mask;

	if (!halo3_mode_active() || !h3_level_direct_loaded() || !h3_level_parts_on() || h3s.zone_set < 0 || h3s.zone_set >= h3s.zone_set_count)
		return 0;
	mask = h3s.zone_set_bsps[h3s.zone_set];
	return (mask & ~0xFFFFUL) ? 0 : (unsigned short)mask;
}

/* (a joiner, network_distributed.c) the host's structure BSP and zone set: TRUE when it is a Halo 3 level made in
parts, whose switch is made here (h3_campaign_coop_client_update) and not by the engine's */
boolean h3_campaign_coop_client_structure_bsp(short index, unsigned short zone_mask)
{
	if (!halo3_mode_active() || !h3_level_direct_loaded() || !h3_level_parts_on())
		return FALSE;
	if (h3cj.scenario != global_scenario_get())
	{
		h3cj.scenario = global_scenario_get();
		h3cj.trimmed_for = 0;
		h3cj.waited_since = 0;
	}
	if (index != h3cj.wanted || zone_mask != h3cj.zone_mask)
		platform_log("h3 coop: the host's structure BSP %d, its zone set's BSPs %x", (int)index, (unsigned)zone_mask);
	h3cj.wanted = index;
	if (zone_mask)
		h3cj.zone_mask = zone_mask;
	return TRUE;
}

/* (a joiner, every tick: h3_coop.c) */
void h3_campaign_coop_client_update(void)
{
	enum { PART_READY_STATE = 2, PART_FAILED_STATE = 3 };
	long bsp, k;
	int state;

	if (!h3_level_direct_loaded() || !h3_level_parts_on())
		return;
	/* (the first part's objects, made on the host at its first tick) */
	parts_objects_make();
	if (h3cj.scenario != global_scenario_get())
		return;
	for (k = 0; k < 16; k++)
		if (h3cj.zone_mask & (1U << k))
			h3_level_part_request(k);
	if (h3cj.zone_mask && h3cj.trimmed_for != h3cj.zone_mask)
	{
		h3cj.trimmed_for = h3cj.zone_mask;
		h3_level_parts_trim(h3cj.zone_mask);
	}
	if (h3cj.wanted < 0 || h3cj.wanted == global_structure_bsp_index)
		return;
	for (bsp = 0; bsp < 32 && h3_level_part_scenario_index(bsp) != h3cj.wanted; bsp++)
		;
	if (bsp == 32)
		return;
	/* (the part not made yet - the zone set's are asked for as it changes, so seldom -: waited for a few seconds at
	most, the game stopped as the host's is; then again next tick, so that the connection is not silent for long) */
	{
		unsigned long long began = vita_host_time_us() / 1000ULL;

		while ((state = h3_level_part_request(bsp)) != PART_READY_STATE && state != PART_FAILED_STATE &&
			vita_host_time_us() / 1000ULL - began < 4000)
			Sleep(5);
		if (state != PART_READY_STATE && state != PART_FAILED_STATE)
		{
			if (!h3cj.waited_since)
				h3cj.waited_since = began;
			return;
		}
		if (state == PART_FAILED_STATE)
		{
			platform_log("h3 coop: the host's structure BSP %ld: its part cannot be made here", bsp);
			h3cj.wanted = NONE;
			return;
		}
		platform_log("h3 coop: structure BSP %ld switched to as the host did (its part waited for %lu ms)", bsp,
			(unsigned long)(vita_host_time_us() / 1000ULL - (h3cj.waited_since ? h3cj.waited_since : began)));
		h3cj.waited_since = 0;
	}
	if (!parts_switch_to(bsp))
		platform_log("h3 coop: structure BSP %ld: the switch did not put its part in", bsp);
}

/* (010 at -62.6 36.0 - the switch refused, he was put back, then walked through the same opened
sealer four times and fell to z -34) the sealer between where he last stood and where the switch was refused held shut
- a wall, as Halo 3's sealer is with nothing loaded past it - while he stays within 10 units. HALO_H3_SEAM_HOLD=0: not */
static void seam_hold(real_point3d const *point)
{
	extern unsigned char *breakable_surface_flags_get(void);
	long *bits = global_structure_bsp_index >= 0 ? (long *)breakable_surface_flags_get() : NULL;
	long was[2];
	int k;

	if (!bits || !h3s.inside_valid || (HALO_ENV_TICK("HALO_H3_SEAM_HOLD") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_HOLD"))))
		return;
	was[0] = bits[6], was[1] = bits[7];
	bits[6] = bits[7] = -1L;
	/* (and two more - from where he stood to 1 unit under the point, and straight down from over the point:
	010's sealer at -62.6 36.0 lies under his feet at the edge, the three level rays met nothing, nothing was held, and he
	walked off there again and fell 11 units with BSP 5 loaded. HALO_H3_SEAM_HOLD_LOW=0: the three, as before) */
	int rays = HALO_ENV_TICK("HALO_H3_SEAM_HOLD_LOW") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_HOLD_LOW")) ? 3 : 5;

	for (k = 0; k < rays; k++)
	{
		struct collision_result hit;
		real_point3d from = h3s.inside;
		real_vector3d across;
		float d;

		from.z += k == 0 ? 0.4f : k == 1 ? 1.0f : k == 2 ? 1.6f : 0.4f;
		across.i = point->x - h3s.inside.x;
		across.j = point->y - h3s.inside.y;
		across.k = point->z + (k == 0 ? 0.4f : k == 1 ? 1.0f : k == 2 ? 1.6f : -1.0f) - from.z;
		if (k == 4)
		{
			from = *point;
			from.z += 1.0f;
			across.i = across.j = 0.0f;
			across.k = -3.0f;
		}
		d = sqrtf(across.i * across.i + across.j * across.j + across.k * across.k);
		if (d < 0.01f)
			break;
		/* (on past the point by 2 units: the sealer may be just beyond where the switch came) */
		if (k < 4)
			across.i *= (d + 2.0f) / d, across.j *= (d + 2.0f) / d, across.k *= (d + 2.0f) / d;
		boolean met = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_back_facing_surfaces_bit), &from, &across, NONE, &hit);

		/* (each ray's hit logged with HALO_H3_SEAM_LOG - the three-ray hold never fired) */
		if (HALO_ENV_TICK("HALO_H3_SEAM_LOG"))
			run_event("seam", "hold ray %d from %.1f %.1f %.1f: %s (type %d, flags %x, breakable %d) at %.1f %.1f %.1f", k, from.x, from.y, from.z,
			met ? "met" : "nothing", met ? (int)hit.type : -1, met ? (unsigned)hit.flags : 0u, met ? (int)hit.breakable_surface_index : -1,
			met ? hit.point.x : 0.0f, met ? hit.point.y : 0.0f, met ? hit.point.z : 0.0f);
		if (met && hit.type == _collision_result_structure && hit.breakable_surface_index >= 200 && hit.breakable_surface_index <= 254)
		{
			h3s.held_seam = (short)hit.breakable_surface_index;
			h3s.held_seam_bsp = global_structure_bsp_index;
			h3s.held_seam_at = *point;
			run_event("seam", "the sealer (breakable %d) at %.1f %.1f %.1f held shut while the player stays within 10 units", (int)h3s.held_seam,
				hit.point.x, hit.point.y, hit.point.z);
			break;
		}
	}
	bits[6] = was[0], bits[7] = was[1];
	/* (no sealer met by any ray - 010 at -62.6 36.0: the rays meet the floor's edge first, and he fell
	through an open sealer a step on - every seam sealer is held shut while he stays within 10 units, as HALO_H3_SEAMS_OPEN=0
	would have it there (with it he does not fall)) */
	if (k >= rays && !(HALO_ENV_TICK("HALO_H3_SEAM_HOLD_ALL") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_HOLD_ALL"))))
	{
		h3s.held_seam = -1;
		h3s.held_seam_bsp = global_structure_bsp_index;
		h3s.held_seam_at = *point;
		run_event("seam", "no sealer met by the hold's rays at %.1f %.1f %.1f: every sealer held shut while the player stays within 10 units",
			point->x, point->y, point->z);
	}
}

/* the player walked into another BSP's clusters with no floor of the made one under him: switched to
it - and back at once when that one has no floor under him either while the one he left has (010's grunt camp
and 120's valley put him where the new BSP had none, and he fell; 020 and 050 flipped between two BSPs eight times in 2 s).
Each switch logs the floor under him in both BSPs. HALO_H3_SWITCH_FLOOR=0: as before (no check) */
static void parts_switch_walked(long bsp, long installed, real_point3d const *point)
{
	static int check = -1;
	unsigned long long began = vita_host_time_us() / 1000ULL;
	char before[200], after[200];
	struct collision_result hit;
	boolean floor_before, floor_after;

	if (check < 0)
		check = !(getenv("HALO_H3_SWITCH_FLOOR") && !atoi(getenv("HALO_H3_SWITCH_FLOOR")));
	floor_describe(point, before, sizeof(before));
	floor_before = floor_probe(point, 10.0f, TRUE, FALSE, &hit);
	run_event("zone", "structure BSP %ld switched to (from %ld) by the player at %.1f %.1f %.1f", bsp, installed, point->x, point->y, point->z);
	if (!parts_switch_to(bsp))
	{
		run_event("zone", "structure BSP %ld: the switch did not put its part in", bsp);
		return;
	}
	floor_describe(point, after, sizeof(after));
	floor_after = floor_probe(point, 40.0f, TRUE, FALSE, &hit);
	run_event("seam", "at %.1f %.1f %.1f: before %s; after %s", point->x, point->y, point->z, before, after);
	/* (the switch comes 3 ticks after he left the old BSP's floor - he has dropped a few units by then:
	r2c-010 fell 4 units past BSP 4's edge, where BSP 3's floor was over his head. The new BSP's floor up to 6 units over his
	feet (a ray down from there) is where he would have walked onto it: he is put on it. HALO_H3_SEAM_LIFT=0: not) */
	/* (and when the new BSP's floor is over his feet though under the probe's start - d14-120: switched to BSP 1 at
	-281.0 -409.0 -8.5 with its floor at -8.11, 0.4 over his feet; he fell through it and died there six times) */
	if (check && installed != NONE && !(HALO_ENV_TICK("HALO_H3_SEAM_LIFT") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_LIFT"))))
	{
		struct collision_result above;
		real_point3d high = *point;
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;

		/* (with a floor under him - he is a little under its surface - only up to 1.5 units over his feet: never onto a
		bridge or a ceiling above) */
		high.z += floor_after ? 1.5f : 6.0f;
		if (unit != NONE && object_try_and_get(unit) && object_get(unit)->object.parent_object_index == NONE &&
			floor_probe(&high, floor_after ? 2.0f : 6.5f, TRUE, FALSE, &above) && above.point.z > point->z + 0.05f)
		{
			struct object_datum *body = object_get(unit);
			real_point3d onto = above.point;

			onto.z += 0.05f;
			object_set_position(unit, &onto, NULL, NULL);
			body->object.translational_velocity.k = 0.0f;
			h3s.lifted++;
			run_event("seam", "the player (fallen %.1f under BSP %ld's floor while the switch came) put on it at %.1f %.1f %.1f", above.point.z - point->z,
				bsp, onto.x, onto.y, onto.z);
			h3s.last_switch_clock = h3s.clock;
			h3s.last_switch_from = installed;
			return;
		}
	}
	/* (the player outside both BSPs' clusters - 010's grunt camp: he walked through BSP 3's opened seam
	sealer at -48.6 57.8 into a place no BSP holds, cluster -1 in BSP 3 and in BSP 4, no floor in either (on 010) -:
	switched back and put back where he last stood inside the level, as the sealer, a wall there, would have held him.
	Only when the BSP switched back to has no floor under him either, and only to a place he stood in that BSP: on
	Floodgate's BSP 4/5 door (door_sm_ab07) he stood on the door's floor - an object of BSP 4's part, no cluster -,
	BSP 5 had none, and he was put back where he had last stood in BSP 0, with BSP 4 in: no floor there, he fell 40
	units and died, on both file sets. With BSP 4's floor under him he is switched back where he stands, below) */
	if (check && !floor_after && !floor_before && installed != NONE && h3s.inside_valid && h3s.inside_bsp == installed)
	{
		struct location location;
		real_point3d from = *point;

		from.z += 0.5f;
		scenario_location_from_point(&location, &from);
		if (location.cluster_index == NONE)
		{
			long player = local_player_get_player_index(0);
			long unit = player != NONE ? player_get(player)->unit_index : NONE;

			h3s.switches_refused++;
			/* (and not tried again here while he stays near) */
			h3s.refused[h3s.refused_next % NUMBEROF(h3s.refused)].bsp = bsp;
			h3s.refused[h3s.refused_next % NUMBEROF(h3s.refused)].at = *point;
			h3s.refused_next++;
			if (parts_switch_to(installed))
			{
				h3s.switches_back++;
				h3s.put_back++;
				if (unit != NONE && object_try_and_get(unit) && object_get(unit)->object.parent_object_index == NONE)
				{
					struct object_datum *body = object_get(unit);

					object_set_position(unit, &h3s.inside, NULL, NULL);
					body->object.translational_velocity.i = body->object.translational_velocity.j = body->object.translational_velocity.k = 0.0f;
				}
				run_event("zone", "structure BSP %ld switched back to (from %ld): the player at %.1f %.1f %.1f is in no cluster of either BSP and has "
					"no floor - put back at %.1f %.1f %.1f, where he last stood in the level (the seam sealer a wall there)", installed, bsp,
					point->x, point->y, point->z, h3s.inside.x, h3s.inside.y, h3s.inside.z);
				seam_hold(point);
			}
			return;
		}
	}
	if (check && !floor_after && floor_before && installed != NONE)
	{
		h3s.refused[h3s.refused_next % NUMBEROF(h3s.refused)].bsp = bsp;
		h3s.refused[h3s.refused_next % NUMBEROF(h3s.refused)].at = *point;
		h3s.refused_next++;
		h3s.switches_refused++;
		if (parts_switch_to(installed))
		{
			h3s.switches_back++;
			run_event("zone", "structure BSP %ld switched back to (from %ld): BSP %ld has no floor within 40 units under the player at %.1f %.1f %.1f "
				"and BSP %ld has (refused here while he stays within 2.5 units)", installed, bsp, bsp, point->x, point->y, point->z, installed);
			seam_hold(point);
		}
		return;
	}
	h3s.last_switch_clock = h3s.clock;
	h3s.last_switch_from = installed;
	/* (a checkpoint asked 2 s on - a safe save, made when the game deems it safe, never with no ground under the
	player (h3_campaign_update). HALO_H3_PART_CHECKPOINT=0: none) */
	if (HALO_ENV_TICK("HALO_H3_PART_CHECKPOINT") && atoi(HALO_ENV_TICK("HALO_H3_PART_CHECKPOINT")))
		h3s.part_save_at = h3s.clock + 60;
	platform_log("h3 parts: the player at %.2f %.2f %.2f in structure BSP %ld: switched to it from %ld in %lu ms", point->x, point->y,
		point->z, bsp, installed, (unsigned long)(vita_host_time_us() / 1000ULL - began));
}

/* (a mission made in parts, h3_level_parts.inc) its zone set's structure
BSPs' parts made ahead on the worker - as the zone set comes, from the
nearest of them -, and the part of the BSP the player is in switched to with
the engine's own switch: the objects, squads, actors, scripts and the player
go on. A part not made yet as he gets there is waited for (the worker
finishes it); one that cannot be made: the level made again on that BSP, as
before (HALO_H3_BSP_SWITCH=0 always so) */
static void parts_switch_check(real_point3d const *point)
{
	enum { PART_READY_STATE = 2, PART_FAILED_STATE = 3 };
	unsigned long mask = h3s.zone_set_bsps[h3s.zone_set];
	long installed = h3_level_parts_installed(), bsp, k;
	float p[3];
	int state;

	/* (a cinematic playing switches to its scenes' BSPs itself: h3cin_update) */
	if (h3cin.playing != NONE)
		return;
	/* (as the zone set changes, the parts none of its BSPs is let go first, then the zone set's parts asked for, and
	those made published: each tick. Asked for first, the new zone set's parts took the windows of the virtual file
	the old zone set's still held: Sierra 117's set_path_b (BSPs 5 6 7 8 10) after set_substation (4 5 6 10 12) found
	all six windows in use for BSP 8, its part failed, and the level was made again on BSP 8 when the player walked in
	- then at every BSP after it, some 20 s each) */
	if (h3s.parts_trimmed_for != h3s.zone_set + 1)
	{
		h3s.parts_trimmed_for = h3s.zone_set + 1;
		h3_level_parts_trim(mask);
	}
	for (k = 0; k < 32; k++)
		if (mask & (1UL << k))
			h3_level_part_request(k);
	p[0] = point->x;
	p[1] = point->y;
	p[2] = point->z + 0.3f;
	bsp = h3_level_point_bsp(p, mask);
	/* (020's evacuation hallway - BSP 1 in, the player walking west toward cave_a_hwy_marines01_trig fell 40 units
	at -33.9 14.1 in every run: the point is inside BSP 1's cluster bounds as well as another
	loaded BSP's, BSP 1 answered first, and BSP 1 has no floor there. The installed BSP has no floor within 3 units under
	him and he is in the air: the other BSP whose clusters hold the point is switched to (the same 3-tick and seam rules).
	HALO_H3_PARTS_NO_FLOOR_SWITCH=0: not, as before) */
	if (bsp == installed && installed >= 0 && installed < 32 && !(HALO_ENV_TICK("HALO_H3_PARTS_NO_FLOOR_SWITCH") && !atoi(HALO_ENV_TICK("HALO_H3_PARTS_NO_FLOOR_SWITCH"))))
	{
		struct collision_result under;
		long player0 = local_player_get_player_index(0);
		long unit0 = player0 != NONE ? player_get(player0)->unit_index : NONE;
		boolean airborne = unit0 != NONE && object_try_and_get(unit0) && object_get(unit0)->object.type == _object_type_biped &&
			object_get(unit0)->object.parent_object_index == NONE && biped_get(unit0)->biped.airborne_ticks > 2;

		if (airborne && !floor_probe(point, 3.0f, TRUE, FALSE, &under))
		{
			long other = h3_level_point_bsp(p, mask & ~(1UL << installed));

			if (other != NONE && other != installed)
			{
				if (h3s.outside_checks == 0)
					run_event("seam", "the player at %.1f %.1f %.1f is in the air with no floor of BSP %ld under him; BSP %ld's clusters hold "
						"him too: switched to", point->x, point->y, point->z, installed, other);
				bsp = other;
			}
		}
	}
	if (bsp == NONE || bsp == installed || (h3s.outside_checks > 0 && bsp != h3s.outside_bsp))
	{
		h3s.outside_checks = 0;
		return;
	}
	/* (riding a platform - its part's object - the switch waits until he steps off: a switch let the lift go
	under him. HALO_H3_RIDE_HOLDS_SWITCH=0: not) */
	{
		static long told_clock = -1000;
		struct h3d_machine const *ride = devices_player_platform();

		if (ride && !(HALO_ENV_TICK("HALO_H3_RIDE_HOLDS_SWITCH") && !atoi(HALO_ENV_TICK("HALO_H3_RIDE_HOLDS_SWITCH"))))
		{
			if (h3s.clock - told_clock > 300 || h3s.clock < told_clock)
				run_event("zone", "the player rides %s (%s) at %.1f %.1f %.1f into BSP %ld's clusters: the switch waits until he steps off",
					ride->name >= 0 && ride->name < h3s.object_count ? h3s.objects[ride->name].name : "a platform", ride->tag, point->x, point->y,
					point->z, bsp);
			told_clock = h3s.clock;
			h3s.outside_checks = 0;
			return;
		}
	}
	/* (the seam: another BSP's clusters' bounds reach over the loaded one's
	ground - Sierra 117's crater edge -, where Halo 3 has both loaded: the
	loaded one is kept while it still holds the player in a cluster with
	its floor under him, and left once he steps past it. HALO_H3_SEAM_FLOOR=0:
	at the other's bounds, as first) */
	if (!(HALO_ENV_TICK("HALO_H3_SEAM_FLOOR") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_FLOOR"))))
	{
		struct location location;
		struct collision_result collision;
		real_point3d from = *point;
		real_vector3d down = { 0.0f, 0.0f, -4.0f };

		from.z += 0.5f;
		scenario_location_from_point(&location, &from);
		/* (the part's instanced geometry and scenery are objects - a floor of them counts: r2d-120
		stood on one at -130.6 -438.4 in BSP 5, was switched to BSP 3 every 3 ticks and back, 248 times) */
		if (location.cluster_index != NONE &&
			collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				(HALO_ENV_TICK("HALO_H3_SEAM_FLOOR_OBJECTS") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_FLOOR_OBJECTS")) ? 0 :
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit)),
				&from, &down, NONE, &collision) &&
			/* (a kept seam floor - h3_level.c marks it 0x80 - is not the made BSP's ground while he is
			inside a loaded BSP's clusters across it: that BSP's own floor is. HALO_H3_SEAM_FLOOR_SWITCH=0: as before) */
			!(collision.type == _collision_result_structure && (collision.flags & 0x80) &&
				!(HALO_ENV_TICK("HALO_H3_SEAM_FLOOR_SWITCH") && !atoi(HALO_ENV_TICK("HALO_H3_SEAM_FLOOR_SWITCH")))))
		{
			h3s.outside_checks = 0;
			return;
		}
		if (location.cluster_index != NONE && collision.type == _collision_result_structure && (collision.flags & 0x80) && h3s.outside_checks == 0)
			run_event("seam", "the player at %.1f %.1f %.1f stands on BSP %ld's kept seam floor (z %.2f) inside BSP %ld's clusters: that BSP's "
				"floor is his", point->x, point->y, point->z, installed, collision.point.z, bsp);
	}
	if (!h3s.outside_checks)
		h3s.outside_bsp = bsp;
	if (++h3s.outside_checks < 3)
		return;
	h3s.outside_checks = 0;
	/* (a place where that BSP was found to have no floor under him - switched to and back -: not again
	while he stays near it) */
	if (parts_switch_refused_here(bsp, point))
		return;
	state = h3_level_part_request(bsp);
	if (state != PART_READY_STATE && state != PART_FAILED_STATE)
	{
		/* (not made yet: made next - before the zone set's others still queued -, the worker's finish waited for -
		the game stops for it) */
		state = h3_level_part_request_urgent(bsp);
		unsigned long long began = vita_host_time_us() / 1000ULL;

		platform_log("h3 parts: the player at %.2f %.2f %.2f is in structure BSP %ld, its part not made yet: waited for", point->x, point->y,
			point->z, bsp);
		while ((state = h3_level_part_request(bsp)) != PART_READY_STATE && state != PART_FAILED_STATE &&
			vita_host_time_us() / 1000ULL - began < 120000)
		{
			Sleep(5);
		}
		platform_log("h3 parts: structure BSP %ld's part waited for %lu ms: %s (state %d)", bsp,
			(unsigned long)(vita_host_time_us() / 1000ULL - began), state == PART_READY_STATE ? "ready" : "not made", state);
	}
	if (state == PART_READY_STATE)
	{
		parts_switch_walked(bsp, installed, point);
		return;
	}
	/* (it cannot be made: the level made again on it, as before) */
	{
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;
		float facing = object ? atan2f(object->object.forward.j, object->object.forward.i) : 0.0f;

		platform_log("h3 campaign: the player at %.2f %.2f %.2f is in structure BSP %ld (its part not made): the level made again on it",
			point->x, point->y, point->z, bsp);
		h3_level_parts_stop();
		h3_level_segment_request(h3s.map, bsp, p, facing);
		h3s.switching = TRUE;
		h3s.segments++;
		h3s.remakes++;
		main_set_map_name(h3s.scenario_path);
	}
}

/* the player has walked into another structure BSP of the mission: the
level is made again on it, the player where he stands (h3_level.c) */
static void segment_check(real_point3d const *point)
{
	float p[3];
	long bsp, made = h3_level_made_bsp();
	char const *setting = HALO_ENV_TICK("HALO_H3_SEGMENTS");

	long k;

	/* (where he last stood inside the level - in a cluster of the BSP in, a floor under his feet -, every
	half second) */
	if (h3s.clock % 15 == 0)
	{
		struct location location;
		struct collision_result hit;
		real_point3d from = *point;

		from.z += 0.5f;
		scenario_location_from_point(&location, &from);
		if (location.cluster_index != NONE && floor_probe(point, 1.0f, TRUE, FALSE, &hit))
			h3s.inside = *point, h3s.inside.z += 0.1f, h3s.inside_valid = TRUE, h3s.inside_bsp = h3_level_parts_installed();
	}
	/* (a zone set's trigger volume entered - not stood in -: that set) */
	for (k = 0; k < h3s.zone_set_volume_count; k++)
	{
		boolean inside = volume_holds(h3s.zone_set_volumes[k].volume, point);

		/* (a volume the scripts turned off switches nothing) */
		if (h3s.zone_set_volumes[k].disabled)
			inside = FALSE;
		if (inside && !h3s.zone_set_volumes[k].inside)
		{
			h3s.zone_set_volumes[k].ever = TRUE;
			h3s.zone_set_volumes[k].entered_clock = h3s.clock;
			zone_set_switch(h3s.zone_set_volumes[k].zone_set, "its trigger volume");
		}
		h3s.zone_set_volumes[k].inside = inside;
	}
	if ((setting && !atoi(setting)) || made == NONE || h3s.switching || h3s.zone_set == NONE)
		return;
	/* (a mission made in parts switches its structure BSPs in play: parts_switch_check) */
	if (h3_level_parts_on())
	{
		parts_switch_check(point);
		return;
	}
	p[0] = point->x;
	p[1] = point->y;
	p[2] = point->z + 0.3f;
	/* (of the BSPs the zone set loads) */
	bsp = h3_level_point_bsp(p, h3s.zone_set_bsps[h3s.zone_set]);
	/* (three ticks in a row in another BSP's cluster - where he was at the
	first of them is where he stands in the level made for it: past the made
	BSP's edge there is no ground under him) */
	if (bsp == NONE || bsp == made || (h3s.outside_checks > 0 && bsp != h3s.outside_bsp))
	{
		h3s.outside_checks = 0;
		return;
	}
	/* (the made BSP kept while he is in one of its clusters with its floor within 4 units under him -
	the parts' seam rule (parts_switch_check) for a mission made a BSP at a time. On 100 the other BSP's cluster bounds reach
	over the made one's ground: the level was made again on BSP 2 where BSP 2 has no floor under him (every run at 244 s),
	and five times in 80 s between BSP 2 and 3 around lock A. HALO_H3_REMAKE_SEAM_FLOOR=0: at the other's bounds, as before)
	(OFF by default now. The hold kept BSP 0 at the beach's far end and the player met its
	wall: no way into cell A but a nav assist (at 258 s, hold on). With it off the level is made again on BSP 2 there,
	the start put on BSP 2's floor beside him (the wide ground rule, 0.4 up), and he walked into vol_cell_a_start at 282 s
	HALO_H3_REMAKE_SEAM_FLOOR=1: the hold, as before) */
	if (HALO_ENV_TICK("HALO_H3_REMAKE_SEAM_FLOOR") && atoi(HALO_ENV_TICK("HALO_H3_REMAKE_SEAM_FLOOR")))
	{
		struct location location;
		struct collision_result collision;
		real_point3d from = *point;
		real_vector3d down = { 0.0f, 0.0f, -4.0f };

		from.z += 0.5f;
		scenario_location_from_point(&location, &from);
		if (location.cluster_index != NONE &&
			collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
				FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit), &from, &down, NONE, &collision))
		{
			static long told = -1000;

			if (h3s.clock - told > 300 || h3s.clock < told)
				run_event("seam", "the player at %.1f %.1f %.1f is inside structure BSP %ld's cluster bounds but stands in BSP %ld's cluster %d on its "
					"floor (z %.2f): BSP %ld kept", point->x, point->y, point->z, bsp, made, (int)location.cluster_index, collision.point.z, made);
			told = h3s.clock;
			h3s.outside_checks = 0;
			h3s.remake_holds++;
			return;
		}
	}
	/* (a run on 100 at 524.5 s - made again on BSP 3 at lock A's entry door, put on the opening door,
	carried up into BSP 2's bounds and made again on BSP 2 1.1 s later with no ground under him. The level is not made again
	on the BSP it was just made from within 5 s of that, while the made one has a floor within 4 units under him (structure,
	or an object that is not a machine). HALO_H3_REMAKE_BACK_HOLD=0: as before) */
	if (bsp == h3s.remake_from && h3s.remake_clock && h3s.clock - h3s.remake_clock < 150 && h3s.clock >= h3s.remake_clock &&
		!(HALO_ENV_TICK("HALO_H3_REMAKE_BACK_HOLD") && !atoi(HALO_ENV_TICK("HALO_H3_REMAKE_BACK_HOLD"))))
	{
		struct collision_result floor;
		real_point3d feet = *point;
		boolean held = floor_probe(&feet, 4.0f, TRUE, FALSE, &floor) &&
			!(floor.type == _collision_result_object && object_try_and_get(floor.object_index) &&
				object_get(floor.object_index)->object.type == _object_type_machine);

		if (held)
		{
			if (h3s.remakes_back_refused++ < 40)
				run_event("seam", "the player at %.1f %.1f %.1f is in structure BSP %ld's bounds %.1f s after the level was made from it on BSP %ld: "
					"not made back (floor at z %.2f under him)", point->x, point->y, point->z, bsp, (h3s.clock - h3s.remake_clock) / 30.0f, made,
					floor.point.z);
			h3s.outside_checks = 0;
			return;
		}
	}
	/* (riding a platform - a level machine moving under him - the level is not made again
	until he steps off it, as the parts' switch already waits (parts_switch_check). 100's tower 1 lift: 3.5 s into the ride
	its shaft took him into BSP 4's clusters, the level was made again on BSP 4 with him at z 33.3 and the lift went on
	without him; the script found nobody at the top landing and sent it down. The machine is the made
	level's object either way; once it stops at the top the level is made on BSP 4 with him on the landing.
	HALO_H3_RIDE_HOLDS_REMAKE=0: as before) */
	if (!(HALO_ENV_TICK("HALO_H3_RIDE_HOLDS_REMAKE") && !atoi(HALO_ENV_TICK("HALO_H3_RIDE_HOLDS_REMAKE"))))
	{
		static long told_clock = -1000;
		struct h3d_machine const *ride = devices_player_platform();

		/* (while it moves: stopped - at the top landing - the level is made again on the BSP he is in, as he stands there;
		a run on 100 held at the top on the stopped lift: BSP 3 has no floor beside it, so he never stepped off) */
		if (ride && ride->position != ride->wanted)
		{
			if (h3s.clock - told_clock > 300 || h3s.clock < told_clock)
				run_event("zone", "the player rides %s (%s) at %.1f %.1f %.1f into structure BSP %ld's clusters: the level is made again on "
					"it once the ride stops", ride->name >= 0 && ride->name < h3s.object_count ? h3s.objects[ride->name].name : "a platform",
					ride->tag, point->x, point->y, point->z, bsp);
			told_clock = h3s.clock;
			h3s.outside_checks = 0;
			return;
		}
	}
	if (!h3s.outside_checks)
	{
		memcpy(h3s.outside_point, p, sizeof(h3s.outside_point));
		h3s.outside_bsp = bsp;
	}
	if (++h3s.outside_checks < 3)
		return;
	memcpy(p, h3s.outside_point, sizeof(p));
	{
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;
		float facing = object ? atan2f(object->object.forward.j, object->object.forward.i) : 0.0f;

		platform_log("h3 campaign: the player at %.2f %.2f %.2f is in structure BSP %ld (this level is %ld): the level made again on it",
			point->x, point->y, point->z, bsp, made);
		h3s.remake_rider = devices_player_platform() != NULL && !(HALO_ENV_TICK("HALO_H3_RIDE_HOLDS_REMAKE") && !atoi(HALO_ENV_TICK("HALO_H3_RIDE_HOLDS_REMAKE")));
		h3s.remake_from = made;
		h3s.remake_clock = h3s.clock;
		h3_level_segment_request(h3s.map, bsp, p, facing);
		h3s.switching = TRUE;
		h3s.outside_checks = 0;
		h3s.segments++;
		h3s.remakes++;
		main_set_map_name(h3s.scenario_path);
	}
}

/* (HALO_H3_AI_DEBUG=2) every other biped's vitality, and whether a vector
through its middle from 1.5 units in front meets it */
static void bipeds_debug(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long player = local_player_get_player_index(0);
	long player_unit = player != NONE ? player_get(player)->unit_index : NONE;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real_point3d from;
		real_vector3d vector;
		struct collision_result collision;
		boolean hit;

		if (iterator.index == player_unit)
		{
			/* (what the characters did to the player: read with the deathless cheat off) */
			platform_log("h3 campaign: the player at %.2f %.2f %.2f: body %.2f, shield %.2f", object->object.position.x, object->object.position.y,
				object->object.position.z, object->object.body_vitality, object->object.shield_vitality);
			continue;
		}
		from = object->object.position;
		from.x += 1.5f;
		from.z += 0.4f;
		vector.i = -3.0f;
		vector.j = 0.0f;
		vector.k = 0.0f;
		hit = collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_bipeds_bit) |
			FLAG(_collision_test_front_facing_surfaces_bit), &from, &vector, player_unit, &collision);
		platform_log("h3 campaign: biped %08lx %s at %.2f %.2f %.2f: body %.2f of %.0f, shield %.2f of %.0f; a vector through it %s (node %d)",
			(unsigned long)iterator.index, tag_get_name(object->definition_index), object->object.position.x, object->object.position.y,
			object->object.position.z, object->object.body_vitality, object->object.maximum_body_vitality, object->object.shield_vitality,
			object->object.maximum_shield_vitality, hit && collision.type == _collision_result_object ?
			(collision.object_index == iterator.index ? "meets it" : "meets another object") : hit ? "meets the structure" : "meets nothing",
			hit ? (int)collision.node_index : -1);
	}
}

/* (whether wait_volume answers a zone-set wait with that set's volume - the walker's last resort, after every plain
volume wait: t29-020 went for zone_set:020_00_01_encounter through cave_a_door_command, shut, for 700 s) */
static boolean wait_volume_zone_sets;

/* the first trigger volume an expression tests the players in that was not walked to yet (NONE) */
static long wait_volume(unsigned long datum, unsigned char const *walked, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 12 || !expression_is_group(e))
		return NONE;
	function = group_function(e, &argument);
	if (function == _h3s_volume_test_players)
	{
		unsigned char const *volume = expression_at(argument);
		long index = volume ? (long)(short)(get32(volume + 0x10) & 0xFFFF) : NONE;

		return index >= 0 && index < h3s.volume_count && !walked[index] ? index : NONE;
	}
	/* (a wait on the current zone set being N - 020's 020_04_hangar_a: (= (current_zone_set_fully_active)
	2) - is a wait on the player being in an enabled trigger volume of zone set N: that volume. t27-020 stood 4 units off
	zone_set:020_01_03_encounter from 405 s, goal none, once set 9's and 3's volumes stayed off. HALO_H3_PLAY_ZONE_WAIT=0: not) */
	if (wait_volume_zone_sets && (function == _h3s_equal || function == _h3s_greater_equal) && argument != 0xFFFFFFFFUL && expression_at(argument) &&
		!(HALO_ENV_TICK("HALO_H3_PLAY_ZONE_WAIT") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_ZONE_WAIT"))))
	{
		unsigned long first = argument, second = expression_next(expression_at(argument)), constant = NONE;
		unsigned long inner;
		float n;
		long k;

		if (expression_is_group(expression_at(first)) && group_function(expression_at(first), &inner) == _h3s_current_zone_set)
			constant = second;
		else if (second != 0xFFFFFFFFUL && expression_at(second) && expression_is_group(expression_at(second)) &&
			group_function(expression_at(second), &inner) == _h3s_current_zone_set)
			constant = first;
		if (constant != (unsigned long)NONE && constant != 0xFFFFFFFFUL && evaluate(constant, &n, depth + 1) &&
			(long)n != h3s.zone_set)
		{
			for (k = 0; k < h3s.zone_set_volume_count; k++)
				if (h3s.zone_set_volumes[k].zone_set == (long)n && !h3s.zone_set_volumes[k].disabled &&
					!h3s.zone_set_volumes[k].inside && !walked[h3s.zone_set_volumes[k].volume])
					return h3s.zone_set_volumes[k].volume;
		}
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		long found = wait_volume(argument, walked, depth + 1);

		if (found != NONE)
			return found;
	}
	return NONE;
}

/* (the harness) a device a waiting script tests the position of, which the
scripts never set and which has a placement: the door or switch to go to */
/* (the harness) whether a wait's expression tests the player in a vehicle
(wanted _h3s_unknown) or calls the function wanted */
static boolean wait_mentions_function(unsigned long datum, short wanted, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 12 || !expression_is_group(e))
		return FALSE;
	function = group_function(e, &argument);
	if (wanted == _h3s_unknown ? function == _h3s_vehicle_test_seat || function == _h3s_unit_in_vehicle || function == _h3s_any_players_in_vehicle :
		function == wanted)
		return TRUE;
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		if (wait_mentions_function(argument, wanted, depth + 1))
			return TRUE;
	}
	return FALSE;
}

static boolean wait_mentions_vehicle(unsigned long datum, int depth)
{
	return wait_mentions_function(datum, _h3s_unknown, depth);
}

static long wait_device(unsigned long datum, unsigned char const *walked, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 12 || !expression_is_group(e))
		return NONE;
	function = group_function(e, &argument);
	if (function == _h3s_device_get_position)
	{
		long index = expression_index(expression_at(argument));

		return index >= 0 && index < h3s.object_count && !h3s.device_known[index] && h3s.objects[index].has_position &&
			(h3s.objects[index].type == 7 || h3s.objects[index].type == 8) && !walked[index] ? index : NONE;
	}
	/* (a device group's value - 010's vs_dam_jail_rescue waits for (<= (device_group_get dg_cov_dam_generator) 0),
	which the player sets at dc_cov_dam_generator: a named, powered control of that group. a run on 010 stood 120 s, then forced) */
	if (function == _h3s_device_group_get)
	{
		long group = expression_index(expression_at(argument)), k;

		for (k = 0; group >= 0 && k < h3dk.count; k++)
		{
			long name = h3dk.c[k].name;

			if (h3dk.c[k].position_group == group && devices_control_powered(k) && name >= 0 && name < h3s.object_count &&
				h3s.objects[name].has_position && !walked[name])
				return name;
		}
		return NONE;
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		long found = wait_device(argument, walked, depth + 1);

		if (found != NONE)
			return found;
	}
	return NONE;
}

/* (a test's, HALO_H3_AI_AUTOWALK=ticks) the player put on the ground in the
next trigger volume a script waits for him in, every so many ticks: a
mission's encounters walked through with no one playing */
static void autowalk(void)
{
	static unsigned char walked[H3S_MAXIMUM_VOLUMES];
	static long walked_for;
	char const *setting = HALO_ENV_TICK("HALO_H3_AI_AUTOWALK");
	long every = setting ? atol(setting) : 0, i, volume = NONE, by = NONE;
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	static boolean met;

	if (h3s.clock <= 1)
		met = FALSE;
	/* (HALO_H3_AI_AUTOWALK_MEET=distance: once a squad that is not the
	player's side is placed, the player stood that far from its first starting
	location, on the ground, and the walk ended - a fight to look at) */
	if (every > 0 && unit != NONE && !h3s.switching && !met && HALO_ENV_TICK("HALO_H3_AI_AUTOWALK_MEET"))
	{
		struct scenario *scenario = global_scenario_get();
		float distance = (float)atof(HALO_ENV_TICK("HALO_H3_AI_AUTOWALK_MEET"));

		for (i = 0; i < h3s.squad_count && !met; i++)
		{
			struct h3s_squad const *q = &h3s.squads[i];
			struct encounter_definition *encounter;
			struct squad_definition *squad;
			struct actor_starting_location *location;
			real_point3d from, place, top;
			real_vector3d down, forward, up;
			struct collision_result collision;
			float dx, dy, d;

			if (!q->placed || q->spawned < 2 || q->encounter == NONE || !scenario || q->encounter >= scenario->ai_encounters.count)
				continue;
			encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, q->encounter, struct encounter_definition);
			if (encounter->team_index == CE_TEAM_HUMAN || encounter->team_index == CE_TEAM_PLAYER || encounter->squads.count < 1)
				continue;
			squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, 0, struct squad_definition);
			if (squad->starting_locations.count < 1)
				continue;
			location = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, 0, struct actor_starting_location);
			object_get_origin(unit, &from);
			dx = from.x - location->position.x;
			dy = from.y - location->position.y;
			d = sqrtf(dx * dx + dy * dy);
			if (d < 0.01f)
				dx = 1.0f, dy = 0.0f, d = 1.0f;
			place = location->position;
			place.x += distance * dx / d;
			place.y += distance * dy / d;
			/* (a test's: HALO_H3_AI_AUTOWALK_MEET_AT=x,y,z - the place given, facing the squad) */
			if (HALO_ENV_TICK("HALO_H3_AI_AUTOWALK_MEET_AT") &&
				sscanf(HALO_ENV_TICK("HALO_H3_AI_AUTOWALK_MEET_AT"), "%f,%f,%f", &place.x, &place.y, &place.z) == 3)
			{
				dx = place.x - location->position.x;
				dy = place.y - location->position.y;
				d = sqrtf(dx * dx + dy * dy);
				if (d < 0.01f)
					dx = 1.0f, dy = 0.0f, d = 1.0f;
			}
			top = place;
			top.z += 2.0f;
			down.i = down.j = 0.0f;
			down.k = -8.0f;
			if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE,
				&collision))
			{
				place = collision.point;
			}
			place.z += 0.15f;
			forward.i = -dx / d;
			forward.j = -dy / d;
			forward.k = 0.0f;
			up.i = up.j = 0.0f;
			up.k = 1.0f;
			object_set_position(unit, &place, &forward, &up);
			met = TRUE;
			platform_log("h3 campaign: autowalk: the player stood %.1f from %s at %.2f %.2f %.2f: the walk ends", distance, q->name, place.x,
				place.y, place.z);
		}
	}
	if (every < 1 || unit == NONE || h3s.switching || met || (h3s.clock % every) != 0)
		return;
	if (walked_for != h3s.segments + 1 && h3s.clock <= every)
	{
		memset(walked, 0, sizeof(walked));
		walked_for = h3s.segments + 1;
	}
	for (i = 0; i < h3s.script_count && volume == NONE; i++)
	{
		struct h3s_script const *t = &h3s.scripts[i];

		if (t->running && t->pc >= 0 && t->pc < h3s.step_count && h3s.steps[t->pc].kind == _step_wait &&
			/* (the encounters' own scripts: not the dialogue's, music's and markers') */
			strncmp(t->name, "md_", 3) && strncmp(t->name, "music", 5) && strncmp(t->name, "nav_", 4) && strncmp(t->name, "obj_", 4))
		{
			volume = wait_volume((unsigned long)h3s.steps[t->pc].a, walked, 0);
			by = i;
		}
	}
	if (volume == NONE)
		return;
	walked[volume] = TRUE;
	{
		struct h3s_volume const *v = &h3s.volumes[volume];
		real_point3d top, place;
		real_vector3d down;
		struct collision_result collision;
		int k;
		float centre[3];

		for (k = 0; k < 3; k++)
			centre[k] = v->corner[k] + 0.5f * v->extents[0] * v->forward[k] + 0.5f * v->extents[1] * v->left[k] + (v->extents[2] - 0.2f) * v->up[k];
		top.x = centre[0];
		top.y = centre[1];
		top.z = centre[2];
		down.i = down.j = 0.0f;
		down.k = -(v->extents[2] + 6.0f);
		place = top;
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE,
			&collision))
		{
			place = collision.point;
			place.z += 0.15f;
		}
		object_set_position(unit, &place, NULL, NULL);
		platform_log("h3 campaign: autowalk: the player to %s (%.2f %.2f %.2f), which %s waits for", v->name, place.x, place.y, place.z,
			h3s.scripts[by].name);
	}
}

/* ---------- private code: the playthrough harness

HALO_H3_RUN=fast[:seconds] - a mission played with no one at the pad (as
"@h2run fast" plays a Halo 2 one): the player cannot die and has endless
ammunition, faces and shoots what he sees; every 1.5 s a step:
- enemies within 30 units: 8 s of fight, then they are killed;
- else the player is put in the nearest trigger volume a waiting script
  tests him in (an encounter's own before the mission's main thread's next;
  a volume in a structure BSP the zone set does not load has the next zone
  set that loads it switched to: an "assist");
- else the enemy squads a script waits to be few are killed;
- else, the scripts having called game_won, the run ends: won;
- else, nothing having moved for 10 s, the wait that has stood longest is
  passed ("forced").
A wait on what the walker has no answer for (the player in a vehicle's
seat, a device's position, a global a command script sets) passes at once
in play; in a run it stands in the encounters' scripts until its own
timeout or a forced step passes it, so the run's count of forced waits is
the count of things the mission waits for that do not happen here yet
(HALO_H3_RUN_HOLD=0: passed at once, as in play).
The timeline is the game's log ("h3 run: .." lines), the summary its last
lines. HALO_H3_RUN_SHOTS=1: a screenshot of each fight. HALO_H3_RUN_PASSIVE=1:
the player does not shoot. */

extern char halo_screenshot_name[64];
void player_control_aim_test_command(char const *arguments);

static void volume_centre(long volume, float height, real_point3d *point)
{
	struct h3s_volume const *v = &h3s.volumes[volume];
	float c[3];
	int k;
	real_matrix4x3 const *frame;

	for (k = 0; k < 3; k++)
		c[k] = v->corner[k] + 0.5f * v->extents[0] * v->forward[k] + 0.5f * v->extents[1] * v->left[k] + height * v->extents[2] * v->up[k];
	point->x = c[0];
	point->y = c[1];
	point->z = c[2];
	/* (an attached volume's middle where its object's node is now) */
	if (volume_attached(volume, &frame) && frame)
	{
		real_point3d local = *point;

		matrix4x3_transform_point(frame, &local, point);
	}
}

/* the ground of the made structure BSP under a volume's middle (FALSE: none) */
static boolean volume_ground(long volume, real_point3d *place)
{
	struct h3s_volume const *v = &h3s.volumes[volume];
	real_point3d top;
	real_vector3d down;
	struct collision_result collision;

	volume_centre(volume, 1.0f, &top);
	top.z -= 0.2f;
	down.i = down.j = 0.0f;
	down.k = -(v->extents[2] + 6.0f);
	if (!collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down, NONE,
		&collision))
	{
		return FALSE;
	}
	*place = collision.point;
	place->z += 0.15f;
	return TRUE;
}

/* (the harness) a thread waiting on a constant - (sleep_until 0) -, not a beat */
static boolean run_wait_constant(struct h3s_script const *t)
{
	unsigned char const *e;

	if (!t->running || t->pc < 0 || t->pc >= h3s.step_count || h3s.steps[t->pc].kind != _step_wait)
		return FALSE;
	e = expression_at((unsigned long)h3s.steps[t->pc].a);
	return e && (get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE;
}

static boolean run_thread_counts(struct h3s_script const *t)
{
	/* (the encounters' own scripts: not the dialogue's, music's, markers', objectives' and housekeeping's) */
	/* (h3 campaign: nor the missions' housekeeping - 020's base_cleanup and
	base_disposable_ai, forced past by the harness in 020's first seconds,
	erased squads before their fights -, music, rumbles, nav points,
	reminders and easter eggs (020's own names: 020_music_01..)) */
	return strncmp(t->name, "md_", 3) && strncmp(t->name, "music", 5) && strncmp(t->name, "nav_", 4) && strncmp(t->name, "obj_", 4) &&
		strncmp(t->name, "gs_", 3) && !strstr(t->name, "cleanup") && !strstr(t->name, "disposable") && !strstr(t->name, "recycl") &&
		!strstr(t->name, "_management") && !strstr(t->name, "award") && !strstr(t->name, "skull") && !strstr(t->name, "music") &&
		!strstr(t->name, "rumble") && !strstr(t->name, "navpoint") && !strstr(t->name, "easter") && !strstr(t->name, "reminder") &&
		/* (ambient flocks - 030's sc_crash_flocks2 -, hints and
		prompts, and a wait on a plain value - (sleep_until 0), an idle loop:
		nothing to pass) */
		!strstr(t->name, "flock") && !strstr(t->name, "_hint") && !strstr(t->name, "prompt") && !run_wait_constant(t) &&
		/* (the betrayal watchers - 030's sc_elev_betrayal waits for
		the player to have turned the marines on himself: forced, the marines
		turned) */
		!strstr(t->name, "betrayal") &&
		/* (a continuous script - a watcher that runs again every tick: 020's evac_hangar_kill_player was
		forced in r2e-020 -, never mission progress) */
		t->type != 2;
}

/* the AI values an expression counts the living of */
static long wait_ai(unsigned long datum, unsigned long *values, long maximum, long count, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 12 || !expression_is_group(e))
		return count;
	function = group_function(e, &argument);
	if (function == _h3s_ai_living_count || function == _h3s_ai_task_count || function == _h3s_ai_living_fraction)
	{
		unsigned char const *ai = expression_at(argument);

		if (ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE && count < maximum)
			values[count++] = get32(ai + 0x10);
		return count;
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
		count = wait_ai(argument, values, maximum, count, depth + 1);
	return count;
}

static void play_summary_line(void);

static void run_summary_lines(char const *reason)
{
	long i, wanted = 0, created = 0, unmade = 0, vehicles = 0, running = 0, waiting = 0;
	char line[900];
	long length = 0;

	for (i = 0; i < h3s.squad_count; i++)
	{
		wanted += h3s.squads[i].wanted;
		created += h3s.squads[i].created;
		unmade += h3s.squads[i].wanted && !h3s.squads[i].created && !h3s.squads[i].vehicles;
		vehicles += h3s.squads[i].wanted && h3s.squads[i].vehicles;
	}
	for (i = 0; i < h3s.script_count; i++)
	{
		running += h3s.scripts[i].running;
		waiting += h3s.scripts[i].running && h3s.steps[h3s.scripts[i].pc].kind == _step_wait && h3s.scripts[i].waiting_since != NONE;
	}
	run_event("summary", "end: %s; game time %.0f s; beats %ld of %ld; squads: %ld in the mission, %ld named by ai_place, %ld placed by the "
		"scripts run, %ld of them created with characters (%ld actors), %ld vehicles' crews, %ld never created; zone set %ld; "
		"BSP changes %ld", reason, (double)h3s.clock / 30.0, h3s.beats, h3s.beats_total, h3s.squad_count, h3s.squads_named, wanted,
		created, h3s.placed_total, vehicles, unmade, h3s.zone_set, h3s.segments);
	run_event("summary", "harness: %ld moves, %ld fights, %ld killed near, %ld squad kills, %ld zone set assists, %ld forced waits (%ld of them on what is not known here), %ld rescues; "
		"waits passed %ld, by their own timeout %ld, not known here %ld; threads running %ld (%ld at a wait)",
		h3r.moves, h3r.fights, h3r.kills, h3r.squad_kills, h3r.zone_assists, h3r.forced, h3r.forced_unknown, h3r.rescues, h3s.waits_passed, h3s.waits_timed_out,
		h3s.unknown_waits, running, waiting);
	run_event("summary", "round 4: parameters bound %ld (unbound %ld); vehicles: crews seated %ld, Phantom bolts %ld, vignettes flown %ld; "
		"spare squads %ld, placed in other squads' encounters %ld (%ld lent by squads not in play, %ld given back)", h3s_parameters_bound, h3s_parameters_unbound, h3sv.crews_seated,
		h3sv.bolts_fired, h3sv.vignettes, h3s.spare_count, h3s.spares_placed, h3s.encounters_lent, h3s.spares_given_back);
	play_summary_line();
	for (i = 0; i < H3S_MAXIMUM_UNKNOWN_NAMES && h3s.unknown_names[i].name[0]; i++)
	{
		length += snprintf(line + length, sizeof(line) - (size_t)length, " %s:%ld", h3s.unknown_names[i].name, h3s.unknown_names[i].count);
		if (length > 700)
		{
			run_event("summary", "not known:%s", line);
			length = 0;
		}
	}
	if (length)
		run_event("summary", "not known:%s", line);
	for (i = 0; i < h3s.squad_count; i++)
	{
		if (h3s.squads[i].wanted && !h3s.squads[i].created && !h3s.squads[i].vehicles)
			run_event("summary", "never created: %s", h3s.squads[i].name);
	}
	for (i = 0; i < h3s.script_count; i++)
	{
		struct h3s_script const *t = &h3s.scripts[i];

		if (t->running && h3s.steps[t->pc].kind == _step_wait && t->waiting_since != NONE && run_thread_counts(t))
		{
			char text[220];

			expression_print((unsigned long)h3s.steps[t->pc].a, text, sizeof(text), 0);
			run_event("summary", "waiting: %s since %.0f s: %s", t->name, (double)t->waiting_since / 30.0, text);
		}
	}
	run_event("harness", "end: %s", reason);
	fflush(NULL);
}

static void run_summary(char const *reason)
{
	run_summary_lines(reason);
	exit(EXIT_SUCCESS);
}

/* the player put in a trigger volume (on its ground when it is in the made BSP) */
static void run_move(long unit, long volume, char const *why)
{
	/* (in a vehicle the harness put him in: out first - a seated unit is
	not moved by its position; the vehicle wait puts him back if it still
	stands) */
	if (object_try_and_get(unit) && object_get(unit)->object.parent_object_index != NONE)
	{
		unit_scripting_exit_vehicle(unit);
		h3r.in_vehicle_since = NONE;
	}
	real_point3d place, middle;
	float p[3];
	long made = h3_level_made_bsp(), any, loaded;
	boolean grounded;

	volume_centre(volume, 0.5f, &middle);
	p[0] = middle.x;
	p[1] = middle.y;
	p[2] = middle.z;
	any = h3_level_point_bsp(p, 0xFFFFFFFFUL);
	loaded = h3s.zone_set != NONE ? h3_level_point_bsp(p, h3s.zone_set_bsps[h3s.zone_set]) : NONE;
	if (loaded == NONE && any != NONE && any != made)
	{
		/* (a volume in a BSP the zone set does not load: the next zone set that does) */
		long z, chosen = NONE;

		for (z = h3s.zone_set + 1; z < h3s.zone_set_count && chosen == NONE; z++)
		{
			if (h3s.zone_set_bsps[z] & (1UL << any))
				chosen = z;
		}
		for (z = 0; z < h3s.zone_set_count && chosen == NONE; z++)
		{
			if (h3s.zone_set_bsps[z] & (1UL << any))
				chosen = z;
		}
		if (chosen != NONE)
		{
			h3r.zone_assists++;
			run_event("assist", "zone set %ld (%s) for %s in structure BSP %ld", chosen, h3s.zone_set_names[chosen], h3s.volumes[volume].name, any);
			zone_set_switch(chosen, "the harness");
		}
	}
	/* (clusters of two BSPs can hold one point: the made one first) */
	if (loaded == made)
		any = made;
	grounded = (any == made || any == NONE) && volume_ground(volume, &place);
	if (!grounded && any == NONE)
	{
		/* (in no structure BSP and over no ground: a volume outside the level - not stood in) */
		run_event("move", "%s is in no structure BSP and over no ground: not stood in", h3s.volumes[volume].name);
		return;
	}
	/* (the ground found is not in the volume - a floor under or over it: its middle, to fall through it) */
	if (grounded)
	{
		real_point3d feet = place;

		feet.z += 0.2f;
		if (!volume_holds(volume, &feet))
			grounded = FALSE;
	}
	/* (the ground found is not in the volume - a floor under it: its middle, to fall into it) */
	if (grounded)
	{
		real_point3d feet = place;

		feet.z += 0.2f;
		if (!volume_holds(volume, &feet))
			grounded = FALSE;
	}
	if (!grounded)
		place = middle;
	/* (in the made BSP with no ground found in the volume - the nav assist dropped him in mid-air
	over 120's valley and at 010's jungle (deaths that were the harness's) -: the ground under its middle within 30 units,
	where there is one in a cluster. HALO_H3_ASSIST_GROUND=0: as before) */
	/* (the second assist into the same volume - put on the ground under it the first time, he was not in it and
	110's tv_pr_02/03 took 19 assists in a row - drops him into its middle as before, logged as such) */
	static long last_ground_volume = NONE;

	if (!grounded && (any == made || any == NONE) && volume == last_ground_volume)
	{
		last_ground_volume = NONE;
		run_event("move", "%s: put on the ground under it last time and still not in it - dropped into its middle (the harness's)",
			h3s.volumes[volume].name);
	}
	else if (!grounded && (any == made || any == NONE) && !(HALO_ENV_TICK("HALO_H3_ASSIST_GROUND") && !atoi(HALO_ENV_TICK("HALO_H3_ASSIST_GROUND"))))
	{
		struct collision_result hit;
		struct location location;
		real_point3d top = middle;

		top.z += 1.0f;
		if (floor_probe(&top, 31.0f, TRUE, FALSE, &hit))
		{
			real_point3d on = hit.point;

			on.z += 0.3f;
			scenario_location_from_point(&location, &on);
			/* (a drop of up to 5 units into the volume is kept - he passes through it as he lands, unhurt -; a higher one
			puts him on the ground under it instead) */
			if (location.cluster_index != NONE && middle.z - hit.point.z > 5.0f)
			{
				place = hit.point;
				place.z += 0.05f;
				grounded = TRUE;
				run_event("move", "%s: no ground inside it - put on the ground under its middle (%.1f under)", h3s.volumes[volume].name, middle.z - place.z);
				last_ground_volume = volume;
			}
		}
	}
	object_set_position(unit, &place, NULL, NULL);
	h3r.target = place;
	h3r.target_volume = volume;
	h3r.pending_volume = !grounded && any != NONE && any != made ? volume : NONE;
	/* (a mission made in parts switches the installed part, not the made BSP - 120's assist into
	120_03_flood_attack was never put on the ground and fell 10.8 units to his death) */
	h3r.pending_made = h3_level_parts_on() ? h3_level_parts_installed() : made;
	h3r.moves++;
	h3r.last_move = h3s.clock;
	run_event("move", "the player to %s (%.1f %.1f %.1f%s), %s", h3s.volumes[volume].name, place.x, place.y, place.z,
		grounded ? "" : any != NONE && any != made ? ", another structure BSP" : ", no ground found", why);
}

/* the object made now for an Object Names index an attached volume names: a vehicle made for it, else a machine */
static long volume_attached_object(short name)
{
	long i;

	for (i = 0; i < h3sv.vehicle_count; i++)
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].named == name && vehicle_there(&h3sv.vehicles[i]))
			return h3sv.vehicles[i].object;
	for (i = 0; i < h3d.count; i++)
		if (h3d.machines[i].name == name && h3d.machines[i].object != NONE)
			return h3d.machines[i].object;
	/* (a giant's: 040's Scarab is made by (ai_place scarab) - its starting location names its body scarab_giant.
	The giant made for that body (giant_of_name), not the first giant) */
	if ((i = giant_of_name(name)) != NONE && vehicle_there(&h3sv.vehicles[i]))
		return h3sv.vehicles[i].object;
	return NONE;
}

#include "h3_campaign_play.inc"

static void run_update(void)
{
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	long i;
	real_point3d here;

	if (!h3r.mode)
	{
		char const *setting = HALO_ENV_TICK("HALO_H3_RUN");

		if (h3r.began || !setting || (strncmp(setting, "fast", 4) && strncmp(setting, "play", 4) && strncmp(setting, "hold", 4)))
		{
			h3r.began = TRUE;
			return;
		}
		/* (HALO_H3_RUN=play: h3_campaign_play.inc - walked, nothing forced until a stall. HALO_H3_RUN=hold: the player stays
		where he starts and fights - a Firefight test -, nothing else) */
		h3r.mode = !strncmp(setting, "play", 4) ? 2 : !strncmp(setting, "hold", 4) ? 3 : 1;
		h3r.limit = (setting[4] == ':' ? atol(setting + 5) : h3r.mode == 2 ? 7200 : 2700) * 30;
		h3r.shots = HALO_ENV_TICK("HALO_H3_RUN_SHOTS") && atoi(HALO_ENV_TICK("HALO_H3_RUN_SHOTS"));
		h3r.passive = HALO_ENV_TICK("HALO_H3_RUN_PASSIVE") && atoi(HALO_ENV_TICK("HALO_H3_RUN_PASSIVE"));
		h3r.hold = !HALO_ENV_TICK("HALO_H3_RUN_HOLD") || atoi(HALO_ENV_TICK("HALO_H3_RUN_HOLD"));
		h3r.enemies_since = h3r.pending_volume = h3r.target_volume = h3r.in_vehicle_since = NONE;
		h3r.last_cheat = -100000;
		run_event("harness", "mission %s: %s, limit %ld s; %ld scripts, %ld beats (dormant scripts some wake names), %ld squads (%ld named by "
			"ai_place), %ld trigger volumes, %ld zone sets", h3s.map, h3r.mode == 2 ? "play" : h3r.mode == 3 ? "hold" : "fast", h3r.limit / 30, h3s.script_count, h3s.beats_total, h3s.squad_count,
			h3s.squads_named, h3s.volume_count, h3s.zone_set_count);
		/* (the run's switches first - every HALO_H3_* / HALO_STATE_* set in the environment) */
		{
			extern char **environ;
			char text[900];
			size_t used = 0;
			char **e;

			text[0] = 0;
			for (e = environ; e && *e; e++)
				if ((!strncmp(*e, "HALO_H3_", 8) || !strncmp(*e, "HALO_STATE_", 11) || !strncmp(*e, "HALO_AI", 7)) && used + strlen(*e) + 2 < sizeof(text))
					used += (size_t)snprintf(text + used, sizeof(text) - used, "%s%s", used ? " " : "", *e);
			run_event("harness", "settings: %s", text[0] ? text : "(none)");
		}
	}
	/* (HALO_H3_RUN_CHAIN: the next mission begun - the harness's counts begin again) */
	if (h3r.chained_map[0] && strcmp(h3r.chained_map, h3s.map))
	{
		int shots = h3r.shots, passive = h3r.passive, hold = h3r.hold;
		long limit = h3r.limit;

		int mode = h3r.mode;

		memset(&h3r, 0, sizeof(h3r));
		h3r.mode = mode;
		h3r.began = TRUE;
		h3r.shots = shots, h3r.passive = passive, h3r.hold = hold, h3r.limit = limit;
		h3r.enemies_since = h3r.pending_volume = h3r.target_volume = h3r.in_vehicle_since = NONE;
		h3r.last_cheat = -100000;
		run_event("harness", "mission %s (chained): %ld scripts, %ld beats, %ld squads", h3s.map, h3s.script_count, h3s.beats_total,
			h3s.squad_count);
	}
	if (h3r.mode == 2)
		play_death_watch(unit);
	if (unit == NONE || h3s.switching || !object_try_and_get(unit))
		return;
	/* (again in each structure BSP's level: the player there is a new one) */
	if (h3s.clock - h3r.last_cheat >= 300 || h3s.clock < h3r.last_cheat)
	{
		h3r.last_cheat = h3s.clock;
		/* (HALO_H3_PLAY_DEATHLESS=0 - a player who can die, for the deaths and reverts; the ammo stays) */
		if (!(HALO_ENV_TICK("HALO_H3_PLAY_DEATHLESS") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DEATHLESS"))))
			hs_compile_and_evaluate("cheat_deathless_player 1");
		hs_compile_and_evaluate("cheat_infinite_ammo 1");
	}
	if (h3s.progress != h3r.last_progress)
	{
		h3r.last_progress = h3s.progress;
		h3r.last_progress_clock = h3s.clock;
	}
	if (h3s.clock >= h3r.limit)
		run_summary("the limit");
	/* (the fight: the nearest seen enemy faced and shot at, as Halo 2's harness) */
	if (!h3r.passive && (h3r.mode == 1 || h3r.mode == 3))
	{
		if (h3s.clock % 60 == 0)
			player_control_aim_test_command((h3s.clock / 60) % 10 == 5 ? "near fight" : "face visible fight");
		else if (h3s.clock % 60 == 1)
			player_control_aim_test_command("pad 0 0 0 0 1 55 fight");
	}
	if (h3r.mode == 3)
		return;
	/* (the clock went back - a death's revert to a checkpoint -:
	the harness's own times with it; before, it stood idle until the clock
	caught up with them again, a minute of the mission's time) */
	if (h3s.clock < h3r.last_step || h3s.clock < h3r.last_move || h3s.clock < h3r.last_progress_clock)
	{
		h3r.last_step = h3s.clock - 45;
		h3r.last_move = h3s.clock - 60;
		h3r.last_progress_clock = h3s.clock;
		if (h3r.enemies_since > h3s.clock)
			h3r.enemies_since = NONE;
		if (h3r.in_vehicle_since > h3s.clock)
			h3r.in_vehicle_since = h3s.clock;
	}
	/* (a move into another structure BSP arrived: onto its ground. Looked at every tick - at the 1.5 s step he had
	already fallen - and by the installed part in a mission made in parts) */
	if (h3r.pending_volume != NONE && (h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp()) != h3r.pending_made)
	{
		real_point3d place;

		if (volume_ground(h3r.pending_volume, &place))
		{
			object_set_position(unit, &place, NULL, NULL);
			h3r.target = place;
			run_event("move", "arrived in structure BSP %ld: on the ground of %s (%.1f %.1f %.1f)", h3_level_made_bsp(),
				h3s.volumes[h3r.pending_volume].name, place.x, place.y, place.z);
		}
		else
			run_event("move", "arrived in structure BSP %ld: no ground found under %s", h3_level_made_bsp(), h3s.volumes[h3r.pending_volume].name);
		h3r.pending_volume = NONE;
		h3r.last_move = h3s.clock;
		if (h3r.mode != 2)
			return;
	}
	/* (play mode: walked each tick; the mission's end as below) */
	if (h3r.mode == 2)
	{
		if (!h3s.won)
			play_update(unit);
		else if (!(HALO_ENV_TICK("HALO_H3_RUN_CHAIN") && atoi(HALO_ENV_TICK("HALO_H3_RUN_CHAIN"))))
			run_summary("won");
		else if (!h3r.chained_for_won)
		{
			h3r.chained_for_won = TRUE;
			snprintf(h3r.chained_map, sizeof(h3r.chained_map), "%s", h3s.map);
			run_summary_lines("won (the next mission follows)");
		}
		return;
	}
	if (h3s.clock - h3r.last_step < 45)
		return;
	h3r.last_step = h3s.clock;
	object_get_origin(unit, &here);
	/* (fallen out of the level: back where the last move put him) */
	if (h3r.target_volume != h3r_rescue_volume)
	{
		h3r_rescue_volume = h3r.target_volume;
		h3r_rescues_here = 0;
	}
	if (h3r.target_volume != NONE && here.z < h3r.target.z - 40.0f)
	{
		real_point3d place = h3r.target;

		volume_ground(h3r.target_volume, &place);
		object_set_position(unit, &place, NULL, NULL);
		h3r.rescues++;
		/* (the fork: the target kept for two more falls from it - 070's
		stairway dropped the player again after the first, to z -2000 and
		his death, and the level began again from the start) */
		if (++h3r_rescues_here >= 3)
		{
			h3r.target_volume = NONE;
			h3r_rescues_here = 0;
		}
		run_event("rescue", "the player fell to %.1f %.1f %.1f: put back at %.1f %.1f %.1f", here.x, here.y, here.z, place.x, place.y, place.z);
		return;
	}
	/* 1: the enemies near - fought for 8 s, then killed */
	{
		struct object_iterator iterator;
		struct object_datum *object;
		short team = object_get(unit)->object.owner_team_index;
		long near = 0, killed = 0;
		boolean kill = h3r.enemies_since != NONE && h3s.clock - h3r.enemies_since >= 240;
		char const *who = "";

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			int t;

			if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
				object->object.owner_team_index == CE_TEAM_PLAYER || object->object.owner_team_index == CE_TEAM_HUMAN ||
				!game_team_is_enemy(team, object->object.owner_team_index) ||
				distance_squared3d(&object->object.position, &here) > 30.0f * 30.0f)
				continue;
			for (t = 0; t < 64 && h3r.tried[t] != iterator.index; t++)
				;
			if (t < 64)
				continue;
			near++;
			who = tag_get_name(object->definition_index);
			if (strrchr(who, '\\'))
				who = strrchr(who, '\\') + 1;
			if (kill)
			{
				struct unit_datum *enemy = unit_get(iterator.index);
				short g;

				h3r.tried[h3r.tried_next++ % 64] = iterator.index;
				for (g = 0; g < NUMBER_OF_UNIT_GRENADE_TYPES; g++)
					enemy->unit.grenade_counts[g] = 0;
				unit_kill(iterator.index);
				killed++;
			}
		}
		if (near && !kill)
		{
			if (h3r.enemies_since == NONE)
			{
				h3r.enemies_since = h3s.clock;
				h3r.fights++;
				run_event("fight", "%ld enemies within 30 units (one a %s)", near, who);
			}
			else if (h3r.shots && h3r.fight_shot_for != h3r.enemies_since && h3s.clock - h3r.enemies_since >= 90 && !halo_screenshot_name[0] &&
				h3r.shot_count < 60)
			{
				h3r.fight_shot_for = h3r.enemies_since;
				snprintf(halo_screenshot_name, sizeof(halo_screenshot_name), "fight%02ld-%.20s", h3r.shot_count++, who);
			}
			return;
		}
		h3r.enemies_since = NONE;
		if (killed)
		{
			h3r.kills += killed;
			h3s.progress++;
			run_event("fight", "%ld enemies within 30 units killed after 8 s", killed);
			return;
		}
	}
	/* 1b: (h3_campaign_vehicles.inc) a script waiting 5 s on the player in a
	vehicle - vehicle_test_seat, unit_in_vehicle, any_players_in_vehicle -: he
	is put in the driver's seat of the nearest vehicle made here (within 60
	units); out again once nothing waits on it, so the moves below work.
	HALO_H3_RUN_VEHICLES=0: not */
	if (h3sv.on && !(HALO_ENV_TICK("HALO_H3_RUN_VEHICLES") && !atoi(HALO_ENV_TICK("HALO_H3_RUN_VEHICLES"))))
	{
		struct object_datum *player_object = object_get(unit);
		boolean wanted = FALSE;

		for (i = 0; i < h3s.script_count && !wanted; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];

			wanted = t->running && t->pc >= 0 && t->pc < h3s.step_count && h3s.steps[t->pc].kind == _step_wait && t->waiting_since != NONE &&
				h3s.clock - t->waiting_since >= 150 && run_thread_counts(t) && wait_mentions_vehicle((unsigned long)h3s.steps[t->pc].a, 0);
		}
		if (wanted && player_object->object.parent_object_index == NONE)
		{
			long vehicle = vehicle_nearest_drivable(&here, 60.0f);

			if (vehicle != NONE)
			{
				real_point3d at;

				object_get_origin(vehicle, &at);
				at.z += 1.0f;
				object_set_position(unit, &at, NULL, NULL);
				if (player_enter_vehicle(unit, vehicle))
				{
					h3sv.entered++;
					h3s.progress++;
					h3r.in_vehicle_since = h3s.clock;
					run_event("vehicle", "the player put in the %s at %.1f %.1f %.1f (a script waits on him in a vehicle)",
						tag_get_name(object_get(vehicle)->definition_index), at.x, at.y, at.z);
					return;
				}
			}
		}
		else if (!wanted && player_object->object.parent_object_index != NONE && h3r.in_vehicle_since != NONE &&
			h3s.clock - h3r.in_vehicle_since >= 150)
		{
			unit_scripting_exit_vehicle(unit);
			h3r.in_vehicle_since = NONE;
			run_event("vehicle", "the player out of the vehicle (nothing waits on it)");
		}
		/* (a script waiting 5 s on a giant's engine destroyed: the player put
		by the giant - h3_campaign_vehicles.inc's boarding -, every 5 s) */
		if (h3sv.giant_count && giants_standing() && h3s.clock - h3r.last_move >= 150)
		{
			for (i = 0; i < h3s.script_count; i++)
			{
				struct h3s_script const *t = &h3s.scripts[i];
				long k;

				if (!t->running || t->pc < 0 || t->pc >= h3s.step_count || h3s.steps[t->pc].kind != _step_wait || t->waiting_since == NONE ||
					h3s.clock - t->waiting_since < 150 || !wait_mentions_function((unsigned long)h3s.steps[t->pc].a, _h3s_target_destroyed, 0))
				{
					continue;
				}
				for (k = 0; k < h3sv.vehicle_count; k++)
				{
					struct h3sv_vehicle const *v = &h3sv.vehicles[k];
					real_point3d at, ground;

					if (!v->live || v->palette < H3SV_GIANT_FIRST)
						continue;
					at.x = v->position[0] + 4.0f, at.y = v->position[1], at.z = v->position[2] + 4.0f;
					/* (a test: HALO_H3_GIANT_DROP=n - the player let go n
					units over the giant's middle, to land on its deck - its
					collision - or fall through it) */
					if (HALO_ENV_TICK("HALO_H3_GIANT_DROP") && atof(HALO_ENV_TICK("HALO_H3_GIANT_DROP")) > 0.0)
					{
						struct collision_result hit;
						real_vector3d down = { 0.0f, 0.0f, -80.0f };
						int n;

						at.x = v->position[0], at.z = v->position[2] + (float)atof(HALO_ENV_TICK("HALO_H3_GIANT_DROP"));
						/* (rays down at the giant's middle and around it: what each meets) */
						for (n = 0; n < 5; n++)
						{
							real_point3d from = at;

							from.x += n == 1 ? 6.0f : n == 2 ? -6.0f : 0.0f;
							from.y += n == 3 ? 6.0f : n == 4 ? -6.0f : 0.0f;
							if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
								FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_vehicles_bit) |
								FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_bipeds_bit), &from, &down, NONE, &hit))
								run_event("giant", "a ray down from %.1f %.1f %.1f meets %s %lx at z %.1f", from.x, from.y, from.z,
									hit.type == _collision_result_structure ? "the structure" : hit.type == _collision_result_object ? "an object" : "media", (unsigned long)hit.object_index, hit.point.z);
							else
								run_event("giant", "a ray down from %.1f %.1f %.1f meets nothing", from.x, from.y, from.z);
						}
					}
					else if (ground_under(&at, &ground))
						at = ground;
					object_set_position(unit, &at, NULL, NULL);
					h3r.last_move = h3s.clock;
					run_event("move", "the player to the %s (%.1f %.1f %.1f), whose engine %s waits for", vehicle_short_name(v->palette), at.x, at.y,
						at.z, t->name);
					return;
				}
			}
		}
	}
	/* 2: the nearest trigger volume a waiting script tests the player in */
	if (h3s.clock - h3r.last_move < 60)
		return;
	{
		long best = NONE, by = NONE;
		float best_score = 0.0f;

		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			long volume;
			real_point3d middle;
			float score;

			if (!t->running || t->pc < 0 || t->pc >= h3s.step_count || h3s.steps[t->pc].kind != _step_wait || t->waiting_since == NONE ||
				!run_thread_counts(t))
				continue;
			volume = wait_volume((unsigned long)h3s.steps[t->pc].a, h3r.visited, 0);
			if (volume == NONE)
				continue;
			/* (a volume the mission kills or turns the player back in) */
			if (strstr(h3s.volumes[volume].name, "out_of_bounds") || strstr(h3s.volumes[volume].name, "kill") ||
				strstr(h3s.volumes[volume].name, "oob"))
			{
				h3r.visited[volume] = TRUE;
				continue;
			}
			volume_centre(volume, 0.5f, &middle);
			score = sqrtf(distance_squared3d(&middle, &here)) + (t->type == 0 ? 100000.0f : 0.0f);
			if (best == NONE || score < best_score)
				best = volume, best_score = score, by = i;
		}
		if (best != NONE)
		{
			char why[80];

			h3r.visited[best] = TRUE;
			snprintf(why, sizeof(why), "which %s waits for", h3s.scripts[by].name);
			run_move(unit, best, why);
			return;
		}
	}
	/* 2b: a door or switch a waiting script tests (device_get_position of a
	device the scripts never set): the player stood at it, if it is in the
	structure BSP made now. HALO_H3_RUN_DEVICES=0: not */
	if (!(HALO_ENV_TICK("HALO_H3_RUN_DEVICES") && !atoi(HALO_ENV_TICK("HALO_H3_RUN_DEVICES"))))
	{
		static unsigned char walked[H3S_MAXIMUM_DEVICES], tries[H3S_MAXIMUM_DEVICES];
		static long walked_for = -1;
		static char tries_for[64];
		long k;

		if (walked_for != h3s.segments)
			memset(walked, 0, sizeof(walked)), walked_for = h3s.segments;
		/* (a device gone to 3 times in a mission is not gone to
		again - 020's evac elevator: the move switched the BSP, the switch
		reset walked, and the harness went back and forth for ever) */
		if (strcmp(tries_for, h3s.map))
			memset(tries, 0, sizeof(tries)), snprintf(tries_for, sizeof(tries_for), "%s", h3s.map);
		for (k = 0; k < H3S_MAXIMUM_DEVICES; k++)
			if (tries[k] >= 3)
				walked[k] = TRUE;
		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			long device;
			float p[3];

			if (!t->running || t->pc < 0 || t->pc >= h3s.step_count || h3s.steps[t->pc].kind != _step_wait || t->waiting_since == NONE ||
				!run_thread_counts(t) || h3s.clock - t->waiting_since < 150)
				continue;
			device = wait_device((unsigned long)h3s.steps[t->pc].a, walked, 0);
			if (device == NONE)
				continue;
			walked[device] = TRUE;
			if (tries[device] < 255)
				tries[device]++;
			memcpy(p, h3s.objects[device].position, sizeof(p));
			/* (in a structure BSP of the level - a mission made in parts
			switches to its part as the player gets there, parts_switch_check -;
			one made whole: the made one) */
			{
				long at = h3_level_point_bsp(p, 0xFFFFFFFFUL);

				if (at == NONE || (!h3_level_parts_on() && at != h3_level_made_bsp()))
				{
					run_event("move", "%s (which %s waits for) is not in the structure BSP made now: not gone to", h3s.objects[device].name, t->name);
					continue;
				}
			}
			{
				real_point3d place;

				place.x = p[0], place.y = p[1], place.z = p[2] + 0.3f;
				object_set_position(unit, &place, NULL, NULL);
				h3r.moves++;
				h3r.last_move = h3s.clock;
				run_event("move", "the player to %s (%.1f %.1f %.1f), the device %s waits for", h3s.objects[device].name, p[0], p[1], p[2], t->name);
			}
			return;
		}
	}
	/* 3: the enemy squads a script waits to be few */
	{
		struct scenario *scenario = global_scenario_get();
		long squads_killed = 0;

		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			unsigned long values[16];
			long count, k, squad;

			if (!t->running || h3s.steps[t->pc].kind != _step_wait || t->waiting_since == NONE || h3s.clock - t->waiting_since < 240)
				continue;
			count = wait_ai((unsigned long)h3s.steps[t->pc].a, values, 16, 0, 0);
			for (k = 0; k < count; k++)
			{
				for (squad = 0; squad < h3s.squad_count; squad++)
				{
					struct h3s_squad const *q = &h3s.squads[squad];
					struct encounter_definition *encounter;

					if (!ai_value_names(values[k], squad) || !q->placed || q->encounter == NONE || !scenario ||
						q->encounter >= scenario->ai_encounters.count || squad_living(squad) < 1)
						continue;
					encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, q->encounter, struct encounter_definition);
					if (encounter->team_index == CE_TEAM_HUMAN || encounter->team_index == CE_TEAM_PLAYER)
						continue;
					ai_scripting_kill((long)q->encounter);
					squads_killed++;
					run_event("kill", "%s (%s waits for it to be few)", q->name, t->name);
				}
			}
		}
		if (squads_killed)
		{
			h3r.squad_kills += squads_killed;
			h3s.progress++;
			return;
		}
	}
	/* 4: the mission's end (HALO_H3_RUN_CHAIN=1: the next mission played on,
	loaded by mission_won_update) */
	if (h3s.won && !(HALO_ENV_TICK("HALO_H3_RUN_CHAIN") && atoi(HALO_ENV_TICK("HALO_H3_RUN_CHAIN"))))
		run_summary("won");
	else if (h3s.won)
	{
		if (!h3r.chained_for_won)
		{
			h3r.chained_for_won = TRUE;
			snprintf(h3r.chained_map, sizeof(h3r.chained_map), "%s", h3s.map);
			run_summary_lines("won (the next mission follows)");
		}
		return;
	}
	/* 5: nothing has moved for 10 s - the wait that has stood longest is passed */
	if (h3s.clock - h3r.last_progress_clock >= 300)
	{
		long oldest = NONE;

		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];

			if (t->running && h3s.steps[t->pc].kind == _step_wait && t->waiting_since != NONE && run_thread_counts(t) &&
				(oldest == NONE || t->waiting_since < h3s.scripts[oldest].waiting_since))
				oldest = i;
		}
		if (oldest == NONE)
			run_summary("nothing left: no encounter script waits for anything");
		{
			struct h3s_script *t = &h3s.scripts[oldest];
			char text[220];

			float value;
			boolean known;
			char const *what;
			long before_frame = h3s_frame_script;

			/* (its own static scripts' parameters: the thread's) */
			h3s_frame_script = oldest;
			known = evaluate((unsigned long)h3s.steps[t->pc].a, &value, 0);
			what = known ? NULL : unknown_name((unsigned long)h3s.steps[t->pc].a, 0);
			expression_print((unsigned long)h3s.steps[t->pc].a, text, sizeof(text), 0);
			h3s_frame_script = before_frame;
			run_event("forced", "%s, waiting since %.0f s (%s%s): %s", t->name, (double)t->waiting_since / 30.0,
				known ? "false" : "not known here: ", known ? "" : what ? what : "a value", text);
			h3r.forced_unknown += !known;
			t->waiting_since = NONE;
			t->wait_deadline = 0;
			t->pc++;
			h3r.forced++;
			h3s.progress++;
			h3r.last_progress_clock = h3s.clock;
		}
	}
}


/* ---------- a mission made in parts (h3_level_parts.inc): its structure
BSPs' objects, made as a part is put in and deleted as it goes out */

boolean h3_level_part_object(long definition_index);
void h3_level_part_left(long deleted);
long h3_level_part_placements_pending(void);
boolean h3_level_part_placement(long i, long *definition, float position[3], float angles[3], boolean *device);
long h3_level_parts_installed(void);

/* (scenario.c, before the old structure BSP is let go) its part's objects -
their kinds are its tags - deleted */
void h3_level_structure_bsp_leaving(short to)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long deleted = 0;

	(void)to;
	if (h3_level_parts_installed() == NONE)
		return;
	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		/* (at once: a deletion waits for the tick's end, by which the next
		part's tags lie where their kinds were) */
		if (h3_level_part_object(object->definition_index))
		{
			object_delete_immediately(iterator.index);
			deleted++;
		}
	}
	h3_level_part_left(deleted);
}

/* ---------- items lying in a structure BSP not put in

A mission made in parts has one structure BSP in at a time. A weapon or equipment lying where the new one has no floor
(on Crow's Nest's floor of BSP 0, the player gone into BSP 5; on a part's scenery, deleted with the part) woke there
and fell out of the world, on every machine, and was gone when its BSP came back. Now, as a BSP is loaded and before
the objects are connected to it (h3_level_parts_loaded), an item lying still (at rest, or woken as the part's object it
lay on went with its part) that does not lie on a floor of the new BSP is left out of the map - kept as it lies, not
drawn, not moved -, and marked with the BSP it lay in. A floor the test meets need not hold an item (Crow's Nest's SMG
by the hangar fell through BSP 5's), so for 3 s after the load the host also watches the items it left in: one that
falls 3 units is put back where it lay and left out as well. When its own BSP is in again and that part's objects are
made, it is put back where it lay. HALO_H3_PARK_OBJECTS=0: as before. */
enum { H3S_PARKED_MAXIMUM = 1024 };

static struct
{
	void const *scenario;
	long count;
	long objects[H3S_PARKED_MAXIMUM];  /* (each item left out this level: its datum index, NONE a free place) */
	long home[H3S_PARKED_MAXIMUM];     /* (and the BSP it lay in) */
	long parked, returned, caught;
	long last_bsp;                     /* (the BSP in before this one: NONE at the level's start) */
	/* (the items left in at the last BSP's load, watched for a while: one found falling is put back and left out) */
	long watch_count, watch_until, watch_home;
	long watch[H3S_PARKED_MAXIMUM];
	real_point3d watch_at[H3S_PARKED_MAXIMUM];
} h3s_parked;

static boolean park_on(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_PARK_OBJECTS") && !atoi(getenv("HALO_H3_PARK_OBJECTS")) ? 0 : 1;
	return wanted > 0;
}

static void park_level(void)
{
	if (h3s_parked.scenario != global_scenario_get())
	{
		memset(&h3s_parked, 0, sizeof(h3s_parked));
		h3s_parked.scenario = global_scenario_get();
		h3s_parked.last_bsp = NONE;
	}
}

/* whether the item lies on a floor of the structure within 0.4 units. Not invisible surfaces, which an item passes,
nor breakable ones: a seam's sealer is a breakable surface kept broken (h3_campaign_update), and an item on a broken one
falls */
static boolean park_floor(struct object_datum *object, long object_index)
{
	struct collision_result hit;
	real_point3d from = object->object.position;
	real_vector3d down;

	from.z += 0.25f;
	down.i = 0.0f, down.j = 0.0f, down.k = -0.65f;
	return collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_ignore_breakable_surfaces_bit), &from, &down,
		object_index, &hit);
}

/* a parked item: still there, unheld and out of the map */
static struct object_datum *park_get(long i)
{
	struct object_datum *object = h3s_parked.objects[i] != NONE ? object_try_and_get(h3s_parked.objects[i]) : NULL;

	if (!object || TEST_FLAG(object->object.flags, _object_connected_to_map_bit) || object->object.parent_object_index != NONE)
		return NULL;
	return object;
}

/* an item left out, with the BSP it lay in */
static void park_note(long object_index, long home)
{
	long i, spare = NONE;

	for (i = 0; i < h3s_parked.count; i++)
	{
		if (h3s_parked.objects[i] == object_index)
			break;
		if (spare == NONE && !park_get(i))
			spare = i;
	}
	if (i == h3s_parked.count)
	{
		if (spare != NONE)
			i = spare;
		else if (h3s_parked.count < H3S_PARKED_MAXIMUM)
			i = h3s_parked.count++;
		else
			return;
	}
	h3s_parked.objects[i] = object_index;
	h3s_parked.home[i] = home;
}

static boolean park_still(struct object_datum *object)
{
	return TEST_FLAG(object->object.flags, _object_at_rest_bit) || magnitude_squared3d(&object->object.translational_velocity) <= 0.0001f;
}

void h3_campaign_park_objects(long bsp)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long left = 0, home;

	/* (a network client follows its host's word on which items are left out: h3_campaign_net_park_told; nothing while
	the level is loaded, before the game's time runs) */
	if (!park_on() || bsp < 0)
		return;
	park_level();
	home = h3s_parked.last_bsp;
	h3s_parked.last_bsp = bsp;
	h3s_parked.watch_count = 0;
	if (home == NONE || home == bsp || game_connection() == _game_connection_network_client || !game_in_progress())
		return;
	/* (those lying still, with no floor of the new BSP under them: left out - objects_reconnect_to_structure_bsp passes
	over them; the rest watched for 3 s) */
	h3s_parked.watch_until = game_time_get() + 90;
	h3s_parked.watch_home = home;
	object_iterator_new(&iterator, _object_mask_weapon | _object_mask_equipment, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		if (!TEST_FLAG(object->object.flags, _object_connected_to_map_bit) || object->object.parent_object_index != NONE ||
			!park_still(object))
		{
			continue;
		}
		if (park_floor(object, iterator.index))
		{
			if (h3s_parked.watch_count < H3S_PARKED_MAXIMUM)
			{
				h3s_parked.watch[h3s_parked.watch_count] = iterator.index;
				h3s_parked.watch_at[h3s_parked.watch_count++] = object->object.position;
			}
			continue;
		}
		park_note(iterator.index, home);
		SET_FLAG(object->object.flags, _object_connected_to_map_bit, FALSE);
		left++;
	}
	h3s_parked.parked += left;
	if (left)
		platform_log("h3 campaign: structure BSP %ld in: %ld items of BSP %ld with no floor of it under them left out of the map", bsp, left,
			home);
}

/* (the host, each tick) a watched item that has fallen 3 units since its BSP's load: put back where it lay, and left
out of the map */
static void park_watch(void)
{
	long i, caught = 0;

	if (!park_on() || !h3s_parked.watch_count || !game_in_progress())
		return;
	if (game_time_get() > h3s_parked.watch_until || game_time_get() < h3s_parked.watch_until - 120)
	{
		h3s_parked.watch_count = 0;
		return;
	}
	for (i = 0; i < h3s_parked.watch_count; i++)
	{
		long object_index = h3s_parked.watch[i];
		struct object_datum *object = object_index != NONE ? object_try_and_get(object_index) : NULL;
		real_vector3d forward, up;

		if (!object || !TEST_FLAG(object->object.flags, _object_connected_to_map_bit) || object->object.parent_object_index != NONE ||
			object->object.position.z > h3s_parked.watch_at[i].z - 3.0f)
		{
			continue;
		}
		h3s_parked.watch[i] = NONE;
		forward = object->object.forward, up = object->object.up;
		object_set_position(object_index, &h3s_parked.watch_at[i], &forward, &up);
		object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
		object_disconnect_from_map(object_index);
		park_note(object_index, h3s_parked.watch_home);
		caught++;
	}
	if (caught)
	{
		h3s_parked.caught += caught;
		platform_log("h3 campaign: %ld items falling where they lay after the BSP's load put back and left out of the map", caught);
	}
}

/* (the part's objects made) the items left out of this BSP put back where they lay */
static void park_settle(void)
{
	struct object_datum *object;
	long i, back = 0, bsp = h3_level_parts_installed();

	if (!park_on() || game_connection() == _game_connection_network_client || bsp == NONE)
		return;
	park_level();
	for (i = 0; i < h3s_parked.count; i++)
	{
		if (h3s_parked.home[i] == bsp && (object = park_get(i)) != NULL)
		{
			object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
			object_reconnect_to_map(h3s_parked.objects[i], NULL);
			/* (at rest again, as it lay: reconnecting wakes an object, and an item the level placed need not lie on
			anything it collides with - it stays where it was placed until something moves it) */
			SET_FLAG(object->object.flags, _object_at_rest_bit, TRUE);
			h3s_parked.objects[i] = NONE;
			back++;
		}
	}
	h3s_parked.returned += back;
	if (back)
		platform_log("h3 campaign: structure BSP %ld's objects made: %ld of its items left out put back", bsp, back);
}

/* the network: a co-op joiner leaves out the items its host left out. An item is the host's, at the same index on
every machine, and the host stops telling where one is once it is out of the map, so a joiner that decided for itself
kept some the host had left out (and the reverse), and its copy of one the host caught falling went on falling. The
host tells the items it has out as entries of the Halo 3 equipment's message, 44 bytes each: kind 12, byte 1 the slot
(of H3S_PARK_NET_SLOTS), then two items from 4, 20 bytes each - its datum index (-1 none) and where it lies (3 floats)
- reliably when one changes, all of them once a second, and to a machine that has loaded. A joiner puts its copy of
each there and takes it out of the map, and puts back (at rest) its copies of the ones no longer named. */
enum { H3S_PARK_NET = 12, H3S_PARK_NET_SLOTS = 64, H3S_PARK_NET_PER = 2, H3S_PARK_NET_TOLD = H3S_PARK_NET_SLOTS * H3S_PARK_NET_PER };

static struct
{
	void const *scenario;
	long told[H3S_PARK_NET_TOLD];      /* (a joiner: the host's word, slot by slot) */
	long out[H3S_PARK_NET_TOLD];       /* (a joiner: its copies it took out) */
	long out_count;
} h3s_park_net;

static void park_net_level(void)
{
	if (h3s_park_net.scenario != global_scenario_get())
	{
		long i;

		h3s_park_net.scenario = global_scenario_get();
		h3s_park_net.out_count = 0;
		for (i = 0; i < H3S_PARK_NET_TOLD; i++)
			h3s_park_net.told[i] = NONE;
	}
}

static void park_net_put_real(unsigned char *bytes, float value)
{
	unsigned long bits = 0;

	memcpy(&bits, &value, 4);
	sound_net_put32(bytes, bits);
}

static float park_net_get_real(unsigned char const *bytes)
{
	unsigned long bits = sound_net_get32(bytes);
	unsigned int word = (unsigned int)bits;
	float value;

	memcpy(&value, &word, 4);
	return value;
}

/* (the network, h3_equipment.c) the host's slot 'which' of the items it has out of the map (FALSE: none to tell) */
boolean h3_campaign_net_park_entry(int which, unsigned char *entry)
{
	struct object_datum *object;
	long i, n = 0, k;

	if (!park_on() || which < 0 || which >= H3S_PARK_NET_SLOTS || game_connection() != _game_connection_network_server ||
		!h3s.gathered || !h3_level_parts_on())
	{
		return FALSE;
	}
	park_level();
	memset(entry, 0, 44);
	entry[0] = H3S_PARK_NET;
	entry[1] = (unsigned char)which;
	for (i = 0; i < H3S_PARK_NET_PER; i++)
		sound_net_put32(entry + 4 + 20 * i, (unsigned long)NONE);
	for (i = 0, k = 0; i < h3s_parked.count && n < H3S_PARK_NET_PER; i++)
	{
		if (!(object = park_get(i)))
			continue;
		if (k++ / H3S_PARK_NET_PER != which)
			continue;
		sound_net_put32(entry + 4 + 20 * n, (unsigned long)h3s_parked.objects[i]);
		park_net_put_real(entry + 8 + 20 * n, object->object.position.x);
		park_net_put_real(entry + 12 + 20 * n, object->object.position.y);
		park_net_put_real(entry + 16 + 20 * n, object->object.position.z);
		n++;
	}
	return TRUE;
}

/* (a co-op joiner) the host's word on a slot of the items it has out: this machine's copies made to match */
void h3_campaign_net_park_told(unsigned char const *entry)
{
	long i, k;
	struct object_datum *object;

	if (!park_on() || entry[0] != H3S_PARK_NET || entry[1] >= H3S_PARK_NET_SLOTS || game_connection() != _game_connection_network_client)
		return;
	park_net_level();
	for (i = 0; i < H3S_PARK_NET_PER; i++)
		h3s_park_net.told[entry[1] * H3S_PARK_NET_PER + i] = (long)sound_net_get32(entry + 4 + 20 * i);
	/* (put back: those it took out that no slot names now) */
	for (k = 0; k < h3s_park_net.out_count; k++)
	{
		long object_index = h3s_park_net.out[k];

		for (i = 0; i < H3S_PARK_NET_TOLD && h3s_park_net.told[i] != object_index; i++)
			;
		if (i < H3S_PARK_NET_TOLD)
			continue;
		if ((object = object_try_and_get(object_index)) != NULL && !TEST_FLAG(object->object.flags, _object_connected_to_map_bit) &&
			object->object.parent_object_index == NONE)
		{
			object_reconnect_to_map(object_index, NULL);
			SET_FLAG(object->object.flags, _object_at_rest_bit, TRUE);
		}
		h3s_park_net.out[k--] = h3s_park_net.out[--h3s_park_net.out_count];
	}
	/* (taken out where the host has it: those named that it has in the map) */
	for (i = 0; i < H3S_PARK_NET_PER; i++)
	{
		long object_index = h3s_park_net.told[entry[1] * H3S_PARK_NET_PER + i];
		real_point3d at;
		real_vector3d forward, up;

		if (object_index == NONE || !(object = object_try_and_get_and_verify_type(object_index, _object_mask_weapon | _object_mask_equipment)) ||
			!TEST_FLAG(object->object.flags, _object_connected_to_map_bit) || object->object.parent_object_index != NONE ||
			h3s_park_net.out_count == H3S_PARK_NET_TOLD)
		{
			continue;
		}
		at.x = park_net_get_real(entry + 8 + 20 * i);
		at.y = park_net_get_real(entry + 12 + 20 * i);
		at.z = park_net_get_real(entry + 16 + 20 * i);
		forward = object->object.forward, up = object->object.up;
		object_set_position(object_index, &at, &forward, &up);
		object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
		object_disconnect_from_map(object_index);
		h3s_park_net.out[h3s_park_net.out_count++] = object_index;
	}
}

/* (each tick) the part put in: its objects made */
static void parts_objects_make(void)
{
	long count = h3_level_part_placements_pending(), i, made = 0, refused = 0;
	long ungrouped = 0;
	unsigned long long began = 0;

	if (!count)
		return;
	began = vita_host_time_us() / 1000ULL;
	for (i = 0; i < count; i++)
	{
		struct object_placement_data placement;
		real_euler_angles3d angles;
		long definition, object;
		float position[3], a[3];
		boolean device;

		if (!h3_level_part_placement(i, &definition, position, a, &device))
			continue;
		object_placement_data_new(&placement, definition, NONE);
		placement.position.x = position[0];
		placement.position.y = position[1];
		placement.position.z = position[2];
		angles.yaw = a[0];
		angles.pitch = a[1];
		angles.roll = a[2];
		vectors3d_from_euler_angles3d(&placement.forward, &placement.up, &angles);
		object = object_new(&placement);
		if (object == NONE)
		{
			refused++;
			continue;
		}
		/* (a light fixture's or machine's: a device - its two groups its own,
		on and shut, as the made static geometry's - while the engine's 1024
		device groups have room: past that, none (a device without groups is
		off and still; their deletion frees nothing). A pair each ran out of
		them on The Storm, 040_voi, whose first part places 1124:
		"no more free device groups") */
		if (device && device_groups_data && device_groups_data->actual_count < device_groups_data->maximum_count - 64)
		{
			struct scenario_device_datum scenario_device;

			scenario_device.power_group_index = NONE;
			scenario_device.position_group_index = NONE;
			scenario_device.flags = 0;
			device_add_scenario_information(object, &scenario_device);
		}
		else if (device)
			ungrouped++;
		/* (a machine: it does not operate automatically, as the made static geometry's machine placements of a level made
		whole say. A part's took the engine's door rule - its made kind is a door by its zeroes -, so on the host each went
		to 1 and back whenever a biped came near, and a co-op joiner's copy, which nothing opens, stayed at 0. Halo 3's own
		doors are moved by h3_campaign_devices.inc. HALO_H3_PART_MACHINES_STILL=0: as before) */
		if (device && object_get(object)->object.type == _object_type_machine &&
			!(HALO_ENV_TICK("HALO_H3_PART_MACHINES_STILL") && !atoi(HALO_ENV_TICK("HALO_H3_PART_MACHINES_STILL"))))
		{
			((struct machine_datum *)object_get(object))->machine.flags |= FLAG(_machine_does_not_operate_automatically_bit);
		}
		made++;
	}
	platform_log("h3 parts: structure BSP %ld's objects made: %ld of %ld (%ld refused, %ld devices without groups) in %lu ms",
		h3_level_parts_installed(), made, count, refused, ungrouped, (unsigned long)(vita_host_time_us() / 1000ULL - began));
	park_settle();
}

/* (h3_net.c) the objects of a level just put in, made now and not at its next tick */
void h3_campaign_level_objects_make(void)
{
	parts_objects_make();
}

/* ---------- a crewed ground vehicle driven where a script waits for it

This engine's AI does not drive Halo 3's vehicles (h3_campaign_vehicles.inc), so 040's intro Warthog - Johnson's, the
player in its passenger seat, its AI driver under the command script hog_speed (cs_enable_moving 1, cs_vehicle_speed 0.7) -
never left the start, and gauss_nav_intro, which waits for it in vol_intro_start, had to be forced. Now a script waiting
for a vehicle made here in a trigger volume (volume_test_object VOLUME vehicle) whose driver's seat holds an AI has that
vehicle driven there: along the engine's own path search over the ground (as the play harness walks), at 10 world units a
second (STAND-IN for its AI's own speed), its wheels on the ground under it, the crew and riders seated in it. It stops in
the volume, or after 90 s. "h3 run: .. drive:" lines. HALO_H3_GROUND_DRIVE=0: not (as before) */
enum { GROUND_DRIVES = 4, GROUND_DRIVE_WAY = 64 };

static struct
{
	long vehicle, volume, since;
	real_point3d way[GROUND_DRIVE_WAY];
	short count, index;
	float height;
	boolean on;
	short blocked;          /* (ticks in a row something stood in its way) */
} h3gd[GROUND_DRIVES];
/* (the waits it served, the drives given up - no way found, or held 3 s by what stands ahead -, and
the revert count it last saw: a revert ends every drive, the waits start them again from where the checkpoint put the
vehicle) */
static struct { long served, no_way, blocked, reverts_seen; char refused[4][48]; } h3gds;

/* (a wait) its (volume_test_object VOLUME vehicle) of a vehicle made here: the vehicle; NONE none */
static long ground_drive_wait(unsigned long datum, struct h3s_script const *t, long *volume, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 10 || !expression_is_group(e))
		return NONE;
	function = group_function(e, &argument);
	if (function == _h3s_volume_test_object)
	{
		unsigned char const *v = expression_at(argument);
		long vehicle;

		if (!v || !expression_at(expression_next(v)) || expression_is_player(expression_at(expression_next(v)), 0))
			return NONE;
		vehicle = vehicle_of_expression(expression_next(v), t);
		if (vehicle != NONE)
			*volume = (long)(short)(get32(v + 0x10) & 0xFFFF);
		return vehicle;
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		long vehicle = ground_drive_wait(argument, t, volume, depth + 1);

		if (vehicle != NONE)
			return vehicle;
	}
	return NONE;
}

static boolean ground_drive_crewed(long object)
{
	struct unit_datum *vehicle = (struct unit_datum *)object_get(object);
	struct unit_definition *definition = unit_definition_get(vehicle->definition_index);
	long player = local_player_get_player_index(0);
	long player_unit = player != NONE ? player_get(player)->unit_index : NONE;
	long child;

	for (child = vehicle->object.first_child_object_index; child != NONE; child = object_get(child)->object.next_object_index)
	{
		struct object_datum *o = object_get(child);
		short seat;

		if (!(o->object.type == _object_type_biped) || child == player_unit || TEST_FLAG(o->object.damage_flags, _object_dead_bit))
			continue;
		seat = ((struct unit_datum *)o)->unit.parent_seat_index;
		if (seat >= 0 && seat < definition->unit.seats.count &&
			TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat)->flags, _unit_seat_driver_bit))
			return TRUE;
	}
	return FALSE;
}

static void ground_drive_update(void)
{
	long i, k;

	if (HALO_ENV_TICK("HALO_H3_GROUND_DRIVE") && !atoi(HALO_ENV_TICK("HALO_H3_GROUND_DRIVE")))
		return;
	if (h3gds.reverts_seen != (long)game_state_port_revert_count())
	{
		h3gds.reverts_seen = (long)game_state_port_revert_count();
		for (k = 0; k < GROUND_DRIVES; k++)
		{
			if (h3gd[k].on)
				run_event("drive", "the %s's drive ended by the revert (the checkpoint's place kept)", vehicle_short_name(h3sv.vehicles[h3gd[k].vehicle].palette));
			h3gd[k].on = FALSE;
		}
		memset(h3gds.refused, 0, sizeof(h3gds.refused));
	}
	/* (once a second: the waits) */
	if (h3s.clock % 30 == 11)
	{
		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			long volume = NONE, vehicle;
			struct h3sv_vehicle *v;
			real_point3d at, ground, goal, goal_ground;

			if (!t->running || t->pc < 0 || t->pc >= h3s.step_count || h3s.steps[t->pc].kind != _step_wait)
				continue;
			vehicle = ground_drive_wait((unsigned long)h3s.steps[t->pc].a, t, &volume, 0);
			if (vehicle == NONE || volume < 0 || volume >= h3s.volume_count)
				continue;
			v = &h3sv.vehicles[vehicle];
			if (!v->live || v->dropship || v->flown || !vehicle_there(v))
				continue;
			for (k = 0; k < GROUND_DRIVES && !(h3gd[k].on && h3gd[k].vehicle == vehicle); k++)
				;
			if (k < GROUND_DRIVES)
				continue;
			object_get_origin(v->object, &at);
			if (volume_holds(volume, &at) || !ground_drive_crewed(v->object))
				continue;
			for (k = 0; k < GROUND_DRIVES && h3gd[k].on; k++)
				;
			if (k == GROUND_DRIVES)
				break;
			volume_centre(volume, 0.0f, &goal);
			goal.z += 2.0f;
			if (!ground_under(&goal, &goal_ground))
				goal_ground = goal;
			memset(&h3gd[k], 0, sizeof(h3gd[k]));
			h3gd[k].vehicle = vehicle;
			h3gd[k].volume = volume;
			h3gd[k].since = h3s.clock;
			at.z += 1.0f;
			h3gd[k].height = ground_under(&at, &ground) ? object_get(v->object)->object.position.z - (ground.z - 0.2f) : 0.5f;
			if (h3gd[k].height < 0.0f || h3gd[k].height > 3.0f)
				h3gd[k].height = 0.5f;
			/* (the way: the engine's path search between the ground under it and under the volume's middle) */
			{
				static struct path_state state;
				struct path_input input;
				real_point3d from, to;
				long from_surface = play_ground(&at, &from), to_surface = play_ground(&goal_ground, &to);
				boolean strict = !(HALO_ENV_TICK("HALO_H3_GROUND_DRIVE_STRICT") && !atoi(HALO_ENV_TICK("HALO_H3_GROUND_DRIVE_STRICT")));

				/* (no ground to search from or to, or a search that does not reach the volume's ground: not
				driven - straight at it went through rock. Logged once a wait. HALO_H3_GROUND_DRIVE_STRICT=0: as before) */
				if (strict && (from_surface == NONE || to_surface == NONE))
				{
					long r;

					for (r = 0; r < 4 && strcmp(h3gds.refused[r], t->name); r++)
						;
					if (r == 4)
					{
						h3gds.no_way++;
						snprintf(h3gds.refused[h3gds.no_way % 4], sizeof(h3gds.refused[0]), "%s", t->name);
						run_event("drive", "%s waits for the %s in %s: not driven - no ground under %s (STAND-IN gives up)", t->name,
							vehicle_short_name(v->palette), h3s.volumes[volume].name, from_surface == NONE ? "it" : "the volume");
					}
					continue;
				}
				if (from_surface != NONE && to_surface != NONE && from_surface != to_surface)
				{
					short node, n = 0;
					real_point3d reverse[GROUND_DRIVE_WAY];

					path_input_new(&input, 1.0f, FALSE, NONE);
					path_input_set_start(&input, &from, from_surface);
					path_state_new(&input, &state, NULL);
					path_state_destination(&state, &to, to_surface, 1000.0f);
					path_state_find(&state);
					node = path_node_from_hash_table(&state, to_surface);
					/* (a search that reached within 15 units of the volume's ground: its closest node, then on - 040's intro
					Warthog is driven so; one that stopped farther: refused) */
					if (node == NONE && state.closest_node_index != NONE && state.closest_distance < 15.0f)
						node = state.closest_node_index;
					if (node == NONE && strict)
					{
						long r;

						for (r = 0; r < 4 && strcmp(h3gds.refused[r], t->name); r++)
							;
						if (r == 4)
						{
							h3gds.no_way++;
							snprintf(h3gds.refused[h3gds.no_way % 4], sizeof(h3gds.refused[0]), "%s", t->name);
							run_event("drive", "%s waits for the %s in %s: not driven - the path search found no way there (its nearest %.0f units off; STAND-IN gives up)",
								t->name, vehicle_short_name(v->palette), h3s.volumes[volume].name, (double)state.closest_distance);
						}
						continue;
					}
					if (node == NONE)
						node = state.closest_node_index;
					for (; node != NONE && node >= 0 && node < state.node_count && n < GROUND_DRIVE_WAY - 1; node = state.node_list[node].parent_node_index)
						reverse[n++] = state.node_list[node].entry_point;
					for (; n > 0; n--)
						h3gd[k].way[h3gd[k].count++] = reverse[n - 1];
				}
				h3gd[k].way[h3gd[k].count++] = goal_ground;
			}
			h3gd[k].on = TRUE;
			h3gds.served++;
			run_event("drive", "%s waits for the %s in %s: driven there by its AI driver (%d points of way, %.0f units; STAND-IN drive #%ld)", t->name,
				vehicle_short_name(v->palette), h3s.volumes[volume].name, (int)h3gd[k].count, sqrtf(distance_squared3d(&at, &goal_ground)), h3gds.served);
		}
	}
	for (k = 0; k < GROUND_DRIVES; k++)
	{
		struct h3sv_vehicle *v;
		struct object_datum *object;
		real_point3d here, next, ground;
		real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
		float dx, dy, d, step = 10.0f / 30.0f;

		if (!h3gd[k].on)
			continue;
		v = &h3sv.vehicles[h3gd[k].vehicle];
		if (!v->live || !vehicle_there(v) || !ground_drive_crewed(v->object))
		{
			h3gd[k].on = FALSE;
			run_event("drive", "the %s's drive ended: it or its driver is gone", vehicle_short_name(v->palette));
			continue;
		}
		object = object_get(v->object);
		here = object->object.position;
		if (volume_holds(h3gd[k].volume, &here) || h3gd[k].index >= h3gd[k].count || h3s.clock - h3gd[k].since > 90 * 30)
		{
			h3gd[k].on = FALSE;
			run_event("drive", "the %s stopped at %.1f %.1f %.1f: %s", vehicle_short_name(v->palette), here.x, here.y, here.z,
				volume_holds(h3gd[k].volume, &here) ? "in the volume" : h3s.clock - h3gd[k].since > 90 * 30 ? "90 s on, not there" : "its way's end");
			continue;
		}
		dx = h3gd[k].way[h3gd[k].index].x - here.x, dy = h3gd[k].way[h3gd[k].index].y - here.y;
		d = sqrtf(dx * dx + dy * dy);
		if (d < 1.5f)
		{
			h3gd[k].index++;
			continue;
		}
		forward.i = dx / d, forward.j = dy / d, forward.k = 0.0f;
		next.x = here.x + forward.i * (step < d ? step : d), next.y = here.y + forward.j * (step < d ? step : d), next.z = here.z + 2.0f;
		/* (what stands ahead - the level, objects and units but its own crew - within its radius stops it;
		3 s held: given up. It goes over the ground at the ground's slope. HALO_H3_GROUND_DRIVE_STRICT=0: as before) */
		if (!(HALO_ENV_TICK("HALO_H3_GROUND_DRIVE_STRICT") && !atoi(HALO_ENV_TICK("HALO_H3_GROUND_DRIVE_STRICT"))))
		{
			struct collision_result hit;
			real_point3d eye = here;
			real_vector3d ahead;
			float reach = object->object.bounding_sphere_radius * 0.8f + step;
			boolean in_way = FALSE;

			eye.z += h3gd[k].height + 0.6f;
			ahead.i = forward.i * reach, ahead.j = forward.j * reach, ahead.k = 0.0f;
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_bipeds_bit) | FLAG(_collision_test_objects_vehicles_bit) |
				FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit), &eye, &ahead, v->object, &hit))
			{
				long o = hit.type == _collision_result_object ? hit.object_index : NONE;

				/* (its own riders do not count) */
				while (o != NONE && o != v->object && object_try_and_get(o))
					o = object_get(o)->object.parent_object_index;
				in_way = o != v->object;
			}
			if (in_way)
			{
				if (++h3gd[k].blocked >= 90)
				{
					h3gd[k].on = FALSE;
					h3gds.blocked++;
					run_event("drive", "the %s gave up at %.1f %.1f %.1f: %s in its way for 3 s (STAND-IN)", vehicle_short_name(v->palette),
						here.x, here.y, here.z, hit.type == _collision_result_object ? "an object" : "the level");
				}
				object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
				continue;
			}
			h3gd[k].blocked = 0;
			{
				struct collision_result floor;
				real_point3d top = next;
				real_vector3d down = { 0.0f, 0.0f, -6.0f };

				if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &top, &down,
					v->object, &floor) && floor.plane.n.k > 0.5f)
				{
					real_vector3d n = floor.plane.n, side;

					/* (forward along the slope: its up the ground's normal) */
					cross_product3d(&n, &forward, &side);
					cross_product3d(&side, &n, &forward);
					normalize3d(&forward);
					up = n;
				}
			}
		}
		if (ground_under(&next, &ground))
			next.z = ground.z - 0.2f + h3gd[k].height;
		else
			next.z = here.z;
		object_set_position(v->object, &next, &forward, &up);
		/* (no velocity of its own: a Warthog moving at its passengers made them avoid it - the engine halted at
		actor_firing_position.c's !vehicle_passenger, seen on 040) */
		object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
		object->object.angular_velocity.i = object->object.angular_velocity.j = object->object.angular_velocity.k = 0.0f;
		if ((h3s.clock - h3gd[k].since) % 150 == 0)
			run_event("drive", "the %s at %.1f %.1f %.1f, way point %d of %d", vehicle_short_name(v->palette), next.x, next.y, next.z,
				(int)h3gd[k].index, (int)h3gd[k].count);
	}
}

/* (Firefight, every player dead: the level's scripts walked on - its survival_end_game waits for survival_players_dead, plays
its lines and ends the game with game_won (mission_won_update) - with the waves and the kills' points; nothing here that needs
a player's body) */
static void survival_players_dead_update(void)
{
	long i;

	h3s.clock++;
	for (i = 0; i < h3s.script_count; i++)
	{
		if (h3s.scripts[i].running)
			script_run(i, h3s.clock);
	}
	mission_won_update();
	survival_wave_update();
	h3_survival_kills_update();
}

/* whether another map than the level the scripts were read from is in: going to the main menu keeps the Halo 3
level's scripts and its made level while the menu's own map (ui) is in */
static boolean campaign_other_map(void)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *base = name;

	if (!name || !h3s.map[0])
		return FALSE;
	for (; *name; name++)
	{
		if (*name == '\\' || *name == '/')
			base = name + 1;
	}
	return strcasecmp(base, h3s.map) != 0;
}

void h3_campaign_update(void)
{
	long tick, i;
	real_point3d point;

	/* (another map in - the main menu's, after SAVE AND QUIT -: nothing of the level's scripts runs on it. SAVE AND QUIT
	reverts to the checkpoint before it writes the save, and that revert was taken here on the menu's map: the level's
	squads placed in its encounters - a halt, "#48 is not a valid index", or a fault in encounter_update_status. Its
	revert is dropped: the level's next load begins its scripts again. HALO_H3_CAMPAIGN_OTHER_MAP=1: as before) */
	if (h3s.gathered && campaign_other_map() &&
		!(HALO_ENV_TICK("HALO_H3_CAMPAIGN_OTHER_MAP") && atoi(HALO_ENV_TICK("HALO_H3_CAMPAIGN_OTHER_MAP"))))
	{
		if (!h3s.other_map_said)
		{
			h3s.other_map_said = TRUE;
			platform_log("h3 campaign: %s's scripts held: another map is in (%s)", h3s.map, tag_get_name(global_scenario_index));
		}
		h3s.checkpoint.reverts_seen = game_state_port_revert_count();
		h3s.checkpoint.saves_seen = game_state_port_checkpoints_saved();
		return;
	}
	park_watch();

	/* (the seam sealers' surfaces - breakable surface 254, h3_level.c - kept broken: the player walks from one
	structure BSP into the next as in Halo 3. HALO_H3_SEAMS_OPEN=0: walls, as before) */
	{
		extern unsigned char *breakable_surface_flags_get(void);
		static int open = -1;

		if (open < 0)
		{
			char const *setting = getenv("HALO_H3_SEAMS_OPEN");

			open = !(setting && !atoi(setting));
		}
		if (open && global_structure_bsp_index >= 0)
		{
			long *bits = (long *)breakable_surface_flags_get();
			unsigned long loaded = h3s.zone_set >= 0 && h3s.zone_set < h3s.zone_set_count ? h3s.zone_set_bsps[h3s.zone_set] : 0xFFFFFFFFUL;
			long b;

			BIT_VECTOR_SET_FLAG(bits, 254, FALSE);
			/* (a seam none of whose far-side BSPs the zone set loads stays shut, as Halo 3's
			sealer does - its breakable index is 200 + its far sides' slot, h3_level.c) */
			for (b = 0; b < 54; b++)
			{
				extern unsigned long h3_level_seam_slot_mask(long slot);
				unsigned long far = h3_level_seam_slot_mask(b);

				BIT_VECTOR_SET_FLAG(bits, 200 + b, far && (loaded & far) == 0);
			}
			/* (a sealer held shut after a refused switch, while he stays near it in that BSP) */
			if (h3s.held_seam)
			{
				long player = local_player_get_player_index(0);
				long unit = player != NONE ? player_get(player)->unit_index : NONE;
				real_point3d at;

				if (unit != NONE && object_try_and_get(unit) && h3s.held_seam_bsp == global_structure_bsp_index &&
					(object_get_origin(unit, &at), distance_squared3d(&at, &h3s.held_seam_at) < 10.0f * 10.0f))
				{
				{
					if (h3s.held_seam < 0)
					{
						long b2;

						for (b2 = 200; b2 <= 254; b2++)
							BIT_VECTOR_SET_FLAG(bits, b2, TRUE);
					}
					else
						BIT_VECTOR_SET_FLAG(bits, h3s.held_seam, TRUE);
				}
				}
				else
				{
					run_event("seam", "the sealer (breakable %d) let go: the player left it", (int)h3s.held_seam);
					h3s.held_seam = 0;
				}
			}
		}
	}

	parts_objects_make();
	/* (a level without scripts: its machines alone. A game begun again on the level made finds them as placed) */
	if (!h3s.gathered && h3s.devices_alone && h3_level_direct_loaded())
	{
		long now = (long)game_time_get();

		if (now < h3s.last_tick)
			devices_alone_reset();
		h3s.last_tick = now;
		h3s.clock++;
		devices_update();
	}
	if (!h3s.gathered)
	{
		/* (the harness on a mission with no squads - 130_epilogue, a
		cinematic: nothing to play; it ends after 5 s instead of waiting
		out its wall clock. HALO_H3_RUN_EMPTY_END=0 as before) */
		char const *setting = HALO_ENV_TICK("HALO_H3_RUN"), *empty = HALO_ENV_TICK("HALO_H3_RUN_EMPTY_END");

		if (setting && !strncmp(setting, "fast", 4) && !(empty && !atoi(empty)) && h3_level_direct_loaded() &&
			game_time_get() > 150 && local_player_get_player_index(0) != NONE)
		{
			platform_log("h3 run:     5.0 summary: end: no squads (a cinematic-only mission: nothing to play); game time 5 s");
			platform_log("h3 run:     5.0 harness: end: no squads");
			fflush(NULL);
			exit(EXIT_SUCCESS);
		}
		return;
	}
	if (!h3_level_direct_loaded())
		return;
	tick = (long)game_time_get();
	if (h3s.switching)
	{
		/* (the old level's last ticks: nothing; the new one's first: go on) */
		if (!h3s.arriving || tick > h3s.last_tick)
		{
			h3s.last_tick = tick;
			return;
		}
		h3s.switching = h3s.arriving = FALSE;
		h3_level_segment_arrived();
		arrival_take();
		arrival_place();
		h3s.remake_ground = TRUE;
		h3s.remake_ground_since = NONE;
		h3s.remake_deaths = 0;
		h3s.remake_no_ground_valid = FALSE;
	}
	/* (the engine reverted to its last save - a death -: the scripts as they
	were when it saved, if it saved in this level made; else from their
	start, or as the player came into this structure BSP) */
	else if (h3s.started && game_state_port_revert_count() != h3s.checkpoint.reverts_seen && checkpoint_restore())
		;
	else if (h3s.started && tick < h3s.last_tick && h3s.arrival.taken)
	{
		arrival_restore();
		/* (100's nav assist dropped him mid-air in BSP 2; the level made again there started him at that
		point, he fell and died, and with no checkpoint since the remake the level began again at the same point - 111 deaths
		at tick 152. The start is put on the ground again, and a second death from it is logged) */
		h3s.remake_ground = TRUE;
		h3s.remake_ground_since = NONE;
		if (++h3s.remake_deaths >= 2)
			run_event("death", "the level made again on structure BSP %ld began again %ld times with no checkpoint since", h3_level_made_bsp(),
				h3s.remake_deaths);
	}
	else if (!h3s.started || tick < h3s.last_tick)
		campaign_start();
	h3s.last_tick = tick;
	h3s.checkpoint.reverts_seen = game_state_port_revert_count();
	/* (a save the engine made: the scripts kept with it) */
	if (h3s.started && game_state_port_checkpoints_saved() != h3s.checkpoint.saves_seen)
	{
		h3s.checkpoint.saves_seen = game_state_port_checkpoints_saved();
		checkpoint_take();
	}
	test_death();
	h3_coop_update();
	/* (not before a player stands in the level; a game of Firefight begun goes on without one) */
	if (!player_position(&point))
	{
		if (h3s.clock > 0 && h3_survival_state()->on)
			survival_players_dead_update();
		return;
	}
	h3s.clock++;
	if (h3s.equipment_pending)
		equipment_give(h3s.equipment_pending - 1, h3s.equipment_pending_reset, "a script, before the player was there");
	if (h3s.clock == 2)
		equipment_spawn_check();
	/* (HALO_H3_SCRIPTS_HOLD=1, a test: the scripts held where they start - a route or a device set by hand alone) */
	for (i = 0; i < h3s.script_count && !test_tour_on() && !(HALO_ENV_TICK("HALO_H3_SCRIPTS_HOLD") && atoi(HALO_ENV_TICK("HALO_H3_SCRIPTS_HOLD"))); i++)
	{
		if (h3s.scripts[i].running)
			script_run(i, h3s.clock);
	}
	/* (tests: HALO_H3_TEST_PLACE=squad - that squad placed 1 s in, the
	player put 40 units from it: a vehicle's or a giant's look) */
	if (h3s.clock == 30 && HALO_ENV_TICK("HALO_H3_TEST_PLACE"))
	{
		long k;

		for (k = 0; k < h3s.squad_count; k++)
		{
			if (!strcmp(h3s.squads[k].name, HALO_ENV_TICK("HALO_H3_TEST_PLACE")))
			{
				long n;

				ai_act(_step_place, (1UL << 29) | (unsigned long)k, "test");
				for (n = 0; n < h3sv.vehicle_count; n++)
				{
					long player = local_player_get_player_index(0);
					long unit = player != NONE ? player_get(player)->unit_index : NONE;
					real_point3d at, ground;

					if (!h3sv.vehicles[n].live || h3sv.vehicles[n].squad != k || unit == NONE)
						continue;
					at.x = h3sv.vehicles[n].position[0] - 40.0f, at.y = h3sv.vehicles[n].position[1], at.z = h3sv.vehicles[n].position[2] + 30.0f;
					if (ground_under(&at, &ground))
						object_set_position(unit, &ground, NULL, NULL);
				}
			}
		}
	}
	vehicles_update();
	ground_drive_update();
	devices_update();
	safe_wait_update();
	/* (a level made again starts the player where he was in the other one's space - often in the air
	(a fall, a nav assist into a volume's middle): put on the ground under it, still; then a safe checkpoint asked 1 s on, so
	that a death there goes back to it and not to the remade level's start. HALO_H3_REMAKE_GROUND=0: as before) */
	if (h3s.remake_ground && !(HALO_ENV_TICK("HALO_H3_REMAKE_GROUND") && !atoi(HALO_ENV_TICK("HALO_H3_REMAKE_GROUND"))))
	{
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct collision_result hit;
		real_point3d from = point;
		boolean found;

		/* (tried from its first tick for 3 s: on the first tick after the remake the ray met nothing in a run on 100) */
		if (h3s.remake_ground_since == NONE || h3s.clock < h3s.remake_ground_since)
			h3s.remake_ground_since = h3s.clock;
		from.z += 0.5f;
		/* (made again with him on a stopped lift - 100's tower 1 at its top, in BSP 4's clusters -: the lift is
		made in the new level where it stood; until a machine is under him (2 units, 3 s at most) he is held where he stood, not
		dropped to the shaft's floor 24 units down (a run on 100: put on the ground at 33.3, out of vol_lock_a_elevator_test, and the
		script sent the lift down)) */
		if (h3s.remake_rider && unit != NONE && object_try_and_get(unit) && object_get(unit)->object.parent_object_index == NONE)
		{
			if (h3s.remake_ground_since == NONE || h3s.clock < h3s.remake_ground_since)
				h3s.remake_ground_since = h3s.clock;
			if (floor_probe(&from, 2.5f, TRUE, FALSE, &hit) && hit.type == _collision_result_object && object_try_and_get(hit.object_index) &&
				object_get(hit.object_index)->object.type == _object_type_machine)
			{
				run_event("seam", "the level made again on structure BSP %ld: the player stands on the platform he rode (at z %.2f)", h3_level_made_bsp(),
					hit.point.z);
				h3s.remake_rider = FALSE;
				h3s.remake_ground = FALSE, h3s.remake_rider = FALSE;
				remake_save_now();
				/* (the same fallback-save bookkeeping as the other branches) */
				if (!h3s.part_save_at)
					h3s.part_save_at = h3s.clock + 30;
				h3s.remake_fallback_at = h3s.clock + 330;
				h3s.remake_saves_at = game_state_port_checkpoints_saved();
				goto remake_later;
			}
			/* (held: re-set where he is each tick with no velocity - he sinks a little and cannot walk for up to 3 s; it ends as
			soon as a machine is under him, in practice within a few ticks) */
			if (h3s.clock - h3s.remake_ground_since < 90)
			{
				struct object_datum *body = object_get(unit);

				object_set_position(unit, &point, NULL, NULL);
				body->object.translational_velocity.i = body->object.translational_velocity.j = body->object.translational_velocity.k = 0.0f;
				goto remake_later;
			}
			h3s.remake_rider = FALSE;
			h3s.remake_ground_since = h3s.clock;
		}
		found = floor_probe(&from, 80.0f, TRUE, FALSE, &hit);
		/* (on 100 the level made again on BSP 2 at a walked crossing (-204.6 111.3 12.2) found no
		ground within 80 units under him in every run - that BSP's floor there is ABOVE his feet (BSP 0's ground was lower; the
		start that worked in an earlier run stood on 14.4) - and he hung there 22 s until an assist, with no checkpoint. Now, with
		none under him: a floor within 6 units over his feet, under the start or 1.5 / 3 units to a side (8 ways), the nearest
		in a cluster; logged with the cluster at the start. HALO_H3_REMAKE_GROUND_WIDE=0: under him only, as before) */
		if (!found && !(HALO_ENV_TICK("HALO_H3_REMAKE_GROUND_WIDE") && !atoi(HALO_ENV_TICK("HALO_H3_REMAKE_GROUND_WIDE"))))
		{
			struct location location;
			struct collision_result probe;
			float best = 1.0e9f;
			int ring, way;

			scenario_location_from_point(&location, &from);
			for (ring = 0; ring < 3; ring++)
			{
				for (way = 0; way < (ring ? 8 : 1); way++)
				{
					real_point3d top = point;
					float score;

					top.x += (ring * 1.5f) * cosf(way * 0.785398f);
					top.y += (ring * 1.5f) * sinf(way * 0.785398f);
					top.z += 6.0f;
					if (!floor_probe(&top, 86.0f, TRUE, FALSE, &probe))
						continue;
					/* (not a machine - 100's lock A entry door, opening, carried him up into BSP 2's
					bounds. HALO_H3_REMAKE_GROUND_MACHINES=1: a machine counts, as before) */
					if (probe.type == _collision_result_object && object_try_and_get(probe.object_index) &&
						object_get(probe.object_index)->object.type == _object_type_machine &&
						!(HALO_ENV_TICK("HALO_H3_REMAKE_GROUND_MACHINES") && atoi(HALO_ENV_TICK("HALO_H3_REMAKE_GROUND_MACHINES"))))
						continue;
					{
						struct location at;
						real_point3d on = probe.point;

						on.z += 0.5f;
						scenario_location_from_point(&at, &on);
						if (at.cluster_index == NONE)
							continue;
					}
					score = fabsf(probe.point.z - point.z) + ring * 1.5f;
					if (score < best)
						best = score, hit = probe, found = TRUE;
				}
			}
			if (h3s.clock - h3s.remake_ground_since == 0 || found)
				run_event("seam", "the level made again on structure BSP %ld: the start %.1f %.1f %.1f is in cluster %d; under him nothing within 80; "
					"the nearest floor over his feet or beside him: %s %.1f %.1f %.1f", h3_level_made_bsp(), point.x, point.y, point.z,
					(int)location.cluster_index, found ? "at" : "none", found ? hit.point.x : 0.0f, found ? hit.point.y : 0.0f, found ? hit.point.z : 0.0f);
			if (found)
			{
				struct object_datum *body;
				long player0 = local_player_get_player_index(0);
				long unit0 = player0 != NONE ? player_get(player0)->unit_index : NONE;

				if (unit0 != NONE && (body = object_try_and_get(unit0)) != NULL && body->object.parent_object_index == NONE)
				{
					real_point3d onto = hit.point;

					onto.z += 0.05f;
					object_set_position(unit0, &onto, NULL, NULL);
					body->object.translational_velocity.i = body->object.translational_velocity.j = body->object.translational_velocity.k = 0.0f;
					h3s.lifted++;
					run_event("seam", "the level made again on structure BSP %ld: the player's start %.1f %.1f %.1f put on the floor at %.1f %.1f %.1f "
						"(raised %.1f)", h3_level_made_bsp(), point.x, point.y, point.z, onto.x, onto.y, onto.z, onto.z - point.z);
				}
				h3s.remake_ground = FALSE, h3s.remake_rider = FALSE;
				remake_save_now();
				if (!h3s.part_save_at)
					h3s.part_save_at = h3s.clock + 30;
				h3s.remake_fallback_at = h3s.clock + 330;
				h3s.remake_saves_at = game_state_port_checkpoints_saved();
				goto remake_later;
			}
		}
		if (!found && h3s.clock - h3s.remake_ground_since < 90)
			goto remake_later;
		h3s.remake_ground = FALSE, h3s.remake_rider = FALSE;
		if (unit != NONE && object_try_and_get(unit) && object_get(unit)->object.parent_object_index == NONE)
		{
			if (found)
			{
				struct object_datum *body = object_get(unit);
				real_point3d onto = hit.point;

				onto.z += 0.05f;
				if (point.z - onto.z > 0.3f)
				{
					object_set_position(unit, &onto, NULL, NULL);
					body->object.translational_velocity.i = body->object.translational_velocity.j = body->object.translational_velocity.k = 0.0f;
					h3s.lifted++;
					run_event("seam", "the level made again on structure BSP %ld: the player's start %.1f %.1f %.1f put on the ground at %.1f (dropped %.1f)",
						h3_level_made_bsp(), point.x, point.y, point.z, onto.z, point.z - onto.z);
				}
			}
			else
			{
				run_event("seam", "the level made again on structure BSP %ld: no ground within 80 units under the player's start %.1f %.1f %.1f",
					h3_level_made_bsp(), point.x, point.y, point.z);
				/* (no checkpoint while he stays there - one was asked at 529.6 s hanging over nothing) */
				h3s.remake_no_ground = point;
				h3s.remake_no_ground_valid = TRUE;
			}
			if (found)
				remake_save_now();
			if (!h3s.part_save_at)
				h3s.part_save_at = h3s.clock + 30;
			h3s.remake_fallback_at = h3s.clock + 330;
			h3s.remake_saves_at = game_state_port_checkpoints_saved();
		}
	}
remake_later:
	/* (the safe save asked after a remake is refused while enemies fight near him (one run on 100: asked at
	287.6 s, none in the 42 s after), and a death then began the level again - no checkpoint since the remake. 10 s on with
	none saved: once he stands on ground with no living enemy within 15 units, a save that does not wait for the engine's
	safety rule (main_save_map_nonsafe). STAND-IN for Halo 3's saves at its zone loads. HALO_H3_REMAKE_SAVE=0: not) */
	if (h3s.remake_fallback_at && h3s.clock >= h3s.remake_fallback_at && (h3s.clock % 15) == 0)
	{
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *body = unit != NONE ? object_try_and_get(unit) : NULL;

		if (game_state_port_checkpoints_saved() != h3s.remake_saves_at || (HALO_ENV_TICK("HALO_H3_REMAKE_SAVE") && !atoi(HALO_ENV_TICK("HALO_H3_REMAKE_SAVE"))) ||
			h3s.clock - h3s.remake_fallback_at > 9000)
			h3s.remake_fallback_at = 0;
		else if (body && body->object.type == _object_type_biped && body->object.parent_object_index == NONE &&
			!TEST_FLAG(body->object.damage_flags, _object_dead_bit) && biped_get(unit)->biped.airborne_ticks == 0)
		{
			struct object_iterator iterator;
			struct object_datum *other;
			boolean near = FALSE;

			/* (also refused with an enemy vehicle or turret within 15
			units, a projectile in flight (a shot, a grenade, a stuck one) within 15, or his shield not full - recent
			damage -; distances by the bounding spheres' centres, world places also for seated bipeds.
			HALO_H3_REMAKE_SAVE_OLD=1: enemy bipeds by their position alone, as before) */
			boolean old_rule = HALO_ENV_TICK("HALO_H3_REMAKE_SAVE_OLD") && atoi(HALO_ENV_TICK("HALO_H3_REMAKE_SAVE_OLD"));

			if (!old_rule && body->object.shield_vitality < 0.99f)
				near = TRUE;
			object_iterator_new(&iterator, old_rule ? _object_mask_biped :
				(_object_mask_biped | _object_mask_vehicle | _object_mask_projectile), 0);
			while (!near && (other = object_iterator_next(&iterator)) != NULL)
			{
				if (old_rule)
				{
					near = iterator.index != unit && !TEST_FLAG(other->object.damage_flags, _object_dead_bit) &&
						game_team_is_enemy(body->object.owner_team_index, other->object.owner_team_index) &&
						distance_squared3d(&other->object.position, &body->object.position) < 15.0f * 15.0f;
					continue;
				}
				if (iterator.index == unit || distance_squared3d(&other->object.bounding_sphere_center,
					&body->object.bounding_sphere_center) >= 15.0f * 15.0f)
				{
					continue;
				}
				if (other->object.type == _object_type_projectile)
					near = TRUE;
				else
					near = !TEST_FLAG(other->object.damage_flags, _object_dead_bit) &&
						game_team_is_enemy(body->object.owner_team_index, other->object.owner_team_index);
			}
			if (!near)
			{
				h3s.remake_fallback_at = 0;
				main_save_map_nonsafe();
				h3s.checkpoint.asked++;
				run_event("save", "no checkpoint since the level was made again on structure BSP %ld: one asked (not safe: no enemy, enemy "
					"vehicle or projectile within 15 units, shield full, standing)", h3_level_made_bsp());
			}
		}
	}
	if (h3s.part_save_at && h3s.clock >= h3s.part_save_at)
	{
		/* (a safe save - main_save_map_no_timeout is Halo's game_save_no_timeout: the game saves
		when it deems it safe, and keeps trying -, asked only while the player stands on ground, not at once.
		Off unless HALO_H3_PART_CHECKPOINT=1: with a part switch no longer voiding the last checkpoint (checkpoint_restore)
		Halo 3's own saves are kept as they are) */
		struct collision_result hit;
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		/* (or standing - not airborne - by the biped's own count: in a run on 100 the level made again on BSP 2 at 244 s,
		the ray down met nothing within 80 units under the standing player and no checkpoint was ever asked) */
		boolean standing = unit != NONE && object_try_and_get(unit) && object_get(unit)->object.type == _object_type_biped &&
			object_get(unit)->object.parent_object_index == NONE && biped_get(unit)->biped.airborne_ticks == 0;

		/* (not while he is within a unit of a start that had no ground under it) */
		if (h3s.remake_no_ground_valid && distance_squared3d(&point, &h3s.remake_no_ground) < 1.0f && !floor_probe(&point, 1.5f, TRUE, FALSE, &hit))
			standing = FALSE;
		else if (h3s.remake_no_ground_valid && distance_squared3d(&point, &h3s.remake_no_ground) >= 1.0f)
			h3s.remake_no_ground_valid = FALSE;
		if (floor_probe(&point, 1.5f, TRUE, FALSE, &hit) || standing)
		{
			h3s.part_save_at = 0;
			main_save_map_no_timeout();
			h3s.checkpoint.asked++;
			run_event("save", "a checkpoint asked (safe, no timeout) as the player came into structure BSP %ld", h3_level_made_bsp());
		}
		else
			h3s.part_save_at = h3s.clock + 15;
	}
	/* (a spare squad's actors on its own team - the encounter record's team (encounter_write) did not reach all
	of them: a brute and a jackal sniper placed in human squads' encounters still fought for the player on 070 and 100.
	Once a second, an actor of a placed spare whose team is not the spare's is set to it. HALO_H3_SPARE_TEAM=0: not) */
	if (h3s.clock % 30 == 7 && !(HALO_ENV_TICK("HALO_H3_SPARE_TEAM") && !atoi(HALO_ENV_TICK("HALO_H3_SPARE_TEAM"))))
	{
		struct data_iterator iterator;
		struct actor_datum *actor;
		boolean changed = FALSE;

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			short encounter = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index);
			struct scenario *scenario = global_scenario_get();
			char const *owner;
			long q;

			/* (the squad that holds the encounter now: the one whose name encounter_write gave it) */
			if (!scenario || encounter < 0 || encounter >= scenario->ai_encounters.count)
				continue;
			owner = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter, struct encounter_definition)->name;
			for (q = 0; q < h3s.squad_count; q++)
			{
				struct h3s_squad const *sq = &h3s.squads[q];

				if (sq->encounter == encounter && sq->placed && sq->spare && !strcmp(sq->name, owner) && actor->meta.team_index != sq->spare->team)
				{
					actor_set_team(iterator.datum_index, sq->spare->team);
					if (actor->meta.unit_index != NONE && object_try_and_get(actor->meta.unit_index))
						object_get(actor->meta.unit_index)->object.owner_team_index = sq->spare->team;
					/* (and the actor's own team - actor_set_team sets only its unit's (the engine's own rule; h2_ai.c
					sets both for the same reason). Milestone B's 020: command_center_marines05, placed in barracks_pack1_01's
					encounter (team 3), kept actors of team 3 in Marine bodies of team 2: they shot the Marines, the Arbiter,
					Johnson and the player in the command centre from 5 s in, killed 01_marine_e1 before he led the player to
					the door, so cave_a_door_command never opened, and the player's body went to 0 by 39 s.
					HALO_H3_SPARE_ACTOR_TEAM=0: the unit's only, as before) */
					if (!(HALO_ENV_TICK("HALO_H3_SPARE_ACTOR_TEAM") && !atoi(HALO_ENV_TICK("HALO_H3_SPARE_ACTOR_TEAM"))))
					{
						actor->meta.team_index = sq->spare->team;
						changed = TRUE;
					}
					h3s.spare_teams_set++;
					break;
				}
			}
		}
		if (changed)
			ai_update_team_status();
	}
	giants_update();
	vehicles_look_test();
	test_tour();
	segment_check(&point);
	mission_won_update();
	parts_deferred_place();
	h3cin_update();
	autowalk();
	run_update();
	survival_wave_update();
	h3_survival_kills_update();
	if (h3s.log && HALO_ENV_TICK("HALO_H3_AI_DEBUG") && atoi(HALO_ENV_TICK("HALO_H3_AI_DEBUG")) >= 2 && (h3s.clock % 150) == 0)
		bipeds_debug();
	/* (HALO_H3_AI_DEBUG: where each script's thread is, once it has settled; HALO_H3_THREAD_DUMP_EVERY=n: every n ticks too) */
	if (h3s.log && (h3s.clock == 120 || (HALO_ENV_TICK("HALO_H3_THREAD_DUMP_EVERY") && atol(HALO_ENV_TICK("HALO_H3_THREAD_DUMP_EVERY")) > 0 &&
		h3s.clock % atol(HALO_ENV_TICK("HALO_H3_THREAD_DUMP_EVERY")) == 0)))
	{
		/* (no size given, so the check below catches a step kind added without its name - the AI merge left
		ai_grenades' NULL in the thread dump) */
		static char const *const kinds[] = { "end", "wait", "sleep", "place", "erase", "kill", "wake", "call", "set", "jump", "jump unless",
			"zone set", "allegiance", "objective", "won", "bink", "text", "zone volume", "save", "device", "object", "teleport", "device group", "fly", "speed", "unload", "load", "enter",
			"command script", "erase current", "unit kill", "player exit", "volume teleport", "point teleport", "vehicle exit", "vignette", "reserve seat", "device flag",
			"kill volume", "ai grenades", "sleep other", "shield", "equipment", "sound", "disregard", "migrate", "survival", "wave", "objective reset", "progress", "camera", "cannot die", "take damage" };
		typedef char kinds_names_every_step_kind[NUMBEROF(kinds) == NUMBER_OF_STEP_KINDS ? 1 : -1];

		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];

			if (t->type == 0 || t->running)
			{
				char text[200];

				text[0] = 0;
				if (t->running && t->pc >= 0 && t->pc < h3s.step_count && h3s.steps[t->pc].kind == _step_wait)
					expression_print((unsigned long)h3s.steps[t->pc].a, text, sizeof(text), 0);
				platform_log("h3 campaign: thread %s (type %d): %s, at step %ld of its %ld.. (%s), depth %d, asleep until %ld %s", t->name, (int)t->type,
					t->running ? "running" : "ended", t->pc - t->first_step, t->first_step,
					t->pc >= 0 && t->pc < h3s.step_count && h3s.steps[t->pc].kind < NUMBER_OF_STEP_KINDS ? kinds[h3s.steps[t->pc].kind] : "?",
					(int)t->depth, t->wake_tick, text);
			}
		}
	}
}


#endif /* !HALO_VITA (the campaign) */

/* ---------- Halo 3's scenario kill triggers (h3pc5)

A multiplayer level's kill trigger volumes (scnr 0x484, 2 bytes each: a trigger
volume's index - found against Guardian's kill_drop, Construct's
kill_bottom and two struts, Last Resort's kill_safety_net): every biped
in one dies, every other object with no parent in one goes, as Halo 2's
(h2_scripts.c kill_volumes_update) - Halo 3 deals them the same. Without
them a player or bot that fell off Guardian's walkways stood alive on the
collision far below, in no drawn level, for the rest of the match (the
"teal void"). The make reads them (h3_level.c), the scripts' update
applies them each tick. cheat_deathless_player keeps the players alive in
them, as Halo 2's. HALO_H3_KILL_VOLUMES=0: none (the old behavior) */
enum
{
	H3K_SCNR_KILL_TRIGGERS = 0x484,
	H3K_MAXIMUM = 32
};

static struct
{
	char map[64];
	boolean multiplayer;
	long count;
	struct h3s_volume volumes[H3K_MAXIMUM];
	short index[H3K_MAXIMUM];       /* (the trigger volume's: the scripts' kill_volume_enable/disable name it) */
	long kills, taken;
	/* (a mission's - the player killed in an enabled kill trigger or below the made BSP's world) */
	long campaign_kills, campaign_put_back, campaign_unplaced;
	/* (a multiplayer level's add_recycling_volume: the volume, how many things it may keep) */
	struct h3s_volume recycling;
	short recycling_most;
	boolean recycling_set;
	long recycled, recycling_tick;
} h3k;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3k);

#if !defined(HALO_VITA)
/* (the play harness) the put-backs so far */
static long campaign_put_backs(void)
{
	return h3k.campaign_put_back;
}
#endif

/* a trigger volume of the scenario's, read */
static boolean kill_volume_read(struct h3_cache *cache, unsigned long volumes, long volume_count, long index, struct h3s_volume *o)
{
	unsigned char const *v;
	int k;

	if (index < 0 || index >= volume_count ||
		!(v = h3_cache_at(cache, volumes + H3S_VOLUME_SIZE * (unsigned long)index, H3S_VOLUME_SIZE)))
	{
		return FALSE;
	}
	snprintf(o->name, sizeof(o->name), "%s", h3_cache_string(cache, get32(v)));
	for (k = 0; k < 3; k++)
	{
		o->forward[k] = getf(v + 0xC + 4 * k);
		o->up[k] = getf(v + 0x18 + 4 * k);
		o->corner[k] = getf(v + 0x24 + 4 * k);
		o->extents[k] = getf(v + 0x30 + 4 * k);
		if (!(o->extents[k] >= 0.0f && o->extents[k] < 1e6f))
			o->extents[k] = 0.0f;
	}
	o->left[0] = o->up[1] * o->forward[2] - o->up[2] * o->forward[1];
	o->left[1] = o->up[2] * o->forward[0] - o->up[0] * o->forward[2];
	o->left[2] = o->up[0] * o->forward[1] - o->up[1] * o->forward[0];
	return TRUE;
}

/* the calls of one function in the scenario's scripts, whichever script they
are in: each call's first argument_count arguments as their constants' 32 bits
(a name or a volume its low 16). A level with no scripts has none */
long h3_script_calls_find(
	struct h3_cache *cache,
	unsigned long scenario,
	char const *function,
	long argument_count,
	unsigned long (*arguments)[H3_SCRIPT_CALL_ARGUMENTS],
	long maximum)
{
	long count = 0, i, found = 0;
	unsigned long elements = 0, size = 0, bytes = 0;
	unsigned char *expressions = NULL;
	char *strings = NULL;

	/* (a level with no scripts keeps an empty table of expressions) */
	if (argument_count > H3_SCRIPT_CALL_ARGUMENTS ||
		!h3_cache_block(cache, scenario + H3S_SCNR_SCRIPTS, H3S_SCRIPT_SIZE, &count, &elements) || count < 1 ||
		!h3_cache_block(cache, scenario + H3S_SCNR_EXPRESSIONS, H3S_EXPRESSION_SIZE, &count, &elements) || count < 1 ||
		count > H3S_MAXIMUM_EXPRESSIONS || !h3_cache_data(cache, scenario + H3S_SCNR_STRINGS, &size, &bytes) || size < 1 || size > 0x400000)
	{
		return 0;
	}
	expressions = malloc((size_t)count * H3S_EXPRESSION_SIZE);
	strings = malloc(size + 1);
	if (expressions && strings && h3_cache_read(cache, elements, (unsigned long)count * H3S_EXPRESSION_SIZE, expressions) &&
		h3_cache_read(cache, bytes, size, strings))
	{
		strings[size] = 0;
		for (i = 0; i < count && found < maximum; i++)
		{
			unsigned char const *e = expressions + H3S_EXPRESSION_SIZE * i;
			unsigned long at;
			long k;

			if (get16(e) == 0 || (get16(e + 6) & 0xFF) != H3S_EXPRESSION_GROUP)
				continue;
			/* (the function's name, then its arguments) */
			at = get32(e + 0x10) & 0xFFFF;
			if (at >= (unsigned long)count || get32(expressions + H3S_EXPRESSION_SIZE * at + 0xC) >= size ||
				strcmp(strings + get32(expressions + H3S_EXPRESSION_SIZE * at + 0xC), function))
			{
				continue;
			}
			for (k = 0; k < argument_count; k++)
			{
				at = get32(expressions + H3S_EXPRESSION_SIZE * at + 8) & 0xFFFF;
				if (at >= (unsigned long)count)
					break;
				arguments[found][k] = get32(expressions + H3S_EXPRESSION_SIZE * at + 0x10);
			}
			if (k == argument_count)
				found++;
		}
	}
	free(expressions);
	free(strings);
	return found;
}

/* a trigger volume of the scenario's as an oriented box */
boolean h3_trigger_box_read(struct h3_cache *cache, unsigned long scenario, long index, struct h3_trigger_box *box)
{
	struct h3s_volume volume;
	long count = 0;
	unsigned long volumes = 0;

	memset(&volume, 0, sizeof(volume));
	if (!h3_cache_block(cache, scenario + H3S_SCNR_TRIGGER_VOLUMES, H3S_VOLUME_SIZE, &count, &volumes) ||
		!kill_volume_read(cache, volumes, count, index, &volume))
	{
		return FALSE;
	}
	snprintf(box->name, sizeof(box->name), "%s", volume.name);
	memcpy(box->axis[0], volume.forward, sizeof(box->axis[0]));
	memcpy(box->axis[1], volume.left, sizeof(box->axis[1]));
	memcpy(box->axis[2], volume.up, sizeof(box->axis[2]));
	memcpy(box->corner, volume.corner, sizeof(box->corner));
	memcpy(box->extents, volume.extents, sizeof(box->extents));
	return TRUE;
}

/* A multiplayer level's scripts are not run here (h3_level.c gathers a
mission's alone). Construct's, Guardian's, Narrows' and Epitaph's do one
thing, every ten seconds for as long as the level is played:
(add_recycling_volume garbage 0 5), a trigger volume far under the level
that keeps none of what falls in. That call is looked for and done here
(recycling_update). HALO_H3_RECYCLING=0: not, what falls stays */
static void recycling_gather(struct h3_cache *cache, unsigned long scenario)
{
	unsigned long call[1][H3_SCRIPT_CALL_ARGUMENTS];
	unsigned long volumes = 0;
	long volume_count = 0;

	if (getenv("HALO_H3_RECYCLING") && !atoi(getenv("HALO_H3_RECYCLING")))
		return;
	if (h3_script_calls_find(cache, scenario, "add_recycling_volume", 2, call, 1) == 1 &&
		h3_cache_block(cache, scenario + H3S_SCNR_TRIGGER_VOLUMES, H3S_VOLUME_SIZE, &volume_count, &volumes) &&
		kill_volume_read(cache, volumes, volume_count, (short)(call[0][0] & 0xFFFF), &h3k.recycling))
	{
		h3k.recycling_most = (short)(call[0][1] & 0xFFFF);
		h3k.recycling_set = TRUE;
		platform_log("h3 level: recycling volume %s: keeps %d, corner %.1f %.1f %.1f, extents %.1f %.1f %.1f", h3k.recycling.name,
			(int)h3k.recycling_most, h3k.recycling.corner[0], h3k.recycling.corner[1], h3k.recycling.corner[2],
			h3k.recycling.extents[0], h3k.recycling.extents[1], h3k.recycling.extents[2]);
	}
}

void h3_kill_volumes_gather(struct h3_cache *cache, unsigned long scenario)
{
	long count = 0, volume_count = 0, i;
	unsigned long elements = 0, volumes = 0;
	char const *setting = getenv("HALO_H3_KILL_VOLUMES");
	boolean odst = h3_level_odst();

	h3k.count = 0;
	h3k.map[0] = 0;
	h3k.multiplayer = FALSE;
	h3k.recycling_set = FALSE;
	h3k.recycled = 0;
	h3k.recycling_tick = 0;
	h3_auto_turrets_clear();
	h3_vehicle_stall_clear();
	if (!cache || odst)
		return;
	h3_vehicle_stall_gather(cache);
	/* (a multiplayer level's alone: a mission's are its scripts' to enable
	and disable - kill_volume_enable / kill_volume_disable, The Ark's
	f3_manage_kill_volumes - and taken as always on they killed the squads
	The Ark places inside kill_volume_f5_back) */
	{
		long t, tags = h3_cache_tag_count(cache);
		boolean multiplayer = FALSE;

		for (t = 0; t < tags; t++)
		{
			struct h3_cache_tag tag;

			if (h3_cache_tag_get(cache, t, &tag) && tag.group_tag == 'scnr' && tag.address == scenario)
			{
				/* (the scenario's type, 1 a multiplayer level: the map packs' levels are under levels\dlc, and with the
				path alone their kill triggers were a mission's - the player put back, bots never killed - and their
				recycling and auto turrets never armed) */
				multiplayer = strstr(h3_cache_tag_name(cache, t), "\\multi\\") != NULL || h3_cache_read16(cache, scenario) == 1;
				break;
			}
		}
		h3k.multiplayer = multiplayer;
		/* (a mission's too - for the player alone, each on until the scripts disable it (020's
		kill_evac_elevator is disabled while the evac lift is made and enabled after). HALO_H3_CAMPAIGN_KILL_VOLUMES=0:
		none, as before) */
		if ((setting && !atoi(setting)) ||
			(!multiplayer && getenv("HALO_H3_CAMPAIGN_KILL_VOLUMES") && !atoi(getenv("HALO_H3_CAMPAIGN_KILL_VOLUMES"))))
			return;
	}
	snprintf(h3k.map, sizeof(h3k.map), "%s", h3_cache_name(cache));
	if (h3k.multiplayer)
	{
		recycling_gather(cache, scenario);
		h3_auto_turrets_gather(cache, scenario);
	}
	if (!h3_cache_block(cache, scenario + H3K_SCNR_KILL_TRIGGERS, 2, &count, &elements) || count <= 0 ||
		!h3_cache_block(cache, scenario + H3S_SCNR_TRIGGER_VOLUMES, H3S_VOLUME_SIZE, &volume_count, &volumes))
	{
		return;
	}
	for (i = 0; i < count && h3k.count < H3K_MAXIMUM; i++)
	{
		short index = h3_cache_read16(cache, elements + 2 * (unsigned long)i);
		struct h3s_volume *o = &h3k.volumes[h3k.count];

		if (!kill_volume_read(cache, volumes, volume_count, index, o))
			continue;
		h3k.index[h3k.count++] = index;
		platform_log("h3 level: kill trigger %s (volume %d): corner %.1f %.1f %.1f, extents %.1f %.1f %.1f, forward %.2f %.2f %.2f, up %.2f %.2f %.2f",
			o->name, (int)index, o->corner[0], o->corner[1], o->corner[2], o->extents[0], o->extents[1], o->extents[2], o->forward[0],
			o->forward[1], o->forward[2], o->up[0], o->up[1], o->up[2]);
	}
}

static boolean kill_volume_holds(struct h3s_volume const *v, real_point3d const *point)
{
	float d[3];
	int k;

	d[0] = point->x - v->corner[0];
	d[1] = point->y - v->corner[1];
	d[2] = point->z - v->corner[2];
	for (k = 0; k < 3; k++)
	{
		float const *axis = k == 0 ? v->forward : k == 1 ? v->left : v->up;
		float along = d[0] * axis[0] + d[1] * axis[1] + d[2] * axis[2];

		if (along < 0.0f || along > v->extents[k])
			return FALSE;
	}
	return TRUE;
}

/* (h3pc5, a multiplayer level's: a mission's structure BSPs are made one
at a time as its zone sets change, and a unit in another one's space is
not out of the world - 608 false put-backs on The Covenant) a biped fallen
below the loaded structure BSP's world bounds -
through a seam, off an edge no kill trigger covers, or put there - is
killed too, as Halo 3 kills what falls out of its level (it fell for ever
before: The Pit, a player at z -999 for the rest of the match, the level
above him undrawn). With cheat_deathless_player a player's unit in a kill
trigger or below the world is put back where it last stood clear of both,
as Halo 2's out-of-world rule does (h2_scripts.c) - the harnesses' placed
players stood at the bottom of Guardian for minutes. HALO_H3_OUT_OF_WORLD=0:
no floor rule, and the deathless players left where they are */
static boolean h3_out_of_world_on(void)
{
	static int setting = -1;

	if (setting < 0)
		setting = !(getenv("HALO_H3_OUT_OF_WORLD") && !atoi(getenv("HALO_H3_OUT_OF_WORLD")));
	return setting != 0;
}

#if !defined(HALO_VITA)
/* (on 110 a put-back kept the fall's speed - the player was put back at 28.3 65.9 25.6 and was in
kill_reactor_goo 12 units away and 18 lower within half a second, 135 times -: he is put back standing still, as a player who
respawns. HALO_H3_PUT_BACK_STILL=0: the speed kept, as before) */
static void campaign_put_back_still(long unit)
{
	struct object_datum *object = object_try_and_get(unit);

	if (!object || (HALO_ENV_TICK("HALO_H3_PUT_BACK_STILL") && !atoi(HALO_ENV_TICK("HALO_H3_PUT_BACK_STILL"))))
		return;
	object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
	object->object.angular_velocity.i = object->object.angular_velocity.j = object->object.angular_velocity.k = 0.0f;
}
#endif

#if !defined(HALO_VITA)
/* (before, a mission had no death below the world - h3_kill_volumes_update returned unless
multiplayer - and a player who fell out of the level fell for ever: the "killed" in earlier logs was the play harness's own)
the player of a mission killed in a kill trigger volume the scripts have not disabled, or below the made structure BSP's world
bounds (the made BSP is always the one he is in: the parts follow him). With cheat_deathless_player he is put back where he last
stood clear instead, as in multiplayer. AI and objects are left alone: a squad of another BSP's space is not below its own
world (608 false put-backs on The Covenant, h3pc5). HALO_H3_OUT_OF_WORLD=0: no floor rule */
static void campaign_kills_update(void)
{
	static real_point3d last_clear;
	static boolean clear_seen;
	static short ground_ticks;
	static void const *scenario_seen;
	static long logged_bsp = -100;
	/* (the clear places of the last 8 s, one a second; a put-back again within 10 s goes one
	older each time - 120's put-back spot sat on the edge he fell from: 1680 put-backs in 337 s. And all of it forgotten
	on a revert or a BSP switch: a place from before them is not one to put him back to) */
	static real_point3d clear_ring[8];
	static long clear_ring_count, clear_ring_tick, last_put_back = -1000, put_back_run;
	static unsigned long reverts_seen;
	static short bsp_seen = -100;
	/* (an entry with no clear place yet - after a revert or a BSP switch - was silent: logged once an entry) */
	static boolean inside_logged;
	static real_point3d older_clear;
	static boolean older_seen;
	long player = local_player_get_player_index(0);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;
	struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;
	struct structure_bsp *bsp = global_structure_bsp_get();
	real_point3d center;
	boolean below = FALSE;
	long k, in = NONE;
	char const *scripted = NULL;

	if (scenario_seen != global_scenario_get() || reverts_seen != game_state_port_revert_count() || bsp_seen != global_structure_bsp_index)
	{
		/* (the last clear place kept as a fallback across a BSP switch - the same world space - not a
		revert or another level) */
		older_seen = clear_seen && scenario_seen == global_scenario_get() && reverts_seen == game_state_port_revert_count();
		older_clear = last_clear;
		scenario_seen = global_scenario_get();
		reverts_seen = game_state_port_revert_count();
		bsp_seen = global_structure_bsp_index;
		clear_seen = FALSE;
		ground_ticks = 0;
		clear_ring_count = 0;
		put_back_run = 0;
	}
	if (!object || TEST_FLAG(object->object.damage_flags, _object_dead_bit) || !bsp)
	{
		campaign_script_kill = NULL;
		return;
	}
	if (h3s.switching)
		return;
	/* (the harness's move into another structure BSP's volume is not judged by the made BSP's world
	until that BSP is made (segment_check takes 3 ticks; 1 s at most): on 100 the player was put "below the world" of BSP 3 at the beach
	volume and put back 205 units away, six times. HALO_H3_ASSIST_GRACE=0: judged at once, as before) */
	if (h3r.pending_volume != NONE && h3_level_made_bsp() == h3r.pending_made && h3s.clock >= h3r.last_move && h3s.clock - h3r.last_move < 30 &&
		!(HALO_ENV_TICK("HALO_H3_ASSIST_GRACE") && !atoi(HALO_ENV_TICK("HALO_H3_ASSIST_GRACE"))))
		return;
	if (logged_bsp != global_structure_bsp_index)
	{
		logged_bsp = global_structure_bsp_index;
		platform_log("h3 campaign: structure BSP %d's world bounds: z %.1f .. %.1f (the player dies below %.1f)", (int)global_structure_bsp_index,
			bsp->world_bounds.z0, bsp->world_bounds.z1, bsp->world_bounds.z0 - 5.0f);
	}
	center = object->object.bounding_sphere_center;
	if (object->object.parent_object_index != NONE && object_try_and_get(object->object.parent_object_index))
		center = object_get(object->object.parent_object_index)->object.bounding_sphere_center;
	for (k = 0; k < h3k.count && in == NONE; k++)
		if (h3k.index[k] >= 0 && h3k.index[k] < H3S_MAXIMUM_VOLUMES && !h3s.kill_volume_off[h3k.index[k]] && kill_volume_holds(&h3k.volumes[k], &center))
			in = k;
	if (h3_out_of_world_on() && center.z < bsp->world_bounds.z0 - 5.0f)
		below = TRUE;
	/* (a script's unit_kill of the deathless player: as a kill volume named by the script) */
	scripted = !below && in == NONE ? campaign_script_kill : NULL;
	campaign_script_kill = NULL;
	if (in == NONE && !below && !scripted)
	{
		inside_logged = FALSE;
		if (object->object.parent_object_index == NONE && biped_get(unit)->biped.airborne_ticks > 0)
			ground_ticks = 0;
		else if (ground_ticks < SHORT_MAX)
			ground_ticks++;
		if (object->object.location.cluster_index != NONE && ground_ticks >= 30)
		{
			last_clear = object->object.position, clear_seen = TRUE;
			if (h3s.clock - clear_ring_tick >= 30 || h3s.clock < clear_ring_tick)
			{
				clear_ring_tick = h3s.clock;
				clear_ring[clear_ring_count % 8] = last_clear;
				clear_ring_count++;
			}
		}
		return;
	}
	if (cheat.deathless_player)
	{
		if (clear_seen && object->object.parent_object_index == NONE)
		{
			put_back_run = h3s.clock - last_put_back < 300 && h3s.clock >= last_put_back ? put_back_run + 1 : 0;
			last_put_back = h3s.clock;
			if (put_back_run > 0 && clear_ring_count > 1)
			{
				long back = put_back_run < clear_ring_count ? put_back_run : clear_ring_count - 1;

				if (back > 7)
					back = 7;
				last_clear = clear_ring[(clear_ring_count - 1 - back) % 8];
			}
			h3k.campaign_put_back++;
			/* (the volume and the place named - 2313 put-backs could not be told apart) */
			run_event("death", "the player %s%s at %.1f %.1f %.1f (z %.1f, structure BSP %d): deathless - put back at %.1f %.1f %.1f",
				below ? "is below the world" : "is in a kill volume ", below ? "" : scripted ? scripted : h3k.volumes[in].name, center.x, center.y, center.z,
				center.z, (int)global_structure_bsp_index, last_clear.x, last_clear.y, last_clear.z);
			object_set_position(unit, &last_clear, NULL, NULL);
			campaign_put_back_still(unit);
		}
		else if (older_seen && object->object.parent_object_index == NONE && !(HALO_ENV_TICK("HALO_H3_PUT_BACK_OLDER") && !atoi(HALO_ENV_TICK("HALO_H3_PUT_BACK_OLDER"))))
		{
			struct location location;
			real_point3d up = older_clear;

			/* (no clear place yet since a BSP switch - the one from before it, when it is in a cluster of
			the BSP made now. HALO_H3_PUT_BACK_OLDER=0: left there, logged, as the line below) */
			up.z += 0.5f;
			scenario_location_from_point(&location, &up);
			if (location.cluster_index != NONE)
			{
				h3k.campaign_put_back++;
				run_event("death", "the player %s%s at %.1f %.1f %.1f (z %.1f, structure BSP %d): deathless - put back at %.1f %.1f %.1f (where he "
					"stood clear before the BSP switch)", below ? "is below the world" : "is in a kill volume ", below ? "" : scripted ? scripted : h3k.volumes[in].name,
					center.x, center.y, center.z, center.z, (int)global_structure_bsp_index, older_clear.x, older_clear.y, older_clear.z);
				object_set_position(unit, &older_clear, NULL, NULL);
				campaign_put_back_still(unit);
				return;
			}
			older_seen = FALSE;
		}
		/* (a script's kill with no clear place since a BSP switch - on 050 the assist into tv_la_01a (BSP 5) dropped
		him into gs_la_kill_player's volume -: back where the harness's assist took him from (within 10 s of it), a put-back;
		with none, killed as the scripts say) */
		if (scripted && !(clear_seen && object->object.parent_object_index == NONE))
		{
			if (h3r.mode == 2 && h3p.assist_clock && h3s.clock >= h3p.assist_clock && h3s.clock - h3p.assist_clock < 300 &&
				object->object.parent_object_index == NONE)
			{
				h3k.campaign_put_back++;
				run_event("death", "the player is in a kill volume %s at %.1f %.1f %.1f (z %.1f, structure BSP %d): deathless - put back at %.1f %.1f "
					"%.1f (where the harness's assist took him from)", scripted, center.x, center.y, center.z, center.z, (int)global_structure_bsp_index,
					h3p.assist_from.x, h3p.assist_from.y, h3p.assist_from.z);
				object_set_position(unit, &h3p.assist_from, NULL, NULL);
				campaign_put_back_still(unit);
			}
			else
			{
				run_event("death", "%s kills the player (unit_kill; no clear place to put him back)", scripted);
				unit_kill(unit);
			}
			return;
		}
		if (!(clear_seen && object->object.parent_object_index == NONE) && !inside_logged)
		{
			inside_logged = TRUE;
			h3k.campaign_unplaced++;
			run_event("death", "the player %s%s at %.1f %.1f %.1f (z %.1f, structure BSP %d): deathless - no clear place yet (%s) - left there",
				below ? "is below the world" : "is in a kill volume ", below ? "" : scripted ? scripted : h3k.volumes[in].name, center.x, center.y, center.z,
				center.z, (int)global_structure_bsp_index, object->object.parent_object_index != NONE ? "in a seat" : "since a revert or a BSP switch");
		}
		return;
	}
	if (scripted)
	{
		run_event("death", "%s kills the player (unit_kill)", scripted);
		unit_kill(unit);
		return;
	}
	h3k.campaign_kills++;
	platform_log("h3 campaign: the player killed: %s at %.1f %.1f %.1f (structure BSP %d)", below ? "below the world" : h3k.volumes[in].name,
		center.x, center.y, center.z, (int)global_structure_bsp_index);
	run_event("death", "the player killed: %s%s at %.1f %.1f %.1f (structure BSP %d, world bottom %.1f)", below ? "below the world" : "kill volume ",
		below ? "" : h3k.volumes[in].name, center.x, center.y, center.z, (int)global_structure_bsp_index, bsp->world_bounds.z0);
	unit_kill(unit);
}
#endif

#if !defined(HALO_VITA)
/* (co-op, h3_coop.c) player1..3 killed in a kill trigger volume the scripts
have not disabled, or below the made structure BSP's world bounds, as the
first player is (campaign_kills_update); the shared engine respawns them
beside a living teammate. With cheat_deathless_player: left alone */
static void campaign_kills_coop_update(void)
{
	struct structure_bsp *bsp = global_structure_bsp_get();
	short slot;

	if (!h3_coop_active() || !bsp || h3s.switching || cheat.deathless_player)
		return;
	for (slot = 1; slot < H3_COOP_MAXIMUM_PLAYERS; slot++)
	{
		long unit = player_slot_unit(slot), k, in = NONE;
		struct object_datum *object = unit != NONE ? object_get(unit) : NULL;
		real_point3d center;
		boolean below;

		if (!object || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		center = object->object.bounding_sphere_center;
		if (object->object.parent_object_index != NONE && object_try_and_get(object->object.parent_object_index))
			center = object_get(object->object.parent_object_index)->object.bounding_sphere_center;
		for (k = 0; k < h3k.count && in == NONE; k++)
			if (h3k.index[k] >= 0 && h3k.index[k] < H3S_MAXIMUM_VOLUMES && !h3s.kill_volume_off[h3k.index[k]] && kill_volume_holds(&h3k.volumes[k], &center))
				in = k;
		below = h3_out_of_world_on() && center.z < bsp->world_bounds.z0 - 5.0f;
		if (in == NONE && !below)
			continue;
		h3k.campaign_kills++;
		run_event("death", "co-op player %d killed: %s%s at %.1f %.1f %.1f (structure BSP %d)", (int)slot, below ? "below the world" : "kill volume ",
			below ? "" : h3k.volumes[in].name, center.x, center.y, center.z, (int)global_structure_bsp_index);
		unit_kill(unit);
	}
}
#endif

/* a game type's flag, ball or bomb is never deleted here: the engine holds it by index and halts the host when one goes
("weapon_is_flag" in object_delete). Its game type takes it home once it has lain untouched for its time: made so at once
for one a kill volume has (INFERRED: as Halo 3's objectives do; not measured) */
static boolean objective_item(long object_index, struct object_datum const *object)
{
	return object->object.type == _object_type_weapon && weapon_is_flag(object_index);
}

/* a body still holding a weapon: not garbage yet. The weapon in a unit's
hands drops some way into its death animation (units.c,
weapon_drop_delay_ticks: a quarter to three quarters of its frames), the
rest of its weapons as it dies. A flag carrier's body taken in that time
took the flag with it, which the engine refuses (objects.c #829,
object_delete_initial_recursive: a halt; Orbital's volume holds the whole
level). Its weapon drops, and a later pass takes the body */
static boolean recycling_body_holds_weapon(struct unit_datum const *unit)
{
	long slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		if (unit->unit.weapon_object_indices[slot] != NONE)
			return TRUE;
	}
	return FALSE;
}

/* what lies in the level's recycling volume past the number it keeps -
loose weapons and equipment, bodies no player watches - taken, every ten
seconds as the level's script asks. Vehicles are not: one past the edge
falls on (above) */
static void recycling_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long tick = (long)game_time_get(), found = 0;

	if (!h3k.recycling_set || (tick >= h3k.recycling_tick && tick < h3k.recycling_tick + 300))
		return;
	h3k.recycling_tick = tick;
	object_iterator_new(&iterator, _object_mask_biped | _object_mask_item, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		if (object->object.parent_object_index != NONE || !kill_volume_holds(&h3k.recycling, &object->object.bounding_sphere_center))
			continue;
		if (object->object.type == _object_type_biped)
		{
			long player_index = ((struct unit_datum *)object)->unit.player_index;

			if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
				(player_index != NONE && player_get(player_index)->unit_index == iterator.index) ||
				recycling_body_holds_weapon((struct unit_datum *)object))
			{
				continue;
			}
		}
		/* (garbage alone: dropped weapons and the dead - not an item the map made that nobody has held, nor a flag, ball
		or bomb. Sandbox's volume holds the whole level, where Construct's and Guardian's lie far under it) */
		else if (h3_gameplay_item_unheld_spawn(iterator.index) || (weapon_try_and_get(iterator.index) && weapon_is_flag(iterator.index)))
			continue;
		if (objective_item(iterator.index, object) || found++ < h3k.recycling_most)
			continue;
		platform_log("h3 level: recycling volume %s took %s %08lx at %.1f %.1f %.1f", h3k.recycling.name,
			tag_get_name(object->definition_index), (unsigned long)iterator.index, object->object.bounding_sphere_center.x,
			object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z);
		object_delete(iterator.index);
		h3k.recycled++;
	}
}

/* (tests only) "@equip recycle flag": the first local player put where the
first other team's CTF flag no one holds lies, which he picks up as he
would walking over it; "@equip recycle now [KEEP]": the recycling volume's
pass on this tick, keeping KEEP (else the level's number) of what it
holds. A repro of a carrier's body taken with the flag: the flag, "@equip
gp die", then a pass a few ticks on */
boolean h3_recycling_test_command(char const *command)
{
	int keep = -1;

	if (!command || strncmp(command, "@equip recycle ", 15))
		return FALSE;
	command += 15;
	if (!strcmp(command, "flag"))
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct object_iterator iterator;
		struct object_datum *object;
		long flag_index = NONE;

		object_iterator_new(&iterator, _object_mask_weapon, 0);
		while (player && flag_index == NONE && (object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
		{
			if (weapon_is_flag(iterator.index) && object->object.parent_object_index == NONE &&
				object->object.owner_team_index != player->team_index)
			{
				flag_index = iterator.index;
			}
		}
		if (flag_index != NONE && player->unit_index != NONE)
		{
			real_point3d at = object_get(flag_index)->object.position;

			at.z += 0.1f;
			object_set_position(player->unit_index, &at, NULL, NULL);
		}
		platform_log("h3 level: recycle test: flag %08lx%s", (unsigned long)flag_index, flag_index != NONE ? ", the player put at it" : "");
		return TRUE;
	}
	if (!strcmp(command, "now") || sscanf(command, "now %d", &keep) == 1)
	{
		short most = h3k.recycling_most;
		long recycled = h3k.recycled;

		if (keep >= 0)
			h3k.recycling_most = (short)keep;
		h3k.recycling_tick = (long)game_time_get() + 1;
		recycling_update();
		h3k.recycling_most = most;
		platform_log("h3 level: recycle test: %s, %ld taken", h3k.recycling_set ? "a pass" : "no recycling volume", h3k.recycled - recycled);
		return TRUE;
	}
	return FALSE;
}

void h3_kill_volumes_update(void)
{
	enum { PLAYERS = 16 };
	static real_point3d last_clear[PLAYERS];
	static boolean clear_seen[PLAYERS];
	static short ground_ticks[PLAYERS];
	static void const *scenario_seen;
	struct object_iterator iterator;
	struct object_datum *object;
	struct structure_bsp *bsp;
	boolean floor_rule = h3_out_of_world_on();
	boolean barriers = !forge_map_barriers_off();

	if (!h3_level_direct_loaded() || game_connection() == _game_connection_network_client)
		return;
	if (!h3k.multiplayer)
	{
#if !defined(HALO_VITA)
		campaign_kills_update();
		campaign_kills_coop_update();
#endif
		return;
	}
	recycling_update();
	if (!h3k.count && !floor_rule)
		return;
	bsp = global_structure_bsp_get();
	if (scenario_seen != global_scenario_get())
	{
		scenario_seen = global_scenario_get();
		memset(clear_seen, 0, sizeof(clear_seen));
		memset(ground_ticks, 0, sizeof(ground_ticks));
	}
	object_iterator_new(&iterator, _object_mask_unit | _object_mask_item, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		real_point3d center = object->object.bounding_sphere_center;
		boolean biped = object->object.type == _object_type_biped, below = FALSE;
		long player_index = biped ? ((struct unit_datum *)object)->unit.player_index : NONE;
		short p = player_index != NONE ? (short)(DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) % PLAYERS) : NONE;
		long k;

		if (biped)
		{
			/* (as in the original game, a rider too - High Ground's shoreline kills the driver
			the update his vehicle carries him in; HALO_H3_SPEC_RULES=0: riders skipped, as before) */
			if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
				(object->object.parent_object_index != NONE && !h3_spec_rules()))
			{
				continue;
			}
		}
		else if (object->object.parent_object_index != NONE)
			continue;
		/* (the vehicle itself stays - rolled on and stopped, not taken; in the original game a kill volume does
		nothing to a vehicle (Last Resort's sea floor: undamaged) and one past a floorless edge falls without end,
		undamaged (z -836 after 20 s). So here it falls on, and only once it is
		far out of anyone's sight - 1000 wu below the world, empty - is it taken, so none falls for the rest of a match) */
		else if (object->object.type == _object_type_vehicle && h3_spec_rules())
		{
			long child;
			boolean ridden = FALSE;

			if (!floor_rule || !bsp || object->object.position.z >= bsp->world_bounds.z0 - 1000.0f)
				continue;
			for (child = object->object.first_child_object_index; child != NONE && !ridden; child = object_get(child)->object.next_object_index)
			{
				struct object_datum *c = object_get(child);

				ridden = c->object.type == _object_type_biped && !TEST_FLAG(c->object.damage_flags, _object_dead_bit);
			}
			if (ridden)
				continue;
			platform_log("h3 level: below the world: %s %08lx at %.1f %.1f %.1f taken (spec h3/vehicles.md V2-W1)",
				tag_get_name(object->definition_index), (unsigned long)iterator.index, center.x, center.y, center.z);
			object_delete(iterator.index);
			h3k.taken++;
			continue;
		}
		/* (a Forge layout with the map's barriers off: no kill trigger holds anything; below the world still kills) */
		for (k = barriers ? 0 : h3k.count; k < h3k.count && !kill_volume_holds(&h3k.volumes[k], &center); k++)
			;
		if (biped && floor_rule && bsp && object->object.position.z < bsp->world_bounds.z0 - 5.0f)
			below = TRUE;
		/* (High Ground's shoreline is a vertical kill plane at y -49.4 (+-0.1)
		from x -25 to +5 (measured; no further), every height, that kills any biped crossing it - a rider or on foot - in
		the same update, whatever its vitality; vehicles are not touched. Its own rule, apart from kill_water2's box, which
		lies below the rider. Shown as that box's kill. The bounding centre: a rider's own position is its seat's. Stock
		High Ground's alone: h3k.map is the header's name, which a custom map may share) */
		if (biped && barriers && k == h3k.count && !below && h3_spec_rules() && strstr(h3k.map, "deadlock") && center.y < -49.4f &&
			center.x > -25.5f && center.x < 5.5f && !halo2_mode_loaded_map_custom())
		{
			for (k = 0; k < h3k.count && strcmp(h3k.volumes[k].name, "kill_water2"); k++)
				;
			if (k == h3k.count)
				below = TRUE;
		}
		if (k == h3k.count && !below)
		{
			/* (on its feet a second running: a place taken mid-fall over
			Guardian's gap - or the tick a unit is put in the air, its
			airborne count not yet begun - was inside kill_drop's top again,
			and the player was put back there every tick) */
			if (p != NONE)
			{
				if (biped && biped_get(iterator.index)->biped.airborne_ticks > 0)
					ground_ticks[p] = 0;
				else if (ground_ticks[p] < SHORT_MAX)
					ground_ticks[p]++;
			}
			if (p != NONE && object->object.location.cluster_index != NONE && ground_ticks[p] >= 30)
			{
				last_clear[p] = object->object.position;
				clear_seen[p] = TRUE;
			}
			continue;
		}
		if (p != NONE && cheat.deathless_player)
		{
			if (floor_rule && clear_seen[p])
			{
				platform_log("h3 level: player %ld %s %s (z %.1f): put back at %.1f %.1f %.1f", player_index, below ? "below the world" : "in kill trigger",
					below ? "" : h3k.volumes[k].name, object->object.position.z, last_clear[p].x, last_clear[p].y, last_clear[p].z);
				object_set_position(iterator.index, &last_clear[p], NULL, NULL);
			}
			continue;
		}
		if (biped)
		{
			platform_log("h3 level: %s killed %s %08lx at %.1f %.1f %.1f%s", below ? "below the world:" : h3k.volumes[k].name,
				tag_get_name(object->definition_index), (unsigned long)iterator.index, center.x, center.y, center.z,
				p != NONE ? " (a player's)" : "");
			unit_kill(iterator.index);
			h3k.kills++;
		}
		else if (objective_item(iterator.index, object))
		{
			struct item_datum *item = (struct item_datum *)object;
			long long_ago = (long)game_time_get() - 60 * 60 * TICKS_PER_SECOND;

			if (item->item.last_owned_time > long_ago)
			{
				platform_log("h3 level: %s has %s %08lx at %.1f %.1f %.1f: its game type takes it home", h3k.volumes[k].name,
					tag_get_name(object->definition_index), (unsigned long)iterator.index, center.x, center.y, center.z);
				item->item.last_owned_time = long_ago;
			}
		}
		else
		{
			object_delete(iterator.index);
			h3k.taken++;
		}
	}
}

#if !defined(HALO_VITA)
/* (h3_ai.c) whether this engine's encounter is a squad a running command script commands (cs_run_command_script:
its follow and teleport left to the script) */
boolean h3_campaign_encounter_commanded(short encounter)
{
	long i, squad;

	if (encounter < 0 || !h3s.scripts)
		return FALSE;
	for (squad = 0; squad < h3s.squad_count; squad++)
		if (h3s.squads[squad].encounter == encounter)
			break;
	if (squad >= h3s.squad_count)
		return FALSE;
	for (i = 0; i < h3s.script_count; i++)
		if (h3s.scripts[i].running && h3s.scripts[i].cs_squad == (short)squad)
			return TRUE;
	return FALSE;
}

/* (h3_ai.c) whether a point is inside a campaign kill trigger volume the scripts have not disabled (the ledge
drop's landing) */
boolean h3_campaign_point_killed(real_point3d const *point)
{
	long k;

	if (h3k.multiplayer)
		return FALSE;
	for (k = 0; k < h3k.count; k++)
		if (h3k.index[k] >= 0 && h3k.index[k] < H3S_MAXIMUM_VOLUMES && !h3s.kill_volume_off[h3k.index[k]] && kill_volume_holds(&h3k.volumes[k], point))
			return TRUE;
	return FALSE;
}

/* ---------- (h3_ai_round1.c: Halo 3's objectives and tasks) the mission's squads,
its scripts' values and its trigger volumes as this file has them */

long h3_campaign_squad_count(void)
{
	return h3s.squads ? h3s.squad_count : 0;
}

/* a squad: its name, this engine's encounter (NONE), Halo 3's objective it is under as the scripts last set it (NONE),
its squad group, whether it is placed */
boolean h3_campaign_squad_get(long squad, char const **name, short *encounter, short *objective, short *group, boolean *placed)
{
	struct h3s_squad const *q;

	if (!h3s.squads || squad < 0 || squad >= h3s.squad_count)
		return FALSE;
	q = &h3s.squads[squad];
	*name = q->name;
	*encounter = q->encounter;
	*objective = q->objective;
	*group = q->parent;
	*placed = q->placed;
	return TRUE;
}

/* a squad group's parent group (NONE) */
short h3_campaign_group_parent(long group)
{
	return group >= 0 && group < h3s.group_count ? h3s.group_parent[group] : (short)NONE;
}

/* the value of a script of the scenario's (a task's activation condition: its root expression evaluated as the
mission's waits evaluate theirs); FALSE: not known here */
boolean h3_campaign_script_value(long script, float *value)
{
	*value = 0.0f;
	if (!h3s.scripts || script < 0 || script >= h3s.script_count)
		return FALSE;
	return evaluate(h3s.scripts[script].root, value, 0);
}

/* a script's name (the log's) */
char const *h3_campaign_script_name(long script)
{
	return h3s.scripts && script >= 0 && script < h3s.script_count ? h3s.scripts[script].name : "-";
}

/* ---------- the actors' command scripts' threads (h3_ai_round2.c) */

/* (patrol points) a point of a scripting point set (the set's index, the point's in it); FALSE none */
boolean h3_campaign_point_of(long set, long point, float *position)
{
	long k;

	if (!h3sv.sets || set < 0 || set >= h3sv.set_count || point < 0 || point >= h3sv.sets[set].count)
		return FALSE;
	k = h3sv.sets[set].first + point;
	if (k < 0 || k >= h3sv.point_count)
		return FALSE;
	memcpy(position, h3sv.points[k].position, sizeof(float) * 3);
	return TRUE;
}

long h3_campaign_script_count(void)
{
	return h3s.scripts ? h3s.script_count : 0;
}

/* a script's type (0 startup, 1 dormant, 2 continuous, 3 static, 4 command script), NONE */
short h3_campaign_script_type(long script)
{
	return h3s.scripts && script >= 0 && script < h3s.script_count ? h3s.scripts[script].type : (short)NONE;
}

unsigned long h3_campaign_script_root(long script)
{
	return h3s.scripts && script >= 0 && script < h3s.script_count ? h3s.scripts[script].root : 0xFFFFFFFFUL;
}

/* a call's function name and its first argument (0xFFFFFFFF none); FALSE not a call */
boolean h3_campaign_call(unsigned long datum, char *name, size_t size, unsigned long *first_argument)
{
	unsigned char const *e = datum != 0xFFFFFFFFUL ? expression_at(datum) : NULL, *f;

	if (!e || !expression_is_group(e) || !(f = expression_at(get32(e + 0x10))))
		return FALSE;
	snprintf(name, size, "%s", expression_text(f));
	*first_argument = expression_next(f);
	return TRUE;
}

unsigned long h3_campaign_next(unsigned long datum)
{
	unsigned char const *e = datum != 0xFFFFFFFFUL ? expression_at(datum) : NULL;

	return e ? expression_next(e) : 0xFFFFFFFFUL;
}

char const *h3_campaign_text(unsigned long datum)
{
	unsigned char const *e = datum != 0xFFFFFFFFUL ? expression_at(datum) : NULL;

	return e ? expression_text(e) : "";
}

/* an expression's value with ai_current_actor the squad's (NONE none); FALSE not known */
boolean h3_campaign_value_as(unsigned long datum, long squad, float *value)
{
	long was = h3s_current_squad;
	boolean known;

	*value = 0.0f;
	if (datum == 0xFFFFFFFFUL || !expression_at(datum))
		return FALSE;
	h3s_current_squad = squad;
	known = evaluate(datum, value, 0);
	h3s_current_squad = was;
	return known;
}

/* (set g v) of a command script's thread: the global known from here on */
boolean h3_campaign_set_global(unsigned long global_datum, unsigned long value_datum, long squad)
{
	unsigned char const *global = global_datum != 0xFFFFFFFFUL ? expression_at(global_datum) : NULL;
	unsigned long index;
	float value;
	long was = h3s_current_squad;

	if (!global || (get16(global + 6) & 0xFF) != H3S_EXPRESSION_GLOBAL || (index = get32(global + 0x10)) >= (unsigned long)h3s.global_count)
		return FALSE;
	h3s_current_squad = squad;
	h3s.globals[index].known = h3_campaign_value_as(value_datum, squad, &value);
	h3s.globals[index].value = value;
	h3s.globals[index].ai_value = ai_value_of(expression_at(value_datum));
	h3s_current_squad = was;
	if (h3s.globals[index].known)
		h3s.globals[index].unknowable = FALSE;
	return h3s.globals[index].known;
}

/* whether an expression tree calls a function whose name holds a word (a task's command script: Brute berserk) */
static boolean expression_mentions(unsigned long datum, char const *word, int depth)
{
	int guard = 0;

	for (; datum != 0xFFFFFFFFUL && depth < 24 && guard < 4096; guard++)
	{
		unsigned char const *e = expression_at(datum);

		if (!e)
			return FALSE;
		if (expression_is_group(e))
		{
			unsigned char const *name = expression_at(get32(e + 0x10));

			if (name && strstr(expression_text(name), word))
				return TRUE;
			if (name && expression_mentions(expression_next(name), word, depth + 1))
				return TRUE;
		}
		datum = expression_next(e);
	}
	return FALSE;
}

/* (h3_ai_round1.c) whether a script calls a function whose name holds the word */
boolean h3_campaign_script_mentions(long script, char const *word)
{
	if (!h3s.scripts || script < 0 || script >= h3s.script_count)
		return FALSE;
	return expression_mentions(h3s.scripts[script].root, word, 0);
}

/* the middle of a trigger volume by name (tests: put the player in it); FALSE none */
boolean h3_campaign_volume_middle(char const *name, real_point3d *middle)
{
	long i;

	for (i = 0; i < h3s.volume_count; i++)
	{
		struct h3s_volume const *v = &h3s.volumes[i];

		if (strcmp(v->name, name))
			continue;
		middle->x = v->corner[0] + 0.5f * (v->extents[0] * v->forward[0] + v->extents[1] * v->left[0] + v->extents[2] * v->up[0]);
		middle->y = v->corner[1] + 0.5f * (v->extents[0] * v->forward[1] + v->extents[1] * v->left[1] + v->extents[2] * v->up[1]);
		middle->z = v->corner[2] + 0.5f * (v->extents[0] * v->forward[2] + v->extents[1] * v->left[2] + v->extents[2] * v->up[2]);
		return TRUE;
	}
	return FALSE;
}

#endif /* !HALO_VITA (the campaign) */
#endif

#if !(defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL))

void h3_campaign_gather(struct h3_cache *cache, unsigned long scenario)
{
	(void)cache;
	(void)scenario;
}

void h3_campaign_gather_machines(struct h3_cache *cache)
{
	(void)cache;
}

boolean h3_campaign_net_devices_entry(int which, unsigned char *entry)
{
	(void)which;
	(void)entry;
	return FALSE;
}

void h3_campaign_net_devices_told(unsigned char const *entry)
{
	(void)entry;
}

void h3_campaign_coop_client_devices(void)
{
}

boolean h3_campaign_net_sound_entry(int which, unsigned char *entry)
{
	(void)which;
	(void)entry;
	return FALSE;
}

void h3_campaign_net_sound_told(unsigned char const *entry)
{
	(void)entry;
}

boolean h3_campaign_net_loop_entry(int which, unsigned char *entry)
{
	(void)which;
	(void)entry;
	return FALSE;
}

void h3_campaign_net_loop_told(unsigned char const *entry)
{
	(void)entry;
}

boolean h3_campaign_net_park_entry(int which, unsigned char *entry)
{
	(void)which;
	(void)entry;
	return FALSE;
}

void h3_campaign_net_park_told(unsigned char const *entry)
{
	(void)entry;
}

void h3_campaign_park_objects(long bsp)
{
	(void)bsp;
}

boolean h3_campaign_net_group_entry(int which, unsigned char *entry)
{
	(void)which;
	(void)entry;
	return FALSE;
}

boolean h3_campaign_control_prompt(long unit_index, char *out, long size)
{
	(void)unit_index;
	if (size > 0)
		out[0] = 0;
	return FALSE;
}

void h3_campaign_net_group_told(unsigned char const *entry)
{
	(void)entry;
}

boolean h3_campaign_squad_named(long h3_squad)
{
	(void)h3_squad;
	return TRUE;
}

void h3_campaign_squad_encounter(long h3_squad, short encounter)
{
	(void)h3_squad;
	(void)encounter;
}

void h3_campaign_clear(void)
{
}

boolean h3_campaign_object_pinned(long object_index)
{
	(void)object_index;
	return FALSE;
}

void h3_campaign_update(void)
{
}

void h3_level_structure_bsp_leaving(short to)
{
	(void)to;
}

boolean h3_cinematics_camera_frame(void *position, void *forward, void *up, void *field_of_view)
{
	(void)position;
	(void)forward;
	(void)up;
	(void)field_of_view;
	return FALSE;
}

boolean h3_campaign_camera_frame(void *position, void *forward, void *up, void *field_of_view)
{
	(void)position;
	(void)forward;
	(void)up;
	(void)field_of_view;
	return FALSE;
}

boolean h3_cinematic_skip(void)
{
	return FALSE;
}

char const *h3_cinematic_subtitle(void)
{
	return NULL;
}

/* (the kill triggers' section, above, is built for the Vita too: these for the builds that have none) */
#if !(defined(HALO_LINUX) && !defined(HALO_GXM_NULL))
void h3_kill_volumes_gather(struct h3_cache *cache, unsigned long scenario)
{
	(void)cache;
	(void)scenario;
}

boolean h3_recycling_test_command(char const *command)
{
	(void)command;
	return FALSE;
}
#endif

boolean h3_campaign_bot_switch(long index, float *place, long *door)
{
	(void)index;
	(void)place;
	(void)door;
	return FALSE;
}

#if !(defined(HALO_LINUX) && !defined(HALO_GXM_NULL))
void h3_kill_volumes_update(void)
{
}
#endif

/* (h3_net.c, the front end's level put in again after a game: no such level in these builds) */
void h3_campaign_level_objects_make(void)
{
}

boolean h3_campaign_encounter_commanded(short encounter)
{
	(void)encounter;
	return FALSE;
}

boolean h3_campaign_volume_middle(char const *name, union real_point3d *middle)
{
	(void)name;
	(void)middle;
	return FALSE;
}

/* (network_distributed.c, halo3_mode.c: a co-op joiner's level made in parts - none in these builds: the engine's
structure BSP switch as it is) */
unsigned short h3_campaign_coop_zone_mask(void)
{
	return 0;
}

boolean h3_campaign_coop_client_structure_bsp(short index, unsigned short zone_mask)
{
	(void)index;
	(void)zone_mask;
	return FALSE;
}

void h3_campaign_coop_client_update(void)
{
}

#endif

/* ---------- the Vita layer (warthog-vita): the bind (made_bind.h) - a level loaded with no make, the Vita's from a
PC-made level - kept at the file's end, apart from main's code */

#include "made_bind.h"

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)
/* the kill triggers and the recycling volume as the make gathered them */
void h3_kill_volumes_bind(struct made_bind *bind)
{
	MADE_BIND_PLAIN(bind, h3k);
}
#else
void h3_kill_volumes_bind(struct made_bind *bind)
{
	(void)bind;
}
#endif
