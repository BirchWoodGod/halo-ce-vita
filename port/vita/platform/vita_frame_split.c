/*
VITA_FRAME_SPLIT.C

Where the game thread's frame goes (configure.py --vita-frame-split, a test
build's): the game's main loop steps, the tick's updates and the render's
passes, timed from outside the game, through the linker's --wrap of each
function the game calls from another unit (port/vita/build.py lists them),
and the time the game thread spends in the Vita's Direct3D device
(d3d8_gxm.c, vita_textures.c and the Cg translators, built with
-finstrument-functions-after-inlining in such a build), apart from the
game's own render code. HALO_FRAME_TIMING=n (env.txt) writes a frame-split
line to halo.log every n frames presented, and each thread's run time a
frame over the same frames (vita_host_threads_report). Nothing in the game is
changed; without HALO_FRAME_TIMING the wrappers only call through.

The steps nest (a tick's updates inside the tick, the render's passes
inside the render): each line gives a step's own total, and "rest" what its
parent spent outside the steps named.

With the tick beside the render (HALO_CONSOLE_TICK_OVERLAP: the game's
tick_overlap.h) the update runs on a thread of its own: its steps are
counted there (vita_frame_split_tick_thread, from vita_platform.c as it
starts) and shown on a line of their own ("frame-split tick thread": the
update and its sounds a frame); the tick's updates per tick count both
threads' ticks, and the game thread's line has the start and its wait for
the update after the present ("join").
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_host.h"


enum
{
	/* the main loop */
	_split_input,
	_split_ui,
	_split_player_control,
	_split_tick,
	_split_director,
	_split_observer,
	_split_sound,
	_split_render,
	_split_present,
	/* the tick beside the render (HALO_CONSOLE_TICK_OVERLAP): its start and
	the game thread's wait for it after the present */
	_split_overlap_start,
	_split_overlap_join,
	/* the tick's updates (game_tick) */
	_split_game_tick,
	_split_units,
	_split_ai,
	_split_effects,
	_split_objects,
	_split_players_before,
	_split_players_after,
	_split_hud,
	_split_hs,
	_split_engine,
	_split_first_person,
	_split_antennas,
	_split_player_effect,
	_split_recorded_animations,
	_split_scenario,
	_split_lua,
	_split_allegiance,
	/* the time update's work outside the ticks (game_time.c) */
	_split_interpolation_tick,
	_split_game_frame,
	_split_particles_update,
	_split_game_sound,
	/* the render's passes (render_frame) */
	_split_visibility,
	_split_sky,
	_split_lights_preprocess,
	_split_structure_preprocess,
	_split_lightmaps,
	_split_diffuse,
	_split_lights_diffuse,
	_split_specular_lightmaps,
	_split_lights_specular,
	_split_reflections,
	_split_structure_transparent,
	_split_fog,
	_split_render_objects,
	_split_shadows,
	_split_particles,
	_split_particle_systems,
	_split_weather,
	_split_contrails,
	_split_transparent,
	_split_decals,
	_split_detail_objects,
	_split_flares,
	_split_interface,
	_split_ui_widgets,
	_split_frame_begin,
	_split_frame_end,
	/* (--vita-frame-split objects) what objects_update calls, inclusive */
	_split_object_type_update,
	_split_object_damage,
	_split_unit_update,
	_split_biped_update,
	_split_vehicle_update,
	_split_weapon_update,
	_split_item_update,
	_split_projectile_update,
	_split_device_update,
	_split_garbage,
	_split_physics,
	_split_collision_vector,
	_split_node_matrices,
	_split_pool_compact,
	_split_head_position,
	_split_combined_pvs,
	_split_guide_update,
	_split_guide_process,
	_split_guide_render,
	_split_overlay_present,
	_split_font_glyph,
	_split_font_advance,
	_split_overlay_text,
	_split_overlay_text_glow,
	_split_overlay_text_width,
	_split_style_panel,
	_split_style_card,
	_split_config_string,
	/* inside the render's passes (inclusive, a line of their own) */
	_split_find_objects,
	_split_render_model,
	_split_model_draw,
	_split_first_person_draw,
	_split_widgets,
	NUMBER_OF_SPLITS
};

