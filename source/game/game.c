/*
GAME.C

symbols in this file:
00095260 0110:
	_game_initialize (0000)
00095370 00c0:
	_game_dispose (0000)
00095430 01f0:
	_game_precache_new_map (0000)
00095620 0020:
	_game_map_loading_in_progress (0000)
00095640 0080:
	_game_unload (0000)
000956C0 00c0:
	_game_dispose_from_old_map (0000)
00095780 00a0:
	_game_frame (0000)
00095820 00b0:
	_remove_quitting_players_from_game (0000)
000958D0 0110:
	_game_tick (0000)
000959E0 0030:
	_game_options_new (0000)
00095A10 0020:
	_game_options_verify (0000)
00095A30 0050:
	_game_initial_pulse (0000)
00095A80 0020:
	_game_set_players_are_double_speed (0000)
00095AA0 0010:
	_game_players_are_double_speed (0000)
00095AB0 0020:
	_game_difficulty_level_set (0000)
00095AD0 0010:
	_game_difficulty_level_get (0000)
00095AE0 0020:
	_game_difficulty_level_get_ignore_easy (0000)
00095B00 0030:
	_game_set_game_variant (0000)
00095B30 0030:
	_game_set_game_engine_index (0000)
00095B60 0040:
	_game_all_quiet (0000)
00095BA0 0140:
	_game_safe_to_save (0000)
00095CE0 0020:
	_game_safe_to_speak (0000)
00095D00 0010:
	_game_is_cooperative (0000)
00095D10 0010:
	_set_random_seed (0000)
00095D20 00d0:
	_game_load (0000)
00095DF0 0160:
	_game_initialize_for_new_map (0000)
00095F50 0060:
	_game_set_game_variant_from_name (0000)
0025AD18 000c:
	??_C@_0M@OGHJLDGG@game_update?$AA@ (0000)
0025AD24 000b:
	??_C@_0L@GOOMCKGH@impossible?$AA@ (0000)
0025AD30 0005:
	??_C@_04EFOBLGJF@hard?$AA@ (0000)
0025AD38 0007:
	??_C@_06IKLLLDHL@normal?$AA@ (0000)
0025AD40 0005:
	??_C@_04EDNPHEAP@easy?$AA@ (0000)
0025AD48 000d:
	??_C@_0N@FEKOENDC@game?5globals?$AA@ (0000)
0025AD58 002a:
	??_C@_0CK@PBEAEMDE@cache_files_precache_map_loaded?$CI@ (0000)
0025AD88 0054:
	??_C@_0FE@OLEMLKAO@cache_files_precache_in_progress@ (0000)
0025ADDC 0039:
	??_C@_0DJ@FJDPKGNI@read?5the?5last?5error?5message?5for?5@ (0000)
0025AE18 001b:
	??_C@_0BL@KNHJNBLO@c?3?2halo?2SOURCE?2game?2game?4c?$AA@ (0000)
0025AE34 002c:
	??_C@_0CM@DHJPIMML@shouldn?8t?5be?5here?4?4?4?5map?5?8?$CFs?8?5do@ (0000)
0025AE60 0015:
	??_C@_0BF@OMFFMPBC@game_globals?9?$DOactive?$AA@ (0000)
0025AE78 002a:
	??_C@_0CK@HKBOLAEF@player?5?$CFx?5failed?5to?5quit?0?5wanted@ (0000)
0025AEA8 0047:
	??_C@_0EH@OCEAOGL@?$CB?$CCthis?5is?5broken?5and?5should?5get?5@ (0000)
0025AEF0 0031:
	??_C@_0DB@DCHNCJKB@not?5safe?5to?5save?3?5vehicle_moving@ (0000)
0025AF24 0025:
	??_C@_0CF@PDKCNCHK@not?5safe?5to?5save?3?5any_player_is_@ (0000)
0025AF4C 002b:
	??_C@_0CL@CDOGDNMO@not?5safe?5to?5save?3?5any_player_is_@ (0000)
0025AF78 0028:
	??_C@_0CI@POCCMPOA@not?5safe?5to?5save?3?5any_unit_is_da@ (0000)
0025AFA0 0030:
	??_C@_0DA@BKJKAMHL@not?5safe?5to?5save?3?5dangerous_effe@ (0000)
0025AFD0 002e:
	??_C@_0CO@LFBOBOC@not?5safe?5to?5save?3?5dangerous_item@ (0000)
0025B000 0034:
	??_C@_0DE@DKEBJNA@not?5safe?5to?5save?3?5dangerous_proj@ (0000)
0025B034 002c:
	??_C@_0CM@IBBKLIBO@not?5safe?5to?5save?3?5ai_enemies_can@ (0000)
0025B060 001d:
	??_C@_0BN@FDEBMHJB@game_options_verify?$CIoptions?$CJ?$AA@ (0000)
0025B080 001a:
	??_C@_0BK@NHHNPJL@?$CBgame_globals?9?$DOmap_loaded?$AA@ (0000)
0025B09C 0016:
	??_C@_0BG@JKMPENHK@?$CBgame_globals?9?$DOactive?$AA@ (0000)
0025B0B4 0019:
	??_C@_0BJ@CDJMHJAA@game_globals?9?$DOmap_loaded?$AA@ (0000)
002DDDB0 0608:
	_global_game_difficulty_level_names (0000)
0043E48C 0004:
	_game_globals (0000)
*/

struct game_options;

/* ---------- headers */

