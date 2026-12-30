/*
RENDER.C

symbols in this file:
001743B0 0020:
	_render_effects (0000)
001743D0 0010:
	_render_initialize (0000)
001743E0 0010:
	_render_initialize_for_new_map (0000)
001743F0 0010:
	_render_dispose_from_old_map (0000)
00174400 0010:
	_render_dispose (0000)
00174410 0110:
	_render_nonplayer_frame (0000)
00174520 00f0:
	_render_frame_pregame (0000)
00174610 0020:
	_render_frame_present (0000)
00174630 0070:
	_render_location_visible (0000)
001746A0 0050:
	_rendered_cluster_get (0000)
001746F0 03f0:
	_render_window (0000)
00174AE0 03f0:
	_render_player_frame (0000)
00174ED0 00f0:
	_render_frame (0000)
0029F44C 001f:
	??_C@_0BP@JNDFGHKA@c?3?2halo?2SOURCE?2render?2render?4c?$AA@ (0000)
0029F470 0061:
	??_C@_0GB@NHJDHKGO@location?9?$DOcluster_index?$DO?$DN0?5?$CG?$CG?5lo@ (0000)
0029F4D8 0052:
	??_C@_0FC@DLFICDJP@rendered_cluster_index?$DO?$DN0?5?$CG?$CG?5ren@ (0000)
0029F530 0052:
	??_C@_0FC@NBMIPGBN@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F588 0051:
	??_C@_0FB@IDPOBHAJ@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F5DC 002c:
	??_C@_0CM@LKHLGDKF@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F608 002c:
	??_C@_0CM@HBCHLAAA@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F638 006d:
	??_C@_0GN@PKELCNNH@?$CBmemcmp?$CI?$CGwindow?9?$DOrender_camera?4w@ (0000)
0029F6A8 0071:
	??_C@_0HB@BCLIBPGM@?$CBmemcmp?$CI?$CGwindow?9?$DOrender_camera?4v@ (0000)
0029F720 0048:
	??_C@_0EI@NGOLLMDP@?$CD?$CD?$CD?5ERROR?5something?5is?5wrong?5wit@ (0000)
0030D4D2 0004:
	_render_contrails_enabled (0000)
	_render_particles_enabled (0001)
	_render_particle_systems_enabled (0002)
	_render_weather_particle_systems_enabled (0003)
004B8B22 0001:
	_render_invalid_fog_warning_displayed (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "render.h"
#include "render_cameras_internal.h"
#include "render_particles.h"
#include "objects.h"
#include "render_sprite.h"
#include "scenario.h"
#include "structure_bsp_definitions.h"
#include "effects/player_effects.h"
#include "structures/structure_visibility.h"
#ifdef HALO_SHADER_PREP
#include "render_enumerate.h" /* port: port/linux/game/render_enumerate.c */
#endif
#include "rasterizer.h"
#include "rasterizer/rasterizer_lights.h"
#include "profile.h"
#include "progress_bar.h"
#include "ui_widget.h"
#include "bink_playback.h"
#include "game.h"
#include "game_engine.h"
#include "interface/first_person_weapons.h"
#include "interface/interface.h"
#include "editor_stubs.h"
#include "render_debug.h"
#include "objects/object_lights_rendering.h"
#include "effects/particle_systems.h"
#include "effects/weather_particle_systems.h"
#include "main/main.h"
#include "structures/structures.h"
#include "halo_perf_log.h" /* port: console.perf_log */
#include "structure_culling.h" /* port: port/linux/game/structure_culling.c (a console's walk beside the frame) */
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "stubbs_player.h" /* port: port/linux/game/stubbs_image_effects.c */
#include "stubbs_looks.h" /* port: port/linux/game/stubbs_looks.c */
#include "opensauce_postprocess.h" /* port: port/linux/game/opensauce_postprocess.c */
#ifdef HALO_PORT_CHAT
#include "chat.h" /* port: port/linux/game/chat.c */
#endif
#ifdef HALO_DEVELOPER_FLAMES
/* port: a verified developer's blue flame (port/linux/game/developer_flames.c) */
void developer_flames_render(void);
#endif
#ifdef HALO_CONSOLE_PERFORMANCE_MODE
#include "cutscene/cinematics.h"
#endif
/* port: static transparent part links for the newly loaded model tags. */
#include "models/models.h"
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c (halo3_mode_sky_depth) */
void rasterizer_set_frustum_z(real z_near, real z_far); /* port: rasterizer_xbox.c (Halo 3 mode's sky near plane) */
#include "shield_look.h" /* port: port/linux/game/shield_look.c */

/* ---------- constants */

enum
{
	_render_target_primary = 0,
	_render_target_secondary,
};

enum
{
	_decal_layer_primary = 0,
	_decal_layer_secondary,
	_decal_layer_light,
	_decal_layer_alpha_tested,
	_decal_layer_water,
};

enum
{
	_render_planar_fog_mode_fully_fogged = 2,
};

/* ---------- macros */

#ifndef HALO_XBOX_CONSOLE
#define RASTERIZER_TARGET_RENDER_PRIMARY_WIDTH halo_screen_width()
#else
#define RASTERIZER_TARGET_RENDER_PRIMARY_WIDTH 640
#endif
#define RASTERIZER_TARGET_RENDER_PRIMARY_HEIGHT 480

/* ---------- structures */

/* ---------- prototypes */

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
/* port: how far performance mode sees, 0 for as far as the level does
(halo_console_features.h) */
real console_performance_view_distance(
	void);
#endif

static void render_nonplayer_frame(
	const struct render_window *window,
	long window_type);
static void render_window(
	short local_player_index,
	const struct render_camera *camera,
	const struct render_frustum *frustum,
	const struct render_camera *rasterizer_camera,
	const struct render_frustum *rasterizer_frustum,
	short rasterizer_target,
	boolean has_mirror);
static void render_player_frame(
	struct render_window *window,
	const point2d *screenshot_combined_index);

void render_sky(
	void);

/* ---------- globals */

struct render_globals render; HALO2(boolean h2_loading_active(void); void h2_loading_draw(real progress);)

static boolean render_invalid_fog_warning_displayed;

extern short global_screenshot_count;

boolean render_contrails_enabled = TRUE;
boolean render_particles_enabled = TRUE;
boolean render_particle_systems_enabled = TRUE;
boolean render_weather_particle_systems_enabled = TRUE;

/* port: config.toml's [tuning] knobs for the drawing (port_config.c),
read again only when the settings change (a string's lookup each frame
is dear on the consoles). Each default draws what the Xbox draws, and
none of them changes the simulation: they leave out only sprites and
passes, after the game's own bookkeeping for them (render_particles.c,
particle_systems.c, weather_particle_systems.c, render_objects.c). In a
network game they are held so that nobody sees less of the players, their
vehicles and shots, or of the cover and weather between them, than the
Xbox shows everyone. */
static struct
{
	unsigned long read_at;
	boolean network_game;
	short particle_thinning;
	/* tuning.effects: 0 "full", 1 "reduced", 2 "minimal" */
	short effects;
	real shadow_pixels;
	real cull_pixels;
	/* the passes left out now (_render_tuning_*_bit) */
	unsigned long passes_left_out;
	/* a determinism check's replay (debug.determinism: tools/test_determinism.py,
	tools/bench.py): a recorded game, alone on loopback, with nobody to be fair
	to, where the knobs go as far as in a local game so that the check covers
	everything they do */
	boolean replay;
	/* what the log last said was held in a network game: the knobs'
	values, so each is said once a value */
	long said_held;
	/* what the knobs left out since the "tuning: did" line before
	(render_tuning_count), over how many frames */
	long counts[NUMBER_OF_RENDER_TUNING_COUNTS];
	long counted_frames;
	/* the frames tuning.effects left a pass out in, by pass */
	long passes_left_out_frames[NUMBER_OF_RENDER_TUNING_PASSES];
	/* whether those frames were a network game's */
	boolean counted_network_game;
} render_tuning_globals = { (unsigned long)-1, FALSE, 1, 0, 30.0f, 0.0f, 0, FALSE, 0 };

