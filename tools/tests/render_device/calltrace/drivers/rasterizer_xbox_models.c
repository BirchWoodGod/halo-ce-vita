/*
The call trace's driver for rasterizer_xbox_models.c: models begun and
ended (the sky and not, turned off); each model begun as it can be (first
person, with its z and stencil states changed and not; active camouflage,
on and turned off; a modifier; none; planar fog on and off, and the
environment fog screen); and drawn with:
- an environment shader: no z buffer, alpha tested or not, true
  atmospheric fog, each vertex shader permutation (planar fog, lights, one
  node with no cube map, reflection), the fog on and off, from a dynamic
  vertex buffer, with the pixel shader made anew and then its words only;
- a model shader: an alpha blended decal (with and without its z buffer),
  not alpha tested, two sided, each permutation, self-illumination and
  change colors from the model's, the ambient reflection tint, the fog on
  and off, detail after reflection, true atmospheric fog, a Custom Edition
  multipurpose map;
- active camouflage (a model shader, and an environment shader it skips),
  a modifier shader (a plasma's with its exponent at zero and not), and a
  modifier model's opaque draw, which is refused;
and the model ended (first person, with and without its states).
*/

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "math/periodic_functions.h"
#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_models.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "render/render.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "rasterizer/xbox/rasterizer_xbox_draw_primitives.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "rasterizer/xbox/rasterizer_xbox_models.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct rasterizer_frame_begin_parameters global_frame_parameters;
struct rasterizer_frame_statistics_globals rasterizer_frame_statistics;
struct pixel_shader_definition pixel_shader;
real_argb_color *global_rasterizer_model_ambient_reflection_tint;
boolean rasterizer_model_cortana_hack;
static real_rgb_color const white = { { 1.0f, 1.0f, 1.0f } };
const union real_rgb_color *global_real_rgb_white = &white;
int halo_perf_log_on;
unsigned long halo_perf_counters[64];

/* (the shaders, as rasterizer_xbox_models.c lays them out) */
struct shader_model_properties
{
	word flags;
	short type;
	byte reserved04[0xC];
	real translucency;
	byte reserved14[0x10];
	short change_color_source;
	byte reserved26[0x1E];
	word self_illumination_flags;
	short pad46;
	short self_illumination_color_source;
	short self_illumination_animation_function;
	real self_illumination_animation_period;
	real_rgb_color self_illumination_animation_color_lower_bound;
	real_rgb_color self_illumination_animation_color_upper_bound;
	byte reserved68[0xC];
	real map_u_scale;
	real map_v_scale;
	struct tag_reference base_map;
	byte reserved8C[8];
	struct tag_reference multipurpose_map;
	byte reservedA4[8];
	short detail_function;
	short detail_mask;
	real detail_map_scale;
	struct tag_reference detail_map;
	real detail_map_v_scale;
	byte reservedC8[0xC];
	struct shader_texture_animation texture_animation;
	byte reserved10C[8];
	real reflection_falloff_distance;
	real reflection_cutoff_distance;
	real perpendicular_brightness;
	real_rgb_color perpendicular_tint_color;
	real parallel_brightness;
	real_rgb_color parallel_tint_color;
	struct tag_reference reflection_cube_map;
};

struct shader_model_definition
{
	struct shader shader;
	struct shader_model_properties model;
};

struct shader_transparent_plasma_definition
{
	struct shader shader;
	byte reserved28[4];
	short intensity_exponent_source;
};

struct shader_environment_diffuse_properties
{
	byte reserved00[0x1C];
	struct tag_reference base_map;
	byte reserved2C[0x18];
	short detail_map_function;
	short pad46;
	real primary_detail_map_scale;
	struct tag_reference primary_detail_map;
	byte reserved5C[0x44];
	real_rgb_color material_color;
	byte reservedAC[0xC];
	real bump_map_scale;
	struct tag_reference bump_map;
	real_vector2d runtime_bump_map_scale;
	byte reservedD4[0x40];
};

struct shader_environment_specular_properties
{
	word flags;
	short type;
	long unused04[4];
	real brightness;
	long unused18[5];
	real_rgb_color view_perpendicular_color;
	real_rgb_color view_parallel_color;
	long unused44[4];
};

struct shader_environment_reflection_properties
{
	word flags;
	short type;
	real lightmap_brightness_scale;
	byte reserved08[0x1C];
	real view_perpendicular_brightness;
	real view_parallel_brightness;
	byte reserved2C[0x28];
	struct tag_reference cube_map;
};