static const char *const split_names[NUMBER_OF_SPLITS] = {
	"input", "ui", "player_control", "tick", "director", "observer", "sound", "render", "present",
	"overlap_start", "join",
	"game_tick", "units", "ai", "effects", "objects", "players_before", "players_after", "hud", "hs", "engine",
	"first_person", "antennas", "player_effect", "recorded_animations", "scenario", "lua", "allegiance",
	"interpolation_tick", "game_frame", "particles_update", "game_sound",
	"visibility", "sky", "lights_preprocess", "structure_preprocess", "lightmaps", "diffuse", "lights_diffuse",
	"specular_lightmaps", "lights_specular", "reflections", "structure_transparent", "fog", "objects", "shadows",
	"particles", "particle_systems", "weather", "contrails", "transparent", "decals", "detail_objects", "flares",
	"interface", "ui_widgets", "frame_begin", "frame_end",
	"type_update", "damage", "unit", "biped", "vehicle", "weapon", "item", "projectile", "device", "garbage",
	"physics", "collision_vector", "node_matrices", "pool_compact", "head_position", "combined_pvs",
	"guide_update", "guide_process", "guide_render", "overlay_present", "font_glyph", "font_advance",
	"overlay_text", "overlay_text_glow", "overlay_text_width", "style_panel", "style_card", "config_string",
	"find_objects", "render_model", "model_draw", "first_person_draw", "widgets",
};

#ifdef VITA_FRAME_SPLIT_FUNCS
static void vita_frame_split_funcs_report(unsigned long frames) __attribute__((no_instrument_function));
#endif
static int split_enabled = -1;
static unsigned long split_period;
static unsigned long game_thread;
/* the tick's thread, when the tick runs beside the render: its steps are
counted apart (split_us[1]) */
static volatile unsigned long tick_thread;
static unsigned long long split_us_by_thread[2][NUMBER_OF_SPLITS];
static unsigned long split_calls_by_thread[2][NUMBER_OF_SPLITS];
#define split_us split_us_by_thread[0]
#define split_calls split_calls_by_thread[0]
static unsigned long long frames_started, frame_us_total, frame_us_worst;
static unsigned long frames;

/* the game thread's time in the Vita's Direct3D device, apart from the
render passes': the outermost instrumented function's (depth 1) */
static int d3d_depth;
static unsigned long long d3d_entered, d3d_us, d3d_us_split[NUMBER_OF_SPLITS];
static unsigned long d3d_calls;
static int current_split = -1, current_tick_split = -1;

/* the tick thread, as it starts (vita_platform.c's tick overlap hooks) */
void vita_frame_split_tick_thread(void)
{
	tick_thread = vita_host_thread_id();
}

static int split_on(void);

/* 1 on the game thread, 2 on the tick's, 0 elsewhere or off */
static int split_thread(void)
{
	unsigned long self;

	if (!split_on() && split_enabled <= 0)
		return 0;
	self = vita_host_thread_id();
	return self == game_thread ? 1 : self == tick_thread && tick_thread ? 2 : 0;
}

extern const char *halo_render_phase_names[64];
static int split_on(void)
{
	if (!halo_render_phase_names[40])
	{
		int index;

		for (index = _split_visibility; index <= _split_ui_widgets; index++)
			halo_render_phase_names[index - _split_visibility + 1] = split_names[index];
		halo_render_phase_names[40] = "water";
	}
	if (split_enabled < 0)
	{
		const char *setting = getenv("HALO_FRAME_TIMING");

		split_period = setting ? strtoul(setting, NULL, 10) : 0;
		split_enabled = split_period > 0;
		if (split_enabled)
		{
			char line[160];

			/* (the game's thread: the one that presents, from its first
			present; the wrapped config_string and the Guide's calls come
			from other threads before it) */
			snprintf(line, sizeof(line), "frame-split: on, a line every %lu frames (HALO_FRAME_TIMING)", split_period);
			vita_host_log(line);
		}
	}
	return split_enabled > 0 && vita_host_thread_id() == game_thread;
}

