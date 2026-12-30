/*
STUBBS_FUNCTIONS.C

Stubbs the Zombie's script functions that Halo lacks, as a table of their own
(Stubbs mode only: stubbs_mode.c). The game looks them up
by name after Halo's (hs.c): their indices follow Halo's table, which is
unchanged, and outside Stubbs mode there are none, so Halo's console never
lists them.

Their signatures are the ones the calls in Stubbs's maps were compiled with.
A few are Halo's functions under another name and run as those; some
belong to another part of the mode and call its hook (stubbs_campaign.h,
stubbs_player.h); the rest do nothing yet (each says so once in debug.txt)
and return none, 0 or false.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "hs/hs.h"
#include "hs/object_lists.h"
#include "memory/data.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "ai/ai_script.h"
#include "ai/actions.h"
#include "ai/actors.h"
#include "ai/encounters.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/props.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "units/unit_definitions.h"
#include "game/players.h"
#include "interface/hud.h"
#include "units/units.h"
#include "saved games/game_state.h"
#include "structures/structure_bsp_definitions.h"
#include "structures/structures.h"
#include "cutscene/cinematics.h"
#include "interface/first_person_weapons.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "effects/effects.h"
#include "units/bipeds.h"
#include "models/model_definitions.h"
#include "objects/object_types.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "stubbs_mode.h"
#include "stubbs_functions.h"
#include "stubbs_campaign.h"
#include "stubbs_player.h"
#include "stubbs_looks.h"
#include "stubbs_horde.h"
#include "stubbs_engine.h"
#include "stubbs_possession.h"
#include "shadowrun_mode.h"
#include "shadowrun_functions.h" /* port: the Shadowrun prototype's, in its mode */

#include <string.h>

boolean hs_macro_function_parse(short function_index, long expression_index);
extern long const hs_function_table_count;

enum
{
	MAXIMUM_STUBBS_PARAMETERS = 8,
};

struct stubbs_function
{
	struct hs_function_definition definition;
	/* (the parameters after the first follow the definition: hs.h) */
	short more_parameter_types[MAXIMUM_STUBBS_PARAMETERS - 1];
	char const *halo_name;
	short types[MAXIMUM_STUBBS_PARAMETERS];
	short halo_index;
	boolean logged;
};

static void stubbs_function_evaluate(short function_index, long thread_index, boolean initialize);

#define STUBBS_FUNCTION(name, return_type, count, halo_name, ...) \
	{ { return_type, 0, name, hs_macro_function_parse, stubbs_function_evaluate, \
		"Stubbs the Zombie's", NULL, count, { 0 } }, { 0 }, halo_name, __VA_ARGS__, NONE, FALSE }