struct shader_environment_properties
{
	word flags;
	short type;
	real lens_flare_spacing;
	struct tag_reference lens_flare;
	long unused[11];
	struct shader_environment_diffuse_properties diffuse;
	byte reserved158[0xFC];
	struct shader_environment_specular_properties specular;
	struct shader_environment_reflection_properties reflection;
};

struct shader_environment_definition
{
	struct shader shader;
	struct shader_environment_properties environment;
};

enum
{
	_shader_type_environment = 3,
	_shader_type_model = 4,
	_shader_type_transparent_plasma = 10,
};

/* ---------- the game's functions it calls, logged */

static boolean fog_screen;
static short dynamic_type = _rasterizer_vertex_type_model_compressed;

void rasterizer_profile_begin(short profile) { trace("rasterizer_profile_begin %d\n", profile); }
void rasterizer_profile_end(short profile) { trace("rasterizer_profile_end %d\n", profile); }

void rasterizer_set_stencil_mode(long mode) { trace("rasterizer_set_stencil_mode %ld\n", mode); }

void rasterizer_set_frustum_z(real near_z, real far_z)
{
	trace("rasterizer_set_frustum_z %a %a\n", (double)near_z, (double)far_z);
}

void rasterizer_set_model_skinning(struct render_skinning const *skinning)
{
	trace("rasterizer_set_model_skinning %d\n", skinning->node_matrix_count);
	rasterizer_frame_statistics.vertex_shader_skinning_constant_bytes += 16;
}

void rasterizer_set_model_lighting(struct render_lighting const *lighting)
{
	trace("rasterizer_set_model_lighting %d\n", lighting->point_light_count);
	rasterizer_frame_statistics.vertex_shader_lighting_constant_bytes += 32;
}

boolean rasterizer_environment_fog_screen_model_begin(struct rasterizer_model_begin_parameters const *parameters)
{
	trace("rasterizer_environment_fog_screen_model_begin %d\n", fog_screen);
	(void)parameters;
	return fog_screen;
}

void rasterizer_environment_fog_screen_model_end(void) { trace("rasterizer_environment_fog_screen_model_end\n"); }

void rasterizer_environment_fog_screen_model_submit(struct shader *shader, short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer, long dynamic_triangle_buffer_index, long triangle_count,
	struct vertex_buffer const *vertex_buffer, long dynamic_vertex_buffer_index)
{
	(void)shader; (void)triangle_buffer; (void)vertex_buffer;
	trace("rasterizer_environment_fog_screen_model_submit %d %ld %ld %ld\n", shader_permutation_index,
		dynamic_triangle_buffer_index, triangle_count, dynamic_vertex_buffer_index);
}

struct shader *shader_get_and_verify_type(struct shader *shader, short type)
{
	trace("shader_get_and_verify_type %d %d\n", shader->base.type, type);
	return shader;
}

union point2d *rasterizer_set_texture(short stage, short bitmap_type, short bitmap_usage, long bitmap_definition_index,
	short bitmap_sequence_index)
{
	trace("rasterizer_set_texture %d %d %d %ld %d\n", stage, bitmap_type, bitmap_usage, bitmap_definition_index,
		bitmap_sequence_index);
	return NULL;
}

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}

short rasterizer_dynamic_vertices_get_type(long index)
{
	trace("rasterizer_dynamic_vertices_get_type %ld\n", index);
	return dynamic_type;
}

/* (its words, which the file wrote into the shared definition) */
void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned long const *words = (unsigned long const *)definition;
	unsigned long index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / sizeof(*words); index++)
		trace(" %lx", words[index]);
	trace("\n");
}

void rasterizer_draw(struct triangle_buffer const *triangle_buffer, long dynamic_triangle_buffer_index,
	long first_triangle_index, long triangle_count, struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index)
{
	trace("rasterizer_draw %d %ld %ld %ld %d %ld\n", triangle_buffer != NULL, dynamic_triangle_buffer_index,
		first_triangle_index, triangle_count, vertex_buffer != NULL, dynamic_vertex_buffer_index);
}

long rasterizer_frame_statistics_count_static_vertices(struct triangle_buffer const *triangle_buffer,
	struct vertex_buffer const *vertex_buffer)
{
	(void)triangle_buffer; (void)vertex_buffer;
	return 3;
}

