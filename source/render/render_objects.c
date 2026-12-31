/*
RENDER_OBJECTS.C

symbols in this file:
0017A740 00a0:
	_object_get_render_bounding_sphere (0000)
0017A7E0 0040:
	_render_objects_initialize (0000)
0017A820 0010:
	_render_objects_initialize_for_new_map (0000)
0017A830 0020:
	_render_objects_dispose_from_old_map (0000)
0017A850 0010:
	_render_objects_dispose (0000)
0017A860 0070:
	_code_0017a860 (0000)
0017A8D0 00b0:
	_code_0017a8d0 (0000)
0017A980 0060:
	_code_0017a980 (0000)
0017A9E0 0480:
	_code_0017a9e0 (0000)
0017AE60 00a0:
	_code_0017ae60 (0000)
0017AF00 00d0:
	_code_0017af00 (0000)
0017AFD0 00b0:
	_code_0017afd0 (0000)
0017B080 0100:
	_code_0017b080 (0000)
0017B180 0060:
	_code_0017b180 (0000)
0017B1E0 02d0:
	_code_0017b1e0 (0000)
0017B4B0 0320:
	_code_0017b4b0 (0000)
0017B7D0 0130:
	_code_0017b7d0 (0000)
0017B900 0050:
	_object_get_cached_render_lighting (0000)
0017B950 0270:
	_code_0017b950 (0000)
0017BBC0 0030:
	_code_0017bbc0 (0000)
0017BBF0 00c0:
	_render_objects (0000)
0017BCB0 0070:
	_render_object_shadows (0000)
0029FEB0 0016:
	??_C@_0BG@FKOKPMPP@render_object_shadows?$AA@ (0000)
0029FEC8 000f:
	??_C@_0P@LMDLJPAO@render_objects?$AA@ (0000)
0029FED8 001c:
	??_C@_0BM@HFAFBIOC@cached_object_render_states?$AA@ (0000)
0029FEF4 0027:
	??_C@_0CH@NBGGJMPB@c?3?2halo?2SOURCE?2render?2render_obj@ (0000)
0029FF1C 001c:
	??_C@_0BM@GFBNGBOK@cached?5object?5render?5states?$AA@ (0000)
0029FF38 0023:
	??_C@_0CD@FKDHABCL@MAXIMUM_RENDERED_OBJECTS?5exceede@ (0000)
0029FF5C 000c:
	??_C@_0M@EIIDIBKF@inactive?5?$CFs?$AA@ (0000)
0029FF68 0022:
	??_C@_0CC@IDEANNOJ@?$CD?$CD?$CD?5ERROR?5invalid?5modifier?5shade@ (0000)
0029FF8C 000f:
	??_C@_0P@POPICHFJ@data?9?$DOlighting?$AA@ (0000)
0029FF9C 0014:
	??_C@_0BE@MCONOJLA@parent_model_effect?$AA@ (0000)
0029FFB0 0091:
	??_C@_0JB@OHAJFPFN@state?9?$DOlighting?4point_light_indi@ (0000)
002A0044 002f:
	??_C@_0CP@MCHIMIAE@state?9?$DOdesired_lighting?4distant_@ (0000)
002A0074 0004:
	__real@4111745c (0000)
002A0078 0004:
	__real@3e428f5c (0000)
0030D588 0bf8:
	_render_shadows (0000)
004C0078 047e:
	_bss_004c0078 (0000)
	_debug_inactive_objects (047c)
*/

/* ---------- headers */

/* port: this unit reads the objects as the render's view holds them while a
tick runs beside the render (HALO_CONSOLE_RENDER_VIEW: objects.h) */
#define OBJECTS_RENDER_VIEW_UNIT

#include "cseries.h"
#include "cseries/errors.h"
#include "cseries/profile.h"
#include "memory/data.h"
#include "math/real_math.h"
#include "bitmaps/bitmaps.h"
#include "render/render.h"
#include "shield_look.h" /* port: port/linux/game/shield_look.c */
#include "camera/camera_scripting.h"
#include "editor/editor_stubs.h"
#include "rasterizer/rasterizer.h"
#include "render/render_cameras_internal.h"
#include "render/render_debug.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "objects/object_lights.h"
#include "objects/object_lights_rendering.h"
#include "objects/widgets/widgets.h"
#include "units/units.h"
#include "models/models.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "camera/director.h"
#include "cutscene/cinematics.h"
#include "tag_files/tag_files.h"
#include "saved games/game_state.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_model_types.h"
#include "halo_perf_log.h" /* port: console.perf_log */
#include "game/game_engine.h"
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "stubbs_looks.h" /* port: port/linux/game/stubbs_looks.c */
#include "ragdolls.h" /* port: display.ragdolls (port/linux/game/ragdolls.c) */
#include "console_fast_paths.h" /* port: HALO_CONSOLE_FAST_PATHS */
#include "first_person_body.h" /* port: display.first_person_legs (port/linux/game/first_person_body.c) */
#include "render/render.h"

/* ---------- constants */

enum
{
#ifndef HALO_XBOX_CONSOLE
	/* the native builds' larger render state cache (halo_port_capacity.h) */
	MAXIMUM_CACHED_OBJECT_RENDER_STATES = HALO_PORT_MAXIMUM_CACHED_OBJECT_RENDER_STATES,
#else
	MAXIMUM_CACHED_OBJECT_RENDER_STATES = 256,
#endif
	NUMBER_OF_SHADOW_VOLUME_PLANES = 6,
	MAXIMUM_OBJECT_RENDER_STATE_AGE = 1000,
	OBJECT_RENDER_STATE_LARGE_INTERVAL = 3,
	OBJECT_RENDER_STATE_SMALL_INTERVAL = 10,
};

enum
{
	_render_model_effect_type_none = 0,
	_render_model_effect_type_active_camouflage,
	_render_model_effect_type_modifier,
};

enum
{
	_render_model_shadow_bit = 1,
	_render_model_no_planar_fog_bit,
};

enum
{
	_render_planar_fog_mode_normal = 1,
};

#define OBJECT_RENDER_STATE_LARGE_PIXELS 400.f
#define OBJECT_RENDER_STATE_SMALL_PIXELS 100.f

#define OBJECT_SHADOW_MINIMUM_PIXELS 30.f
#define OBJECT_SHADOW_MINIMUM_DARKNESS 0.19f

#define OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA 0.03f
#define OBJECT_LIGHTING_MAXIMUM_SHADOW_VECTOR_DELTA 0.012f

/* ---------- macros */

#define object_render_state_get(index) \
	((struct object_render_state *)datum_get(cached_object_render_states, (index)))

/* ---------- structures */

struct object_render_data
{
	long object_index;
	struct render_lighting *lighting;
	boolean shadow;
	boolean no_planar_fog;
	word pad;
	real_matrix4x3 shadow_matrix;
	real shadow_bounding_radius;
	long unused44;
};

struct object_render_state
{
	struct datum_header header;
	long object_index;
	long refresh_frame_index;
	long render_scene_index;
	long render_frame_index;
	struct render_lighting lighting;
	struct render_lighting desired_lighting;
	real level_of_detail_pixels;
};

struct render_object_globals
{
	short rendered_object_count;
	word pad;
	long rendered_object_indices[MAXIMUM_RENDERED_OBJECTS];
};

#ifndef HALO_64BIT
typedef char render_model_effect_size_assert[
	sizeof(struct render_model_effect) == 0x28 ? 1 : -1];
typedef char object_render_data_size_assert[
	sizeof(struct object_render_data) == 0x48 ? 1 : -1];
#endif
typedef char object_render_state_size_assert[
	sizeof(struct object_render_state) == 0x100 ? 1 : -1];
#ifndef HALO_XBOX_CONSOLE
/* the native builds render up to MAXIMUM_RENDERED_OBJECTS (objects.h) */
typedef char render_object_globals_size_assert[
	sizeof(struct render_object_globals) == 4 + MAXIMUM_RENDERED_OBJECTS * sizeof(long) ? 1 : -1];
