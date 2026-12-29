/*
RASTERIZER_XBOX_MODELS.C

symbols in this file:
0015A150 01b0:
	_D3DDevice_SetRenderState (0000)
0015A300 0050:
	_D3DDevice_SetTextureStageState (0000)
0015A350 03f0:
	_set_environment_shader_pixel_shader (0000)
0015A740 0220:
	_IDirect3DDevice8_SetRenderState@12 (0000)
0015A960 0060:
	_IDirect3DDevice8_SetTextureStageState@16 (0000)
0015A9C0 0010:
	_IDirect3DDevice8_SetVertexShaderConstant@16 (0000)
0015A9D0 0040:
	__rasterizer_models_begin (0000)
0015AA10 0080:
	__rasterizer_model_end (0000)
0015AA90 0030:
	__rasterizer_models_end (0000)
0015AAC0 0040:
	_rasterizer_model_ambient_reflection_tint (0000)
0015AB00 0c20:
	_rasterizer_model_draw_environment_shader (0000)
0015B720 01c0:
	__rasterizer_model_begin (0000)
0015B8E0 0510:
	__rasterizer_model_transparent_geometry_submit (0000)
0015BDF0 1430:
	__rasterizer_model_draw (0000)
00291818 0042:
	??_C@_0EC@KBJMJLJB@detail_mask?$DO?$DN0?5?$CG?$CG?5detail_mask?$DMNU@ (0000)
00291860 004e:
	??_C@_0EO@GAMPAHAK@detail_function?$DO?$DN0?5?$CG?$CG?5detail_fun@ (0000)
002918B0 0038:
	??_C@_0DI@FGKEFDJL@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
002918E8 0011:
	??_C@_0BB@BMPHCOIP@local_parameters?$AA@ (0000)
002918FC 002f:
	??_C@_0CP@IHIFHMCH@cc0_error?4blue?5?$DO?$DN0?40f?5?$CG?$CG?5cc0_err@ (0000)
0029192C 002f:
	??_C@_0CP@KGDHFBB@cc0_error?4green?$DO?$DN0?40f?5?$CG?$CG?5cc0_err@ (0000)
0029195C 002d:
	??_C@_0CN@LKMEOKHH@cc0_error?4red?5?$DO?$DN0?40f?5?$CG?$CG?5cc0_erro@ (0000)
0029198C 0023:
	??_C@_0CD@OECGPNGC@cc1?4blue?5?$DO?$DN0?40f?5?$CG?$CG?5cc1?4blue?5?$DM?$DN1?4@ (0000)
002919B0 0023:
	??_C@_0CD@DFKMLKHD@cc1?4green?$DO?$DN0?40f?5?$CG?$CG?5cc1?4green?$DM?$DN1?4@ (0000)
002919D4 0021:
	??_C@_0CB@CPJFGMCD@cc1?4red?5?$DO?$DN0?40f?5?$CG?$CG?5cc1?4red?5?$DM?$DN1?40f@ (0000)
002919F8 0023:
	??_C@_0CD@EPNLIMOH@cc0?4blue?5?$DO?$DN0?40f?5?$CG?$CG?5cc0?4blue?5?$DM?$DN1?4@ (0000)
00291A1C 0023:
	??_C@_0CD@JOFBMLPG@cc0?4green?$DO?$DN0?40f?5?$CG?$CG?5cc0?4green?$DM?$DN1?4@ (0000)
00291A40 0021:
	??_C@_0CB@PMOEFNHH@cc0?4red?5?$DO?$DN0?40f?5?$CG?$CG?5cc0?4red?5?$DM?$DN1?40f@ (0000)
00291A68 0074:
	??_C@_0HE@IBEOFMMD@global_window_parameters?4fog?4atm@ (0000)
00291ADC 0039:
	??_C@_0DJ@MAOJHDPF@group?9?$DOactive_camouflage_transpa@ (0000)
00291B18 0030:
	??_C@_0DA@GOHJDLCN@local_parameters?9?$DOeffect?4source_@ (0000)
00291B48 0032:
	??_C@_0DC@CEHNCDIC@shader_type_is_valid_for_model?$CIs@ (0000)
00291B7C 003b:
	??_C@_0DL@NALNBEEB@?$CD?$CD?$CD?5ERROR?5model?5effect?5type?5?$CD?$CFd?5@ (0000)
00291BB8 0045:
	??_C@_0EF@FGOGCHIG@diffuse_change_color?4blue?5?$DO?$DN0?40f@ (0000)
00291C00 0045:
	??_C@_0EF@PPFPLJEH@diffuse_change_color?4green?$DO?$DN0?40f@ (0000)
00291C48 0043:
	??_C@_0ED@PEIKOPIA@diffuse_change_color?4red?5?$DO?$DN0?40f?5@ (0000)
00291C8C 003b:
	??_C@_0DL@BIOGNNCB@external_color?9?$DOblue?5?$DO?$DN0?40f?5?$CG?$CG?5e@ (0000)
00291CC8 003b:
	??_C@_0DL@HMDMJINO@external_color?9?$DOgreen?$DO?$DN0?40f?5?$CG?$CG?5e@ (0000)
00291D04 0039:
	??_C@_0DJ@CNNDHOMN@external_color?9?$DOred?5?$DO?$DN0?40f?5?$CG?$CG?5ex@ (0000)
00291D40 004b:
	??_C@_0EL@GNHHGHCF@self_illumination_color?4blue?5?$DO?$DN0@ (0000)
00291D90 004b:
	??_C@_0EL@HBGILNPJ@self_illumination_color?4green?$DO?$DN0@ (0000)
00291DE0 0049:
	??_C@_0EJ@FOGGPAPE@self_illumination_color?4red?5?$DO?$DN0?4@ (0000)
00291E2C 003d:
	??_C@_0DN@HPMCIMLL@shader_model?9?$DOmodel?4self_illumin@ (0000)
00291E6C 0038:
	??_C@_0DI@PCENFHCM@local_model_effect_type?$DN?$DN_render@ (0000)
00291EA4 0026:
	??_C@_0CG@IGIAPBFN@shader?9?$DObase?4type?$DN?$DN_shader_type_@ (0000)
0030CEFB 0001:
	_local_pixel_shader_dirty_flag (0000)
00465D68 00bf:
	_rasterizer_models_globals (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#define REAL_MATH_EXTERNAL_POINT_FROM_LINE3D
#include "bitmaps/bitmap_color_conversion.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_group_internal.h"
#include "math/periodic_functions.h"
#include "math/real_math.h"
#undef REAL_MATH_EXTERNAL_POINT_FROM_LINE3D
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_models.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "render/render.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"

#include "rasterizer/render_device_d3d8.h"

#include "interface/progress_bar_internal.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "rasterizer/xbox/rasterizer_xbox_draw_primitives.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "rasterizer/xbox/rasterizer_xbox_models.h"
#ifdef HALO_64BIT
#include "rasterizer/rasterizer_model_types.h"

/* rasterizer_frame_statistics.h; its globals clash with this file's own */
long rasterizer_frame_statistics_count_static_vertices(
	struct triangle_buffer const *triangle_buffer,
	struct vertex_buffer const *vertex_buffer);
#endif

#include "needler_lighting.h" /* port: port/linux/game/needler_lighting.c */
#include "ammo_counter_lighting.h" /* port: port/linux/game/ammo_counter_lighting.c */
#include "opensauce_shader_extensions.h" /* port: port/common/modes/opensauce/game/opensauce_shader_extensions.c */
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "stubbs_looks.h" /* port: port/common/modes/stubbs/game/stubbs_looks.c */

/* ---------- constants */

enum
{
	_rasterizer_geometry_no_sort_bit = 0,
	_rasterizer_geometry_no_queue_bit = 1,
	_rasterizer_geometry_no_fog_bit = 2,
	_rasterizer_geometry_no_zbuffer_bit = 3,
	_rasterizer_geometry_atmospheric_fog_but_no_planar_fog_bit = 6,
	_rasterizer_geometry_first_person_bit = 7,
	RASTERIZER_STENCIL_MODE_WRITE = 1,
	RASTERIZER_STENCIL_MODE_REJECT = 2,
	_render_model_effect_type_none = 0,
	_render_model_effect_type_active_camouflage,
	_render_model_effect_type_modifier,
	_rasterizer_statistics_mode_summary = 1,
	_rasterizer_statistics_mode_enabled = 2,
	_rasterizer_vertex_shader_model = 10,
	NUMBER_OF_SHADER_MODEL_DETAIL_FUNCTIONS = 3,
	NUMBER_OF_SHADER_MODEL_DETAIL_MASKS = 9,
};

enum
{
	_shader_type_screen = 0,
	_shader_type_effect,
	_shader_type_decal,
	_shader_type_environment,
	_shader_type_model,
	_shader_type_transparent_generic,
	_shader_type_transparent_chicago,
	_shader_type_transparent_water,
	_shader_type_transparent_glass,
	_shader_type_transparent_meter,
	_shader_type_transparent_plasma,
};

enum
{
	NUMBER_OF_SHADER_ANIMATION_FUNCTIONS = 4,
	NUMBER_OF_SHADER_ANIMATION_SOURCES = 5,
};

enum
{
	_shader_model_self_illumination_no_random_phase_bit = 0,
};

enum
{
	_shader_detail_mask_none = 0,
};

enum
{
	_shader_environment_alpha_tested_bit = 0,
	_shader_environment_bump_map_is_specular_mask_bit,
	_shader_environment_true_atmospheric_fog_bit,
};

enum
{
	_shader_model_detail_after_reflection_bit = 0,
	_shader_model_two_sided_bit,
	_shader_model_not_alpha_tested_bit,
	_shader_model_alpha_blended_decal_bit,
	_shader_model_true_atmospheric_fog_bit,
	_shader_model_nocull_two_sided_bit,
};

enum
{
	_fog_definition_atmosphere_dominant_bit = 1,
};

enum
{
	_model_vertex_shader_permutation_planar_fog = 0,
	_model_vertex_shader_permutation_lights,
	_model_vertex_shader_permutation_reflection,
	_model_vertex_shader_permutation_reflection_one_node,
	NUMBER_OF_MODEL_VERTEX_SHADER_PERMUTATIONS
};

/* ---------- structures */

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

struct render_sort_filth
{
	short *previous_group_presorted_index_reference;
	short *next_group_presorted_index_reference;
	short group_index;
	short next_part_index;
	short part_index;
	word pad0A;
#ifndef HALO_64BIT
};

struct transparent_geometry_group
{
	unsigned long geometry_flags;
	long object_index;
	long source_object_index;
	struct shader *shader;
	short shader_permutation_index;
	word pad12;
	struct render_model_effect effect;
	real_vector2d model_base_map_scale;
	long dynamic_triangle_buffer_index;
	struct triangle_buffer const *triangle_buffer;
	long first_triangle_index;
	long triangle_count;
	long dynamic_vertex_buffer_index;
	struct vertex_buffer const *vertex_buffer;
	struct bitmap_data const *lightmap;
	real_matrix4x3 const *node_matrices;
	short node_matrix_count;
	word pad66;
	struct render_lighting const *lighting;
	struct render_animation const *animation;
	real z_sort;
	real_point3d centroid;
	real_plane3d plane;
	long sorted_index;
	short previous_group_presorted_index;
	short next_group_presorted_index;
	long active_camouflage_transparent_source_object_index;
	boolean sort_last;
	boolean cortana_hack;
	byte pad9E[2];
#endif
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

typedef char verify_rasterizer_model_parameters_skinning_offset[
	offsetof(struct rasterizer_model_begin_parameters, skinning) == 0x08
		? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_rasterizer_model_parameters_lighting_offset[
	offsetof(struct rasterizer_model_begin_parameters, lighting) == 0x10
		? 1 : -1];
typedef char verify_rasterizer_model_parameters_effect_offset[
	offsetof(struct rasterizer_model_begin_parameters, effect) == 0x8C
		? 1 : -1];
#endif
typedef char verify_rasterizer_models_window_fog_offset[
	offsetof(struct rasterizer_window_begin_parameters, fog) == 0x1E8
		? 1 : -1];
typedef char verify_rasterizer_models_statistics_skinning_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		vertex_shader_skinning_constant_bytes) == 0x150 ? 1 : -1];
typedef char verify_rasterizer_models_statistics_pushbuffer_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		pixel_shader_pushbuffer_bytes) == 0x15C ? 1 : -1];
typedef char verify_rasterizer_models_statistics_vertex_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		model_vertex_count) == 0xD8 ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_rasterizer_model_parameters_position_offset[
	offsetof(struct rasterizer_model_begin_parameters, centroid) == 0xB4
		? 1 : -1];
typedef char verify_rasterizer_model_parameters_texture_scale_offset[
	offsetof(struct rasterizer_model_begin_parameters, base_map_scale) == 0xC4
		? 1 : -1];
typedef char verify_rasterizer_model_lighting_reflection_tint_offset[
	offsetof(struct rasterizer_model_begin_parameters, lighting.reflection_tint_color)
		== 0x5C ? 1 : -1];