/* (progress_bar.c's: the state written as the game's call) */
void SetTextureStageStateSmart(unsigned long stage, D3DTEXTURESTAGESTATETYPE type, unsigned long value)
{
	trace("SetTextureStageStateSmart %lu %d %lu\n", stage, (int)type, value);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, type, value);
}

void SetRenderStateSmart(D3DRENDERSTATETYPE state, unsigned long value)
{
	trace("SetRenderStateSmart %d %lu\n", (int)state, value);
	IDirect3DDevice8_SetRenderState(global_d3d_device, state, value);
}

real real_seed_random(unsigned long *seed)
{
	*seed = *seed * 1664525 + 1013904223;
	return (real)(*seed >> 8) / 16777216.0f;
}

real periodic_function_evaluate(short function, real input)
{
	trace("periodic_function_evaluate %d %a\n", function, (double)input);
	return 0.5f;
}

pixel32 real_rgb_color_to_pixel32(real_rgb_color const *color)
{
	return 0xFF000000 | ((pixel32)(color->red * 255.0f) << 16) | ((pixel32)(color->green * 255.0f) << 8) |
		(pixel32)(color->blue * 255.0f);
}

pixel32 real_argb_color_to_pixel32(real_argb_color const *color)
{
	return ((pixel32)(color->alpha * 255.0f) << 24) | (real_rgb_color_to_pixel32(&color->rgb) & 0xFFFFFF);
}

void shader_texture_animation_evaluate(struct shader_texture_animation const *animation,
	struct render_animation const *render_animation, real u_scale, real v_scale, real u_offset, real v_offset,
	real rotation, real time, real_vector4d *u_transform, real_vector4d *v_transform)
{
	(void)animation; (void)render_animation; (void)rotation;
	trace("shader_texture_animation_evaluate %a %a %a\n", (double)u_scale, (double)v_scale, (double)time);
	u_transform->n[0] = u_scale; u_transform->n[3] = u_offset;
	v_transform->n[1] = v_scale; v_transform->n[3] = v_offset;
}

void ammo_counter_lighting_screen(struct shader const *shader, real_rgb_color *color)
{
	(void)shader; (void)color;
	trace("ammo_counter_lighting_screen\n");
}

void needler_lighting_material(struct shader const *shader, real_rgb_color *color)
{
	(void)shader; (void)color;
	trace("needler_lighting_material\n");
}

void ammo_counter_lighting_draw_begin(struct shader const *shader, unsigned long rgb_outputs)
{
	(void)shader;
	trace("ammo_counter_lighting_draw_begin %lx\n", rgb_outputs);
}

void ammo_counter_lighting_draw_end(void) { trace("ammo_counter_lighting_draw_end\n"); }

void opensauce_shader_extensions_model_begin(struct shader const *shader)
{
	(void)shader;
	trace("opensauce_shader_extensions_model_begin\n");
}

void opensauce_shader_extensions_model_end(void) { trace("opensauce_shader_extensions_model_end\n"); }

/* (Halo's run: Stubbs mode off, so its hooks, stubbs_looks.c's, are never
reached) */
boolean stubbs_mode_active(void) { return FALSE; }

void rasterizer_model_transparent_geometry_submit(struct shader *shader, short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer, long dynamic_triangle_buffer_index, long triangle_count,
	struct vertex_buffer const *vertex_buffer, long dynamic_vertex_buffer_index, real_point3d const *centroid,
	struct render_sort_filth *sort_filth)
{
	(void)shader; (void)triangle_buffer; (void)vertex_buffer; (void)centroid; (void)sort_filth;
	trace("rasterizer_model_transparent_geometry_submit %d %ld %ld %ld\n", shader_permutation_index,
		dynamic_triangle_buffer_index, triangle_count, dynamic_vertex_buffer_index);
}

void rasterizer_active_camouflage_set_visibility(boolean visible)
{
	trace("rasterizer_active_camouflage_set_visibility %d\n", visible);
}

/* (a Custom Edition model's multipurpose map: its copy, a 2D bitmap) */
static struct bitmap_data multipurpose_copy;
static struct bitmap_group multipurpose_group;

void *tag_get(long group_tag, long tag_index)
{
	trace("tag_get %lx %ld\n", (unsigned long)group_tag, tag_index);
	return &multipurpose_group;
}

struct bitmap_data *bitmap_group_try_and_get_bitmap(long bitmap_definition_index, short bitmap_index)
{
	trace("bitmap_group_try_and_get_bitmap %ld %d\n", bitmap_definition_index, bitmap_index);
	return &multipurpose_copy;
}

