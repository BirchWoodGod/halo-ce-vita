/*
The call trace's driver for rasterizer_xbox_shadows.c: shadows begun and
ended; a shadow begun (turned off, on another target, with and without the
shadow debug, its volume's radius asked for and not), its models begun,
drawn (two sided and not, alpha tested and not, another shader's, turned
off) and ended; the shadow drawn over the structure (set up once and drawn
again; the blur on, at the Xbox's map size and a larger one, and off; the
shadow debug; turned off) and ended, used and empty; on a Halo 2 level, with
its sun shadows softer and not.
*/

#include "cseries.h"
#include "game/game_globals.h"
#include "rasterizer/common/rasterizer_common.h"
#include "rasterizer/rasterizer_geometry.h"
#include "render/render.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "rasterizer/xbox/rasterizer_xbox_draw_primitives.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct rasterizer_frame_begin_parameters global_frame_parameters;
struct rasterizer_frame_statistics_globals rasterizer_frame_statistics;
struct pixel_shader_definition pixel_shader;
static struct game_globals_rasterizer_data rasterizer_data;
struct game_globals_rasterizer_data *global_rasterizer_data = &rasterizer_data;
int halo_perf_log_on;
unsigned long halo_perf_counters[64];

void _rasterizer_environment_shadows_begin(void);
boolean _rasterizer_environment_shadow_begin(long object_index, real_matrix4x3 const *shadow_matrix,
	real_rgb_color const *shadow_color, real object_bounding_radius, real *shadow_volume_bounding_radius);
void _rasterizer_environment_shadow_model_begin(struct rasterizer_model_begin_parameters const *parameters);
void _rasterizer_environment_shadow_model_end(void);
void _rasterizer_environment_shadow_model_draw(struct shader const *shader, short bitmap_index,
	struct triangle_buffer const *triangle_buffer, struct vertex_buffer const *vertex_buffer);
void _rasterizer_environment_shadow_end(void);
void _rasterizer_environment_shadow_draw(struct shader const *shader, short bitmap_index,
	long dynamic_triangle_buffer_index, long first_triangle_index, long triangle_count,
	struct vertex_buffer const *vertex_buffer);
void _rasterizer_environment_shadows_end(void);

/* (a model shader, as rasterizer_xbox_shadows.c lays it out) */
struct shader_model_definition
{
	struct shader shader;
	word flags;
	byte reserved2A[0x72];
	real_vector2d map_scale;
	struct tag_reference base_map;
	byte reservedB4[0x24];
	real detail_map_scale;
	struct tag_reference detail_map;
	real detail_map_v_scale;
	byte reservedF0[0xC];
	struct shader_texture_animation animation;
};

/* ---------- the game's functions it calls, logged */

static long map_scale = 1;
static boolean halo2_level;
static float halo2_sun_softness;

long halo_shadow_map_scale(void) { return map_scale; }
/* (Halo 2 mode's: a Halo 2 level, and its sun shadows' softness) */
boolean h2_shadows_level(void) { return halo2_level; }
float h2_shadows_sun_softness(void) { return halo2_sun_softness; }

void rasterizer_profile_begin(short profile) { trace("rasterizer_profile_begin %d\n", profile); }
void rasterizer_profile_end(short profile) { trace("rasterizer_profile_end %d\n", profile); }
void rasterizer_set_stencil_mode(long mode) { trace("rasterizer_set_stencil_mode %ld\n", mode); }

void rasterizer_set_target(short target, short mipmap_index, pixel32 background_color, boolean clear,
	boolean use_zbuffer)
{
	trace("rasterizer_set_target %d %d %lx %d %d\n", target, mipmap_index, (unsigned long)background_color, clear,
		use_zbuffer);
}

void rasterizer_set_target_as_texture(short stage, short target, short maximum_mipmap_level)
{
	trace("rasterizer_set_target_as_texture %d %d %d\n", stage, target, maximum_mipmap_level);
}

union point2d *rasterizer_set_texture(short stage, short bitmap_type, short bitmap_usage, long bitmap_definition_index,
	short bitmap_sequence_index)
{
	trace("rasterizer_set_texture %d %d %d %ld %d\n", stage, bitmap_type, bitmap_usage, bitmap_definition_index,
		bitmap_sequence_index);
	return NULL;
}

boolean rasterizer_set_texture_direct(short stage, long bitmap_group_index, short bitmap_index)
{
	trace("rasterizer_set_texture_direct %d %ld %d\n", stage, bitmap_group_index, bitmap_index);
	return TRUE;
}

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}

void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned long const *words = (unsigned long const *)definition;
	unsigned long index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / sizeof(*words); index++)
		trace(" %lx", words[index]);
	trace("\n");
}

void rasterizer_set_model_skinning(struct render_skinning const *skinning)
{
	trace("rasterizer_set_model_skinning %d\n", skinning->node_matrix_count);
}

struct shader *shader_get_and_verify_type(struct shader *shader, short type)
{
	trace("shader_get_and_verify_type %d %d\n", shader->base.type, type);
	return shader;
}