#else
typedef char render_object_globals_size_assert[
	sizeof(struct render_object_globals) == 0x404 ? 1 : -1]; HALO2(real const *h2_vehicle_render_values(long object_index, real const *values);)
#endif

/* ---------- prototypes */

static boolean object_is_first_person_camera(
	long object_index);
static void find_rendered_objects(
	void);
static real object_get_level_of_detail_pixels(
	long object_index);
/* port: whether this modifier shader's error is the first said for it */
static boolean render_object_invalid_modifier_first(
	long shader_index);
static void render_object_list(
	struct object_render_data *data,
	struct render_model_effect const *parent_model_effect,
	long object_index);
static void interpolate_real_rgb_color(
	union real_rgb_color *color,
	union real_rgb_color const *desired_color,
	real maximum_delta);
static void interpolate_real_argb_color(
	union real_argb_color *color,
	union real_argb_color const *desired_color,
	real maximum_delta);
static void interpolate_normal(
	real_vector3d *normal,
	real_vector3d const *desired_normal,
	real maximum_delta);
static boolean render_object_shadow_begin(
	struct object_render_data *data,
	real level_of_detail);
static void shadow_volume_plane_pair(
	real_vector3d const *normal,
	real_point3d const *point,
	real_plane3d *plane,
	real_plane3d *opposite_plane);
static void render_object_shadow_end(
	struct object_render_data *data);
static void object_render_state_refresh(
	long render_state_index,
	long object_index,
	real level_of_detail_pixels,
	boolean rebuild);
static long object_get_cached_render_state(
	long object_index,
	real level_of_detail_pixels);
static void render_object(
	struct object_render_data *data);
static void process_rendered_objects(
	struct object_render_data *data);

short structure_visibility_find_objects(
	long *object_indices,
	short maximum_object_count,
	long (*get_first_object_function)(long *reference_index, short cluster_index),
	long (*get_next_object_function)(long *reference_index),
	void (*get_bounding_sphere_function)(long object_index, real_point3d *center, real *radius),
	boolean (*unmarked_function)(long object_index),
	boolean (*mark_function)(long object_index));

extern boolean debug_objects;
extern short debug_rasterizer_light_count;

/* port_config.c's (port) */
int config_boolean(const char *name);
unsigned long config_changes(void);

/* ---------- globals */

boolean render_shadows = TRUE;

static struct profile_section render_objects_section =
	{ "render_objects", NONE, TRUE };
static struct profile_section render_object_shadows_section =
	{ "render_object_shadows", NONE, TRUE };

struct data_array *cached_object_render_states;

static struct render_object_globals render_object_globals = { 0 };

boolean debug_inactive_objects = FALSE;

static boolean reported_rendered_object_overflow = FALSE;

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
/* port: whether performance mode keeps the transparent parts of the level's
objects (not the sky's, nor the first-person weapon's), and how far it draws
scenery nothing can touch */
boolean console_performance_object_transparents(void);
real console_performance_decoration_distance(void);
#endif

/* ---------- public code */

/* port: display.simple_colors (off by default): in a multiplayer game
without teams, every player's biped but the viewer's own is drawn in red
(its first change color, the player's color). Only the drawing: the game's
colors are left alone */
static real_rgb_color const *render_object_change_colors(
	long object_index)
{
	static unsigned long read_at = (unsigned long)-1;
	static boolean simple_colors = FALSE;
	static real_rgb_color shown[NUMBER_OF_OBJECT_CHANGE_COLORS];
	real_rgb_color const *colors = object_get_change_colors(object_index);
	struct unit_datum *unit;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		simple_colors = config_boolean("display.simple_colors") != 0;
	}
	if (!simple_colors || !game_engine_running() || game_engine_has_teams())
		return colors;
	unit = unit_try_and_get(object_index);
	if (!unit || unit->object.type != _object_type_biped || unit->unit.player_index == NONE)
		return colors;
	if (render.local_player_index != NONE &&
		unit->unit.player_index == local_player_get_player_index(render.local_player_index))
	{
		return colors;
	}
	csmemcpy(shown, colors, sizeof(shown));
	shown[0].red = 1.0f;
	shown[0].green = 0.0f;
	shown[0].blue = 0.0f;
	return shown;
}

void render_objects_initialize(
	void)
{
	cached_object_render_states = game_state_data_new(
		"cached object render states",
		MAXIMUM_CACHED_OBJECT_RENDER_STATES,
		sizeof(struct object_render_state));
	match_assert("c:\\halo\\SOURCE\\render\\render_objects.c", 125, cached_object_render_states);

	return;
}

void render_objects_initialize_for_new_map(
	void)
{
	data_make_valid(cached_object_render_states);
#ifdef HALO_CONSOLE_FAST_PATHS
	{
		/* port: the parts kept for the last map's models (models.c) */
		void model_parts_cache_reset(void);

		model_parts_cache_reset();
	}
#endif

	return;
}

void render_objects_dispose_from_old_map(
	void)
{
	if (cached_object_render_states && cached_object_render_states->valid)
	{
		data_make_invalid(cached_object_render_states);
	}

	return;
}

void render_objects_dispose(
	void)
{
	cached_object_render_states = NULL;

	return;
}

struct render_lighting *object_get_cached_render_lighting(
	long object_index,
	real level_of_detail_pixels)
{
	static struct render_lighting lighting_storage;
	long render_state_index = object_get_cached_render_state(
		object_index,
		level_of_detail_pixels);

	if (render_state_index != NONE)
	{
		return &object_render_state_get(render_state_index)->lighting;
	}

	lights_prepare_for_object_static(object_index, &lighting_storage);
	lights_prepare_for_object_dynamic(object_index, &lighting_storage);

	return &lighting_storage;
}

void render_objects(
	void)
{
	struct object_render_data data;
	boolean first_person_pass = FALSE;

	profile_enter(render_objects_section);

	rasterizer_models_begin(FALSE);
	find_rendered_objects();
	HALO_PERF_COUNT(_halo_perf_objects, render_object_globals.rendered_object_count);

	data.shadow = FALSE;

	do
	{
		if (first_person_pass != rasterizer_debug_options.draw_first_person_weapon_first)
		{
			HALO2_HOOK_SUN_SHADOWS_CAST(0)
			HALO2(if (!(__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); }) && __extension__ ({ boolean h3_theater_hides_first_person_weapon(short); h3_theater_hides_first_person_weapon(render.local_player_index); /* port: a Halo 3 film's Theater view not the watched player's eyes: no first-person weapon drawn (port/linux/game/halo2/h3_theater.c) */ })))) first_person_weapon_draw();
			HALO2_HOOK_SUN_SHADOWS_CAST(1)
		}
		else
		{
#ifdef HALO_CONSOLE_PERFORMANCE_MODE
			boolean transparents = rasterizer_debug_options.draw_model_transparent_geometry;

			if (!console_performance_object_transparents())
			{
				rasterizer_debug_options.draw_model_transparent_geometry = FALSE;
			}
			process_rendered_objects(&data);
			rasterizer_debug_options.draw_model_transparent_geometry = transparents;
#else
			process_rendered_objects(&data);
#endif
		}

		first_person_pass = !first_person_pass;
	}
	while (first_person_pass);
	/* port: Stubbs mode's corn (port/linux/game/stubbs_vegetation.c) */
	if (stubbs_mode_active())
		stubbs_vegetation_render();

	rasterizer_models_end();

	profile_exit(render_objects_section);

	return;
}

#ifdef HALO_CONSOLE_FAST_PATHS
/* port: (console_fast_paths.h's CONSOLE_FAST_PATHS_LOD_PIXELS) the object
render_object found the level of detail pixels of, while it draws it: NONE
otherwise */
static long fast_lod_object_index = NONE;
static real fast_lod_pixels;
/* (FALSE: found for the verify only, the game reads it again) */
static boolean fast_lod_kept;