void const *ce_models_multipurpose_bitmap(void const *bitmap)
{
	trace("ce_models_multipurpose_bitmap\n");
	return bitmap;
}

boolean rasterizer_set_texture_bitmap_data(short stage, struct bitmap_data const *bitmap)
{
	(void)bitmap;
	trace("rasterizer_set_texture_bitmap_data %d\n", stage);
	return TRUE;
}

/* ---------- the driver */

static struct shader_environment_definition environment;
static struct shader_model_definition model;
static struct shader_transparent_plasma_definition plasma;
static struct rasterizer_model_begin_parameters parameters;
static real_rgb_color colors[4];
static real values[4];
static struct vertex_buffer vertices;

static void begin(unsigned long geometry_flags, short effect, boolean do_not_change)
{
	parameters.geometry_flags = geometry_flags;
	parameters.effect.type = effect;
	trace("== model begin %lx effect %d%s\n", geometry_flags, effect, do_not_change ? " (states kept)" : "");
	_rasterizer_model_begin(&parameters, do_not_change);
}

/* (a draw from dynamic vertices with the statistics off: the statistics
read the static buffer's count, as the game does) */
static void draw(struct shader *shader, char const *what, boolean dynamic)
{
	short statistics = rasterizer_debug_options.statistics_mode;

	trace("== draw: %s\n", what);
	if (dynamic)
		rasterizer_debug_options.statistics_mode = 0;
	_rasterizer_model_draw(shader, 1, NULL, 2, 30, dynamic ? NULL : &vertices, dynamic ? 5 : NONE);
	rasterizer_debug_options.statistics_mode = statistics;
}

static void fog(void)
{
	global_window_parameters.fog.atmospheric_minimum_distance = 1.0f;
	global_window_parameters.fog.atmospheric_maximum_distance = 50.0f;
	global_window_parameters.fog.atmospheric_maximum_density = 0.75f;
	global_window_parameters.fog.planar_maximum_distance = 20.0f;
	global_window_parameters.fog.planar_maximum_depth = 4.0f;
	global_window_parameters.fog.plane.n.k = 1.0f;
	global_window_parameters.fog.plane.d = -2.0f;
	global_window_parameters.fog.planar_color.red = 0.5f;
	global_window_parameters.fog.planar_color.green = 0.25f;
	global_window_parameters.fog.planar_color.blue = 0.125f;
	global_window_parameters.fog.atmospheric_color.red = 0.25f;
	global_window_parameters.fog.atmospheric_color.green = 0.5f;
	global_window_parameters.fog.atmospheric_color.blue = 0.75f;
}

static void environment_draws(void)
{
	/* (the pixel shader made anew at the first draw, its words after) */
	draw(&environment.shader, "environment, reflection", FALSE);
	draw(&environment.shader, "environment, again: the pixel shader's words", FALSE);
	environment.environment.flags = 1;
	draw(&environment.shader, "environment, alpha tested", TRUE);
	environment.environment.flags = 4;
	draw(&environment.shader, "environment, true atmospheric fog", FALSE);
	environment.environment.flags = 0;
	environment.environment.reflection.cube_map.index = NONE;
	parameters.skinning.node_matrix_count = 1;
	draw(&environment.shader, "environment, one node, no cube map", FALSE);
	parameters.skinning.node_matrix_count = 4;
	environment.environment.reflection.cube_map.index = 13;
	parameters.lighting.point_light_count = 2;
	draw(&environment.shader, "environment, lights", FALSE);
	parameters.lighting.point_light_count = 0;
	rasterizer_debug_options.draw_environment_fog = FALSE;
	draw(&environment.shader, "environment, no fog", FALSE);
	rasterizer_debug_options.draw_environment_fog = TRUE;
	global_window_parameters.fog.fog_definition_flags = 2;
	draw(&environment.shader, "environment, atmosphere dominant", FALSE);
	global_window_parameters.fog.fog_definition_flags = 0;
}