typedef char verify_rasterizer_model_parameters_effect_source_offset[
	offsetof(
		struct rasterizer_model_begin_parameters,
		effect.source_object_index) == 0x98 ? 1 : -1];
typedef char verify_transparent_geometry_group_size[
	sizeof(struct transparent_geometry_group) == 0xA0 ? 1 : -1];
typedef char verify_transparent_geometry_group_z_sort_offset[
	offsetof(struct transparent_geometry_group, z_sort) == 0x70 ? 1 : -1];
typedef char verify_transparent_geometry_group_plane_offset[
	offsetof(struct transparent_geometry_group, plane) == 0x80 ? 1 : -1];
typedef char verify_transparent_geometry_group_cortana_hack_offset[
	offsetof(struct transparent_geometry_group, cortana_hack) == 0x9D
		? 1 : -1];
#endif
typedef char verify_rasterizer_models_statistics_transparent_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		transparent_model_vertex_count) == 0xE4 ? 1 : -1];
typedef char verify_rasterizer_model_pixel_shader_size[
	sizeof(struct pixel_shader_definition) == 0xF0 ? 1 : -1];
typedef char verify_shader_environment_base_map_offset[
	offsetof(struct shader_environment_definition, environment.diffuse.base_map)
		== 0x88 ? 1 : -1];
typedef char verify_shader_environment_detail_function_offset[
	offsetof(
		struct shader_environment_definition,
		environment.diffuse.detail_map_function) == 0xB0 ? 1 : -1];
typedef char verify_shader_environment_bump_map_offset[
	offsetof(struct shader_environment_definition, environment.diffuse.bump_map)
		== 0x128 ? 1 : -1];
typedef char verify_shader_environment_specular_offset[
	offsetof(
		struct shader_environment_definition,
		environment.specular.view_perpendicular_color) == 0x2A8 ? 1 : -1];
typedef char verify_shader_environment_reflection_offset[
	offsetof(
		struct shader_environment_definition,
		environment.reflection.view_perpendicular_brightness) == 0x2F4 ? 1 : -1];
typedef char verify_shader_environment_cube_map_offset[
	offsetof(
		struct shader_environment_definition,
		environment.reflection.cube_map) == 0x324 ? 1 : -1];

#ifndef HALO_64BIT
typedef char verify_rasterizer_model_parameters_effect_shader_offset[
	offsetof(struct rasterizer_model_begin_parameters, effect.modifier_shader) == 0xA8
		? 1 : -1];
#endif
#ifndef HALO_64BIT
typedef char verify_rasterizer_model_parameters_effect_animation_offset[
	offsetof(struct rasterizer_model_begin_parameters, effect.modifier_animation) == 0xAC
		? 1 : -1];
#endif
typedef char verify_rasterizer_models_statistics_vertex_shader_work_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		vertex_shader_instruction_count) == 0x158 ? 1 : -1];
typedef char verify_rasterizer_models_statistics_vertex_shader_accum_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		model_vertex_shader_work_accumulated) == 0x168 ? 1 : -1];
typedef char verify_shader_plasma_intensity_exponent_source_offset[
	offsetof(
		struct shader_transparent_plasma_definition,
		intensity_exponent_source) == 0x2C ? 1 : -1];
typedef char verify_shader_model_translucency_offset[
	offsetof(struct shader_model_definition, model.translucency) == 0x38
		? 1 : -1];
typedef char verify_shader_model_change_color_source_offset[
	offsetof(struct shader_model_definition, model.change_color_source) == 0x4C
		? 1 : -1];
typedef char verify_shader_model_self_illumination_flags_offset[
	offsetof(
		struct shader_model_definition,
		model.self_illumination_flags) == 0x6C ? 1 : -1];
typedef char verify_shader_model_self_illumination_period_offset[
	offsetof(
		struct shader_model_definition,
		model.self_illumination_animation_period) == 0x74 ? 1 : -1];
typedef char verify_shader_model_self_illumination_upper_bound_offset[
	offsetof(
		struct shader_model_definition,
		model.self_illumination_animation_color_upper_bound) == 0x84 ? 1 : -1];
typedef char verify_shader_model_map_u_scale_offset[
	offsetof(struct shader_model_definition, model.map_u_scale) == 0x9C
		? 1 : -1];
typedef char verify_shader_model_base_map_offset[
	offsetof(struct shader_model_definition, model.base_map.index) == 0xB0
		? 1 : -1];
typedef char verify_shader_model_multipurpose_map_offset[
	offsetof(struct shader_model_definition, model.multipurpose_map.index) ==
		0xC8 ? 1 : -1];
typedef char verify_shader_model_detail_function_offset[
	offsetof(struct shader_model_definition, model.detail_function) == 0xD4
		? 1 : -1];
typedef char verify_shader_model_detail_map_scale_offset[
	offsetof(struct shader_model_definition, model.detail_map_scale) == 0xD8
		? 1 : -1];
typedef char verify_shader_model_detail_map_offset[
	offsetof(struct shader_model_definition, model.detail_map.index) == 0xE8
		? 1 : -1];
typedef char verify_shader_model_detail_map_v_scale_offset[
	offsetof(struct shader_model_definition, model.detail_map_v_scale) == 0xEC
		? 1 : -1];
typedef char verify_shader_model_texture_animation_offset[
	offsetof(struct shader_model_definition, model.texture_animation) == 0xFC
		? 1 : -1];
typedef char verify_shader_model_reflection_falloff_offset[
	offsetof(
		struct shader_model_definition,
		model.reflection_falloff_distance) == 0x13C ? 1 : -1];
typedef char verify_shader_model_perpendicular_brightness_offset[
	offsetof(
		struct shader_model_definition,
		model.perpendicular_brightness) == 0x144 ? 1 : -1];
typedef char verify_shader_model_parallel_brightness_offset[
	offsetof(struct shader_model_definition, model.parallel_brightness) ==
		0x154 ? 1 : -1];
typedef char verify_shader_model_reflection_cube_map_offset[
	offsetof(
		struct shader_model_definition,
		model.reflection_cube_map.index) == 0x170 ? 1 : -1];

/* ---------- globals */

static struct render_animation const *transparent_geometry_cached_animation = NULL;
static struct render_lighting const *transparent_geometry_cached_lighting = NULL;
static short transparent_geometry_cached_node_matrix_count = 0;
static real_matrix4x3 const *transparent_geometry_cached_node_matrices = NULL;
static struct transparent_geometry_group immediate_transparent_geometry_group = {0};
static struct rasterizer_model_begin_parameters const *local_parameters = NULL;
static boolean local_parameters_queued_flag = FALSE;
static short local_model_effect_type = 0;
static boolean local_sky_flag = FALSE;
#ifdef HALO_HALO2
boolean h2_rules_sky_fogged(void);   /* (port/linux/game/halo2/h2_rules.c) */
#endif
static boolean local_planar_fog_flag = FALSE;
static boolean local_environment_fog_screen_flag = FALSE;
static boolean local_do_not_change_z_stencil_states = FALSE;
static boolean local_reported_too_many_transparent_geometry_groups = FALSE;
static boolean local_pixel_shader_dirty_flag = TRUE;
#ifdef HALO_CONSOLE_MODEL_PARTS
/* (port) what a model's parts share, worked out at its first part and kept
until the next rasterizer_model_begin: the camera's distance to the model's
centroid, the fog's combiner colours (from that distance and the window's
fog), and the seeded phase of the self-illumination (from the model's
unique identifier) - each part worked them out again, the same */
static boolean local_model_constants_valid = FALSE;
static real local_model_camera_distance;
static boolean local_model_fog_valid = FALSE;
static pixel32 local_model_cc0_pixel, local_model_cc0_error_pixel, local_model_cc1_pixel;
static boolean local_model_phase_valid = FALSE;
static real local_model_self_illumination_phase;
#endif
#ifdef HALO_CONSOLE_MODEL_PARTS
/* (port) the device's count of state changes (halo_d3d_state_serial, the
console's renderer's) when the last part had set its states: while it is the
same, no draw changed a state since, and the states every part sets alike
(the culling, the colour writes, the blend function, the alpha reference,
the stages' addressing and filters) are as that part left them */
unsigned long halo_d3d_state_serial(void);
static boolean local_static_states_valid = FALSE;
static unsigned long local_static_states_serial;
#define MODEL_STATIC_STATE if (set_static_states)
/* (a call's parts: all of them, or only the ones that change part to part) */
#define MODEL_STATIC_PARTS(all, changing) (set_static_states ? (all) : (changing))
#else
#define MODEL_STATIC_STATE
#define MODEL_STATIC_PARTS(all, changing) (all)
#endif
/* (the parts a map's sampler sets: its addressing (and a cube map's third
way) and its filters; and the blend's: all four) */
#define MODELS_SAMPLER_PARTS (_rd_sampler_address_u_bit | _rd_sampler_address_v_bit | _rd_sampler_magnify_bit | \
	_rd_sampler_minify_bit | _rd_sampler_mip_bit)
#define MODELS_SAMPLER_CUBE_PARTS (MODELS_SAMPLER_PARTS | _rd_sampler_address_w_bit)
#define MODELS_BLEND_PARTS (_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit | \
	_rd_blend_operation_bit)
/* (the maps' samplers: wrapped, or clamped (a cube map's three ways), and
linear) */
static struct rd_sampler const models_wrap_linear =
{
	RD_SIZE(struct rd_sampler), { 0 }, { _rd_address_wrap, _rd_address_wrap, 0 },
	_rd_filter_linear, _rd_filter_linear, _rd_filter_linear, 0, 0, 0, 0.0f, 0
};
static struct rd_sampler const models_clamp_linear =
{
	RD_SIZE(struct rd_sampler), { 0 }, { _rd_address_clamp, _rd_address_clamp, _rd_address_clamp },
	_rd_filter_linear, _rd_filter_linear, _rd_filter_linear, 0, 0, 0, 0.0f, 0
};
extern boolean rasterizer_model_cortana_hack;

#ifdef HALO_CUSTOM_EDITION
/* port: a Custom Edition map's model shader's multipurpose map set from the
copy port/common/content/game/ce_models.c made of its bitmap (one also drawn as a
base or detail map, its channels kept there), whose texture samples Halo
PC's channels: FALSE when there is none, and the map is set as it always is
(rasterizer_set_texture). A shader flagged with the Xbox's order (MCC's
"multipurpose map uses og xbox channel order") draws the bitmap itself */
static boolean rasterizer_set_ce_multipurpose_texture(
	struct shader_model_definition const *shader_model,
	short shader_permutation_index)
{
	extern void const *ce_models_multipurpose_bitmap(void const *bitmap);
	long bitmap_definition_index = shader_model->model.multipurpose_map.index;
	struct bitmap_data const *copy;
	long bitmap_count;

	if (bitmap_definition_index == NONE || TEST_FLAG(shader_model->model.flags, 6))
		return FALSE;
	bitmap_count = bitmap_group_get(bitmap_definition_index)->bitmaps.count;
	if (bitmap_count <= 0)
		return FALSE;
	copy = ce_models_multipurpose_bitmap(bitmap_group_try_and_get_bitmap(
		bitmap_definition_index,
		shader_permutation_index % bitmap_count));
	/* (a 2D bitmap, as rasterizer_set_texture asks of it: type 0) */
	if (!copy || copy->type != 0)
		return FALSE;
	rasterizer_set_texture_bitmap_data(2, copy);
	return TRUE;
}
#endif

/* ---------- public code */

void rasterizer_model_ambient_reflection_tint(
	real alpha,
	real red,
	real green,
	real blue)
{
	if (global_rasterizer_model_ambient_reflection_tint)
	{
		global_rasterizer_model_ambient_reflection_tint->alpha = alpha;
		global_rasterizer_model_ambient_reflection_tint->red = red;
		global_rasterizer_model_ambient_reflection_tint->green = green;
		global_rasterizer_model_ambient_reflection_tint->blue = blue;
	}

	return;
}

/* ---------- private code */

void _rasterizer_models_begin(
	boolean sky)
{
	if (rasterizer_debug_options.draw_models)
	{
		local_pixel_shader_dirty_flag = TRUE;
#ifdef HALO_CONSOLE_MODEL_PARTS
		local_static_states_valid = FALSE;
#endif
		local_sky_flag = sky;
		if (sky)
		{
			rasterizer_profile_begin(_rasterizer_profile_model_sky);
		}
		else
		{
			rasterizer_profile_begin(_rasterizer_profile_models);
		}
	}

	return;
}

void _rasterizer_models_end(
	void)
{
	if (rasterizer_debug_options.draw_models)
	{
		if (local_sky_flag)
		{
			rasterizer_profile_end(_rasterizer_profile_model_sky);
		}
		else
		{
			rasterizer_profile_end(_rasterizer_profile_models);
		}
	}

	return;
}