/* (only where nothing moves the object between the two reads: no tick
beside the render, or the render's view drawn, HALO_CONSOLE_RENDER_VIEW;
with a tick beside a render reading the objects live, 6 of 20904 checks
differed on the Vita) */
static boolean fast_lod_pixels_kept(
	void)
{
	if (!(console_fast_paths() & CONSOLE_FAST_PATHS_LOD_PIXELS))
		return FALSE;
#ifdef HALO_CONSOLE_TICK_OVERLAP
	if (halo_epoch_render_overlapped())
	{
#ifdef HALO_CONSOLE_RENDER_VIEW
		return halo_render_view_objects != NULL;
#else
		return FALSE;
#endif
	}
#endif
	return TRUE;
}
#endif

#ifdef HALO_CONSOLE_HANDHELD_DETAIL
/* port: display.object_shadows (halo_console_features.h), Halo CE Vita's
"Shadows" row: the objects' shadows on the level drawn, or not. Off is the
render_shadows global at 0; drawing only */
int config_boolean(const char *name);
unsigned long config_changes(void);

static boolean handheld_object_shadows(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static boolean shadows = TRUE;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		shadows = config_boolean("display.object_shadows") != 0;
	}

	return shadows;
}
#endif

void render_object_shadows(
	void)
{
	profile_enter(render_object_shadows_section);

#ifdef HALO_CONSOLE_HANDHELD_DETAIL
	if (render_shadows && handheld_object_shadows())
#else
	if (render_shadows)
#endif
	{
		struct object_render_data data;

		rasterizer_environment_shadows_begin();

		data.shadow = TRUE; HALO2({ /* port: a Halo 2 level's view casts four objects' shadows at most (h2_shadows.h) */ extern void h2_shadows_view_begin(long const *object_indices, short object_count, real (*object_pixels)(long object_index), boolean (*object_is_first_person)(long object_index)); h2_shadows_view_begin(render_object_globals.rendered_object_indices, render_object_globals.rendered_object_count, object_get_level_of_detail_pixels, object_is_first_person_camera); })
		process_rendered_objects(&data);

		rasterizer_environment_shadows_end();
	}

	profile_exit(render_object_shadows_section);

	return;
}

/* ---------- private code */

static boolean object_is_first_person_camera(
	long object_index)
{
	long unit_index = (local_player_get_player_index(render.local_player_index) == NONE)
		? NONE
		: player_get(local_player_get_player_index(render.local_player_index))->unit_index;

	HALO2(if (__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); }) && __extension__ ({ boolean h3_theater_hides(long, short, long *); h3_theater_hides(object_index, render.local_player_index, &unit_index); })) return TRUE; /* port: a Halo 3 film's Theater: the eyes of the player its view is, not the local player's unless they are his (port/linux/game/halo2/h3_theater.c) */) return (unit_index == object_index &&
		director_get_perspective(render.local_player_index) ==
			_director_perspective_first_person) ||
		scripted_camera_object_is_first_person_camera(object_index);
}

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: the clusters' objects as the last update left them, for the render
while a tick runs beside it (port/linux/include/tick_overlap.h): the tick
takes a moving object out of its clusters and puts it back every tick, and
a walk of the live lists then missed it (the object flickered) */
static long render_cluster_get_first_collideable_object(long *iterator, short cluster_index)
{
	return halo_tick_overlap_list_first(_tick_overlap_list_collideable, iterator, cluster_index);
}

static long render_cluster_get_next_collideable_object(long *iterator)
{
	return halo_tick_overlap_list_next(_tick_overlap_list_collideable, iterator);
}

static long render_cluster_get_first_noncollideable_object(long *iterator, short cluster_index)
{
	return halo_tick_overlap_list_first(_tick_overlap_list_noncollideable, iterator, cluster_index);
}

static long render_cluster_get_next_noncollideable_object(long *iterator)
{
	return halo_tick_overlap_list_next(_tick_overlap_list_noncollideable, iterator);
}
#endif

static void find_rendered_objects(
	void)
{
#ifdef HALO_CONSOLE_TICK_OVERLAP
	boolean lists = halo_tick_overlap_lists_active(_tick_overlap_list_collideable) &&
		halo_tick_overlap_lists_active(_tick_overlap_list_noncollideable);
#endif

	object_marker_begin();

	render_object_globals.rendered_object_count = structure_visibility_find_objects(
		render_object_globals.rendered_object_indices,
		MAXIMUM_RENDERED_OBJECTS,
#ifdef HALO_CONSOLE_TICK_OVERLAP
		lists ? render_cluster_get_first_collideable_object : cluster_get_first_collideable_object,
		lists ? render_cluster_get_next_collideable_object : cluster_get_next_collideable_object,
#else
		cluster_get_first_collideable_object,
		cluster_get_next_collideable_object,
#endif
		object_get_render_bounding_sphere,
		object_unmarked_function,
		object_mark_function);

	render_object_globals.rendered_object_count += structure_visibility_find_objects(
		&render_object_globals.rendered_object_indices[
			render_object_globals.rendered_object_count],
		MAXIMUM_RENDERED_OBJECTS - render_object_globals.rendered_object_count,
#ifdef HALO_CONSOLE_TICK_OVERLAP
		lists ? render_cluster_get_first_noncollideable_object : cluster_get_first_noncollideable_object,
		lists ? render_cluster_get_next_noncollideable_object : cluster_get_next_noncollideable_object,
#else
		cluster_get_first_noncollideable_object,
		cluster_get_next_noncollideable_object,
#endif
		object_get_render_bounding_sphere,
		object_unmarked_function,
		object_mark_function); HALO2({ extern short h3_outside_objects_find(long *result, short maximum, boolean (*unmarked)(long object_index), boolean (*mark)(long object_index)); render_object_globals.rendered_object_count += h3_outside_objects_find(&render_object_globals.rendered_object_indices[render_object_globals.rendered_object_count], MAXIMUM_RENDERED_OBJECTS - render_object_globals.rendered_object_count, object_unmarked_function, object_mark_function); })

#ifdef HALO_PORT_RAGDOLLS
	/* port: the dead bodies' ragdolls, found in the clusters they lie in,
	wherever the game has their bodies (port/linux/game/ragdolls.c) */
	render_object_globals.rendered_object_count += ragdolls_find_rendered(
		&render_object_globals.rendered_object_indices[render_object_globals.rendered_object_count],
		MAXIMUM_RENDERED_OBJECTS - render_object_globals.rendered_object_count,
		object_unmarked_function,
		object_mark_function);
#endif

	object_marker_end();
	HALO2({ /* port: a Halo 2 level's scripts' hidden objects (object_hide, h2_scripts.c) left out, and what they carry */ extern boolean h2_scripts_object_hidden(long object_index); short from, to; for (from = 0, to = 0; from < render_object_globals.rendered_object_count; from++) if (!h2_scripts_object_hidden(render_object_globals.rendered_object_indices[from])) render_object_globals.rendered_object_indices[to++] = render_object_globals.rendered_object_indices[from]; render_object_globals.rendered_object_count = to; })

	if (render_object_globals.rendered_object_count == MAXIMUM_RENDERED_OBJECTS &&
		!reported_rendered_object_overflow)
	{
		error(_error_silent, "MAXIMUM_RENDERED_OBJECTS exceeded.");
		reported_rendered_object_overflow = TRUE;
	}

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	/* port: scenery nothing can touch, as plants, not drawn past a distance */
	{
		real distance = console_performance_decoration_distance();

		if (distance > 0.f)
		{
			short i, kept = 0;

			for (i = 0; i < render_object_globals.rendered_object_count; i++)
			{
				long object_index = render_object_globals.rendered_object_indices[i];
				struct object_datum *object = object_get(object_index);

				if (!TEST_FLAG(_object_mask_scenery, object->object.type) ||
					object_definition_get(object->definition_index)->object.collision_model.index != NONE ||
					distance_squared3d(&object->object.bounding_sphere_center, &render.camera.position) <
						distance * distance)
				{
					render_object_globals.rendered_object_indices[kept++] = object_index;
				}
			}
			render_object_globals.rendered_object_count = kept;
		}
	}
#endif

	/* port: tuning.object_cull_pixels, the objects that look smaller than
	it left out here, before they are lit or cast a shadow: never one with
	something attached (a player's weapon, a flag), the camera's own, a unit
	or a projectile, and in a network game only debris
	(render_tuning_object_type_culled).
	0, the default, keeps every one, as the Xbox */
	{
		real cull_pixels = render_tuning_object_cull_pixels();

		if (cull_pixels > 0.f)
		{
			short i, kept = 0;

			for (i = 0; i < render_object_globals.rendered_object_count; i++)
			{
				long object_index = render_object_globals.rendered_object_indices[i];
				struct object_datum *object = object_get(object_index);

				if (object->object.first_child_object_index != NONE ||
					object->object.first_widget_index != NONE ||
					!render_tuning_object_type_culled(object->object.type) ||
					object_is_first_person_camera(object_index) ||
					object_get_level_of_detail_pixels(object_index) >= cull_pixels)
				{
					render_object_globals.rendered_object_indices[kept++] = object_index;
				}
			}
			render_tuning_count(_render_tuning_objects_count,
				render_object_globals.rendered_object_count - kept);
			render_object_globals.rendered_object_count = kept;
		}
	}

	return;
}