#include "cseries/cseries.h"
#include "game/game.h"
#include "stubbs_horde.h" /* port: port/linux/game/stubbs_horde.c */
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "stubbs_functions.h" /* port: port/linux/game/stubbs_functions.c */
#include "stubbs_engine.h" /* port: port/linux/game/stubbs_engine.c */
#include "stubbs_player.h" /* port: port/linux/game/stubbs_player.c */
#include "ai/ai.h"
#include "bink/bink_playback.h"
#include "bungie_net/network/transport.h"
#include "cache/cache_files.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "cseries/errors.h"
#include "cseries/profile.h"
#include "cutscene/cinematics.h"
#include "cutscene/recorded_animations.h"
#include "editor/editor_stubs.h"
#include "effects/contrails.h"
#include "effects/decals.h"
#include "effects/effects.h"
#include "effects/particle_systems.h"
#include "effects/particles.h"
#include "effects/player_effects.h"
#include "effects/weather_particle_systems.h"
#include "game/cheats.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/player_queues_new.h"
#include "game/player_rumble.h"
#include "game/players.h"
#include "hs/hs.h"
#include "input/input_abstraction.h"
#include "interface/event_manager.h"
#include "interface/first_person_weapons.h"
#include "interface/hud.h"
#include "interface/interface.h"
#include "interface/player_ui.h"
#include "interface/progress_bar.h"
#include "interface/ui_widget.h"
#include "items/items.h"
#include "items/projectiles.h"
#include "main/main.h"
#include "main/console.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "networking/network_messages.h"
#include "networking/telnet_console.h"
#include "objects/object_lights.h"
#include "objects/objects.h"
#include "objects/widgets/antenna.h"
#include "objects/widgets/widgets.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_usage.h"
#include "physics/point_physics.h"
#include "rasterizer/common/rasterizer_common.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "saved games/game_state.h"
#include "saved games/saved_game_files.h"
#include "scenario/scenario.h"
#include "shaders/shaders.h"
#include "sound/game_sound.h"
#include "sound/sound_classes.h"
#include "sound/sound_manager.h"
#include "structures/structures.h"
#include "units/units.h"
#include "units/vehicles.h"
#ifdef HALO_64BIT
#include "rasterizer/common/rasterizer_common.h"
#endif
#include "mcc_loading.h" /* port: port/linux/game/mcc_loading.c */
#include "mcc_cache.h" /* port: mcc_level_name */
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "loading_screen.h" /* port: port/linux/game/loading_screen.c */
#include "networking/network_game_globals.h"
#include "tag_files/tag_files.h"
#include "cseries/cseries_windows.h"
#include "halo_perf_log.h" /* port: console.perf_log */
#include "game_modes.h" /* port: the game modes layer (docs/modes.md) */
#include "lua_scripting.h" /* port: mods' Lua scripts (port/linux/game/lua_scripting.c) */
#include "ragdolls.h" /* port: display.ragdolls (port/linux/game/ragdolls.c) */
#include "opensauce_transforms.h" /* port: port/linux/game/opensauce_transforms.c */
#include "opensauce_units.h" /* port: port/linux/game/opensauce_units.c */
#include "opensauce_bsp_sets.h" /* port: port/linux/game/opensauce_bsp_sets.c */
#include "opensauce_scripts.h" /* port: port/linux/game/opensauce_scripts.c */
#ifdef HALO_CONSOLE_LOAD_TIMING
#include "map_load_timing.h" /* port: port/console/game/map_load_timing.c */
#endif

/* network_game_globals.c's */
boolean network_game_distributed_client(void);
/* port: a client drives the host's actors' units as the host sent them (port/linux/game/network_actors.c) */
void network_actors_drive(void);

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct game_options
{
	unsigned long flags;
	short code_version;
	short difficulty;
	unsigned long random_seed;
	char map_name[256];
};

struct game_runtime_globals_prefix
{
	boolean map_loaded;
	boolean active;
	boolean players_are_double_speed;
	boolean map_load_in_progress;
	real loading_progress;
	struct game_options options;
};

typedef char verify_game_options_size[
	sizeof(struct game_options) == 0x10C ? 1 : -1];
typedef char verify_game_options_code_version_offset[
	offsetof(struct game_options, code_version) == 0x4 ? 1 : -1];
typedef char verify_game_options_difficulty_offset[
	offsetof(struct game_options, difficulty) == 0x6 ? 1 : -1];
typedef char verify_game_options_random_seed_offset[
	offsetof(struct game_options, random_seed) == 0x8 ? 1 : -1];
typedef char verify_game_options_map_name_offset[
	offsetof(struct game_options, map_name) == 0xC ? 1 : -1];
typedef char verify_game_runtime_globals_players_are_double_speed_offset[
	offsetof(struct game_runtime_globals_prefix, players_are_double_speed) == 0x2 ? 1 : -1];
typedef char verify_game_runtime_globals_difficulty_offset[
	offsetof(struct game_runtime_globals_prefix, options) +
		offsetof(struct game_options, difficulty) == 0xE ? 1 : -1];

/* ---------- prototypes */

/* ---------- globals */

static struct game_runtime_globals_prefix *game_globals = NULL;
extern struct game_variant game_variant_global;
extern struct data_array *player_data;
/* port: the PC options the game plays by (game_set_game_variant_options) */
static struct game_variant_options game_variant_options_global;

char const *global_game_difficulty_level_names[NUMBER_OF_GAME_DIFFICULTY_LEVELS] =
{
	"easy",
	"normal",
	"hard",
	"impossible"
};

static struct profile_section game_update_section = {"game_update", NONE, TRUE};

static unsigned long game_loading_screen_hold_milliseconds(
	char const *map_name);
static void game_loading_screen_hold_progress(
	unsigned long hold_start,
	unsigned long hold_milliseconds,
	boolean loaded);
static void game_loading_screen_hold(
	unsigned long hold_start,
	unsigned long hold_milliseconds);

/* ---------- public code */