/* (the frames a "tuning: did" line covers: 10 s at 30 frames a second) */
#define RENDER_TUNING_SAID_FRAMES 300

static char const *const render_tuning_count_names[NUMBER_OF_RENDER_TUNING_COUNTS] =
{
	"lights", "shine", "particles", "sprites", "shadows", "objects"
};

static char const *const render_tuning_pass_names[NUMBER_OF_RENDER_TUNING_PASSES] =
{
	"shine", "reflections", "grass", "decals", "weather"
};

static void render_tuning_say_counts(void);

/* the particles the Xbox draws at most, which a network game never thins
under (as display.particle_limit: particles.c's PARTICLES_NETWORK_FLOOR) */
#define RENDER_TUNING_NETWORK_PARTICLES 1024

/* ---------- public code */

/* port: [tuning]'s knobs read again when the settings changed, and held
when a network game starts or ends; a knob held says so once a value */
void render_tuning_update(
	void)
{
	extern unsigned long config_changes(void);
	extern long config_integer(const char *name);
	extern const char *config_string(const char *name);
	extern void platform_log(const char *format, ...);
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	extern boolean determinism_check_replaying(void);
#endif
	short connection = game_connection();
	boolean network_game;
	boolean changed = FALSE;

	/* (a replay playing a recording now, not a setting that only names
	one: that would lift the network game's holds by config.toml) */
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	render_tuning_globals.replay = determinism_check_replaying();
#endif
	if (render_tuning_globals.read_at != config_changes())
	{
		const char *effects;

		render_tuning_globals.read_at = config_changes();
		render_tuning_globals.particle_thinning =
			(short)PIN(config_integer("tuning.particle_thinning"), 1, 4);
		/* (one of its words, port_config.c sees to it: each starts with its
		own letter, in any case) */
		effects = config_string("tuning.effects");
		render_tuning_globals.effects =
			!effects ? 0 : (effects[0] | 0x20) == 'm' ? 2 : (effects[0] | 0x20) == 'r' ? 1 : 0;
		render_tuning_globals.shadow_pixels =
			(real)PIN(config_integer("tuning.shadow_pixels"), 30, 400);
		render_tuning_globals.cull_pixels =
			(real)PIN(config_integer("tuning.object_cull_pixels"), 0, 16);
		changed = TRUE;
	}
	network_game =
		(connection == _game_connection_network_client ||
		connection == _game_connection_network_server) &&
		!render_tuning_globals.replay;
	if (changed || network_game != render_tuning_globals.network_game)
	{
		unsigned long left_out = 0;

		render_tuning_globals.network_game = network_game;
		if (render_tuning_globals.effects >= 1)
		{
			left_out |=
				FLAG(_render_tuning_specular_bit) |
				FLAG(_render_tuning_reflections_bit) |
				FLAG(_render_tuning_detail_objects_bit);
		}
		/* (never the lens flares or contrails: render.h) */
		if (render_tuning_globals.effects >= 2)
		{
			left_out |=
				FLAG(_render_tuning_decals_bit) |
				FLAG(_render_tuning_weather_bit);
		}
		if (network_game)
		{
			/* (what can hide a player, or shows a shot or blinds: as the Xbox
			draws it for everyone) */
			unsigned long kept = left_out & (
				FLAG(_render_tuning_detail_objects_bit) |
				FLAG(_render_tuning_weather_bit));
			long held =
				(kept ? render_tuning_globals.effects : 0) |
				(render_tuning_globals.particle_thinning > 1 ? render_tuning_globals.particle_thinning << 4 : 0) |
				((long)render_tuning_globals.cull_pixels << 8);
			boolean say = held != render_tuning_globals.said_held;

			render_tuning_globals.said_held = held;
			left_out &= ~kept;
			if (kept && say)
			{
				platform_log("tuning: effects=%s draws the grass and weather in a network game",
					render_tuning_globals.effects >= 2 ? "minimal" : "reduced");
			}
			if (render_tuning_globals.particle_thinning > 1 && say)
			{
				platform_log("tuning: particle_thinning=%d thins only past the Xbox's %d particles in a network game",
					render_tuning_globals.particle_thinning, RENDER_TUNING_NETWORK_PARTICLES);
			}
			if (render_tuning_globals.cull_pixels > 0.0f && say)
			{
				platform_log("tuning: object_cull_pixels=%d leaves out only debris in a network game",
					(int)render_tuning_globals.cull_pixels);
			}
		}
		else
		{
			render_tuning_globals.said_held = 0;
		}
		render_tuning_globals.passes_left_out = left_out;
	}
	/* (a network game started or ended: the counts so far said for what
	they were, so a "tuning: did" line never mixes the menus' frames with
	the game's) */
	if (network_game != render_tuning_globals.counted_network_game)
	{
		if (render_tuning_globals.counted_frames > 0)
			render_tuning_say_counts();
		render_tuning_globals.counted_network_game = network_game;
	}
	/* (what the frame before left out, counted, and said every
	RENDER_TUNING_SAID_FRAMES frames) */
	{
		short pass;

		for (pass = 0; pass < NUMBER_OF_RENDER_TUNING_PASSES; pass++)
		{
			if (TEST_FLAG(render_tuning_globals.passes_left_out, pass))
				render_tuning_globals.passes_left_out_frames[pass]++;
		}
		if (++render_tuning_globals.counted_frames >= RENDER_TUNING_SAID_FRAMES)
			render_tuning_say_counts();
	}

	return;
}

/* port: what a knob left out this frame (_render_tuning_*_count) */
void render_tuning_count(
	short what,
	long count)
{
	if (what >= 0 && what < NUMBER_OF_RENDER_TUNING_COUNTS)
		render_tuning_globals.counts[what] += count;

	return;
}

/* port: every RENDER_TUNING_SAID_FRAMES frames, what the knobs left out, a
frame's average ("tuning: did lights=-1.2 sprites=-40.5 passes=-shine,-grass
(300 frames)"), so a player's log shows what each knob did to the scene
they played; nothing when nothing was left out */
static void render_tuning_say_counts(
	void)
{
	extern void platform_log(const char *format, ...);
	char line[256];
	size_t length = 0;
	short index;
	long frames = render_tuning_globals.counted_frames;

	line[0] = 0;
	for (index = 0; index < NUMBER_OF_RENDER_TUNING_COUNTS && length < sizeof(line); index++)
	{
		long count = render_tuning_globals.counts[index];

		if (count > 0)
		{
			length += (size_t)snprintf(line + length, sizeof(line) - length, " %s=-%.1f",
				render_tuning_count_names[index], (double)count / (double)frames);
		}
	}
	for (index = 0; index < NUMBER_OF_RENDER_TUNING_PASSES && length < sizeof(line); index++)
	{
		if (render_tuning_globals.passes_left_out_frames[index] > 0)
		{
			boolean first = !strstr(line, " passes=");

			length += (size_t)snprintf(line + length, sizeof(line) - length, "%s-%s", first ? " passes=" : ",",
				render_tuning_pass_names[index]);
		}
	}
	if (line[0])
	{
		platform_log("tuning: did%s (a frame, over %ld frames%s)", line, frames,
			render_tuning_globals.counted_network_game ? ", a network game" : "");
	}
	memset(render_tuning_globals.counts, 0, sizeof(render_tuning_globals.counts));
	memset(render_tuning_globals.passes_left_out_frames, 0, sizeof(render_tuning_globals.passes_left_out_frames));
	render_tuning_globals.counted_frames = 0;

	return;
}