/* port: display.lod_by_distance (on by default): models pick their level
of detail by their straight-line distance from the camera
(object_get_level_of_detail_pixels). Not in the modes that keep the
original Xbox's look, Halo CE+ Xbox's and Stubbs' (game.pack_menus): there
it is the Xbox's, by the depth in the view */
static boolean render_object_lod_by_distance(
	void)
{
	extern char const *map_pack_menus(void);
	static unsigned long read_at = (unsigned long)-1;
	static boolean lod_by_distance = TRUE;

	if (read_at != config_changes())
	{
		char const *pack = map_pack_menus();

		read_at = config_changes();
		lod_by_distance = config_boolean("display.lod_by_distance") != 0 &&
			!(pack && (!_stricmp(pack, "cex") || !_stricmp(pack, "stubbs")));
	}
	return lod_by_distance;
}

static real object_get_level_of_detail_pixels(
	long object_index)
{
	real_point3d center;
	real radius;

	if (cinematic_in_progress() &&
		TEST_FLAG(object_get(object_index)->object.flags, _object_movie_star_bit))
	{
		return REAL_MAX;
	}

	object_get_bounding_sphere(object_index, &center, &radius);
#ifdef HALO_CONSOLE_RENDER_VIEW
	/* port: (HALO_RENDER_VIEW_VERIFY=1) did the tick move the object under
	the render? The live sphere against the view's, whichever is drawn */
	if (halo_epoch_render_overlapped() && halo_render_view_verifying())
	{
		struct object_header_datum *header = object_header_try_and_get(object_index);

		if (header && header->datum)
		{
			/* (the view made for this frame, drawn or not: AB) */
			struct object_datum const *view = halo_render_view_census_object(object_index);
			struct object_datum const *live = header->datum;

			if (view)
			{
				halo_render_view_counted(
					csmemcmp(&view->object.bounding_sphere_center, &live->object.bounding_sphere_center,
						sizeof(real_point3d)) != 0 ||
					csmemcmp(&view->object.bounding_sphere_radius, &live->object.bounding_sphere_radius,
						sizeof(real)) != 0);
			}
		}
	}
#endif

	/* port: display.lod_by_distance: the size from the straight-line
	distance to the bounding sphere's center, not from its depth in the view
	(render_frustum_sphere_diameter_in_pixels), which is less than the
	distance towards the edges of the screen: there objects counted as
	bigger, so their levels of detail changed, and small ones showed and
	hid, as the camera turned in place. Visibility still culls with the
	frustum; only the drawing changes, never the game.
	Based on Halo 1 Unlimited by Llama Juice (AnthonyChester3D), CC0,
	commit f7050227. */
	if (render_object_lod_by_distance())
	{
		real distance = distance3d(&render.camera.position, &center);

		return (render.frustum.projection_world_to_screen.j / MAX(distance, 0.1f)) * radius * 2.0f;
	}

	return render_frustum_sphere_diameter_in_pixels(&render.frustum, &center, radius);
}

/* port: the modifier shaders render_object_list found not to be ones, each
said once: the first time, TRUE (a map's few; past the list's size, each is
said again) */
static boolean render_object_invalid_modifier_first(
	long shader_index)
{
	static long said[32];
	static short said_count = 0;
	short index;

	for (index = 0; index < said_count; index++)
	{
		if (said[index] == shader_index)
			return FALSE;
	}
	if (said_count < (short)NUMBEROF(said))
		said[said_count++] = shader_index;
	return TRUE;
}