void _rasterizer_model_end(
	void)
{
	if (rasterizer_debug_options.draw_models)
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			1491,
			local_parameters);
		if (local_environment_fog_screen_flag)
		{
			rasterizer_environment_fog_screen_model_end();
		}
		if (TEST_FLAG(
				local_parameters->geometry_flags,
				_rasterizer_geometry_first_person_bit) &&
			!local_do_not_change_z_stencil_states)
		{
			rasterizer_set_stencil_mode(RASTERIZER_STENCIL_MODE_REJECT);
			rasterizer_set_frustum_z(0.0f, 0.0f);
		}
		HALO3_HOOK_MODEL_END() local_parameters = NULL;
	}

	return;
}

void _rasterizer_model_begin(
	struct rasterizer_model_begin_parameters const *parameters,
	boolean do_not_change_z_stencil_states)
{
	unsigned long skinning_work;
	unsigned long lighting_work;
	real camera_plane_distance;

	if (rasterizer_debug_options.draw_models)
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			587,
			parameters);
		if (TEST_FLAG(
				parameters->geometry_flags,
				_rasterizer_geometry_first_person_bit) &&
			!do_not_change_z_stencil_states)
		{
			rasterizer_set_stencil_mode(RASTERIZER_STENCIL_MODE_WRITE);
			rasterizer_set_frustum_z(
				rasterizer_globals.first_person_weapon_near_clip_distance,
				rasterizer_globals.first_person_weapon_far_clip_distance);
		}

		local_parameters = parameters; HALO3_HOOK_MODEL_BEGIN(local_sky_flag, parameters)
		local_parameters_queued_flag = FALSE;
#ifdef HALO_CONSOLE_MODEL_PARTS
		local_model_constants_valid = FALSE;
		local_model_fog_valid = FALSE;
		local_model_phase_valid = FALSE;
#endif
		local_do_not_change_z_stencil_states =
			do_not_change_z_stencil_states;

		if (rasterizer_debug_options.active_camouflage_enabled &&
			global_window_parameters.rasterizer_target == 0 &&
			parameters->effect.type == _render_model_effect_type_active_camouflage &&
			parameters->effect.intensity > 0.0f)
		{
			local_model_effect_type =
				_render_model_effect_type_active_camouflage;
		}
		else if (parameters->effect.type ==
			_render_model_effect_type_modifier)
		{
			local_model_effect_type =
				_render_model_effect_type_modifier;
		}
		else
		{
			skinning_work = rasterizer_frame_statistics.vertex_shader_skinning_constant_bytes;
			rasterizer_set_model_skinning(&parameters->skinning);
			skinning_work =
				rasterizer_frame_statistics.vertex_shader_skinning_constant_bytes - skinning_work;
			lighting_work = rasterizer_frame_statistics.vertex_shader_lighting_constant_bytes;
			rasterizer_set_model_lighting(&parameters->lighting);
			rasterizer_frame_statistics.model_skinning_constant_bytes +=
				skinning_work;
			rasterizer_frame_statistics.model_lighting_constant_bytes +=
				rasterizer_frame_statistics.vertex_shader_lighting_constant_bytes - lighting_work;
			local_model_effect_type = _render_model_effect_type_none;
		}

		camera_plane_distance =
			global_window_parameters.camera.position.x *
				global_window_parameters.fog.plane.n.i +
			global_window_parameters.camera.position.y *
				global_window_parameters.fog.plane.n.j +
			global_window_parameters.camera.position.z *
				global_window_parameters.fog.plane.n.k -
			global_window_parameters.fog.plane.d;
		local_planar_fog_flag =
			global_window_parameters.fog.planar_mode &&
			!TEST_FLAG(
				parameters->geometry_flags,
				_rasterizer_geometry_no_fog_bit) &&
			(!TEST_FLAG(
				parameters->geometry_flags,
				_rasterizer_geometry_atmospheric_fog_but_no_planar_fog_bit) ||
			camera_plane_distance < 0.0f);

		if (!local_sky_flag &&
			rasterizer_environment_fog_screen_model_begin(parameters))
		{
			local_environment_fog_screen_flag = TRUE;
		}
		else
		{
			local_environment_fog_screen_flag = FALSE;
		}

		if (rasterizer_debug_options.statistics_mode ==
			_rasterizer_statistics_mode_enabled)
		{
			rasterizer_frame_statistics.model_count++;
		}
	}

	return;
}

/* ---------- private code */