#define SPLIT_BEGIN(split) \
	int who = split_thread(), on = who == 1; unsigned long long started = 0; \
	int outer = who == 2 ? current_tick_split : current_split; \
	if (who) { started = vita_host_time_us(); if (on) current_split = (split); else current_tick_split = (split); \
		split_calls_by_thread[who - 1][split]++; }
#define SPLIT_END(split) \
	if (who) { split_us_by_thread[who - 1][split] += vita_host_time_us() - started; \
		if (on) current_split = outer; else current_tick_split = outer; }

/* the render pass a draw is recorded in (include/vita_render_pass.h, which
numbers the passes so: platform/vita_render_pass.c, which sets it in a build
without the frame split): halo_render_phase = the pass's split less
_split_visibility, plus 1, while it runs (the innermost pass) */
extern int halo_render_phase;
#define PHASE_ENTER(split) \
	int phase_saved = halo_render_phase; \
	if ((split) >= _split_visibility && (split) <= _split_ui_widgets) halo_render_phase = (split) - _split_visibility + 1;
#define PHASE_LEAVE() halo_render_phase = phase_saved;
#define WRAP_VOID(name, split, parameters, arguments) \
	void __real_##name parameters; \
	void __wrap_##name parameters \
	{ \
		PHASE_ENTER(split); \
		SPLIT_BEGIN(split); \
		__real_##name arguments; \
		SPLIT_END(split); \
		PHASE_LEAVE(); \
	}
#define WRAP_RESULT(type, name, split, parameters, arguments) \
	type __real_##name parameters; \
	type __wrap_##name parameters \
	{ \
		type result; \
		SPLIT_BEGIN(split); \
		result = __real_##name arguments; \
		SPLIT_END(split); \
		return result; \
	}

typedef float real;
typedef unsigned char boolean;

/* the main loop (main.c) */
WRAP_VOID(input_update, _split_input, (void), ())
WRAP_VOID(process_ui_widgets, _split_ui, (void), ())
/* (the Delta Guide and the overlay) */
WRAP_VOID(guide_update, _split_guide_update, (boolean menu_open), (menu_open))
WRAP_VOID(guide_process, _split_guide_process, (void), ())
WRAP_VOID(guide_render, _split_guide_render, (void), ())
WRAP_VOID(vita_ui_overlay_present, _split_overlay_present, (void), ())
WRAP_RESULT(float, posix_ui_font_advance, _split_font_advance, (int font, float height, unsigned int codepoint,
	unsigned int previous), (font, height, codepoint, previous))
WRAP_RESULT(float, ui_overlay_text, _split_overlay_text, (int font, float size, float x, float y, int align,
	unsigned int color, const char *text), (font, size, x, y, align, color, text))
WRAP_RESULT(float, ui_overlay_text_glow, _split_overlay_text_glow, (int font, float size, float x, float y, int align,
	unsigned int color, unsigned int glow, const char *text), (font, size, x, y, align, color, glow, text))
WRAP_RESULT(float, ui_overlay_text_width, _split_overlay_text_width, (int font, float size, const char *text),
	(font, size, text))
WRAP_VOID(ui_style_panel, _split_style_panel, (float x, float y, float width, float height, float share),
	(x, y, width, height, share))
WRAP_VOID(ui_style_card, _split_style_card, (float left, float right, float y, const char *name, const char *status,
	unsigned int color, const char *title), (left, right, y, name, status, color, title))
WRAP_RESULT(const char *, config_string, _split_config_string, (const char *name), (name))
WRAP_RESULT(boolean, player_control_update, _split_player_control, (real seconds), (seconds))
WRAP_VOID(game_time_update, _split_tick, (real seconds), (seconds))
WRAP_VOID(director_update, _split_director, (real seconds), (seconds))
WRAP_VOID(observer_update, _split_observer, (real seconds), (seconds))
WRAP_VOID(sound_render, _split_sound, (void), ())
WRAP_VOID(render_frame, _split_render, (void *windows, short count, void const *page, void const *index, void *bitmap,
	real seconds), (windows, count, page, index, bitmap, seconds))