static void render_object_list(
	struct object_render_data *data,
	struct render_model_effect const *parent_model_effect,
	long object_index)
{
	while (object_index != NONE)
	{
		struct object_datum *object = object_get(object_index);
		short region_count; /* port: the regions an object's permutations cover */
		/* port: display.first_person_legs: the view's own unit drawn as its
		body below the view (its legs and lower torso), without what it
		holds; its shadow whole (port/linux/game/first_person_body.c) */
		boolean first_person_body = FALSE;

		if (!render.camera.mirrored && object_is_first_person_camera(object_index))
		{
			first_person_body = first_person_body_shown(object_index);
		}

		if (!object_is_first_person_camera(object_index) || render.camera.mirrored || first_person_body)
		{
			struct render_model_effect model_effect;

			if (!data->shadow)
			{
				match_assert(
					"c:\\halo\\SOURCE\\render\\render_objects.c",
					390,
					parent_model_effect);

				model_effect = *parent_model_effect;

				/* a modifier effect is not inherited by an object's children */
				if (parent_model_effect->type == _render_model_effect_type_modifier)
				{
					model_effect.type = _render_model_effect_type_none;
					model_effect.modifier_shader = NULL;
					model_effect.modifier_animation.values = NULL;
					model_effect.modifier_animation.colors = NULL;
				}
				else
				{
					/* January copies the parent effect again on this path (a second block copy in
					   both the PC and Xbox builds) */
					model_effect = *parent_model_effect;
				}
			}

			/* (port: nor a melee-only Bomb game's unseen fists,
			game_engine_bomb.c) */
			if (!TEST_FLAG(object->object.flags, _object_invisible_bit)
#ifdef HALO_GAME_BROWSER
				&& !game_engine_bomb_hides_weapon(object->definition_index)
#endif
				)
			{
				struct object_definition *definition =
					object_definition_get(object->definition_index);
#ifdef HALO_CONSOLE_FAST_PATHS
				/* port: the value render_object found for this object a moment
				ago, nothing it depends on changed since (console_fast_paths.h) */
				real level_of_detail_pixels = object_index == fast_lod_object_index && fast_lod_kept ?
					fast_lod_pixels : object_get_level_of_detail_pixels(object_index);

				if (object_index == fast_lod_object_index &&
					(console_fast_paths() & CONSOLE_FAST_PATHS_VERIFY))
				{
					real checked = fast_lod_kept ? object_get_level_of_detail_pixels(object_index) :
						level_of_detail_pixels;
					int same = !csmemcmp(&checked, &fast_lod_pixels, sizeof(checked));

					/* (not kept: the render reads the objects live beside a
					tick, and the check counts how often the two reads differ) */
					if (fast_lod_kept)
						console_fast_paths_checked(CONSOLE_FAST_PATHS_LOD_PIXELS, same);
#ifdef HALO_CONSOLE_RENDER_VIEW
					else
						halo_render_view_lod_checked(same);
#endif
				}
#else
				real level_of_detail_pixels = object_get_level_of_detail_pixels(object_index);
#endif

				match_assert(
					"c:\\halo\\SOURCE\\render\\render_objects.c",
					415,
					data->lighting);

				if (!data->shadow)
				{
					if (definition->object.modifier_shader.index != NONE)
					{
						model_effect.modifier_shader = shader_definition_get(
							definition->object.modifier_shader.index);
						if (shader_type_is_valid_for_modifier(
							model_effect.modifier_shader->base.type))
						{
							model_effect.modifier_animation.colors =
								object_get_change_colors(object_index);
							model_effect.modifier_animation.values =
								object_get_function_values(object_index);
							/* port: a player's stock shield as display.shield_look
							draws it (port/linux/game/shield_look.c) */
							shield_look_apply(object_index, definition->object.model.index,
								object_get_node_matrices(object_index), &model_effect);
						}
						else
						{
							/* port: said once for each shader, with its name, its
							type and the object's: said on every object each
							frame, it filled debug.txt with a thousand lines every
							few seconds in MCC Workshop campaigns (#2616) */
							if (render_object_invalid_modifier_first(definition->object.modifier_shader.index))
							{
								error(
									_error_silent,
									"### ERROR invalid modifier shader %s (type %d) on %s: drawn without it",
									tag_get_name(definition->object.modifier_shader.index),
									model_effect.modifier_shader->base.type,
									tag_get_name(object->definition_index));
							}
							model_effect.modifier_shader = NULL;
						}
					}

					if (TEST_FLAG(_object_mask_unit, object->object.type))
					{
						/* port: between the last two ticks, as the unit is
						drawn (render_interpolation.c) */
						real super_amount;
						real active_camouflage = unit_get_drawn_camouflage(object_index, &super_amount);

						if (active_camouflage > 0.f)
						{
							model_effect.type =
								_render_model_effect_type_active_camouflage;
							model_effect.source_object_index = object_index;
							model_effect.source_object_centroid =
								object->object.bounding_sphere_center;
							model_effect.intensity = active_camouflage;
							model_effect.parameter = super_amount;
						}
					} HALO2(if (object->object.shield_vitality > 1.f && TEST_FLAG(_object_mask_unit, object->object.type)) { extern long h2_bipeds_overshield_shader(long definition_index); extern void h2_bipeds_overshield_colour(float amount, float colour[3]); static real_rgb_color overshield_colors[32][4]; static real overshield_values[32][4]; static long overshield_slot = 0; long shader_index = h2_bipeds_overshield_shader(object->definition_index); if (shader_index != NONE) { long slot = overshield_slot++ & 31; float colour[3]; real camouflage = unit_get(object_index)->unit.active_camouflage; h2_bipeds_overshield_colour((object->object.shield_vitality - 1.f) * 0.5f, colour); overshield_colors[slot][0].red = colour[0]; overshield_colors[slot][0].green = colour[1]; overshield_colors[slot][0].blue = colour[2]; overshield_values[slot][0] = PIN(1.f - camouflage + 0.25f, 0.f, 1.f); overshield_values[slot][1] = overshield_values[slot][2] = overshield_values[slot][3] = 0.f; model_effect.modifier_shader = shader_definition_get(shader_index); model_effect.modifier_animation.colors = overshield_colors[slot]; model_effect.modifier_animation.values = overshield_values[slot]; } }) HALO2(if (model_effect.modifier_shader && TEST_FLAG(_object_mask_unit, object->object.type)) { extern boolean h3_gameplay_shield_look(void const *, real, long, real const *, real *, real *); static real_rgb_color shield_colors[32][4]; static real shield_values[32][4]; static long shield_slot = 0; long slot = shield_slot & 31; if (h3_gameplay_shield_look(model_effect.modifier_shader, object->object.shield_vitality, object->object.shield_damage_decay_timer, (real const *)model_effect.modifier_animation.values, (real *)&shield_colors[slot][0], shield_values[slot])) { shield_slot++; model_effect.modifier_animation.colors = shield_colors[slot]; model_effect.modifier_animation.values = shield_values[slot]; } })

					if (TEST_FLAG(
						definition->object.flags,
						_object_transparency_self_occludes_bit))
					{
						model_effect.type = _render_model_effect_type_modifier;
						model_effect.source_object_index = object_index;
						model_effect.source_object_centroid =
							object->object.bounding_sphere_center;
					}

					{
						struct object_header_datum *object_header =
							object_header_get(object_index);
						char name[512];
						real_point3d text_point;

						if (debug_inactive_objects &&
							object->object.parent_object_index == NONE &&
							!TEST_FLAG(object_header->flags, _object_header_active_bit) &&
							definition->object.model.index != NONE)
						{
							/* point_from_line3d(center, global_up3d, 0.2f, &text_point), expanded so this
							   object does not emit the real_math.h point_from_line3d COMDAT */
							real_point3d const *center = &object->object.bounding_sphere_center;

							text_point.x = global_up3d->i * 0.2f + center->x;
							text_point.y = global_up3d->j * 0.2f + center->y;
							text_point.z = global_up3d->k * 0.2f + center->z;

							sprintf(
								name,
								"inactive %s",
								tag_name_strip_path(tag_get_name(object->definition_index)));

							render_debug_point(
								FALSE,
								center,
								object->object.bounding_sphere_radius,
								global_real_argb_blue);
							render_debug_string_at_point(
								FALSE,
								&text_point,
								name,
								global_real_argb_blue);
						}
					}

					render_model(
						definition->object.model.index,
						level_of_detail_pixels,
						HALO2_ELSE(__extension__ ({ real_matrix4x3 *h3_held_weapon_drawn(long, real_matrix4x3 *); h3_held_weapon_drawn(object_index, first_person_body ? (real_matrix4x3 *)first_person_body_node_matrices(object_index) : object_get_node_matrices(object_index)); }),
							first_person_body
								? first_person_body_node_matrices(object_index)
								: object_get_node_matrices(object_index)),
						object_get_region_permutations(object_index, &region_count),
						render_object_change_colors(object_index),
						object_get_function_values(object_index),
						data->lighting,
						&object->object.bounding_sphere_center,
						object->object.bounding_sphere_radius,
						&model_effect,
						object_index,
						object->object.forced_shader_permutation_index,
						data->no_planar_fog ? FLAG(_render_model_no_planar_fog_bit) : 0);

					if (debug_objects)
					{
						object_type_render_debug(object_index);
					}
				}
				else
				{
					render_model(
						definition->object.model.index,
						level_of_detail_pixels * 0.3f,
						HALO2_ELSE(__extension__ ({ real_matrix4x3 *h3_held_weapon_drawn(long, real_matrix4x3 *); h3_held_weapon_drawn(object_index, object_get_node_matrices(object_index)); }), object_get_node_matrices(object_index)),
						object_get_region_permutations(object_index, &region_count),
						render_object_change_colors(object_index),
						object_get_function_values(object_index),
						data->lighting,
						&object->object.bounding_sphere_center,
						object->object.bounding_sphere_radius,
						NULL,
						object_index,
						object->object.forced_shader_permutation_index,
						FLAG(_render_model_shadow_bit));
				}
			}

			if (!data->shadow && object->object.first_widget_index != NONE && !first_person_body)
			{
				struct render_animation animation;

				animation.colors = object_get_change_colors(object_index);
				animation.values = object_get_function_values(object_index);
				widgets_render(object_index, data->lighting, &animation);
			}

			if (object->object.first_child_object_index != NONE && (data->shadow || !first_person_body))
			{
				render_object_list(
					data,
					data->shadow ? NULL : &model_effect,
					object->object.first_child_object_index);
			}
		}

		object_index = object->object.next_object_index;
	}

	return;
}

static void interpolate_real_rgb_color(
	union real_rgb_color *color,
	union real_rgb_color const *desired_color,
	real maximum_delta)
{
	color->red += PIN(
		desired_color->red - color->red,
		-maximum_delta,
		maximum_delta);

	color->green += PIN(
		desired_color->green - color->green,
		-maximum_delta,
		maximum_delta);

	color->blue += PIN(
		desired_color->blue - color->blue,
		-maximum_delta,
		maximum_delta);

	return;
}

static void interpolate_real_argb_color(
	union real_argb_color *color,
	union real_argb_color const *desired_color,
	real maximum_delta)
{
	color->alpha += PIN(
		desired_color->alpha - color->alpha,
		-maximum_delta,
		maximum_delta);

	color->red += PIN(
		desired_color->red - color->red,
		-maximum_delta,
		maximum_delta);

	color->green += PIN(
		desired_color->green - color->green,
		-maximum_delta,
		maximum_delta);

	color->blue += PIN(
		desired_color->blue - color->blue,
		-maximum_delta,
		maximum_delta);

	return;
}

