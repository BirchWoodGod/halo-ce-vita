/*
OPENSAUCE_SCRIPTS.C

The script functions and globals the scripts of OpenSauce's maps call that
the game lacks (opensauce_scripts.h), as a table after Halo's and Stubbs
mode's, there only on a map with an OpenSauce header (opensauce_map.c).
Without them, the game drops every script that calls one (hs_compile.c):
SPV3 lost 8 to 41 percent of each map's scripts so.

What each does is OpenSauce's (Kornner Studios, GPL-3.0-or-later): its
script definitions (ScriptLibrary.Definitions.*.inl) for their names and
signatures, ObjectFieldDefinitions for the data names and the fields they
are, and its evaluators (Objects.Scripting.inl, Players.Scripting.inl) for
what a call does with a name it doesn't know (nothing, and -1 or none
back). Read as facts; the code is this game's:
  - the object, unit, weapon and player data functions read and write the
    named field of this game's object (Halo PC's object, unit and weapon
    layouts past the object header are the Xbox's: lua_twiddlings_objects.c),
    a set refused, as OpenSauce refuses it, for a field it does not let
    a network game change;
  - weapon_data_trigger_set_real changes the weapon's tag, as OpenSauce's
    does, for every weapon of it, until the map loads again;
  - the numbers and bits (abs_real, bit_test, bit_toggle), distances, and
    physics_set_gravity (opensauce_map.c puts the gravity back);
  - post-processing's (pp_*) go to the map's post-processing
    (opensauce_postprocess.c), where the map has some and the build draws
    it; elsewhere an effect instance's active flag and fade are kept, the
    fade done at once, as nothing is drawn;
  - display_scripted_ui_widget opens the widget the map's project_yellow
    (or project_yellow_globals) lists under the name, as OpenSauce's
    UIWidgets.cpp does: a widget of its own, the one open closed (none on
    the dedicated server, as OpenSauce's has none);
  - ai_transform_actor, ai_transform_actors, ai_transform_actors_by_type
    and ai_actor_is_transforming start and ask after the map's actor
    variant transforms (opensauce_transforms.c), on the host;
  - structure_bsp_set_lightmap_set and structure_bsp_set_sky_set choose a
    BSP's lightmap or sky set by name (opensauce_bsp_sets.c);
  - play_bink_movie plays the movie over the game, as OpenSauce's does,
    the map pack's own file first (opensauce_play_bink_movie);
  - the rest are ported from OpenSauce's evaluators (its
    ScriptLibrary.MiscScriptingFunctions.inl, Players.Scripting.inl,
    GameStateRuntimeData.cpp, Objects.Scripting.inl, GameState.Scripting.inl
    and PostProcessingScripting.cpp, Kornner Studios, GPL-3.0-or-later):
    machine_is_host and _dedi, the team and player data functions, the
    runtime integers and vectors (kept in the game state, as OpenSauce
    keeps them, so a checkpoint's revert puts them back), the bitwise and
    number functions, physics_get_gravity and physics_constants_reset, the
    weapons' magazines, the post-processing lookups and the bloom's size,
    mix amount and minimum color. Each changes the game only on the host
    (opensauce_script_may_set), and nothing new goes over the network;
  - what does nothing in OpenSauce's own game does nothing here, said
    once: the faux zones it retired, its dedicated server's web server and
    map downloads, its editor's debug functions, and the Halo PC ones its
    release builds left out (team HUD placement, shader reloads, object
    watches, DirectSound settings);
  - the third and fourth grenade counts on a map whose globals list only
    two answer 0, and say so once.
The globals are Halo PC's network globals (vehicle_incremental_rate and the
rest, which SPV3's scripts use as their own variables) and OpenSauce's motion
blur ones, of the types Halo PC's and OpenSauce's scripts give them
(BlamLib's Halo1_CE_Scripting.xml, in OpenSauce's repository).
*/

#include "cseries.h"
#include "errors.h"
#include "opensauce_scripts.h"

#ifdef OPENSAUCE_SCRIPTS

#include "hs/hs.h"
#include "hs/object_lists.h"
#include "game/game.h"
#include "game/players.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "bink/bink_playback.h"
#include "interface/ui_widget.h"
#include "halo_map_packs.h"
#include "opensauce.h"
#include "game_state_tail.h"
#include "opensauce_postprocess.h"
#include "opensauce_transforms.h"
#include "opensauce_bsp_sets.h"
#include "stubbs_functions.h"
#include "../../../../linux/game/network_coop.h"
#include "networking/network_game_globals.h"
#include "hs/hs_scenario_definitions.h"
#include "game/game_engine.h"
#include "physics/physics.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "../../../../linux/game/network_distributed.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* (sv_httpserver_ban_ip's nine) */
	MAXIMUM_OPENSAUCE_PARAMETERS = 9,
	/* (effect_postprocess_collection's instances: tag_schema_opensauce.c) */
	MAXIMUM_OPENSAUCE_EFFECT_INSTANCES = 32,
};

/* the most physics_set_gravity takes */
#define OPENSAUCE_MAXIMUM_GRAVITY_SCALE 10.0f

/* ---------- structures */

struct opensauce_script_function
{
	struct hs_function_definition definition;
	/* (the parameters after the first follow the definition: hs.h) */
	short more_parameter_types[MAXIMUM_OPENSAUCE_PARAMETERS - 1];
	short types[MAXIMUM_OPENSAUCE_PARAMETERS];
	/* (a function not made real yet says so once) */
	boolean logged;
};

struct opensauce_script_global
{
	char const *name;
	short type;
	long initial;
};

/* ---------- prototypes */

boolean hs_macro_function_parse(short function_index, long expression_index);
extern long const hs_function_table_count;
static void opensauce_script_evaluate(short function_index, long thread_index, boolean initialize);

/* ---------- globals */

#define OPENSAUCE_SCRIPT_FUNCTION(name, return_type, count, ...) \
	{ { return_type, 0, name, hs_macro_function_parse, opensauce_script_evaluate, "OpenSauce's", NULL, count, \
		{ 0 } }, { 0 }, __VA_ARGS__, FALSE }