short shader_get_vertex_shader_permutation(struct shader const *shader)
{
	trace("shader_get_vertex_shader_permutation %d\n", shader->base.type);
	return 2;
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

void rasterizer_draw_static_triangles_static_vertices(struct triangle_buffer const *triangle_buffer,
	long first_triangle_index, long triangle_count, struct vertex_buffer const *vertex_buffer)
{
	(void)triangle_buffer;
	trace("rasterizer_draw_static_triangles_static_vertices %ld %ld %d\n", first_triangle_index, triangle_count,
		vertex_buffer->type);
}

void rasterizer_draw_dynamic_triangles_static_vertices(long dynamic_triangle_buffer_index, long first_triangle_index,
	long triangle_count, struct vertex_buffer const *vertex_buffer)
{
	trace("rasterizer_draw_dynamic_triangles_static_vertices %ld %ld %ld %d\n", dynamic_triangle_buffer_index,
		first_triangle_index, triangle_count, vertex_buffer->type);
}

long rasterizer_frame_statistics_count_static_vertices(struct triangle_buffer const *triangle_buffer,
	struct vertex_buffer const *vertex_buffer)
{
	(void)triangle_buffer; (void)vertex_buffer;
	return 3;
}

long rasterizer_frame_statistics_count_dynamic_vertices(long dynamic_triangle_buffer_index,
	long first_triangle_index, long triangle_count)
{
	(void)dynamic_triangle_buffer_index; (void)first_triangle_index;
	return triangle_count * 3;
}

pixel32 real_rgb_color_to_pixel32(real_rgb_color const *color)
{
	return 0xFF000000 | ((pixel32)(color->red * 255.0f) << 16) | ((pixel32)(color->green * 255.0f) << 8) |
		(pixel32)(color->blue * 255.0f);
}

/* ---------- the driver */

static struct shader_model_definition model;
static struct shader environment;
static real_matrix4x3 matrix;
static real_rgb_color color = { { 0.25f, 0.5f, 0.75f } };
static struct rasterizer_model_begin_parameters parameters;
static struct triangle_buffer triangles;
static struct vertex_buffer vertices;

static void shadow(char const *what, boolean models, boolean draw)
{
	real radius = 0.0f;
	boolean begun;

	trace("== shadow: %s\n", what);
	begun = _rasterizer_environment_shadow_begin(5, &matrix, &color, 2.0f, &radius);
	trace("begun %d radius %a\n", begun, (double)radius);
	if (models)
	{
		_rasterizer_environment_shadow_model_begin(&parameters);
		model.flags = 0;
		_rasterizer_environment_shadow_model_draw(&model.shader, 1, &triangles, &vertices);
		model.flags = 1 << 1;
		_rasterizer_environment_shadow_model_draw(&model.shader, 2, &triangles, &vertices);
		model.flags = 1 << 2;
		_rasterizer_environment_shadow_model_draw(&model.shader, 3, &triangles, &vertices);
		model.flags = 0;
		_rasterizer_environment_shadow_model_draw(&environment, 3, &triangles, &vertices);
		_rasterizer_environment_shadow_model_end();
	}
	_rasterizer_environment_shadow_end();
	if (draw)
	{
		_rasterizer_environment_shadow_draw(&environment, 0, 4, 10, 20, &vertices);
		_rasterizer_environment_shadow_draw(&environment, 0, 4, 30, 5, &vertices);
	}
}

int main(void)
{
	static real_matrix4x3 nodes[2];

	d3d8_log_begin();
	matrix.forward.i = 1.0f;
	matrix.left.j = 1.0f;
	matrix.up.k = 1.0f;
	matrix.position.x = 2.0f;
	matrix.position.y = -1.0f;
	matrix.position.z = 0.5f;
	rasterizer_data.linear_corner_fade.index = 50;
	rasterizer_data.vector_normalization.index = 51;
	model.shader.base.type = 4;
	model.base_map.index = 20;
	model.map_scale.i = 2.0f;
	model.map_scale.j = 3.0f;
	model.detail_map_scale = 8.0f;
	model.detail_map_v_scale = 0.5f;
	environment.base.type = 3;
	parameters.skinning.node_matrices = nodes;
	parameters.skinning.node_matrix_count = 2;
	parameters.base_map_scale.i = 1.5f;
	parameters.base_map_scale.j = 2.5f;
	triangles.count = 40;
	vertices.type = _rasterizer_vertex_type_model_compressed;
	vertices.count = 60;
	rasterizer_debug_options.statistics_mode = 2;

	_rasterizer_environment_shadows_begin();
	rasterizer_debug_options.draw_environment_shadows = FALSE;
	shadow("turned off", TRUE, TRUE);
	rasterizer_debug_options.draw_environment_shadows = TRUE;
	global_window_parameters.rasterizer_target = 1;
	shadow("another target", TRUE, TRUE);
	global_window_parameters.rasterizer_target = 0;
	shadow("the blur off", TRUE, TRUE);
	rasterizer_debug_options.shadow_convolution_enabled = TRUE;
	shadow("the blur", TRUE, TRUE);
	map_scale = 4;
	shadow("the blur of a larger map", TRUE, TRUE);
	map_scale = 1;
	rasterizer_debug_options.shadow_debug_enabled = TRUE;
	shadow("the shadow debug", TRUE, TRUE);
	rasterizer_debug_options.shadow_debug_enabled = FALSE;
	halo2_level = TRUE;
	shadow("a Halo 2 level", TRUE, TRUE);
	halo2_sun_softness = 1.5f;
	shadow("a Halo 2 level's softer sun shadows", TRUE, TRUE);
	halo2_level = FALSE;
	halo2_sun_softness = 0.0f;
	shadow("empty", FALSE, TRUE);
	shadow("empty again", FALSE, FALSE);
	trace("== no volume radius asked for\n");
	_rasterizer_environment_shadow_begin(6, &matrix, &color, 1.0f, NULL);
	_rasterizer_environment_shadow_end();
	_rasterizer_environment_shadows_end();

	d3d8_log_end();
	return 0;
}