static void interpolate_normal(
	real_vector3d *normal,
	real_vector3d const *desired_normal,
	real maximum_delta)
{
	normal->i += PIN(
		desired_normal->i - normal->i,
		-maximum_delta,
		maximum_delta);

	normal->j += PIN(
		desired_normal->j - normal->j,
		-maximum_delta,
		maximum_delta);

	normal->k += PIN(
		desired_normal->k - normal->k,
		-maximum_delta,
		maximum_delta);

	normalize3d(normal);

	return;
}

static boolean render_object_shadow_begin(
	struct object_render_data *data,
	real level_of_detail)
{
	real_point3d center;
	real radius;
	real_vector3d shadow_right;
	union real_rgb_color shadow_color;
	struct object_datum *object;
	real shadow_intensity = level_of_detail;

	object_get_bounding_sphere(data->object_index, &center, &radius);
	/* port: centered where the object is drawn this frame, not where the
	last tick left it: the model drawn into the shadow is the drawn pose, and
	a fast vehicle (a Ghost) up to a tick's travel off center had the map's
	edge fade cut its trailing side by a different amount every frame, a
	flicker (render_interpolation.c; unchanged on a tick's own frame or with
	interpolation off) */
	render_interpolation_object_point(data->object_index, &center);

	perpendicular3d(&data->lighting->shadow_vector, &shadow_right);
	normalize3d(&shadow_right);
	matrix4x3_from_point_and_vectors(
		&data->shadow_matrix,
		&center,
		&shadow_right,
		&data->lighting->shadow_vector);

	shadow_color = data->lighting->shadow_color; HALO2({ /* port: a Halo 2 level's sun shadows (h2_shadows.h, HALO_H2_SUN_SHADOWS=1): cast from the level's sun and darker; the lighting's own shadow vector is kept for the object's light */ extern unsigned char h2_shadows_object(float *shadow_vector, float *shadow_color); real_vector3d h2_shadow_vector = data->lighting->shadow_vector; if (h2_shadows_object(&h2_shadow_vector.i, &shadow_color.red)) { perpendicular3d(&h2_shadow_vector, &shadow_right); normalize3d(&shadow_right); matrix4x3_from_point_and_vectors(&data->shadow_matrix, &center, &shadow_right, &h2_shadow_vector); } })

	object = object_get(data->object_index);
	if (TEST_FLAG(_object_mask_unit, object->object.type))
	{
		real super_amount;
		real active_camouflage = unit_get_drawn_camouflage(data->object_index, &super_amount);

		if (active_camouflage > 0.f)
		{
			shadow_intensity = (1.f - active_camouflage) * level_of_detail;
		}
	}

	shadow_color.red = shadow_color.red * shadow_intensity + (1.f - shadow_intensity);
	shadow_color.green = shadow_color.green * shadow_intensity + (1.f - shadow_intensity);
	shadow_color.blue = shadow_color.blue * shadow_intensity + (1.f - shadow_intensity);
	HALO2({ /* port: halo2.shadows "stencil" on a Halo 2 level: the shadow as a stencil volume, the projected one left out (h2_stencil_shadows.h; drawing only) */ extern unsigned char h2_stencil_shadows_cast(long object_index, float const *center, float radius, float const *direction, float const *color); if (h2_stencil_shadows_cast(data->object_index, &center.x, radius, &data->shadow_matrix.up.i, &shadow_color.red)) return FALSE; })

	return rasterizer_environment_shadow_begin(
		data->object_index,
		&data->shadow_matrix,
		&shadow_color,
		radius,
		&data->shadow_bounding_radius);
}

static void shadow_volume_plane_pair(
	real_vector3d const *normal,
	real_point3d const *point,
	real_plane3d *plane,
	real_plane3d *opposite_plane)
{
	plane->n = *normal;
	plane->d = dot_product3d(normal, (real_vector3d const *)point);
	negate_vector3d(&plane->n, &opposite_plane->n);
	opposite_plane->d = -plane->d;

	return;
}

static void render_object_shadow_end(
	struct object_render_data *data)
{
	real_plane3d shadow_volume_planes[NUMBER_OF_SHADOW_VOLUME_PLANES];
	real_rectangle3d shadow_volume_bounds;

	shadow_volume_plane_pair(
		&data->shadow_matrix.up,
		&data->shadow_matrix.position,
		&shadow_volume_planes[0],
		&shadow_volume_planes[1]);
	shadow_volume_planes[0].d -= data->shadow_bounding_radius * 0.5f;
	shadow_volume_planes[1].d -= data->shadow_bounding_radius * 4.f;

	shadow_volume_plane_pair(
		&data->shadow_matrix.forward,
		&data->shadow_matrix.position,
		&shadow_volume_planes[2],
		&shadow_volume_planes[3]);
	shadow_volume_planes[2].d -= data->shadow_bounding_radius;
	shadow_volume_planes[3].d -= data->shadow_bounding_radius;

	shadow_volume_plane_pair(
		&data->shadow_matrix.left,
		&data->shadow_matrix.position,
		&shadow_volume_planes[4],
		&shadow_volume_planes[5]);
	shadow_volume_planes[4].d -= data->shadow_bounding_radius;
	shadow_volume_planes[5].d -= data->shadow_bounding_radius;

	shadow_volume_bounds.x1 =
		ABS(data->shadow_matrix.forward.i) + ABS(data->shadow_matrix.left.i);
	shadow_volume_bounds.x0 = -shadow_volume_bounds.x1;
	shadow_volume_bounds.y1 =
		ABS(data->shadow_matrix.forward.j) + ABS(data->shadow_matrix.left.j);
	shadow_volume_bounds.y0 = -shadow_volume_bounds.y1;
	shadow_volume_bounds.z1 =
		ABS(data->shadow_matrix.forward.k) + ABS(data->shadow_matrix.left.k);
	shadow_volume_bounds.z0 = -shadow_volume_bounds.z1;

	shadow_volume_bounds.x0 += (data->shadow_matrix.up.i <= 0.f)
		? data->shadow_matrix.up.i * 4.f
		: data->shadow_matrix.up.i * -0.5f;
	shadow_volume_bounds.x1 += (data->shadow_matrix.up.i > 0.f)
		? data->shadow_matrix.up.i * 4.f
		: data->shadow_matrix.up.i * -0.5f;
	shadow_volume_bounds.y0 += (data->shadow_matrix.up.j <= 0.f)
		? data->shadow_matrix.up.j * 4.f
		: data->shadow_matrix.up.j * -0.5f;
	shadow_volume_bounds.y1 += (data->shadow_matrix.up.j > 0.f)
		? data->shadow_matrix.up.j * 4.f
		: data->shadow_matrix.up.j * -0.5f;
	shadow_volume_bounds.z0 += data->shadow_matrix.up.k * 4.f;
	shadow_volume_bounds.z1 -= data->shadow_matrix.up.k * 0.5f;

	shadow_volume_bounds.x0 = shadow_volume_bounds.x0 * data->shadow_bounding_radius +
		data->shadow_matrix.position.x;
	shadow_volume_bounds.x1 = shadow_volume_bounds.x1 * data->shadow_bounding_radius +
		data->shadow_matrix.position.x;
	shadow_volume_bounds.y0 = shadow_volume_bounds.y0 * data->shadow_bounding_radius +
		data->shadow_matrix.position.y;
	shadow_volume_bounds.y1 = shadow_volume_bounds.y1 * data->shadow_bounding_radius +
		data->shadow_matrix.position.y;
	shadow_volume_bounds.z0 = shadow_volume_bounds.z0 * data->shadow_bounding_radius +
		data->shadow_matrix.position.z;
	shadow_volume_bounds.z1 = shadow_volume_bounds.z1 * data->shadow_bounding_radius +
		data->shadow_matrix.position.z;