static void set_environment_shader_pixel_shader(
	pixel32 detail_color,
	short detail_function,
	short detail_mask,
	pixel32 base_color,
	pixel32 fog_color,
	pixel32 fog_error_color,
	pixel32 atmospheric_fog_color,
	boolean double_diffuse_intensity,
	boolean true_atmospheric_fog)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
		106,
		detail_function>=0 && detail_function<NUMBER_OF_SHADER_MODEL_DETAIL_FUNCTIONS);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
		107,
		detail_mask>=0 && detail_mask<NUMBER_OF_SHADER_MODEL_DETAIL_MASKS);

	{
		unsigned long detail_mask_alpha_inputs[
			NUMBER_OF_SHADER_MODEL_DETAIL_MASKS] =
			{
				PS_REGISTER_ONE,
				PS_REGISTER_R1 | PS_INPUTMAPPING_UNSIGNED_INVERT,
				PS_REGISTER_R1,
				PS_REGISTER_R0 | PS_CHANNEL_ALPHA |
					PS_INPUTMAPPING_UNSIGNED_INVERT,
				PS_REGISTER_R0 | PS_CHANNEL_ALPHA,
				PS_REGISTER_T1 | PS_CHANNEL_ALPHA |
					PS_INPUTMAPPING_UNSIGNED_INVERT,
				PS_REGISTER_T1 | PS_CHANNEL_ALPHA,
				PS_REGISTER_T2 | PS_CHANNEL_ALPHA |
					PS_INPUTMAPPING_UNSIGNED_INVERT,
				PS_REGISTER_T2 | PS_CHANNEL_ALPHA,
			};
		unsigned long detail_function_alpha_inputs[
			NUMBER_OF_SHADER_MODEL_DETAIL_FUNCTIONS] =
			{
				PS_REGISTER_ONE_HALF,
				PS_REGISTER_ONE,
				PS_REGISTER_ONE_HALF,
			};

		pixel_shader.constant_0[2] = base_color;
		pixel_shader.constant_0[1] = detail_color;
		pixel_shader.rgb_inputs[3] = PS_COMBINERINPUTS(
			detail_mask_alpha_inputs[detail_mask] ^
				PS_INPUTMAPPING_UNSIGNED_INVERT,
			detail_function_alpha_inputs[detail_function],
			detail_mask_alpha_inputs[detail_mask],
			PS_REGISTER_T1);
	}

	if (double_diffuse_intensity)
	{
		unsigned long detail_function_rgb_inputs[
			NUMBER_OF_SHADER_MODEL_DETAIL_FUNCTIONS] =
			{
				PS_COMBINERINPUTS(
					PS_REGISTER_R0,
					PS_REGISTER_T1,
					PS_REGISTER_R0,
					PS_REGISTER_T1),
				PS_COMBINERINPUTS(
					PS_REGISTER_R0,
					PS_REGISTER_T1,
					PS_REGISTER_ZERO,
					PS_REGISTER_ZERO),
				PS_COMBINERINPUTS(
					PS_REGISTER_R0,
					PS_REGISTER_ONE,
					PS_REGISTER_T1 | PS_INPUTMAPPING_EXPAND_NORMAL,
					PS_REGISTER_ONE),
			};

		pixel_shader.rgb_inputs[6] = PS_COMBINERINPUTS(
			PS_REGISTER_T0,
			PS_REGISTER_V0,
			PS_REGISTER_T3,
			PS_REGISTER_R1 | PS_CHANNEL_ALPHA);
		pixel_shader.rgb_outputs[6] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[7] =
			detail_function_rgb_inputs[detail_function];
		pixel_shader.rgb_outputs[7] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
	}
	else
	{
		unsigned long detail_function_rgb_inputs[
			NUMBER_OF_SHADER_MODEL_DETAIL_FUNCTIONS] =
			{
				PS_COMBINERINPUTS(
					PS_REGISTER_T0,
					PS_REGISTER_T1,
					PS_REGISTER_T0,
					PS_REGISTER_T1),
				PS_COMBINERINPUTS(
					PS_REGISTER_T0,
					PS_REGISTER_T1,
					PS_REGISTER_ZERO,
					PS_REGISTER_ZERO),
				PS_COMBINERINPUTS(
					PS_REGISTER_T0,
					PS_REGISTER_ONE,
					PS_REGISTER_T1 | PS_INPUTMAPPING_EXPAND_NORMAL,
					PS_REGISTER_ONE),
			};

		pixel_shader.rgb_inputs[6] =
			detail_function_rgb_inputs[detail_function];
		pixel_shader.rgb_outputs[6] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_T0,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[7] = PS_COMBINERINPUTS(
			PS_REGISTER_T0,
			PS_REGISTER_V0,
			PS_REGISTER_T3,
			PS_REGISTER_R1 | PS_CHANNEL_ALPHA);
		pixel_shader.rgb_outputs[7] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
	}

	if (true_atmospheric_fog)
	{
		pixel_shader.final_combiner_inputs_abcd = PS_COMBINERINPUTS(
			PS_REGISTER_FOG | PS_CHANNEL_ALPHA |
				PS_INPUTMAPPING_UNSIGNED_INVERT,
			PS_REGISTER_R0,
			PS_REGISTER_FOG,
			PS_REGISTER_ZERO);
		pixel_shader.final_combiner_inputs_efg = PS_COMBINERINPUTS(
			PS_REGISTER_ZERO,
			PS_REGISTER_ZERO,
			PS_REGISTER_T0 | PS_CHANNEL_ALPHA,
			0);
	}
	else
	{
		pixel_shader.constant_0[5] = fog_error_color;
		pixel_shader.constant_1[5] = atmospheric_fog_color;
		pixel_shader.final_combiner_constant_0 = fog_color;
		pixel_shader.final_combiner_constant_1 = atmospheric_fog_color;
		pixel_shader.final_combiner_inputs_abcd = PS_COMBINERINPUTS(
			PS_REGISTER_V0 | PS_CHANNEL_ALPHA |
				PS_INPUTMAPPING_UNSIGNED_INVERT,
			PS_REGISTER_EF_PROD,
			PS_REGISTER_C0,
			PS_REGISTER_R1);
		pixel_shader.final_combiner_inputs_efg = PS_COMBINERINPUTS(
			PS_REGISTER_R0,
			PS_REGISTER_C0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_T0 | PS_CHANNEL_ALPHA,
			0);
	}

	if (local_pixel_shader_dirty_flag)
	{
		pixel_shader.texture_modes = PS_TEXTUREMODES(
			PS_TEXTUREMODES_PROJECT2D,
			PS_TEXTUREMODES_PROJECT2D,
			PS_TEXTUREMODES_PROJECT2D,
			PS_TEXTUREMODES_CUBEMAP);
		pixel_shader.combiner_count = PS_COMBINERCOUNT(
			8,
			PS_COMBINERCOUNT_UNIQUE_C0 | PS_COMBINERCOUNT_UNIQUE_C1);
		pixel_shader.constant_0[0] = 0x00FF0000;
		pixel_shader.constant_1[0] = 0x0000FF00;
		pixel_shader.alpha_inputs[0] = PS_COMBINERINPUTS(
			PS_REGISTER_T2,
			PS_REGISTER_ONE,
			PS_REGISTER_ZERO,
			PS_REGISTER_ZERO);
		pixel_shader.alpha_outputs[0] = PS_COMBINEROUTPUTS(
			PS_REGISTER_R0,
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[0] = PS_COMBINERINPUTS(
			PS_REGISTER_T2,
			PS_REGISTER_C1,
			PS_REGISTER_T2,
			PS_REGISTER_C0);
		pixel_shader.rgb_outputs[0] = PS_COMBINEROUTPUTS(
			PS_REGISTER_R0,
			PS_REGISTER_R1,
			PS_REGISTER_DISCARD,
			PS_COMBINEROUTPUT_AB_DOT_PRODUCT |
				PS_COMBINEROUTPUT_CD_DOT_PRODUCT);
		pixel_shader.alpha_inputs[1] = PS_COMBINERINPUTS(
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_ONE,
			PS_REGISTER_ZERO,
			PS_REGISTER_ZERO);
		pixel_shader.alpha_outputs[1] = PS_COMBINEROUTPUTS(
			PS_REGISTER_T1,
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[1] = PS_COMBINERINPUTS(
			PS_REGISTER_V0,
			PS_REGISTER_ONE,
			PS_REGISTER_R0,
			PS_REGISTER_C0);
		pixel_shader.rgb_outputs[1] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_V0,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.alpha_inputs[2] = PS_COMBINERINPUTS(
			PS_REGISTER_R0,
			PS_REGISTER_ONE,
			PS_REGISTER_R1,
			PS_REGISTER_V1 | PS_CHANNEL_ALPHA);
		pixel_shader.alpha_outputs[2] = PS_COMBINEROUTPUTS(
			PS_REGISTER_R0,
			PS_REGISTER_R1,
			PS_REGISTER_DISCARD,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[2] = PS_COMBINERINPUTS(
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA |
				PS_INPUTMAPPING_UNSIGNED_INVERT,
			PS_REGISTER_ONE,
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_C0);
		pixel_shader.rgb_outputs[2] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_outputs[3] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_T1,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[4] = PS_COMBINERINPUTS(
			PS_REGISTER_T3,
			PS_REGISTER_V1,
			PS_REGISTER_V0,
			PS_REGISTER_R0);
		pixel_shader.rgb_outputs[4] = PS_COMBINEROUTPUTS(
			PS_REGISTER_T3,
			PS_REGISTER_V0,
			PS_REGISTER_DISCARD,
			PS_COMBINEROUTPUT_IDENTITY);
		pixel_shader.rgb_inputs[5] = PS_COMBINERINPUTS(
			PS_REGISTER_C1,
			PS_REGISTER_ONE,
			PS_REGISTER_V0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_C0 | PS_INPUTMAPPING_SIGNED_NEGATE);
		pixel_shader.rgb_outputs[5] = PS_COMBINEROUTPUTS(
			PS_REGISTER_DISCARD,
			PS_REGISTER_DISCARD,
			PS_REGISTER_R1,
			PS_COMBINEROUTPUT_IDENTITY);
		rasterizer_set_pixel_shader(&pixel_shader);
		local_pixel_shader_dirty_flag = FALSE;
	}
	else
	{
		rd_set_pixel_word(D3DRS_PSCONSTANT0_1, pixel_shader.constant_0[1]);
		rd_set_pixel_word(D3DRS_PSCONSTANT0_2, pixel_shader.constant_0[2]);
		rd_set_pixel_word(D3DRS_PSCONSTANT0_5, pixel_shader.constant_0[5]);
		rd_set_pixel_word(D3DRS_PSCONSTANT1_5, pixel_shader.constant_1[5]);
		rd_set_pixel_word(D3DRS_PSRGBINPUTS3, pixel_shader.rgb_inputs[3]);
		rd_set_pixel_word(D3DRS_PSRGBINPUTS6, pixel_shader.rgb_inputs[6]);
		rd_set_pixel_word(D3DRS_PSRGBOUTPUTS6, pixel_shader.rgb_outputs[6]);
		rd_set_pixel_word(D3DRS_PSRGBINPUTS7, pixel_shader.rgb_inputs[7]);
		rd_set_pixel_word(D3DRS_PSRGBOUTPUTS7, pixel_shader.rgb_outputs[7]);
		rd_set_pixel_word(D3DRS_PSFINALCOMBINERCONSTANT0, pixel_shader.final_combiner_constant_0);
		rd_set_pixel_word(D3DRS_PSFINALCOMBINERCONSTANT1, pixel_shader.final_combiner_constant_1);
		rd_set_pixel_word(D3DRS_PSFINALCOMBINERINPUTSABCD, pixel_shader.final_combiner_inputs_abcd);
		rd_set_pixel_word(D3DRS_PSFINALCOMBINERINPUTSEFG, pixel_shader.final_combiner_inputs_efg);

		if (rasterizer_debug_options.statistics_mode ==
			_rasterizer_statistics_mode_enabled)
		{
			rasterizer_frame_statistics.pixel_shader_pushbuffer_bytes += 44;
		}
	}

	return;
}

void rasterizer_model_draw_environment_shader(
	struct shader *shader,
	short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer,
	long dynamic_triangle_buffer_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index)
{
	HALO2(HALO2_DRAW_LABEL("model_environment", shader))
	struct shader_environment_definition *shader_environment;
	real_vector3d camera_to_model;
	real vertex_constants[3][4];
	real specular_constants[2][4];
	real perpendicular_brightness;
	real_rgb_color perpendicular_color;
	real parallel_brightness;
	real_rgb_color parallel_color;
	real detail_map_scale;
	pixel32 cc0_pixel;
	pixel32 cc1_pixel;
	pixel32 cc0_error_pixel;
	short vertex_shader_permutation;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
		245,
		global_d3d_device);

	if (rasterizer_debug_options.draw_models)
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			251,
			local_parameters);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			252,
			shader);

		shader_environment = (struct shader_environment_definition *)
			shader_get_and_verify_type(shader, _shader_type_environment);

		camera_to_model.i = local_parameters->centroid.x -
			global_window_parameters.camera.position.x;
		camera_to_model.j = local_parameters->centroid.y -
			global_window_parameters.camera.position.y;
		camera_to_model.k = local_parameters->centroid.z -
			global_window_parameters.camera.position.z;

		if (TEST_FLAG(
				local_parameters->geometry_flags,
				_rasterizer_geometry_no_zbuffer_bit))
		{
			rd_set_depth_parts(_rd_depth_test_bit, FALSE, FALSE, 0);
		}
		else
		{
			rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit | _rd_depth_compare_bit,
				TRUE, TRUE, _rd_compare_less_equal);
		}

		rd_set_z_bias(0);
		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
		rd_set_color_write(0x7);
		rd_set_blend_parts(MODELS_BLEND_PARTS,
			FALSE, _rd_blend_source_alpha, _rd_blend_inverse_source_alpha, _rd_blend_add);
		rd_set_alpha_test_parts(_rd_alpha_test_enable_bit | _rd_alpha_test_reference_bit,
			TEST_FLAG(shader_environment->environment.flags, _shader_environment_alpha_tested_bit), 0, 0x7F);

		rasterizer_set_texture(
			0,
			0,
			1,
			shader_environment->environment.diffuse.base_map.index,
			shader_permutation_index);
		rd_set_sampler_parts(0, MODELS_SAMPLER_PARTS, &models_wrap_linear);

		rasterizer_set_texture(
			1,
			0,
			2,
			shader_environment->environment.diffuse.primary_detail_map.index,
			shader_permutation_index);
		rd_set_sampler_parts(1, MODELS_SAMPLER_PARTS, &models_wrap_linear);

		rasterizer_set_texture(
			2,
			0,
			1,
			TEST_FLAG(
				shader_environment->environment.flags,
				_shader_environment_alpha_tested_bit) ?
				shader_environment->environment.diffuse.bump_map.index :
				NONE,
			shader_permutation_index);
		rd_set_sampler_parts(2, MODELS_SAMPLER_PARTS, &models_wrap_linear);

		rasterizer_set_texture(
			3,
			2,
			0,
			shader_environment->environment.reflection.cube_map.index,
			shader_permutation_index);
		rd_set_sampler_parts(3, MODELS_SAMPLER_CUBE_PARTS, &models_clamp_linear);

		if (!TEST_FLAG(
				shader_environment->environment.flags,
				_shader_environment_true_atmospheric_fog_bit))
		{
			if (local_planar_fog_flag)
			{
				vertex_shader_permutation =
					_model_vertex_shader_permutation_planar_fog;
			}
			else if (local_parameters->lighting.point_light_count > 0)
			{
				vertex_shader_permutation =
					_model_vertex_shader_permutation_lights;
			}
			else if (shader_environment->environment.reflection.cube_map.index ==
					NONE &&
				local_parameters->skinning.node_matrix_count <= 1)
			{
				vertex_shader_permutation =
					_model_vertex_shader_permutation_reflection_one_node;
			}
			else
			{
				vertex_shader_permutation =
					_model_vertex_shader_permutation_reflection;
			}
		}
		else
		{
			vertex_shader_permutation =
				_model_vertex_shader_permutation_reflection;
		}

		HALO3_HOOK_OBJ8_PERMUTATION(shader, 1, vertex_shader_permutation) rasterizer_set_vertex_shader_permutation(
			_rasterizer_vertex_shader_model,
			vertex_buffer ?
				vertex_buffer->type :
				rasterizer_dynamic_vertices_get_type(
					dynamic_vertex_buffer_index),
			vertex_shader_permutation);

		if (rasterizer_debug_options.statistics_mode >=
			_rasterizer_statistics_mode_summary)
		{
			rasterizer_frame_statistics.vertices_by_permutation[
				vertex_shader_permutation] += vertex_buffer->count;
		}

		perpendicular_brightness =
			shader_environment->environment.reflection.view_perpendicular_brightness *
			local_parameters->lighting.reflection_tint_color.alpha;
		perpendicular_color.red =
			shader_environment->environment.specular.view_perpendicular_color.red *
			local_parameters->lighting.reflection_tint_color.red;
		perpendicular_color.green =
			shader_environment->environment.specular.view_perpendicular_color.green *
			local_parameters->lighting.reflection_tint_color.green;
		perpendicular_color.blue =
			shader_environment->environment.specular.view_perpendicular_color.blue *
			local_parameters->lighting.reflection_tint_color.blue;
		parallel_brightness =
			shader_environment->environment.reflection.view_parallel_brightness *
			local_parameters->lighting.reflection_tint_color.alpha;
		parallel_color.red =
			shader_environment->environment.specular.view_parallel_color.red *
			local_parameters->lighting.reflection_tint_color.red;
		parallel_color.green =
			shader_environment->environment.specular.view_parallel_color.green *
			local_parameters->lighting.reflection_tint_color.green;
		parallel_color.blue =
			shader_environment->environment.specular.view_parallel_color.blue *
			local_parameters->lighting.reflection_tint_color.blue;

		detail_map_scale =
			shader_environment->environment.diffuse.primary_detail_map_scale;
		vertex_constants[0][0] = detail_map_scale;
		vertex_constants[0][1] = detail_map_scale;
		vertex_constants[0][2] = 1.0f;
		vertex_constants[0][3] = 1.0f;
		vertex_constants[1][0] = local_parameters->base_map_scale.i;
		vertex_constants[1][1] = 0.0f;
		vertex_constants[1][2] = 0.0f;
		vertex_constants[1][3] = 0.0f;
		vertex_constants[2][0] = 0.0f;
		vertex_constants[2][1] = local_parameters->base_map_scale.j;
		vertex_constants[2][2] = 0.0f;
		vertex_constants[2][3] = 0.0f;
		specular_constants[0][0] =
			perpendicular_color.red - parallel_color.red;
		specular_constants[0][1] =
			perpendicular_color.green - parallel_color.green;
		specular_constants[0][2] =
			perpendicular_color.blue - parallel_color.blue;
		specular_constants[0][3] =
			perpendicular_brightness - parallel_brightness;
		specular_constants[1][0] = parallel_color.red;
		specular_constants[1][1] = parallel_color.green;
		specular_constants[1][2] = parallel_color.blue;
		specular_constants[1][3] = parallel_brightness;
		rd_set_constants(-84, (float const *)vertex_constants, 3);
		rd_set_constants(-81, (float const *)specular_constants, 2);

		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			436,
			global_window_parameters.fog.atmospheric_maximum_distance>global_window_parameters.fog.atmospheric_minimum_distance);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			437,
			global_window_parameters.fog.atmospheric_maximum_distance>0.0f);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			438,
			global_window_parameters.fog.planar_maximum_distance>0.0f);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			439,
			global_window_parameters.fog.planar_maximum_depth>0.0f);

		if (rasterizer_debug_options.draw_environment_fog &&
			!TEST_FLAG(
				local_parameters->geometry_flags,
				_rasterizer_geometry_no_fog_bit))
		{
			real planar_fog_fraction;
			real fog_density;
			real_argb_color cc0;
			real_rgb_color cc1;
			real_argb_color cc0_error;

			planar_fog_fraction = PIN(
				(global_window_parameters.camera.position.x *
					global_window_parameters.fog.plane.n.i +
				global_window_parameters.camera.position.y *
					global_window_parameters.fog.plane.n.j +
				global_window_parameters.camera.position.z *
					global_window_parameters.fog.plane.n.k -
				global_window_parameters.fog.plane.d) /
				global_window_parameters.fog.atmospheric_maximum_distance,
				0.0f,
				1.0f);
			fog_density = PIN(
				(camera_to_model.i *
					global_window_parameters.camera.forward.i +
				camera_to_model.j *
					global_window_parameters.camera.forward.j +
				camera_to_model.k *
					global_window_parameters.camera.forward.k -
				global_window_parameters.fog.atmospheric_minimum_distance) /
				(global_window_parameters.fog.atmospheric_maximum_distance -
				global_window_parameters.fog.atmospheric_minimum_distance),
				0.0f,
				1.0f) *
				global_window_parameters.fog.atmospheric_maximum_density;
#ifdef HALO_HALO2
			/* port: a Halo 2 level's sky fogged at the fog's maximum density
			(h2_rules.c, h2_rules_sky_fogged) */
			if (local_sky_flag && h2_rules_sky_fogged())
				fog_density = global_window_parameters.fog.atmospheric_maximum_density;
#endif

			if (TEST_FLAG(
					global_window_parameters.fog.fog_definition_flags,
					_fog_definition_atmosphere_dominant_bit))
			{
				planar_fog_fraction = 1.0f;
			}

			cc0.alpha = 1.0f - fog_density;
			cc0.red = global_window_parameters.fog.planar_color.red -
				fog_density *
				(global_window_parameters.fog.planar_color.red *
					planar_fog_fraction +
				global_window_parameters.fog.atmospheric_color.red *
					(1.0f - planar_fog_fraction));
			cc0.green = global_window_parameters.fog.planar_color.green -
				fog_density *
				(global_window_parameters.fog.planar_color.green *
					planar_fog_fraction +
				global_window_parameters.fog.atmospheric_color.green *
					(1.0f - planar_fog_fraction));
			cc0.blue = global_window_parameters.fog.planar_color.blue -
				fog_density *
				(global_window_parameters.fog.planar_color.blue *
					planar_fog_fraction +
				global_window_parameters.fog.atmospheric_color.blue *
					(1.0f - planar_fog_fraction));

			cc0_error.red = PIN(-cc0.red, 0.0f, 1.0f);
			cc0_error.green = PIN(-cc0.green, 0.0f, 1.0f);
			cc0_error.blue = PIN(-cc0.blue, 0.0f, 1.0f);

			cc0.red = PIN(cc0.red, 0.0f, 1.0f);
			cc0.green = PIN(cc0.green, 0.0f, 1.0f);
			cc0.blue = PIN(cc0.blue, 0.0f, 1.0f);

			cc1.red = global_window_parameters.fog.atmospheric_color.red *
				fog_density;
			cc1.green = global_window_parameters.fog.atmospheric_color.green *
				fog_density;
			cc1.blue = global_window_parameters.fog.atmospheric_color.blue *
				fog_density;

			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				478,
				cc0.red >=0.0f && cc0.red <=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				479,
				cc0.green>=0.0f && cc0.green<=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				480,
				cc0.blue >=0.0f && cc0.blue <=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				481,
				cc1.red >=0.0f && cc1.red <=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				482,
				cc1.green>=0.0f && cc1.green<=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				483,
				cc1.blue >=0.0f && cc1.blue <=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				484,
				cc0_error.red >=0.0f && cc0_error.red <=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				485,
				cc0_error.green>=0.0f && cc0_error.green<=1.0f);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				486,
				cc0_error.blue >=0.0f && cc0_error.blue <=1.0f);

			HALO3_HOOK_MODEL_FOG(cc0, cc0_error, cc1) cc0_pixel = real_argb_color_to_pixel32(&cc0);
			cc0_error_pixel = real_rgb_color_to_pixel32(&cc0_error.rgb);
			cc1_pixel = real_rgb_color_to_pixel32(&cc1);
		}
		else
		{
			cc0_pixel = 0xFF000000;
			cc0_error_pixel = 0xFF000000;
			cc1_pixel = 0xFF000000;
		}

		set_environment_shader_pixel_shader(
			0,
			shader_environment->environment.diffuse.detail_map_function,
			_shader_detail_mask_none,
			0xFFFFFFFF,
			cc0_pixel,
			cc0_error_pixel,
			cc1_pixel,
			FALSE,
			(boolean)TEST_FLAG(
				shader_environment->environment.flags,
				_shader_environment_true_atmospheric_fog_bit));

		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
		rd_set_pixel_word(D3DRS_PSRGBINPUTS0,
			PS_COMBINERINPUTS(
				PS_REGISTER_T2,
				PS_REGISTER_C1,
				PS_REGISTER_T0 | PS_CHANNEL_ALPHA,
				PS_REGISTER_T1 | PS_CHANNEL_ALPHA));
		rd_set_pixel_word(D3DRS_PSRGBOUTPUTS0,
			PS_COMBINEROUTPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_R1,
				PS_REGISTER_DISCARD,
				PS_COMBINEROUTPUT_AB_DOT_PRODUCT));
		rd_set_pixel_word(D3DRS_PSFINALCOMBINERINPUTSEFG,
			PS_COMBINERINPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_C0 | PS_CHANNEL_ALPHA,
				PS_REGISTER_T2 | PS_CHANNEL_ALPHA,
				0));

		HALO3_HOOK_OBJ8_BEGIN(shader, 1, &local_parameters->lighting, TEST_FLAG(shader_environment->environment.flags, _shader_environment_alpha_tested_bit), FALSE, TEST_FLAG(shader_environment->environment.flags, _shader_environment_true_atmospheric_fog_bit)) rasterizer_draw(
			triangle_buffer,
			dynamic_triangle_buffer_index,
			0,
			triangle_count,
			vertex_buffer,
			dynamic_vertex_buffer_index);

		HALO3_HOOK_OBJ8_END() rd_set_pixel_word(D3DRS_PSRGBINPUTS0,
			PS_COMBINERINPUTS(
				PS_REGISTER_T2,
				PS_REGISTER_C1,
				PS_REGISTER_T2,
				PS_REGISTER_C0));
		rd_set_pixel_word(D3DRS_PSRGBOUTPUTS0,
			PS_COMBINEROUTPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_R1,
				PS_REGISTER_DISCARD,
				PS_COMBINEROUTPUT_AB_DOT_PRODUCT | PS_COMBINEROUTPUT_CD_DOT_PRODUCT));
		rd_set_pixel_word(D3DRS_PSFINALCOMBINERINPUTSEFG,
			PS_COMBINERINPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_C0 | PS_CHANNEL_ALPHA,
				PS_REGISTER_T0 | PS_CHANNEL_ALPHA,
				0));

		if (rasterizer_debug_options.statistics_mode ==
			_rasterizer_statistics_mode_enabled)
		{
			rasterizer_frame_statistics.pixel_shader_pushbuffer_bytes += 24;
			rasterizer_frame_statistics.model_draw_count++;
			rasterizer_frame_statistics.model_triangle_count += triangle_count;
			rasterizer_frame_statistics.model_vertex_count +=
				rasterizer_frame_statistics_count_static_vertices(
					triangle_buffer,
					vertex_buffer);
		}
	}

	return;
}