/* port: whether a pass of tuning.effects (_render_tuning_*_bit) is drawn */
boolean render_tuning_draws(
	short pass)
{
	return !TEST_FLAG(render_tuning_globals.passes_left_out, pass);
}

/* port: tuning.particle_thinning for this frame's loose particles, of
which loose_particle_count are in view: one in that many drawn. In a
network game no fewer than the Xbox would draw, its most or every one
in view when there are fewer: past 1024 only */
short render_tuning_particle_thinning(
	long loose_particle_count)
{
	short thinning = render_tuning_globals.particle_thinning;

	if (render_tuning_globals.network_game)
	{
		long most = loose_particle_count / RENDER_TUNING_NETWORK_PARTICLES;

		thinning = (short)PIN(most, 1, thinning);
	}

	return thinning;
}

/* port: tuning.particle_thinning for the particle systems' particles (the
mist, steam and smoke a level and its effects hold): never in a network
game, where the Xbox draws every one */
short render_tuning_particle_system_thinning(
	void)
{
	return render_tuning_globals.network_game ? 1 : render_tuning_globals.particle_thinning;
}

/* port: whether a thinned particle is drawn, by its slot, so that each one
is drawn or not for its whole life; the slot mixed (Knuth's multiplier)
so that a burst's neighboring slots are spread over the choices */
boolean render_tuning_particle_kept(
	long particle_index,
	short thinning)
{
	unsigned long mixed;

	if (thinning <= 1)
		return TRUE;
	mixed = ((unsigned long)(particle_index & 0xFFFF) * 2654435761UL) & 0xFFFFFFFFUL;

	return (mixed >> 16) % (unsigned long)thinning == 0;
}

/* port: tuning.shadow_pixels, how big an object must look to cast a
shadow (the Xbox's OBJECT_SHADOW_MINIMUM_PIXELS, 30, by default) */
real render_tuning_shadow_pixels(
	void)
{
	return render_tuning_globals.shadow_pixels;
}

/* port: tuning.object_cull_pixels, the size an object must look to be
drawn (0: every one), and whether it may leave out an object of this type:
never a unit (a player, an AI or a vehicle) or a projectile (a shot or a
thrown grenade), and in a network game only debris (garbage): never a
weapon or equipment someone could pick up (power-ups and power weapons on
their spawns), nor a thing that could stand between players (scenery,
machines and the rest) */
real render_tuning_object_cull_pixels(
	void)
{
	return render_tuning_globals.cull_pixels;
}

boolean render_tuning_object_type_culled(
	short object_type)
{
	if (render_tuning_globals.network_game)
		return TEST_FLAG(_object_mask_garbage, object_type);

	return !TEST_FLAG(_object_mask_unit | _object_mask_projectile, object_type);
}

/* port: whether the knobs are held for a network game now (not in a
determinism check's replay): object_lights.c's light limits */
boolean render_tuning_network_game(
	void)
{
	return render_tuning_globals.network_game;
}

void render_effects(
	boolean enable)
{
	render_weather_particle_systems_enabled = enable;
	render_particle_systems_enabled = enable;
	render_particles_enabled = enable;
	render_contrails_enabled = enable;
}

void render_initialize(
	void)
{
	render_objects_initialize();
}

void render_initialize_for_new_map(
	void)
{
	/* port: preserve retail's energy-then-two-sided-glass compositing. */
	models_fix_transparent_part_links();
	render_objects_initialize_for_new_map();
#ifdef HALO_SHADER_PREP
	/* port: the new map's first frame drawn through every shader (debug.draw_every_shader:
	port/linux/game/render_enumerate.c) */
	render_enumerate_new_map();
#endif
}

void render_dispose_from_old_map(
	void)
{
	render_objects_dispose_from_old_map();
}

void render_dispose(
	void)
{
	render_objects_dispose();
}

/* port: the interface's layer over the 3D view: the HUD, and the menus,
whose 640 columns a wider screen centers (centered). The desktop builds
shift the menus while they draw (halo_screen_ui_offset); a console whose
640 pixels a 16:9 television stretches draws the interface in the stretched
picture's units (rasterizer_interface_begin), the render camera's bounds
with it, which the HUD lays itself out in */
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
static struct
{
	boolean active;
	rectangle2d viewport_bounds;
	rectangle2d window_bounds;
} render_interface;

static void render_interface_rectangle(
	rectangle2d *bounds)
{
	bounds->x0 = (short)halo_screen_interface_x(bounds->x0);
	bounds->x1 = (short)halo_screen_interface_x(bounds->x1);
}
#endif

#ifdef HALO_CONSOLE_INTERFACE_SPLIT
/* port: a console that draws the 3D picture smaller than its display and
scales it up: where a frame's interface begins, what the game draws into
the back buffer from then on goes to the display at its own resolution
(the console's halo_d3d_interface_begin; a second call in a frame does
nothing). One window only: a split screen stays in the picture. Held back
for the loading screen, whose frames are read back out of the back buffer */
void halo_d3d_interface_begin(void);
static boolean render_interface_split_held;
#endif

void render_interface_begin(
	boolean centered)
{
#ifdef HALO_CONSOLE_INTERFACE_SPLIT
	if (!render_interface_split_held && main_get_window_count() <= 1)
		halo_d3d_interface_begin();
#endif
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
	if (!render_interface.active)
	{
		render_interface.active = TRUE;
		render_interface.viewport_bounds = render.camera.viewport_bounds;
		render_interface.window_bounds = render.camera.window_bounds;
		render_interface_rectangle(&render.camera.viewport_bounds);
		render_interface_rectangle(&render.camera.window_bounds);
	}
	rasterizer_interface_begin(centered);
#elif !defined(HALO_XBOX_CONSOLE)
	if (centered)
		halo_screen_ui_offset(TRUE);
#else
	(void)centered;
#endif
}

void render_interface_end(
	boolean centered)
{
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
	rasterizer_interface_end();
	if (render_interface.active)
	{
		render.camera.viewport_bounds = render_interface.viewport_bounds;
		render.camera.window_bounds = render_interface.window_bounds;
		render_interface.active = FALSE;
	}
	(void)centered;
#elif !defined(HALO_XBOX_CONSOLE)
	if (centered)
		halo_screen_ui_offset(FALSE);
#else
	(void)centered;
#endif
}

/* the bounds a window's menus are laid out in, in the interface's units */
static void render_interface_bounds(
	rectangle2d const *bounds,
	rectangle2d *interface_bounds)
{
	*interface_bounds = *bounds;
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
	render_interface_rectangle(interface_bounds);
#endif
}

static void render_nonplayer_frame(
	const struct render_window *window,
	long window_type)
{
	struct rasterizer_window_begin_parameters parameters;

	profile_render_window_start(FALSE);
	memset(&parameters, 0, sizeof(parameters));

	render.camera = window->render_camera;
	render_camera_build_frustum(&render.camera, NULL, &render.frustum, TRUE);

	parameters.camera = window->rasterizer_camera;
	render_camera_build_frustum(&parameters.camera, NULL, &parameters.frustum, TRUE);

	parameters.rasterizer_target = _render_target_primary;
	parameters.suppress_clear = window_type == 0;
	parameters.window_index = NONE;
	rasterizer_window_begin(&parameters);

	switch (window_type)
	{
	case 0:
		/* letterbox bars and split screen dividers: laid out from the
		viewport, so not centered like the menus on a wide screen */
		render_interface_begin(FALSE);
		interface_draw_fullscreen_overlays();
		render_interface_end(FALSE);
		rasterizer_debug_draw();
		break;

	case 1:
		render_interface_begin(TRUE);
		game_engine_nonplayer_post_rasterize();
#ifdef HALO_PORT_CHAT
		/* port: the text chat's lines over the carnage report, which covers
		the players' views (port/linux/game/chat.c) */
		chat_draw_report();
#endif
		render_interface_end(TRUE);
		break;

	default:
		match_assert("c:\\halo\\SOURCE\\render\\render.c", 287, !"unreachable");
		break;
	}

	rasterizer_window_end();
	profile_render_window_end();

	return;
}