	structure_render_shadow(
		&data->shadow_matrix.position,
		data->shadow_bounding_radius * 4.f,
		&shadow_volume_bounds,
		NUMBER_OF_SHADOW_VOLUME_PLANES,
		shadow_volume_planes);

	rasterizer_environment_shadow_end();

	return;
}

static void object_render_state_refresh(
	long render_state_index,
	long object_index,
	real level_of_detail_pixels,
	boolean rebuild)
{
	struct object_render_state *state = object_render_state_get(render_state_index);
	long scene_age = render.scene_index - state->render_scene_index;
	long render_age = render.frame_index - state->render_frame_index;
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
	/* The native builds draw several frames per tick
	(port/linux/game/render_interpolation.c), and a refresh moves the lighting
	a fixed step toward its target: refresh at the intervals in ticks the
	Xbox refreshed at in frames, so lighting changes as fast as it did. */
	long refresh_age = game_time_get() - state->refresh_frame_index;
#else
	long refresh_age = render.frame_index - state->refresh_frame_index;
#endif
	boolean refresh = FALSE; HALO2({ extern boolean h2_scripts_object_cinematic_lit(long object_index); if (h2_scripts_object_cinematic_lit(object_index)) rebuild = TRUE; } static long refresh_divisor = -1; static unsigned long settings_seen; extern volatile unsigned long halo_settings_generation; if (refresh_divisor < 0 || settings_seen != halo_settings_generation) { settings_seen = halo_settings_generation; const char *setting = getenv("HALO_LIGHTING_REFRESH_DIVISOR"); refresh_divisor = setting && atoi(setting) > 1 ? atoi(setting) : 1; })

	if (refresh_age < 0 || scene_age < 0)
	{
		scene_age = 1;
		refresh_age = 1;
	}

	if (TEST_FLAG(object_get(object_index)->object.flags, _object_static_lighting_recompute_bit) ||
		/* port: and in Stubbs mode a unit's, lit where its body is
		(port/linux/game/stubbs_looks.c) */
		(stubbs_mode_active() && stubbs_looks_object_lit_at_body(object_index)))
	{
		if (level_of_detail_pixels > OBJECT_RENDER_STATE_LARGE_PIXELS)
		{
			refresh = refresh_age > 0;
		}
		else if (level_of_detail_pixels > OBJECT_RENDER_STATE_SMALL_PIXELS)
		{
			refresh = refresh_age > OBJECT_RENDER_STATE_LARGE_INTERVAL;
		}
		else
		{
			refresh = refresh_age > OBJECT_RENDER_STATE_SMALL_INTERVAL;
		}
	}

	if (refresh &&
		render_age > 1 &&
		TEST_FLAG(
			object_get(object_index)->object.flags,
			_object_static_lighting_recompute_bit))
	{
		rebuild = TRUE;
	}

	/* port: (and taken at once, not eased toward only while it moves: a
	unit's body moves by its animation, its origin standing still) */
	if (refresh && stubbs_mode_active() && stubbs_looks_object_lit_at_body(object_index))
		rebuild = TRUE;

	if (rebuild || refresh)
	{
		state->object_index = object_index;
		lights_prepare_for_object_static(object_index, &state->desired_lighting);
		state->level_of_detail_pixels = level_of_detail_pixels;
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
		state->refresh_frame_index = game_time_get();
#else
		state->refresh_frame_index = render.frame_index;
#endif
	}

	if (rebuild || scene_age > 0)
	{
		lights_prepare_for_object_dynamic(object_index, &state->desired_lighting);
	}

	if (!rebuild && !refresh)
	{
		if (scene_age > 0)
		{
			state->lighting.point_light_count = state->desired_lighting.point_light_count;
			state->lighting.point_light_indices[0] =
				state->desired_lighting.point_light_indices[0];
			state->lighting.point_light_indices[1] =
				state->desired_lighting.point_light_indices[1];
		}
	}
	else if (!rebuild && object_light_interpolate)
	{
		real_vector3d velocity;
		struct render_lighting *lighting = &state->lighting;
		struct render_lighting *desired_lighting = &state->desired_lighting;

		match_assert(
			"c:\\halo\\SOURCE\\render\\render_objects.c",
			635,
			state->desired_lighting.distant_light_count==2);

		object_get_velocities(object_index, &velocity, NULL);
		if (velocity.i != 0.f ||
			velocity.j != 0.f ||
			velocity.k != 0.f ||
			object_try_and_get_and_verify_type(object_index, _object_mask_machine))
		{
			interpolate_real_rgb_color(
				&lighting->ambient_color,
				&desired_lighting->ambient_color,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
			interpolate_real_argb_color(
				&lighting->reflection_tint_color,
				&desired_lighting->reflection_tint_color,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
			interpolate_real_rgb_color(
				&lighting->distant_lights[0].color,
				&desired_lighting->distant_lights[0].color,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
			interpolate_normal(
				&lighting->distant_lights[0].direction,
				&desired_lighting->distant_lights[0].direction,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
			interpolate_real_rgb_color(
				&lighting->distant_lights[1].color,
				&desired_lighting->distant_lights[1].color,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
			interpolate_normal(
				&lighting->distant_lights[1].direction,
				&desired_lighting->distant_lights[1].direction,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
			interpolate_normal(
				&lighting->shadow_vector,
				&desired_lighting->shadow_vector,
				OBJECT_LIGHTING_MAXIMUM_SHADOW_VECTOR_DELTA);
			interpolate_real_rgb_color(
				&lighting->shadow_color,
				&desired_lighting->shadow_color,
				OBJECT_LIGHTING_MAXIMUM_COLOR_DELTA);
		}

		state->lighting.point_light_count = state->desired_lighting.point_light_count;
		state->lighting.point_light_indices[0] =
			state->desired_lighting.point_light_indices[0];
		state->lighting.point_light_indices[1] =
			state->desired_lighting.point_light_indices[1];
	}
	else
	{
		state->lighting = state->desired_lighting;
	}

	{
		short point_light_index;

		for (point_light_index = 0;
			point_light_index < state->lighting.point_light_count;
			point_light_index++)
		{
			match_assert(
				"c:\\halo\\SOURCE\\render\\render_objects.c",
				690,
				state->lighting.point_light_indices[point_light_index]>=0 &&
					state->lighting.point_light_indices[point_light_index]<debug_rasterizer_light_count);
		}
	}

	state->render_scene_index = render.scene_index;
	state->render_frame_index = render.frame_index;

	return;
}

static long object_get_cached_render_state(
	long object_index,
	real level_of_detail_pixels)
{
#ifdef HALO_CONSOLE_RENDER_VIEW
	/* port: the render's own cache index, kept in the live object (the
	render's view is the tick's copy, made again each update) */
	struct object_datum *object = (struct object_datum *)object_get_and_verify_type(object_index, _object_mask_all);
#else
	struct object_datum *object = object_get(object_index);
#endif
	long render_state_index = NONE;

	if (object->object.cached_render_state_index != NONE &&
		object_render_state_get(object->object.cached_render_state_index)->object_index ==
			object_index)
	{
		render_state_index = object->object.cached_render_state_index;
	}

	if (render_state_index == NONE)
	{
		render_state_index = datum_new(cached_object_render_states);
		if (render_state_index == NONE)
		{
			real oldest_age = REAL_MIN;
			long index;

			for (index = data_next_index(cached_object_render_states, NONE);
				index != NONE;
				index = data_next_index(cached_object_render_states, index))
			{
				real age = (real)(render.scene_index -
					object_render_state_get(index)->render_scene_index);

				if (age < 0.f)
				{
					age = MAXIMUM_OBJECT_RENDER_STATE_AGE;
				}

				if (age > oldest_age)
				{
					oldest_age = age;
					render_state_index = index;
				}
			}
		}

		if (render_state_index != NONE)
		{
			object_render_state_refresh(
				render_state_index,
				object_index,
				level_of_detail_pixels,
				TRUE);
			object->object.cached_render_state_index = render_state_index;
		}
	}
	else
	{
		object_render_state_refresh(
			render_state_index,
			object_index,
			level_of_detail_pixels,
			FALSE);
	}

	return render_state_index;
}

static void render_object(
	struct object_render_data *data)
{
	if (data->shadow)
	{
		struct object_datum *object = object_get(data->object_index);

		/* (port: display.first_person_legs casts the view's own unit's
		shadow as everyone else's: port/linux/game/first_person_body.c) */
		if ((!object_is_first_person_camera(data->object_index) ||
				(!render.camera.mirrored && first_person_body_shown(data->object_index))) &&
			!TEST_FLAG(object->object.flags, _object_shadowless_bit) &&
			(!TEST_FLAG(object->object.flags, _object_invisible_bit) ||
				object->object.first_child_object_index != NONE))
		{
			real level_of_detail_pixels;
			real shadow_darkness;
			/* port: tuning.shadow_pixels, the size an object must look to cast
			a shadow: the Xbox's OBJECT_SHADOW_MINIMUM_PIXELS by default. Above
			it, an object too small for one is passed over before its lighting
			is prepared, and a shadow fades in from the new size as the Xbox's
			does from its own */
			real shadow_pixels = render_tuning_shadow_pixels();

			if (shadow_pixels > OBJECT_SHADOW_MINIMUM_PIXELS &&
				object_get_level_of_detail_pixels(data->object_index) <= shadow_pixels)
			{
				/* (counted only where the Xbox's 30 would have cast one) */
				if (object_get_level_of_detail_pixels(data->object_index) > OBJECT_SHADOW_MINIMUM_PIXELS)
					render_tuning_count(_render_tuning_shadows_count, 1);
				return;
			}

			data->lighting = object_get_cached_render_lighting(
				data->object_index,
				object_get_level_of_detail_pixels(data->object_index));

			level_of_detail_pixels = object_get_level_of_detail_pixels(data->object_index);
			shadow_darkness = 1.f - real_rgb_color_brightness(&data->lighting->shadow_color);

			if (level_of_detail_pixels > shadow_pixels &&
				shadow_darkness > OBJECT_SHADOW_MINIMUM_DARKNESS)
			{
				real size_fraction =
					(level_of_detail_pixels - shadow_pixels) * 0.06666667f;
				real darkness_fraction =
					(shadow_darkness - OBJECT_SHADOW_MINIMUM_DARKNESS) * 9.0909081f;

				size_fraction = PIN(size_fraction, 0.f, 1.f);
				darkness_fraction = PIN(darkness_fraction, 0.f, 1.f);

				HALO2({ /* port: its place among a Halo 2 view's four shadows and its distance's fade (h2_shadows.h) */ extern float h2_shadows_view_alpha(long object_index, struct render_lighting const *lighting); size_fraction *= h2_shadows_view_alpha(data->object_index, data->lighting); if (size_fraction <= 0.0f) return; })
				if (render_object_shadow_begin(data, darkness_fraction * size_fraction))
				{
					render_object_list(data, NULL, data->object_index);
					render_object_shadow_end(data);
				}
			}
		}
	}
	else
	{
		struct object_datum *object = object_get(data->object_index);
		boolean needs_lighting;

		if (!TEST_FLAG(object->object.flags, _object_invisible_bit) ||
			object->object.first_child_object_index != NONE ||
			widgets_need_lighting(object->object.first_widget_index))
		{
			needs_lighting = TRUE;
		}
		else
		{
			needs_lighting = FALSE;
		}

		if (needs_lighting || object->object.first_widget_index != NONE)
		{
			struct object_definition *definition =
				object_definition_get(object->definition_index);

			if (needs_lighting)
			{
#ifdef HALO_CONSOLE_FAST_PATHS
				real level_of_detail_pixels = object_get_level_of_detail_pixels(data->object_index);

				fast_lod_kept = fast_lod_pixels_kept();
				if (fast_lod_kept || ((console_fast_paths() & CONSOLE_FAST_PATHS_LOD_PIXELS) &&
					(console_fast_paths() & CONSOLE_FAST_PATHS_VERIFY)))
				{
					fast_lod_object_index = data->object_index;
					fast_lod_pixels = level_of_detail_pixels;
				}
				data->lighting = object_get_cached_render_lighting(
					data->object_index,
					level_of_detail_pixels);
#else
				data->lighting = object_get_cached_render_lighting(
					data->object_index,
					object_get_level_of_detail_pixels(data->object_index));
#endif
			}
			else
			{
				data->lighting = NULL;
			}

			if (editor_preprocess_rendered_object(data->object_index, data->lighting))
			{
				struct render_model_effect model_effect;
				int sun_casting = 0;

				model_effect.type = _render_model_effect_type_none;
				model_effect.modifier_shader = NULL;
				model_effect.modifier_animation.values = NULL;
				model_effect.modifier_animation.colors = NULL;

				data->no_planar_fog =
					render.fog.planar_mode != _render_planar_fog_mode_normal ||
					plane3d_distance_to_point(
						&render.fog.plane,
						&object->object.bounding_sphere_center) >
						definition->object.bounding_radius;

				(void)sun_casting;
				HALO2_HOOK_SUN_SHADOWS_OBJECT_BEGIN(sun_casting, data->lighting)
				render_object_list(data, &model_effect, data->object_index);
				HALO2_HOOK_SUN_SHADOWS_OBJECT_END(sun_casting)
			}
#ifdef HALO_CONSOLE_FAST_PATHS
			fast_lod_object_index = NONE;
#endif
		}
	}

	return;
}

static void process_rendered_objects(
	struct object_render_data *data)
{
	short rendered_object_index;

	for (rendered_object_index = 0;
		rendered_object_index < render_object_globals.rendered_object_count;
		rendered_object_index++)
	{
		data->object_index =
			render_object_globals.rendered_object_indices[rendered_object_index];
		render_object(data);
	}

	return;
}

#ifdef HALO_HALO2
/* port (Halo 2 mode): one object drawn alone, through its own
camera, over the frame drawn so far - nothing cleared but the depth - for
Halo 2's APPEARANCE screen's turning player model (port/linux/game/halo2/
h2_menu.c h2_menu_model_render). A window of its own: the camera's
viewport and frustum; lit by lighting (the object and its children - a
held weapon - alike), else by the object's own lighting at its place */
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox.h"

void render_object_alone(
	long object_index,
	struct render_camera const *camera,
	struct render_lighting const *lighting)
{
	struct rasterizer_window_begin_parameters parameters;
	struct render_camera saved_camera = render.camera;
	struct render_frustum saved_frustum = render.frustum;
	real_rectangle2d frustum_bounds;
	struct render_frustum frustum;
	struct object_render_data data;

	if (object_index == NONE || !object_try_and_get(object_index))
		return;
	render_camera_build_frustum_bounds(camera, &frustum_bounds);
	render_camera_build_frustum(camera, &frustum_bounds, &frustum, TRUE);
	memset(&parameters, 0, sizeof(parameters));
	parameters.camera = *camera;
	parameters.frustum = frustum;
	parameters.rasterizer_target = 0;   /* (the primary target) */
	parameters.window_index = render.window_index;
	parameters.suppress_clear = TRUE;
	render.camera = *camera;
	render.frustum = frustum;
	rasterizer_window_begin(&parameters);
	IDirect3DDevice8_Clear(global_d3d_device, 0, NULL, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
	rasterizer_models_begin(TRUE);
	memset(&data, 0, sizeof(data));
	data.shadow = FALSE;
	data.object_index = object_index;
	if (lighting)
	{
		struct render_lighting own = *lighting;
		struct render_model_effect model_effect;

		memset(&model_effect, 0, sizeof(model_effect));
		model_effect.type = _render_model_effect_type_none;
		data.lighting = &own;
		data.no_planar_fog = TRUE;
		render_object_list(&data, &model_effect, object_index);
	}
	else
		render_object(&data);
	rasterizer_models_end();
	rasterizer_window_end();
	render.camera = saved_camera;
	render.frustum = saved_frustum;
}
#endif