WRAP_VOID(halo_tick_overlap_start, _split_overlap_start, (real seconds), (seconds))
WRAP_VOID(halo_tick_overlap_join, _split_overlap_join, (void), ())

/* the tick (game_time.c, game.c) */
WRAP_VOID(game_tick, _split_game_tick, (void), ())
WRAP_VOID(units_update, _split_units, (void), ())
WRAP_VOID(ai_update, _split_ai, (void), ())
WRAP_VOID(effects_update, _split_effects, (real seconds), (seconds))
WRAP_VOID(objects_update, _split_objects, (void), ())
WRAP_VOID(players_update_before_game, _split_players_before, (void), ())
WRAP_VOID(players_update_after_game, _split_players_after, (void), ())
WRAP_VOID(hud_update, _split_hud, (void), ())
WRAP_VOID(hs_update, _split_hs, (void), ())
WRAP_VOID(game_engine_update, _split_engine, (void), ())
WRAP_VOID(first_person_weapons_update, _split_first_person, (void), ())
WRAP_VOID(antennas_update, _split_antennas, (real seconds), (seconds))
WRAP_VOID(player_effect_update, _split_player_effect, (void), ())
WRAP_VOID(recorded_animations_update, _split_recorded_animations, (void), ())
WRAP_VOID(scenario_tick_update, _split_scenario, (void), ())
WRAP_VOID(lua_scripting_tick, _split_lua, (void), ())
WRAP_VOID(game_allegiance_update, _split_allegiance, (void), ())

/* the time update's other work (game_time.c, game.c) */
WRAP_VOID(render_interpolation_tick, _split_interpolation_tick, (void), ())
WRAP_VOID(game_frame, _split_game_frame, (real seconds), (seconds))
WRAP_VOID(particles_update, _split_particles_update, (real seconds), (seconds))
WRAP_VOID(game_sound_update, _split_game_sound, (real seconds), (seconds))

/* the render's passes (render.c) */
WRAP_VOID(structure_visibility_compute, _split_visibility, (void), ())
WRAP_VOID(render_sky, _split_sky, (void), ())
WRAP_VOID(lights_preprocess_scene, _split_lights_preprocess, (void), ())
WRAP_VOID(structure_render_preprocess, _split_structure_preprocess, (void), ())
WRAP_VOID(structure_render_lightmaps, _split_lightmaps, (void), ())
WRAP_VOID(structure_render_diffuse_texture, _split_diffuse, (void), ())
WRAP_VOID(lights_render_diffuse, _split_lights_diffuse, (void), ())
WRAP_VOID(structure_render_specular_lightmaps, _split_specular_lightmaps, (void), ())
WRAP_VOID(lights_render_specular, _split_lights_specular, (void), ())
WRAP_VOID(structure_render_reflections, _split_reflections, (void), ())
WRAP_VOID(structure_render_transparent_geometry, _split_structure_transparent, (void), ())
WRAP_VOID(structure_render_fog, _split_fog, (void), ())
WRAP_VOID(render_objects, _split_render_objects, (void), ())
WRAP_VOID(render_object_shadows, _split_shadows, (void), ())
WRAP_VOID(render_particles, _split_particles, (void), ())
WRAP_VOID(particle_systems_render, _split_particle_systems, (void), ())
WRAP_VOID(weather_particle_systems_render, _split_weather, (void), ())
WRAP_VOID(render_contrails_normal, _split_contrails, (void), ())
void __real_rasterizer_transparent_geometry_draw(boolean water);
void __wrap_rasterizer_transparent_geometry_draw(boolean water)
{
	PHASE_ENTER(_split_transparent);
	if (water)
		halo_render_phase = 40;
	{
		SPLIT_BEGIN(_split_transparent);
		__real_rasterizer_transparent_geometry_draw(water);
		SPLIT_END(_split_transparent);
	}
	PHASE_LEAVE();
}
WRAP_VOID(rasterizer_decals_draw, _split_decals, (short cluster), (cluster))
WRAP_VOID(structure_render_detail_objects, _split_detail_objects, (void), ())
WRAP_VOID(rasterizer_lens_flares_draw, _split_flares, (void), ())
WRAP_VOID(interface_draw_screen, _split_interface, (void), ())
WRAP_VOID(render_ui_widgets, _split_ui_widgets, (short player, void const *bounds), (player, bounds))
WRAP_VOID(rasterizer_frame_begin, _split_frame_begin, (void const *parameters), (parameters))
WRAP_VOID(rasterizer_frame_end, _split_frame_end, (void), ())
/* inside the passes */
WRAP_RESULT(short, structure_visibility_find_objects, _split_find_objects, (long *results, short maximum,
	void *first, void *next, void *sphere, void *unmarked, void *mark), (results, maximum, first, next, sphere, unmarked, mark))