void game_initialize(
	void)
{
	game_globals = game_state_malloc(
		"game globals",
		NULL,
		sizeof(*game_globals));
	csmemset(game_globals, 0, sizeof(*game_globals));
	csmemset(&game_variant_global, 0, sizeof(game_variant_global));
	real_math_reset_precision();
	game_time_initialize();
	game_engine_initialize(&game_variant_global);
	game_allegiance_initialize();
	interface_initialize();
	scenario_initialize();
	director_initialize();
	observer_initialize();
	render_initialize();
	objects_initialize();
	structures_initialize();
	breakable_surfaces_initialize();
	decals_initialize();
	collision_log_initialize();
	players_initialize();
	contrails_initialize();
	particles_initialize();
	effects_initialize();
	weather_particle_systems_initialize();
	particle_systems_initialize();
	sound_classes_initialize();
	game_sound_initialize();
	rumble_initialize();
	player_effect_initialize();
	ai_initialize();
	editor_initialize();
	ui_widgets_initialize();
	hs_initialize();
	recorded_animations_initialize();
	cheats_initialize();
	transport_initialize();
	telnet_console_initialize();
	initialize_network_game_packets();
	cinematic_initialize();
	saved_game_files_initialize();
	event_manager_initialize();
	input_abstraction_initialize();
	player_ui_initialize();
	bink_playback_initialize();
	progress_bar_initialize();
	/* port: the Stubbs scripts' activation list, in the game state, in
	Stubbs mode only (port/linux/game/stubbs_functions.c) */
	if (stubbs_mode_active())
	{
		stubbs_functions_activation_initialize();
		/* (and the knocked out: port/linux/game/stubbs_horde.c) */
		stubbs_horde_knockout_initialize();
		/* (and the special attacks: port/linux/game/stubbs_engine.c) */
		stubbs_engine_state_initialize();
		/* (and the attacks the HUD shows: port/linux/game/stubbs_player.c) */
		stubbs_player_hud_state_initialize();
	}

	return;
}

void determinism_check_game_load(unsigned long *random_seed);

void game_tick(
	void)
{
	real seconds_per_tick;

	profile_tick_start();
	collision_log_begin_period(0);
	real_math_reset_precision();
	profile_enter(game_update_section);

	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x28D,
		game_globals->active);

	/* port: a data array gone out of order reported, and the lights made
	again if it was theirs (game_state.c, object_lights.c), before anything
	of the tick: a loaded game state's first tick, its scripts placing
	actors, made the first light from it (Sentry NATIVE-7) */
	game_state_check_data_arrays();
	lights_port_recover();
	/* port: mods' Lua scripts' "pretick" (port/linux/game/lua_scripting.c) */
	lua_scripting_pretick();

	/* port: a client of another's game, the host's rules (its own cheats and
	game speed, set before it joined too, put back) */
	cheats_network_client_enforce();
	remove_quitting_players_from_game();
	game_allegiance_update();
	HALO_PERF_BEGIN(_halo_perf_tick_units);
	units_update();
	HALO_PERF_END(_halo_perf_tick_units);
	/* (the host's actors drive the host's units, which a client of the
	distributed netcode has from the host: its own would fight the host's
	positions, and could place objects of their own) */
	HALO_PERF_BEGIN(_halo_perf_tick_ai);
	if (!network_game_distributed_client())
		ai_update();
	else
		network_actors_drive();
	HALO_PERF_END(_halo_perf_tick_ai);
	stubbs_horde_update(); /* port: Stubbs mode only (port/linux/game/stubbs_horde.c) */
	stubbs_engine_update(); /* port: Stubbs mode only (port/linux/game/stubbs_engine.c) */
	HALO_PERF_BEGIN(_halo_perf_tick_units);
	players_update_before_game();
	HALO_PERF_END(_halo_perf_tick_units);

	seconds_per_tick = game_globals->players_are_double_speed
		? 1.0f / (2 * TICKS_PER_SECOND)
		: 1.0f / TICKS_PER_SECOND;
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: a Forge game's or a layout's effects started when due and its
	decals laid (port/linux/game/forge_effects.inc); nothing in any other
	game */
	{
		extern void forge_effects_tick(void);

		forge_effects_tick();
	}
#endif
	HALO_PERF_BEGIN(_halo_perf_tick_effects);
	effects_update(seconds_per_tick);
	HALO_PERF_END(_halo_perf_tick_effects);
	/* An antenna's chain is a simulation of the Xbox's own step, an update a
	tick: stepped a frame at a time, its springs, its carry and its points'
	physics act against the frames' own movement of it, and a vehicle at
	speed swings it far wider than a tick's step does. The frames between the
	ticks are drawn from what each tick leaves (antenna.c). */
	antennas_update(seconds_per_tick);
	lock_global_random_seed();
	rumble_update();
	first_person_weapons_update();
	unlock_global_random_seed();
	HALO_PERF_BEGIN(_halo_perf_tick_game_engine);
	game_engine_update();
	HALO_PERF_END(_halo_perf_tick_game_engine);
	editor_update();
	/* port: in network co-op only the host runs the scripts. A client running
	them would place the map's actors and objects a second time and make
	decisions that belong to the host. */
	if (!(network_game_distributed_client() && network_coop_active()))
		hs_update();
	HALO2(else if (__extension__ ({ boolean halo3_mode_active(void); halo3_mode_active(); })) { /* port: a Halo 3 level's own updates on a network co-op joiner, its scripts the host's (halo2_mode.c) */ extern void halo3_mode_coop_client_update(void); halo3_mode_coop_client_update(); })
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: a Forge game's or a layout's volumes act on what is in them
	(port/linux/game/forge_volumes.inc); nothing in any other game */
	{
		extern void forge_volumes_tick(void);

		forge_volumes_tick();
	}
#endif
	recorded_animations_update();
	/* port: an OpenSauce map's actor variant transforms step on, before the
	objects, as OpenSauce's do (port/linux/game/opensauce_transforms.c); any
	other map, nothing */
	opensauce_transforms_update();
	/* port: OpenSauce's seat boarding and mounted states, before the
	objects, as OpenSauce's (port/linux/game/opensauce_units.c); any other
	map, nothing */
	opensauce_units_update();
	HALO_PERF_BEGIN(_halo_perf_tick_objects);
	HALO2({ void h3_objphys_tick(void); /* port: a Halo 3 level's crates as rigid bodies (h3_objphys.c) */ h3_objphys_tick(); })
	objects_update(); HALO2({ void units_boarding_update(void); void h2_spec_play_tick_end(void); if (h2_boarding_rules()) units_boarding_update(); h2_spec_play_tick_end(); })
	HALO_PERF_END(_halo_perf_tick_objects);
	HALO_PERF_BEGIN(_halo_perf_tick_units);
	players_update_after_game();
	HALO_PERF_END(_halo_perf_tick_units);
	hud_update();
	player_effect_update();
	/* port: the wind steps once a tick (scenario.c; it stepped by the
	frames' time) */
	scenario_tick_update();
	/* port: and at its end, before the frame draws the lights */
	game_state_check_data_arrays();
	lights_port_recover();
	/* port: mods' Lua scripts' "tick" (lua_scripting.c) */
	lua_scripting_tick();

	profile_exit(game_update_section);
	collision_log_end_period();
	profile_tick_end();

	return;
}