void render_frame_pregame(
	struct render_window const *window,
	struct bitmap_data *bitmap)
{
	struct rasterizer_frame_begin_parameters parameters;
	struct rasterizer_window_begin_parameters rasterizer_parameters;

	render.frame_index++;

	rasterizer_frame_begin(&parameters);
	rasterizer_windows_begin();
	profile_render_window_start(FALSE);

	memset(&rasterizer_parameters, 0, sizeof(rasterizer_parameters));

	render.camera = window->render_camera;
	render_camera_build_frustum(&render.camera, NULL, &render.frustum, TRUE);

	rasterizer_parameters.camera = window->rasterizer_camera;
	render_camera_build_frustum(&rasterizer_parameters.camera, NULL, &rasterizer_parameters.frustum, TRUE);

	rasterizer_parameters.rasterizer_target = 0;
	rasterizer_window_begin(&rasterizer_parameters);

	{
		rectangle2d bounds;

		render_interface_bounds(&window->rasterizer_camera.viewport_bounds, &bounds);
#ifdef HALO_CONSOLE_INTERFACE_SPLIT
		{
			real loading_progress;

			render_interface_split_held = game_map_loading_in_progress(&loading_progress);
		}
#endif
		render_interface_begin(TRUE);
#ifdef HALO_CONSOLE_INTERFACE_SPLIT
		render_interface_split_held = FALSE;
#endif
		/* port: (Halo 2 mode's loading screen up - a level's tags being made:
		no menu drawn, it would read the scenario being loaded) */
		HALO2(boolean h2_loading_active(void); if (!h2_loading_active()))
		render_ui_widgets(0, &bounds);
		render_interface_end(TRUE);
	}
	bink_playback_render();

	{
		real progress; HALO2(boolean h2_loading_pregame_draw(void); if (!h2_loading_pregame_draw()))
		if (game_map_loading_in_progress(&progress))
		{
			progress_bar_display(progress);
		}
	}

	rasterizer_window_end();
	profile_render_window_end();
	rasterizer_windows_end();
	rasterizer_frame_end();

	return;
}

void render_frame_present(
	const point2d *screenshot_index,
	struct bitmap_data *bitmap)
{
	rasterizer_present(bitmap, screenshot_index);

	return;
}

boolean render_location_visible(
	struct location *location)
{
	match_assert("c:\\halo\\SOURCE\\render\\render.c", 584, location->cluster_index>=0 && location->cluster_index<global_structure_bsp_get()->clusters.count);
	return TEST_FLAG(render.visible_cluster_flags[location->cluster_index>>5], location->cluster_index&31);
}

struct rendered_cluster *rendered_cluster_get(
	short rendered_cluster_index)
{
	match_assert("c:\\halo\\SOURCE\\render\\render.c", 592, rendered_cluster_index>=0 && rendered_cluster_index<render.rendered_cluster_count);
	return &render.rendered_clusters[rendered_cluster_index];
}

#ifdef HALO_CONSOLE_FILL_SAVERS
/* (the device's, d3d8_gl.c, or the console renderer's: the scene's draws
marking the pixels they colour, then the sky's draws on the others; and
whether it can) */
enum
{
	_sky_late_off,
	_sky_late_cover,
	_sky_late_sky
};

void halo_d3d_sky_late(int phase);
int halo_d3d_sky_late_supported(void);

/* (render_sky.c: the sky's two parts) */
void render_sky_lens_flares(void);
void render_sky_model(void);
void render_sky_model_in_box(void);
/* (d3d8_gl.c: the draws that follow kept to a box, the viewport's -1 to 1,
y down, or not) */
void halo_d3d_sky_box(const float *rectangle);
/* (first_person_weapons.c) */
boolean first_person_weapon_screen_box(struct render_frustum const *frustum, real *box);

/* port: the late sky (render_window), unless HALO_SKY_LATE=0 */
static boolean render_sky_late_enabled(
	void)
{
	static int enabled = -1;

	if (enabled < 0)
	{
		/* (the switch is the desktop's: a console has no environment) */
#if !(defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE))
		char const *setting = getenv("HALO_SKY_LATE");
#else
		char const *setting = NULL;
#endif

		enabled = halo_d3d_sky_late_supported() && (!setting || atoi(setting) != 0);
	}

	return enabled > 0;
}