WRAP_VOID(render_model, _split_render_model, (long model, real pixels, void const *nodes, char const *regions,
	void const *colors, real const *values, void const *lighting, void const *centroid, real radius, void const *effect,
	long unique, short permutation, unsigned long flags), (model, pixels, nodes, regions, colors, values, lighting, centroid,
	radius, effect, unique, permutation, flags))
WRAP_VOID(rasterizer_model_draw, _split_model_draw, (void *shader, short permutation, void const *triangles,
	long dynamic_triangles, long triangle_count, void const *vertices, long dynamic_vertices), (shader, permutation,
	triangles, dynamic_triangles, triangle_count, vertices, dynamic_vertices))
WRAP_VOID(first_person_weapon_draw, _split_first_person_draw, (void), ())
WRAP_VOID(widgets_render, _split_widgets, (long index, void const *lighting, void const *animation), (index, lighting, animation))

#ifdef VITA_FRAME_SPLIT_OBJECTS
/* what the tick's objects_update calls (objects.c, object_types.c and the
types' units) */
WRAP_RESULT(boolean, object_type_update, _split_object_type_update, (long index), (index))
WRAP_VOID(object_damage_update, _split_object_damage, (long index), (index))
WRAP_RESULT(boolean, unit_update, _split_unit_update, (long index), (index))
WRAP_RESULT(boolean, biped_update, _split_biped_update, (long index), (index))
WRAP_RESULT(boolean, vehicle_update, _split_vehicle_update, (long index), (index))
WRAP_RESULT(boolean, weapon_update, _split_weapon_update, (long index), (index))
WRAP_RESULT(boolean, item_update, _split_item_update, (long index), (index))
WRAP_RESULT(boolean, projectile_update, _split_projectile_update, (long index), (index))
WRAP_RESULT(boolean, device_update, _split_device_update, (long index), (index))
WRAP_VOID(objects_garbage_collection, _split_garbage, (void), ())
WRAP_VOID(physics_update, _split_physics, (long index, void *powered, void *mass, void const *force, void const *torque),
	(index, powered, mass, force, torque))
WRAP_RESULT(boolean, collision_test_vector, _split_collision_vector, (unsigned long flags, void const *point,
	void const *vector, long ignore, void *collision), (flags, point, vector, ignore, collision))
WRAP_VOID(object_compute_node_matrices, _split_node_matrices, (long index), (index))
WRAP_VOID(memory_pool_compact, _split_pool_compact, (void *pool), (pool))
WRAP_VOID(unit_get_head_position, _split_head_position, (long index, void *position), (index, position))
WRAP_RESULT(unsigned long const *, players_get_combined_pvs, _split_combined_pvs, (void), ())
#endif