void game_options_new(
	struct game_options *options)
{
	csmemset(options, 0, sizeof(*options));
	options->code_version = 0;
	options->difficulty = _game_difficulty_level_normal;
	options->random_seed = 0xDEADBEEF;
	return;
}

boolean game_options_verify(
	struct game_options *options)
{
	if (!VALID_INDEX(options->difficulty, NUMBER_OF_GAME_DIFFICULTY_LEVELS))
		return FALSE;

	return TRUE;
}

void game_initial_pulse(
	void)
{
	struct data_iterator iterator;

	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
		game_engine_player_added(iterator.datum_index);
	game_engine_game_starting();

	return;
}

void game_set_players_are_double_speed(
	boolean players_are_double_speed)
{
	game_globals->players_are_double_speed = players_are_double_speed;

	return;
}

boolean game_players_are_double_speed(
	void)
{
	return game_globals->players_are_double_speed;
}

void game_difficulty_level_set(
	short difficulty)
{
	game_globals->options.difficulty = difficulty;

	return;
}

short game_difficulty_level_get(
	void)
{
	return game_globals->options.difficulty;
}

short game_difficulty_level_get_ignore_easy(
	void)
{
	short difficulty = game_globals->options.difficulty;

	return difficulty > _game_difficulty_level_normal ? difficulty : _game_difficulty_level_normal;
}

void game_set_game_variant(
	struct game_variant *variant)
{
	if (!variant)
	{
		csmemset(&game_variant_global, 0, sizeof(game_variant_global));
	}
	else
	{
		game_variant_global = *variant;
	}
	/* port: its PC options, until the network game's are given, and no
	further options (the game modes layer's) until they are */
	game_variant_options_default(&game_variant_global, &game_variant_options_global);
#ifdef HALO_GAME_BROWSER
	game_mode_options_set(NULL);
#endif

	return;
}

void game_set_game_variant_options(
	struct game_variant_options const *options)
{
	if (options)
		game_variant_options_global = *options;
	else
		game_variant_options_default(&game_variant_global, &game_variant_options_global);

	return;
}

struct game_variant_options const *game_variant_options_get(
	void)
{
	return &game_variant_options_global;
}

void game_set_game_mode_options(
	unsigned char const *options)
{
#ifdef HALO_GAME_BROWSER
	game_mode_options_set(options);
	game_mode_variant_overrides(&game_variant_global);
#else
	(void)options;
#endif
}

void game_set_game_engine_index(
	short index)
{
	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x311,
		!"this is broken and should get updated for the variants, ask michael");

	return;
}

boolean game_all_quiet(
	void)
{
	if (dangerous_projectiles_near_player() ||
		dangerous_items_near_player() ||
		dangerous_effects_near_player() ||
		any_unit_is_dangerous() ||
		ai_enemies_can_see_player())
	{
		return FALSE;
	}

	return TRUE;
}

/* port: says which check made it unsafe, as before (debug_game_save), and
with HALO_CONSOLE_CHECKPOINT_TRACE keeps its name for main_save_map's trace
in the log (warthog-xbox #84) */
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
char const *game_save_unsafe_check = NULL;
#endif

static void game_save_unsafe(
	char const *check)
{
	if (debug_game_save)
		console_warning("not safe to save: %s", check);
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
	game_save_unsafe_check = check;
#endif
} HALO2(long game_state_port_checkpoint_tick(void); boolean main_port_map_lost(void); static char const *game_h2_unsafe_to_save( void) { long last; if (!h2_rules_level()) return NULL; last = game_state_port_checkpoint_tick(); if (last != NONE && game_time_get() <= last + 10 * TICKS_PER_SECOND) return "not_enough_time_since_last_save"; if (main_port_map_lost()) return "game_is_lost"; if (cinematic_can_be_skipped()) return "cinematic_can_be_skipped"; return NULL; })

boolean game_safe_to_save(
	void)
{
	boolean safe = TRUE;

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
	game_save_unsafe_check = NULL;
#endif

	if (ai_enemies_can_see_player())
	{
		game_save_unsafe("ai_enemies_can_see_player");
		safe = FALSE;
	}
	if (safe && dangerous_projectiles_near_player())
	{
		game_save_unsafe("dangerous_projectiles_near_player");
		safe = FALSE;
	}
	if (safe && dangerous_items_near_player())
	{
		game_save_unsafe("dangerous_items_near_player");
		safe = FALSE;
	}
	if (safe && dangerous_effects_near_player())
	{
		game_save_unsafe("dangerous_effects_near_player");
		safe = FALSE;
	}
	if (safe && any_unit_is_dangerous())
	{
		game_save_unsafe("any_unit_is_dangerous");
		safe = FALSE;
	}
	if (safe && any_player_is_in_the_air())
	{
		game_save_unsafe("any_player_is_in_the_air");
		safe = FALSE;
	}
	if (safe && any_player_is_dead())
	{
		game_save_unsafe("any_player_is_dead");
		safe = FALSE;
	}
	if (safe && vehicle_moving_near_any_player())
	{
		game_save_unsafe("vehicle_moving_near_any_player");
		safe = FALSE;
	}

	return safe;
}

boolean game_safe_to_speak(
	void)
{
	if (dangerous_projectiles_near_player() ||
		any_player_is_dead())
	{
		return FALSE;
	}

	return TRUE;
}

boolean game_is_cooperative(
	void)
{
	return player_spawn_count > 1;
} HALO2(void game_loading_screen_end(void); boolean h2_loading_begin(void); void h2_loading_end(void); boolean h2_loading_reveal_begin(void); static boolean game_loading_screen_level_in; void h2_loading_prepare(char const *map_name); boolean game_loading_screen_h2_begin(char const *map_name); static void game_loading_screen_shaders_wait(void); void game_loading_screen_h2_hooks(boolean on); void game_loading_screen_h2_wait(void);)