/* (generated from the calls in Stubbs's maps: name, return type, parameters) */
static struct stubbs_function stubbs_functions[] =
{
	/* (Halo's, taking a second argument in Stubbs: run as Halo's) */
	STUBBS_FUNCTION("camera_control", _hs_type_void, 2, "camera_control", { _hs_type_boolean, _hs_type_short_integer }),
	/* (the units the players drive now: Halo's players) */
	STUBBS_FUNCTION("players_current", _hs_type_object_list, 0, "players", { 0 }),
	STUBBS_FUNCTION("players_origin", _hs_type_object_list, 0, NULL, { 0 }),
	STUBBS_FUNCTION("effect_new_on_flag", _hs_type_void, 2, "effect_new", { _hs_type_effect, _hs_type_cutscene_flag }),
	STUBBS_FUNCTION("cinematic_clear_title", _hs_type_void, 1, NULL, { _hs_type_cutscene_title }),
	STUBBS_FUNCTION("object_get_health", _hs_type_real, 1, "unit_get_health", { _hs_type_object }),
	STUBBS_FUNCTION("apply_impulse", _hs_type_void, 5, NULL, { _hs_type_trigger_volume, _hs_type_cutscene_flag, _hs_type_real, _hs_type_real, _hs_type_damage }),
	STUBBS_FUNCTION("object_activation_add_camera", _hs_type_void, 1, NULL, { _hs_type_cutscene_camera_point }),
	STUBBS_FUNCTION("unit_set_weapon", _hs_type_void, 2, NULL, { _hs_type_unit, _hs_type_object_definition }),
	STUBBS_FUNCTION("objects_cannot_take_damage", _hs_type_void, 2, NULL, { _hs_type_object_list, _hs_type_boolean }),
	STUBBS_FUNCTION("object_activation_clear", _hs_type_void, 0, NULL, { 0 }),
	STUBBS_FUNCTION("object_distance_to_camera_point", _hs_type_real, 2, NULL, { _hs_type_cutscene_camera_point, _hs_type_object }),
	STUBBS_FUNCTION("players_nonorigin", _hs_type_object_list, 0, NULL, { 0 }),
	STUBBS_FUNCTION("object_is_instance", _hs_type_boolean, 2, NULL, { _hs_type_object, _hs_type_object_definition }),
	STUBBS_FUNCTION("image_effect_set", _hs_type_void, 1, NULL, { _hs_type_string }),
	STUBBS_FUNCTION("effect_new_on_object", _hs_type_void, 2, NULL, { _hs_type_effect, _hs_type_object }),
	STUBBS_FUNCTION("objects_in_volume", _hs_type_object_list, 2, NULL, { _hs_type_object_list, _hs_type_trigger_volume }),
	STUBBS_FUNCTION("unit_enter_vehicle_now", _hs_type_void, 3, "unit_enter_vehicle", { _hs_type_unit, _hs_type_vehicle, _hs_type_string }),
	STUBBS_FUNCTION("player_set_profile", _hs_type_void, 3, "player_add_equipment", { _hs_type_unit, _hs_type_starting_profile, _hs_type_boolean }),
	STUBBS_FUNCTION("objects_cannot_lose_regions", _hs_type_void, 2, NULL, { _hs_type_object_list, _hs_type_boolean }),
	STUBBS_FUNCTION("ai_set_resurrection_group", _hs_type_void, 1, NULL, { _hs_type_ai }),
	STUBBS_FUNCTION("ai_enable_communication", _hs_type_void, 2, NULL, { _hs_type_ai, _hs_type_boolean }),
	STUBBS_FUNCTION("image_effect_end", _hs_type_void, 0, NULL, { 0 }),
	STUBBS_FUNCTION("camera_video_enable", _hs_type_void, 1, NULL, { _hs_type_boolean }),
	STUBBS_FUNCTION("ai_begin_flee", _hs_type_void, 3, NULL, { _hs_type_ai, _hs_type_boolean, _hs_type_short_integer }),
	STUBBS_FUNCTION("ai_set_disguise_known", _hs_type_void, 3, NULL, { _hs_type_ai, _hs_type_string, _hs_type_boolean }),
	STUBBS_FUNCTION("camera_video_set", _hs_type_void, 1, NULL, { _hs_type_cutscene_camera_point }),
	STUBBS_FUNCTION("player_action_test_enable", _hs_type_void, 2, NULL, { _hs_type_short_integer, _hs_type_boolean }),
	STUBBS_FUNCTION("object_set_function_value", _hs_type_void, 3, NULL, { _hs_type_object, _hs_type_string, _hs_type_real }),
	STUBBS_FUNCTION("ai_set_disguise_knowable", _hs_type_void, 3, NULL, { _hs_type_ai, _hs_type_string, _hs_type_boolean }),
	STUBBS_FUNCTION("player_set_weapons", _hs_type_void, 3, "player_add_equipment", { _hs_type_unit, _hs_type_starting_profile, _hs_type_boolean }),
	STUBBS_FUNCTION("map_completed", _hs_type_boolean, 1, NULL, { _hs_type_enum_game_difficulty }),
	STUBBS_FUNCTION("player_force_respawn", _hs_type_void, 0, NULL, { 0 }),
	STUBBS_FUNCTION("show_hud_help_text_for_player", _hs_type_void, 2, NULL, { _hs_type_boolean, _hs_type_unit }),
	STUBBS_FUNCTION("objects_set_current_vitality", _hs_type_void, 3, "units_set_current_vitality", { _hs_type_object_list, _hs_type_real, _hs_type_real }),
	STUBBS_FUNCTION("hud_show_special_attack", _hs_type_void, 2, NULL, { _hs_type_short_integer, _hs_type_boolean }),
	STUBBS_FUNCTION("object_activation_add_object", _hs_type_void, 1, NULL, { _hs_type_object }),
	STUBBS_FUNCTION("objects_cannot_be_finished", _hs_type_void, 2, NULL, { _hs_type_object_list, _hs_type_boolean }),
	STUBBS_FUNCTION("objects_cannot_be_possessed", _hs_type_void, 2, NULL, { _hs_type_object_list, _hs_type_boolean }),
	STUBBS_FUNCTION("objects_destroy", _hs_type_void, 1, NULL, { _hs_type_object_list }),
	STUBBS_FUNCTION("player_action_test_dance_down", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_dance_up", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_dance_left", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_dance_right", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("objects_cannot_die", _hs_type_void, 2, NULL, { _hs_type_object_list, _hs_type_boolean }),
	STUBBS_FUNCTION("ai_begin_flee_with_cower_chance", _hs_type_void, 5, NULL, { _hs_type_ai, _hs_type_boolean, _hs_type_short_integer, _hs_type_boolean, _hs_type_real }),
	STUBBS_FUNCTION("unit_special_attack_get_count", _hs_type_short_integer, 2, NULL, { _hs_type_unit, _hs_type_short_integer }),
	STUBBS_FUNCTION("object_set_current_vitality", _hs_type_void, 3, "unit_set_current_vitality", { _hs_type_object, _hs_type_real, _hs_type_real }),
	STUBBS_FUNCTION("image_effect_start_blend", _hs_type_void, 2, NULL, { _hs_type_string, _hs_type_real }),
	STUBBS_FUNCTION("player_move_origin", _hs_type_void, 2, NULL, { _hs_type_unit, _hs_type_unit }),
	STUBBS_FUNCTION("unit_special_attack_set_count", _hs_type_void, 3, NULL, { _hs_type_unit, _hs_type_short_integer, _hs_type_short_integer }),
	STUBBS_FUNCTION("object_region_destroyed", _hs_type_boolean, 2, NULL, { _hs_type_object, _hs_type_string }),
	STUBBS_FUNCTION("player_action_test_flatulence", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_abandon", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_enable_respawn", _hs_type_void, 1, NULL, { _hs_type_boolean }),
	STUBBS_FUNCTION("object_set_maximum_vitality", _hs_type_void, 3, "unit_set_maximum_vitality", { _hs_type_object, _hs_type_real, _hs_type_real }),
	STUBBS_FUNCTION("ai_set_all_enemies_unopposable", _hs_type_void, 2, NULL, { _hs_type_ai, _hs_type_boolean }),
	STUBBS_FUNCTION("player_action_test_hand", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("modulo", _hs_type_long_integer, 2, NULL, { _hs_type_long_integer, _hs_type_long_integer }),
	STUBBS_FUNCTION("player_action_test_head", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("ai_vehicle_use_movement_positions", _hs_type_void, 2, NULL, { _hs_type_ai, _hs_type_boolean }),
	STUBBS_FUNCTION("unit_taking_damage", _hs_type_boolean, 1, NULL, { _hs_type_unit }),
	STUBBS_FUNCTION("unit_get_weapon", _hs_type_object, 1, NULL, { _hs_type_unit }),
	STUBBS_FUNCTION("player_action_test_melee", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("unit_finishing_move", _hs_type_void, 1, NULL, { _hs_type_unit }),
	STUBBS_FUNCTION("unit_special_attack_animated", _hs_type_void, 2, NULL, { _hs_type_unit, _hs_type_short_integer }),
	STUBBS_FUNCTION("player_action_test_whistle_enabled", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_whistle", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_shove_enabled", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_shove", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_vehicle_enter", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_grenade", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("unit_special_attack", _hs_type_void, 2, NULL, { _hs_type_unit, _hs_type_short_integer }),
	STUBBS_FUNCTION("ai_disguise_knowledge_count", _hs_type_long_integer, 2, NULL, { _hs_type_ai, _hs_type_string }),
	STUBBS_FUNCTION("object_clone_state", _hs_type_void, 3, NULL, { _hs_type_object, _hs_type_object, _hs_type_boolean }),
	STUBBS_FUNCTION("ai_end_flee", _hs_type_void, 1, NULL, { _hs_type_ai }),
	STUBBS_FUNCTION("objects_distance", _hs_type_real, 2, NULL, { _hs_type_object_list, _hs_type_object }),
	STUBBS_FUNCTION("player_action_test_possess", _hs_type_boolean, 0, NULL, { 0 }),
	/* (in the retail game's table, though no map calls them) */
	STUBBS_FUNCTION("player_action_test_limb_tear", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("player_action_test_limb_tear_enabled", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("breakable_surfaces_broken", _hs_type_boolean, 1, NULL, { _hs_type_string }),
	STUBBS_FUNCTION("ui_map_first_load", _hs_type_boolean, 0, NULL, { 0 }),
	STUBBS_FUNCTION("main_menu_show", _hs_type_void, 0, NULL, { 0 }),
	STUBBS_FUNCTION("attract_mode_enable", _hs_type_void, 0, NULL, { 0 }),
	/* (Halo's, but a team may be one of the two of Stubbs's that Halo has
	no room for, which read as none: hs_compile.c) */
	STUBBS_FUNCTION("ai_set_team", _hs_type_void, 2, NULL, { _hs_type_ai, _hs_type_enum_team }),
};

/* a function of Halo's own table by its name (NONE) */
static short stubbs_halo_function_find(
	char const *name)
{
	short index;

	for (index = 0; index < (short)hs_function_table_count; index++)
	{
		if (!_stricmp(hs_function_get(index)->name, name))
			return index;
	}
	return NONE;
}

/* ---------- the ones made real here

Each takes its arguments as the calls in Stubbs's maps pass them, and does
what its name and its uses there say (Sigmmma's reclaimer has no script
docs): */

static long stubbs_objects_each(long object_list, void (*each)(long object_index))
{
	long reference, object_index;

	for (object_index = object_list_get_first(object_list, &reference); object_index != NONE;
		object_index = object_list_get_next(object_list, &reference))
	{
		each(object_index);
	}
	return 0;
}

/* the functions another part of the mode makes real, each through its hook
(stubbs_campaign.c, stubbs_player.c, stubbs_image_effects.c,
stubbs_looks.c): TRUE once it
has returned the call's value. Each argument is a script value's 32 bits
(a string's an Xbox address, a real's its bits) */
static boolean stubbs_function_routed(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	static long no_arguments[1];
	long *arguments;
	long value = 0;
	real seconds;

	if (_stricmp(name, "map_completed") && _stricmp(name, "hud_show_special_attack") &&
		_stricmp(name, "image_effect_set") && _stricmp(name, "image_effect_start_blend") &&
		_stricmp(name, "image_effect_end") && _stricmp(name, "unit_finishing_move") &&
		_stricmp(name, "ai_set_resurrection_group") && _stricmp(name, "unit_special_attack") &&
		_stricmp(name, "unit_special_attack_animated") &&
		_stricmp(name, "unit_special_attack_get_count") && _stricmp(name, "unit_special_attack_set_count") &&
		_stricmp(name, "player_move_origin") && _stricmp(name, "camera_video_enable") &&
		_stricmp(name, "camera_video_set"))
	{
		return FALSE;
	}
	/* (none to read for one without arguments: the scripts' stack would
	halt on room for none, image_effect_end's) */
	arguments = hs_function_get(function_index)->parameter_count ?
		hs_macro_function_evaluate(function_index, thread_index, initialize) : no_arguments;
	if (!arguments)
		return TRUE;
	/* (map_completed <difficulty>) */
	if (!_stricmp(name, "map_completed"))
		value = stubbs_campaign_map_completed((short)arguments[0]);
	/* (hud_show_special_attack <short> <boolean>) */
	else if (!_stricmp(name, "hud_show_special_attack"))
		stubbs_player_hud_show_special_attack((short)arguments[0], (boolean)(arguments[1] & 0xFF));
	/* (image_effect_set <name>) */
	else if (!_stricmp(name, "image_effect_set"))
		stubbs_image_effect_set((char const *)xbox_pointer((unsigned long)arguments[0]));
	/* (image_effect_start_blend <name> <seconds>) */
	else if (!_stricmp(name, "image_effect_start_blend"))
	{
		memcpy(&seconds, &arguments[1], sizeof(seconds));
		stubbs_image_effect_start_blend((char const *)xbox_pointer((unsigned long)arguments[0]), seconds);
	}
	/* the special attacks (stubbs_engine.c): (unit_special_attack <unit>
	<index>) throws one at once, (unit_special_attack_animated <unit>
	<index>) with the unit's animation, (unit_special_attack_get_count <unit>
	<index>) and (unit_special_attack_set_count <unit> <index> <count>) read
	and set how many the unit has, (player_move_origin <from> <to>) moves a
	player's own body to another unit */
	else if (!_stricmp(name, "unit_special_attack"))
		stubbs_engine_special_attack(arguments[0], (short)arguments[1], FALSE);
	else if (!_stricmp(name, "unit_special_attack_animated"))
		stubbs_engine_special_attack(arguments[0], (short)arguments[1], TRUE);
	else if (!_stricmp(name, "unit_special_attack_get_count"))
		value = stubbs_engine_special_attack_get_count(arguments[0], (short)arguments[1]);
	else if (!_stricmp(name, "unit_special_attack_set_count"))
		stubbs_engine_special_attack_set_count(arguments[0], (short)arguments[1], (short)arguments[2]);
	else if (!_stricmp(name, "player_move_origin"))
		stubbs_engine_player_move_origin(arguments[0], arguments[1]);
	/* (unit_finishing_move <unit>) and (ai_set_resurrection_group <ai>)
	(stubbs_horde.c) */
	else if (!_stricmp(name, "unit_finishing_move"))
		stubbs_horde_unit_finishing_move(arguments[0]);
	else if (!_stricmp(name, "ai_set_resurrection_group"))
		stubbs_horde_set_resurrection_group(arguments[0]);
	/* the TVs' video camera (stubbs_looks.c): (camera_video_enable
	<boolean>) and (camera_video_set <cutscene camera point>) */
	else if (!_stricmp(name, "camera_video_enable"))
		stubbs_looks_video_enable((boolean)(arguments[0] & 0xFF));
	else if (!_stricmp(name, "camera_video_set"))
		stubbs_looks_video_set((short)arguments[0]);
	/* (image_effect_end) */
	else
		stubbs_image_effect_end();
	hs_return(thread_index, value);
	return TRUE;
}

/* a Stubbs player has two units: his origin (Stubbs's own body) and the
one he drives now (his body, his hand or head, or a human the hand has
taken). (players_origin): every player's body, wherever he is. (players_nonorigin):
the unit of every player who is out of his body, so none while everyone is
home. (players_current), what each drives now, is Halo's players.
returns TRUE once it has returned the call's value */
static boolean stubbs_function_players(
	char const *name,
	long thread_index)
{
	boolean origin = !_stricmp(name, "players_origin");
	long object_list_index;
	long player_index;

	if (!origin && _stricmp(name, "players_nonorigin"))
		return FALSE;
	object_list_index = object_list_new();
	for (player_index = data_next_index(player_data, NONE); player_index != NONE && object_list_index != NONE;
		player_index = data_next_index(player_data, player_index))
	{
		struct player_datum *player = player_get(player_index);
		long origin_unit_index = stubbs_engine_player_origin_unit(player_index);

		if (origin)
		{
			if (origin_unit_index != NONE)
				object_list_add(object_list_index, origin_unit_index);
		}
		else if (player->unit_index != NONE && player->unit_index != origin_unit_index)
			object_list_add(object_list_index, player->unit_index);
	}
	hs_return(thread_index, object_list_index);
	return TRUE;
}

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_native(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	long value = 0;

	if (_stricmp(name, "objects_cannot_take_damage") &&
		_stricmp(name, "objects_destroy") && _stricmp(name, "modulo") && _stricmp(name, "ai_set_team"))
	{
		return FALSE;
	}
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	/* (objects_cannot_take_damage <objects> <boolean>) */
	if (!_stricmp(name, "objects_cannot_take_damage"))
	{
		if (arguments[1] & 0xFF)
			object_cannot_take_damage(arguments[0]);
		else
			object_can_take_damage(arguments[0]);
	}
	/* (objects_destroy <objects>) */
	else if (!_stricmp(name, "objects_destroy"))
		stubbs_objects_each(arguments[0], object_delete);
	/* (modulo <long> <long>) */
	else if (!_stricmp(name, "modulo"))
		value = arguments[1] ? arguments[0] % arguments[1] : 0;
	/* (ai_set_team <ai> <team>): Halo's, but none for a team Halo has no
	room for (the encounter keeps its own) */
	else if (!_stricmp(name, "ai_set_team"))
	{
		if ((short)arguments[1] != NONE)
			ai_scripting_set_team(arguments[0], (short)arguments[1]);
		else
			stubbs_mode_log("ai_set_team: a team Halo has no room for; the encounter keeps its own");
	}
	hs_return(thread_index, value);
	return TRUE;
}

/* ---------- the player action tests

Stubbs's scripts wait on the player's buttons as Halo's do on
player_action_test_jump: each test is true once any player has pressed it
since the scripts' last (player_action_test_reset). Halo's own tests
(player_control.c) don't know Stubbs's buttons, so the input of each tick
is noted here as well (stubbs_functions_action_note). Stubbs's buttons
are Halo's controls the way controller_layout.c's Stubbs layouts place
them: melee is Halo's melee (X by default), its action Halo's action (Y),
flatulence Halo's switch weapon (B), the gut grenade Halo's grenade, the
hand Halo's switch grenades (black) and the head Halo's flashlight (white). The dance-off's
four directions are the left stick's (keyboard: W, S, A, D) */

enum
{
	_stubbs_action_melee_bit = 0,
	_stubbs_action_action_bit,
	_stubbs_action_flatulence_bit,
	_stubbs_action_grenade_bit,
	_stubbs_action_hand_bit,
	_stubbs_action_head_bit,
	_stubbs_action_dance_up_bit,
	_stubbs_action_dance_down_bit,
	_stubbs_action_dance_left_bit,
	_stubbs_action_dance_right_bit,
	_stubbs_action_abandon_bit,
	_stubbs_action_limb_tear_bit,
	_stubbs_action_whistle_bit,
	_stubbs_action_shove_bit,
	_stubbs_action_shove_offered_bit,
};

/* how far the stick goes before a dance step counts (and it must be the
stick's larger direction, so a diagonal is one step, never two) */
#define STUBBS_DANCE_STEP_THRESHOLD 0.5f

static unsigned long stubbs_action_flags;
/* each local player's grenade, hand and head buttons last tick (the abandon
test wants a new press, not the first one still held) */
static unsigned long stubbs_action_held[4];
/* (player_action_test_enable <local player> <boolean>): a local player
whose input the tests don't count */
static unsigned long stubbs_action_players_disabled;

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty ones on a console) */
void stubbs_functions_action_note(
	short local_player_index,
	unsigned long unit_control_flags,
	boolean switch_grenades,
	boolean switch_weapons,
	real throttle_forward,
	real throttle_left)
{
	unsigned long flags = 0;
	real forward = throttle_forward < 0.f ? -throttle_forward : throttle_forward;
	real left = throttle_left < 0.f ? -throttle_left : throttle_left;

	if (local_player_index >= 0 && local_player_index < 32 &&
		TEST_FLAG(stubbs_action_players_disabled, local_player_index))
	{
		return;
	}
	if (TEST_FLAG(unit_control_flags, _unit_control_use_equipment_bit))
		flags |= FLAG(_stubbs_action_melee_bit);
	if (TEST_FLAG(unit_control_flags, _unit_control_action_bit))
		flags |= FLAG(_stubbs_action_action_bit);
	if (switch_weapons)
		flags |= FLAG(_stubbs_action_flatulence_bit);
	if (TEST_FLAG(unit_control_flags, _unit_control_throw_grenade_bit))
		flags |= FLAG(_stubbs_action_grenade_bit);
	if (switch_grenades)
		flags |= FLAG(_stubbs_action_hand_bit);
	if (TEST_FLAG(unit_control_flags, _unit_control_integrated_light_bit))
		flags |= FLAG(_stubbs_action_head_bit);
	if (forward >= STUBBS_DANCE_STEP_THRESHOLD && forward > left)
		flags |= FLAG(throttle_forward > 0.f ? _stubbs_action_dance_up_bit : _stubbs_action_dance_down_bit);
	else if (left >= STUBBS_DANCE_STEP_THRESHOLD && left > forward)
		flags |= FLAG(throttle_left > 0.f ? _stubbs_action_dance_left_bit : _stubbs_action_dance_right_bit);
	if (local_player_index >= 0 && local_player_index < (short)NUMBEROF(stubbs_action_held))
	{
		unsigned long specials = flags &
			(FLAG(_stubbs_action_grenade_bit) | FLAG(_stubbs_action_hand_bit) | FLAG(_stubbs_action_head_bit));

		if (specials & ~stubbs_action_held[local_player_index])
			flags |= FLAG(_stubbs_action_abandon_bit);
		stubbs_action_held[local_player_index] = specials;
	}
	stubbs_action_flags |= flags;
}

void stubbs_functions_action_reset(
	void)
{
	stubbs_action_flags = 0;
}

void stubbs_functions_action_note_limb_tear(
	void)
{
	stubbs_action_flags |= FLAG(_stubbs_action_limb_tear_bit);
}

void stubbs_functions_action_note_whistle(
	void)
{
	stubbs_action_flags |= FLAG(_stubbs_action_whistle_bit);
}

void stubbs_functions_action_note_shove(
	void)
{
	stubbs_action_flags |= FLAG(_stubbs_action_shove_bit) | FLAG(_stubbs_action_shove_offered_bit);
}

void stubbs_functions_action_note_shove_offered(
	void)
{
	stubbs_action_flags |= FLAG(_stubbs_action_shove_offered_bit);
}
#endif

/* the action tests by name, and what each is true for (the retail game's
own descriptions of them): its button pressed since the last reset. The
ones of Stubbs's context actions are "the action key while it offers
that". The whistle and the shove are real (stubbs_horde.c): true once he
whistled or shoved a zombie, and the shove's "_enabled" once a zombie has
stood in front of him to shove. He can whistle whenever he is in his own
body, so its "_enabled" is true. Possessing and entering a vehicle have no
offer worked out yet: every press of the action key counts */
static struct
{
	char const *name;
	short bit;
} const stubbs_action_tests[] =
{
	{ "player_action_test_melee", _stubbs_action_melee_bit },
	{ "player_action_test_flatulence", _stubbs_action_flatulence_bit },
	{ "player_action_test_grenade", _stubbs_action_grenade_bit },
	{ "player_action_test_hand", _stubbs_action_hand_bit },
	{ "player_action_test_head", _stubbs_action_head_bit },
	/* ("the abandon head/hand/grenade key": the help text has the grenade
	"pulled again to make it detonate" and black abort the hand, so the
	gut grenade's, the hand's or the head's button pressed anew; a30's
	tutorial resets between the two presses, and a button still held from
	the first doesn't count) */
	{ "player_action_test_abandon", _stubbs_action_abandon_bit },
	{ "player_action_test_dance_up", _stubbs_action_dance_up_bit },
	{ "player_action_test_dance_down", _stubbs_action_dance_down_bit },
	{ "player_action_test_dance_left", _stubbs_action_dance_left_bit },
	{ "player_action_test_dance_right", _stubbs_action_dance_right_bit },
	{ "player_action_test_whistle", _stubbs_action_whistle_bit },
	{ "player_action_test_shove", _stubbs_action_shove_bit },
	{ "player_action_test_possess", _stubbs_action_action_bit },
	{ "player_action_test_vehicle_enter", _stubbs_action_action_bit },
	{ "player_action_test_whistle_enabled", NONE },
	{ "player_action_test_shove_enabled", _stubbs_action_shove_offered_bit },
	/* (a limb tear started: stubbs_horde.c) */
	{ "player_action_test_limb_tear", _stubbs_action_limb_tear_bit },
	{ "player_action_test_limb_tear_enabled", NONE },
};

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_action_test(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	short index;

	/* (player_action_test_enable <local player> <boolean>) */
	if (!_stricmp(name, "player_action_test_enable"))
	{
		arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
		if (arguments)
		{
			short local_player_index = (short)arguments[0];

			if (local_player_index >= 0 && local_player_index < 32)
				SET_FLAG(stubbs_action_players_disabled, local_player_index, !(arguments[1] & 0xFF));
			hs_return(thread_index, 0);
		}
		return TRUE;
	}
	for (index = 0; index < (short)NUMBEROF(stubbs_action_tests); index++)
	{
		if (!_stricmp(name, stubbs_action_tests[index].name))
		{
			short bit = stubbs_action_tests[index].bit;

			hs_return(thread_index, bit == NONE ? TRUE : TEST_FLAG(stubbs_action_flags, bit) ? TRUE : FALSE);
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- what the scripts say an object cannot do

(objects_cannot_die <objects> <boolean>): takes damage down to no health,
but doesn't die (a60's boss: the scripts watch his health reach zero, then
fill it again). (objects_cannot_lose_regions <objects> <boolean>): his
regions (an arm) stay on however hurt. (objects_cannot_be_finished
<objects> <boolean>) and (objects_cannot_be_possessed <objects> <boolean>):
no brains eaten, no hand on his head (stubbs_horde.c, stubbs_possession.c).
Kept by object index in the game state (Stubbs mode only, allocated with
the activation list below), so a checkpoint put back or a saved game loaded
has them as they were when it was made. A new map clears them. An object
gone gives its slot back. */

enum
{
	MAXIMUM_STUBBS_OBJECT_FLAGS = 64,
};

struct stubbs_object_flag_list
{
	struct
	{
		long object_index;
		unsigned long flags; /* (none: a free slot) */
	} entries[MAXIMUM_STUBBS_OBJECT_FLAGS];
};

static struct stubbs_object_flag_list *stubbs_object_flags;
static boolean stubbs_object_flags_full_logged;

static void stubbs_object_flag_set(
	long object_index,
	short bit,
	boolean set)
{
	long index, free_index = NONE;

	if (!stubbs_object_flags || object_index == NONE)
		return;
	for (index = 0; index < MAXIMUM_STUBBS_OBJECT_FLAGS; index++)
	{
		if (stubbs_object_flags->entries[index].flags &&
			stubbs_object_flags->entries[index].object_index == object_index)
		{
			SET_FLAG(stubbs_object_flags->entries[index].flags, bit, set);
			return;
		}
		/* (an object gone: its slot is free again) */
		if (stubbs_object_flags->entries[index].flags &&
			!object_try_and_get(stubbs_object_flags->entries[index].object_index))
		{
			stubbs_object_flags->entries[index].flags = 0;
		}
		if (!stubbs_object_flags->entries[index].flags && free_index == NONE)
			free_index = index;
	}
	if (!set)
		return;
	if (free_index != NONE)
	{
		stubbs_object_flags->entries[free_index].object_index = object_index;
		stubbs_object_flags->entries[free_index].flags = FLAG(bit);
	}
	else if (!stubbs_object_flags_full_logged)
	{
		stubbs_object_flags_full_logged = TRUE;
		stubbs_mode_log("the scripts' object flags are full (%d objects): one more is not kept",
			MAXIMUM_STUBBS_OBJECT_FLAGS);
	}
}

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
boolean stubbs_functions_object_cannot(
	long object_index,
	short what)
{
	long index;

	if (!stubbs_object_flags || object_index == NONE || !game_in_progress())
		return FALSE;
	for (index = 0; index < MAXIMUM_STUBBS_OBJECT_FLAGS; index++)
	{
		if (stubbs_object_flags->entries[index].flags &&
			stubbs_object_flags->entries[index].object_index == object_index)
		{
			return TEST_FLAG(stubbs_object_flags->entries[index].flags, what) ? TRUE : FALSE;
		}
	}
	return FALSE;
}
#endif

/* (a region's index in the object's model, by name: NONE for none) */
static short stubbs_object_region_index(
	long object_index,
	char const *name)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct object_definition *definition;
	struct model *model;
	short region_index;

	if (!object || !name)
		return NONE;
	definition = object_definition_get(object->definition_index);
	if (definition->object.model.index == NONE)
		return NONE;
	model = model_definition_get(definition->object.model.index);
	for (region_index = 0; region_index < model->regions.count && region_index < MAXIMUM_REGIONS_PER_OBJECT; region_index++)
	{
		struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);

		if (!_stricmp(region->name, name))
			return region_index;
	}
	return NONE;
}

static short stubbs_object_flag_bit_of_function(
	char const *name)
{
	if (!_stricmp(name, "objects_cannot_die"))
		return _stubbs_object_cannot_die_bit;
	if (!_stricmp(name, "objects_cannot_lose_regions"))
		return _stubbs_object_cannot_lose_regions_bit;
	if (!_stricmp(name, "objects_cannot_be_finished"))
		return _stubbs_object_cannot_be_finished_bit;
	if (!_stricmp(name, "objects_cannot_be_possessed"))
		return _stubbs_object_cannot_be_possessed_bit;
	return NONE;
}

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_object_flags(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	long value = 0;
	short bit = stubbs_object_flag_bit_of_function(name);

	if (bit == NONE && _stricmp(name, "object_region_destroyed") && _stricmp(name, "unit_taking_damage"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	if (bit != NONE)
	{
		long reference, object_index;

		for (object_index = object_list_get_first(arguments[0], &reference); object_index != NONE;
			object_index = object_list_get_next(arguments[0], &reference))
		{
			stubbs_object_flag_set(object_index, bit, (arguments[1] & 0xFF) ? TRUE : FALSE);
		}
	}
	/* (object_region_destroyed <object> <region name>): "returns true if the
	named region of the object has been destroyed" */
	else if (!_stricmp(name, "object_region_destroyed"))
	{
		struct object_datum *object = arguments[0] != NONE ? object_try_and_get(arguments[0]) : NULL;
		short region_index = object ? stubbs_object_region_index(arguments[0],
			(char const *)xbox_pointer((unsigned long)arguments[1])) : NONE;

		value = region_index != NONE && TEST_FLAG(object->object.regions_destroyed_flags, region_index) ? TRUE : FALSE;
	}
	/* (unit_taking_damage <unit>): hurt just now */
	else
	{
		struct object_datum *object = arguments[0] != NONE ? object_try_and_get(arguments[0]) : NULL;

		value = object && object->object.recent_body_damage > 0.f ? TRUE : FALSE;
	}
	hs_return(thread_index, value);
	return TRUE;
}

/* ---------- the scripts' pushes

(apply_impulse <volume> <cutscene flag> <speed> <rate> <damage>): the
levels run it every tick where something should carry what stands in a
volume: a40's air vents blow the hand along the duct and down out of it,
a60's escalators carry the people on them. As in the retail game, every
biped and vehicle in the volume (with no parent) is pushed toward moving at
<speed> world units a tick the way the flag faces: it gains the difference
times <rate>. What the retail game does with the push, by kind:
- a special biped: no push (it still takes the damage effect);
- a dead biped: its limp body stops, the push is added to its velocity
whole, it is airborne and slipping, and it spins a little at random (the
retail game's own biped accelerate, which unlike Halo's does not halve the
push or turn the biped to face it);
- a living biped: the retail game keeps the push in a field of its own and
lets the biped slip; here the push goes into its velocity and it slips;
- every pushed biped takes the damage effect (the tubes' lift: no damage, a
tint and a sound);
- a vehicle: the push is added to its velocity and it spins a little at
random, as a thrown object does.
The rate is held to 0..1 and the speed to a few world units a tick, so a
map's script can't fling things out of the world (the levels use 0.125 and
0.2, 0.09 and 0.2). */

#define STUBBS_IMPULSE_MAXIMUM_SPEED 4.0f

static void stubbs_apply_impulse(
	short volume,
	short flag_index,
	real speed,
	real rate,
	long damage_definition_index)
{
	struct scenario *scenario = global_scenario_get();
	struct scenario_cutscene_flag const *flag;
	struct object_iterator iterator;
	struct object_datum *object;
	real_vector3d target;
	real cosine_pitch;

	if (!scenario || volume == NONE || !VALID_INDEX(flag_index, scenario->cutscene_flags.count) ||
		!valid_real(speed) || !valid_real(rate))
	{
		return;
	}
	speed = PIN(speed, -STUBBS_IMPULSE_MAXIMUM_SPEED, STUBBS_IMPULSE_MAXIMUM_SPEED);
	rate = PIN(rate, 0.0f, 1.0f);
	flag = TAG_BLOCK_GET_ELEMENT(&scenario->cutscene_flags, flag_index, struct scenario_cutscene_flag);
	cosine_pitch = cosine(flag->facing.pitch);
	target.i = cosine(flag->facing.yaw) * cosine_pitch * speed;
	target.j = sine(flag->facing.yaw) * cosine_pitch * speed;
	target.k = sine(flag->facing.pitch) * speed;
	object_iterator_new(&iterator, FLAG(_object_type_biped) | FLAG(_object_type_vehicle), 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real_vector3d push;

		if (object->object.parent_object_index != NONE ||
			!scenario_trigger_volume_test_object(volume, iterator.index))
		{
			continue;
		}
		subtract_vectors3d(&target, &object->object.translational_velocity, &push);
		scale_vector3d(&push, rate, &push);
		if (object->object.type == _object_type_biped)
		{
			struct biped_datum *biped = biped_get(iterator.index);
			boolean dead = TEST_FLAG(object->object.damage_flags, _object_dead_bit);

			boolean special = TEST_FLAG(unit_definition_get(object->definition_index)->unit.flags, _unit_is_special_bit);

			if (!special && dead)
				biped_stop_limp_body_physics(iterator.index);
			if (!special)
			{
				add_vectors3d(&object->object.translational_velocity, &push, &object->object.translational_velocity);
				SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
				SET_FLAG(biped->biped.flags, _biped_slipping_bit, TRUE);
			}
			if (!special && dead)
			{
				real_vector3d axis;

				SET_FLAG(biped->biped.flags, _biped_airborne_bit, TRUE);
				cross_product3d(global_up3d, &push, &axis);
				normalize3d(&axis);
				scale_vector3d(&axis, real_random() * magnitude3d(&push) * (_pi / 2), &axis);
				add_vectors3d(&object->object.angular_velocity, &axis, &object->object.angular_velocity);
			}
			if (damage_definition_index != NONE)
			{
				struct damage_data damage;

				damage_data_new(&damage, damage_definition_index);
				damage.origin = object->object.bounding_sphere_center;
				damage.epicenter = object->object.bounding_sphere_center;
				object_cause_damage(&damage, iterator.index, NONE, NONE, NONE, NULL);
			}
		}
		else
		{
			real_vector3d spin;

			add_vectors3d(&object->object.translational_velocity, &push, &object->object.translational_velocity);
			SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
			random_direction3d(&spin);
			scale_vector3d(&spin, magnitude3d(&push) * real_random() * (_pi / 2), &spin);
			add_vectors3d(&object->object.angular_velocity, &spin, &object->object.angular_velocity);
		}
	}
}

static boolean stubbs_function_push(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	real speed, rate;

	if (_stricmp(name, "apply_impulse"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	memcpy(&speed, &arguments[2], sizeof(speed));
	memcpy(&rate, &arguments[3], sizeof(rate));
	stubbs_apply_impulse((short)arguments[0], (short)arguments[1], speed, rate, arguments[4]);
	hs_return(thread_index, 0);
	return TRUE;
}

/* (cache_files.c) */
boolean tag_index_is_group(long tag_index, long group_tag);

/* ---------- the scripts' weapons and effects

(unit_set_weapon <unit> <object definition>): c50 swaps the weapon of
Monday's desk (its cannon, then the double barrel), c30 gives Dr. Wye his
backpack, and the cinematics empty their actors' hands with none. As in the
retail game, every weapon the unit has goes first, the one in its hands
too, and then the new weapon (only a weapon tag is made) is put in its
hands. (Halo's unit_delete_all_weapons keeps the one in hand, so the
weapons are deleted here, none of them dropped.)

(effect_new_on_object <effect> <object>): the cinematics' pistol shots and
b10's match. As in the retail game, the effect starts on the object (no
marker), at full scale. */

static void stubbs_unit_delete_weapons(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	short slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long weapon_index = unit->unit.weapon_object_indices[slot];

		if (weapon_index == NONE)
			continue;
		/* (the one in hand put away first, as unit_drop_weapon does) */
		if (slot == unit->unit.current_weapon_index)
			first_person_weapon_message_from_unit(unit_index, 13);
		object_delete(weapon_index);
		unit->unit.weapon_object_indices[slot] = NONE;
	}
	unit->unit.current_weapon_index = NONE;
	unit->unit.desired_weapon_index = NONE;
}

static boolean stubbs_function_spawn(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	boolean set_weapon = !_stricmp(name, "unit_set_weapon");

	if (!set_weapon && _stricmp(name, "effect_new_on_object"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	if (set_weapon)
	{
		long unit_index = arguments[0];
		long definition_index = arguments[1];

		/* (with none, the weapons go; with a weapon tag, they go and it
		comes) */
		if (unit_index != NONE && unit_try_and_get(unit_index) &&
			(definition_index == NONE || tag_index_is_group(definition_index, WEAPON_DEFINITION_TAG)))
		{
			stubbs_unit_delete_weapons(unit_index);
		}
		if (unit_index != NONE && unit_try_and_get(unit_index) && definition_index != NONE &&
			tag_index_is_group(definition_index, WEAPON_DEFINITION_TAG))
		{
			struct object_placement_data placement;
			long weapon_index;

			object_placement_data_new(&placement, definition_index, unit_index);
			weapon_index = object_new(&placement);
			if (weapon_index != NONE &&
				(object_get(weapon_index)->object.type != _object_type_weapon ||
				!unit_add_weapon_to_inventory(unit_index, weapon_index, _unit_add_weapon_replace)))
			{
				object_delete(weapon_index);
			}
		}
	}
	else if (arguments[0] != NONE && arguments[1] != NONE && object_try_and_get(arguments[1]))
		effect_new_from_object(arguments[0], NONE, arguments[1], NONE, 1.f, 1.f, NULL, NULL);
	hs_return(thread_index, 0);
	return TRUE;
}

/* ---------- the scripts' titles

(cinematic_clear_title <title>): a10's opening film countdown sets a title a
tick and clears it before the next. As in the retail game, the first queued
title of that name ends: one with a fade out starts fading out now, one
without leaves the screen at once. */

static boolean stubbs_function_title(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	short slot;

	if (_stricmp(name, "cinematic_clear_title"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	for (slot = 0; cinematic_globals && arguments[0] != NONE && slot < (short)(sizeof(cinematic_globals->queued_titles) / sizeof(*cinematic_globals->queued_titles)); slot++)
	{
		struct cinematic_title *queued = &cinematic_globals->queued_titles[slot];
		real fade_in_time, up_time, fade_out_time;

		if (queued->title_index != (short)arguments[0])
			continue;
		if (cinematic_title_get_times(queued->title_index, &fade_in_time, &up_time, &fade_out_time) &&
			fade_out_time != 0.f)
		{
			/* (fade in + up + 1: the titles are drawn on Stubbs's timing,
			which counts the up time after the fade in, cinematics.c) */
			real start = fade_in_time + up_time + 1.f;

			start = PIN(start, 0.f, 32767.f);
			if ((real)queued->time < start)
				queued->time = (short)start;
			break;
		}
		queued->title_index = NONE;
		queued->time = NONE;
		break;
	}
	hs_return(thread_index, 0);
	return TRUE;
}

/* ---------- the objects' activation

(object_activation_add_camera <camera point>), (object_activation_add_object
<object>), (object_activation_clear): every level's cutscenes. Halo keeps
the objects that can be seen from one cluster awake besides the players'
(object_pvs_set_camera, object_pvs_set_object); the retail Stubbs game keeps
a list of camera points and objects instead, and each one's cluster wakes
the objects it can see. As in the retail game the list is in the game state,
so a saved game and a revert bring it back as it was; a new map or a reset
starts it empty. An object gone drops out, and a full list takes no more.
The list is allocated only in Stubbs mode (which a process keeps from its
start), so Halo's game state is laid out as before.
The retail game's list holds 4 entries of 8 bytes, and an add doesn't skip
one already in it. Ours holds 31 on purpose (no Xbox limits on desktop): a
cutscene that adds more than 4 keeps them all here. As in the retail game
an add is not checked against the list. */

enum
{
	/* (31, where it was 32: the last entry's 8 bytes are the broken
	material types now, below, so the list is as large as it was and a game
	saved before is still taken) */
	MAXIMUM_STUBBS_ACTIVATIONS = 31,
	/* (Stubbs's material types: stubbs_material_type_names, below) */
	NUMBER_OF_STUBBS_MATERIAL_TYPES = 36,
	_stubbs_activation_object = 0,
	_stubbs_activation_camera_point,
};

struct stubbs_activation_list
{
	short count;
	/* (the scripts have co-op respawns off: "co-op respawns the scripts
	ask for", below. In what was padding, zero in a game saved before) */
	boolean respawn_disabled;
	byte pad;
	struct
	{
		short type;
		short pad;
		long index;
	} entries[MAXIMUM_STUBBS_ACTIVATIONS];
	/* (the material types whose breakable surfaces have broken: "the
	breakable surfaces broken", below. In what was the 32nd entry) */
	unsigned long broken_materials[(NUMBER_OF_STUBBS_MATERIAL_TYPES + 31) / 32];
};

typedef char stubbs_activation_list_size_assert[sizeof(struct stubbs_activation_list) == 4 + 32 * 8 ? 1 : -1];

static struct stubbs_activation_list *stubbs_activations;

/* (Stubbs's material types, for "the breakable surfaces broken", below) */
static char const *const stubbs_material_type_names[NUMBER_OF_STUBBS_MATERIAL_TYPES] =
{
	"dirt", "sand", "stone", "concrete", "brick", "tile", "plaster", "metal (hollow)", "metal (thin)",
	"metal (thick)", "glass", "plastic", "rubber", "vinyl", "cloth", "carpet", "wood", "leaves", "corn",
	"grass", "water", "sewage", "mud", "force field", "german rip-start nylon", "sturdy glass", "unused3",
	"unused4", "stubbs skin", "zombie skin", "human skin", "cop armor", "cop shield", "army armor", "fur",
	"pee battle",
};



static boolean stubbs_function_activation(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	static long no_arguments[1];
	long *arguments;
	short type;

	if (!_stricmp(name, "object_activation_add_camera"))
		type = _stubbs_activation_camera_point;
	else if (!_stricmp(name, "object_activation_add_object"))
		type = _stubbs_activation_object;
	else if (!_stricmp(name, "object_activation_clear"))
		type = NONE;
	else
		return FALSE;
	/* (none to read for clear, which has no arguments) */
	arguments = type != NONE ? hs_macro_function_evaluate(function_index, thread_index, initialize) : no_arguments;
	if (!arguments)
		return TRUE;
	if (stubbs_activations && type == NONE)
		stubbs_activations->count = 0;
	else if (stubbs_activations && arguments[0] != NONE)
	{
		if (stubbs_activations->count < MAXIMUM_STUBBS_ACTIVATIONS)
		{
			stubbs_activations->entries[stubbs_activations->count].type = type;
			stubbs_activations->entries[stubbs_activations->count].index = type == _stubbs_activation_camera_point ?
				(short)arguments[0] : arguments[0];
			stubbs_activations->count++;
		}
		else
		{
			static boolean logged;

			if (!logged)
			{
				logged = TRUE;
				stubbs_mode_log("the objects' activation list is full (%d): no more taken", MAXIMUM_STUBBS_ACTIVATIONS);
			}
		}
	}
	hs_return(thread_index, 0);
	return TRUE;
}

/* ---------- the scripted flee

(ai_begin_flee <ai> <keep> <ticks>), (ai_begin_flee_with_cower_chance <ai>
<keep> <ticks> <cower> <chance>) and (ai_end_flee <ai>): civilians and
inmates panic and run (a40's lineup, a50, a60's mall, b30's lecture, c40,
c50). As the retail Stubbs game does it, each actor of the ai is set to flee
(source/ai/action_flee.c, action_flee_setup_stubbs_scripted): it runs to a
place to flee to, or with none it cowers in place for a moment by a chance
(the script's, or the actor's own), or else runs blindly. It keeps fleeing
for the ticks given, or with keep until ai_end_flee; with cower it never
looks for a place to run to. ai_end_flee ends the forced time. */

enum
{
	/* (keep: the retail game's forced time is its counter's largest, which
	runs out after half an hour; ours is a signed short) */
	STUBBS_FLEE_KEEP_TICKS = SHORT_MAX,
};

static boolean stubbs_function_flee(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct ai_script_actor_reference_iterator iterator;
	struct actor_datum *actor;
	long *arguments;
	boolean end = !_stricmp(name, "ai_end_flee");
	boolean with_chance = !_stricmp(name, "ai_begin_flee_with_cower_chance");

	if (!end && !with_chance && _stricmp(name, "ai_begin_flee"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	if (arguments[0] != NONE)
	{
		ai_index_actor_iterator_new(arguments[0], &iterator);
		for (actor = ai_index_actor_iterator_next(&iterator); actor; actor = ai_index_actor_iterator_next(&iterator))
		{
			if (end)
			{
				if (actor->state.action == _actor_action_flee)
					actor->state.action_data.flee.forced_flee_ticks = 0;
			}
			else
			{
				struct action_state_data state;
				boolean keep = (boolean)(arguments[1] & 0xFF);
				short ticks = (short)arguments[2];
				boolean cower = with_chance && (arguments[3] & 0xFF);
				real chance = 0.0f;
				real chance_used;

				if (with_chance)
					csmemcpy(&chance, &arguments[4], sizeof(chance));
				if (!action_flee_setup_stubbs_scripted(iterator.actor_index, cower, with_chance, chance, &state.flee,
					&chance_used))
				{
					continue;
				}
				state.flee.forced_flee_ticks = keep ? STUBBS_FLEE_KEEP_TICKS : MAX(ticks, 0);
				actor_action_change(iterator.actor_index, _actor_action_flee, &state);
				action_flee_stubbs_scripted_begun(iterator.actor_index, chance_used);
			}
		}
	}
	hs_return(thread_index, 0);
	return TRUE;
}

/* ---------- the disguises the AI knows

As the retail game has it: a unit Stubbs's AI sees may wear a disguise
(none, possessed, zombie, playing dead, mimicking a team, statue, carrying
cover, friendly robot: the names its scripts use). Each actor knows some
disguises (a mask in the actor), and an actor that doesn't know a unit's
disguise sees the unit as a civilian (its perceived team: a friendly
robot looks like the actor's own team), one that knows it sees the unit's
real team. The scripts:

(ai_set_disguise_known <ai> <disguise> <boolean>): each actor of the ai
learns the disguise, or forgets it (stubbs_hs_ai_set_disguise_known; the
learning is its actor_learn_disguise, which ignores none and friendly
robot). (ai_set_disguise_knowable <ai> <disguise> <boolean>): the ai's
encounter can learn the disguise by seeing through it, or not (a mask in
the encounter: stubbs_hs_ai_set_disguise_knowable). (ai_disguise_knowledge_count
<ai> <disguise>): how many of the ai's actors know it, all of them for none,
none for friendly robot (stubbs_hs_ai_disguise_knowledge_count). And the
retail game's ai_scripting_try_to_fight_player has each actor learn the
disguise of every player it sees.

Here a unit's disguise is "possessed" for a body the hand has taken
(the retail game puts that body on its own possessed team, 9; this game
keeps the human's team: stubbs_possession.c) and none for any other: the
retail game's zombie disguise (Stubbs and his zombies, unknown until an
actor sees through it) is not given, since the retail game's seeing
through a disguise (its suspicion, from seven places of its perception)
is not written yet, and without it no actor would ever learn that a zombie
is one. The knowable mask is kept for it and read by nothing yet.

The masks lie in alignment padding that Halo's layout has and never
writes: an actor's after its stored pre-vehicle encounter flag, an
encounter's after its pre-vehicle encounter flag. A new actor or encounter
is made zero (datum_new), so a game saved by an older build knows none,
and the game state is laid out as before. Stubbs mode only. */

enum
{
	_stubbs_disguise_none = 0,
	_stubbs_disguise_possessed,
	_stubbs_disguise_zombie,
	_stubbs_disguise_playing_dead,
	_stubbs_disguise_mimicking_team,
	_stubbs_disguise_statue,
	_stubbs_disguise_carrying_cover,
	_stubbs_disguise_friendly_robot,
	NUMBER_OF_STUBBS_DISGUISES,
	/* (the retail game's teams: its civilians, and its possessed) */
	STUBBS_TEAM_CIVILIAN = 2,
	STUBBS_TEAM_POSSESSED = 9,
};

static char const *const stubbs_disguise_names[NUMBER_OF_STUBBS_DISGUISES] =
{
	"none", "possessed", "zombie", "playing_dead", "mimicking_team", "statue", "carrying_cover", "friendly_robot",
};

typedef char stubbs_actor_disguise_room_assert[
	offsetof(struct actor_meta_data, prevehicle_encounter_index) >=
		offsetof(struct actor_meta_data, stored_prevehicle_encounter) + sizeof(boolean) + 1 ? 1 : -1];
typedef char stubbs_encounter_disguise_room_assert[
	offsetof(struct encounter_datum, link_encounter_count) >=
		offsetof(struct encounter_datum, is_prevehicle_encounter) + sizeof(boolean) + 1 ? 1 : -1];

static byte *stubbs_actor_known_disguises(
	struct actor_datum *actor)
{
	return (byte *)&actor->meta.stored_prevehicle_encounter + sizeof(boolean);
}

static byte *stubbs_encounter_unknowable_disguises(
	struct encounter_datum *encounter)
{
	return (byte *)&encounter->is_prevehicle_encounter + sizeof(boolean);
}

static short stubbs_disguise_from_name(
	long argument)
{
	char const *name = argument ? (char const *)xbox_pointer((unsigned long)argument) : NULL;
	short index;

	for (index = 0; name && index < NUMBER_OF_STUBBS_DISGUISES; index++)
	{
		if (!_stricmp(name, stubbs_disguise_names[index]))
			return index;
	}
	return NONE;
}

static boolean stubbs_actor_knows_disguise(
	struct actor_datum *actor,
	short disguise)
{
	return TEST_FLAG(*stubbs_actor_known_disguises(actor), disguise) != 0;
}

static short stubbs_unit_disguise(
	long unit_index)
{
	return stubbs_possession_unit_taken(unit_index) ? _stubbs_disguise_possessed : _stubbs_disguise_none;
}

/* an actor's props of a unit (all its props for NONE) on the team they
show it now, and its enemies and allies with them (the retail game does
this for a prop on each look at it; Halo only when an allegiance changes:
here when a disguise is learned or forgotten, and when the hand takes a
body or lets it go) */
static long stubbs_actor_props_see_anew(
	long actor_index,
	long unit_index)
{
	long count = 0;
	struct actor_datum *actor = actor_get(actor_index);
	struct prop_iterator iterator;
	struct prop_datum *prop;

	prop_iterator_new(&iterator, actor_index);
	for (prop = prop_iterator_next(&iterator); prop; prop = prop_iterator_next(&iterator))
	{
		struct unit_datum *unit;

		if (prop->unit_index == NONE || (unit_index != NONE && prop->unit_index != unit_index))
			continue;
		unit = unit_try_and_get(prop->unit_index);
		if (!unit)
			continue;
		prop->team_index = stubbs_functions_prop_team(actor_index, prop->unit_index, unit->object.owner_team_index);
		prop->enemy = game_team_is_enemy(actor->meta.team_index, prop->team_index);
		prop->ally = game_team_is_ally(actor->meta.team_index, prop->team_index);
		count++;
	}
	return count;
}

/* (for the log: how many of an actor's props are of a body in a disguise,
and they show it on the possessed team) */
static long stubbs_actor_disguised_looks(
	long actor_index)
{
	struct prop_iterator iterator;
	struct prop_datum *prop;
	long count = 0;

	prop_iterator_new(&iterator, actor_index);
	for (prop = prop_iterator_next(&iterator); prop; prop = prop_iterator_next(&iterator))
	{
		if (prop->unit_index != NONE && stubbs_unit_disguise(prop->unit_index) != _stubbs_disguise_none &&
			prop->team_index == STUBBS_TEAM_POSSESSED)
		{
			count++;
		}
	}
	return count;
}

/* (the retail game's actor_learn_disguise, but for its suspicion and the
line an actor may say on learning: not written yet) */
static void stubbs_actor_learn_disguise(
	long actor_index,
	short disguise)
{
	if (disguise == _stubbs_disguise_none || disguise == _stubbs_disguise_friendly_robot)
		return;
	*stubbs_actor_known_disguises(actor_get(actor_index)) |= (byte)FLAG(disguise);
	stubbs_actor_props_see_anew(actor_index, NONE);
}

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
void stubbs_functions_disguise_unit_changed(
	long unit_index)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	struct unit_datum *unit;
	struct scenario *scenario = global_scenario_get();
	char const *encounter_name = "";
	long count = 0;

	if (!stubbs_mode_active() || unit_index == NONE || !actor_data)
		return;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long looks = stubbs_actor_props_see_anew(iterator.datum_index, unit_index);

		/* (the first looker's encounter, for the log) */
		if (looks && !count && scenario && actor->meta.encounter_index != NONE &&
			VALID_INDEX(actor->meta.encounter_index & UNSIGNED_SHORT_MAX, scenario->ai_encounters.count))
		{
			encounter_name = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, actor->meta.encounter_index & UNSIGNED_SHORT_MAX,
				struct encounter_definition)->name;
		}
		count += looks;
	}
	unit = unit_try_and_get(unit_index);
	stubbs_mode_log("the AI's %ld looks at %s (%s and others) see it %s", count,
		unit ? tag_get_name(unit->definition_index) : "a unit", encounter_name,
		stubbs_unit_disguise(unit_index) == _stubbs_disguise_possessed ? "possessed" : "as itself");
}
#endif

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
short stubbs_functions_prop_team(
	long actor_index,
	long unit_index,
	short team_index)
{
	struct actor_datum *actor;
	short disguise;

	if (!stubbs_mode_active() || actor_index == NONE)
		return team_index;
	disguise = stubbs_unit_disguise(unit_index);
	if (disguise == _stubbs_disguise_none)
		return team_index;
	actor = actor_get(actor_index);
	if (stubbs_actor_knows_disguise(actor, disguise))
		return disguise == _stubbs_disguise_possessed ? STUBBS_TEAM_POSSESSED : team_index;
	return STUBBS_TEAM_CIVILIAN;
}
#endif

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
void stubbs_functions_disguise_fight_player(
	long actor_index)
{
	struct prop_iterator iterator;
	struct prop_datum *prop;
	struct actor_datum *actor;

	if (!stubbs_mode_active() || actor_index == NONE)
		return;
	actor = actor_get(actor_index);
	prop_iterator_new(&iterator, actor_index);
	for (prop = prop_iterator_next(&iterator); prop; prop = prop_iterator_next(&iterator))
	{
		short disguise;

		if (!prop->player)
			continue;
		disguise = stubbs_unit_disguise(prop->unit_index);
		if (!stubbs_actor_knows_disguise(actor, disguise))
			stubbs_actor_learn_disguise(actor_index, disguise);
	}
}
#endif

static boolean stubbs_function_disguise(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct ai_script_actor_reference_iterator iterator;
	struct actor_datum *actor;
	long *arguments;
	boolean known = !_stricmp(name, "ai_set_disguise_known");
	boolean knowable = !_stricmp(name, "ai_set_disguise_knowable");
	boolean count = !_stricmp(name, "ai_disguise_knowledge_count");
	short disguise;
	long result = 0;

	if (!known && !knowable && !count)
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	disguise = stubbs_disguise_from_name(arguments[1]);
	if (disguise == NONE)
	{
		stubbs_mode_log("%s: no disguise of that name", name);
	}
	else if (knowable)
	{
		struct scenario *scenario = global_scenario_get();
		long encounter_index = arguments[0] & UNSIGNED_SHORT_MAX;

		if (arguments[0] != NONE && scenario && VALID_INDEX(encounter_index, scenario->ai_encounters.count))
		{
			byte *unknowable = stubbs_encounter_unknowable_disguises(encounter_get(encounter_index));

			if (arguments[2] & 0xFF)
				*unknowable &= (byte)~FLAG(disguise);
			else
				*unknowable |= (byte)FLAG(disguise);
		}
	}
	else if (arguments[0] != NONE)
	{
		long actors = 0, looks = 0;

		ai_index_actor_iterator_new(arguments[0], &iterator);
		for (actor = ai_index_actor_iterator_next(&iterator); actor; actor = ai_index_actor_iterator_next(&iterator))
		{
			if (count)
			{
				if (disguise == _stubbs_disguise_none ||
					(disguise != _stubbs_disguise_friendly_robot && stubbs_actor_knows_disguise(actor, disguise)))
				{
					result++;
				}
			}
			else if (!(arguments[2] & 0xFF))
			{
				*stubbs_actor_known_disguises(actor) &= (byte)~FLAG(disguise);
				stubbs_actor_props_see_anew(iterator.actor_index, NONE);
			}
			else if (!stubbs_actor_knows_disguise(actor, disguise))
			{
				stubbs_actor_learn_disguise(iterator.actor_index, disguise);
			}
			if (!count)
			{
				actors++;
				looks += stubbs_actor_disguised_looks(iterator.actor_index);
			}
		}
		if (!count)
		{
			stubbs_mode_log("%s %s %s: %ld actors; their looks at a possessed body: %ld", name, stubbs_disguise_names[disguise],
				(arguments[2] & 0xFF) ? "true" : "false", actors, looks);
		}
	}
	hs_return(thread_index, result);
	return TRUE;
}

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
void stubbs_functions_activation_initialize(
	void)
{
	if (!stubbs_mode_active())
		return;
	stubbs_activations = game_state_malloc("stubbs activations", "list", sizeof(*stubbs_activations));
	csmemset(stubbs_activations, 0, sizeof(*stubbs_activations));
	stubbs_mode_log("the objects' activation list: %d entries in the game state", MAXIMUM_STUBBS_ACTIVATIONS);
	/* (and what the scripts say an object cannot do) */
	stubbs_object_flags = game_state_malloc("stubbs object flags", "list", sizeof(*stubbs_object_flags));
	csmemset(stubbs_object_flags, 0, sizeof(*stubbs_object_flags));
}

void stubbs_functions_activation_initialize_for_new_map(
	void)
{
	if (stubbs_activations)
	{
		stubbs_activations->count = 0;
		stubbs_activations->respawn_disabled = FALSE;
	}
	if (stubbs_object_flags)
		csmemset(stubbs_object_flags, 0, sizeof(*stubbs_object_flags));
	stubbs_object_flags_full_logged = FALSE;
}

void stubbs_functions_activation_pvs(
	unsigned long *pvs)
{
	struct scenario *scenario = global_scenario_get();
	struct structure_bsp *structure_bsp = global_structure_bsp_get();
	short index = 0;

	if (!stubbs_activations || !scenario || !structure_bsp)
		return;
	/* (a game saved when the list held 32: its last entry is the broken
	material types now) */
	if (stubbs_activations->count > MAXIMUM_STUBBS_ACTIVATIONS)
		stubbs_activations->count = MAXIMUM_STUBBS_ACTIVATIONS;
	while (index < stubbs_activations->count)
	{
		short cluster_index = NONE;
		long entry_index = stubbs_activations->entries[index].index;

		if (stubbs_activations->entries[index].type == _stubbs_activation_camera_point)
		{
			if (VALID_INDEX(entry_index, scenario->cutscene_camera_points.count))
			{
				struct scenario_cutscene_camera_point *point = TAG_BLOCK_GET_ELEMENT(
					&scenario->cutscene_camera_points, entry_index, struct scenario_cutscene_camera_point);
				struct location location;

				scenario_location_from_point(&location, &point->position);
				cluster_index = location.cluster_index;
			}
		}
		else if (object_try_and_get(entry_index))
		{
			struct object_datum *root = object_get(object_get_ultimate_parent(entry_index));

			if (TEST_FLAG(root->object.flags, _object_connected_to_map_bit))
				cluster_index = root->object.location.cluster_index;
		}
		else
		{
			/* (an object gone: out of the list) */
			stubbs_activations->entries[index] = stubbs_activations->entries[--stubbs_activations->count];
			continue;
		}
		if (VALID_INDEX(cluster_index, structure_bsp->clusters.count))
		{
			bit_vector_or((short)structure_bsp->clusters.count, pvs,
				structure_bsp_get_cluster_pvs(structure_bsp, cluster_index), pvs);
		}
		index++;
	}
}
#endif

/* ---------- the breakable surfaces broken

(breakable_surfaces_broken <material>) asks whether glass of a kind has
been broken. As the retail game does (its breakable_surfaces_broken; the
surfaces' break notes the type, and a new map or breakable_surfaces_reset
forgets them all), a surface that breaks sets its material type's bit in a
mask kept with the game state, so a saved game and a revert bring it back,
and the question is true once any type whose name holds the text has its
bit. The names are Stubbs's own material types, in its tags' order (its
globals tag's materials block: Halo's list is another). The mask lies in
the activation list's allocation, which only Stubbs mode makes and which is
as large as it was: Halo's game state is laid out as before, and a Stubbs
game saved before this is still taken. */

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty ones on a console) */
void stubbs_functions_breakable_surface_broken(
	long material_type)
{
	if (stubbs_activations && material_type >= 0 && material_type < NUMBER_OF_STUBBS_MATERIAL_TYPES)
	{
		unsigned long bit = 1ul << (material_type & 31);

		/* (the first of each type is logged: the scripts wait on these) */
		if (!(stubbs_activations->broken_materials[material_type >> 5] & bit))
			stubbs_mode_log("a breakable surface of '%s' broke", stubbs_material_type_names[material_type]);
		stubbs_activations->broken_materials[material_type >> 5] |= bit;
	}
}

void stubbs_functions_breakable_surfaces_reset(
	void)
{
	if (stubbs_activations)
		csmemset(stubbs_activations->broken_materials, 0, sizeof(stubbs_activations->broken_materials));
}
#endif

static boolean stubbs_breakable_surfaces_broken(
	char const *material)
{
	long type;

	if (!stubbs_activations || !material)
		return FALSE;
	for (type = 0; type < NUMBER_OF_STUBBS_MATERIAL_TYPES; type++)
	{
		if (strstr(stubbs_material_type_names[type], material) &&
			(stubbs_activations->broken_materials[type >> 5] & (1ul << (type & 31))))
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- co-op respawns the scripts ask for

(player_enable_respawn <boolean>) stops and allows the co-op respawn of a
dead player (a40 turns it off while the hand is alone in the station), and
(player_force_respawn) brings the dead back at once, safe or not, before a
level moves its players on (a30, a40, a50, b10, c50). As the retail game
does (its players_respawn_coop and player_force_respawn): while respawns
are off, an unforced respawn fails with a reason of its own (5, which the
HUD has no words for); a forced one runs Halo's respawn with its "the last
one failed" flag set for the call, which is what skips Halo's checks for
enemies and danger, when someone is dead and not everyone is. The switch is
kept with the game state, so a saved game and a revert bring it back, in
what was padding of the activation list (an allocation only Stubbs mode
makes, laid out as before). */

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
boolean stubbs_functions_respawn_disabled(
	void)
{
	return stubbs_activations && stubbs_activations->respawn_disabled;
}
#endif

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_respawn(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	if (!_stricmp(name, "player_enable_respawn"))
	{
		long *arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);

		if (!arguments)
			return TRUE;
		if (stubbs_activations)
			stubbs_activations->respawn_disabled = !(boolean)arguments[0];
		hs_return(thread_index, 0);
		return TRUE;
	}
	if (!_stricmp(name, "player_force_respawn"))
	{
		if (!players_are_all_dead())
		{
			struct data_iterator iterator;
			struct player_datum *player;
			boolean someone_dead = FALSE;

			data_iterator_new(&iterator, player_data);
			while ((player = data_iterator_next(&iterator)) != NULL)
			{
				if (player->unit_index == NONE)
					someone_dead = TRUE;
			}
			if (someone_dead)
			{
				players_globals->respawn_failed = TRUE;
				players_respawn_coop();
				players_globals->respawn_failed = FALSE;
			}
		}
		hs_return(thread_index, 0);
		return TRUE;
	}
	return FALSE;
}

/* ---------- help text for one player

(show_hud_help_text_for_player <boolean> <unit>) shows or hides the HUD's
help text for the player who drives the unit (a40 and b30, for each of two
players). As the retail game does (its show_hud_help_text_for_player and
show_hud_help_text): the HUD's scripted globals keep a bit for each local
player after Halo's "show the help text" switch, in the two bytes Halo
leaves unused there (so the game state is laid out as before). Showing for
a player sets his bit and the switch; hiding clears the bit and, with no
bit left, the switch. Halo's own show_hud_help_text sets or clears all four
with the switch (hud.c). A player is drawn the text only with his bit set
(hud_messaging.c). */

static unsigned short stubbs_help_text_players(void)
{
	unsigned short players;

	memcpy(&players, hud_scripted_globals->pad, sizeof(players));
	return players;
}

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty ones on a console) */
boolean stubbs_functions_help_text_hidden_from(
	short local_player_index)
{
	unsigned short players = stubbs_help_text_players();

	/* (no bit at all with the switch on is a game that began with the text
	shown, or one saved before the bits were kept: everyone's) */
	return players && local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS &&
		!(players & (1u << local_player_index));
}

void stubbs_functions_help_text_shown_to_all(
	boolean show)
{
	unsigned short players = show ? (1u << MAXIMUM_LOCAL_PLAYERS) - 1 : 0;

	memcpy(hud_scripted_globals->pad, &players, sizeof(players));
}
#endif

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_help_text(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	long player_index;

	if (_stricmp(name, "show_hud_help_text_for_player"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	player_index = arguments[1] != NONE ? player_index_from_unit_index(arguments[1]) : NONE;
	if (player_index != NONE)
	{
		short local_player_index = ((struct player_datum *)datum_get(player_data, player_index))->local_player_index;

		if (local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS)
		{
			unsigned short players = stubbs_help_text_players();

			if ((boolean)arguments[0])
			{
				players |= 1u << local_player_index;
				hud_scripted_globals->show_hud_help_text = TRUE;
			}
			else
			{
				players &= ~(1u << local_player_index);
				if (!players)
					hud_scripted_globals->show_hud_help_text = FALSE;
			}
			memcpy(hud_scripted_globals->pad, &players, sizeof(players));
		}
	}
	hs_return(thread_index, 0);
	return TRUE;
}

/* ---------- an object's function set by a script

(object_set_function_value <object> <function> <real>) sets one of an
object's four functions, "a" to "d", for objects whose tag feeds a function
from nothing (b30: how bright each generator's and the dam's lightning
is). As the retail game does (its object_set_function_value): the name
must be one letter, the value is kept between 0 and 1, and it is written
to the object's incoming function value, which the object's own functions
then read as they do a value of Halo's (objects.c). */

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_object_function(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	struct object_datum *object;
	char const *function;

	if (_stricmp(name, "object_set_function_value"))
		return FALSE;
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	object = arguments[0] != NONE ? object_try_and_get(arguments[0]) : NULL;
	function = (char const *)xbox_pointer((unsigned long)arguments[1]);
	if (object && function && function[0] >= 'a' && function[0] <= 'd' && !function[1])
	{
		real value;

		memcpy(&value, &arguments[2], sizeof(value));
		object->object.incoming_function_values[function[0] - 'a'] = PIN(value, 0.f, 1.f);
	}
	hs_return(thread_index, 0);
	return TRUE;
}

/* ---------- the questions the scripts ask about objects

Each as the retail game's own note on it says (Stubbs.exe's function
descriptions); the levels wait on them (b30, c40: how close an object is to
a camera point; a50, b30, c10: who is in a volume; most levels: what kind of
unit the player is) */

static long stubbs_real_bits(real value)
{
	long bits;

	memcpy(&bits, &value, sizeof(bits));
	return bits;
}

/* returns TRUE once it has returned the call's value */
static boolean stubbs_function_query(
	char const *name,
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments;
	long value = 0;

	if (_stricmp(name, "objects_in_volume") && _stricmp(name, "object_is_instance") &&
		_stricmp(name, "object_distance_to_camera_point") && _stricmp(name, "objects_distance") &&
		_stricmp(name, "unit_get_weapon") && _stricmp(name, "breakable_surfaces_broken"))
	{
		return FALSE;
	}
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return TRUE;
	/* (objects_in_volume <objects> <volume>): "trims the object list to only
	include objects within the specified volume" */
	if (!_stricmp(name, "objects_in_volume"))
	{
		long reference, object_index;
		short volume = (short)arguments[1];

		value = object_list_new();
		for (object_index = object_list_get_first(arguments[0], &reference); object_index != NONE;
			object_index = object_list_get_next(arguments[0], &reference))
		{
			if (volume != NONE && value != NONE && scenario_trigger_volume_test_object(volume, object_index))
				object_list_add(value, object_index);
		}
	}
	/* (object_is_instance <object> <object definition>): "returns true if
	the object is of the specified type" */
	else if (!_stricmp(name, "object_is_instance"))
	{
		struct object_datum *object = arguments[0] != NONE ? object_try_and_get(arguments[0]) : NULL;

		value = object && arguments[1] != NONE && object->definition_index == arguments[1];
	}
	/* (object_distance_to_camera_point <camera point> <object>): "returns
	the distance from the object to the cutscene flag" (-1 without one) */
	else if (!_stricmp(name, "object_distance_to_camera_point"))
	{
		struct tag_block *points = &global_scenario_get()->cutscene_camera_points;
		short point_index = (short)arguments[0];
		real distance = -1.f;

		if (point_index >= 0 && point_index < points->count && arguments[1] != NONE &&
			object_try_and_get(arguments[1]))
		{
			struct scenario_cutscene_camera_point *point = TAG_BLOCK_GET_ELEMENT(points, point_index,
				struct scenario_cutscene_camera_point);
			real_point3d origin;

			object_get_origin(arguments[1], &origin);
			distance = square_root(distance_squared3d(&origin, &point->position));
		}
		value = stubbs_real_bits(distance);
	}
	/* (objects_distance <objects> <object>): "returns the shortest distance
	between any of the objects in the list and the specified object" (-1
	for none) */
	else if (!_stricmp(name, "objects_distance"))
	{
		long reference, object_index;
		real shortest = -1.f;
		real_point3d origin, other;

		if (arguments[1] != NONE && object_try_and_get(arguments[1]))
		{
			object_get_origin(arguments[1], &origin);
			for (object_index = object_list_get_first(arguments[0], &reference); object_index != NONE;
				object_index = object_list_get_next(arguments[0], &reference))
			{
				real distance;

				/* (a listed object deleted since is passed over: #1861) */
				if (!object_try_and_get(object_index))
					continue;
				object_get_origin(object_index, &other);
				distance = square_root(distance_squared3d(&origin, &other));
				if (shortest < 0.f || distance < shortest)
					shortest = distance;
			}
		}
		value = stubbs_real_bits(shortest);
	}
	/* (breakable_surfaces_broken <material>): whether a breakable surface
	of a material type whose name holds the text has broken since the map
	began or the surfaces were last reset (b30's zombies leave their room
	once its "sturdy glass" is broken) */
	else if (!_stricmp(name, "breakable_surfaces_broken"))
	{
		value = stubbs_breakable_surfaces_broken((char const *)xbox_pointer((unsigned long)arguments[0]));
	}
	/* (unit_get_weapon <unit>): "returns the weapon that the unit is
	currently wielding" */
	else
	{
		struct unit_datum *unit = arguments[0] != NONE ? unit_try_and_get(arguments[0]) : NULL;

		value = unit ? unit_inventory_get_weapon(arguments[0], unit->unit.current_weapon_index) : NONE;
	}
	hs_return(thread_index, value);
	return TRUE;
}

static boolean stubbs_functions_ready;

static void stubbs_functions_prepare(
	void)
{
	size_t index;

	if (stubbs_functions_ready)
		return;
	stubbs_functions_ready = TRUE;
	for (index = 0; index < sizeof(stubbs_functions) / sizeof(*stubbs_functions); index++)
	{
		struct stubbs_function *function = &stubbs_functions[index];
		short parameter;

		function->definition.parameter_types[0] = function->types[0];
		for (parameter = 1; parameter < function->definition.parameter_count; parameter++)
			function->more_parameter_types[parameter - 1] = function->types[parameter];
	}
}

long stubbs_function_count(
	void)
{
	if (shadowrun_mode_active())
		return shadowrun_function_count();
	return stubbs_mode_active() ? (long)(sizeof(stubbs_functions) / sizeof(*stubbs_functions)) : 0;
}

struct hs_function_definition *stubbs_function_get(
	long index)
{
	if (shadowrun_mode_active())
		return shadowrun_function_get(index);
	if (index < 0 || index >= stubbs_function_count())
		return NULL;
	stubbs_functions_prepare();
	return &stubbs_functions[index].definition;
}

long stubbs_function_find(
	char const *name)
{
	long index;

	if (shadowrun_mode_active())
		return shadowrun_function_find(name);
	for (index = 0; name && index < stubbs_function_count(); index++)
	{
		if (!_stricmp(stubbs_functions[index].definition.name, name))
			return index;
	}
	return NONE;
}

static void stubbs_function_evaluate(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct stubbs_function *function;
	long index = function_index - hs_function_table_count;
	long value = 0;

	if (index < 0 || index >= stubbs_function_count())
	{
		hs_return(thread_index, 0);
		return;
	}
	function = &stubbs_functions[index];
	if (function->halo_name)
	{
		if (function->halo_index == NONE)
			function->halo_index = stubbs_halo_function_find(function->halo_name);
		if (function->halo_index != NONE && function->halo_index < hs_function_table_count)
		{
			/* (Halo's evaluator, reading the arguments as this function's,
			which are the same) */
			hs_function_get(function->halo_index)->evaluate(function_index, thread_index, initialize);
			return;
		}
	}
	if (stubbs_function_players(function->definition.name, thread_index))
		return;
	if (stubbs_function_routed(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_native(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_object_flags(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_action_test(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_query(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_push(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_spawn(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_title(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_activation(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_flee(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_disguise(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_respawn(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_help_text(function->definition.name, function_index, thread_index, initialize))
		return;
	if (stubbs_function_object_function(function->definition.name, function_index, thread_index, initialize))
		return;
	if (!function->logged)
	{
		function->logged = TRUE;
		stubbs_mode_log("script function %s does nothing yet", function->definition.name);
	}
	switch (function->definition.return_type)
	{
	case _hs_type_object_list:
	case _hs_type_object:
	case _hs_type_unit:
	case _hs_type_vehicle:
		value = NONE;
		break;
	}
	hs_return(thread_index, value);
}

/* ---------- a name placed on demand

A Stubbs map places some of its named units "not automatically" and its
scripts hand the name straight to ai_attach (a10's spare zombies for the
whistle lesson): the name has no object until it is used. hs_cast
(hs_runtime.c) creates such a unit as a script casts its name, for a name
whose placement says so and that has no object yet. */

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty one on a console) */
boolean stubbs_functions_name_placed_on_demand(
	short object_name_index)
{
	struct scenario *scenario = global_scenario_get();
	struct scenario_object_name *name;
	struct tag_block *placements;
	struct scenario_object_datum *placement;
	long placement_size;

	if (!scenario || !VALID_INDEX(object_name_index, scenario->object_names.count))
		return FALSE;
	name = TAG_BLOCK_GET_ELEMENT(&scenario->object_names, object_name_index, struct scenario_object_name);
	if (!VALID_INDEX(name->runtime_object_type, NUMBER_OF_OBJECT_TYPES) ||
		object_type_definition_get(name->runtime_object_type)->placement_tag_block_offset == NONE ||
		object_type_definition_get(name->runtime_object_type)->palette_tag_block_offset == NONE)
	{
		return FALSE;
	}
	placements = scenario_get_object_type_scenario_datums(scenario, name->runtime_object_type, &placement_size);
	if (!placements || !VALID_INDEX(name->runtime_scenario_datum_index, placements->count))
		return FALSE;
	placement = (struct scenario_object_datum *)tag_block_get_element_with_size(
		placements, name->runtime_scenario_datum_index, placement_size);
	return TEST_FLAG(placement->placement_flags, 0) != 0; /* (bit 0: not placed automatically) */
}
#endif