static void split_report(void)
{
	static char line[2400];
	int n, index;
	double per = 1.0 / (double)frames / 1000.0;
	double frame = (double)frame_us_total * per;
	unsigned long long ticks = split_calls_by_thread[0][_split_game_tick] + split_calls_by_thread[1][_split_game_tick];

	n = snprintf(line, sizeof(line), "frame-split (ms/frame, %lu frames, %.1f fps, worst frame %.1f ms, %.2f ticks/frame):"
		" frame %.2f", frames, frame > 0 ? 1000.0 / frame : 0.0, (double)frame_us_worst / 1000.0,
		(double)ticks / (double)frames, frame);
	{
		unsigned long long marked = 0;

		for (index = _split_input; index <= _split_overlap_join; index++)
		{
			marked += split_us[index];
			n += snprintf(line + n, sizeof(line) - n, " | %s %.2f", split_names[index], (double)split_us[index] * per);
		}
		n += snprintf(line + n, sizeof(line) - n, " | loop rest %.2f",
			frame_us_total > marked ? (double)(frame_us_total - marked) * per : 0.0);
	}
	vita_host_log(line);

	/* the tick beside the render: the tick thread's update and sounds, a frame */
	if (tick_thread)
	{
		n = snprintf(line, sizeof(line), "frame-split tick thread (ms/frame): update %.2f | sound %.2f",
			(double)split_us_by_thread[1][_split_tick] * per, (double)split_us_by_thread[1][_split_sound] * per);
		vita_host_log(line);
		for (index = 0; index < NUMBER_OF_SPLITS; index++)
			if (index != _split_tick && index != _split_sound)
			{
				split_us[index] += split_us_by_thread[1][index];
				split_calls[index] += split_calls_by_thread[1][index];
			}
		split_us[_split_tick] += split_us_by_thread[1][_split_tick];
	}

	/* the tick's updates, per tick */
	{
		unsigned long long marked = 0;
		double per_tick = ticks ? 1.0 / (double)ticks / 1000.0 : 0.0;

		n = snprintf(line, sizeof(line), "frame-split tick (ms/tick, %llu ticks): game_tick %.2f", ticks,
			(double)split_us[_split_game_tick] * per_tick);
		for (index = _split_units; index <= _split_allegiance; index++)
		{
			marked += split_us[index];
			if (split_us[index] * 20 >= split_us[_split_game_tick] / 10 || index <= _split_objects)
				n += snprintf(line + n, sizeof(line) - n, " | %s %.2f", split_names[index], (double)split_us[index] * per_tick);
		}
		n += snprintf(line + n, sizeof(line) - n, " | tick rest %.2f | time update outside ticks %.2f ms/frame",
			split_us[_split_game_tick] > marked ? (double)(split_us[_split_game_tick] - marked) * per_tick : 0.0,
			split_us[_split_tick] > split_us[_split_game_tick] ?
				(double)(split_us[_split_tick] - split_us[_split_game_tick]) * per : 0.0);
		vita_host_log(line);
		if (split_calls[_split_object_type_update] || split_calls[_split_collision_vector])
		{
			n = snprintf(line, sizeof(line), "frame-split objects (ms/tick, inclusive; calls/tick):");
			for (index = _split_object_type_update; index <= _split_combined_pvs; index++)
				n += snprintf(line + n, sizeof(line) - n, " | %s %.2f (%.0f)", split_names[index],
					(double)split_us[index] * per_tick, ticks ? (double)split_calls[index] / (double)ticks : 0.0);
			vita_host_log(line);
		}
		n = snprintf(line, sizeof(line), "frame-split time update (ms/frame, outside the ticks):");
		for (index = _split_interpolation_tick; index <= _split_game_sound; index++)
			n += snprintf(line + n, sizeof(line) - n, " | %s %.2f", split_names[index], (double)split_us[index] * per);
		vita_host_log(line);
	}

	/* the render's passes, and the Direct3D device's share of each */
	{
		unsigned long long marked = 0, device = d3d_us_split[_split_render];

		for (index = _split_visibility; index <= _split_frame_end; index++)
			device += d3d_us_split[index];
		n = snprintf(line, sizeof(line), "frame-split render (ms/frame, [the Vita's Direct3D device's part]): render %.2f [%.2f]",
			(double)split_us[_split_render] * per, (double)device * per);
		for (index = _split_visibility; index <= _split_frame_end; index++)
		{
			marked += split_us[index];
			if (split_us[index] * per >= 0.05)
				n += snprintf(line + n, sizeof(line) - n, " | %s %.2f [%.2f]", split_names[index],
					(double)split_us[index] * per, (double)d3d_us_split[index] * per);
		}
		n += snprintf(line + n, sizeof(line) - n, " | render rest %.2f [%.2f]",
			split_us[_split_render] > marked ? (double)(split_us[_split_render] - marked) * per : 0.0,
			(double)d3d_us_split[_split_render] * per);
		vita_host_log(line);
	}

	/* inside the passes: inclusive, calls a frame, [the device's part not
	inside a deeper one] */
	n = snprintf(line, sizeof(line), "frame-split render inner (ms/frame inclusive, calls/frame, [device]):");
	for (index = _split_find_objects; index < NUMBER_OF_SPLITS; index++)
		n += snprintf(line + n, sizeof(line) - n, " | %s %.2f (%.0f) [%.2f]", split_names[index],
			(double)split_us[index] * per, frames ? (double)split_calls[index] / (double)frames : 0.0,
			(double)d3d_us_split[index] * per);
	vita_host_log(line);

	/* the device's time on the game thread, by the step it was called in */
	n = snprintf(line, sizeof(line), "frame-split d3d (ms/frame on the game thread, %.0f calls/frame): all %.2f",
		(double)d3d_calls / (double)frames, (double)d3d_us * per);
	for (index = 0; index < NUMBER_OF_SPLITS; index++)
		if (d3d_us_split[index] * per >= 0.05 && index != _split_render)
			n += snprintf(line + n, sizeof(line) - n, " | %s %.2f", split_names[index], (double)d3d_us_split[index] * per);
	vita_host_log(line);

	vita_host_threads_report(frames);
	vita_host_thread_times_report(frames);
#ifdef VITA_FRAME_SPLIT_FUNCS
	vita_frame_split_funcs_report(frames);
#endif

	memset(split_us_by_thread, 0, sizeof(split_us_by_thread));
	memset(split_calls_by_thread, 0, sizeof(split_calls_by_thread));
	memset(d3d_us_split, 0, sizeof(d3d_us_split));
	d3d_us = 0;
	d3d_calls = 0;
	frame_us_total = 0;
	frame_us_worst = 0;
	frames = 0;
}