boolean game_load(
	struct game_options *options)
{
	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x192,
		!game_globals->active);
	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x193,
		!game_globals->map_loaded);
	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x194,
		game_options_verify(options));

	random_seed_debug_log(TRUE);
	mcc_loading_begin(options->map_name); /* port: no-op for Xbox/CE loads */
	csmemcpy(&game_globals->options, options, sizeof(*options));
	/* port: debug.determinism's games all play from one seed
	(port/linux/game/determinism_check.c) */
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	determinism_check_game_load(&game_globals->options.random_seed);
#endif
	if (scenario_load(options->map_name))
	{
		game_globals->map_loaded = TRUE;
	}
#ifdef HALO_CONSOLE_LOAD_TIMING
	map_load_timing_step("scenario");
#endif

	mcc_loading_end(game_globals->map_loaded); /* port: includes failed MCC loads */
	return game_globals->map_loaded;
}

void network_distributed_new_game(void);
void network_objects_placed(void);

void game_initialize_for_new_map(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x1D1,
		game_globals->map_loaded);
	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		0x1D2,
		!game_globals->active);

	set_random_seed(game_globals->options.random_seed);
	game_engine_dispose();
	game_engine_initialize(&game_variant_global);
	real_math_reset_precision();
	rasterizer_initialize_for_new_map();
	game_state_initialize_for_new_map();
	/* port: an OpenSauce map's scripts' runtime values and its BSPs' sets
	start over with each new game of it, as OpenSauce's do, before the
	scenario loads a BSP or the scripts run (port/linux/game/opensauce_scripts.c,
	opensauce_bsp_sets.c); nothing for any other map */
	opensauce_scripts_initialize_for_new_map();
	opensauce_bsp_sets_initialize_for_new_map();
	game_time_initialize_for_new_map();
	interface_initialize_for_new_map();
	game_allegiance_initialize_for_new_map();
	players_initialize_for_new_map();
	scenario_initialize_for_new_map();
	objects_initialize_for_new_map();
	/* port: (Stubbs mode only: port/linux/game/stubbs_functions.c) */
	if (stubbs_mode_active())
	{
		stubbs_functions_activation_initialize_for_new_map();
		stubbs_horde_knockout_initialize_for_new_map();
		stubbs_engine_state_initialize_for_new_map();
		stubbs_player_hud_state_initialize_for_new_map();
	}
	/* nothing of the distributed netcode's carried into the new game
	(port/linux/game/network_distributed.c), before anything of the map
	makes an object: a client makes the map's objects, and the game type's
	(the flags of capture the flag, game_engine_initialize_for_new_map), at
	the host's indices, not its own objects' of the last game's */
	network_distributed_new_game();
	render_interpolation_reset(); HALO2(/* port: the last map's physics props let go (ragdolls_props.c) */ ragdolls_props_reset();)
#ifdef HALO_PORT_RAGDOLLS
	/* port: the last map's ragdolls let go, and its level's mesh
	(port/linux/game/ragdolls.c) */
	ragdolls_new_map();
#endif
	render_initialize_for_new_map();
	structures_initialize_for_new_map();
	breakable_surfaces_initialize_for_new_map();
	decals_initialize_for_new_map();
	director_initialize_for_new_map();
	observer_initialize_for_new_map();
	contrails_initialize_for_new_map();
	particles_initialize_for_new_map();
	effects_initialize_for_new_map();
	particle_systems_initialize_for_new_map();
	sound_initialize_for_new_map();
	sound_classes_initialize_for_new_map();
	game_sound_initialize_for_new_map();
	weather_particle_systems_initialize_for_new_map();
	point_physics_initialize_for_new_map();
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: a Forge game's or a layout's teleporters (and game type
	objects) as the map's netgame flags, before the game type reads them
	(port/linux/game/forge_netgame.inc); any other game the map's own */
	{
		extern void forge_netgame_flags_prepare(void);

		forge_netgame_flags_prepare();
	}
#endif
	game_engine_initialize_for_new_map();
	game_statistics_start();
	update_server_new();
	player_control_initialize_for_new_map();
	rumble_initialize_for_new_map();
	player_effect_initialize_for_new_map();
	ai_initialize_for_new_map();
	console_initialize_for_new_map();
	editor_initialize_for_new_map();
	cinematic_initialize_for_new_map();
	hs_initialize_for_new_map();
	recorded_animations_initialize_for_new_map();
	cheats_initialize_for_new_map();

	game_globals->active = TRUE;
	objects_place();
	if (!game_in_editor())
		ai_place();
	/* (the map's objects, placed as on the host: a distributed client's own
	from now on go elsewhere, port/linux/game/network_objects.c) */
	network_objects_placed(); SERVER_BOTS(server_bots_map_loaded();)
	ui_widgets_safe_to_load(TRUE);
	/* port: mods' Lua scripts: the map's load, and their "map load"
	(port/linux/game/lua_scripting.c) */
	lua_scripting_map_load();
	/* port: the [tuning] knobs and the look (display.look) the map is drawn
	with, a line in the log for each game (port/linux/src/port_config.c) */
	{
		void config_tuning_log(const char *where);
		void config_look_log(const char *where);

		config_tuning_log("map");
		config_look_log("map");
	}
#ifdef HALO_XBOX_CONSOLE
	/* port: a test build of more than 16 players logs its memory at each
	map's start (port/xbox/src/xbox_memory.c; nothing in a stock build) */
	{
		void xbox_memory_log_point(const char *where);

		xbox_memory_log_point("a map started");
	}
#endif

	return;
}

/* port: whether a map is loaded, the main menu's too: game_in_progress()
is not, once game_time_end() stops its clock */
boolean game_map_loaded(
	void)
{
	return game_globals->map_loaded;
}

boolean game_map_loading_in_progress(
	real *progress)
{
	struct game_runtime_globals_prefix *globals = game_globals;

	if (progress)
		*progress = globals->loading_progress;

	return globals->map_load_in_progress;
}