void _rasterizer_model_draw(
	struct shader *shader,
	short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer,
	long dynamic_triangle_buffer_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index)
{
	HALO2(HALO2_DRAW_LABEL("model", shader)) HALO3_HOOK_MODEL_DRAW_FLAG(0)
	struct shader_transparent_plasma_definition const *plasma;
	short intensity_exponent_source;
	struct transparent_geometry_group *group;
	struct shader_model_definition *shader_model;
	boolean alpha_blended_decal;
#ifdef HALO_CONSOLE_MODEL_PARTS
	boolean set_static_states = TRUE;
#endif
	real_vector3d camera_to_model;
	real camera_distance;
	real reflection_fraction;
	real_rgb_color self_illumination_color;
	real_rgb_color const *external_color;
	real_rgb_color diffuse_change_color;
	unsigned long vertex_shader_work;
	short vertex_shader_permutation;
	real_argb_color perpendicular;
	real_argb_color parallel;
	real_vector4d vertex_constants[3];
	real specular_constants[2][4];
	pixel32 cc0_pixel;
	pixel32 cc0_error_pixel;
	pixel32 cc1_pixel;
	unsigned long seed;
	real self_illumination_phase;
	real self_illumination_animation_fraction;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
		671,
		global_d3d_device);

	if (rasterizer_debug_options.draw_models)
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			675,
			local_parameters);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
			676,
			shader);

		if (local_parameters->effect.modifier_shader)
		{
			intensity_exponent_source = NONE;

			if (local_parameters->effect.modifier_shader->base.type ==
				_shader_type_transparent_plasma)
			{
				plasma = (struct shader_transparent_plasma_definition const *)
					shader_get_and_verify_type(
						local_parameters->effect.modifier_shader,
						_shader_type_transparent_plasma);
				intensity_exponent_source = plasma->intensity_exponent_source;
			}

			if (intensity_exponent_source < 1 ||
				intensity_exponent_source >
					NUMBER_OF_SHADER_ANIMATION_FUNCTIONS ||
				!local_parameters->effect.modifier_animation.values ||
				local_parameters->effect.modifier_animation.values[
					intensity_exponent_source-1] != 0.0f)
			{
				group = _rasterizer_model_transparent_geometry_submit(
					local_parameters->effect.modifier_shader,
					shader_permutation_index,
					triangle_buffer,
					dynamic_triangle_buffer_index,
					triangle_count,
					vertex_buffer,
					dynamic_vertex_buffer_index,
					&local_parameters->centroid,
					NULL);

				if (group)
				{
					group->animation = rasterizer_memory_alloc(
						&local_parameters->effect.modifier_animation,
						sizeof(struct render_animation));
				}
			}
		}

		if (local_model_effect_type == _render_model_effect_type_active_camouflage)
		{
			/* port: camouflage draws a part as a model shader's
			(rasterizer_xbox_active_camouflage.c); a Halo PC map's model may
			have parts of other shaders (hc-hanger's first-person weapon, an
			environment shader), which asserted here and were read as model
			shaders: such a part is not drawn while camouflaged */
			if (shader->base.type != _shader_type_model)
				return;
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				729,
				shader->base.type==_shader_type_model);

			rasterizer_model_transparent_geometry_submit(
				shader,
				shader_permutation_index,
				triangle_buffer,
				dynamic_triangle_buffer_index,
				triangle_count,
				vertex_buffer,
				dynamic_vertex_buffer_index,
				&local_parameters->centroid,
				NULL);
			rasterizer_active_camouflage_set_visibility(TRUE);
		}
		else if (local_model_effect_type == _render_model_effect_type_none)
		{
			if (shader->base.type == _shader_type_environment)
			{ HALO3_HOOK_MODEL_DRAW_FLAG(1)
				rasterizer_model_draw_environment_shader(
					shader,
					shader_permutation_index,
					triangle_buffer,
					dynamic_triangle_buffer_index,
					triangle_count,
					vertex_buffer,
					dynamic_vertex_buffer_index);
			}
			else
			{
				shader_model = (struct shader_model_definition *)
					shader_get_and_verify_type(shader, _shader_type_model);
				alpha_blended_decal = (boolean)TEST_FLAG(
					shader_model->model.flags,
					_shader_model_alpha_blended_decal_bit);

				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					771,
					local_model_effect_type==_render_model_effect_type_none);

#ifdef HALO_CONSOLE_MODEL_PARTS
				set_static_states = !local_static_states_valid ||
					halo_d3d_state_serial() != local_static_states_serial;
#endif
#ifdef HALO_CONSOLE_MODEL_PARTS
				if (local_model_constants_valid)
				{
					camera_distance = local_model_camera_distance;
				}
				else
#endif
				{
				vector_from_points3d(
					&global_window_parameters.camera.position,
					&local_parameters->centroid,
					&camera_to_model);
				camera_distance = dot_product3d(
					&camera_to_model,
					&global_window_parameters.camera.forward);
#ifdef HALO_CONSOLE_MODEL_PARTS
				local_model_camera_distance = camera_distance;
				local_model_constants_valid = TRUE;
#endif
				}

				if (shader_model->model.reflection_cutoff_distance != 0.0f)
				{
					reflection_fraction = PIN(
						(camera_distance -
							shader_model->model.reflection_cutoff_distance)/
						(shader_model->model.reflection_falloff_distance -
							shader_model->model.reflection_cutoff_distance),
						0.0f,
						1.0f);
				}
				else
				{
					reflection_fraction = 1.0f;
				}

				if (TEST_FLAG(
						local_parameters->geometry_flags,
						_rasterizer_geometry_no_zbuffer_bit))
				{
					rd_set_depth_parts(_rd_depth_test_bit, FALSE, FALSE, 0);
					rd_set_z_bias(0);
				}
				else
				{
					rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit | _rd_depth_compare_bit,
						TRUE, !alpha_blended_decal, _rd_compare_less_equal);
					rd_set_z_bias(alpha_blended_decal ? rasterizer_debug_options.zbias : 0);
				}

				MODEL_STATIC_STATE
				rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
				MODEL_STATIC_STATE
				rd_set_color_write(0x7);
				rd_set_blend_parts(MODEL_STATIC_PARTS(MODELS_BLEND_PARTS, _rd_blend_enable_bit),
					alpha_blended_decal, _rd_blend_source_alpha, _rd_blend_inverse_source_alpha, _rd_blend_add);
				rd_set_alpha_test_parts(
					MODEL_STATIC_PARTS(_rd_alpha_test_enable_bit | _rd_alpha_test_reference_bit, _rd_alpha_test_enable_bit),
					!alpha_blended_decal && !TEST_FLAG(shader_model->model.flags, _shader_model_not_alpha_tested_bit),
					0, 0x7F);

				rasterizer_set_texture(
					0,
					0,
					1,
					shader_model->model.base_map.index,
					shader_permutation_index);
				MODEL_STATIC_STATE
				rd_set_sampler_parts(0, MODELS_SAMPLER_PARTS, &models_wrap_linear);

				rasterizer_set_texture(
					1,
					0,
					2,
					shader_model->model.detail_map.index,
					shader_permutation_index);
				MODEL_STATIC_STATE
				rd_set_sampler_parts(1, MODELS_SAMPLER_PARTS, &models_wrap_linear);

#ifdef HALO_CUSTOM_EDITION
				/* port: a Custom Edition map's multipurpose map whose bitmap is
				also drawn another way is drawn from a copy in Halo PC's
				channels (port/common/content/game/ce_models.c), unless the shader is
				flagged with the Xbox's order */
				if (!rasterizer_set_ce_multipurpose_texture(shader_model, shader_permutation_index))