/* the present (render.c's render_frame_present): a frame's end */
void __real_render_frame_present(void const *index, void *bitmap);
void __wrap_render_frame_present(void const *index, void *bitmap)
{
	unsigned long long now;

	if (!game_thread && (split_on(), split_enabled > 0))
	{
		game_thread = vita_host_thread_id();
		vita_host_thread_watch("game");
	}
	SPLIT_BEGIN(_split_present);
	__real_render_frame_present(index, bitmap);
	SPLIT_END(_split_present);
	if (!on)
		return;
	now = vita_host_time_us();
	if (frames_started)
	{
		unsigned long long frame = now - frames_started;

		frame_us_total += frame;
		if (frame > frame_us_worst)
			frame_us_worst = frame;
		/* (a map's load, a pause over 2 s: not a frame of the game's) */
		if (frame > 2000000ull)
		{
			frame_us_total -= frame;
			memset(split_us_by_thread, 0, sizeof(split_us_by_thread));
			memset(split_calls_by_thread, 0, sizeof(split_calls_by_thread));
			memset(d3d_us_split, 0, sizeof(d3d_us_split));
			d3d_us = 0;
			d3d_calls = 0;
			frame_us_total = 0;
			frame_us_worst = 0;
			frames = 0;
		}
		else if (++frames >= split_period)
			split_report();
	}
	frames_started = now;
}

/* -finstrument-functions-after-inlining (the Vita's Direct3D device, in a
--vita-frame-split build): the game thread's time inside it */
void __cyg_profile_func_enter(void *function, void *site) __attribute__((no_instrument_function));
void __cyg_profile_func_exit(void *function, void *site) __attribute__((no_instrument_function));