void game_unload(
	void)
{
	if (cache_files_precache_in_progress())
	{
		long map_status;

		game_globals->map_load_in_progress = TRUE;
		ui_widget_load_progress_widget();
		do
		{
			map_status = cache_files_precache_map_status(&game_globals->loading_progress);
			main_pregame_render();
			main_rasterizer_throttle();
			main_present_frame();
		}
		while (!map_status);

		ui_widgets_close_all();
		if (map_status == 2)
			display_error_damaged_media();
		cache_files_precache_map_end();
	}

	if (game_globals->map_loaded)
	{
		scenario_unload();
		random_seed_debug_log(FALSE);
		game_globals->map_loaded = FALSE;
	}

	return;
}

void game_dispose(
	void)
{
	recorded_animations_dispose();
	cinematic_dispose();
	hs_dispose();
	cheats_dispose();
	ui_widgets_dispose();
	editor_dispose();
	ai_dispose();
	player_effect_dispose();
	rumble_dispose();
	game_sound_dispose();
	sound_classes_dispose();
	game_engine_dispose();
	particle_systems_dispose();
	weather_particle_systems_dispose();
	effects_dispose();
	particles_dispose();
	contrails_dispose();
	players_dispose();
	decals_dispose();
	breakable_surfaces_dispose();
	structures_dispose();
	render_dispose();
	objects_dispose();
	director_dispose();
	interface_dispose();
	game_allegiance_dispose();
	game_time_dispose();
	saved_game_files_dispose();
	event_manager_dispose();
	input_abstraction_dispose();
	player_ui_dispose();
	game_state_dispose();
	telnet_console_dispose();
	transport_dispose();
	bink_playback_dispose();
	progress_bar_dispose();

	return;
}

/* port: a map's precache; refusable, a map that can't be copied into the
cache (its file missing, cut short or damaged) returns FALSE, the game as it
was, where the Xbox's took it for a damaged disc (display_error_damaged_media),
whose error stops the game for good (game_precache_new_map_refusable) */
static boolean game_precache_map(
	char *map_name,
	boolean blocking,
	boolean refusable)
{
	long map_status;
	/* port: display.loading_screen */
	unsigned long hold_milliseconds = blocking ? game_loading_screen_hold_milliseconds(map_name) : 0;
	unsigned long hold_start = system_milliseconds();

	/* port: an MCC level's own loading screen, which shows while it is
	converted (game_load: mcc_loading_begin), is the one held for the
	least time, instead of a timed screen before it (#1240) */
	if (hold_milliseconds > 0 && mcc_level_name(map_name))
	{
		mcc_loading_hold(hold_milliseconds);
		hold_milliseconds = 0;
	}

#ifdef HALO_CONSOLE_LOAD_TIMING
	if (blocking)
		map_load_timing_begin(map_name, cache_files_precache_map_loaded(map_name));
#endif
	if (!cache_files_precache_map_loaded(map_name))
	{
		if (cache_files_precache_in_progress() &&
			!cache_files_precache_is_copying_map(map_name))
		{
			if (blocking)
			{
				cache_files_precache_map_end();
			}
			else
			{
				cache_files_precache_map_queue_end();
				main_queue_map_name(map_name);
			}
		}

		if (!cache_files_precache_in_progress() &&
			!cache_files_precache_map_begin(map_name, blocking && !refusable))
		{
			/* port: an MCC level that isn't there (mcc_cache_require
			wrote why to debug.txt and queued it for the menus) is not
			waited for: nothing is being copied. The load that follows
			fails too and goes back to the menus (mcc_main_load_failed,
			or the network game's own failure) */
			if (mcc_level_name(map_name))
			{
				error(_error_silent, "mcc: %s can't be loaded; not waiting for it", map_name);
				mcc_loading_hold(0);
				return FALSE;
			}
			error(
				_error_silent,
				"shouldn't be here... map '%s' doesn't exist",
				map_name);
			/* port: (refused: the game as it was) */
			if (blocking && refusable)
				return FALSE;
			if (blocking)
			{
				match_vassert(
					"c:\\halo\\SOURCE\\game\\game.c",
					0xF9,
					FALSE,
					"read the last error message for which map failed to load");
			}
		}

		cache_files_precache_set_priority(blocking);
		if (blocking)
		{
			struct game_runtime_globals_prefix *globals = game_globals;
#ifdef HALO_MAP_LOAD_HOOKS
			/* port: the renderer's (the desktop's and Android's: port/linux/src/d3d8_shader_prep.inl; the
			Switch's: port/switch/guest/dk_shaders.c) */
			extern int d3d8_gl_map_waiting(void);
			extern float d3d8_gl_map_progress(void);
#endif

			globals->map_load_in_progress = TRUE;
			globals->loading_progress = 0.0f;
			match_assert(
				"c:\\halo\\SOURCE\\game\\game.c",
				0x105,
				cache_files_precache_in_progress() &&
					cache_files_precache_is_copying_map(map_name));
			ui_widget_load_progress_widget();
			progress_bar_begin(global_scenario_index != NONE);
#ifdef HALO_MAP_LOAD_HOOKS
			/* port: the map's shaders are compiled under the loading screen,
			which stays up for them once the map is read, for some seconds at
			most from here (port/linux/src/d3d8_shader_prep.inl, port/switch/guest/dk_shaders.c) */
			{
				extern void d3d8_gl_map_loading(const char *name);

				d3d8_gl_map_loading(map_name);
			}
#endif
			map_status = 0;
			do
			{
				/* port: (asked until it is done, then held) */
				if (!map_status)
				{
					/* port: (no copy going: nothing will finish, #1149) */
					map_status = cache_files_precache_in_progress() ?
						cache_files_precache_map_status(&game_globals->loading_progress) :
						_cached_map_file_failed;
				}
#ifdef HALO_MAP_LOAD_HOOKS
				/* port: the loading screen's progress is half the map's copy and half its shaders
				(d3d8_shader_prep.inl, port/switch/guest/dk_shaders.c), never going back, so that its light sweeps across the whole
				time it is up and not across the copy alone, then dark through the shaders' wait */
				{
					static real shown;
					real shaders = (real)d3d8_gl_map_progress();
					real progress = shaders < 0.0f ? game_globals->loading_progress :
						game_globals->loading_progress*0.5f + shaders*0.5f;

					if (game_globals->loading_progress <= 0.0f)
						shown = 0.0f;
					if (progress < shown)
						progress = shown;
					if (progress > 1.0f)
						progress = 1.0f;
					shown = progress;
					game_globals->loading_progress = progress;
				}
#endif
				/* (skipped, the load itself still runs to its end) */
				if (hold_milliseconds > 0 && loading_screen_skip_pressed())
					hold_milliseconds = 0;
				game_loading_screen_hold_progress(hold_start, hold_milliseconds, map_status != 0);
				main_pregame_render();
				main_rasterizer_throttle();
				main_present_frame();
			}
			while (!map_status ||
#ifdef HALO_MAP_LOAD_HOOKS
				(map_status == _cached_map_file_success && d3d8_gl_map_waiting()) ||
#endif
				(map_status != _cached_map_file_failed &&
					system_milliseconds() - hold_start < hold_milliseconds));

			progress_bar_end();
			ui_widgets_close_all();
			/* port: (refused, its copy ended: the cache slot is emptied as
			the copy fails) */
			if (map_status == _cached_map_file_failed && refusable)
			{
				error(_error_silent, "the copy of map '%s' into the cache failed", map_name);
				cache_files_precache_map_abandon();
				globals = game_globals;
				globals->map_load_in_progress = FALSE;
				globals->loading_progress = 0.0f;
				return FALSE;
			}
			if (map_status == _cached_map_file_failed)
				display_error_damaged_media();
			cache_files_precache_map_end();
			match_assert(
				"c:\\halo\\SOURCE\\game\\game.c",
				0x11A,
				cache_files_precache_map_loaded(map_name));
			globals = game_globals;
			globals->map_load_in_progress = FALSE;
			globals->loading_progress = 1.0f;
		}
	}
#ifdef HALO_CONSOLE_CACHE_FILES_BY_USE
	/* port: (cache_files_windows.c) */
	else if (blocking)
	{
		extern void cache_files_precache_map_used(const char *map_name);

		cache_files_precache_map_used(map_name);
		if (hold_milliseconds > 0)
			game_loading_screen_hold(hold_start, hold_milliseconds);
	}
#endif
	else if (hold_milliseconds > 0)
	{
		/* port: a map already in its cache file loads at once; the loading
		screen is still held for display.loading_screen's seconds */
		game_loading_screen_hold(hold_start, hold_milliseconds);
	}

	if (blocking)
	{
#ifdef HALO_CONSOLE_LOAD_TIMING
		map_load_timing_step("loading screen");
#endif
		match_assert(
			"c:\\halo\\SOURCE\\game\\game.c",
			0x123,
			cache_files_precache_map_loaded(map_name));
		main_save_current_solo_map(map_name);
		main_queue_map_name(NULL);
		if (cache_files_precache_in_progress())
			cache_files_precache_map_end();
		if (player_spawn_count == 1)
			player_ui_remember_player1_profile(TRUE);
	}

	return TRUE;
}