#endif
static void render_window(
	short local_player_index,
	const struct render_camera *camera,
	const struct render_frustum *frustum,
	const struct render_camera *rasterizer_camera,
	const struct render_frustum *rasterizer_frustum,
	short rasterizer_target,
	boolean has_mirror)
{
	struct rasterizer_window_begin_parameters parameters;
	short rendered_cluster_index;
	/* port: the pass [tuning]'s tuning.effects leaves out (render_tuning_update):
	"minimal" the decals' five layers */
	boolean decals = render_tuning_draws(_render_tuning_decals_bit);

	profile_render_window_start(TRUE);
	render.scene_index++;
	memset(&parameters, 0, sizeof(parameters));

	render.local_player_index = local_player_index;
	render.camera = *camera;
	render.frustum = *frustum;
	parameters.camera = *rasterizer_camera;
	parameters.frustum = *rasterizer_frustum;
	parameters.rasterizer_target = rasterizer_target;
	parameters.has_mirror = has_mirror;
	parameters.window_index = render.window_index;
	parameters.fog = render.fog;

	HALO_PERF_RENDER_PART(_halo_perf_render_world);
	HALO_PERF_BEGIN(_halo_perf_world_visibility);
	/* port: a console's walk over the structure's surfaces may still run beside the last window's frame */
	STRUCTURE_CULLING_CONSOLE_JOIN()
	structure_visibility_compute();
	HALO_PERF_END(_halo_perf_world_visibility);
#ifdef HALO_SHADER_PREP
	/* port: a map's first frame drawn through every material's surfaces
	(port/linux/game/render_enumerate.c) */
	render_enumerate_structure();
#endif
	player_effect_get_screen_flash(local_player_index, &parameters.screen_flash);
	rasterizer_window_begin(&parameters);

	if (!bink_playback_in_progress())
	{
#ifdef HALO_CONSOLE_FILL_SAVERS
		/* port: the sky drawn after the opaque scene (the objects and the
		structure's lightmaps, which cover every pixel they colour),
		colouring only the pixels the scene left uncoloured: the device
		marks the ones it colours as they are drawn (halo_d3d_sky_late; not
		by depth: far terrain at the far plane's edge leaves the cleared 1
		too). Drawn first without depth, as the Xbox drew it, its blended
		layers were shaded under the whole scene, one to two
		screens of pixels a frame outdoors. The passes between its two places
		colour no pixel the sky is seen on, so every pixel ends as before; its
		lens flares are still queued in its first place, before
		lights_preprocess_scene submits the frame's (render_sky_lens_flares). Mirrors (the
		secondary target), and a renderer without the hook, draw it
		first. HALO_SKY_LATE=0: first, as before */
		/* port: (Halo 3 mode) its sky depth-tested is drawn first, the depth cleared after it
		(halo3_mode_sky_depth) */
		boolean sky_late = render_sky_late_enabled() && rasterizer_target == _render_target_primary && !halo3_mode_sky_depth();
#endif

		build_sprite_prepare_for_window();
#ifdef HALO_CONSOLE_FILL_SAVERS
		if (sky_late)
		{
			render_sky_lens_flares();
			halo_d3d_sky_late(_sky_late_cover);
		}
		else
#endif
		{
			/* port: (Halo 3 mode) its sky drawn with its own near plane (halo3_mode_sky_z_near).
			rasterizer_set_frustum_z writes a depth of -1..1 between its planes, but depth here is
			clipped and kept 0..1, as the scene's own projection makes it and the sky's layers read it
			back (h3_sky_layer.h): passed n f / (2f - n) for a near plane n, it makes exactly the 0..1
			form with near n and far f. Passed n itself the near plane was 2n, and every sky distance
			read from depth half its own */
			real sky_z_near = halo3_mode_sky_z_near();

			if (sky_z_near > 0.0f)
				rasterizer_set_frustum_z(
					render.camera.z_far * sky_z_near / (2.0f * render.camera.z_far - sky_z_near),
					render.camera.z_far);
			HALO_PERF_BEGIN(_halo_perf_world_sky);
			render_sky();
			if (sky_z_near > 0.0f)
				rasterizer_set_frustum_z(0.0f, 0.0f);
			/* port: (Halo 3 mode) the depth its sky wrote cleared: the scene is drawn over it */
			if (halo3_mode_sky_depth())
				rasterizer_sky_depth_clear();
			HALO_PERF_END(_halo_perf_world_sky);
		}
		HALO_PERF_RENDER_PART(_halo_perf_render_objects);
		HALO_PERF_BEGIN(_halo_perf_objects_first_person);
		first_person_weapon_render_update();
		HALO_PERF_END(_halo_perf_objects_first_person);
#ifdef HALO_CONSOLE_FILL_SAVERS
		/* port: the first-person weapon's transparent parts are drawn
		among the opaque scene, blended over the sky where nothing else is:
		inside their screen box the sky is drawn first, as before (its
		pixels marked like the scene's, so the late sky leaves them) */
		if (sky_late)
		{
			real box[4];

			if (first_person_weapon_screen_box(rasterizer_frustum, box))
			{
				float rectangle[4];

				rectangle[0] = (float)box[0];
				rectangle[1] = (float)box[1];
				rectangle[2] = (float)box[2];
				rectangle[3] = (float)box[3];
				halo_d3d_sky_box(rectangle);
				render_sky_model_in_box();
				halo_d3d_sky_box(NULL);
			}
		}
#endif
		HALO_PERF_RENDER_PART(_halo_perf_render_world);
		HALO_PERF_BEGIN(_halo_perf_world_lights_setup);
		lights_preprocess_scene();
		HALO_PERF_END(_halo_perf_world_lights_setup);
		HALO_PERF_RENDER_PART(_halo_perf_render_objects);
		HALO_PERF_BEGIN(_halo_perf_objects_models);
		HALO2_HOOK_SUN_SHADOWS_BEGIN(rasterizer_camera, rasterizer_target == _render_target_primary)
		HALO2_HOOK_SUN_SHADOWS_CAST(1)
		render_objects();
		HALO_PERF_END(_halo_perf_objects_models);
		HALO2_HOOK_SUN_SHADOWS_CAST(0)
		/* port: with OpenSauce's motion blur on, the depth the objects
		leave, for it to keep them sharp (opensauce_postprocess.c; a no-op
		otherwise) */
		if (rasterizer_target == _render_target_primary)
			opensauce_postprocess_objects_drawn(rasterizer_frustum);
#ifdef HALO_SHADER_PREP
		/* port: and through every model's parts */
		render_enumerate_models();
#endif
		HALO_PERF_RENDER_PART(_halo_perf_render_world);
		HALO_PERF_BEGIN(_halo_perf_world_structure_setup);
		/* port: the surfaces in view are read from here on: a console's walk beside the objects' draws ends */
		STRUCTURE_CULLING_CONSOLE_JOIN()
		structure_render_preprocess();
		HALO_PERF_END(_halo_perf_world_structure_setup);
		HALO2(HALO2_DRAW_LABEL("structure", NULL))
		HALO_PERF_BEGIN(_halo_perf_world_lightmaps);
		HALO2_HOOK_SUN_SHADOWS_CAST(2)
		structure_render_lightmaps();
		HALO_PERF_END(_halo_perf_world_lightmaps);
		HALO2_HOOK_SUN_SHADOWS_CAST(0)
#ifdef HALO_CONSOLE_FILL_SAVERS
		if (sky_late)
		{
			halo_d3d_sky_late(_sky_late_sky);
			render_sky_model();
			halo_d3d_sky_late(_sky_late_off);
		}
#endif
		HALO_PERF_RENDER_PART(_halo_perf_render_lens_flares);
		rasterizer_lens_flares_submit_occlusion_tests();
		HALO_PERF_RENDER_PART(_halo_perf_render_objects);
		/* port: display.ray_tracing's
		traced shadows take the projected ones' place */
		HALO2(HALO2_DRAW_LABEL("object_shadow", NULL))
		HALO_PERF_BEGIN(_halo_perf_objects_shadows);
		if (!modern_lighting_replaces_object_shadows())
			render_object_shadows();
		HALO_PERF_END(_halo_perf_objects_shadows);
		HALO_PERF_RENDER_PART(_halo_perf_render_world);
		HALO2(HALO2_DRAW_LABEL("light_diffuse", NULL))
		HALO_PERF_BEGIN(_halo_perf_world_lights);
		lights_render_diffuse();
		HALO_PERF_END(_halo_perf_world_lights);

		if (decals)
		{
			HALO_PERF_BEGIN(_halo_perf_world_decals);
			rasterizer_decals_begin(_decal_layer_light);
			for (rendered_cluster_index = 0;
				rendered_cluster_index < render.rendered_cluster_count;
				rendered_cluster_index++)
			{
				rasterizer_decals_draw(rendered_cluster_get(rendered_cluster_index)->cluster_index);
			}
			rasterizer_decals_end();
			HALO_PERF_END(_halo_perf_world_decals);
		}

		if (decals)
		{
			HALO_PERF_BEGIN(_halo_perf_world_decals);
			rasterizer_decals_begin(_decal_layer_alpha_tested);
			for (rendered_cluster_index = 0;
				rendered_cluster_index < render.rendered_cluster_count;
				rendered_cluster_index++)
			{
				rasterizer_decals_draw(rendered_cluster_get(rendered_cluster_index)->cluster_index);
			}
			rasterizer_decals_end();
			HALO_PERF_END(_halo_perf_world_decals);
		}

		HALO_PERF_BEGIN(_halo_perf_world_textures);
		structure_render_diffuse_texture();
		HALO_PERF_END(_halo_perf_world_textures);

		if (decals)
		{
			HALO_PERF_BEGIN(_halo_perf_world_decals);
			rasterizer_decals_begin(_decal_layer_primary);
			for (rendered_cluster_index = 0;
				rendered_cluster_index < render.rendered_cluster_count;
				rendered_cluster_index++)
			{
				rasterizer_decals_draw(rendered_cluster_get(rendered_cluster_index)->cluster_index);
			}
			rasterizer_decals_end();
			HALO_PERF_END(_halo_perf_world_decals);
		}

		if (decals)
		{
			HALO_PERF_BEGIN(_halo_perf_world_decals);
			rasterizer_decals_begin(_decal_layer_secondary);
			for (rendered_cluster_index = 0;
				rendered_cluster_index < render.rendered_cluster_count;
				rendered_cluster_index++)
			{
				rasterizer_decals_draw(rendered_cluster_get(rendered_cluster_index)->cluster_index);
			}
			rasterizer_decals_end();
			HALO_PERF_END(_halo_perf_world_decals);
		}

		/* port: the lighting passes over
		the opaque surfaces (port/linux/game/modern_lighting_scene.c) */
		if (rasterizer_target == _render_target_primary)
			modern_lighting_opaque(rasterizer_camera);

		/* port: (tuning.effects = "reduced" leaves the shine and the
		reflections out) */
		HALO_PERF_BEGIN(_halo_perf_world_lights);
		if (render_tuning_draws(_render_tuning_specular_bit))
			lights_render_specular();
		HALO_PERF_END(_halo_perf_world_lights);
		/* port: the view before the
		level's shine, for the traced reflections (the dynamic lights' shine,
		a muzzle flash's, is not a surface's) */
		if (rasterizer_target == _render_target_primary)
			modern_lighting_shine(rasterizer_camera);
		HALO_PERF_BEGIN(_halo_perf_world_shine);
		if (render_tuning_draws(_render_tuning_specular_bit))
			structure_render_specular_lightmaps();
		if (render_tuning_draws(_render_tuning_reflections_bit))
		{
			structure_render_reflection_lightmap_masks();
			structure_render_reflection_mirrors();
			structure_render_reflections();
		}
		HALO_PERF_END(_halo_perf_world_shine);
		if (rasterizer_target == _render_target_primary)
			modern_lighting_reflections(rasterizer_camera);
		HALO_PERF_RENDER_PART(_halo_perf_render_transparent); HALO3_HOOK_FOLIAGE(rasterizer_target == _render_target_primary);
		structure_render_transparent_geometry();
		HALO_PERF_RENDER_PART(_halo_perf_render_world);
		HALO_PERF_BEGIN(_halo_perf_world_fog);
		structure_render_fog();
		HALO_PERF_END(_halo_perf_world_fog);
		HALO_PERF_RENDER_PART(_halo_perf_render_objects);
		HALO_PERF_BEGIN(_halo_perf_objects_markers);
		game_engine_post_rasterize_objects();
		HALO_PERF_END(_halo_perf_objects_markers);
#ifndef HALO_CONSOLE_NO_FORGE
		/* port: Forge's markers (port/linux/game/forge_markers.inc) */
		{
			extern void forge_render_world(void);

			forge_render_world();
		}
#endif
		HALO_PERF_RENDER_PART(_halo_perf_render_effects);
		/* port: an OpenSauce map's post-processing before what is alpha
		blended (port/linux/game/opensauce_postprocess.c; a no-op on every
		other map) */
		if (rasterizer_target == _render_target_primary)
		{
			opensauce_postprocess_render_stage(_opensauce_pp_stage_pre_alpha_blended, rasterizer_frustum,
				rasterizer_camera->viewport_bounds.x0, rasterizer_camera->viewport_bounds.y0,
				rasterizer_camera->viewport_bounds.x1, rasterizer_camera->viewport_bounds.y1);
		}
		/* (port: the weather's sprites left out in weather_particle_systems.c,
		after its update) */
		HALO2_HOOK_EFFECTS_BEGIN(rasterizer_target == _render_target_primary);
		weather_particle_systems_render();
		render_particles();
#ifdef HALO_DEVELOPER_FLAMES
		developer_flames_render();
#endif
		particle_systems_render();
		render_contrails_normal();
#ifdef HALO_SHADER_PREP
		/* port: and every effect's (port/linux/game/render_enumerate.c) */
		render_enumerate_effects();
#endif
		HALO2_HOOK_PARTICLES_END(rasterizer_target == _render_target_primary);
		HALO_PERF_RENDER_PART(_halo_perf_render_transparent);
		rasterizer_transparent_geometry_draw(TRUE);
		HALO_PERF_RENDER_PART(_halo_perf_render_world);

		if (decals)
		{
			HALO_PERF_BEGIN(_halo_perf_world_decals);
			rasterizer_decals_begin(_decal_layer_water);
			for (rendered_cluster_index = 0;
				rendered_cluster_index < render.rendered_cluster_count;
				rendered_cluster_index++)
			{
				rasterizer_decals_draw(rendered_cluster_get(rendered_cluster_index)->cluster_index);
			}
			rasterizer_decals_end();
			HALO_PERF_END(_halo_perf_world_decals);
		}

		HALO_PERF_BEGIN(_halo_perf_world_detail_objects);
		if (render_tuning_draws(_render_tuning_detail_objects_bit))
			structure_render_detail_objects();
		HALO_PERF_END(_halo_perf_world_detail_objects);
		HALO_PERF_RENDER_PART(_halo_perf_render_transparent);
		rasterizer_transparent_geometry_draw(FALSE);
		rasterizer_transparent_geometry_stop();
		HALO_PERF_RENDER_PART(_halo_perf_render_world);
		HALO_PERF_BEGIN(_halo_perf_world_fog);
		structure_render_fog_screen();
		HALO_PERF_END(_halo_perf_world_fog);
		HALO_PERF_RENDER_PART(_halo_perf_render_lens_flares);
		HALO2(HALO2_DRAW_LABEL("lens_flare_then_post", NULL))
		rasterizer_lens_flares_draw(); HALO2_HOOK_BLOOM(rasterizer_target == _render_target_primary);
		HALO_PERF_RENDER_PART(_halo_perf_render_world);
		/* port: Stubbs mode's image effect over the 3D view
		(port/linux/game/stubbs_image_effects.c) */
		if (stubbs_mode_active())
			stubbs_image_effects_render(local_player_index);
		/* port: the 3D view tone mapped (display.hdr) and antialiased
		(display.anti_aliasing), before the HUD and menus are drawn over it */
		if (rasterizer_target == _render_target_primary)
		{
			/* (and its post-processing before the HUD) */
			opensauce_postprocess_render_stage(_opensauce_pp_stage_pre_hud, rasterizer_frustum,
				rasterizer_camera->viewport_bounds.x0, rasterizer_camera->viewport_bounds.y0,
				rasterizer_camera->viewport_bounds.x1, rasterizer_camera->viewport_bounds.y1);
			halo_screen_tone_map(
				rasterizer_camera->viewport_bounds.x0,
				rasterizer_camera->viewport_bounds.y0,
				rasterizer_camera->viewport_bounds.x1,
				rasterizer_camera->viewport_bounds.y1);
			halo_screen_anti_alias(
				rasterizer_camera->viewport_bounds.x0,
				rasterizer_camera->viewport_bounds.y0,
				rasterizer_camera->viewport_bounds.x1,
				rasterizer_camera->viewport_bounds.y1);
		}
		HALO_PERF_RENDER_PART(_halo_perf_render_hud);
		{
			rectangle2d bounds;

			/* (the HUD in the interface's units: interface_draw_screen) */
			HALO2(HALO2_DRAW_LABEL("hud", NULL))
			HALO_PERF_BEGIN(_halo_perf_hud_interface);
			interface_draw_screen();
			HALO_PERF_END(_halo_perf_hud_interface);
			HALO_PERF_BEGIN(_halo_perf_hud_flash);
			rasterizer_screen_flash();
			HALO_PERF_END(_halo_perf_hud_flash);
			/* port: an OpenSauce map's post-processing after the HUD, and after
			the menus */
			if (rasterizer_target == _render_target_primary)
			{
				opensauce_postprocess_render_stage(_opensauce_pp_stage_pre_ui, rasterizer_frustum,
					rasterizer_camera->viewport_bounds.x0, rasterizer_camera->viewport_bounds.y0,
					rasterizer_camera->viewport_bounds.x1, rasterizer_camera->viewport_bounds.y1);
			}
			HALO_PERF_BEGIN(_halo_perf_hud_widgets);
			render_interface_bounds(&rasterizer_camera->viewport_bounds, &bounds);
			render_interface_begin(TRUE);
#if !defined(HALO_CONSOLE_ANAMORPHIC_SCREEN) && !defined(HALO_XBOX_CONSOLE)
			/* port: a quarter of three or four players' split screen has its
			menus (a pause menu made for a quarter) centered in the quarter,
			not shifted by the whole screen's margin (#1419) */
			halo_screen_ui_offset_view(bounds.x1 - bounds.x0);
#endif
			render_ui_widgets(local_player_index, &bounds);
			render_interface_end(TRUE);
			HALO_PERF_END(_halo_perf_hud_widgets);
			if (rasterizer_target == _render_target_primary)
			{
				opensauce_postprocess_render_stage(_opensauce_pp_stage_post_ui, rasterizer_frustum,
					rasterizer_camera->viewport_bounds.x0, rasterizer_camera->viewport_bounds.y0,
					rasterizer_camera->viewport_bounds.x1, rasterizer_camera->viewport_bounds.y1);
			}
		}
	}

	HALO_PERF_RENDER_PART(_halo_perf_render_world);
	HALO_PERF_BEGIN(_halo_perf_world_debug);
	bink_playback_render();
	render_camera_debug_frustum(&render.camera, &render.frustum);
	render_debug();
	editor_render();
	rasterizer_debug_draw();
	HALO_PERF_END(_halo_perf_world_debug);
	rasterizer_window_end();
	HALO_PERF_RENDER_PART(_halo_perf_render_setup);
	profile_render_window_end();

	return;
}