#ifdef VITA_FRAME_SPLIT_FUNCS
/* (--vita-frame-split funcs) every instrumented function's own time on the
game thread (its time less its instrumented callees'), by address; the top
40 logged with each report ("funcs:"), with this function's own address to
place the program's text (vita_frame_split_funcs_report) */
#define FUNC_SLOTS 4096
#define FUNC_DEPTH 256
static struct { void *function; unsigned long long self_us; unsigned long calls; } func_table[FUNC_SLOTS];
static struct { void *function; unsigned long long entered, children; } func_stack[FUNC_DEPTH];
static int func_depth;

static void func_add(void *function, unsigned long long self) __attribute__((no_instrument_function));
static void func_add(void *function, unsigned long long self)
{
	unsigned long slot = ((unsigned long)function >> 1) % FUNC_SLOTS, probe;

	for (probe = 0; probe < FUNC_SLOTS; probe++, slot = (slot + 1) % FUNC_SLOTS)
		if (func_table[slot].function == function || !func_table[slot].function)
		{
			func_table[slot].function = function;
			func_table[slot].self_us += self;
			func_table[slot].calls++;
			return;
		}
}

static void vita_frame_split_funcs_report(unsigned long frames) __attribute__((no_instrument_function));
static void vita_frame_split_funcs_report(unsigned long frames)
{
	char line[1600];
	int n, shown;
	unsigned long index;
	static int taken[FUNC_SLOTS];

	n = snprintf(line, sizeof(line), "funcs: base %p, us/frame self (calls/frame):", (void *)vita_frame_split_funcs_report);
	memset(taken, 0, sizeof(taken));
	for (shown = 0; shown < 40; shown++)
	{
		unsigned long best = FUNC_SLOTS;

		for (index = 0; index < FUNC_SLOTS; index++)
			if (func_table[index].function && !taken[index] &&
				(best == FUNC_SLOTS || func_table[index].self_us > func_table[best].self_us))
				best = index;
		if (best == FUNC_SLOTS)
			break;
		taken[best] = 1;
		n += snprintf(line + n, sizeof(line) - n, " %p:%.0f(%.0f)", func_table[best].function,
			(double)func_table[best].self_us / frames, (double)func_table[best].calls / frames);
		if (n > (int)sizeof(line) - 40)
			break;
	}
	vita_host_log(line);
	memset(func_table, 0, sizeof(func_table));
}
#endif

void __cyg_profile_func_enter(void *function, void *site)
{
	(void)function;
	(void)site;
	if (split_enabled <= 0 || vita_host_thread_id() != game_thread)
		return;
#ifdef VITA_FRAME_SPLIT_FUNCS
	if (func_depth < FUNC_DEPTH)
	{
		func_stack[func_depth].function = function;
		func_stack[func_depth].entered = vita_host_time_us();
		func_stack[func_depth].children = 0;
	}
	func_depth++;
	return;
#endif
	if (d3d_depth++ == 0)
	{
		d3d_entered = vita_host_time_us();
		d3d_calls++;
	}
}

void __cyg_profile_func_exit(void *function, void *site)
{
	(void)function;
	(void)site;
#ifdef VITA_FRAME_SPLIT_FUNCS
	if (split_enabled <= 0 || vita_host_thread_id() != game_thread || func_depth <= 0)
		return;
	if (--func_depth < FUNC_DEPTH)
	{
		unsigned long long spent = vita_host_time_us() - func_stack[func_depth].entered;

		func_add(func_stack[func_depth].function, spent - func_stack[func_depth].children);
		if (func_depth > 0 && func_depth - 1 < FUNC_DEPTH)
			func_stack[func_depth - 1].children += spent;
	}
	return;
#endif
	if (split_enabled <= 0 || vita_host_thread_id() != game_thread || d3d_depth <= 0)
		return;
	if (--d3d_depth == 0)
	{
		unsigned long long spent = vita_host_time_us() - d3d_entered;

		d3d_us += spent;
		if (current_split >= 0)
			d3d_us_split[current_split] += spent;
	}
}