/* port: a blocking precache - a map's load - marked for Halo 3 mode, whose
level's own loading screen goes up for it and not for the lobby's precache
before it, which reads the level's header while the host's countdown runs
(halo2_mode.c) */
static boolean game_precache_map_marked(
	char *map_name,
	boolean blocking,
	boolean refusable)
{
	boolean result;

	HALO2(void halo2_mode_level_load(char const *map_name, boolean on); if (blocking) halo2_mode_level_load(map_name, TRUE);)
	result = game_precache_map(map_name, blocking, refusable);
	HALO2(if (blocking) halo2_mode_level_load(map_name, FALSE);)

	return result;
}

boolean game_precache_new_map(
	char *map_name,
	boolean blocking)
{
	return game_precache_map_marked(map_name, blocking, FALSE);
}

/* port: a map precached, blocking, as game_precache_new_map does, but a map
that can't be copied into the cache returns FALSE with nothing of the current
game disposed of (main_change_map_name, network_game_create_game_objects).
Based on work by goatbutt and the OpenH1 team. */
boolean game_precache_new_map_refusable(
	char *map_name)
{
	return game_precache_map_marked(map_name, TRUE, TRUE);
}

void game_dispose_from_old_map(
	void)
{
	/* port: the map's Lua scripts' "unload", and they close
	(port/linux/game/lua_scripting.c) */
	lua_scripting_map_unload(); SERVER_BOTS(server_bots_map_disposed();)
	/* port: and its film ends and is kept (port/linux/game/films.c) */
	{
		void film_record_game_end(void);

		film_record_game_end();
	}
#ifdef HALO_XBOX_CONSOLE
	/* port: and at its end, with the objects' peaks over it */
	{
		void xbox_memory_log_point(const char *where);

		xbox_memory_log_point("a map ending");
	}
#endif
#ifdef HALO_SWITCH_CONSOLE
	/* port: the Switch GPU may still be reading this map (port/switch/host/host_dk.c) */
	extern void halo_switch_renderer_idle(void);

	halo_switch_renderer_idle();
#endif
	rasterizer_dispose_from_old_map();
	game_state_dispose_from_old_map();
	cheats_dispose_from_old_map();
	recorded_animations_dispose_from_old_map();
	hs_dispose_from_old_map();
	cinematic_dispose_from_old_map();
	editor_dispose_from_old_map();
	ai_dispose_from_old_map();
	player_effect_dispose_from_old_map();
	rumble_dispose_from_old_map();
	point_physics_dispose_from_old_map();
	particle_systems_dispose_from_old_map();
	weather_particle_systems_dispose_from_old_map();
	decals_dispose_from_old_map();
	breakable_surfaces_dispose_from_old_map();
	structures_dispose_from_old_map();
	render_dispose_from_old_map();
	objects_dispose_from_old_map();
	director_dispose_from_old_map();
	observer_dispose_from_old_map();
	interface_dispose_from_old_map();
	players_dispose_from_old_map();
	contrails_dispose_from_old_map();
	particles_dispose_from_old_map();
	effects_dispose_from_old_map();
	game_sound_dispose_from_old_map();
	sound_classes_dispose_from_old_map();
	sound_dispose_from_old_map();
	game_allegiance_dispose_from_old_map();
	update_server_delete();
	game_engine_dispose_from_old_map();
	scenario_dispose_from_old_map();
	game_time_dispose_from_old_map();
	ui_widgets_close_all();
	ui_widgets_safe_to_load(FALSE);
	game_globals->active = FALSE;

	return;
}