#endif
				rasterizer_set_texture(
					2,
					0,
					1,
					shader_model->model.multipurpose_map.index,
					shader_permutation_index);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					2, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					2, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					2, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);

				rasterizer_set_texture(
					3,
					2,
					0,
					shader_model->model.reflection_cube_map.index,
					shader_permutation_index);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					3, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					3, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					3, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					3, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					3, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
				MODEL_STATIC_STATE
				SetTextureStageStateSmart(
					3, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);

				seed = local_parameters->unique_identifier;
				if (TEST_FLAG(
						shader_model->model.self_illumination_flags,
						_shader_model_self_illumination_no_random_phase_bit))
				{
					self_illumination_phase = 0.0f;
				}
				else
				{
#ifdef HALO_CONSOLE_MODEL_PARTS
					if (local_model_phase_valid)
					{
						self_illumination_phase = local_model_self_illumination_phase;
					}
					else
					{
						self_illumination_phase = real_seed_random(&seed);
						local_model_self_illumination_phase = self_illumination_phase;
						local_model_phase_valid = TRUE;
					}
#else
					self_illumination_phase = real_seed_random(&seed);
#endif
				}

				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					864,
					shader_model->model.self_illumination_animation_period!=0.0f);

				self_illumination_animation_fraction =
					periodic_function_evaluate(
						shader_model->model.
							self_illumination_animation_function,
						global_frame_parameters.game_time_sec/
							shader_model->model.
								self_illumination_animation_period +
							self_illumination_phase);
				self_illumination_color.red =
					shader_model->model.
						self_illumination_animation_color_lower_bound.red +
					(shader_model->model.
							self_illumination_animation_color_upper_bound.red -
						shader_model->model.
							self_illumination_animation_color_lower_bound.red) *
					self_illumination_animation_fraction;
				self_illumination_color.green =
					shader_model->model.
						self_illumination_animation_color_lower_bound.green +
					(shader_model->model.
							self_illumination_animation_color_upper_bound.green -
						shader_model->model.
							self_illumination_animation_color_lower_bound.green) *
					self_illumination_animation_fraction;
				self_illumination_color.blue =
					shader_model->model.
						self_illumination_animation_color_lower_bound.blue +
					(shader_model->model.
							self_illumination_animation_color_upper_bound.blue -
						shader_model->model.
							self_illumination_animation_color_lower_bound.blue) *
					self_illumination_animation_fraction;

				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					876,
					self_illumination_color.red >=0.0f && self_illumination_color.red <=1.0f);
				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					877,
					self_illumination_color.green>=0.0f && self_illumination_color.green<=1.0f);
				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					878,
					self_illumination_color.blue >=0.0f && self_illumination_color.blue <=1.0f);

				if (shader_model->model.self_illumination_color_source>0 &&
					shader_model->model.self_illumination_color_source<
						NUMBER_OF_SHADER_ANIMATION_SOURCES)
				{
					external_color = &local_parameters->animation.colors[
						shader_model->model.self_illumination_color_source-1];

					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						887,
						external_color->red >=0.0f && external_color->red <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						888,
						external_color->green>=0.0f && external_color->green<=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						889,
						external_color->blue >=0.0f && external_color->blue <=1.0f);

					self_illumination_color.red *= external_color->red;
					self_illumination_color.green *= external_color->green;
					self_illumination_color.blue *= external_color->blue;
				}

				/* port: the Light effects' glow of the Assault Rifle's screen
				and the Needler's needles, inside their authored masks */
				ammo_counter_lighting_screen(shader, &self_illumination_color);
				needler_lighting_material(shader, &self_illumination_color);

				if (shader_model->model.change_color_source>0 &&
					shader_model->model.change_color_source<
						NUMBER_OF_SHADER_ANIMATION_SOURCES)
				{
					diffuse_change_color = local_parameters->animation.colors[
						shader_model->model.change_color_source-1];

					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						904,
						diffuse_change_color.red >=0.0f && diffuse_change_color.red <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						905,
						diffuse_change_color.green>=0.0f && diffuse_change_color.green<=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						906,
						diffuse_change_color.blue >=0.0f && diffuse_change_color.blue <=1.0f);
				}
				else
				{
					diffuse_change_color = *global_real_rgb_white;
				}

				vertex_shader_work =
					rasterizer_frame_statistics.vertex_shader_instruction_count;

				if (!TEST_FLAG(
						shader_model->model.flags,
						_shader_model_true_atmospheric_fog_bit))
				{
					if (local_planar_fog_flag)
					{
						vertex_shader_permutation =
							_model_vertex_shader_permutation_planar_fog;
					}
					else if (local_parameters->lighting.point_light_count>0)
					{
						vertex_shader_permutation =
							_model_vertex_shader_permutation_lights;
					}
					else if (local_parameters->skinning.node_matrix_count<=1 &&
						(shader_model->model.multipurpose_map.index==NONE ||
						(shader_model->model.detail_mask==
								_shader_detail_mask_none &&
							self_illumination_color.red==0.0f &&
							self_illumination_color.green==0.0f &&
							self_illumination_color.blue==0.0f &&
							diffuse_change_color.red==1.0f &&
							diffuse_change_color.green==1.0f &&
							diffuse_change_color.blue==1.0f)) &&
						(shader_model->model.reflection_cube_map.index==NONE ||
							!(reflection_fraction>0.0f)))
					{
						vertex_shader_permutation =
							_model_vertex_shader_permutation_reflection_one_node;
					}
					else
					{
						vertex_shader_permutation =
							_model_vertex_shader_permutation_reflection;
					}
				}
				else
				{
					vertex_shader_permutation =
						_model_vertex_shader_permutation_reflection;
				}

				HALO3_HOOK_OBJ8_PERMUTATION(shader, 0, vertex_shader_permutation) rasterizer_set_vertex_shader_permutation(
					_rasterizer_vertex_shader_model,
					vertex_buffer ?
						vertex_buffer->type :
						rasterizer_dynamic_vertices_get_type(
							dynamic_vertex_buffer_index),
					vertex_shader_permutation);

				if (rasterizer_debug_options.statistics_mode >=
					_rasterizer_statistics_mode_summary)
				{
					rasterizer_frame_statistics.model_vertex_shader_work_accumulated +=
						rasterizer_frame_statistics.vertex_shader_instruction_count -
						vertex_shader_work;
					rasterizer_frame_statistics.vertices_by_permutation[
						vertex_shader_permutation] += vertex_buffer->count;
				}

				perpendicular.alpha = reflection_fraction*
					shader_model->model.perpendicular_brightness*
					local_parameters->lighting.reflection_tint_color.alpha;
				perpendicular.red =
					shader_model->model.perpendicular_tint_color.red*
					local_parameters->lighting.reflection_tint_color.red;
				perpendicular.green =
					shader_model->model.perpendicular_tint_color.green*
					local_parameters->lighting.reflection_tint_color.green;
				perpendicular.blue =
					shader_model->model.perpendicular_tint_color.blue*
					local_parameters->lighting.reflection_tint_color.blue;
				parallel.alpha = reflection_fraction*
					shader_model->model.parallel_brightness*
					local_parameters->lighting.reflection_tint_color.alpha;
				parallel.red =
					shader_model->model.parallel_tint_color.red*
					local_parameters->lighting.reflection_tint_color.red;
				parallel.green =
					shader_model->model.parallel_tint_color.green*
					local_parameters->lighting.reflection_tint_color.green;
				parallel.blue =
					shader_model->model.parallel_tint_color.blue*
					local_parameters->lighting.reflection_tint_color.blue;

				vertex_constants[0].n[0] = shader_model->model.detail_map_scale;
				vertex_constants[0].n[1] = shader_model->model.detail_map_scale*
					shader_model->model.detail_map_v_scale;
				vertex_constants[0].n[2] = 1.0f;
				vertex_constants[0].n[3] = 1.0f;
				vertex_constants[1].n[0] = 1.0f;
				vertex_constants[1].n[1] = 0.0f;
				vertex_constants[1].n[2] = 0.0f;
				vertex_constants[1].n[3] = 0.0f;
				vertex_constants[2].n[0] = 0.0f;
				vertex_constants[2].n[1] = 1.0f;
				vertex_constants[2].n[2] = 0.0f;
				vertex_constants[2].n[3] = 0.0f;
				HALO3_HOOK_MODEL_DRAW(self_illumination_color, perpendicular, parallel) specular_constants[0][0] = perpendicular.red - parallel.red;
				specular_constants[0][1] = perpendicular.green - parallel.green;
				specular_constants[0][2] = perpendicular.blue - parallel.blue;
				specular_constants[0][3] = perpendicular.alpha - parallel.alpha;
				specular_constants[1][0] = parallel.red;
				specular_constants[1][1] = parallel.green;
				specular_constants[1][2] = parallel.blue;
				specular_constants[1][3] = parallel.alpha;

				shader_texture_animation_evaluate(
					&shader_model->model.texture_animation,
					&local_parameters->animation,
					local_parameters->base_map_scale.i*
						shader_model->model.map_u_scale,
					local_parameters->base_map_scale.j*
						shader_model->model.map_v_scale,
					0.0f,
					0.0f,
					0.0f,
					global_frame_parameters.game_time_sec,
					&vertex_constants[1],
					&vertex_constants[2]);
				vertex_constants[2].n[2] = shader_model->model.translucency;

				rd_set_constants(-84, (float const *)vertex_constants, 3);
				rd_set_constants(-81, (float const *)specular_constants, 2);

				if (global_rasterizer_model_ambient_reflection_tint &&
					(global_rasterizer_model_ambient_reflection_tint->alpha>0.0f ||
					global_rasterizer_model_ambient_reflection_tint->red>0.0f ||
					global_rasterizer_model_ambient_reflection_tint->green>0.0f ||
					global_rasterizer_model_ambient_reflection_tint->blue>0.0f))
				{
					specular_constants[0][0] = 0.0f;
					specular_constants[0][1] = 0.0f;
					specular_constants[0][2] = 0.0f;
					specular_constants[0][3] = 0.0f;
					specular_constants[1][0] =
						global_rasterizer_model_ambient_reflection_tint->alpha;
					specular_constants[1][1] =
						global_rasterizer_model_ambient_reflection_tint->red;
					specular_constants[1][2] =
						global_rasterizer_model_ambient_reflection_tint->green;
					specular_constants[1][3] =
						global_rasterizer_model_ambient_reflection_tint->blue;

					rd_set_constants(-81, (float const *)specular_constants, 2);
				}

				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					1074,
					global_window_parameters.fog.atmospheric_maximum_distance>global_window_parameters.fog.atmospheric_minimum_distance);
				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					1075,
					global_window_parameters.fog.atmospheric_maximum_distance>0.0f);
				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					1076,
					global_window_parameters.fog.planar_maximum_distance>0.0f);
				match_assert(
					"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
					1077,
					global_window_parameters.fog.planar_maximum_depth>0.0f);