static void model_draws(void)
{
	draw(&model.shader, "model", FALSE);
	draw(&model.shader, "model, again", TRUE);
	model.model.flags = 1 << 3;
	draw(&model.shader, "model, alpha blended decal", FALSE);
	model.model.flags = 1 << 2;
	draw(&model.shader, "model, not alpha tested", FALSE);
	model.model.flags = (1 << 1) | (1 << 0);
	draw(&model.shader, "model, two sided, detail after reflection", FALSE);
	model.model.flags = 1 << 4;
	draw(&model.shader, "model, true atmospheric fog", FALSE);
	model.model.flags = 1 << 6;
	draw(&model.shader, "model, multipurpose map in the Xbox's order", FALSE);
	model.model.flags = 0;
	model.model.self_illumination_color_source = 2;
	model.model.change_color_source = 1;
	model.model.self_illumination_flags = 1;
	draw(&model.shader, "model, self-illumination and change colors", FALSE);
	model.model.self_illumination_color_source = 0;
	model.model.change_color_source = 0;
	model.model.self_illumination_flags = 0;
	model.model.reflection_cube_map.index = NONE;
	model.model.multipurpose_map.index = NONE;
	model.model.reflection_cutoff_distance = 0.0f;
	parameters.skinning.node_matrix_count = 1;
	draw(&model.shader, "model, one node", FALSE);
	parameters.skinning.node_matrix_count = 4;
	model.model.reflection_cube_map.index = 14;
	model.model.multipurpose_map.index = 30;
	model.model.reflection_cutoff_distance = 3.0f;
	parameters.lighting.point_light_count = 1;
	draw(&model.shader, "model, lights", FALSE);
	parameters.lighting.point_light_count = 0;
	global_rasterizer_model_ambient_reflection_tint->red = 0.5f;
	draw(&model.shader, "model, ambient reflection tint", FALSE);
	global_rasterizer_model_ambient_reflection_tint->red = 0.0f;
	rasterizer_debug_options.draw_environment_fog = FALSE;
	draw(&model.shader, "model, no fog", FALSE);
	rasterizer_debug_options.draw_environment_fog = TRUE;
}