void game_frame(
	real dt)
{
	real frame_dt;

	if (game_globals->players_are_double_speed)
		frame_dt = dt * 0.5f;
	else
		frame_dt = dt;

	match_assert(
		"c:\\halo\\SOURCE\\game\\game.c",
		585,
		game_globals->active);

	/* port: mods' Lua scripts' "preframe" (port/linux/game/lua_scripting.c) */
	lua_scripting_preframe();
	collision_log_begin_period(1);
	particles_update(frame_dt);
	contrails_update(frame_dt);
	particle_systems_update(frame_dt);
	widgets_update(frame_dt);
	HALO_PERF_BEGIN(_halo_perf_sound);
	game_sound_update(frame_dt);
	HALO_PERF_END(_halo_perf_sound);
	scenario_frame_update(frame_dt);
	rasterizer_frame_update(frame_dt);
	numeric_countdown_timer_update();
	collision_log_end_period();
	/* port: and their "frame" */
	lua_scripting_frame();

	return;
}

void remove_quitting_players_from_game(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long current_time;

	/* port: also in network co-op, which has no game engine. Without this a
	player who left kept their unit, and it respawned. */
	if (!game_engine_running() && !network_coop_active())
		return;

	current_time = game_time_get();
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long quit_time = player->quit_out_of_game_time;

		if (quit_time != NONE && !player->quit_out_of_game)
		{
			/* port: at its time or past it (a client's clock may jump the
			ticks it missed to the host's, game_time_set_distributed) */
			if (current_time >= quit_time)
			{
				long unit_index = player->unit_index;

				player->quit_out_of_game = TRUE;
				if (unit_index != NONE)
				{
					unit_get(unit_index);
					unit_kill_no_statistics(player->unit_index);
				}
			}
		}
	}

	return;
}

void game_set_game_variant_from_name(
	const char *name)
{
	struct game_variant variant;
	struct game_variant temporary_variant;

	variant = *game_engine_get_variant_by_name(&temporary_variant, name);
	game_set_game_variant(&variant);

	return;
}

/* ---------- private code */

/* port_config.c */
int config_boolean(char const *name);
double config_real(char const *name);

/* port: display.loading_screen (false for none) and its seconds: the least
time the original loading screen stays up when a level loads, as loading
from the Xbox's disc took, where the port's loads are over before it shows.
A campaign level on this machine alone (split screen co-op too) has its
own, and every other game (split screen multiplayer, and any game on the
network, network co-op too) the multiplayer one. This loop runs nothing of
the network, so a multiplayer game is held at most 5 seconds, far from the
15 a host waits on a silent machine (NETWORK_GAME_SERVER_CLIENT_TIMEOUT);
machines finish loading at their own times as it is. Never for the main
menu's map, a saved film, or the dedicated server and the game list's probe,
which show nothing. */
static unsigned long game_loading_screen_hold_milliseconds(
	char const *map_name)
{
	double seconds, maximum = 30.0;

	if (!config_boolean("display.loading_screen") || !_stricmp(tag_name_strip_path(map_name), "ui"))
		return 0;
	/* port: Halo 2 mode's main menu is its own map (main_load_ui_scenario), not ui: held for none either, as Halo 2
	loads its main menu between games with no wait (else three holds, one for each of its precaches, about 12 s of
	black after a network game) */
	HALO2(if (HALO2_MODE() && !_stricmp(map_name, HALO2_SHELL_MAP("levels\\ui\\ui"))) return 0;)
	/* port: nor a Halo 3 level: made as it loads, for seconds, its own screen
	up over the make (h2_loading.c), as Halo 3's was, with no wait of the disc's
	before it - held, the 4 s came before the make began, the network silent */
	HALO2(if (__extension__ ({ boolean halo3_mode_active(void); halo3_mode_active(); })) return 0;)
#ifdef HALO_GAME_BROWSER
	{ boolean dedicated_server_active(void);
	  boolean probe_active(void);
	  if (dedicated_server_active() || probe_active())
		return 0; }
#endif
	if (game_connection() == _game_connection_local)
	{
		seconds = config_real("display.loading_screen_campaign_seconds");
	}
	else if (game_connection() == _game_connection_network_client ||
		game_connection() == _game_connection_network_server)
	{
		/* (a split screen game is a network game no other machine is in) */
		seconds = config_real("display.loading_screen_multiplayer_seconds");
		maximum = 5.0;
	}
	else
	{
		return 0;
	}
	if (!(seconds > 0.0))
		return 0;

	return (unsigned long)(PIN(seconds, 0.0, maximum) * 1000.0);
}

/* while the loading screen is held, its picture moves on with the time held
as with a load's progress: the slower of the two */
static void game_loading_screen_hold_progress(
	unsigned long hold_start,
	unsigned long hold_milliseconds,
	boolean loaded)
{
	real held;

	if (hold_milliseconds == 0)
		return;
	held = (real)(system_milliseconds() - hold_start) / (real)hold_milliseconds;
	if (loaded)
		game_globals->loading_progress = 1.0f;
	game_globals->loading_progress = PIN(MIN(game_globals->loading_progress, held), 0.001f, 1.0f);
}

/* the loading screen alone, held for a map already loaded */
static void game_loading_screen_hold(
	unsigned long hold_start,
	unsigned long hold_milliseconds)
{
	game_globals->map_load_in_progress = TRUE;
	game_globals->loading_progress = 0.0f;
	ui_widget_load_progress_widget();
	progress_bar_begin(global_scenario_index != NONE);
	do
	{
		if (loading_screen_skip_pressed())
			break;
		game_loading_screen_hold_progress(hold_start, hold_milliseconds, TRUE);
		main_pregame_render();
		main_rasterizer_throttle();
		main_present_frame();
	}
	while (system_milliseconds() - hold_start < hold_milliseconds);
	progress_bar_end();
	ui_widgets_close_all();
	game_globals->map_load_in_progress = FALSE;
	game_globals->loading_progress = 1.0f;
}