#ifdef HALO_CONSOLE_MODEL_PARTS
				if (local_model_fog_valid)
				{
					cc0_pixel = local_model_cc0_pixel;
					cc0_error_pixel = local_model_cc0_error_pixel;
					cc1_pixel = local_model_cc1_pixel;
				}
				else
				{
#endif
				if (rasterizer_debug_options.draw_environment_fog &&
					!TEST_FLAG(
						local_parameters->geometry_flags,
						_rasterizer_geometry_no_fog_bit))
				{
					real_plane3d const *fog_plane =
						&global_window_parameters.fog.plane;
					real camera_plane_distance;
					real planar_fog_fraction;
					real fog_density;
					real_argb_color cc0;
					real_rgb_color cc1;
					real_rgb_color cc0_error;

					camera_plane_distance = plane3d_distance_to_point(
						fog_plane,
						&global_window_parameters.camera.position);
					planar_fog_fraction = PIN(
						camera_plane_distance/
						global_window_parameters.fog.atmospheric_maximum_distance,
						0.0f,
						1.0f);
					fog_density = PIN(
						(camera_distance -
						global_window_parameters.fog.atmospheric_minimum_distance)/
						(global_window_parameters.fog.atmospheric_maximum_distance -
						global_window_parameters.fog.atmospheric_minimum_distance),
						0.0f,
						1.0f) *
						global_window_parameters.fog.atmospheric_maximum_density;
#ifdef HALO_HALO2
					/* port: as above */
					if (local_sky_flag && h2_rules_sky_fogged())
						fog_density = global_window_parameters.fog.atmospheric_maximum_density;
#endif

					if (TEST_FLAG(
							global_window_parameters.fog.fog_definition_flags,
						_fog_definition_atmosphere_dominant_bit))
					{
						planar_fog_fraction = 1.0f;
					}

					cc0.alpha = 1.0f - fog_density;
					cc0.red = global_window_parameters.fog.planar_color.red -
						fog_density *
						(global_window_parameters.fog.atmospheric_color.red *
							(1.0f - planar_fog_fraction) +
						global_window_parameters.fog.planar_color.red *
							planar_fog_fraction);
					cc0.green = global_window_parameters.fog.planar_color.green -
						fog_density *
						(global_window_parameters.fog.atmospheric_color.green *
							(1.0f - planar_fog_fraction) +
						global_window_parameters.fog.planar_color.green *
							planar_fog_fraction);
					cc0.blue = global_window_parameters.fog.planar_color.blue -
						fog_density *
						(global_window_parameters.fog.atmospheric_color.blue *
							(1.0f - planar_fog_fraction) +
						global_window_parameters.fog.planar_color.blue *
							planar_fog_fraction);

					cc0_error.red = PIN(-cc0.red, 0.0f, 1.0f);
					cc0_error.green = PIN(-cc0.green, 0.0f, 1.0f);
					cc0_error.blue = PIN(-cc0.blue, 0.0f, 1.0f);

					cc0.red = PIN(cc0.red, 0.0f, 1.0f);
					cc0.green = PIN(cc0.green, 0.0f, 1.0f);
					cc0.blue = PIN(cc0.blue, 0.0f, 1.0f);

					cc1.red = global_window_parameters.fog.atmospheric_color.red *
						fog_density;
					cc1.green = global_window_parameters.fog.atmospheric_color.green *
						fog_density;
					cc1.blue = global_window_parameters.fog.atmospheric_color.blue *
						fog_density;

					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1115,
						cc0.red >=0.0f && cc0.red <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1116,
						cc0.green>=0.0f && cc0.green<=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1117,
						cc0.blue >=0.0f && cc0.blue <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1118,
						cc1.red >=0.0f && cc1.red <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1119,
						cc1.green>=0.0f && cc1.green<=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1120,
						cc1.blue >=0.0f && cc1.blue <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1121,
						cc0_error.red >=0.0f && cc0_error.red <=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1122,
						cc0_error.green>=0.0f && cc0_error.green<=1.0f);
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1123,
						cc0_error.blue >=0.0f && cc0_error.blue <=1.0f);

					HALO3_HOOK_MODEL_FOG(cc0, cc0_error, cc1) cc0_pixel = real_argb_color_to_pixel32(&cc0);
					cc0_error_pixel = real_rgb_color_to_pixel32(&cc0_error);
					cc1_pixel = real_rgb_color_to_pixel32(&cc1);
				}
				else
				{
					cc1_pixel = 0xFF000000;
					cc0_error_pixel = 0xFF000000;
					cc0_pixel = 0xFF000000;
				}
#ifdef HALO_CONSOLE_MODEL_PARTS
				local_model_cc0_pixel = cc0_pixel;
				local_model_cc0_error_pixel = cc0_error_pixel;
				local_model_cc1_pixel = cc1_pixel;
				local_model_fog_valid = TRUE;
				}
#endif

				set_environment_shader_pixel_shader(
					real_rgb_color_to_pixel32(&self_illumination_color),
					shader_model->model.detail_function,
					shader_model->model.detail_mask,
					real_rgb_color_to_pixel32(&diffuse_change_color),
					cc0_pixel,
					cc0_error_pixel,
					cc1_pixel,
					(boolean)TEST_FLAG(
						shader_model->model.flags,
						_shader_model_detail_after_reflection_bit),
					(boolean)TEST_FLAG(
						shader_model->model.flags,
						_shader_model_true_atmospheric_fog_bit));
				HALO3_HOOK_MODEL_SECONDARY(shader_model, vertex_buffer, dynamic_vertex_buffer_index)

				/* port: the Assault Rifle screen's draw brighter (Light effects) */
				ammo_counter_lighting_draw_begin(shader, pixel_shader.rgb_outputs[7]);
				/* port: an OpenSauce map's normal maps, specular maps and
				specular lighting for this shader (bgfx) */
				opensauce_shader_extensions_model_begin(shader); HALO3_HOOK_OBJ8_COLOURS(local_parameters->animation.colors) HALO3_HOOK_OBJ8_BEGIN(shader, 0, &local_parameters->lighting, !alpha_blended_decal && !TEST_FLAG(shader_model->model.flags, _shader_model_not_alpha_tested_bit), alpha_blended_decal, TEST_FLAG(shader_model->model.flags, _shader_model_true_atmospheric_fog_bit))
				/* port: a Stubbs model shader's bump map, lit for each pixel
				where the retail game lights it so (stubbs_looks.c, bgfx) */
				if (stubbs_mode_active())
					stubbs_looks_model_shader_begin(shader, shader_permutation_index);

				MODEL_STATIC_STATE
				rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
#ifdef HALO_CONSOLE_MODEL_PARTS
				local_static_states_serial = halo_d3d_state_serial();
				local_static_states_valid = TRUE;
#endif

				rasterizer_draw(
					triangle_buffer,
					dynamic_triangle_buffer_index,
					0,
					triangle_count,
					vertex_buffer,
					dynamic_vertex_buffer_index);

				if (rasterizer_debug_options.statistics_mode ==
					_rasterizer_statistics_mode_enabled)
				{
					rasterizer_frame_statistics.model_draw_count++;
					rasterizer_frame_statistics.model_triangle_count +=
						triangle_count;
					rasterizer_frame_statistics.model_vertex_count +=
						rasterizer_frame_statistics_count_static_vertices(
							triangle_buffer,
							vertex_buffer);
				}

				if (TEST_FLAG(
						shader_model->model.flags,
						_shader_model_two_sided_bit))
				{
#ifdef HALO_CONSOLE_MODEL_PARTS
					/* (port) the second pass's constants are the first's but
					for the winding's sign: the texture transform (registers 1
					and 2), evaluated from the same shader, parameters and time,
					is the one the first pass left there */
					vertex_constants[0].n[3] = -1.0f;
#else
					vertex_constants[0].n[0] =
						shader_model->model.detail_map_scale;
					vertex_constants[0].n[1] =
						shader_model->model.detail_map_scale*
						shader_model->model.detail_map_v_scale;
					vertex_constants[0].n[2] = 1.0f;
					vertex_constants[0].n[3] = -1.0f;
					vertex_constants[1].n[0] = 1.0f;
					vertex_constants[1].n[1] = 0.0f;
					vertex_constants[1].n[2] = 0.0f;
					vertex_constants[1].n[3] = 0.0f;
					vertex_constants[2].n[0] = 0.0f;
					vertex_constants[2].n[1] = 1.0f;
					vertex_constants[2].n[2] = 0.0f;
					vertex_constants[2].n[3] = 0.0f;

					shader_texture_animation_evaluate(
						&shader_model->model.texture_animation,
						&local_parameters->animation,
						local_parameters->base_map_scale.i*
							shader_model->model.map_u_scale,
						local_parameters->base_map_scale.j*
							shader_model->model.map_v_scale,
						0.0f,
						0.0f,
						0.0f,
						global_frame_parameters.game_time_sec,
						&vertex_constants[1],
						&vertex_constants[2]);
					vertex_constants[2].n[2] =
						shader_model->model.translucency;
#endif

					rd_set_constants(-84, (float const *)vertex_constants, 3);
					SetRenderStateSmart(D3DRS_CULLMODE, D3DCULL_CW);

					rasterizer_draw(
						triangle_buffer,
						dynamic_triangle_buffer_index,
						0,
						triangle_count,
						vertex_buffer,
						dynamic_vertex_buffer_index);

					if (rasterizer_debug_options.statistics_mode ==
						_rasterizer_statistics_mode_enabled)
					{
						rasterizer_frame_statistics.model_draw_count++;
						rasterizer_frame_statistics.model_triangle_count +=
							triangle_count;
						rasterizer_frame_statistics.model_vertex_count +=
							rasterizer_frame_statistics_count_static_vertices(
								triangle_buffer,
								vertex_buffer);
					}
				}
				/* port: the screen's output as it was, before the fog or the next material */
				ammo_counter_lighting_draw_end();
				if (stubbs_mode_active())
					stubbs_looks_model_shader_end();
				opensauce_shader_extensions_model_end(); HALO3_HOOK_OBJ8_END() HALO2_MODEL_PASS(shader_model, shader_permutation_index, triangle_buffer, dynamic_triangle_buffer_index, triangle_count, vertex_buffer, dynamic_vertex_buffer_index, alpha_blended_decal)
			}

			if (local_environment_fog_screen_flag)
			{
				rasterizer_environment_fog_screen_model_submit(
					shader,
					shader_permutation_index,
					triangle_buffer,
					dynamic_triangle_buffer_index,
					triangle_count,
					vertex_buffer,
					dynamic_vertex_buffer_index);
			}
		}
		else
		{
			error(
				_error_silent,
				"### ERROR model effect type #%d can't render opaque shader",
				local_model_effect_type);
		}
	}

	return;
}

struct transparent_geometry_group *_rasterizer_model_transparent_geometry_submit(
	struct shader *shader,
	short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer,
	long dynamic_triangle_buffer_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index,
	real_point3d const *centroid,
	struct render_sort_filth *sort_filth)
{
	struct transparent_geometry_group *submitted_group = NULL;
	struct transparent_geometry_group *group;
	unsigned long geometry_flags;
	real_vector3d relative_centroid;
	real_plane3d zero_plane;
	boolean alpha_blended_decal;
	boolean submit_decals;

	if (rasterizer_debug_options.draw_models &&
		rasterizer_debug_options.draw_model_transparent_geometry)
	{
		alpha_blended_decal =
			shader &&
			shader->base.type==_shader_type_model &&
			TEST_FLAG(
				((struct shader_model_definition *)shader_get_and_verify_type(
					shader,
					_shader_type_model))->model.flags,
				_shader_model_alpha_blended_decal_bit);

		if (local_model_effect_type!=_render_model_effect_type_active_camouflage ||
			(shader &&
			shader->base.type==_shader_type_model &&
			((struct shader_model_definition *)shader_get_and_verify_type(
				shader,
				_shader_type_model))->model.flags))
		{
			submit_decals = TRUE;
		}
		else
		{
			submit_decals = FALSE;
		}

		if (!alpha_blended_decal)
		{
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				1301,
				shader);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				1302,
				shader_type_is_valid_for_model(shader->base.type));
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				1303,
				centroid);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
				1304,
				local_parameters);

			group = NULL;
			geometry_flags = local_parameters->geometry_flags;

			if (submit_decals)
			{
				if (shader_is_decal(shader))
				{
					SET_FLAG(
						geometry_flags,
						_rasterizer_geometry_no_sort_bit,
						TRUE);
					SET_FLAG(
						geometry_flags,
						_rasterizer_geometry_no_queue_bit,
						TRUE);
				}

				if (TEST_FLAG(
						geometry_flags,
						_rasterizer_geometry_no_queue_bit))
				{
					group = &immediate_transparent_geometry_group;
					group->sorted_index = NONE;
				}
			}

			if (!group)
			{
				if (local_model_effect_type==
						_render_model_effect_type_active_camouflage &&
					shader->base.type!=_shader_type_model)
				{
					group = rasterizer_transparent_geometry_new_group2();
				}
				else
				{
					submitted_group =
						rasterizer_transparent_geometry_new_group();
					group = submitted_group;
				}

				if (sort_filth)
				{
					sort_filth->group_index =
						rasterizer_transparent_geometry_get_group_presorted_index(
							group);
					sort_filth->previous_group_presorted_index_reference =
						&group->previous_group_presorted_index;
					sort_filth->next_group_presorted_index_reference =
						&group->next_group_presorted_index;
				}
			}

			if (group)
			{
				zero_plane.n.i = 0.0f;
				zero_plane.n.j = 0.0f;
				zero_plane.n.k = 0.0f;
				zero_plane.d = 0.0f;

				group->geometry_flags = geometry_flags;
				group->object_index = local_parameters->unique_identifier;
				if (local_parameters->effect.type==_render_model_effect_type_none)
				{
					group->source_object_index = 0;
					group->centroid = *centroid;
				}
				else
				{
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1356,
						local_parameters->effect.source_object_index!=0);
					group->source_object_index =
						local_parameters->effect.source_object_index;
					group->centroid = local_parameters->effect.source_object_centroid;
				}
				group->shader = shader;
				group->shader_permutation_index = shader_permutation_index;
				group->effect = local_parameters->effect;
				group->dynamic_triangle_buffer_index = dynamic_triangle_buffer_index;
				group->triangle_buffer = triangle_buffer;
				group->first_triangle_index = 0;
				group->triangle_count = triangle_count;
				group->dynamic_vertex_buffer_index = dynamic_vertex_buffer_index;
				group->vertex_buffer = vertex_buffer;
				group->lightmap = NULL;
				vector_from_points3d(
					&global_window_parameters.camera.position,
					&group->centroid,
					&relative_centroid);
				group->z_sort = -dot_product3d(
					&global_window_parameters.camera.forward,
					&relative_centroid);
				group->plane = zero_plane;
				group->model_base_map_scale.i = local_parameters->base_map_scale.i;
				group->model_base_map_scale.j = local_parameters->base_map_scale.j;
				group->previous_group_presorted_index = NONE;
				group->next_group_presorted_index = NONE;
				if (local_model_effect_type==
						_render_model_effect_type_active_camouflage &&
					shader->base.type!=_shader_type_model)
				{
					group->active_camouflage_transparent_source_object_index =
						local_parameters->effect.source_object_index;
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_models.c",
						1389,
						group->active_camouflage_transparent_source_object_index);
				}
				else
				{
					group->active_camouflage_transparent_source_object_index = 0;
				}
				group->cortana_hack = rasterizer_model_cortana_hack;

				if (TEST_FLAG(
						geometry_flags,
						_rasterizer_geometry_no_queue_bit))
				{
					group->node_matrices =
						local_parameters->skinning.node_matrices;
					group->node_matrix_count =
						local_parameters->skinning.node_matrix_count;
					group->lighting = &local_parameters->lighting;
					group->animation = &local_parameters->animation;

					rasterizer_transparent_geometry_groups_begin();
					rasterizer_transparent_geometry_group_draw(group, FALSE);
					rasterizer_transparent_geometry_groups_end();
					local_pixel_shader_dirty_flag = TRUE;
				}
				else
				{
					if (!local_parameters_queued_flag)
					{
						transparent_geometry_cached_node_matrices =
							rasterizer_memory_alloc_const(
								local_parameters->skinning.node_matrices,
								local_parameters->skinning.node_matrix_count*
									sizeof(real_matrix4x3));
						transparent_geometry_cached_node_matrix_count =
							local_parameters->skinning.node_matrix_count;
						transparent_geometry_cached_lighting =
							rasterizer_memory_alloc_const(
								&local_parameters->lighting,
								sizeof(struct render_lighting));
						transparent_geometry_cached_animation =
							rasterizer_memory_alloc_const(
								&local_parameters->animation,
								sizeof(struct render_animation));
						local_parameters_queued_flag = TRUE;
					}

					group->node_matrices = transparent_geometry_cached_node_matrices;
					group->node_matrix_count =
						transparent_geometry_cached_node_matrix_count;
					group->lighting = transparent_geometry_cached_lighting;
					group->animation = transparent_geometry_cached_animation;
				}

				if (rasterizer_debug_options.statistics_mode==
					_rasterizer_statistics_mode_enabled)
				{
					rasterizer_frame_statistics.transparent_model_submit_count++;
					rasterizer_frame_statistics.transparent_model_triangle_count +=
						triangle_count;
					if (triangle_count>
						rasterizer_frame_statistics.transparent_model_maximum_triangle_count)
					{
						rasterizer_frame_statistics.transparent_model_maximum_triangle_count =
							triangle_count;
					}
					rasterizer_frame_statistics.transparent_model_vertex_count +=
						rasterizer_frame_statistics_count_static_vertices(
							triangle_buffer,
							vertex_buffer);
				}
			}
			else if (!local_reported_too_many_transparent_geometry_groups)
			{
				error(
					_error_silent,
					"### ERROR too many transparent geometry groups");
				local_reported_too_many_transparent_geometry_groups = TRUE;
			}
		}
		else if (sort_filth)
		{
			sort_filth->group_index = NONE;
			sort_filth->previous_group_presorted_index_reference = NULL;
			sort_filth->next_group_presorted_index_reference = NULL;
		}
	}

	return submitted_group;
}