static void render_player_frame(
	struct render_window *window,
	const point2d *screenshot_combined_index)
{
	struct render_camera *camera;
	boolean has_mirror;
	real_rectangle2d frustum_bounds;
	struct render_frustum frustum;
	struct render_frustum rasterizer_frustum;
	struct render_mirror mirror;

	camera = &window->render_camera;
	has_mirror = FALSE;

	HALO_PERF_RENDER_PART(_halo_perf_render_setup);
	structure_visibility_find_camera(camera);
	render.fog.runtime_flags = 0;
	scenario_get_atmospheric_fog(
		window->local_player_index,
		(word)render.visible_sky_index,
		&camera->position,
		&render.fog);
	structure_get_planar_fog((short)render.cluster_index, &render.fog);

	if (render.fog.atmospheric_maximum_distance != 0.0f &&
		render.visible_sky_index == NONE &&
		render.fog.planar_maximum_distance > render.fog.atmospheric_maximum_distance)
	{
		render.fog.planar_maximum_distance = render.fog.atmospheric_maximum_distance;
	}

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	/* port: performance mode sees no further than its distance, as the
	game's own thick fog does: the atmospheric fog thickens from half the
	distance to opaque at it (in the sky's fog color; black indoors, where
	the level has none), and the camera's far plane comes in to it below,
	so the level's clusters and objects past it are not drawn. Not in a
	cutscene, whose shots are framed for what is far away (a10's ship, a
	black shape in the fog) */
	{
		real distance = console_performance_view_distance();

		if (distance > 0.0f && !cinematic_in_progress() &&
			(render.fog.atmospheric_maximum_distance == 0.0f ||
			render.fog.atmospheric_maximum_distance > distance ||
			render.fog.atmospheric_maximum_density < 1.0f))
		{
			if (render.fog.atmospheric_maximum_distance == 0.0f ||
				render.fog.atmospheric_maximum_density <= 0.0f)
			{
				if (render.visible_sky_index == NONE)
				{
					render.fog.atmospheric_color.red = 0.0f;
					render.fog.atmospheric_color.green = 0.0f;
					render.fog.atmospheric_color.blue = 0.0f;
				}
				render.fog.atmospheric_minimum_distance = distance * 0.5f;
			}
			else
			{
				render.fog.atmospheric_minimum_distance = MIN(
					render.fog.atmospheric_minimum_distance,
					distance * 0.5f);
			}
			render.fog.atmospheric_maximum_distance = MIN(
				render.fog.atmospheric_maximum_distance == 0.0f ? distance : render.fog.atmospheric_maximum_distance,
				distance);
			render.fog.atmospheric_maximum_density = 1.0f;
		}
	}
#endif

	if (render.fog.atmospheric_maximum_density == 1.0f &&
		render.fog.atmospheric_maximum_distance != 0.0f)
	{
		window->render_camera.z_far = MIN(
			window->render_camera.z_far,
			render.fog.atmospheric_maximum_distance);
	}

	if (render.fog.planar_mode == _render_planar_fog_mode_fully_fogged &&
		render.fog.planar_maximum_distance != 0.0f)
	{
		window->render_camera.z_far = MIN(
			window->render_camera.z_far,
			render.fog.planar_maximum_distance);
	}

	if (window->render_camera.z_far <= window->render_camera.z_near)
	{
		if (!render_invalid_fog_warning_displayed)
		{
			error(2, "### ERROR something is wrong with the fog in the sky tag or the fog tag");
			render_invalid_fog_warning_displayed = TRUE;
		}

		window->render_camera.z_far = window->render_camera.z_near + 0.01f;
	}

	/* port: a map whose sky or fog gives the camera a near plane that is not
	a number, or so far that adding to it changes nothing (a damaged or
	foreign map's), drew nothing the retail game could have shown and halted
	the debug build at render_camera_build_frustum: the camera takes the
	game's own near and far clip distances instead */
	if (!(window->render_camera.z_near >= 0.0f) ||
		!(window->render_camera.z_far > window->render_camera.z_near))
	{
		if (!render_invalid_fog_warning_displayed)
		{
			error(2, "### ERROR the camera's near and far planes are not numbers; drawn without the fog's");
			render_invalid_fog_warning_displayed = TRUE;
		}
		window->render_camera.z_near = rasterizer_globals.near_clip_distance;
		window->render_camera.z_far = rasterizer_globals.far_clip_distance;
		if (!(window->render_camera.z_near >= 0.0f) ||
			!(window->render_camera.z_far > window->render_camera.z_near))
		{
			/* (the game's own clip distances bad too: the Xbox game's) */
			window->render_camera.z_near = 0.0625f;
			window->render_camera.z_far = 1024.0f;
		}
	}

	/* port: and the rasterizer's camera, a copy of its own (render_frame
	builds its frustum too) with the same planes: its are the clip
	distances, as they are before the fog narrows the render camera's, and
	are not allowed to stay bad when the render camera's were */
	if (!(window->rasterizer_camera.z_near >= 0.0f) ||
		!(window->rasterizer_camera.z_far > window->rasterizer_camera.z_near))
	{
		window->rasterizer_camera.z_near = window->render_camera.z_near;
		window->rasterizer_camera.z_far = window->render_camera.z_far;
	}

	match_assert(
		"c:\\halo\\SOURCE\\render\\render.c",
		187,
		!memcmp(&window->render_camera.viewport_bounds,
			&window->rasterizer_camera.viewport_bounds,
			sizeof(rectangle2d)));
	match_assert(
		"c:\\halo\\SOURCE\\render\\render.c",
		188,
		!memcmp(&window->render_camera.window_bounds,
			&window->rasterizer_camera.window_bounds,
			sizeof(rectangle2d)));

	render_camera_build_frustum_bounds(camera, &frustum_bounds);

	/* port: display.crosshair_position, the aim point drawn lower (or in the
	middle of a split screen's view): the view's bounds moved up as far, so
	the aim stays under the crosshair (crosshairs_draw moves it as much) */
	{
		real offset = first_person_aim_offset(
			window->local_player_index,
			&camera->viewport_bounds,
			&camera->window_bounds);

		if (offset != 0.0f)
		{
			real shift = 2.0f * offset / (real)(camera->window_bounds.y1 - camera->window_bounds.y0);

			frustum_bounds.y0 += shift;
			frustum_bounds.y1 += shift;
		}
	}

	if (screenshot_combined_index != NULL)
	{
		long tile_count;

		tile_count = global_screenshot_count * global_screenshot_size;
		if (tile_count > 0)
		{
			real tile_width;
			real tile_height;
			real_rectangle2d adjusted_bounds;

			tile_width = (frustum_bounds.x1 - frustum_bounds.x0) / (real)tile_count;
			tile_height = (frustum_bounds.y1 - frustum_bounds.y0) / (real)tile_count;
			adjusted_bounds.x0 =
				(real)screenshot_combined_index->x * tile_width + frustum_bounds.x0;
			adjusted_bounds.y0 =
				(real)(tile_count - screenshot_combined_index->y - 1) * tile_height + frustum_bounds.y0;
			adjusted_bounds.x1 = adjusted_bounds.x0 + tile_width;
			adjusted_bounds.y1 = adjusted_bounds.y0 + tile_height;
			frustum_bounds = adjusted_bounds;
		}
	}

	render_camera_build_frustum(camera, &frustum_bounds, &frustum, TRUE);
	render_camera_build_frustum(
		&window->rasterizer_camera,
		&frustum_bounds,
		&rasterizer_frustum,
		TRUE);

	/* port: (and no mirror's view drawn where tuning.effects leaves the
	reflections out) */
	if (main_get_window_count() == 1 && render_tuning_draws(_render_tuning_reflections_bit))
	{
		if (structure_visibility_find_mirror(camera, &frustum, &mirror))
		{
			short saved_cluster_index;
			struct render_camera mirror_camera;
			struct render_frustum mirror_frustum;

			saved_cluster_index = (short)render.cluster_index;
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 225, window->render_camera.viewport_bounds.x0==0);
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 226, window->render_camera.viewport_bounds.y0==0);
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 227, window->render_camera.viewport_bounds.x1==RASTERIZER_TARGET_RENDER_PRIMARY_WIDTH);
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 228, window->render_camera.viewport_bounds.y1==RASTERIZER_TARGET_RENDER_PRIMARY_HEIGHT);

			/* port: a Stubbs TV's screen (structure_visibility.c): the
			video camera's view is drawn into the same target, from the
			camera's own cluster, and the window is drawn as one with no
			mirror; its shader shows the view (stubbs_looks.c) */
			if (mirror.stubbs_video)
			{
				long saved_leaf_index = render.leaf_index;
				boolean saved_visible_sky_model = render.visible_sky_model;
				short saved_visible_sky_index = render.visible_sky_index;

				mirror_camera = *camera;
				stubbs_looks_video_camera(&mirror_camera);
				render_camera_build_frustum(
					&mirror_camera,
					&frustum_bounds,
					&mirror_frustum,
					TRUE);
				structure_visibility_find_camera(&mirror_camera);
				if (render.cluster_index != NONE)
				{
					rasterizer_profile_enable(FALSE);
					render_window(
						NONE,
						&mirror_camera,
						&mirror_frustum,
						&mirror_camera,
						&mirror_frustum,
						_render_target_secondary,
						FALSE);
					rasterizer_profile_enable(TRUE);
				}
				render.leaf_index = saved_leaf_index;
				render.cluster_index = saved_cluster_index;
				render.visible_sky_model = saved_visible_sky_model;
				render.visible_sky_index = saved_visible_sky_index;
			}
			else
			{
				render_camera_mirror(camera, &mirror, &mirror_camera);
				render_camera_build_frustum(
					&mirror_camera,
					&frustum_bounds,
					&mirror_frustum,
					TRUE);

				rasterizer_profile_enable(FALSE);
				render.cluster_index = mirror.cluster_index;
				render_window(
					NONE,
					&mirror_camera,
					&mirror_frustum,
					&mirror_camera,
					&mirror_frustum,
					_render_target_secondary,
					FALSE);
				render.cluster_index = saved_cluster_index;
				rasterizer_profile_enable(TRUE);
				has_mirror = TRUE;
			}
		}
	}