int main(void)
{
	static real_argb_color tint;
	static real_matrix4x3 nodes[4];

	d3d8_log_begin();
	global_rasterizer_model_ambient_reflection_tint = &tint;
	rasterizer_model_ambient_reflection_tint(0.0f, 0.0f, 0.0f, 0.0f);
	rasterizer_globals.first_person_weapon_near_clip_distance = 0.0625f;
	rasterizer_globals.first_person_weapon_far_clip_distance = 4.0f;
	rasterizer_debug_options.zbias = 3;
	rasterizer_debug_options.draw_environment_fog = TRUE;
	rasterizer_debug_options.active_camouflage_enabled = TRUE;
	rasterizer_debug_options.statistics_mode = 2;
	global_frame_parameters.game_time_sec = 12.5f;
	global_window_parameters.camera.position.x = 1.0f;
	global_window_parameters.camera.position.z = 3.0f;
	global_window_parameters.camera.forward.i = 1.0f;
	fog();

	environment.shader.base.type = _shader_type_environment;
	environment.environment.diffuse.base_map.index = 10;
	environment.environment.diffuse.primary_detail_map.index = 11;
	environment.environment.diffuse.bump_map.index = 12;
	environment.environment.diffuse.primary_detail_map_scale = 4.0f;
	environment.environment.reflection.cube_map.index = 13;
	environment.environment.reflection.view_perpendicular_brightness = 0.75f;
	environment.environment.reflection.view_parallel_brightness = 0.25f;
	environment.environment.specular.view_perpendicular_color.red = 1.0f;
	environment.environment.specular.view_parallel_color.blue = 0.5f;

	model.shader.base.type = _shader_type_model;
	model.model.base_map.index = 20;
	model.model.detail_map.index = 21;
	model.model.multipurpose_map.index = 30;
	model.model.reflection_cube_map.index = 14;
	model.model.translucency = 0.25f;
	model.model.map_u_scale = 2.0f;
	model.model.map_v_scale = 3.0f;
	model.model.detail_map_scale = 8.0f;
	model.model.detail_map_v_scale = 0.5f;
	model.model.detail_function = 2;
	model.model.detail_mask = 4;
	model.model.self_illumination_animation_period = 2.0f;
	model.model.self_illumination_animation_color_upper_bound.red = 0.5f;
	model.model.reflection_falloff_distance = 10.0f;
	model.model.reflection_cutoff_distance = 3.0f;
	model.model.perpendicular_brightness = 0.5f;
	model.model.perpendicular_tint_color.green = 1.0f;
	model.model.parallel_brightness = 0.125f;
	model.model.parallel_tint_color.red = 1.0f;

	plasma.shader.base.type = _shader_type_transparent_plasma;
	multipurpose_group.bitmaps.count = 2;

	colors[0].red = 0.5f; colors[0].green = 0.25f; colors[0].blue = 1.0f;
	colors[1].red = 0.25f; colors[1].green = 0.75f; colors[1].blue = 0.5f;
	parameters.animation.colors = colors;
	parameters.animation.values = values;
	parameters.unique_identifier = 77;
	parameters.skinning.node_matrices = nodes;
	parameters.skinning.node_matrix_count = 4;
	parameters.lighting.reflection_tint_color.alpha = 1.0f;
	parameters.lighting.reflection_tint_color.red = 0.5f;
	parameters.lighting.reflection_tint_color.green = 0.75f;
	parameters.lighting.reflection_tint_color.blue = 1.0f;
	parameters.centroid.x = 5.0f;
	parameters.centroid.y = 1.0f;
	parameters.base_map_scale.i = 1.5f;
	parameters.base_map_scale.j = 2.5f;
	vertices.type = _rasterizer_vertex_type_model_compressed;
	vertices.count = 300;

	trace("== models off\n");
	rasterizer_debug_options.draw_models = FALSE;
	_rasterizer_models_begin(FALSE);
	begin(0, 0, FALSE);
	draw(&model.shader, "off", FALSE);
	_rasterizer_model_end();
	_rasterizer_models_end();
	rasterizer_debug_options.draw_models = TRUE;

	trace("== the sky\n");
	_rasterizer_models_begin(TRUE);
	begin(0, 0, FALSE);
	draw(&environment.shader, "the sky's environment", FALSE);
	_rasterizer_model_end();
	_rasterizer_models_end();

	_rasterizer_models_begin(FALSE);
	fog_screen = TRUE;
	begin(1 << 7, 0, FALSE);
	environment_draws();
	model_draws();
	_rasterizer_model_end();
	fog_screen = FALSE;

	/* (first person, its states kept; planar fog; no z buffer) */
	global_window_parameters.fog.planar_mode = TRUE;
	begin((1 << 7) | (1 << 3), 0, TRUE);
	draw(&environment.shader, "environment, planar fog, no z buffer", FALSE);
	model.model.flags = 1 << 3;
	draw(&model.shader, "model, planar fog, no z buffer, alpha blended decal", FALSE);
	model.model.flags = 0;
	_rasterizer_model_end();
	begin(1 << 6, 0, FALSE);
	draw(&model.shader, "model, atmospheric fog but no planar fog, the camera above the plane", FALSE);
	_rasterizer_model_end();
	global_window_parameters.fog.plane.d = 8.0f;
	begin(1 << 6, 0, FALSE);
	draw(&model.shader, "model, below the plane", FALSE);
	_rasterizer_model_end();
	global_window_parameters.fog.plane.d = -2.0f;
	global_window_parameters.fog.planar_mode = FALSE;

	trace("== active camouflage\n");
	parameters.effect.intensity = 0.5f;
	begin(0, 1, FALSE);
	draw(&model.shader, "camouflaged model", FALSE);
	draw(&environment.shader, "camouflaged environment (skipped)", FALSE);
	_rasterizer_model_end();
	rasterizer_debug_options.active_camouflage_enabled = FALSE;
	begin(0, 1, FALSE);
	draw(&model.shader, "camouflage turned off", FALSE);
	_rasterizer_model_end();
	rasterizer_debug_options.active_camouflage_enabled = TRUE;
	parameters.effect.intensity = 0.0f;

	trace("== modifiers\n");
	parameters.effect.modifier_shader = &plasma.shader;
	parameters.effect.modifier_animation.values = values;
	plasma.intensity_exponent_source = 2;
	values[1] = 0.0f;
	begin(0, 0, FALSE);
	draw(&model.shader, "a plasma modifier at zero", FALSE);
	values[1] = 0.5f;
	draw(&model.shader, "a plasma modifier", FALSE);
	_rasterizer_model_end();
	begin(0, 2, FALSE);
	draw(&model.shader, "a modifier model (refused)", FALSE);
	_rasterizer_model_end();
	parameters.effect.modifier_shader = NULL;
	_rasterizer_models_end();

	/* (the backend's pixel words past the file's: the texture modes', whose
	state isn't its number, and the last) */
	trace("== the texture modes' and the last pixel word\n");
	rd_set_pixel_word(RD_PIXEL_WORD_TEXTURE_MODES, 0x21);
	rd_set_pixel_word(RD_PIXEL_WORDS - 1, 0x3);

	d3d8_log_end();
	return 0;
}