#ifdef HALO_HALO2
/* (port) Halo 2 mode: a Halo 2 material's per-pixel pass over a model part
just drawn (Project Ark's rasterizer_model_h2_pass, on this tree's render
device calls): the bump map lit by the model's lights as a 2x modulate of
what was drawn, then the main light's specular added - the pass's own GLSL
pair (h2_materials_render.c's sources, d3d8_gl.c's halo2_custom_pair) - and
before them a multiplayer armour's secondary colour. Only a part whose
shader has Halo 2's extension (h2_materials.h: a Halo 2 level's made
shader), opaque and not alpha tested, drawn from compressed model vertices,
on the full tier with a device that runs the pair; everything it sets the
next part sets again (the pixel shader marked dirty, the states through the
render device's caches) */
#include "h2_materials.h"

extern boolean h2_material_model_pass_cinematic, h2_material_model_pass_cinematic_hull;

void rasterizer_model_h2_pass_after_part(
	struct shader_model_definition const *shader_model,
	short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer,
	long dynamic_triangle_buffer_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index,
	boolean alpha_blended_decal)
{
	struct h2_model_material_extension const *extension = h2_material_model_extension_get(shader_model);
	struct render_lighting const *lighting;
	static float uniforms[3][H2_MODEL_PASS_UNIFORMS][4];
	float directions[2][3], colors[2][3], ambient[3], camera[3];
	short light_count;
	short light_index;
	int pass;

	if (!extension || alpha_blended_decal || !TEST_FLAG(shader_model->model.flags, _shader_model_not_alpha_tested_bit) ||
		!local_parameters ||
		!h2_material_model_pass_wanted(extension,
			(vertex_buffer ? vertex_buffer->type : rasterizer_dynamic_vertices_get_type(dynamic_vertex_buffer_index)) ==
				_rasterizer_vertex_type_model_compressed))
	{
		return;
	}
	lighting = &local_parameters->lighting;
	light_count = lighting->distant_light_count > 2 ? 2 : lighting->distant_light_count;
	/* (a cinematic's lights: object_lights.c's mark) */
	h2_material_model_pass_cinematic = lighting->shadow_color.blue == 1.0009765625f;
	h2_material_model_pass_cinematic_hull = lighting->shadow_color.green == 1.0009765625f;
	for (light_index = 0; light_index < light_count; light_index++)
	{
		directions[light_index][0] = lighting->distant_lights[light_index].direction.i;
		directions[light_index][1] = lighting->distant_lights[light_index].direction.j;
		directions[light_index][2] = lighting->distant_lights[light_index].direction.k;
		colors[light_index][0] = lighting->distant_lights[light_index].color.red;
		colors[light_index][1] = lighting->distant_lights[light_index].color.green;
		colors[light_index][2] = lighting->distant_lights[light_index].color.blue;
	}
	ambient[0] = lighting->ambient_color.red;
	ambient[1] = lighting->ambient_color.green;
	ambient[2] = lighting->ambient_color.blue;
	camera[0] = global_window_parameters.camera.position.x;
	camera[1] = global_window_parameters.camera.position.y;
	camera[2] = global_window_parameters.camera.position.z;

	rasterizer_set_texture(0, 0, 1, shader_model->model.base_map.index, shader_permutation_index);
	rd_set_sampler_parts(0, MODELS_SAMPLER_PARTS, &models_wrap_linear);
	rasterizer_set_texture(1, 0, 3, (long)extension->bump_map, shader_permutation_index);
	rd_set_sampler_parts(1, MODELS_SAMPLER_PARTS, &models_wrap_linear);
	/* (the texture stages read: 2D maps on 0 and 1 - the program is the
	pass's own) */
	csmemset(&pixel_shader, 0, sizeof(pixel_shader));
	pixel_shader.texture_modes = PS_TEXTUREMODES(PS_TEXTUREMODES_PROJECT2D, PS_TEXTUREMODES_PROJECT2D,
		PS_TEXTUREMODES_NONE, PS_TEXTUREMODES_NONE);
	pixel_shader.combiner_count = PS_COMBINERCOUNT(1, 0);
	rasterizer_set_pixel_shader(&pixel_shader);
	local_pixel_shader_dirty_flag = TRUE;
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit | _rd_depth_compare_bit, TRUE, FALSE,
		_rd_compare_less_equal);
	rd_set_z_bias(1);
	rd_set_color_write(0x7);
	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
	/* (a multiplayer player's armour: Halo 2's secondary colour, the object's
	change colour D, over the multipurpose map's mask; the colour in the
	ambient's place) */
	if ((extension->flags & _h2_model_material_secondary_bit) && shader_model->model.multipurpose_map.index != NONE)
	{
		float secondary[3];

		secondary[0] = local_parameters->animation.colors[3].red;
		secondary[1] = local_parameters->animation.colors[3].green;
		secondary[2] = local_parameters->animation.colors[3].blue;
		rasterizer_set_texture(0, 0, 1, shader_model->model.multipurpose_map.index, shader_permutation_index);
		rd_set_blend_parts(MODELS_BLEND_PARTS, TRUE, _rd_blend_destination_color, _rd_blend_zero, _rd_blend_add);
		h2_material_model_pass_program(extension, (float const (*)[3])directions, (float const (*)[3])colors,
			light_count, secondary, camera, _h2_model_pass_secondary, uniforms[2]);
		rasterizer_draw(triangle_buffer, dynamic_triangle_buffer_index, 0, triangle_count, vertex_buffer,
			dynamic_vertex_buffer_index);
		rasterizer_set_texture(0, 0, 1, shader_model->model.base_map.index, shader_permutation_index);
	}
	for (pass = _h2_model_pass_relief; pass <= _h2_model_pass_specular; pass++)
	{
		/* (no specular: a shader whose specular type is none, or a black
		specular colour. First-person geometry takes the same highlight as
		any object: the template's lightmap pass has one implementation for
		objects - the main light's 2(N.L)(N.E) - L.E, to the specular
		type's curve -, first person or not. The eye-light curve and the
		lightmap specular share added over it are no pass of the template's
		(a dull shader with a white glancing colour, the SMG's, drew flat
		white); HALO_H2_FP_SPECULAR_OLD=1 draws them as before) */
		int mode = pass;
		static int first_person_old = -1;

		if (first_person_old < 0)
			first_person_old = getenv("HALO_H2_FP_SPECULAR_OLD") != NULL;

		if (pass == _h2_model_pass_specular &&
			(!(extension->specular_color & 0xFFFFFF) || extension->specular_type == _h2_specular_type_none))
		{
			break;
		}
		if (pass == _h2_model_pass_specular && first_person_old &&
			TEST_FLAG(local_parameters->geometry_flags, _rasterizer_geometry_first_person_bit))
		{
			mode = _h2_model_pass_specular_first_person;
		}
		rd_set_blend_parts(MODELS_BLEND_PARTS, TRUE,
			pass == _h2_model_pass_relief ? _rd_blend_destination_color : _rd_blend_one,
			pass == _h2_model_pass_relief ? _rd_blend_source_color : _rd_blend_one, _rd_blend_add);
		h2_material_model_pass_program(extension, (float const (*)[3])directions, (float const (*)[3])colors,
			light_count, ambient, camera, mode, uniforms[pass]);
		rasterizer_draw(triangle_buffer, dynamic_triangle_buffer_index, 0, triangle_count, vertex_buffer,
			dynamic_vertex_buffer_index);
	}
	h2_material_model_pass_program(extension, NULL, NULL, 0, NULL, NULL, 0, NULL);
	rd_set_z_bias(0);
}

/* (port) Halo 3 mode: a two change colour material's secondary colour - a Halo 3 model's armour, whose shader has
the model extension's secondary bit (h2_level.c): its multipurpose map's blue the primary colour's mask, its alpha
the secondary's. This file's combiners tint the base map by the primary alone (the object's change colour C, stage
2's r0 = lerp(1, C, blue)); Halo 2's per-pixel pass and the desktop's per-pixel program (h3_obj8.inc) draw the
secondary on their own, so this is where neither runs. The detail stage - the identity t1 = t1 where the shader has
no detail mask - instead takes r0 to lerp(r0, D, alpha), the object's change colour D: the two masks lie apart on
the armour's maps, so each plate takes its own colour. The pixel shader is set whole again at the next part */
void rasterizer_model_h3_secondary(struct shader_model_definition const *shader_model, boolean compressed_vertices)
{
	extern unsigned char h3_level_direct_loaded(void);
	struct h2_model_material_extension const *extension;

	if (!h3_level_direct_loaded() || !local_parameters || shader_model->model.multipurpose_map.index == NONE ||
		shader_model->model.detail_mask != _shader_detail_mask_none ||
		!(extension = h2_material_model_extension_get(shader_model)) || !(extension->flags & _h2_model_material_secondary_bit) ||
		h2_material_model_pass_wanted(extension, compressed_vertices))
	{
		return;
	}
	pixel_shader.constant_0[3] = real_rgb_color_to_pixel32(&local_parameters->animation.colors[3]);
	pixel_shader.rgb_inputs[3] = PS_COMBINERINPUTS(
		PS_REGISTER_T2 | PS_CHANNEL_ALPHA | PS_INPUTMAPPING_UNSIGNED_INVERT,
		PS_REGISTER_R0,
		PS_REGISTER_T2 | PS_CHANNEL_ALPHA,
		PS_REGISTER_C0);
	pixel_shader.rgb_outputs[3] = PS_COMBINEROUTPUTS(
		PS_REGISTER_DISCARD,
		PS_REGISTER_DISCARD,
		PS_REGISTER_R0,
		PS_COMBINEROUTPUT_IDENTITY);
	rasterizer_set_pixel_shader(&pixel_shader);
	local_pixel_shader_dirty_flag = TRUE;
}
#endif