#ifdef HALO_SHADER_PREP
	/* port: a map's (or a structure's) first frame drawn first, unseen,
	through every shader its tags hold, in each fog (debug.draw_every_shader:
	port/linux/game/render_enumerate.c) */
	if (render_enumerate_begin())
	{
		do
		{
			render_window(
				window->local_player_index,
				camera,
				&frustum,
				&window->rasterizer_camera,
				&rasterizer_frustum,
				_render_target_primary,
				FALSE);
		}
		while (render_enumerate_next());
	}
#endif

	render_window(
		window->local_player_index,
		camera,
		&frustum,
		&window->rasterizer_camera,
		&rasterizer_frustum,
		_render_target_primary,
		has_mirror);
	/* port: Halo 2 mode's APPEARANCE screen's turning player model over the
	frame (port/linux/game/halo2/h2_menu.c) */
	HALO2(void h2_menu_model_render(struct render_camera const *camera); h2_menu_model_render(&window->rasterizer_camera);)

	return;
}

void render_frame(
	struct render_window *windoze,
	short window_count,
	const point2d *screenshot_page_index,
	const point2d *screenshot_index,
	struct bitmap_data *screenshot_bitmap,
	real time_delta_since_tick_sec)
{
	struct rasterizer_frame_begin_parameters parameters;
	short window_index;
	struct render_window *window;
	point2d screenshot_combined_index;

	render.frame_index++;
	render.time_delta_since_tick_sec = time_delta_since_tick_sec;
	memset(&parameters, 0, sizeof(parameters));
	/* port: [tuning]'s drawing knobs, for this frame */
	render_tuning_update();
	HALO_PERF_RENDER_PART(_halo_perf_render_begin);
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
	/* continuous between ticks (render_interpolation.c) */
	parameters.game_time_sec = render_interpolation_game_time_sec(game_time_get());
#else
	parameters.game_time_sec = (real)game_time_get() * (1.0f / TICKS_PER_SECOND);
#endif
	rasterizer_frame_begin(&parameters);
	shield_look_update(); /* port: the shield look, one choice for every view of the frame */
	rasterizer_windows_begin();

	for (window_index = 0; window_index < window_count; window_index++)
	{
		long window_type;

		window = &windoze[window_index];
		render.window_index = window_index;
		if (window->console_window)
		{
			window_type = 0;
		}
		else if (window->local_player_index != NONE)
		{
			if (screenshot_index != NULL && screenshot_page_index != NULL)
			{
				screenshot_combined_index.x =
					screenshot_page_index->x * global_screenshot_size + screenshot_index->x;
				screenshot_combined_index.y =
					screenshot_page_index->y * global_screenshot_size + screenshot_index->y;
			}

			render_player_frame(
				window,
				screenshot_index != NULL ? &screenshot_combined_index : NULL);
			continue;
		}
		else
		{
			window_type = 1;
		}

		HALO_PERF_RENDER_PART(_halo_perf_render_end);
		render_nonplayer_frame(window, window_type);
	}

	HALO_PERF_RENDER_PART(_halo_perf_render_end);

#ifdef HALO_CONSOLE_INTERFACE_SPLIT
	render_interface_split_held = TRUE;
#endif
	render_interface_begin(TRUE);
#ifdef HALO_CONSOLE_INTERFACE_SPLIT
	render_interface_split_held = FALSE;
#endif
	progress_bar_eachframe();
	render_interface_end(TRUE);
	rasterizer_windows_end();
	rasterizer_frame_end();
	HALO_PERF_RENDER_PART(NONE);

	return;
}

/* ---------- private code */