/* (OpenSauce's signatures: every one SPV3's scripts call, and the actor
variant transforms'. Halo PC's sound gains, which SPV3's scripts call too,
are every map's: hs.c) */
static struct opensauce_script_function opensauce_script_functions[] =
{
	OPENSAUCE_SCRIPT_FUNCTION("weapon_data_get_real", _hs_type_real, 2, { _hs_type_object, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("weapon_data_set_real", _hs_type_void, 3,
		{ _hs_type_object, _hs_type_string, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("weapon_data_trigger_set_real", _hs_type_void, 5,
		{ _hs_type_object, _hs_type_long_integer, _hs_type_string, _hs_type_string, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("objects_distance_to_object", _hs_type_real, 2, { _hs_type_object_list, _hs_type_object }),
	OPENSAUCE_SCRIPT_FUNCTION("object_data_get_real", _hs_type_real, 3,
		{ _hs_type_object, _hs_type_string, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("object_data_set_real", _hs_type_void, 4,
		{ _hs_type_object, _hs_type_string, _hs_type_string, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("object_data_set_vector", _hs_type_boolean, 3,
		{ _hs_type_object, _hs_type_string, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("unit_data_get_object", _hs_type_object, 2, { _hs_type_unit, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("unit_data_get_integer", _hs_type_long_integer, 2, { _hs_type_unit, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("unit_data_set_integer", _hs_type_void, 3,
		{ _hs_type_unit, _hs_type_string, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("unit_data_get_real", _hs_type_real, 2, { _hs_type_unit, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("unit_data_set_real", _hs_type_void, 3, { _hs_type_unit, _hs_type_string, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("player_data_get_object", _hs_type_object, 2,
		{ _hs_type_short_integer, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("player_data_set_real", _hs_type_void, 3,
		{ _hs_type_short_integer, _hs_type_string, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("abs_real", _hs_type_real, 1, { _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("bit_test", _hs_type_boolean, 2, { _hs_type_long_integer, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bit_toggle", _hs_type_long_integer, 3,
		{ _hs_type_long_integer, _hs_type_short_integer, _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("physics_set_gravity", _hs_type_void, 1, { _hs_type_real }),
	/* (post-processing: kept, not drawn) */
	OPENSAUCE_SCRIPT_FUNCTION("pp_set_effect_instance_active", _hs_type_void, 2,
		{ _hs_type_short_integer, _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_set_effect_instance_fade", _hs_type_void, 4,
		{ _hs_type_short_integer, _hs_type_real, _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_get_effect_instance_current_fade", _hs_type_real, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_set_effect_shader_variable_integer", _hs_type_void, 4,
		{ _hs_type_short_integer, _hs_type_short_integer, _hs_type_long_integer, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_set_effect_shader_variable_real", _hs_type_void, 7,
		{ _hs_type_short_integer, _hs_type_short_integer, _hs_type_real, _hs_type_real, _hs_type_real,
			_hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_bloom_set_maximum_color", _hs_type_void, 4,
		{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_bloom_set_exposure", _hs_type_void, 2, { _hs_type_real, _hs_type_real }),
	/* (a movie: opensauce_play_bink_movie) */
	OPENSAUCE_SCRIPT_FUNCTION("play_bink_movie", _hs_type_void, 1, { _hs_type_string }),
	/* (BSP lightmap and sky sets: opensauce_bsp_sets.c) */
	OPENSAUCE_SCRIPT_FUNCTION("structure_bsp_set_sky_set", _hs_type_boolean, 2,
		{ _hs_type_short_integer, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("structure_bsp_set_lightmap_set", _hs_type_boolean, 2,
		{ _hs_type_short_integer, _hs_type_string }),
	/* (parts the game does not have yet) */
	OPENSAUCE_SCRIPT_FUNCTION("display_scripted_ui_widget", _hs_type_boolean, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("scenario_faux_zone_switch_sky", _hs_type_boolean, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_vector_set", _hs_type_boolean, 5,
		{ _hs_type_short_integer, _hs_type_string, _hs_type_real, _hs_type_real, _hs_type_real }),
	/* (the actor variant transforms': opensauce_transforms.c) */
	OPENSAUCE_SCRIPT_FUNCTION("ai_transform_actor", _hs_type_boolean, 3,
		{ _hs_type_object, _hs_type_string, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("ai_transform_actors", _hs_type_boolean, 3,
		{ _hs_type_object_list, _hs_type_string, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("ai_transform_actors_by_type", _hs_type_boolean, 4,
		{ _hs_type_object_list, _hs_type_actor_variant, _hs_type_string, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("ai_actor_is_transforming", _hs_type_boolean, 1, { _hs_type_object }),
	/* (the rest of OpenSauce's, and the Halo PC ones it gives back to every
	map: opensauce_script_more. Multiplayer first) */
	OPENSAUCE_SCRIPT_FUNCTION("machine_is_host", _hs_type_boolean, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("machine_is_dedi", _hs_type_boolean, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("volume_test_player_team", _hs_type_boolean, 2,
		{ _hs_type_trigger_volume, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("volume_test_player_team_all", _hs_type_boolean, 2,
		{ _hs_type_trigger_volume, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("player_team_teleport", _hs_type_void, 2,
		{ _hs_type_short_integer, _hs_type_cutscene_flag }),
	OPENSAUCE_SCRIPT_FUNCTION("player_team_players", _hs_type_object_list, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("player_data_get_integer", _hs_type_long_integer, 2,
		{ _hs_type_short_integer, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("player_team_data_get_integer", _hs_type_long_integer, 2,
		{ _hs_type_short_integer, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("player_data_get_real", _hs_type_real, 2, { _hs_type_short_integer, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("player_local_get", _hs_type_short_integer, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("game_engine_data_get_integer", _hs_type_long_integer, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_integers_reset", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_integer_get", _hs_type_long_integer, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_integer_set", _hs_type_long_integer, 2,
		{ _hs_type_short_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_integer_inc", _hs_type_long_integer, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_integer_dec", _hs_type_long_integer, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_integer_operation", _hs_type_long_integer, 3,
		{ _hs_type_short_integer, _hs_type_string, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_vectors_reset", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_vector_get_element", _hs_type_real, 2,
		{ _hs_type_short_integer, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_vector_set_element", _hs_type_boolean, 4,
		{ _hs_type_short_integer, _hs_type_short_integer, _hs_type_string, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_vector_operation", _hs_type_boolean, 3,
		{ _hs_type_short_integer, _hs_type_string, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("runtime_vector_to_string", _hs_type_string, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("object_data_save_vector", _hs_type_boolean, 3,
		{ _hs_type_object, _hs_type_string, _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("abs_integer", _hs_type_long_integer, 1, { _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bitwise_and", _hs_type_long_integer, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bitwise_or", _hs_type_long_integer, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bitwise_xor", _hs_type_long_integer, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bitwise_lhs", _hs_type_long_integer, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bitwise_rhs", _hs_type_long_integer, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bit_flags_test", _hs_type_boolean, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("bit_flags_toggle", _hs_type_long_integer, 3,
		{ _hs_type_long_integer, _hs_type_long_integer, _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("hex_string_to_long", _hs_type_long_integer, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("physics_get_gravity", _hs_type_real, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("physics_constants_reset", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("weapon_data_magazine_get_integer", _hs_type_long_integer, 4,
		{ _hs_type_object, _hs_type_long_integer, _hs_type_string, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("weapon_data_magazine_set_integer", _hs_type_void, 5,
		{ _hs_type_object, _hs_type_long_integer, _hs_type_string, _hs_type_string, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_load", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_unload", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_get_effect_instance_index_by_name", _hs_type_short_integer, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_get_effect_instance_fade_direction", _hs_type_short_integer, 1,
		{ _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_get_effect_index_by_name", _hs_type_short_integer, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_get_effect_is_valid", _hs_type_boolean, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_get_effect_shader_variable_index_by_name", _hs_type_short_integer, 2,
		{ _hs_type_short_integer, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_set_effect_shader_variable_boolean", _hs_type_void, 4,
		{ _hs_type_short_integer, _hs_type_short_integer, _hs_type_boolean, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_set_effect_shader_instance_active", _hs_type_void, 3,
		{ _hs_type_short_integer, _hs_type_short_integer, _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_bloom_set_size", _hs_type_void, 2, { _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_bloom_set_mix_amount", _hs_type_void, 2, { _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("pp_bloom_set_minimum_color", _hs_type_void, 4,
		{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("vehicle_remapper_enabled", _hs_type_boolean, 1, { _hs_type_string }),
	/* (OpenSauce's that do nothing in OpenSauce either: the faux zones it
	retired, and what only its editor builds or its dedicated server's web
	server do) */
	OPENSAUCE_SCRIPT_FUNCTION("scenario_faux_zones_reset", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("scenario_faux_zone_current_switch_variant", _hs_type_boolean, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("scenario_faux_zone_switch_variant", _hs_type_boolean, 2,
		{ _hs_type_string, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("game_change_version_id", _hs_type_boolean, 2, { _hs_type_boolean, _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("data_array_info", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("dump_view_state", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("test_networking", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_set_thread_count", _hs_type_void, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_set_root", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_set_throttle", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_set_ports", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_show_config", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_start", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_stop", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_log_enable", _hs_type_void, 1, { _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_set_connection_ban", _hs_type_void, 3,
		{ _hs_type_long_integer, _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_banlist", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_banlist_file", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_ban_ip", _hs_type_void, 9,
		{ _hs_type_boolean, _hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer,
			_hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer,
			_hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_httpserver_unban_ip", _hs_type_void, 1, { _hs_type_short_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_mapdownload_start_server", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_mapdownload_stop_server", _hs_type_void, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_mapdownload_set_part_definitions_path", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_mapdownload_set_host", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("sv_mapdownload_reload_map_part_definitions", _hs_type_void, 0, { 0 }),
	/* (Halo PC's that its release builds left out and OpenSauce puts back,
	doing nothing: its ScriptLibrary.Fixups.inl) */
	OPENSAUCE_SCRIPT_FUNCTION("hud_team_icon_set_pos", _hs_type_void, 2, { _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("hud_team_icon_set_scale", _hs_type_void, 2, { _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("hud_team_background_set_pos", _hs_type_void, 2,
		{ _hs_type_long_integer, _hs_type_long_integer }),
	OPENSAUCE_SCRIPT_FUNCTION("hud_team_background_set_scale", _hs_type_void, 2, { _hs_type_real, _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("reload_shader_transparent_chicago", _hs_type_void, 1, { _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("rasterizer_reload_effects", _hs_type_void, 1, { _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("oid_watch", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("oid_dump", _hs_type_void, 1, { _hs_type_string }),
	OPENSAUCE_SCRIPT_FUNCTION("oid_status", _hs_type_void, 1, { _hs_type_string }),
	/* (Halo PC's DirectSound settings: this game's sound has none of them) */
	OPENSAUCE_SCRIPT_FUNCTION("sound_enable_hardware", _hs_type_void, 2, { _hs_type_boolean, _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("sound_set_supplementary_buffers", _hs_type_void, 2,
		{ _hs_type_short_integer, _hs_type_boolean }),
	OPENSAUCE_SCRIPT_FUNCTION("sound_get_supplementary_buffers", _hs_type_short_integer, 0, { 0 }),
	OPENSAUCE_SCRIPT_FUNCTION("sound_set_rolloff", _hs_type_void, 1, { _hs_type_real }),
	OPENSAUCE_SCRIPT_FUNCTION("sound_set_factor", _hs_type_void, 1, { _hs_type_real }),
};

/* (Halo PC's network globals, at haloce.exe 1.0.10's starting values, and
OpenSauce's own at its starting values: ScriptLibrary.inl and
ScriptLibrary.Fixups.inl. Two are honored, read with
opensauce_script_global_boolean: ai_transforms_enabled, by the actor
variant transforms a unit's damage starts (opensauce_transforms.c), and
pp_internal_post_processes_enabled, by the map's post-processing effects
(opensauce_postprocess.c). The rest keep what a script sets: the effects,
shader extensions and G-buffer they turn on or off aren't drawn here, and
the radiosity ones are OpenSauce's editor's) */
static struct opensauce_script_global const opensauce_script_globals[] =
{
	{ "speed_hack_log_level", _hs_type_long_integer, 0 },
	{ "vehicle_incremental_rate", _hs_type_long_integer, 4 },
	{ "biped_incremental_rate", _hs_type_long_integer, 7 },
	{ "projectile_incremental_rate", _hs_type_long_integer, 15 },
	{ "oddball_baseline_rate", _hs_type_long_integer, 210 },
	{ "local_player_update_rate", _hs_type_long_integer, 15 },
	{ "local_player_log_level", _hs_type_long_integer, 0 },
	{ "net_bandwidth", _hs_type_long_integer, 0 },
	{ "cl_remote_player_action_queue_limit", _hs_type_long_integer, 2 },
	{ "cl_remote_player_action_queue_tick_limit", _hs_type_long_integer, 6 },
	{ "leaf_to_leaf_latency", _hs_type_boolean, 0 },
	{ "transport_dumping", _hs_type_boolean, 0 },
	{ "log_server_player_update_history", _hs_type_boolean, 0 },
	{ "use_new_vehicle_update_scheme", _hs_type_boolean, 1 },
	{ "use_super_remote_players_action_update", _hs_type_boolean, 1 },
	{ "pp_motion_blur_enabled", _hs_type_boolean, 0 },
	{ "pp_motion_blur_amount", _hs_type_real, 0 },
	{ "ai_transforms_enabled", _hs_type_boolean, 1 },
	{ "pp_external_post_processes_enabled", _hs_type_boolean, 1 },
	{ "pp_internal_post_processes_enabled", _hs_type_boolean, 1 },
	{ "pp_fxaa_enabled", _hs_type_boolean, 0 },
	{ "rasterizer_rt_display", _hs_type_short_integer, 0 },
	{ "rasterizer_gbuffer_enabled", _hs_type_boolean, 1 },
	{ "rasterizer_model_normal_mapping", _hs_type_boolean, 1 },
	{ "rasterizer_model_detail_normal_mapping", _hs_type_boolean, 1 },
	{ "rasterizer_model_specular_lights", _hs_type_boolean, 1 },
	{ "rasterizer_model_specular_map", _hs_type_boolean, 1 },
	{ "rasterizer_environment_dlm_diffuse", _hs_type_boolean, 1 },
	{ "rasterizer_environment_dlm_specular", _hs_type_boolean, 1 },
	{ "rasterizer_effect_depth_fade", _hs_type_boolean, 1 },
	{ "radiosity_quality", _hs_type_short_integer, 0 },
	{ "radiosity_step_count", _hs_type_short_integer, 0 },
	{ "radiosity_lines", _hs_type_boolean, 0 },
	{ "radiosity_normals", _hs_type_boolean, 0 },
};

/* port: Halo PC's script globals the Xbox's engine has none of, which any
map's scripts may read and set (riat's list of haloce.exe 1.0.10's, Custom
Edition's: Snowy's definition.json; their starting values haloce.exe's).
Each keeps the value a script gives it and changes nothing else: they are
Halo PC's network tunables, its debug switches and its fixed-function
lights, none of which this game has. A map gets only those its own scripts
name, after the scenario's and OpenSauce's globals (as it finds them while
its scripts load: opensauce_script_globals_collect), so no other map's
globals or saved games change. On an OpenSauce map the ones OpenSauce's
list has above are those */
static struct
{
	char const *name;
	short type;
	long initial;
	real initial_real;
} const halo_pc_script_globals[] =
{
	{ "debug_sound_cache_graph", _hs_type_boolean, 0, 0.f },
	{ "sound_obstruction_ratio", _hs_type_real, 0, 0.1f },
	{ "debug_sound_channels_detail", _hs_type_boolean, 0, 0.f },
	{ "debug_sound_hardware", _hs_type_boolean, 0, 0.f },
	{ "slow_server_startup_safety_zone_in_seconds", _hs_type_long_integer, 0, 0.f }, /* (none: Halo PC keeps no value of its own) */
	{ "debug_score", _hs_type_long_integer, 0, 0.f },
	{ "rasterizer_d3dlight_theta", _hs_type_real, 0, 0.0f }, /* (none: Halo PC keeps no value of its own) */
	{ "rasterizer_d3dlight_phi", _hs_type_real, 0, 0.0f }, /* (none: Halo PC keeps no value of its own) */
	{ "rasterizer_d3dlight_falloff", _hs_type_real, 0, 0.0f }, /* (none: Halo PC keeps no value of its own) */
	{ "rasterizer_d3dlight_attenuation0", _hs_type_real, 0, 0.0f }, /* (none: Halo PC keeps no value of its own) */
	{ "rasterizer_d3dlight_attenuation1", _hs_type_real, 0, 0.0f }, /* (none: Halo PC keeps no value of its own) */
	{ "rasterizer_d3dlight_attenuation2", _hs_type_real, 0, 0.0f }, /* (none: Halo PC keeps no value of its own) */
	{ "debug_objects_biped_messages", _hs_type_boolean, 0, 0.f }, /* (none: Halo PC keeps no value of its own) */
	{ "debug_objects_vehicle_messages", _hs_type_boolean, 0, 0.f }, /* (none: Halo PC keeps no value of its own) */
	{ "debug_objects_weapon_messages", _hs_type_boolean, 0, 0.f }, /* (none: Halo PC keeps no value of its own) */
	{ "debug_objects_projectile_messages", _hs_type_boolean, 0, 0.f }, /* (none: Halo PC keeps no value of its own) */
	{ "debug_objects_equipment_messages", _hs_type_boolean, 0, 0.f }, /* (none: Halo PC keeps no value of its own) */
	{ "leaf_to_leaf_latency", _hs_type_boolean, 0, 0.f },
	{ "net_bandwidth", _hs_type_long_integer, 0, 0.f },
	{ "network_connect_timeout", _hs_type_long_integer, 15000, 0.f },
	{ "net_graph_enabled", _hs_type_boolean, 0, 0.f },
	{ "net_graph_period", _hs_type_long_integer, 100, 0.f },
	{ "allow_client_side_weapon_projectiles", _hs_type_boolean, 1, 0.f },
	{ "weapon_incremental_rate", _hs_type_long_integer, 15, 0.f },
	{ "equipment_incremental_rate", _hs_type_long_integer, 15, 0.f },
	{ "biped_incremental_rate", _hs_type_long_integer, 7, 0.f },
	{ "vehicle_incremental_rate", _hs_type_long_integer, 4, 0.f },
	{ "projectile_incremental_rate", _hs_type_long_integer, 15, 0.f },
	{ "oddball_baseline_rate", _hs_type_long_integer, 210, 0.f },
	{ "local_player_update_rate", _hs_type_long_integer, 15, 0.f },
	{ "local_player_vehicle_update_rate", _hs_type_long_integer, 15, 0.f },
	{ "remote_player_action_update_rate", _hs_type_long_integer, 0, 0.f },
	{ "remote_player_action_baseline_update_rate", _hs_type_long_integer, 180, 0.f },
	{ "remote_player_position_update_rate", _hs_type_long_integer, 30, 0.f },
	{ "remote_player_position_baseline_update_rate", _hs_type_long_integer, 90, 0.f },
	{ "remote_player_vehicle_update_rate", _hs_type_long_integer, 15, 0.f },
	{ "remote_player_vehicle_baseline_update_rate", _hs_type_long_integer, 90, 0.f },
	{ "use_super_remote_players_action_update", _hs_type_boolean, 1, 0.f },
	{ "use_new_vehicle_update_scheme", _hs_type_boolean, 1, 0.f },
	{ "log_server_player_update_history", _hs_type_boolean, 0, 0.f },
	{ "client_log_destination", _hs_type_long_integer, 0, 0.f },
	{ "local_player_log_level", _hs_type_long_integer, 0, 0.f },
	{ "remote_player_log_level", _hs_type_long_integer, 0, 0.f },
	{ "speed_hack_detection", _hs_type_boolean, 1, 0.f },
	{ "speed_hack_log_level", _hs_type_long_integer, 0, 0.f },
	{ "sv_client_action_queue_limit", _hs_type_long_integer, 2, 0.f },
	{ "sv_client_action_queue_tick_limit", _hs_type_long_integer, 6, 0.f },
	{ "cl_remote_player_action_queue_limit", _hs_type_long_integer, 2, 0.f },
	{ "cl_remote_player_action_queue_tick_limit", _hs_type_long_integer, 6, 0.f },
	{ "transport_dumping", _hs_type_boolean, 0, 0.f },
};

/* the ones the loaded map's scripts name, in the order they name them, and
while its scripts load (opensauce_script_globals_collect), how many more
there is room for (NONE: none taken) */
static short halo_pc_script_globals_used[NUMBEROF(halo_pc_script_globals)];
static short halo_pc_script_globals_used_count = 0;
static short halo_pc_script_globals_room = NONE;

static boolean opensauce_script_functions_ready = FALSE;

/* OpenSauce's runtime values (runtime_integer_* and runtime_vector_*: its
GameStateRuntimeData.cpp), 64 of each, all 0 when a map starts. OpenSauce
keeps them in the game state, so a checkpoint's revert or a saved game's
load puts back the values saved with it: here they ride in the game
state's unused tail (game_state_port_cpu_region), past the 80 bytes the
lightmap and sky sets take (opensauce_bsp_sets.c), claimed only while an
OpenSauce map is loaded and given back as they were when it unloads, so no
other map's game state changes by a byte. A new game of the map (its start,
Restart Level, a revert with no checkpoint, a playlist's next game) starts
them at 0 again, as OpenSauce's InitializeForNewMap does */
enum
{
	OPENSAUCE_RUNTIME_VALUE_COUNT = 64,
	OPENSAUCE_RUNTIME_MARK = 0x6F737276, /* 'osrv' */
};

struct opensauce_runtime_values
{
	unsigned long mark;
	long integers[OPENSAUCE_RUNTIME_VALUE_COUNT];
	real vectors[OPENSAUCE_RUNTIME_VALUE_COUNT][3];
};

typedef char opensauce_runtime_values_fit[
	OPENSAUCE_GAME_STATE_BSP_SETS_OFFSET + OPENSAUCE_GAME_STATE_BSP_SETS_BYTES <=
		OPENSAUCE_GAME_STATE_RUNTIME_OFFSET ? 1 : -1];
/* (and they end before the scripts' nav points past the Xbox's 4 begin:
game_state_tail.h) */
typedef char opensauce_runtime_values_below_nav_points[
	OPENSAUCE_GAME_STATE_RUNTIME_OFFSET + sizeof(struct opensauce_runtime_values) <=
		GAME_STATE_TAIL_NAV_POINTS_OFFSET ? 1 : -1];

static struct
{
	struct opensauce_runtime_values *values;
	byte original[sizeof(struct opensauce_runtime_values)];
	/* (no room in the tail: kept here instead, not reverted) */
	struct opensauce_runtime_values fallback;
} opensauce_runtime;

/* vehicle_remapper_enabled's setting (OpenSauce's own, on by default; this
game has no remapper for it to turn on or off) */
static boolean opensauce_vehicle_remapper_enabled = TRUE;

/* post-processing's effect instances, as scripts set them */
static struct
{
	boolean active;
	real fade;
} opensauce_script_effect_instances[MAXIMUM_OPENSAUCE_EFFECT_INSTANCES];

/* ---------- private code */

static void opensauce_script_log_once(
	struct opensauce_script_function *function,
	char const *what)
{
	if (function->logged)
		return;
	function->logged = TRUE;
	error(_error_silent, "OpenSauce scripts: %s %s", function->definition.name, what);
}

static real opensauce_real_argument(
	long argument)
{
	real value;

	memcpy(&value, &argument, sizeof(value));
	return value;
}

static long opensauce_real_result(
	real value)
{
	long bits;

	memcpy(&bits, &value, sizeof(bits));
	return bits;
}

static char const *opensauce_string_argument(
	long argument)
{
	char const *string = argument ? (char const *)xbox_pointer((unsigned long)argument) : NULL;

	return string ? string : "";
}

/* whether a real a script sets is a number (not NaN or infinite: no field
takes one) */
static boolean opensauce_real_settable(
	long argument)
{
	real value = opensauce_real_argument(argument);

	return value == value && value > -1.0e30f && value < 1.0e30f;
}

/* whether the scripts may set a field (networked: one OpenSauce lets a
network game change). Host-authoritative: in network co-op only the host
runs a map's scripts (game.c) and its sync carries the results to clients
(network_coop.c, network_objects.c), so the host sets any field, as a local
game does; another network game's host only those OpenSauce lets it (its
IsLocal rule); a client never (its scripts don't run, and nothing here may
make its simulation differ from the host's) */
static boolean opensauce_script_may_set(
	boolean networked)
{
	if (game_connection() == _game_connection_local)
		return TRUE;
	if (network_game_distributed_client())
		return FALSE;
	return network_coop_active() || networked;
}

/* a vector's element from its name's first letter (x, y, z), as OpenSauce's
VectorFieldNameToIndex */
static short opensauce_vector_element(
	char const *name)
{
	switch (name[0])
	{
	case 'y': case 'j': return 1;
	case 'z': case 'k': return 2;
	}
	return 0;
}

/* an object's vector by OpenSauce's name (its ObjectDataGetVectorByName:
object_data_set_vector and _save_vector, and object_data_get_real's
elements), NULL if it has none of that name. Networked: whether a network
game may set it; readonly: whether OpenSauce lets a script set it at all */
static real_vector3d *opensauce_object_vector(
	struct object_datum *object,
	char const *name,
	boolean *networked,
	boolean *readonly)
{
	real_vector3d *vector = NULL;

	*networked = TRUE;
	*readonly = FALSE;
	if (!strcmp(name, "position"))
		vector = (real_vector3d *)&object->object.position;
	else if (!strcmp(name, "transitional_velocity"))
		vector = &object->object.translational_velocity;
	else if (!strcmp(name, "forward"))
		vector = &object->object.forward;
	else if (!strcmp(name, "up"))
		vector = &object->object.up;
	else if (!strcmp(name, "angular_velocity"))
		vector = &object->object.angular_velocity;
	else if (!strcmp(name, "center"))
	{
		*networked = FALSE;
		*readonly = TRUE;
		vector = (real_vector3d *)&object->object.bounding_sphere_center;
	}
	else if (TEST_FLAG(_object_mask_unit, object->object.type))
	{
		struct unit_datum *unit = (struct unit_datum *)object;

		if (!strcmp(name, "desired_facing"))
			vector = &unit->unit.desired_facing_vector;
		else if (!strcmp(name, "desired_aiming"))
			vector = &unit->unit.desired_aiming_vector;
		else if (!strcmp(name, "aiming"))
			vector = &unit->unit.aiming_vector;
		else if (!strcmp(name, "aiming_velocity"))
			vector = &unit->unit.aiming_velocity;
		/* (Halo PC's looking angles sit where the Xbox's desired looking
		vector does: unit_structures.hpp's offsets) */
		else if (!strcmp(name, "looking_angles"))
			vector = &unit->unit.desired_looking_vector;
		else if (!strcmp(name, "looking"))
			vector = &unit->unit.looking_vector;
		else if (!strcmp(name, "looking_velocity"))
			vector = &unit->unit.looking_velocity;
		*networked = !strcmp(name, "desired_facing");
	}
	return vector;
}

/* an object's real by OpenSauce's name (object_data_get_real and _set_real):
NULL if it has none of that name. Networked: whether a network game may set
it */
static real *opensauce_object_real(
	long object_index,
	char const *name,
	char const *subname,
	boolean *networked,
	boolean *readonly)
{
	struct object_datum *object = object_try_and_get(object_index);
	real_vector3d *vector;

	*networked = FALSE;
	/* (OpenSauce's read-only ones: the function outputs, radius, scale and
	center, ObjectFieldDefinitions.inl) */
	*readonly = !strcmp(name, "function_out") || !strcmp(name, "radius") || !strcmp(name, "scale") ||
		!strcmp(name, "center");
	if (!object)
		return NULL;
	if (!strcmp(name, "function_out"))
	{
		short function_index = subname[0] >= 'a' && subname[0] <= 'd' ? (short)(subname[0] - 'a') : NONE;

		if (function_index == NONE || !TEST_FLAG(object->object.functions_active_flags, function_index))
			return NULL;
		return &object->object.outgoing_function_values[function_index];
	}
	if (!strcmp(name, "radius"))
		return &object->object.bounding_sphere_radius;
	if (!strcmp(name, "scale"))
		return &object->object.scale;
	/* (OpenSauce keeps the vitality names for old scripts, and answers them
	with the health and the shield's maximum, as here) */
	if (!strcmp(name, "maximum_vitality") || !strcmp(name, "maximum_health"))
		return &object->object.maximum_body_vitality;
	if (!strcmp(name, "current_vitality") || !strcmp(name, "maximum_shield"))
		return &object->object.maximum_shield_vitality;
	if (!strcmp(name, "current_health"))
		return &object->object.body_vitality;
	if (!strcmp(name, "current_shield"))
		return &object->object.shield_vitality;
	{
		boolean vector_readonly;

		vector = opensauce_object_vector(object, name, networked, &vector_readonly);
	}
	if (!vector)
		return NULL;
	return &((real *)vector)[opensauce_vector_element(subname)];
}

/* a unit's real by OpenSauce's name (unit_data_get_real and _set_real) */
static real *opensauce_unit_real(
	struct unit_datum *unit,
	char const *name)
{
	if (!strcmp(name, "driver_power"))
		return &unit->unit.seat_power[0];
	if (!strcmp(name, "gunner_power"))
		return &unit->unit.seat_power[1];
	if (!strcmp(name, "integrated_light_power"))
		return &unit->unit.integrated_light_power;
	/* (Halo PC's names for the Xbox's fields in the same places:
	unit_structures.hpp's offsets) */
	if (!strcmp(name, "integrated_light_toggle_power"))
		return &unit->unit.integrated_light_battery;
	if (!strcmp(name, "integrated_night_vision_toggle_power"))
		return &unit->unit.integrated_night_vision_power;
	if (!strcmp(name, "camo_power"))
		return &unit->unit.active_camouflage;
	if (!strcmp(name, "full_spectrum_vision_power"))
		return &unit->unit.active_camouflage_super_amount;
	return NULL;
}

/* a unit's integer by OpenSauce's name: its value into *value, FALSE if it
has none of that name; with set, *value written to it if it may be */
static boolean opensauce_unit_integer(
	struct opensauce_script_function *function,
	struct unit_datum *unit,
	char const *name,
	long *value,
	boolean set)
{
	char *byte_field = NULL;
	short *short_field = NULL;
	boolean writable = FALSE, networked = FALSE;

	if (!strcmp(name, "total_grenade_count[frag]"))
		byte_field = &unit->unit.grenade_counts[0], writable = networked = TRUE;
	else if (!strcmp(name, "total_grenade_count[plasma]"))
		byte_field = &unit->unit.grenade_counts[1], writable = networked = TRUE;
	else if (!strcmp(name, "total_grenade_count[custom2]") || !strcmp(name, "total_grenade_count[custom3]"))
	{
		/* (OpenSauce's third and fourth grenades: a biped's, where the map's
		globals list them, mcc_grenades.c; none elsewhere) */
		if (opensauce_map_four_grenades() && unit->object.type == _object_type_biped)
			byte_field = &((struct biped_datum *)unit)->biped.opensauce_grenade_counts[name[26] == '2' ? 0 : 1],
				writable = networked = TRUE;
		else
		{
			opensauce_script_log_once(function, "names a third or fourth grenade type the map's globals don't list: 0, "
				"and set to nothing");
			*value = 0;
			return TRUE;
		}
	}
	else if (!strcmp(name, "current_grenade_index"))
		byte_field = &unit->unit.current_grenade_index;
	else if (!strcmp(name, "zoom_level"))
		byte_field = &unit->unit.current_zoom_level;
	else if (!strcmp(name, "desired_zoom_level"))
		byte_field = &unit->unit.desired_zoom_level, writable = TRUE;
	else if (!strcmp(name, "vehicle_seat_index"))
		short_field = &unit->unit.parent_seat_index;
	/* (read-only, as OpenSauce has it: ObjectFieldDefinitions.inl) */
	else if (!strcmp(name, "current_weapon_index"))
		short_field = &unit->unit.current_weapon_index;
	else if (!strcmp(name, "feign_death_timer"))
		short_field = &unit->unit.feign_death_timer;
	else if (!strcmp(name, "killing_spree_count"))
		short_field = &unit->unit.killing_spree_count;
	else
		return FALSE;
	if (set)
	{
		/* (a weapon index past the unit's weapons refused: the game indexes
		its weapons by it, units.c's unit_get_weapon) */
		if (short_field == &unit->unit.current_weapon_index &&
			(*value < 0 || *value >= MAXIMUM_WEAPONS_PER_UNIT))
		{
			writable = FALSE;
		}
		if (writable && opensauce_script_may_set(networked))
		{
			if (byte_field)
				*byte_field = (char)*value;
			else
				*short_field = (short)*value;
		}
		return TRUE;
	}
	/* (bytes and shorts read unsigned, as OpenSauce reads them:
	UpdateTypeHolderFromPtrToData; a unit on foot has seat 65535, not -1,
	and SPV3's scripts test for that) */
	*value = byte_field ? (long)(unsigned char)*byte_field : (long)(unsigned short)*short_field;
	return TRUE;
}

/* the player in the players' list at list_index (network_player's): its
index (NONE for none), and it (NULL) */
static long opensauce_player_index_at(
	short list_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (list_index < 0 || !player_data)
		return NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		if (player->network_player_data.player_list_index == list_index)
			return iterator.datum_index;
	}
	return NONE;
}

static struct player_datum *opensauce_player_at(
	short list_index)
{
	long player_index = opensauce_player_index_at(list_index);

	return player_index != NONE ? datum_get(player_data, player_index) : NULL;
}

#ifndef HALO_SERVER
/* play_bink_movie: the named movie played over the game, as OpenSauce plays
it (Halo PC's bink_playback_start, in a local game only), and the script goes
on. Only the file's own name is used, and it must be a .bik: the pack's
movie first (its bink folder, maps_spv3\bink\attract.bik), else the game's
(d:\bink\attract.bik), else it is skipped with one line (halo_map_packs.h,
docs/maps.md). A button press stops it; the menus or the level stay where
they were when it ends. */
boolean main_menu_is_active(void);
int config_boolean(char const *name);

static void opensauce_play_bink_movie(
	struct opensauce_script_function *function,
	char const *name)
{
	char movie[96], path[256];
	char const *file = name ? name : "";
	char const *cursor;
	size_t length;

	for (cursor = file; *cursor; cursor++)
	{
		if (*cursor == '\\' || *cursor == '/')
			file = cursor + 1;
	}
	length = strlen(file);
	if (length < 5 || length > 64 || _stricmp(file + length - 4, ".bik") || strchr(file, ':'))
	{
		opensauce_script_log_once(function, "was given a name that isn't a movie's file: not played");
		return;
	}
	/* (OpenSauce's: a network client's own game plays none) */
	if (game_connection() != _game_connection_local || bink_playback_in_progress())
		return;
	/* (the menus' movie is the mod's intro, SPV3's attract.bik: the setting
	that skips the game's intro skips it too) */
	if (main_menu_is_active() && config_boolean("display.skip_intro"))
		return;
	snprintf(movie, sizeof(movie), "d:\\bink\\%s", file);
	if (!map_pack_menus_movie_path(movie, path, sizeof(path)))
		snprintf(path, sizeof(path), "%s", movie);
	bink_playback_start(path, FLAG(_bink_playback_button_click_stops_movie_bit) |
		FLAG(_bink_playback_prevent_events_to_ui_bit) | FLAG(_bink_playback_dont_render_ui_bit));
	error(_error_silent, "OpenSauce scripts: play_bink_movie '%s': %s", file,
		bink_playback_active() ? path : "not played");
}
#endif

/* the functions made real: TRUE once the call's value is returned */
static boolean opensauce_script_data(
	struct opensauce_script_function *function,
	long *arguments,
	long *value)
{
	char const *name = function->definition.name;

	if (!strcmp(name, "objects_distance_to_object"))
	{
		real minimum = -1.f;

		if (arguments[1] != NONE && object_try_and_get(arguments[1]))
		{
			real_point3d destination, origin;
			long reference, object_index;

			object_get_origin(arguments[1], &destination);
			for (object_index = object_list_get_first(arguments[0], &reference); object_index != NONE;
				object_index = object_list_get_next(arguments[0], &reference))
			{
				real distance;

				/* (a listed object deleted since is passed over: #1861) */
				if (!object_try_and_get(object_index))
					continue;
				distance = distance3d(object_get_origin(object_index, &origin), &destination);
				if (minimum < 0.f || distance < minimum)
					minimum = distance;
			}
		}
		*value = opensauce_real_result(minimum);
	}
	else if (!strcmp(name, "object_data_get_real") || !strcmp(name, "object_data_set_real"))
	{
		boolean networked, readonly;
		real *field = arguments[0] != NONE ? opensauce_object_real(arguments[0], opensauce_string_argument(arguments[1]),
			opensauce_string_argument(arguments[2]), &networked, &readonly) : NULL;

		if (name[12] == 'g')
			*value = opensauce_real_result(field ? *field : -1.f);
		else if (field && !readonly && opensauce_real_settable(arguments[3]) && opensauce_script_may_set(networked))
			*field = opensauce_real_argument(arguments[3]);
	}
	else if (!strcmp(name, "weapon_data_get_real") || !strcmp(name, "weapon_data_set_real"))
	{
		struct weapon_datum *weapon = arguments[0] != NONE ?
			object_try_and_get_and_verify_type(arguments[0], _object_mask_weapon) : NULL;
		char const *data_name = opensauce_string_argument(arguments[1]);
		real *field = NULL;

		/* (OpenSauce's own three, its g_weapon_real_fields, and no more: a
		name it doesn't know, such as "illumination", which some maps'
		scripts ask for, gets -1 and sets nothing, as it does there. #2134) */
		if (weapon)
		{
			if (!strcmp(data_name, "heat"))
				field = &weapon->weapon.heat;
			else if (!strcmp(data_name, "age"))
				field = &weapon->weapon.age;
			else if (!strcmp(data_name, "light_power"))
				field = &weapon->weapon.integrated_light_power;
		}
		if (name[12] == 'g')
			*value = opensauce_real_result(field ? *field : -1.f);
		else if (field && opensauce_real_settable(arguments[2]) && opensauce_script_may_set(FALSE))
			*field = opensauce_real_argument(arguments[2]);
	}
	else if (!strcmp(name, "weapon_data_trigger_set_real"))
	{
		struct weapon_datum *weapon = arguments[0] != NONE ?
			object_try_and_get_and_verify_type(arguments[0], _object_mask_weapon) : NULL;

		if (weapon && opensauce_script_may_set(FALSE))
		{
			struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
			char const *data_name = opensauce_string_argument(arguments[2]);
			char const *subname = opensauce_string_argument(arguments[3]);

			if (arguments[1] >= 0 && arguments[1] < definition->weapon.triggers.count)
			{
				struct weapon_trigger_definition *trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers,
					arguments[1], struct weapon_trigger_definition);
				real *field = NULL;

				if (!strcmp(data_name, "spew_time"))
					field = &trigger->spew_time;
				else if (!strcmp(data_name, "rounds_per_second") && !strcmp(subname, "lower"))
					field = &trigger->initial_rate_of_fire;
				else if (!strcmp(data_name, "rounds_per_second") && !strcmp(subname, "upper"))
					field = &trigger->final_rate_of_fire;
				if (field && opensauce_real_settable(arguments[4]))
					*field = opensauce_real_argument(arguments[4]);
			}
		}
	}
	else if (!strncmp(name, "unit_data_", 10))
	{
		struct unit_datum *unit = arguments[0] != NONE ?
			object_try_and_get_and_verify_type(arguments[0], _object_mask_unit) : NULL;
		char const *data_name = opensauce_string_argument(arguments[1]);

		if (!strcmp(name, "unit_data_get_object"))
		{
			*value = NONE;
			if (unit && !strncmp(data_name, "weapon", 6))
			{
				char last = data_name[0] ? data_name[strlen(data_name) - 1] : 0;
				short weapon_index = last >= '0' && last <= '9' ? (short)(last - '0') : 0;

				if (weapon_index < MAXIMUM_WEAPONS_PER_UNIT)
					*value = unit->unit.weapon_object_indices[weapon_index];
			}
			else if (unit && !strcmp(data_name, "equipment"))
				*value = unit->unit.equipment_object_index;
			else if (unit && !strcmp(data_name, "throwing_grenade_projectile"))
				*value = unit->unit.grenade_object_index;
		}
		else if (!strcmp(name, "unit_data_get_integer") || !strcmp(name, "unit_data_set_integer"))
		{
			long integer = name[10] == 's' ? arguments[2] : 0;

			if (!unit || !opensauce_unit_integer(function, unit, data_name, &integer, name[10] == 's'))
				integer = NONE;
			if (name[10] == 'g')
				*value = integer;
		}
		else
		{
			real *field = unit ? opensauce_unit_real(unit, data_name) : NULL;

			if (name[10] == 'g')
				*value = opensauce_real_result(field ? *field : -1.f);
			else if (field && opensauce_real_settable(arguments[2]) && opensauce_script_may_set(FALSE))
				*field = opensauce_real_argument(arguments[2]);
		}
	}
	else if (!strcmp(name, "player_data_set_real"))
	{
		struct player_datum *player = opensauce_player_at((short)arguments[0]);

		if (player && !strcmp(opensauce_string_argument(arguments[1]), "speed") &&
			opensauce_real_settable(arguments[2]) && opensauce_script_may_set(FALSE))
			player->speed_multiplier = opensauce_real_argument(arguments[2]);
	}
	else if (!strcmp(name, "abs_real"))
		*value = opensauce_real_result((real)fabs(opensauce_real_argument(arguments[0])));
	else if (!strcmp(name, "bit_test"))
		*value = (short)arguments[1] >= 0 && (short)arguments[1] < 32 ?
			(arguments[0] & (1L << (short)arguments[1])) != 0 : FALSE;
	else if (!strcmp(name, "bit_toggle"))
	{
		short bit = (short)arguments[1];

		*value = arguments[0];
		if (bit >= 0 && bit < 32)
			*value = (arguments[2] & 0xFF) ? (arguments[0] | (1L << bit)) : (arguments[0] & ~(1L << bit));
	}
#ifndef HALO_SERVER
	else if (!strcmp(name, "display_scripted_ui_widget"))
	{
		/* the widget the map lists under that name opened, as OpenSauce
		opens it: on its own, over whatever was open (TRUE if it was) */
		char const *widget_name = opensauce_string_argument(arguments[0]);
		long tag_index = opensauce_map_scripted_widget(widget_name);

		*value = FALSE;
		if (tag_index != NONE)
		{
			*value = ui_widget_load_by_name_or_tag(NULL, tag_index, NULL, NONE, NONE, NONE, NONE) != NULL;
			error(_error_silent, "OpenSauce scripts: scripted widget '%s' %s", widget_name,
				*value ? "shown" : "could not be made");
		}
		else
			error(_error_silent, "OpenSauce scripts: scripted widget '%s' isn't in the map's lists", widget_name);
	}
	else if (!strcmp(name, "play_bink_movie"))
		opensauce_play_bink_movie(function, opensauce_string_argument(arguments[0]));
#endif
#ifdef OPENSAUCE_BSP_SETS
	/* (what the map draws: each machine's that runs the map's scripts) */
	else if (!strcmp(name, "structure_bsp_set_lightmap_set"))
		*value = opensauce_bsp_sets_set_lightmap_set((short)arguments[0], opensauce_string_argument(arguments[1]));
	else if (!strcmp(name, "structure_bsp_set_sky_set"))
		*value = opensauce_bsp_sets_set_sky_set((short)arguments[0], opensauce_string_argument(arguments[1]));
#endif
#ifdef OPENSAUCE_TRANSFORMS
	/* (host-authoritative: a client has no transforms of its own,
	opensauce_transforms.c, and its scripts don't run) */
	else if (!strcmp(name, "ai_transform_actor"))
	{
		*value = opensauce_transforms_transform_actor(arguments[0], opensauce_string_argument(arguments[1]),
			opensauce_string_argument(arguments[2]));
	}
	else if (!strcmp(name, "ai_transform_actors"))
	{
		*value = opensauce_transforms_transform_actors(arguments[0], NONE, opensauce_string_argument(arguments[1]),
			opensauce_string_argument(arguments[2]));
	}
	else if (!strcmp(name, "ai_transform_actors_by_type"))
	{
		*value = arguments[1] != NONE && opensauce_transforms_transform_actors(arguments[0], arguments[1],
			opensauce_string_argument(arguments[2]), opensauce_string_argument(arguments[3]));
	}
	else if (!strcmp(name, "ai_actor_is_transforming"))
		*value = opensauce_transforms_actor_is_transforming(arguments[0]);
#endif
	else if (!strcmp(name, "physics_set_gravity"))
	{
		real scale = opensauce_real_argument(arguments[0]);

		/* (a scale the physics can't take, NaN, negative or huge, refused
		and said: OpenSauce takes any) */
		if (!opensauce_real_settable(arguments[0]) || scale < 0.f || scale > OPENSAUCE_MAXIMUM_GRAVITY_SCALE)
			opensauce_script_log_once(function, "was given a gravity scale it can't take (not 0 to 10): ignored");
		else if (opensauce_script_may_set(FALSE))
			opensauce_map_set_gravity_scale(scale);
	}
	else
		return FALSE;
	return TRUE;
}

/* ---------- the rest of OpenSauce's (opensauce_script_more): its
evaluators ported (ScriptLibrary.MiscScriptingFunctions.inl,
Players.Scripting.inl, GameStateRuntimeData.cpp, Objects.Scripting.inl,
GameState.Scripting.inl, PostProcessingScripting.cpp) */

/* a runtime integer or vector, NULL past the 64 (or before the map's are
claimed), as OpenSauce's OperationValidate */
static long *opensauce_runtime_integer(
	short index)
{
	struct opensauce_runtime_values *values = opensauce_runtime.values;

	return values && index >= 0 && index < OPENSAUCE_RUNTIME_VALUE_COUNT ? &values->integers[index] : NULL;
}

static real *opensauce_runtime_vector(
	short index)
{
	struct opensauce_runtime_values *values = opensauce_runtime.values;

	return values && index >= 0 && index < OPENSAUCE_RUNTIME_VALUE_COUNT ? values->vectors[index] : NULL;
}

/* (the integers wrap, as the 32-bit arithmetic OpenSauce's are does) */
static long opensauce_wrap_add(long a, long b) { return (long)((unsigned long)a + (unsigned long)b); }
static long opensauce_wrap_subtract(long a, long b) { return (long)((unsigned long)a - (unsigned long)b); }
static long opensauce_wrap_multiply(long a, long b) { return (long)((unsigned long)a * (unsigned long)b); }

/* a division as OpenSauce's (none by 0, and the one quotient that overflows
wrapped rather than trapping) */
static long opensauce_divide(
	long a,
	long b)
{
	if (b == -1)
		return opensauce_wrap_subtract(0, a);
	return a / b;
}

/* runtime_integer_operation: OpenSauce's IntegerDoOperation, its result
(NONE for an operation it doesn't know, or a division by 0, or a shift by
less than 0 or 32 or more) */
static long opensauce_runtime_integer_operation(
	short index,
	char const *operation,
	long operand)
{
	long *value = opensauce_runtime_integer(index);
	boolean shift = operand >= 0 && operand < 32;

	if (!value)
		return NONE;
	/* (those that change the value) */
	if (!strcmp(operation, "="))
		return *value = operand;
	if (!strcmp(operation, "+="))
		return *value = opensauce_wrap_add(*value, operand);
	if (!strcmp(operation, "-="))
		return *value = opensauce_wrap_subtract(*value, operand);
	if (!strcmp(operation, "*="))
		return *value = opensauce_wrap_multiply(*value, operand);
	if (!strcmp(operation, "/=") && operand != 0)
		return *value = opensauce_divide(*value, operand);
	if (!strcmp(operation, "++"))
	{
		long before = *value;

		*value = opensauce_wrap_add(before, 1);
		return before;
	}
	if (!strcmp(operation, "--"))
	{
		long before = *value;

		*value = opensauce_wrap_subtract(before, 1);
		return before;
	}
	if (!strcmp(operation, "&="))
		return *value &= operand;
	if (!strcmp(operation, "|="))
		return *value |= operand;
	if (!strcmp(operation, "^="))
		return *value ^= operand;
	if (!strcmp(operation, "<<=") && shift)
		return *value = (long)((unsigned long)*value << operand);
	if (!strcmp(operation, ">>=") && shift)
		return *value = *value >> operand;
	/* (those that don't) */
	if (!strcmp(operation, "+"))
		return opensauce_wrap_add(*value, operand);
	if (!strcmp(operation, "-"))
		return opensauce_wrap_subtract(*value, operand);
	if (!strcmp(operation, "*"))
		return opensauce_wrap_multiply(*value, operand);
	if (!strcmp(operation, "/") && operand != 0)
		return opensauce_divide(*value, operand);
	if (!strcmp(operation, "&"))
		return *value & operand;
	if (!strcmp(operation, "|"))
		return *value | operand;
	if (!strcmp(operation, "^"))
		return *value ^ operand;
	if (!strcmp(operation, "<<") && shift)
		return (long)((unsigned long)*value << operand);
	if (!strcmp(operation, ">>") && shift)
		return *value >> operand;
	return NONE;
}

/* runtime_vector_set_element: OpenSauce's VectorSetElement */
static boolean opensauce_runtime_vector_set_element(
	short index,
	short element,
	char const *operation,
	real operand)
{
	real *vector = opensauce_runtime_vector(index);
	real *value;

	if (!vector || element < 0 || element > 2)
		return FALSE;
	value = &vector[element];
	if (!strcmp(operation, "="))
		*value = operand;
	else if (!strcmp(operation, "+="))
		*value += operand;
	else if (!strcmp(operation, "-="))
		*value -= operand;
	else if (!strcmp(operation, "*="))
		*value *= operand;
	else if (!strcmp(operation, "/=") && operand != 0.0f)
		*value /= operand;
	else
		return FALSE;
	return TRUE;
}

/* runtime_vector_set: OpenSauce's VectorSet (a division by 0 is by 1) */
static boolean opensauce_runtime_vector_set(
	short index,
	char const *operation,
	real const operands[3])
{
	real *vector = opensauce_runtime_vector(index);
	short element;

	if (!vector)
		return FALSE;
	if (strcmp(operation, "=") && strcmp(operation, "+=") && strcmp(operation, "-=") && strcmp(operation, "*=") &&
		strcmp(operation, "/="))
	{
		return FALSE;
	}
	for (element = 0; element < 3; element++)
	{
		real operand = operands[element];

		switch (operation[0])
		{
		case '=': vector[element] = operand; break;
		case '+': vector[element] += operand; break;
		case '-': vector[element] -= operand; break;
		case '*': vector[element] *= operand; break;
		case '/': vector[element] /= operand != 0.0f ? operand : 1.0f; break;
		}
	}
	return TRUE;
}

/* runtime_vector_operation: OpenSauce's VectorDoOperation. The dot
product and the magnitude go into the other vector's first element */
static boolean opensauce_runtime_vector_operation(
	short index,
	char const *operation,
	short other_index)
{
	real *vector = opensauce_runtime_vector(index);
	real *other = opensauce_runtime_vector(other_index);
	real result[3];

	if (!vector)
		return FALSE;
	if (!strcmp(operation, "normalize"))
	{
		real magnitude = (real)sqrt(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);

		/* (a zero vector is left as it is: OpenSauce's Normalize divides by
		its magnitude, 0, and leaves NaNs; kept apart here on purpose, as a
		NaN would spread into whatever object takes the vector) */
		if (magnitude > 0.0f)
		{
			vector[0] /= magnitude;
			vector[1] /= magnitude;
			vector[2] /= magnitude;
		}
		return TRUE;
	}
	if (!strcmp(operation, "inverse") || !strcmp(operation, "conjugate"))
	{
		vector[0] = -vector[0];
		vector[1] = -vector[1];
		vector[2] = -vector[2];
		return TRUE;
	}
	/* (the rest take the other vector) */
	if (!other)
		return FALSE;
	if (!strcmp(operation, "+="))
	{
		vector[0] += other[0], vector[1] += other[1], vector[2] += other[2];
		return TRUE;
	}
	if (!strcmp(operation, "-="))
	{
		vector[0] -= other[0], vector[1] -= other[1], vector[2] -= other[2];
		return TRUE;
	}
	if (!strcmp(operation, "*=") || !strcmp(operation, "scalar_mul"))
	{
		real scale = other[0];

		vector[0] *= scale, vector[1] *= scale, vector[2] *= scale;
		return TRUE;
	}
	if (!strcmp(operation, "/=") || !strcmp(operation, "scalar_div"))
	{
		real scale = other[0];

		if (scale == 0.0f)
			return FALSE;
		vector[0] /= scale, vector[1] /= scale, vector[2] /= scale;
		return TRUE;
	}
	if (!strcmp(operation, "cross_product"))
	{
		result[0] = vector[1] * other[2] - vector[2] * other[1];
		result[1] = vector[2] * other[0] - vector[0] * other[2];
		result[2] = vector[0] * other[1] - vector[1] * other[0];
		memcpy(vector, result, sizeof(result));
		return TRUE;
	}
	if (!strcmp(operation, "dot_product"))
	{
		other[0] = vector[0] * other[0] + vector[1] * other[1] + vector[2] * other[2];
		return TRUE;
	}
	if (!strcmp(operation, "magnitude"))
	{
		other[0] = (real)sqrt(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
		return TRUE;
	}
	return FALSE;
}

/* runtime_vector_to_string's text, "x y z" as OpenSauce prints it ("" for
none), in the game's memory, as a script's strings are */
static long opensauce_runtime_vector_string(
	short index)
{
	static char *text = NULL;
	real const *vector = opensauce_runtime_vector(index);

	if (!text)
		text = malloc(128);
	if (!text)
		return 0;
	text[0] = 0;
	if (vector)
		snprintf(text, 128, "%f %f %f", (double)vector[0], (double)vector[1], (double)vector[2]);
	return (long)xbox_address(text);
}

/* hex_string_to_long: the hexadecimal number the text starts with (after
spaces, and an 0x), as sscanf's %x reads it, 0 if none */
static long opensauce_hex_string(
	char const *text)
{
	unsigned long value = 0;

	while (*text == ' ' || *text == '\t')
		text++;
	if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
		text += 2;
	for (;; text++)
	{
		char digit = *text;

		if (digit >= '0' && digit <= '9')
			value = (value << 4) | (unsigned long)(digit - '0');
		else if (digit >= 'a' && digit <= 'f')
			value = (value << 4) | (unsigned long)(digit - 'a' + 10);
		else if (digit >= 'A' && digit <= 'F')
			value = (value << 4) | (unsigned long)(digit - 'A' + 10);
		else
			break;
	}
	return (long)value;
}

/* whether the game being played is a team game (OpenSauce reads its
global variant's teams flag, whatever the game) */
static boolean opensauce_team_game(
	void)
{
	return game_engine_get_variant()->universal_variant.teams;
}

/* a player's unit is in a trigger volume (none: not) */
static boolean opensauce_player_in_volume(
	struct player_datum const *player,
	short trigger_volume)
{
	return player->unit_index != NONE && object_try_and_get(player->unit_index) &&
		scenario_trigger_volume_test_object(trigger_volume, player->unit_index);
}

/* a player's integer by OpenSauce's name (its
scripting_player_data_get_integer_by_name), NONE for none. Halo PC's kills
this lifetime, spree count and last kill time are the Xbox's kills in a
row, multiple kills and last kill time, at the same place in the player's
statistics; its ping, the host's measure of the player's machine (0 here
for the host's own players and in a game alone) */
static long opensauce_player_integer(
	struct player_datum const *player,
	long player_index,
	char const *name,
	boolean team)
{
	if (!strcmp(name, "kills_this_lifetime"))
		return player->statistics.kills_in_a_row;
	if (!strcmp(name, "friendly_fire_kills"))
		return player->statistics.friendly_fire_kills;
	if (!strcmp(name, "deaths"))
		return player->statistics.deaths;
	if (!strcmp(name, "suicides"))
		return player->statistics.suicides;
	if (team)
		return NONE;
	if (!strcmp(name, "team_index"))
		return player->team_index;
	if (!strcmp(name, "current_spree_count"))
		return player->statistics.multiple_kills;
	if (!strcmp(name, "last_kill_time"))
		return player->statistics.last_kill_time;
	if (!strcmp(name, "ping"))
	{
		long ping = distributed_player_ping((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index));

		return ping > 0 ? ping : 0;
	}
	return NONE;
}

/* a player's object by OpenSauce's name (its
scripting_player_data_get_object_by_name; only while it has a unit). Halo
PC's target_player is the player's slayer target, the Xbox's
multiplayer_special in a slayer game (another game type keeps something else
there: none); its answer is that player's unit */
static long opensauce_player_object(
	struct player_datum const *player,
	char const *name)
{
	if (player->unit_index == NONE)
		return NONE;
	if (!strcmp(name, "nearest_object"))
		return player->action_object_index;
	if (!strcmp(name, "slave_unit"))
		return player->unit_index;
	if (!strcmp(name, "last_slave_unit"))
		return player->dead_unit_index;
	if (!strcmp(name, "target_player"))
	{
		struct player_datum *target;

		if (!game_engine_running() || game_engine_get_variant()->game_engine_index != game_engine_slayer ||
			player->multiplayer_special == NONE)
		{
			return NONE;
		}
		target = datum_try_and_get(player_data, player->multiplayer_special);
		return target ? target->unit_index : NONE;
	}
	return NONE;
}

/* a weapon's magazine's integer by OpenSauce's names (its
WeaponDataFieldMagazineGetInteger): Halo PC's magazine fields are the
Xbox's, in the same order. Readonly: its state */
static short *opensauce_magazine_integer(
	struct weapon_datum *weapon,
	long magazine_index,
	char const *name,
	char const *subname,
	boolean *readonly)
{
	struct weapon_magazine *magazine;

	*readonly = FALSE;
	if (magazine_index < 0 || magazine_index >= (long)NUMBEROF(weapon->weapon.magazines))
		return NULL;
	magazine = &weapon->weapon.magazines[magazine_index];
	if (!strcmp(name, "state"))
	{
		*readonly = TRUE;
		return &magazine->state;
	}
	if (!strcmp(name, "reload"))
	{
		if (!strcmp(subname, "time_remaining"))
			return &magazine->state_timer;
		if (!strcmp(subname, "time"))
			return &magazine->original_time;
	}
	else if (!strcmp(name, "rounds"))
	{
		if (!strcmp(subname, "unloaded"))
			return &magazine->rounds_total;
		if (!strcmp(subname, "loaded"))
			return &magazine->rounds_loaded;
		if (!strcmp(subname, "left_to_recharge"))
			return &magazine->rounds_fractional_recharged;
	}
	return NULL;
}

/* the functions ported: TRUE once the call's value is returned */
static boolean opensauce_script_more(
	struct opensauce_script_function *function,
	long *arguments,
	long *value)
{
	char const *name = function->definition.name;

	/* (multiplayer) */
	if (!strcmp(name, "machine_is_host"))
		*value = game_connection() == _game_connection_network_server;
	else if (!strcmp(name, "machine_is_dedi"))
	{
		/* (the dedicated server: port/common/server/host/dedicated.c, in the builds with
		the game list, as every server build is) */
#ifdef HALO_GAME_BROWSER
		boolean dedicated_server_active(void);

		*value = game_connection() == _game_connection_network_server && dedicated_server_active();
#else
		*value = FALSE;
#endif
	}
	else if (!strcmp(name, "volume_test_player_team") || !strcmp(name, "volume_test_player_team_all"))
	{
		boolean all = name[23] == '_';
		short team = (short)arguments[1];
		struct data_iterator iterator;
		struct player_datum *player;

		*value = FALSE;
		if (team >= 0 && opensauce_team_game() && player_data)
		{
			*value = all;
			data_iterator_new(&iterator, player_data);
			while ((player = data_iterator_next(&iterator)) != NULL)
			{
				if (player->team_index != team)
					continue;
				if (opensauce_player_in_volume(player, (short)arguments[0]) != all)
				{
					*value = !all;
					break;
				}
			}
		}
	}
	else if (!strcmp(name, "player_team_teleport"))
	{
		short team = (short)arguments[0], flag_index = (short)arguments[1];
		struct scenario *scenario = global_scenario_get();
		struct data_iterator iterator;
		struct player_datum *player;

		/* (host-authoritative: the host's teleport is synced as any is) */
		if (team >= 0 && opensauce_team_game() && player_data && scenario && flag_index >= 0 &&
			flag_index < scenario->cutscene_flags.count && opensauce_script_may_set(TRUE))
		{
			struct scenario_cutscene_flag *flag = TAG_BLOCK_GET_ELEMENT(&scenario->cutscene_flags, flag_index,
				struct scenario_cutscene_flag);

			data_iterator_new(&iterator, player_data);
			while ((player = data_iterator_next(&iterator)) != NULL)
			{
				if (player->team_index == team && player->unit_index != NONE)
					player_teleport(iterator.datum_index, NONE, &flag->position);
			}
		}
	}
	else if (!strcmp(name, "player_team_players"))
	{
		short team = (short)arguments[0];
		struct data_iterator iterator;
		struct player_datum *player;

		/* (a list only when the team has a player, as OpenSauce's) */
		*value = NONE;
		if (team >= 0 && opensauce_team_game() && player_data)
		{
			data_iterator_new(&iterator, player_data);
			while ((player = data_iterator_next(&iterator)) != NULL)
			{
				if (player->team_index != team)
					continue;
				if (*value == NONE)
					*value = object_list_new();
				if (player->unit_index != NONE)
					object_list_add(*value, player->unit_index);
			}
		}
	}
	else if (!strcmp(name, "player_data_get_integer"))
	{
		struct player_datum *player = opensauce_player_at((short)arguments[0]);

		*value = player ? opensauce_player_integer(player, opensauce_player_index_at((short)arguments[0]),
			opensauce_string_argument(arguments[1]), FALSE) : NONE;
	}
	else if (!strcmp(name, "player_data_get_object"))
	{
		struct player_datum *player = opensauce_player_at((short)arguments[0]);

		*value = player ? opensauce_player_object(player, opensauce_string_argument(arguments[1])) : NONE;
	}
	else if (!strcmp(name, "player_team_data_get_integer"))
	{
		short team = (short)arguments[0];
		char const *data_name = opensauce_string_argument(arguments[1]);
		struct data_iterator iterator;
		struct player_datum *player;

		/* (the team's sum, counted from NONE, as OpenSauce counts it) */
		*value = NONE;
		if (team >= 0 && opensauce_team_game() && player_data)
		{
			data_iterator_new(&iterator, player_data);
			while ((player = data_iterator_next(&iterator)) != NULL)
			{
				if (player->team_index == team)
					*value = opensauce_wrap_add(*value, opensauce_player_integer(player, iterator.datum_index,
						data_name, TRUE));
			}
		}
	}
	else if (!strcmp(name, "player_data_get_real"))
	{
		struct player_datum *player = opensauce_player_at((short)arguments[0]);

		*value = opensauce_real_result(player && !strcmp(opensauce_string_argument(arguments[1]), "speed") ?
			player->speed_multiplier : -1.0f);
	}
	else if (!strcmp(name, "player_local_get"))
	{
		long player_index = local_player_exists(0) ? local_player_get_player_index(0) : NONE;
		struct player_datum *player = player_index != NONE && player_data ? datum_try_and_get(player_data, player_index) :
			NULL;

		*value = player ? player->network_player_data.player_list_index : NONE;
	}
	else if (!strcmp(name, "game_engine_data_get_integer"))
	{
		struct game_variant const *variant = game_engine_get_variant();
		char const *data_name = opensauce_string_argument(arguments[0]);

		if (!strcmp(data_name, "type"))
			*value = game_engine_running() ? variant->game_engine_index : 0;
		else if (!strcmp(data_name, "is_teams"))
			*value = variant->universal_variant.teams;
		else if (!strcmp(data_name, "is_odd_man_out"))
			*value = variant->universal_variant.odd_man_out;
		else if (!strcmp(data_name, "lives"))
			*value = variant->universal_variant.lives;
		else if (!strcmp(data_name, "score_to_win"))
			*value = variant->universal_variant.score_to_win;
		else if (!strcmp(data_name, "oddball:ball_count"))
			*value = variant->game_engine_variant.oddball.ball_spawn_count;
		else
			*value = NONE;
	}
	/* (the runtime values) */
	else if (!strcmp(name, "runtime_integers_reset"))
	{
		if (opensauce_runtime.values)
			memset(opensauce_runtime.values->integers, 0, sizeof(opensauce_runtime.values->integers));
	}
	else if (!strncmp(name, "runtime_integer_", 16))
	{
		long *integer = opensauce_runtime_integer((short)arguments[0]);

		*value = integer ? *integer : NONE;
		if (!integer)
			;
		else if (!strcmp(name + 16, "set"))
			*integer = arguments[1];
		else if (!strcmp(name + 16, "inc"))
			*integer = opensauce_wrap_add(*integer, 1);
		else if (!strcmp(name + 16, "dec"))
			*integer = opensauce_wrap_subtract(*integer, 1);
		else if (!strcmp(name + 16, "operation"))
		{
			*value = opensauce_runtime_integer_operation((short)arguments[0], opensauce_string_argument(arguments[1]),
				arguments[2]);
		}
	}
	else if (!strcmp(name, "runtime_vectors_reset"))
	{
		if (opensauce_runtime.values)
			memset(opensauce_runtime.values->vectors, 0, sizeof(opensauce_runtime.values->vectors));
	}
	else if (!strcmp(name, "runtime_vector_get_element"))
	{
		real const *vector = opensauce_runtime_vector((short)arguments[0]);
		short element = (short)arguments[1];

		*value = opensauce_real_result(vector && element >= 0 && element < 3 ? vector[element] : (real)NONE);
	}
	else if (!strcmp(name, "runtime_vector_set_element"))
	{
		*value = opensauce_runtime_vector_set_element((short)arguments[0], (short)arguments[1],
			opensauce_string_argument(arguments[2]), opensauce_real_argument(arguments[3]));
	}
	else if (!strcmp(name, "runtime_vector_set"))
	{
		real operands[3];

		operands[0] = opensauce_real_argument(arguments[2]);
		operands[1] = opensauce_real_argument(arguments[3]);
		operands[2] = opensauce_real_argument(arguments[4]);
		*value = opensauce_runtime_vector_set((short)arguments[0], opensauce_string_argument(arguments[1]), operands);
	}
	else if (!strcmp(name, "runtime_vector_operation"))
	{
		*value = opensauce_runtime_vector_operation((short)arguments[0], opensauce_string_argument(arguments[1]),
			(short)arguments[2]);
	}
	else if (!strcmp(name, "runtime_vector_to_string"))
		*value = opensauce_runtime_vector_string((short)arguments[0]);
	else if (!strcmp(name, "object_data_set_vector") || !strcmp(name, "object_data_save_vector"))
	{
		struct object_datum *object = arguments[0] != NONE ? object_try_and_get(arguments[0]) : NULL;
		real *vector = opensauce_runtime_vector((short)arguments[2]);
		boolean networked, readonly;
		real_vector3d *field = object && vector ?
			opensauce_object_vector(object, opensauce_string_argument(arguments[1]), &networked, &readonly) : NULL;

		*value = FALSE;
		if (field && name[12] == 's' && name[13] == 'a')
		{
			memcpy(vector, field, sizeof(real) * 3);
			*value = TRUE;
		}
		/* (set: host-authoritative, as every object field a script sets) */
		else if (field && !readonly && opensauce_script_may_set(networked))
		{
			memcpy(field, vector, sizeof(real) * 3);
			*value = TRUE;
		}
	}
	/* (numbers) */
	else if (!strcmp(name, "abs_integer"))
		*value = arguments[0] < 0 ? opensauce_wrap_subtract(0, arguments[0]) : arguments[0];
	else if (!strcmp(name, "bitwise_and"))
		*value = arguments[0] & arguments[1];
	else if (!strcmp(name, "bitwise_or"))
		*value = arguments[0] | arguments[1];
	else if (!strcmp(name, "bitwise_xor"))
		*value = arguments[0] ^ arguments[1];
	else if (!strcmp(name, "bitwise_lhs") || !strcmp(name, "bitwise_rhs"))
	{
		/* (unsigned shifts, as OpenSauce's; 0 for a count out of range) */
		*value = 0;
		if (arguments[1] >= 0 && arguments[1] < 32)
		{
			*value = (long)(name[8] == 'l' ? (unsigned long)arguments[0] << arguments[1] :
				(unsigned long)arguments[0] >> arguments[1]);
		}
	}
	else if (!strcmp(name, "bit_flags_test"))
		*value = (arguments[0] & arguments[1]) != 0;
	else if (!strcmp(name, "bit_flags_toggle"))
		*value = (arguments[2] & 0xFF) ? (arguments[0] | arguments[1]) : (arguments[0] & ~arguments[1]);
	else if (!strcmp(name, "hex_string_to_long"))
		*value = opensauce_hex_string(opensauce_string_argument(arguments[0]));
	/* (physics) */
	else if (!strcmp(name, "physics_get_gravity"))
		*value = opensauce_real_result(global_gravity);
	else if (!strcmp(name, "physics_constants_reset"))
	{
		/* (the game's own gravity, as OpenSauce's Reset: its water and
		air densities no script changes here) */
		if (opensauce_script_may_set(FALSE))
			opensauce_map_set_gravity_scale(1.0f);
	}
	/* (weapons' magazines: in a game of this machine's alone, as
	OpenSauce's; and a network co-op host's, which runs the scripts for
	everyone) */
	else if (!strcmp(name, "weapon_data_magazine_get_integer") || !strcmp(name, "weapon_data_magazine_set_integer"))
	{
		boolean set = name[21] == 's';
		struct weapon_datum *weapon = arguments[0] != NONE ?
			object_try_and_get_and_verify_type(arguments[0], _object_mask_weapon) : NULL;
		boolean readonly;
		short *field = weapon && opensauce_script_may_set(FALSE) ? opensauce_magazine_integer(weapon, arguments[1],
			opensauce_string_argument(arguments[2]), opensauce_string_argument(arguments[3]), &readonly) : NULL;

		if (!set)
			*value = field ? (long)(unsigned short)*field : NONE;
		else if (field && !readonly)
			*field = (short)arguments[4];
	}
	else if (!strcmp(name, "vehicle_remapper_enabled"))
	{
		char const *state = opensauce_string_argument(arguments[0]);

		/* (OpenSauce's answer, the setting's opposite, and its setting
		changed by any name but "get": "true" or "1" on, else off) */
		*value = !opensauce_vehicle_remapper_enabled;
		if (state[0] && strcmp(state, "get"))
		{
			opensauce_vehicle_remapper_enabled = !_stricmp(state, "true") || !strcmp(state, "1");
			opensauce_script_log_once(function, "has no vehicle remapper to turn on or off here (its setting is kept)");
		}
	}
	/* (what does nothing in OpenSauce either: false, 0 or none back) */
	else if (!strncmp(name, "scenario_faux_zone", 18) || !strncmp(name, "sv_", 3) || !strncmp(name, "hud_team_", 9) ||
		!strncmp(name, "oid_", 4) || !strcmp(name, "reload_shader_transparent_chicago") ||
		!strcmp(name, "rasterizer_reload_effects") || !strcmp(name, "dump_view_state") ||
		!strcmp(name, "test_networking") || !strcmp(name, "data_array_info") ||
		!strcmp(name, "game_change_version_id") || !strncmp(name, "sound_", 6))
	{
		opensauce_script_log_once(function, "does nothing here, as in OpenSauce's own game");
	}
	else
		return FALSE;
	return TRUE;
}

/* the parts the game does not have yet: what they return with nothing to
show, said once each */
static void opensauce_script_missing(
	struct opensauce_script_function *function,
	long *arguments,
	long *value)
{
	char const *name = function->definition.name;

#ifdef OPENSAUCE_POSTPROCESS
	/* (the map's post-processing, when it has some: opensauce_postprocess.c,
	which draws it; presentation only, each machine's own) */
	if (!strncmp(name, "pp_", 3) && opensauce_postprocess_active())
	{
		short index = (short)arguments[0];

		if (!strcmp(name, "pp_set_effect_instance_active"))
			opensauce_postprocess_set_instance_active(index, (arguments[1] & 0xFF) != 0);
		else if (!strcmp(name, "pp_set_effect_instance_fade"))
		{
			opensauce_postprocess_set_instance_fade(index, opensauce_real_argument(arguments[1]),
				opensauce_real_argument(arguments[2]), opensauce_real_argument(arguments[3]));
		}
		else if (!strcmp(name, "pp_get_effect_instance_current_fade"))
			*value = opensauce_real_result(opensauce_postprocess_instance_current_fade(index));
		else if (!strcmp(name, "pp_set_effect_shader_variable_integer"))
		{
			opensauce_postprocess_set_variable_integer(index, (short)arguments[1], arguments[2],
				opensauce_real_argument(arguments[3]));
		}
		else if (!strcmp(name, "pp_set_effect_shader_variable_real"))
		{
			float values[4];
			short component;

			for (component = 0; component < 4; component++)
				values[component] = opensauce_real_argument(arguments[2 + component]);
			opensauce_postprocess_set_variable_real(index, (short)arguments[1], values,
				opensauce_real_argument(arguments[6]));
		}
		else if (!strcmp(name, "pp_bloom_set_maximum_color"))
		{
			float color[3];

			color[0] = opensauce_real_argument(arguments[0]);
			color[1] = opensauce_real_argument(arguments[1]);
			color[2] = opensauce_real_argument(arguments[2]);
			opensauce_postprocess_bloom_set_maximum_color(color, opensauce_real_argument(arguments[3]));
		}
		else if (!strcmp(name, "pp_bloom_set_exposure"))
		{
			opensauce_postprocess_bloom_set_exposure(opensauce_real_argument(arguments[0]),
				opensauce_real_argument(arguments[1]));
		}
		else if (!strcmp(name, "pp_bloom_set_size"))
		{
			opensauce_postprocess_bloom_set_size(opensauce_real_argument(arguments[0]),
				opensauce_real_argument(arguments[1]));
		}
		else if (!strcmp(name, "pp_bloom_set_mix_amount"))
		{
			opensauce_postprocess_bloom_set_mix_amount(opensauce_real_argument(arguments[0]),
				opensauce_real_argument(arguments[1]));
		}
		else if (!strcmp(name, "pp_bloom_set_minimum_color"))
		{
			float color[3];

			color[0] = opensauce_real_argument(arguments[0]);
			color[1] = opensauce_real_argument(arguments[1]);
			color[2] = opensauce_real_argument(arguments[2]);
			opensauce_postprocess_bloom_set_minimum_color(color, opensauce_real_argument(arguments[3]));
		}
		else if (!strcmp(name, "pp_get_effect_instance_index_by_name"))
			*value = opensauce_postprocess_instance_index(opensauce_string_argument(arguments[0]));
		else if (!strcmp(name, "pp_get_effect_index_by_name"))
			*value = opensauce_postprocess_effect_index(opensauce_string_argument(arguments[0]));
		else if (!strcmp(name, "pp_get_effect_instance_fade_direction"))
			*value = opensauce_postprocess_instance_fade_direction(index);
		else if (!strcmp(name, "pp_get_effect_is_valid"))
			*value = opensauce_postprocess_effect_valid(index) != 0;
		else if (!strcmp(name, "pp_get_effect_shader_variable_index_by_name"))
			*value = opensauce_postprocess_variable_index(index, opensauce_string_argument(arguments[1]));
		else if (!strcmp(name, "pp_set_effect_shader_variable_boolean"))
		{
			opensauce_postprocess_set_variable_boolean(index, (short)arguments[1], (arguments[2] & 0xFF) != 0,
				opensauce_real_argument(arguments[3]));
		}
		else if (!strcmp(name, "pp_set_effect_shader_instance_active"))
			opensauce_postprocess_set_shader_instance_active(index, (short)arguments[1], (arguments[2] & 0xFF) != 0);
		else if (!strcmp(name, "pp_load") || !strcmp(name, "pp_unload"))
			opensauce_postprocess_set_loaded(name[3] == 'l');
		return;
	}
#endif
	if (!strncmp(name, "pp_", 3))
	{
		short instance = (short)arguments[0];
		boolean valid = instance >= 0 && instance < MAXIMUM_OPENSAUCE_EFFECT_INSTANCES;

		if (!strcmp(name, "pp_set_effect_instance_active") && valid)
			opensauce_script_effect_instances[instance].active = (arguments[1] & 0xFF) != 0;
		else if (!strcmp(name, "pp_set_effect_instance_fade") && valid)
			opensauce_script_effect_instances[instance].fade = opensauce_real_argument(arguments[2]);
		else if (!strcmp(name, "pp_get_effect_instance_current_fade"))
			*value = opensauce_real_result(valid ? opensauce_script_effect_instances[instance].fade : 0.f);
		/* (no effects, so no names: none; a fade kept is done at once, so
		no fade under way, -1) */
		else if (!strcmp(name, "pp_get_effect_instance_index_by_name") || !strcmp(name, "pp_get_effect_index_by_name") ||
			!strcmp(name, "pp_get_effect_shader_variable_index_by_name"))
		{
			*value = NONE;
		}
		else if (!strcmp(name, "pp_get_effect_instance_fade_direction"))
			*value = valid ? NONE : 0;
		opensauce_script_log_once(function, "is kept, not drawn: this build or map draws no post-processing (fades end at once)");
		return;
	}
	opensauce_script_log_once(function, "does nothing yet: this game has no part for it (it returns as though "
		"it had nothing to do)");
}

static void opensauce_script_evaluate(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct opensauce_script_function *function;
	long index = function_index - hs_function_table_count - stubbs_function_count();
	long *arguments;
	long no_arguments[1] = { 0 };
	long value = 0;

	if (index < 0 || index >= opensauce_script_function_count())
	{
		hs_return(thread_index, 0);
		return;
	}
	function = &opensauce_script_functions[index];
	/* (one of none: no arguments to evaluate, as the stack takes none) */
	if (function->definition.parameter_count > 0)
	{
		arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
		if (!arguments)
			return;
	}
	else
		arguments = no_arguments;
	if (function->definition.return_type == _hs_type_object)
		value = NONE;
	if (!opensauce_script_data(function, arguments, &value) && !opensauce_script_more(function, arguments, &value))
		opensauce_script_missing(function, arguments, &value);
	hs_return(thread_index, value);
}

static void opensauce_script_functions_prepare(
	void)
{
	size_t index;

	if (opensauce_script_functions_ready)
		return;
	opensauce_script_functions_ready = TRUE;
	for (index = 0; index < NUMBEROF(opensauce_script_functions); index++)
	{
		struct opensauce_script_function *function = &opensauce_script_functions[index];
		short parameter;

		function->definition.parameter_types[0] = function->types[0];
		for (parameter = 1; parameter < function->definition.parameter_count; parameter++)
			function->more_parameter_types[parameter - 1] = function->types[parameter];
	}
}

/* ---------- public code */

long opensauce_script_function_count(
	void)
{
	return opensauce_map_active() ? (long)NUMBEROF(opensauce_script_functions) : 0;
}

struct hs_function_definition *opensauce_script_function_get(
	long index)
{
	if (index < 0 || index >= opensauce_script_function_count())
		return NULL;
	opensauce_script_functions_prepare();
	return &opensauce_script_functions[index].definition;
}

long opensauce_script_function_find(
	char const *name)
{
	long index;

	for (index = 0; name && index < opensauce_script_function_count(); index++)
	{
		if (!_stricmp(opensauce_script_functions[index].definition.name, name))
			return index;
	}
	return NONE;
}

static short opensauce_script_global_count_own(
	void)
{
	return opensauce_map_active() ? (short)NUMBEROF(opensauce_script_globals) : 0;
}

void opensauce_script_globals_reset(
	void)
{
	halo_pc_script_globals_used_count = 0;
	halo_pc_script_globals_room = NONE;
}

void opensauce_script_globals_collect(
	short room)
{
	halo_pc_script_globals_room = room;
}

/* (OpenSauce's on its maps, then Halo PC's the map's scripts name) */
short opensauce_script_global_count(
	void)
{
	return (short)(opensauce_script_global_count_own() + halo_pc_script_globals_used_count);
}

short opensauce_script_global_find(
	char const *name)
{
	short index;

	if (!name)
		return NONE;
	for (index = 0; index < opensauce_script_global_count_own(); index++)
	{
		if (!_stricmp(opensauce_script_globals[index].name, name))
			return index;
	}
	for (index = 0; index < halo_pc_script_globals_used_count; index++)
	{
		if (!_stricmp(halo_pc_script_globals[halo_pc_script_globals_used[index]].name, name))
			return (short)(opensauce_script_global_count_own() + index);
	}
	/* (one the map's scripts name as they load, while there is room) */
	if (halo_pc_script_globals_room > 0)
	{
		for (index = 0; index < (short)NUMBEROF(halo_pc_script_globals); index++)
		{
			if (!_stricmp(halo_pc_script_globals[index].name, name))
			{
				halo_pc_script_globals_used[halo_pc_script_globals_used_count] = index;
				halo_pc_script_globals_room--;
				error(_error_silent, "this map's scripts: Halo PC's global %s kept for them", name);
				return (short)(opensauce_script_global_count_own() + halo_pc_script_globals_used_count++);
			}
		}
	}
	return NONE;
}

/* (hs_runtime.c's: its globals' values, the external ones' first, then the
scenario's, then these) */
extern struct data_array *hs_global_data;
extern short const hs_external_global_count;

boolean opensauce_script_global_boolean(
	char const *name,
	boolean otherwise)
{
	struct hs_global_datum_value
	{
		short identifier;
		short unused;
		long value;
	} *datum;
	struct scenario *scenario;
	short index = opensauce_script_global_find(name);

	if (index == NONE || index >= opensauce_script_global_count_own() || !hs_global_data ||
		global_scenario_index == NONE || !(scenario = global_scenario_get()) || scenario->hs_globals.count < 0)
	{
		return otherwise;
	}
	datum = datum_try_and_get(hs_global_data, hs_external_global_count + scenario->hs_globals.count + index);
	return datum ? *HS_SLOT(boolean, &datum->value) != FALSE : otherwise;
}

short opensauce_script_global_type(
	short index)
{
	short own = opensauce_script_global_count_own();

	if (index >= 0 && index < own)
		return opensauce_script_globals[index].type;
	if (index >= own && index < own + halo_pc_script_globals_used_count)
		return halo_pc_script_globals[halo_pc_script_globals_used[index - own]].type;
	return _hs_unparsed;
}

char const *opensauce_script_global_name(
	short index)
{
	short own = opensauce_script_global_count_own();

	if (index >= 0 && index < own)
		return opensauce_script_globals[index].name;
	if (index >= own && index < own + halo_pc_script_globals_used_count)
		return halo_pc_script_globals[halo_pc_script_globals_used[index - own]].name;
	return "";
}

long opensauce_script_global_initial(
	short index)
{
	short own = opensauce_script_global_count_own();

	if (index >= 0 && index < own)
		return opensauce_script_globals[index].initial;
	if (index >= own && index < own + halo_pc_script_globals_used_count)
	{
		short global = halo_pc_script_globals_used[index - own];
		long value = halo_pc_script_globals[global].initial;

		if (halo_pc_script_globals[global].type == _hs_type_real)
			memcpy(&value, &halo_pc_script_globals[global].initial_real, sizeof(value));
		return value;
	}
	return 0;
}

void opensauce_scripts_map_loaded(
	void)
{
	unsigned long used = 0, capacity = 0, offset;
	byte *image;

	opensauce_scripts_map_unloaded();
	if (!opensauce_map_active())
		return;
	image = game_state_port_cpu_region(&used, &capacity);
	offset = ((used + 15) & ~15UL) + OPENSAUCE_GAME_STATE_RUNTIME_OFFSET;
	if (image && offset + sizeof(struct opensauce_runtime_values) <= capacity)
	{
		opensauce_runtime.values = (struct opensauce_runtime_values *)(image + offset);
		memcpy(opensauce_runtime.original, opensauce_runtime.values, sizeof(opensauce_runtime.original));
	}
	else
	{
		error(_error_silent, "OpenSauce scripts: no room in the game state: the runtime values aren't reverted with "
			"a checkpoint");
		opensauce_runtime.values = &opensauce_runtime.fallback;
	}
	memset(opensauce_runtime.values, 0, sizeof(*opensauce_runtime.values));
	opensauce_runtime.values->mark = OPENSAUCE_RUNTIME_MARK;
}

void opensauce_scripts_initialize_for_new_map(
	void)
{
	if (!opensauce_runtime.values)
		return;
	memset(opensauce_runtime.values, 0, sizeof(*opensauce_runtime.values));
	opensauce_runtime.values->mark = OPENSAUCE_RUNTIME_MARK;
}

void opensauce_scripts_game_state_loaded(
	void)
{
	/* (an image saved without them: all 0, as a map starts) */
	if (opensauce_runtime.values && opensauce_runtime.values->mark != OPENSAUCE_RUNTIME_MARK)
	{
		memset(opensauce_runtime.values, 0, sizeof(*opensauce_runtime.values));
		opensauce_runtime.values->mark = OPENSAUCE_RUNTIME_MARK;
	}
}

void opensauce_scripts_map_unloaded(
	void)
{
	size_t index;

	/* (the game state's tail given back as it was) */
	if (opensauce_runtime.values && opensauce_runtime.values != &opensauce_runtime.fallback)
		memcpy(opensauce_runtime.values, opensauce_runtime.original, sizeof(opensauce_runtime.original));
	opensauce_runtime.values = NULL;
	opensauce_vehicle_remapper_enabled = TRUE;
	memset(opensauce_script_effect_instances, 0, sizeof(opensauce_script_effect_instances));
	for (index = 0; index < NUMBEROF(opensauce_script_functions); index++)
		opensauce_script_functions[index].logged = FALSE;
}

#endif
