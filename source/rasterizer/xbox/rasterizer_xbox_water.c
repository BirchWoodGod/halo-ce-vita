/*
RASTERIZER_XBOX_WATER.C

symbols in this file:
001688F0 01b0:
	_D3DDevice_SetRenderState (0000)
00168AA0 0050:
	_D3DDevice_SetTextureStageState (0000)
00168AF0 0020:
	_rasterizer_water_set_visibility_for_frame (0000)
00168B10 0010:
	_rasterizer_water_set_visibility_for_window (0000)
00168B20 0010:
	_rasterizer_water_get_visibility_for_window (0000)
00168B30 0220:
	_IDirect3DDevice8_SetRenderState@12 (0000)
00168D50 0060:
	_IDirect3DDevice8_SetTextureStageState@16 (0000)
00168DB0 0010:
	_IDirect3DDevice8_SetVertexShaderConstant@16 (0000)
00168DC0 0020:
	_IDirect3DDevice8_SetVertexData2f@16 (0000)
00168DE0 0010:
	_IDirect3DDevice8_SetVertexData2s@16 (0000)
00168DF0 0010:
	_IDirect3DDevice8_Begin@8 (0000)
00168E00 0010:
	_IDirect3DDevice8_End@4 (0000)
00168E10 0820:
	_rasterizer_water_build_bumpmap (0000)
00169630 08c0:
	_rasterizer_water_draw (0000)
0029CBA0 0030:
	??_C@_0DA@GMAFCPCK@?$CD?$CD?$CD?5ERROR?5rasterizer_water_build@ (0000)
0029CBD0 0043:
	??_C@_0ED@IHGINMLN@ripples?$FL2?$FN?4contibution_factor?5?$CL?5@ (0000)
0029CC18 0043:
	??_C@_0ED@IIOIOBNN@ripples?$FL0?$FN?4contibution_factor?5?$CL?5@ (0000)
0029CC5C 0024:
	??_C@_0CE@CFGOBBBI@ripples?$FLripple_index?$FN?4map_repeat@ (0000)
0029CC80 0037:
	??_C@_0DH@OMMLHAPF@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
004662E8 0002:
	_water_needs_update_flag (0000)
	_water_visible_for_window_flag (0001)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game/game_globals.h"
#include "interface/hud_draw.h"
#include "bitmaps/bitmaps_inlines.h"
#include "math/real_math.h"
#include "rasterizer/common/rasterizer_common.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "tag_files/tag_groups.h"

#include <math.h>
/* The January object retains out-of-line copies of the D3D inline wrappers.
 * The stock XDK definition of D3DINLINE (static __forceinline) reproduces all
 * nine of them; the real calls below are what instantiates them. */
#include <xtl.h>
#include "rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "rasterizer_xbox_water.h"

/* ---------- constants */

enum
{
	NUMBER_OF_WATER_RIPPLES = 4,
	WATER_BUMPMAP_RESOLUTION = 128,
	_rasterizer_target_water_bumpmap = 6
};

enum
{
	_shader_type_transparent_water = 7
};

enum
{
	_vertex_shader_transparent_water_opacity = 0x14,
	_vertex_shader_transparent_water_reflection = 0x17,
	_vertex_shader_transparent_water_bumpmap = 0x26
};

enum
{
	_shader_transparent_water_base_map_alpha_modulates_reflection_bit,
	_shader_transparent_water_base_map_color_modulates_background_bit,
	_shader_transparent_water_atmospheric_fog_bit,
	_shader_transparent_water_draw_before_fog_bit
};

enum
{
	_rasterizer_geometry_no_queue_bit = 1,
	_rasterizer_geometry_sky_bit = 4
};

/* port: (rasterizer_water_fog_past_world) */
enum
{
	_rasterizer_drawing_mode_normal = 0,
	_render_planar_fog_mode_normal = 1,
	_fog_definition_atmosphere_dominant_bit = 1
};

/* ---------- macros */

#define SHADER_GET_TRANSPARENT_WATER(shader) \
	((struct shader_transparent_water_definition *)shader_get_and_verify_type( \
		(shader), _shader_type_transparent_water))

/* ---------- structures */

#ifndef HALO_64BIT
struct transparent_geometry_group
{
	unsigned long geometry_flags;
	byte reserved04[0x8];
	struct shader *shader;
	short shader_permutation_index;
	byte reserved12[0x6E];
	real_plane3d plane;
};

#endif
struct water_ripple
{
	byte reserved00[0x4];
	real contibution_factor;
	byte reserved08[0x20];
	real animation_angle;
	real animation_velocity;
	real_point2d map_offset;
	short map_repeats;
	short map_index;
	byte reserved3C[0x10];
};

/* the shader_transparent_water tag definition, from the shader header onwards */
struct shader_transparent_water_definition
{
	struct shader shader;
	unsigned short flags;
	short type;
	byte reserved2C[0x20];
	struct tag_reference base_map;
	byte reserved5C[0x10];
	real_argb_color view_perpendicular_tint_color;
	real_argb_color view_parallel_tint_color;
	byte reserved8C[0x10];
	struct tag_reference reflection_map;
	byte reservedAC[0x10];
	real ripple_animation_angle;
	real ripple_animation_velocity;
	real ripple_scale;
	struct tag_reference ripple_maps;
	short ripple_mipmap_levels;
	short pad0DA;
	real ripple_mipmap_fade_factor;
	real ripple_mipmap_lod_bias;
	byte reserved0E4[0x40];
	struct tag_block ripples;
};

typedef char verify_water_ripple_size[
	sizeof(struct water_ripple) == 0x4C ? 1 : -1];
typedef char verify_water_ripple_animation_angle_offset[
	offsetof(struct water_ripple, animation_angle) == 0x28 ? 1 : -1];
typedef char verify_water_ripple_map_repeats_offset[
	offsetof(struct water_ripple, map_repeats) == 0x38 ? 1 : -1];
typedef char verify_water_definition_flags_offset[
	offsetof(struct shader_transparent_water_definition, flags) == 0x28 ? 1 : -1];
typedef char verify_water_definition_base_map_offset[
	offsetof(struct shader_transparent_water_definition, base_map) == 0x4C ? 1 : -1];
typedef char verify_water_definition_perpendicular_tint_offset[
	offsetof(struct shader_transparent_water_definition, view_perpendicular_tint_color) == 0x6C ? 1 : -1];
typedef char verify_water_definition_parallel_tint_offset[
	offsetof(struct shader_transparent_water_definition, view_parallel_tint_color) == 0x7C ? 1 : -1];
typedef char verify_water_definition_reflection_map_offset[
	offsetof(struct shader_transparent_water_definition, reflection_map) == 0x9C ? 1 : -1];
typedef char verify_water_definition_animation_angle_offset[
	offsetof(struct shader_transparent_water_definition, ripple_animation_angle) == 0xBC ? 1 : -1];
typedef char verify_water_definition_ripple_maps_offset[
	offsetof(struct shader_transparent_water_definition, ripple_maps) == 0xC8 ? 1 : -1];
typedef char verify_water_definition_lod_bias_offset[
	offsetof(struct shader_transparent_water_definition, ripple_mipmap_lod_bias) == 0xE0 ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_water_geometry_group_plane_offset[
	offsetof(struct transparent_geometry_group, plane) == 0x80 ? 1 : -1];
#endif
typedef char verify_water_definition_mipmap_levels_offset[
	offsetof(struct shader_transparent_water_definition, ripple_mipmap_levels) == 0xD8 ? 1 : -1];
typedef char verify_water_definition_ripples_offset[
	offsetof(struct shader_transparent_water_definition, ripples) == 0x124 ? 1 : -1];
typedef char verify_pixel_shader_definition_size[
	sizeof(struct pixel_shader_definition) == 0xF0 ? 1 : -1];

/* ---------- prototypes */

static real rasterizer_water_port_lod_bias(
	void);

static void rasterizer_water_fog_past_world(
	struct transparent_geometry_group const *group,
	short vertex_type,
	short permutation_index);

/* ---------- globals */

static boolean water_needs_update_flag = FALSE;
static boolean water_visible_for_window_flag = FALSE;

/* ---------- public code */

void rasterizer_water_set_visibility_for_frame(
	boolean visibility)
{
	water_needs_update_flag = !visibility;
	water_visible_for_window_flag = visibility;

	return;
}

void rasterizer_water_set_visibility_for_window(
	boolean visibility)
{
	water_visible_for_window_flag = visibility;

	return;
}

boolean rasterizer_water_get_visibility_for_window(
	void)
{
	return water_visible_for_window_flag;
}

void rasterizer_water_build_bumpmap(
	struct shader *shader)
{
	struct shader_transparent_water_definition *water;
	struct water_ripple ripples[NUMBER_OF_WATER_RIPPLES];
	real texture_transforms[NUMBER_OF_WATER_RIPPLES][8];
	short mipmap_level_count;
	short ripple_index;
	short mipmap_index;
	real cosine;
	real sine;
	real scale;
	real mysterious_horizontal_offset;
	boolean success;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
		47,
		shader);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
		48,
		global_d3d_device);
	if (rasterizer_debug_options.draw_water)
	{
		water = SHADER_GET_TRANSPARENT_WATER(shader);
		mipmap_level_count = MIN(water->ripple_mipmap_levels, NUMBER_OF_WATER_RIPPLES);

		for (ripple_index = 0; ripple_index < NUMBER_OF_WATER_RIPPLES; ripple_index++)
		{
			if (ripple_index < water->ripples.count)
			{
				ripples[ripple_index] = *TAG_BLOCK_GET_ELEMENT(
					&water->ripples,
					ripple_index,
					struct water_ripple);
			}
			else
			{
				csmemset(&ripples[ripple_index], 0, sizeof(struct water_ripple));
				ripples[ripple_index].map_repeats = 1;
			}
		}

		if (ripples[0].contibution_factor == 0.0f &&
			ripples[1].contibution_factor == 0.0f)
			ripples[1].contibution_factor = 1.0f;
		if (ripples[2].contibution_factor == 0.0f &&
			ripples[3].contibution_factor == 0.0f)
			ripples[3].contibution_factor = 1.0f;

		for (ripple_index = 0; ripple_index < NUMBER_OF_WATER_RIPPLES; ripple_index++)
		{
			rasterizer_set_texture(
				ripple_index,
				0,
				3,
				ripple_index < water->ripples.count ? water->ripple_maps.index : NONE,
				ripples[ripple_index].map_index);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				ripple_index,
				D3DTSS_ADDRESSU,
				D3DTADDRESS_WRAP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				ripple_index,
				D3DTSS_ADDRESSV,
				D3DTADDRESS_WRAP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				ripple_index,
				D3DTSS_MAGFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				ripple_index,
				D3DTSS_MINFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				ripple_index,
				D3DTSS_MIPFILTER,
				D3DTEXF_LINEAR);
		}

		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_CULLMODE,
			D3DCULL_CCW);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_COLORWRITEENABLE,
			D3DCOLORWRITEENABLE_RED |
			D3DCOLORWRITEENABLE_GREEN |
			D3DCOLORWRITEENABLE_BLUE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ALPHABLENDENABLE,
			FALSE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ALPHATESTENABLE,
			FALSE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ZENABLE,
			FALSE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ZBIAS,
			0);
		rasterizer_set_vertex_shader_permutation(
			_vertex_shader_transparent_water_bumpmap,
			8,
			0);

		for (ripple_index = 0; ripple_index < NUMBER_OF_WATER_RIPPLES; ripple_index++)
		{
			cosine = (real)cos(ripples[ripple_index].animation_angle);
			sine = (real)sin(ripples[ripple_index].animation_angle);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
				124,
				ripples[ripple_index].map_repeats>0);
			texture_transforms[ripple_index][0] = (real)ripples[ripple_index].map_repeats;
			texture_transforms[ripple_index][1] = 0.0f;
			texture_transforms[ripple_index][2] = 0.0f;
			texture_transforms[ripple_index][3] =
				global_frame_parameters.game_time_sec * ripples[ripple_index].animation_velocity * cosine +
				ripples[ripple_index].map_offset.x;
			texture_transforms[ripple_index][4] = 0.0f;
			texture_transforms[ripple_index][5] = (real)ripples[ripple_index].map_repeats;
			texture_transforms[ripple_index][6] = 0.0f;
			texture_transforms[ripple_index][7] =
				global_frame_parameters.game_time_sec * ripples[ripple_index].animation_velocity * sine +
				ripples[ripple_index].map_offset.y;
		}
		IDirect3DDevice8_SetVertexShaderConstant(
			global_d3d_device,
			-81,
			texture_transforms,
			8);

		success = TRUE;
		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 0x8421;
		pixel_shader.combiner_count = 0x11004;
		pixel_shader.rgb_inputs[0] = 0x31481149;
		pixel_shader.rgb_outputs[0] = 0xC00;
		pixel_shader.rgb_inputs[1] = 0x314A114B;
		pixel_shader.rgb_outputs[1] = 0xD00;
		pixel_shader.rgb_inputs[2] = 0x31CC11CD;
		pixel_shader.rgb_outputs[2] = 0x30C00;
		pixel_shader.rgb_inputs[3] = 0xCC20A020;
		pixel_shader.rgb_outputs[3] = 0xC00;
		pixel_shader.final_combiner_inputs_abcd = 0x310C0100;
		pixel_shader.final_combiner_inputs_efg = 0;
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
			159,
			ripples[0].contibution_factor + ripples[1].contibution_factor>0.0f);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
			160,
			ripples[2].contibution_factor + ripples[3].contibution_factor>0.0f);
		pixel_shader.constant_0[0] = real_alpha_to_pixel32(
			ripples[0].contibution_factor /
			(ripples[0].contibution_factor + ripples[1].contibution_factor));
		pixel_shader.constant_0[1] = real_alpha_to_pixel32(
			ripples[2].contibution_factor /
			(ripples[2].contibution_factor + ripples[3].contibution_factor));
		pixel_shader.constant_0[2] = real_alpha_to_pixel32(
			(ripples[0].contibution_factor + ripples[1].contibution_factor) /
			(ripples[0].contibution_factor + ripples[1].contibution_factor +
			ripples[2].contibution_factor + ripples[3].contibution_factor));
		rasterizer_set_pixel_shader(&pixel_shader);
		rasterizer_set_stencil_mode(0);

		for (mipmap_index = 0; mipmap_index < mipmap_level_count; mipmap_index++)
		{
			if (water->ripple_mipmap_levels > 1)
				pixel_shader.final_combiner_constant_0 = real_alpha_to_pixel32(
					(real)mipmap_index / (real)(water->ripple_mipmap_levels - 1) *
					water->ripple_mipmap_fade_factor) | 0x8080FF;
			else
				pixel_shader.final_combiner_constant_0 = 0x7F7FFF;
			rasterizer_set_pixel_shader(&pixel_shader);
			rasterizer_set_target(
				_rasterizer_target_water_bumpmap,
				mipmap_index,
				0,
				FALSE,
				FALSE);

			scale = 1.0f / (real)(WATER_BUMPMAP_RESOLUTION >> mipmap_index);
			mysterious_horizontal_offset = scale * -2.0f;

			if (IDirect3DDevice8_Begin(
				global_d3d_device,
				D3DPT_TRIANGLEFAN) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_Begin(global_d3d_device, D3DPT_TRIANGLEFAN)");
			}

			if (IDirect3DDevice8_SetVertexData2s(
				global_d3d_device,
				4,
				0,
				0) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 0, 0)");
			}
			if (IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				scale - 1.0f + mysterious_horizontal_offset,
				scale + 1.0f) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2f(global_d3d_device, VSDE_VERTEX, scale - 1.0f + mysterious_horizontal_offset, scale + 1.0f)");
			}

			if (IDirect3DDevice8_SetVertexData2s(
				global_d3d_device,
				4,
				1,
				0) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 1, 0)");
			}
			if (IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				scale + 1.0f + mysterious_horizontal_offset,
				scale + 1.0f) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2f(global_d3d_device, VSDE_VERTEX, scale + 1.0f + mysterious_horizontal_offset, scale + 1.0f)");
			}

			if (IDirect3DDevice8_SetVertexData2s(
				global_d3d_device,
				4,
				1,
				1) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 1, 1)");
			}
			if (IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				scale + 1.0f + mysterious_horizontal_offset,
				scale - 1.0f) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2f(global_d3d_device, VSDE_VERTEX, scale + 1.0f + mysterious_horizontal_offset, scale - 1.0f)");
			}

			if (IDirect3DDevice8_SetVertexData2s(
				global_d3d_device,
				4,
				0,
				1) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 0, 1)");
			}
			if (IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				scale - 1.0f + mysterious_horizontal_offset,
				scale - 1.0f) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_SetVertexData2f(global_d3d_device, VSDE_VERTEX, scale - 1.0f + mysterious_horizontal_offset, scale - 1.0f)");
			}

			if (IDirect3DDevice8_End(global_d3d_device) >= 0 && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DDevice8_End(global_d3d_device)");
			}
		}

		rasterizer_set_target(
			global_window_parameters.rasterizer_target,
			0,
			0,
			FALSE,
			TRUE);
		rasterizer_set_stencil_mode(2);

		if (!success)
			error(2, "### ERROR rasterizer_water_build_bumpmap failed");
	}

	return;
}

HALO2(boolean rasterizer_halo2_water_reflection_2d(struct shader_transparent_water_definition const *water);)

void rasterizer_water_draw(
	struct transparent_geometry_group const *group)
{
	HALO2(HALO2_DRAW_LABEL("water", group ? group->shader : NULL))
	struct shader_transparent_water_definition *water;
	real_rgb_color tint_color;
	short vertex_type;
	short permutation_index;
	boolean write_depth;
	boolean draw_depth_only;
	real reflection_amount;
	union
	{
		real value;
		unsigned long bits;
	} mipmap_lod_bias;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
		238,
		group);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_water.c",
		239,
		global_d3d_device);
	if (rasterizer_debug_options.draw_water)
	{
		water = SHADER_GET_TRANSPARENT_WATER(group->shader);
		permutation_index = shader_get_vertex_shader_permutation(group->shader);
		vertex_type = rasterizer_transparent_geometry_get_primary_vertex_type(group);
		draw_depth_only = TEST_FLAG(water->flags, _shader_transparent_water_draw_before_fog_bit) &&
			!TEST_FLAG(group->geometry_flags, _rasterizer_geometry_no_queue_bit) &&
			!TEST_FLAG(group->geometry_flags, _rasterizer_geometry_sky_bit);
		/* port: the fog where the world ends under the water, before the
		water writes its depth */
		if (!TEST_FLAG(group->geometry_flags, _rasterizer_geometry_sky_bit))
		{
			rasterizer_water_fog_past_world(group, vertex_type, permutation_index);
		}
		if (draw_depth_only)
		{
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_CULLMODE,
				D3DCULL_NONE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_COLORWRITEENABLE,
				0);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ALPHABLENDENABLE,
				FALSE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ALPHATESTENABLE,
				FALSE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ZENABLE,
				TRUE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ZFUNC,
				D3DCMP_LESSEQUAL);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ZWRITEENABLE,
				TRUE);
			rasterizer_set_vertex_shader_permutation(
				_vertex_shader_transparent_water_opacity,
				vertex_type,
				permutation_index);
			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.combiner_count = 1;
			rasterizer_set_pixel_shader(&pixel_shader);
			rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
		}
		else
		{
			write_depth = !TEST_FLAG(group->geometry_flags, _rasterizer_geometry_sky_bit) &&
				!TEST_FLAG(water->flags, _shader_transparent_water_draw_before_fog_bit) HALO2_WATER_DEPTH_WRITE(water->flags);
			if (water_needs_update_flag)
			{
				rasterizer_water_build_bumpmap(group->shader);
				water_needs_update_flag = FALSE;
			}

			if (TEST_FLAG(water->flags, _shader_transparent_water_base_map_alpha_modulates_reflection_bit))
			{
				rasterizer_set_texture(
					0,
					0,
					1,
					water->base_map.index,
					group->shader_permutation_index);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_ADDRESSU,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_ADDRESSV,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_MAGFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_MINFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_MIPFILTER,
					D3DTEXF_LINEAR);
				rasterizer_set_texture_direct(
					1,
					global_rasterizer_data->vector_normalization.index,
					0);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					1,
					D3DTSS_ADDRESSU,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					1,
					D3DTSS_ADDRESSV,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					1,
					D3DTSS_ADDRESSW,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					1,
					D3DTSS_MAGFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					1,
					D3DTSS_MINFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					1,
					D3DTSS_MIPFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_CULLMODE,
					D3DCULL_NONE);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_COLORWRITEENABLE,
					D3DCOLORWRITEENABLE_ALPHA);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_ALPHABLENDENABLE,
					FALSE);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_ALPHATESTENABLE,
					FALSE);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_ZENABLE,
					TRUE);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_ZFUNC,
					D3DCMP_LESSEQUAL);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_ZWRITEENABLE,
					write_depth);
				rasterizer_set_vertex_shader_permutation(
					_vertex_shader_transparent_water_opacity,
					vertex_type,
					permutation_index);
				csmemset(&pixel_shader, 0, sizeof(pixel_shader));
				pixel_shader.texture_modes = 0x61;
				pixel_shader.combiner_count = 2;
				pixel_shader.constant_0[0] = real_alpha_to_pixel32(
					water->view_perpendicular_tint_color.alpha);
				pixel_shader.constant_1[0] = real_alpha_to_pixel32(
					water->view_parallel_tint_color.alpha);
				pixel_shader.alpha_inputs[0] = 0x29120911;
				pixel_shader.alpha_outputs[0] = 0xC00;
				pixel_shader.alpha_inputs[1] = 0x1C180000;
				pixel_shader.alpha_outputs[1] = 0xC0;
				pixel_shader.final_combiner_inputs_abcd = 0;
				pixel_shader.final_combiner_inputs_efg = 0x1C00;
				rasterizer_set_pixel_shader(&pixel_shader);
				rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
			}

			if (TEST_FLAG(water->flags, _shader_transparent_water_base_map_color_modulates_background_bit))
			{
				rasterizer_set_texture(
					0,
					0,
					1,
					water->base_map.index,
					group->shader_permutation_index);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_ADDRESSU,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_ADDRESSV,
					D3DTADDRESS_CLAMP);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_MAGFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_MINFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetTextureStageState(
					global_d3d_device,
					0,
					D3DTSS_MIPFILTER,
					D3DTEXF_LINEAR);
				IDirect3DDevice8_SetRenderState(
					global_d3d_device,
					D3DRS_CULLMODE,
					D3DCULL_NONE);
				SetRenderStateSmart(
					D3DRS_COLORWRITEENABLE,
					D3DCOLORWRITEENABLE_RED |
					D3DCOLORWRITEENABLE_GREEN |
					D3DCOLORWRITEENABLE_BLUE);
				SetRenderStateSmart(D3DRS_ALPHABLENDENABLE, TRUE);
				SetRenderStateSmart(D3DRS_SRCBLEND, D3DBLEND_ZERO);
				SetRenderStateSmart(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
				SetRenderStateSmart(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				SetRenderStateSmart(D3DRS_ALPHATESTENABLE, FALSE);
				SetRenderStateSmart(D3DRS_ZENABLE, TRUE);
				SetRenderStateSmart(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
				SetRenderStateSmart(D3DRS_ZWRITEENABLE, write_depth);
				rasterizer_set_vertex_shader_permutation(
					_vertex_shader_transparent_water_opacity,
					vertex_type,
					permutation_index);
				csmemset(&pixel_shader, 0, sizeof(pixel_shader));
				pixel_shader.texture_modes = 1;
				pixel_shader.combiner_count = 1;
				pixel_shader.final_combiner_inputs_abcd =
					(TEST_FLAG(water->flags, _shader_transparent_water_atmospheric_fog_bit) ? 0x13 : 0) << 24 |
					0x200800;
				rasterizer_set_pixel_shader(&pixel_shader);
				rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
			}

			HALO2_HOOK_WATER_BEGIN(group, water) rasterizer_set_target_as_texture(
				0,
				_rasterizer_target_water_bumpmap,
				MIN(water->ripple_mipmap_levels, NUMBER_OF_WATER_RIPPLES));
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_ADDRESSU,
				D3DTADDRESS_WRAP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_ADDRESSV,
				D3DTADDRESS_WRAP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MAGFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MINFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MIPFILTER,
				D3DTEXF_LINEAR);
			rasterizer_set_texture(
				3,
				HALO2(rasterizer_halo2_water_reflection_2d(water) ? 0 :) 2,
				0,
				water->reflection_map.index,
				group->shader_permutation_index);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				3,
				D3DTSS_ADDRESSU,
				D3DTADDRESS_CLAMP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				3,
				D3DTSS_ADDRESSV,
				D3DTADDRESS_CLAMP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				3,
				D3DTSS_ADDRESSW,
				D3DTADDRESS_CLAMP);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				3,
				D3DTSS_MAGFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				3,
				D3DTSS_MINFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				3,
				D3DTSS_MIPFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_CULLMODE,
				D3DCULL_NONE);
			SetRenderStateSmart(
				D3DRS_COLORWRITEENABLE,
				D3DCOLORWRITEENABLE_RED |
				D3DCOLORWRITEENABLE_GREEN |
				D3DCOLORWRITEENABLE_BLUE);
			SetRenderStateSmart(
				D3DRS_ALPHABLENDENABLE,
				!TEST_FLAG(group->geometry_flags, _rasterizer_geometry_sky_bit));
			SetRenderStateSmart(
				D3DRS_SRCBLEND,
				TEST_FLAG(water->flags, _shader_transparent_water_base_map_alpha_modulates_reflection_bit)
					? D3DBLEND_DESTALPHA
					: D3DBLEND_ONE);
			SetRenderStateSmart(D3DRS_DESTBLEND, D3DBLEND_ONE);
			SetRenderStateSmart(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			SetRenderStateSmart(D3DRS_ALPHATESTENABLE, FALSE);
			SetRenderStateSmart(D3DRS_ZENABLE, TRUE);
			SetRenderStateSmart(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			SetRenderStateSmart(D3DRS_ZWRITEENABLE, write_depth);
			rasterizer_set_vertex_shader_permutation(
				_vertex_shader_transparent_water_reflection,
				vertex_type,
				permutation_index);

			{
				real vertex_constants[3][4] =
				{
					{
						water->ripple_scale,
						water->ripple_scale,
						(real)cos(water->ripple_animation_angle) *
							water->ripple_animation_velocity * global_frame_parameters.game_time_sec,
						(real)sin(water->ripple_animation_angle) *
							water->ripple_animation_velocity * global_frame_parameters.game_time_sec
					},
					{ 0.0f, 0.0f, 0.0f, 0.0f },
					{ 0.0f, 0.0f, 0.0f, 0.0f }
				};

				IDirect3DDevice8_SetVertexShaderConstant(
					global_d3d_device,
					-84,
					vertex_constants,
					3);
			}

			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			HALO2_HOOK_WATER_DRAW(group, water, vertex_type, permutation_index, write_depth) pixel_shader.texture_modes = 0x64621;
			pixel_shader.dot_mapping = 0x111;
			if (TEST_FLAG(water->flags, _shader_transparent_water_atmospheric_fog_bit))
			{
				pixel_shader.combiner_count = 4;
				pixel_shader.rgb_inputs[0] = 0x0B0B0120;
				pixel_shader.rgb_outputs[0] = 0xCD;
				pixel_shader.rgb_inputs[1] = 0x0C0C0000;
				pixel_shader.rgb_outputs[1] = 0xC0;
				pixel_shader.rgb_inputs[2] = 0x0C0C0000;
				pixel_shader.rgb_outputs[2] = 0xC0;
				pixel_shader.rgb_inputs[3] = 0x2D0C0D0B;
				pixel_shader.rgb_outputs[3] = 0xC00;
				pixel_shader.final_combiner_inputs_abcd = 0x330C0000;
			}
			else
			{
				pixel_shader.combiner_count = 2;
				pixel_shader.rgb_inputs[0] = 0x0B0B0120;
				pixel_shader.rgb_outputs[0] = 0xCD;
				pixel_shader.rgb_inputs[1] = 0x0C0C0000;
				pixel_shader.rgb_outputs[1] = 0xC0;
				pixel_shader.final_combiner_inputs_abcd = 0x2D0F0B00;
				pixel_shader.final_combiner_inputs_efg = 0x0C0C0000;
			}

			if (magnitude3d(&group->plane.n) > 0.0f)
			{
				struct render_camera const *camera = &global_window_parameters.camera;

				reflection_amount = PIN(
					-dot_product3d(&camera->forward, &group->plane.n),
					0.0f,
					1.0f);
				tint_color.red = (1.0f - reflection_amount) * water->view_parallel_tint_color.red +
					reflection_amount * water->view_perpendicular_tint_color.red;
				tint_color.green = (1.0f - reflection_amount) * water->view_parallel_tint_color.green +
					reflection_amount * water->view_perpendicular_tint_color.green;
				tint_color.blue = (1.0f - reflection_amount) * water->view_parallel_tint_color.blue +
					reflection_amount * water->view_perpendicular_tint_color.blue;
				pixel_shader.constant_0[0] = real_rgb_color_to_pixel32(&tint_color);
			}
			else
			{
				pixel_shader.constant_0[0] = 0xFFFFFF;
			}
			rasterizer_set_pixel_shader(&pixel_shader);

			/* port: the shader's bias was set for the Xbox's 480 lines. Drawn
			at more pixels to the Xbox's one (halo_screen_scale), each pixel
			covers less of the ripples, so the far water took finer mipmap
			levels than the Xbox's and showed noisy ripples where the Xbox's
			smoothed out (thanks cambid). Biased by as many levels as the
			screen is larger, the same levels are taken at any size; at
			640x480 (display.resolution_scaling = "original") nothing
			changes */
			mipmap_lod_bias.value = -water->ripple_mipmap_lod_bias + rasterizer_water_port_lod_bias();
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MIPMAPLODBIAS,
				mipmap_lod_bias.bits);
			rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MIPMAPLODBIAS,
				0);
		}
	}

	return;
}

/* ---------- private code */

/* port: the mipmap levels the screen is larger than the Xbox's by, each
way: log2 of halo_screen_scale, 0 at 640x480 or smaller */
static real rasterizer_water_port_lod_bias(
	void)
{
	real scale = halo_screen_scale();

	return scale > 1.0f ? (real)(log(scale) / log(2.0)) : 0.0f;
}

/* port: fog the water's surface where nothing of the world is behind it.
The water's passes take their color from what is under the surface (the
background, modulated, and the reflection added), and under the fog plane
the environment fog has drawn that in the planar fog's color. Past the
world's edge under the water, though, nothing is drawn but the sky, which
no fog reaches. On b30's beach the sea floor ends about 930 world units
out, short of the far clip at 1024, so the water was laid over the sky and
its reflection added to the sky's brightness: a white band along the
horizon. The view there goes down into the fog without end, so it gets the
planar fog's maximum density, with the atmospheric fog's share that the
environment fog gives the eye's height above the plane
(_rasterizer_environment_fog_begin's eye densities), so it meets the water
over the sea floor without a seam.

It draws behind everything else, in the depth buffer's last step before
the far plane (a range of none would lose the far clip), with the depth
test, so it reaches only pixels nothing nearer has drawn. It runs before
the water writes its depth (a water drawn before the fog writes that
first, on its own), and only where the camera is above the fog plane and
the water's surface is parallel to it, so the view through the water goes
down into the fog.

Based on work by erin.cena in OpenH1. */
static void rasterizer_water_fog_past_world(
	struct transparent_geometry_group const *group,
	short vertex_type,
	short permutation_index)
{
	struct render_fog const *fog = &global_window_parameters.fog;
	struct render_camera const *camera = &global_window_parameters.camera;
	real water_normal_length;
	real eye_height;
	real planar_density;
	real atmospheric_density;
	real alpha;
	real_rgb_color color;

	if (rasterizer_debug_options.drawing_mode != _rasterizer_drawing_mode_normal ||
		!rasterizer_debug_options.draw_environment_fog ||
		fog->planar_mode != _render_planar_fog_mode_normal)
	{
		return;
	}
	water_normal_length = magnitude3d(&group->plane.n);
	eye_height = plane3d_distance_to_point(&fog->plane, &camera->position);
	planar_density = PIN(fog->planar_maximum_density, 0.0f, 1.0f);
	if (planar_density <= 0.0f ||
		water_normal_length <= 0.0f ||
		eye_height <= 0.0f ||
		plane3d_distance_to_point(&group->plane, &camera->position) <= 0.0f ||
		dot_product3d(&group->plane.n, &fog->plane.n) <= 0.99f * water_normal_length)
	{
		return;
	}

	atmospheric_density = fog->atmospheric_maximum_distance > 0.0f ?
		PIN(eye_height / fog->atmospheric_maximum_distance, 0.0f, 1.0f) : 0.0f;
	if (TEST_FLAG(fog->fog_definition_flags, _fog_definition_atmosphere_dominant_bit))
	{
		atmospheric_density = 1.0f;
	}
	atmospheric_density = PIN(atmospheric_density * fog->atmospheric_maximum_density, 0.0f, 1.0f);
	alpha = 1.0f - (1.0f - planar_density) * (1.0f - atmospheric_density);
	if (alpha <= 0.0f)
	{
		return;
	}
	color.red = (fog->planar_color.red * planar_density * (1.0f - atmospheric_density) +
		fog->atmospheric_color.red * atmospheric_density) / alpha;
	color.green = (fog->planar_color.green * planar_density * (1.0f - atmospheric_density) +
		fog->atmospheric_color.green * atmospheric_density) / alpha;
	color.blue = (fog->planar_color.blue * planar_density * (1.0f - atmospheric_density) +
		fog->atmospheric_color.blue * atmospheric_density) / alpha;
	color.red = PIN(color.red, 0.0f, 1.0f);
	color.green = PIN(color.green, 0.0f, 1.0f);
	color.blue = PIN(color.blue, 0.0f, 1.0f);

	IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_CULLMODE, D3DCULL_NONE);
	SetRenderStateSmart(
		D3DRS_COLORWRITEENABLE,
		D3DCOLORWRITEENABLE_RED |
		D3DCOLORWRITEENABLE_GREEN |
		D3DCOLORWRITEENABLE_BLUE);
	SetRenderStateSmart(D3DRS_ALPHABLENDENABLE, TRUE);
	SetRenderStateSmart(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	SetRenderStateSmart(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	SetRenderStateSmart(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	SetRenderStateSmart(D3DRS_ALPHATESTENABLE, FALSE);
	SetRenderStateSmart(D3DRS_ZENABLE, TRUE);
	SetRenderStateSmart(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	SetRenderStateSmart(D3DRS_ZWRITEENABLE, FALSE);
	rasterizer_set_vertex_shader_permutation(
		_vertex_shader_transparent_water_opacity,
		vertex_type,
		permutation_index);

	/* the fog's color and density: rgb = c0, alpha = c0 */
	csmemset(&pixel_shader, 0, sizeof(pixel_shader));
	pixel_shader.combiner_count = 1;
	pixel_shader.final_combiner_inputs_abcd = 0x00000001;
	pixel_shader.final_combiner_inputs_efg = 0x00001100;
	pixel_shader.final_combiner_constant_0 = real_rgb_color_to_pixel32(&color) |
		real_alpha_to_pixel32(PIN(alpha, 0.0f, 1.0f));
	rasterizer_set_pixel_shader(&pixel_shader);

	rasterizer_set_depth_range(1.0f - 1.0f / 16777216.0f, 1.0f);
	rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
	rasterizer_set_depth_range(0.0f, 1.0f);

	return;
}

#ifdef HALO_HALO2
/* (port) Halo 2 mode: Project Ark's water_static pass for a Halo 2 level's
sea and pools (h2_level.c water_maps flags it, bit 5): the scene drawn so
far copied, then the water drawn over it by Halo 2's rule - fresnel x the
reflection map + (1 - fresnel) x the scene, both looked up at the screen's
coordinates moved by the ripple normal, plus the sun's glitter, fogged by
the atmospheric fog - by its own fragment program (d3d8_gl.c's custom
fragment program). Its flags, h2_level.c's: 4 no depth written, 5 Halo 2's
pass, 6 the reflection map the sky by azimuth and elevation, 7 the ripple
map Halo 2's bump flipbook, 8 a pool (no glitter). From Project Ark's
rasterizer_xbox_water.c (h2_water_pass_draw), its desktop path */
#include <stdlib.h>
#include "rasterizer/rasterizer_active_camouflage.h"
#include "bitmaps/bitmap_group.h"

enum
{
	_shader_transparent_water_no_depth_write_bit = 4,
	_shader_transparent_water_h2_pass_bit,
	_shader_transparent_water_h2_sky_equirect_bit,
	_shader_transparent_water_h2_bump_sheet_bit,
	_shader_transparent_water_h2_pool_bit
};

extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);
boolean h2_shadows_sun_get(real_vector3d *toward);
boolean halo2_mode_active(void);
boolean rasterizer_halo2_copy_screen(void);
void rasterizer_halo2_scene_texture(short stage);

/* (Ark's render_epoch.h) a switch read from the environment once a run */
#define HALO2_WATER_ENV_ONCE(name) (__extension__ ({ \
	static int halo2_env_read_; \
	static char const *halo2_env_value_; \
	if (!halo2_env_read_) \
	{ \
		halo2_env_value_ = getenv(name); \
		halo2_env_read_ = 1; \
	} \
	halo2_env_value_; }))

static char const h2_water_fragment_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform sampler2D tex3;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 fog_color;\n"

	"uniform vec4 h2u[10];\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = (gl_FragCoord.xy - h2u[0].xy) / max(h2u[0].zw, vec2(1.0));\n"
	"	vec2 ndc = uv * 2.0 - 1.0;\n"
	"	if (h2u[1].y > 0.5) ndc.y = -ndc.y;\n"
	"	vec3 d = normalize(h2u[4].xyz + h2u[5].xyz * (ndc.x * h2u[4].w * h2u[5].w) + h2u[6].xyz * (ndc.y * h2u[4].w));\n"
	"	vec3 e = -d;\n"
	"	float along = h2u[6].w / max(-d.z, 0.001);\n"
	"	vec2 world = vec2(h2u[2].w, h2u[3].g) + d.xy * along;\n"
	"	vec2 tc = world * h2u[1].z;\n"
	"	vec4 b;\n"
	"	if (h2u[8].x > 0.5) {\n"
	"		vec2 sheet = vec2(h2u[8].y, h2u[8].z);\n"
	"		vec2 cell = vec2(mod(h2u[8].w, h2u[8].y), floor(h2u[8].w / h2u[8].y));\n"
	"		vec2 ftc = tc + 0.5;\n"
	"		vec2 px = ftc * float(textureSize(tex0, 0).x) / h2u[8].y;\n"
	/* (not ddx and ddy: HLSL's derivative functions, which SPIRV-Cross keeps the
	names of for Direct3D, where a variable of that name fails the compile) */
	"		vec2 px_dx = dFdx(px), px_dy = dFdy(px);\n"
	"		float lodshort = 0.5 * log2(max(min(dot(px_dx, px_dx), dot(px_dy, px_dy)), 1.0));\n"
	"		float lodlong = 0.5 * log2(max(max(dot(px_dx, px_dx), dot(px_dy, px_dy)), 1.0));\n"
	"		float lod = clamp(lodshort + h2u[9].w, 0.0, 3.0);\n"
	"		float edge = 0.5 * h2u[8].y / float(textureSize(tex0, 0).x);\n"
	"		b = textureLod(tex0, (cell + clamp(fract(ftc), edge, 1.0 - edge)) / sheet, lod);\n"
	"		b.rgb = mix(vec3(128.0 / 255.0), b.rgb, exp2(-0.5 * h2u[8].z * max(lodlong - lod, 0.0)));\n"
	"	} else b = textureLod(tex0, tc, min(textureQueryLod(tex0, tc).x, 2.0));\n"
	"	vec3 bn = (b.rgb * 255.0 - 128.0) / 127.0;\n"
	"	bn.xy *= h2u[9].x;\n"
	"	bn.xy /= 1.0 + along * h2u[3].b;\n"
	"	vec3 n = normalize(bn);\n"
	"	vec2 off = n.xy * h2u[1].x;\n"
	"	vec2 suv = uv;\n"
	"	if (h2u[1].y > 0.5) { suv.y = 1.0 - suv.y; off.y = -off.y; }\n"
	"	vec3 scene = texture(tex2, clamp(suv + off, vec2(0.002), vec2(0.998))).rgb;\n"
	"	vec3 refl;\n"
	"	vec3 r;\n"
	"	if (h2u[9].y > 0.5) r = reflect(d, n);\n"
	"	else {\n"
	"		vec2 ndc2 = ndc + 2.0 * n.xy * h2u[1].x * vec2(1.0, h2u[1].y > 0.5 ? -1.0 : 1.0);\n"
	"		r = normalize(h2u[4].xyz + h2u[5].xyz * (ndc2.x * h2u[4].w * h2u[5].w) + h2u[6].xyz * (ndc2.y * h2u[4].w));\n"
	"		r.z = -r.z;\n"
	"	}\n"
	"	if (h2u[1].w > 0.5) {\n"
	"		float el = asin(clamp(r.z, 0.02, 1.0)) / 1.5707963;\n"
	"		float az = atan(r.y, r.x) / 6.2831853 + 0.5;\n"
	"		refl = texture(tex3, vec2(az, el)).rgb;\n"
	"	} else refl = texture(tex3, uv + off).rgb;\n"
	"	vec4 f = texture(tex1, vec2(0.5 + 0.5 * min(length(e.xy), 1.0), 0.5));\n"
	"	vec3 fn = normalize(f.rgb * 2.0 - 1.0);\n"
	"	vec3 l = h2u[2].xyz;\n"
	"	float glitter = pow(max(dot(fn, l), 0.0), 8.0);\n"
	"	vec3 c = f.a * refl + (1.0 - f.a) * scene + glitter * h2u[3].r;\n"
	"	float dist = along;\n"
	"	float fogged = clamp((dist - h2u[7].x) / max(h2u[7].y - h2u[7].x, 0.001), 0.0, 1.0) * h2u[7].z;\n"
	"	if (h2u[3].a > 9.5) { fragment_color = vec4(fract(tc), clamp(along / 50.0, 0.0, 1.0), 1.0); return; }\n"
	"	if (h2u[3].a > 8.5) { fragment_color = vec4(textureLod(tex0, vec2(uv.x, 1.0 - uv.y), 0.0).rgb, 1.0); return; }\n"
	"	if (h2u[3].a > 7.5) { fragment_color = vec4(c, 1.0); return; }\n"
	"	if (h2u[3].a > 6.5) { fragment_color = vec4(vec3(fogged), 1.0); return; }\n"
	"	c = mix(c, fog_color.rgb, fogged);\n"
	"	if (h2u[3].a > 5.5) { fragment_color = vec4(b.rgb, 1.0); return; }\n"
	"	if (h2u[3].a > 4.5) { fragment_color = vec4(1.0, 0.0, 1.0, 1.0); return; }\n"
	"	if (h2u[3].a > 3.5) { fragment_color = vec4(refl, 1.0); return; }\n"
	"	if (h2u[3].a > 2.5) { fragment_color = vec4(f.aaa, 1.0); return; }\n"
	"	if (h2u[3].a > 1.5) { fragment_color = vec4(n * 0.5 + 0.5, 1.0); return; }\n"
	"	if (h2u[3].a > 0.5) { fragment_color = vec4(scene, 1.0); return; }\n"
	"	fragment_color = vec4(c, 1.0);\n"
	"}\n";

/* (the same with the reflection a cube - the sky dome's -, looked up along
the eye's reflection off the rippled water: MCC's live sky reflection) */
static char const h2_water_fragment_source_cube[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform samplerCube tex3;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 fog_color;\n"
	"uniform vec4 h2u[10];\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = (gl_FragCoord.xy - h2u[0].xy) / max(h2u[0].zw, vec2(1.0));\n"
	"	vec2 ndc = uv * 2.0 - 1.0;\n"
	"	if (h2u[1].y > 0.5) ndc.y = -ndc.y;\n"
	"	vec3 d = normalize(h2u[4].xyz + h2u[5].xyz * (ndc.x * h2u[4].w * h2u[5].w) + h2u[6].xyz * (ndc.y * h2u[4].w));\n"
	"	vec3 e = -d;\n"
	"	float along = h2u[6].w / max(-d.z, 0.001);\n"
	"	vec2 world = vec2(h2u[2].w, h2u[3].g) + d.xy * along;\n"
	"	vec2 tc = world * h2u[1].z;\n"
	"	vec4 b;\n"
	"	if (h2u[8].x > 0.5) {\n"
	"		vec2 sheet = vec2(h2u[8].y, h2u[8].z);\n"
	"		vec2 cell = vec2(mod(h2u[8].w, h2u[8].y), floor(h2u[8].w / h2u[8].y));\n"
	"		vec2 ftc = tc + 0.5;\n"
	"		vec2 px = ftc * float(textureSize(tex0, 0).x) / h2u[8].y;\n"
	/* (not ddx and ddy: HLSL's derivative functions, which SPIRV-Cross keeps the
	names of for Direct3D, where a variable of that name fails the compile) */
	"		vec2 px_dx = dFdx(px), px_dy = dFdy(px);\n"
	"		float lodshort = 0.5 * log2(max(min(dot(px_dx, px_dx), dot(px_dy, px_dy)), 1.0));\n"
	"		float lodlong = 0.5 * log2(max(max(dot(px_dx, px_dx), dot(px_dy, px_dy)), 1.0));\n"
	"		float lod = clamp(lodshort + h2u[9].w, 0.0, 3.0);\n"
	"		float edge = 0.5 * h2u[8].y / float(textureSize(tex0, 0).x);\n"
	"		b = textureLod(tex0, (cell + clamp(fract(ftc), edge, 1.0 - edge)) / sheet, lod);\n"
	"		b.rgb = mix(vec3(128.0 / 255.0), b.rgb, exp2(-0.5 * h2u[8].z * max(lodlong - lod, 0.0)));\n"
	"	} else b = textureLod(tex0, tc, min(textureQueryLod(tex0, tc).x, 2.0));\n"
	"	vec3 bn = (b.rgb * 255.0 - 128.0) / 127.0;\n"
	"	bn.xy *= h2u[9].x;\n"
	"	bn.xy /= 1.0 + along * h2u[3].b;\n"
	"	vec3 n = normalize(bn);\n"
	"	vec2 off = n.xy * h2u[1].x;\n"
	"	vec2 suv = uv;\n"
	"	if (h2u[1].y > 0.5) { suv.y = 1.0 - suv.y; off.y = -off.y; }\n"
	"	vec3 scene = texture(tex2, clamp(suv + off, vec2(0.002), vec2(0.998))).rgb;\n"
	"	vec3 r;\n"
	"	if (h2u[9].y > 0.5) r = reflect(d, n);\n"
	"	else {\n"
	"		vec2 ndc2 = ndc + 2.0 * n.xy * h2u[1].x * vec2(1.0, h2u[1].y > 0.5 ? -1.0 : 1.0);\n"
	"		r = normalize(h2u[4].xyz + h2u[5].xyz * (ndc2.x * h2u[4].w * h2u[5].w) + h2u[6].xyz * (ndc2.y * h2u[4].w));\n"
	"		r.z = -r.z;\n"
	"	}\n"
	"	if (r.z < 0.02) r.z = 0.02;\n"
	"	vec3 refl = texture(tex3, r).rgb;\n"
	"	vec4 f = texture(tex1, vec2(0.5 + 0.5 * min(length(e.xy), 1.0), 0.5));\n"
	"	vec3 fn = normalize(f.rgb * 2.0 - 1.0);\n"
	"	vec3 l = h2u[2].xyz;\n"
	"	float glitter = pow(max(dot(fn, l), 0.0), 8.0);\n"
	"	vec3 c = f.a * refl + (1.0 - f.a) * scene + glitter * h2u[3].r;\n"
	"	float dist = along;\n"
	"	float fogged = clamp((dist - h2u[7].x) / max(h2u[7].y - h2u[7].x, 0.001), 0.0, 1.0) * h2u[7].z;\n"
	"	if (h2u[3].a > 9.5) { fragment_color = vec4(fract(tc), clamp(along / 50.0, 0.0, 1.0), 1.0); return; }\n"
	"	if (h2u[3].a > 8.5) { fragment_color = vec4(textureLod(tex0, vec2(uv.x, 1.0 - uv.y), 0.0).rgb, 1.0); return; }\n"
	"	if (h2u[3].a > 7.5) { fragment_color = vec4(c, 1.0); return; }\n"
	"	if (h2u[3].a > 3.5) { fragment_color = vec4(refl, 1.0); return; }\n"
	"	if (h2u[3].a > 2.5) { fragment_color = vec4(f.aaa, 1.0); return; }\n"
	"	if (h2u[3].a > 0.5) { fragment_color = vec4(scene, 1.0); return; }\n"
	"	c = mix(c, fog_color.rgb, fogged);\n"
	"	fragment_color = vec4(c, 1.0);\n"
	"}\n";

static float h2_water_env_value(char const *value, float fallback)
{
	return value ? (float)atof(value) : fallback;
}
#define h2_water_env(name, fallback) h2_water_env_value(HALO2_WATER_ENV_ONCE(name), (fallback))

/* whether the reflection map is a cube (the sky dome's), not a 2D map */
static boolean h2_water_reflection_cube(struct shader_transparent_water_definition const *water)
{
	struct bitmap_group const *group_definition = water->reflection_map.index != NONE ?
		(struct bitmap_group const *)tag_get('bitm', water->reflection_map.index) : NULL;

	return group_definition && group_definition->type == 2;
}

static boolean h2_water_pass_draw(struct transparent_geometry_group *group,
	struct shader_transparent_water_definition *water, short vertex_type, short permutation_index, boolean write_depth)
{
	float uniforms[10][4];
	struct render_fog const *fog = &global_window_parameters.fog;
	real_vector3d sun = { 0.0f, 0.0f, 1.0f };
	struct render_camera const *camera = &global_window_parameters.camera;
	real_vector3d right;
	long width = camera->viewport_bounds.x1 - camera->viewport_bounds.x0;
	long height = camera->viewport_bounds.y1 - camera->viewport_bounds.y0;
	boolean cube;
	int stage;

	/* (the scene was copied before the ripples were bound: the caller.
	The fresnel map, clamped; the scene; the reflection map, repeating) */
	rasterizer_set_texture(1, 0, 0, water->base_map.index, group->shader_permutation_index);
	rasterizer_halo2_scene_texture(2);
	/* (the reflection: the sky dome's cube, or the shader's 2D map) */
	cube = h2_water_reflection_cube(water);
	rasterizer_set_texture(3, cube ? 2 : 0, 0, water->reflection_map.index, group->shader_permutation_index);
	for (stage = 1; stage < 4; stage += 2)
	{
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_ADDRESSU, stage == 1 ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_ADDRESSV,
			stage == 1 || TEST_FLAG(water->flags, _shader_transparent_water_h2_sky_equirect_bit) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	}
	IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_CULLMODE, D3DCULL_NONE);
	SetRenderStateSmart(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
	/* (Halo 2's water_static blend - src x (1 - dst alpha) + dst x dst
	alpha - where a water edge wrote the frame's alpha this frame
	(rasterizer_xbox_transparent_geometry.c: the shore's alpha_fade strip,
	the alpha cleared to 0 elsewhere): the sea fades out over the wet sand.
	Without one, no blend, as before) */
	{
		/* (no water edge's alpha in this engine's frame: Halo 2 mode
		draws no water_edge_blend strip yet) */
		if (FALSE)
		{
			SetRenderStateSmart(D3DRS_ALPHABLENDENABLE, TRUE);
			SetRenderStateSmart(D3DRS_SRCBLEND, D3DBLEND_INVDESTALPHA);
			SetRenderStateSmart(D3DRS_DESTBLEND, D3DBLEND_DESTALPHA);
			SetRenderStateSmart(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		}
		else
			SetRenderStateSmart(D3DRS_ALPHABLENDENABLE, FALSE);
	}
	SetRenderStateSmart(D3DRS_ALPHATESTENABLE, FALSE);
	SetRenderStateSmart(D3DRS_ZENABLE, TRUE);
	SetRenderStateSmart(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	SetRenderStateSmart(D3DRS_ZWRITEENABLE, write_depth);
	rasterizer_set_vertex_shader_permutation(_vertex_shader_transparent_water_reflection, vertex_type, permutation_index);
	/* (the device binds a stage's texture by the pixel shader's texture
	modes: all four project2d (0x01 each; 0x11 binds none) - d3d8_gl.c bind_textures) */
	{
		struct pixel_shader_definition pixel_shader;

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 0x01 | (0x01 << 5) | (0x01 << 10) | (0x01 << 15);
		rasterizer_set_pixel_shader(&pixel_shader);
	}
	h2_shadows_sun_get(&sun);
	/* (the texbem offset: Halo 2's is a pass constant the H2EK does not
	list; 0.02 of the screen a unit of normal reads as MCC's soft wobble
	(a capture's near water), 0.03 as a cell texture over the softened
	sky map - two runs compared) */
	uniforms[0][0] = h2_water_env("HALO_H2_WATER_BUMP", 0.02f);
	/* (the copy upside down to the fragment's place: GL's to
	gl_FragCoord, and on the Vita's hardware the GXM device's to its WPOS too
	- read unflipped, the dev Vita's sea showed the scene above it mirrored
	under the horizon. Vita3K, where the distortion particles' flip 0 was
	checked, shows its copy the other way up) */
	uniforms[0][1] = h2_water_env("HALO_H2_DISTORTION_FLIP", 1.0f);
	/* (the bump map at the world's x y times its scale: Halo 2's 0.2 - one
	repeat each 5 units; the ripple target repeats as the ripple map does) */
	uniforms[0][2] = h2_water_env("HALO_H2_WATER_BUMP_SCALE", 0.2f);
	uniforms[0][3] = TEST_FLAG(water->flags, _shader_transparent_water_h2_sky_equirect_bit) ? 1.0f : 0.0f;
	uniforms[1][0] = sun.i;
	uniforms[1][1] = sun.j;
	uniforms[1][2] = sun.k;
	uniforms[1][3] = camera->position.x;
	uniforms[2][0] = TEST_FLAG(water->flags, _shader_transparent_water_h2_pool_bit) ? 0.0f : h2_water_env("HALO_H2_WATER_GLITTER", 0.6f);
	uniforms[2][1] = camera->position.y;
	/* (the ripples' tilt eased with the ray's length, as a bump map's finer
	mips average out to flat with distance - this engine's ripple target
	has 4 levels, its last pre-faded: read past level 2 it drew a hard band
	across the sea where the level changed) */
	uniforms[2][2] = 1.0f / h2_water_env("HALO_H2_WATER_RIPPLE_REACH", 60.0f);
	uniforms[2][3] = h2_water_env("HALO_H2_WATER_PASS_DEBUG", 0.0f);
	/* (the eye vector of each pixel from the camera: forward, right and up,
	the vertical field of view's tangent, the viewport's aspect - the water
	is flat, no world position is needed) */
	/* (the view's basis: the camera's forward and up, right across them;
	the rays' spread the vertical field of view's tangent and the
	viewport's aspect. The target the fragment sees is upside down (the
	scene copy is flipped the same way, HALO_H2_DISTORTION_FLIP), so the
	program turns ndc.y over: unturned, the rays fanned from a horizon 150
	px under the real one and the near sea read the bump map 50 wu away -
	flat, its ripples only in a band by the horizon) */
	cross_product3d(&camera->forward, &camera->up, &right);
	uniforms[3][0] = camera->forward.i, uniforms[3][1] = camera->forward.j, uniforms[3][2] = camera->forward.k;
	uniforms[3][3] = (float)tan(camera->vertical_field_of_view * 0.5f);
	uniforms[4][0] = right.i, uniforms[4][1] = right.j, uniforms[4][2] = right.k;
	uniforms[4][3] = height > 0 ? (float)width / (float)height : 1.0f;
	uniforms[5][0] = camera->up.i, uniforms[5][1] = camera->up.j, uniforms[5][2] = camera->up.k;
	/* (Halo 2 fogs its water by the atmospheric fog (its pass's FOG term):
	the frame's atmospheric fog - its start and opaque distances, its
	greatest density, the device's fog colour - over the ray's length to the
	water plane (the camera's height over it along the ray). This engine's
	water vertex shader hands the fragment no fog) */
	uniforms[5][3] = magnitude3d(&group->plane.n) > 0.0f ?
		(float)fabs((double)(dot_product3d((real_vector3d const *)&camera->position, &group->plane.n) - group->plane.d)) : 0.0f;
	uniforms[6][0] = fog->atmospheric_minimum_distance;
	uniforms[6][1] = fog->atmospheric_maximum_distance;
	uniforms[6][2] = TEST_FLAG(water->flags, _shader_transparent_water_atmospheric_fog_bit) ? fog->atmospheric_maximum_density : 0.0f;
	/* (the bump sheet's width in texels: the Vita's Cg program's textureSize, below) */
	uniforms[6][3] = 0.0f;
	/* (the bump flipbook's sheet: its frame count, 4 across, the sheet's
	rows (8: h2_level.c), the frame of the moment - Halo 2's bitmap index
	animation runs the frames once each 0.5 s) */
	uniforms[7][0] = uniforms[7][1] = uniforms[7][2] = uniforms[7][3] = 0.0f;
	if (TEST_FLAG(water->flags, _shader_transparent_water_h2_bump_sheet_bit) && water->ripple_scale >= 2.0f && water->ripple_scale <= 32.0f)
	{
		float frames = (float)(long)water->ripple_scale;
		float period = h2_water_env("HALO_H2_WATER_FRAME_PERIOD", 0.5f);
		float phase = global_frame_parameters.game_time_sec / (period > 0.0f ? period : 0.5f);

		phase -= (float)floor(phase);
		uniforms[7][0] = frames;
		uniforms[7][1] = 4.0f;
		uniforms[7][2] = 8.0f;
		uniforms[7][3] = (float)(long)(phase * frames);
		if (uniforms[7][3] >= frames)
			uniforms[7][3] = frames - 1.0f;
		{
			struct bitmap_data *sheet = water->ripple_maps.index != NONE ? bitmap_group_get_bitmap_from_sequence(water->ripple_maps.index, 0, 0) : NULL;

			if (sheet)
				uniforms[6][3] = (float)sheet->width;
		}
		/* (the sheet itself at stage 0, in the ripple target's place) */
		rasterizer_set_texture(0, 0, 0, water->ripple_maps.index, 0);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
		/* (every level reachable: a stage's mip floor and bias left by an
		earlier draw clamp textureLod too) */
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MAXMIPLEVEL, 0);
		IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MIPMAPLODBIAS, 0);
	}
	/* (the bump's tilt times a gain: Halo 2's pass scales its bump by the
	texbem matrix (pass constants the H2EK does not list); 1 reads the
	map as it is) */
	uniforms[8][0] = h2_water_env("HALO_H2_WATER_BUMP_GAIN", 0.5f);   /* (the bump map as it is: MCC's soft wobble; 3 read as high-contrast blotches) */
	/* (the reflection along the ray off the tilted normal, at half the
	bump's tilt, over a sharp sky map: Halo 2 reads a live mirror of the sky
	at a texbem offset, and that is what comes nearest it against the tag
	build. The shader tested the sheet's width for this flag, so this path
	ran all along, over a sky blurred to hide its cells: the map's narrow
	horizon band cut each ripple into blocks. HALO_H2_WATER_REFLECT_PHYSICAL=0
	the flat water's mirror moved on screen: too still at any strength) */
	uniforms[8][1] = h2_water_env("HALO_H2_WATER_REFLECT_PHYSICAL", 1.0f);
	uniforms[8][2] = h2_water_env("HALO_H2_WATER_ANISO_FLATTEN", 1.0f);   /* (the far ripples flattened by the footprint's anisotropy, 1 = 1/sqrt(taps); 0 as before) */
	uniforms[8][3] = h2_water_env("HALO_H2_WATER_LOD_BIAS", 0.0f);
	if (halo_custom_fragment_program)
	{
		halo_custom_fragment_program(cube ? h2_water_fragment_source_cube : h2_water_fragment_source, &uniforms[0][0], 9);
		rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
		halo_custom_fragment_program(NULL, NULL, 0);
		return TRUE;
	}
	return FALSE;
}

/* (port) Halo 3 mode: a made Halo 3 level's water (h3_level.c flags it:
bit 9, which of the level's waters in bits 12 to 14) drawn by Halo 3's own
water shading (Project Ark's h3_water_pass_draw, the desktop's; measured
in the original game, the rest inferred) on the map's own values -
 - the waves: the wave slope array's slices (tex0, a sheet of them 4 across,
   two slices blended by time_warp) read three times (the main waves, the
   auxiliary ones scrolled, the detail), weighed by the wave heights times
   the global shape (the shape map's red, or the water's depth);
 - the colour: the water colour texture (tex1) or the pure colour, seen
   through the water as far as its murkiness lets (the scene's copy, tex2,
   moved by the slopes; the scene's depth, tex4, gives how much water the
   ray crosses);
 - the reflection: the environment cube (tex8: tex3's with mips) along the
   eye's reflection off the waves, its alpha above sunspot_cut the sun's
   spot, mixed in by Halo 3's fresnel term;
 - the bank fading to the bed by depth; the foam (tex5) where the shape map
   paints it;
 - ripples: up to 16 rings (h3_water.c h3_water_ripples: wakes, steps,
   splashes) - h2u[25..40] x y, age (s), strength; h2u[41] their speed,
   width, fade and wave number. Not Halo 3's ripple buffer (a GPU particle
   simulation): rings worked here per pixel.
Not here: the vertex displacement (Halo 3 tessellates its water on the 360
only), the lightmap's light per pixel (its mean over the water's vertices).
HALO_H3_WATER_PASS=0: the water as before (this engine's ripple water) */
enum
{
	_shader_transparent_water_h3_pass_bit = 9
};

extern void (*halo_custom_fragment_extra)(int slot, int stage, int wrap);
boolean halo3_mode_active(void);
boolean h3_level_water_pass_values(long index, float time, int has_base_map, float u[24][4], long maps[2]);
unsigned char const *h3_level_water_coordinate_map(long *side, float at[4]);
struct h3_water_particle_draw
{
	float x, y, z, size, alpha, rotation;
	float uv[4], rgb[3], black_point, velocity[3];
	long bitmap;
	short billboard;
	boolean additive, multiply, lit, grey;
};
boolean h3_water_camera_under(float const camera[3], float *depth, float *surface);
unsigned char const *h3_water_ripple_buffer(real camera_x, real camera_y, float now, long *side_texels, float origin_and_size[3]);
long h3_water_particles(struct h3_water_particle_draw *out, long maximum);
extern void (*halo_custom_fragment_image)(int slot, int width, int height, const unsigned char *rgba);
void platform_log(char const *format, ...);
extern void (*halo_custom_billboards)(const float *vertices, int vertex_count, int stage, int additive, const float *parameters);

/* the splashes' particles (h3_water.c h3_water_particles) drawn once a
frame: each a square of twice its size - facing the camera, turned by its
rotation; along its motion (Halo 3's billboard 2: a sheet, a streak); upright
(4, 6) -, its sprite's corner of its bitmap, grouped by bitmap and blend; its
colour its own (tint, colour, intensity) times the water's light unless it
adds its light (a flash, fire); behind the scene's depth left out (the
device's billboards, d3d8_gl.c). HALO_H3_WATER_SPRAY_GAIN (1): the
intensities' (Halo 3's HDR) share in this frame's LDR colours */
enum
{
	H3_WATER_SPRITES_DRAWN = 3072,
	H3_WATER_SPRITE_FLOATS = 12
};
static void h3_water_sprites_draw(struct render_camera const *camera, long width, long height, float time, boolean flip,
	float const light[4])
{
	static float drawn_at = -1.0f, gain = -1.0f;
	static struct h3_water_particle_draw particles[H3_WATER_SPRITES_DRAWN];
	static float vertices[H3_WATER_SPRITES_DRAWN * 6 * H3_WATER_SPRITE_FLOATS];
	real_vector3d right;
	float tangent = (float)tan(camera->vertical_field_of_view * 0.5f), aspect = height > 0 ? (float)width / (float)height : 1.0f;
	float parameters[12], lit[3];
	long count, i, done = 0;
	int c;

	if (!halo_custom_billboards || drawn_at == time)
		return;
	drawn_at = time;
	if (gain < 0.0f)
		gain = h2_water_env("HALO_H3_WATER_SPRAY_GAIN", 1.0f);
	count = h3_water_particles(particles, H3_WATER_SPRITES_DRAWN);
	cross_product3d(&camera->forward, &camera->up, &right);
	csmemset(parameters, 0, sizeof(parameters));
	parameters[0] = camera->z_near, parameters[1] = camera->z_far;
	/* (the light on the water, as the water's own: its colour) */
	for (c = 0; c < 3; c++)
		lit[c] = sqrtf(MAX(light[c], 0.05f));
	while (done < count)
	{
		long bitmap = NONE, n = 0;
		int additive = 0;

		for (i = 0; i < count; i++)
		{
			struct h3_water_particle_draw const *p = &particles[i];
			float d[3], z, x, y, half, cs, sn, turn;
			int k;
			static float const corners[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };

			if (p->bitmap == NONE)
				continue;
			if (bitmap == NONE)
				bitmap = p->bitmap, additive = p->multiply ? 2 : p->additive ? 1 : 0;
			if (p->bitmap != bitmap || (p->multiply ? 2 : p->additive ? 1 : 0) != additive)
				continue;
			particles[i].bitmap = NONE;
			done++;
			d[0] = p->x - camera->position.x, d[1] = p->y - camera->position.y, d[2] = p->z - camera->position.z;
			z = d[0] * camera->forward.i + d[1] * camera->forward.j + d[2] * camera->forward.k;
			if (z < camera->z_near + 0.01f || p->alpha <= 0.002f)
				continue;
			x = (d[0] * right.i + d[1] * right.j + d[2] * right.k) / (z * tangent * aspect);
			y = (d[0] * camera->up.i + d[1] * camera->up.j + d[2] * camera->up.k) / (z * tangent);
			half = p->size / (z * tangent);
			turn = p->rotation;
			/* (along its motion: its height along its velocity on the screen;
			upright: no turn) */
			if (p->billboard == 2)
			{
				float sx = p->velocity[0] * right.i + p->velocity[1] * right.j + p->velocity[2] * right.k;
				float sy = p->velocity[0] * camera->up.i + p->velocity[1] * camera->up.j + p->velocity[2] * camera->up.k;

				if (sx * sx + sy * sy > 0.0001f)
					turn = (float)atan2(-sx, sy);
			}
			else if (p->billboard == 4 || p->billboard == 6)
				turn = 0.0f;
			cs = (float)cos(turn), sn = (float)sin(turn);
			for (k = 0; k < 6; k++)
			{
				float *v = &vertices[(n * 6 + k) * H3_WATER_SPRITE_FLOATS];
				float cx = corners[k][0] * cs - corners[k][1] * sn, cy = corners[k][0] * sn + corners[k][1] * cs;

				v[0] = x + cx * half / aspect;
				v[1] = (y + cy * half) * (flip ? -1.0f : 1.0f);
				v[2] = z;
				v[3] = p->alpha;
				v[4] = corners[k][0] < 0.0f ? p->uv[0] : p->uv[1];
				v[5] = corners[k][1] < 0.0f ? p->uv[3] : p->uv[2];
				v[6] = p->black_point;
				v[7] = 0.0f;
				for (c = 0; c < 3; c++)
					v[8 + c] = p->rgb[c] * gain * (p->lit ? lit[c] : 1.0f);
				v[11] = p->grey ? 1.0f : 0.0f;
			}
			n++;
		}
		if (bitmap == NONE)
			break;
		if (n > 0)
		{
			static long told;

			if (told++ < 6)
				platform_log("h3 water: %ld sprites of bitmap %lx drawn (%s)", n, (unsigned long)bitmap, additive == 2 ? "multiplied" : additive ? "added" : "blended");
			rasterizer_set_texture(0, 0, 0, bitmap, 0);
			parameters[2] = (float)additive;
			halo_custom_billboards(vertices, (int)(n * 6), 0, additive, parameters);
		}
	}
}

/* the camera under the water: Halo 3's water seen from inside - the scene
fogged to the water's colour (its pure colour by the light on it) by the
distance through the water (to the scene, or to the surface above),
1 - e^(-murkiness x HALO_H3_WATER_UNDER_FOG (0.5) x distance), at least
HALO_H3_WATER_UNDER_TINT (0.25) of it (the device's billboards' fog mode) */
static void h3_water_under_draw(struct render_camera const *camera, long width, long height, float time, boolean flip, float const u[25][4])
{
	static float drawn_at = -1.0f, density_scale = -1.0f, tint = -1.0f;
	float at[3] = { camera->position.x, camera->position.y, camera->position.z }, depth, surface, parameters[12], vertices[6 * 12];
	float tangent = (float)tan(camera->vertical_field_of_view * 0.5f), aspect = height > 0 ? (float)width / (float)height : 1.0f;
	real_vector3d right;
	int k, c;
	static float const corners[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };

	if (!halo_custom_billboards || drawn_at == time || !h3_water_camera_under(at, &depth, &surface))
		return;
	drawn_at = time;
	if (density_scale < 0.0f)
	{
		density_scale = h2_water_env("HALO_H3_WATER_UNDER_FOG", 0.5f);
		tint = h2_water_env("HALO_H3_WATER_UNDER_TINT", 0.25f);
	}
	cross_product3d(&camera->forward, &camera->up, &right);
	csmemset(parameters, 0, sizeof(parameters));
	parameters[0] = camera->z_near, parameters[1] = camera->z_far;
	parameters[4] = camera->position.z, parameters[5] = surface, parameters[6] = tint;
	for (k = 0; k < 6; k++)
	{
		float *v = &vertices[k * 12];
		float sx = corners[k][0] * tangent * aspect, sy = corners[k][1] * tangent * (flip ? -1.0f : 1.0f);

		v[0] = corners[k][0], v[1] = corners[k][1], v[2] = 0.0f, v[3] = 1.0f;
		/* (its ray: forward + its corner's share of right and up) */
		v[4] = camera->forward.i + right.i * sx + camera->up.i * sy;
		v[5] = camera->forward.j + right.j * sx + camera->up.j * sy;
		v[6] = camera->forward.k + right.k * sx + camera->up.k * sy;
		v[7] = 1.0f;
		/* (the water's diffuse colour - u[11] -, the light it scatters, by
		the light on it, as the frame's encoded colour; the pass's own fog
		under the water the same) */
		for (c = 0; c < 3; c++)
			v[8 + c] = sqrtf(MAX(u[11][c] * u[23][c], 0.0f));
		v[11] = MAX(u[11][3], 0.5f) * density_scale;
	}
	halo_custom_billboards(vertices, 6, -1, FALSE, parameters);
}

static char const h3_water_fragment_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform samplerCube tex3;\n"
	"uniform sampler2D tex4;\n"
	"uniform sampler2D tex5;\n"
	"uniform sampler2D tex6;\n"
	"uniform sampler2D tex7;\n"
	"uniform samplerCube tex8;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 fog_color;\n"
	"uniform sampler2D tex9;\n"
	"uniform sampler2D tex10;\n"
	"uniform vec4 h2u[27];\n"
	"vec2 cell(vec2 tc, float i, float lod)\n"
	"{\n"
	"	vec2 c = vec2(mod(i, 4.0), floor(i / 4.0));\n"
	"	float texels = max(float(textureSize(tex0, 0).x) * 0.25 / exp2(ceil(lod)), 1.0);\n"
	"	float edge = 0.5 / texels;\n"
	"	vec2 f = clamp(fract(tc), edge, 1.0 - edge);\n"
	"	return textureLod(tex0, (c + f) * 0.25, lod).rg * (255.0 / 254.0);\n"
	"}\n"
	"vec2 slopes(vec2 tc, float z)\n"
	"{\n"
	"	float n = h2u[7].z;\n"
	"	float s = fract(z) * n;\n"
	"	float i0 = min(floor(s), n - 1.0);\n"
	"	float i1 = i0 + 1.0 >= n ? 0.0 : i0 + 1.0;\n"
	"	vec2 px = tc * float(textureSize(tex0, 0).x) * 0.25;\n"
	"	vec2 dx = dFdx(px), dy = dFdy(px);\n"
	"	float lod = clamp(0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1.0)), 0.0, 7.0);\n"
	"	vec2 v = mix(cell(tc, i0, lod), cell(tc, i1, lod), s - i0);\n"
	"	return v * h2u[8].xy - 0.5 * h2u[8].xy;\n"
	"}\n"
	"float view_depth(float d)\n"
	"{\n"
	"	return h2u[10].z * h2u[10].w / (h2u[10].w - d * (h2u[10].w - h2u[10].z));\n"
	"}\n"
	"vec3 view_ray(vec2 uv)\n"
	"{\n"
	"	vec2 ndc = uv * 2.0 - 1.0;\n"
	"	if (h2u[4].w > 0.5) ndc.y = -ndc.y;\n"
	"	return h2u[2].xyz + h2u[3].xyz * (ndc.x * h2u[2].w * h2u[3].w) + h2u[4].xyz * (ndc.y * h2u[2].w);\n"
	"}\n"
	"vec3 scene_at(vec2 uv)\n"
	"{\n"
	"	vec2 suv = uv;\n"
	"	if (h2u[4].w > 0.5) suv.y = 1.0 - suv.y;\n"
	"	vec3 c = texture(tex2, clamp(suv, vec2(0.002), vec2(0.998))).rgb;\n"
	"	return c * c;\n"
	"}\n"
	"float depth_at(vec2 uv)\n"
	"{\n"
	"	return texelFetch(tex4, ivec2(clamp(uv, vec2(0.0), vec2(0.9999)) * h2u[0].zw + h2u[0].xy), 0).r;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = (gl_FragCoord.xy - h2u[0].xy) / max(h2u[0].zw, vec2(1.0));\n"
	"	vec3 ray = view_ray(uv);\n"
	"	vec3 camera = h2u[1].xyz;\n"
	"	vec3 P = camera + ray * view_depth(gl_FragCoord.z);\n"
	"	vec3 inc = camera - P;\n"
	"	float dist = max(length(inc), 0.0001);\n"
	"	inc /= dist;\n"
	"	float mip = max(dist / h2u[9].w, 1.0);\n"
	"	vec3 T = vec3(xT1.x, xT2.x, xT3.x), B = vec3(xT1.y, xT2.y, xT3.y), N = vec3(xT1.z, xT2.z, xT3.z);\n"
	"	vec2 vertex_base = vec2(0.5);\n"
	"	bool vertex_maps = false;\n"
	/* (a water whose vertices hold its maps' coordinates (h2u[18].w 2): its place in the map of them, tex10 over h2u[26]) */
	"	if (h2u[18].w > 1.5 && h2u[26].z > 0.0) {\n"
	"		vec4 m = texture(tex10, (P.xy - h2u[26].xy) * h2u[26].zw / float(textureSize(tex10, 0).x));\n"
	"		if (m.b > 0.05) { vertex_base = m.rg / m.b; vertex_maps = true; }\n"
	"	}\n"
	"	if (dot(N, N) < 0.01 || dot(T, T) < 0.01 || dot(B, B) < 0.01) { T = vec3(1.0, 0.0, 0.0); B = vec3(0.0, 1.0, 0.0); N = vec3(0.0, 0.0, 1.0); }\n"
	"	T = normalize(T); B = normalize(B); N = normalize(N);\n"
	"	if (N.z < 0.0) N = -N;\n"
	"	vec2 tc = xT0.xy;\n"
	"	vec2 base = vec2(dot(h2u[18].xyz, vec3(P.xy, 1.0)), dot(h2u[19].xyz, vec3(P.xy, 1.0)));\n"
	"	bool base_middle = h2u[18].w < 0.5 || (h2u[18].w > 1.5 && !vertex_maps);\n"
	"	if (h2u[18].w > 1.5) base = vertex_base;\n"
	"	if (base_middle) base = vec2(0.5);\n"
	"	vec4 shape = base_middle ? textureLod(tex6, base, 16.0) : texture(tex6, base);\n"
	"	if (h2u[21].w < 0.5) shape = vec4(1.0, 1.0, 0.0, 0.0);\n"
	"	float scene_d = depth_at(uv);\n"
	"	vec3 bed_point = camera + ray * view_depth(scene_d);\n"
	"	float through = length(bed_point - P);\n"
	"	float water_depth = max(P.z - bed_point.z, 0.0);\n"
	"	float hsg = 1.0;\n"
	"	if (h2u[21].y > 0.5 && h2u[21].y < 1.5) hsg = shape.x;\n"
	"	else if (h2u[21].y > 1.5) hsg = clamp(water_depth / max(h2u[15].z, 0.0001), 0.0, 1.0);\n"
	"	vec2 ripple_slope = vec2(0.0);\n"
	"	float ripple_foam = 0.0;\n"
	"	if (h2u[25].w > 0.5) {\n"
	"		vec2 rt = (P.xy - h2u[25].xy) / h2u[25].z;\n"
	"		if (all(greaterThan(rt, vec2(0.0))) && all(lessThan(rt, vec2(1.0)))) {\n"
	"			vec4 rb = texture(tex9, rt);\n"
	"			float edge = clamp(min(min(rt.x, rt.y), min(1.0 - rt.x, 1.0 - rt.y)) * 10.0, 0.0, 1.0);\n"
	"			ripple_slope = -(rb.rg * 255.0 - 128.0) / 64.0 * edge;\n"
	"			ripple_foam = rb.a * edge;\n"
	"		}\n"
	"	}\n"
	"	ripple_foam = clamp(ripple_foam, 0.0, 1.0);\n"
	"	float rlen = clamp(1.0 + 0.5 * length(ripple_slope), 1.0, 2.1);\n"
	"	float weak = 1.0 / rlen;\n"
	"	float hs = sqrt(hsg * h2u[10].x) * weak, ha = sqrt(hsg * h2u[10].y) * weak, hd = h2u[8].z * weak;\n"
	"	vec2 s0 = slopes(tc * h2u[5].xy + h2u[5].zw, h2u[7].x);\n"
	"	vec2 s1 = slopes(tc * h2u[6].xy + h2u[6].zw, h2u[7].y);\n"
	"	vec2 s2 = slopes(tc * h2u[5].xy * h2u[9].xy + h2u[5].zw, h2u[7].x * h2u[9].z);\n"
	"	s1 = s1 * ha + s2 * hd;\n"
	"	vec2 slope_shading = (s0 * hs + s1) * h2u[24].w / mip + ripple_slope;\n"
	"	vec2 slope_refraction = (s0 * max(hs, h2u[8].w) + s1) * h2u[24].w + ripple_slope;\n"
	"	vec3 nt = normalize(vec3(slope_shading, 1.0));\n"
	"	vec3 normal = normalize(T * nt.x + B * nt.y + N * nt.z);\n"
	"	vec3 light = h2u[24].rgb;\n"
	"	vec4 colour_map = base_middle ? textureLod(tex1, base, 16.0) : texture(tex1, base);\n"
	"	vec3 water_color = h2u[20].y > 0.5 ? colour_map.rgb * colour_map.rgb * h2u[11].w : h2u[11].rgb;\n"
	"	water_color *= light;\n"
	"	vec3 refraction = water_color, bed = water_color;\n"
	"	float bed_share = 0.0;\n"
	"	if (h2u[20].w > 0.5) {\n"
	"		vec2 bump = slope_refraction * inc.yx * h2u[14].x * clamp(3.0 * through, 0.0, 1.0);\n"
	"		bump *= clamp(2.0 / dist, 0.0, 1.0) * rlen;\n"
	"		vec2 ruv = uv + vec2(bump.x, h2u[4].w > 0.5 ? bump.y : -bump.y);\n"
	"		ruv = clamp(ruv, vec2(0.001), vec2(0.999));\n"
	"		if (depth_at(ruv) < gl_FragCoord.z) ruv = uv;\n"
	"		bed = scene_at(ruv);\n"
	"		vec3 point = camera + view_ray(ruv) * view_depth(depth_at(ruv));\n"
	"		float by_depth = abs(point.z - P.z), by_distance = length(point - P);\n"
	"		float d = mix(by_distance, by_depth, h2u[14].z);\n"
	"		float fogged = 1.0 - clamp(exp(-h2u[12].w * d), 0.0, 1.0);\n"
	"		float clear = clamp(1.0 - fogged * rlen, 0.0, 1.0) * clamp(1.0 - dist / h2u[14].y, 0.0, 1.0);\n"
	"		refraction = mix(water_color * rlen, bed, clear);\n"
	"		bed_share = clear;\n"
	"	}\n"
	"	float foam_factor = 0.0;\n"
	"	vec4 foam_color = vec4(0.0);\n"
	"	if (h2u[21].z > 1.5) foam_factor = shape.b;\n"
	"	foam_factor = max(ripple_foam, foam_factor);\n"
	"	if (foam_factor > 0.002) {\n"
	"		vec4 f0 = texture(tex5, tc * h2u[16].xy + h2u[16].zw), f1 = texture(tex5, tc * h2u[17].xy + h2u[17].zw);\n"
	"		foam_color = vec4(f0.rgb * f0.rgb * f1.rgb * f1.rgb, f0.a * f1.a);\n"
	"		foam_factor *= foam_color.a;\n"
	"	}\n"
	"	vec3 diffuse = h2u[12].rgb * clamp(normal.z, 0.0, 1.0) * light;\n"
	"	vec3 reflection = vec3(0.0);\n"
	"	if (h2u[20].z > 0.5) {\n"
	"		vec3 rd = reflect(-inc, normal);\n"
	"		rd.z = abs(rd.z);\n"
	"		vec4 env = textureLod(tex8, rd, h2u[23].w < 0.0 ? -h2u[23].w : min(textureQueryLod(tex8, rd).y, h2u[23].w));\n"
	"		if (h2u[22].w > 1.5) env.rgb *= env.rgb;\n"
	"		float spot = clamp(env.a - h2u[13].z, 0.0, 1.0), rest = min(env.a, h2u[13].z);\n"
	"		vec3 sun_rate = clamp(light - h2u[13].w, 0.0, 1.0);\n"
	"		reflection = env.rgb * (spot * dot(sun_rate, sun_rate) + rest) * h2u[13].y;\n"
	"	}\n"
	"	foam_color.rgb *= light;\n"
	"	float fresnel = h2u[13].x + (1.0 - h2u[13].x) * pow(1.0 - clamp(dot(inc, normal), 0.0, 1.0), h2u[23].x > 0.0 ? h2u[23].x : 2.5);\n"
	"	vec3 c = mix(refraction, reflection, fresnel);\n"
	"	bed_share *= 1.0 - fresnel;\n"
	"	c += diffuse;\n"
	"	if (h2u[21].x > 0.5) {\n"
	"		float alpha = h2u[21].x > 1.5 ? clamp(colour_map.a, 0.0, 1.0) : clamp(water_depth / max(h2u[14].w, 0.0001), 0.0, 1.0);\n"
	"		c = mix(bed, c, alpha);\n"
	"		bed_share = (1.0 - alpha) + bed_share * alpha;\n"
	"	}\n"
	"	c = mix(c, foam_color.rgb, foam_factor);\n"
	"	bed_share *= 1.0 - foam_factor;\n"
	"	if (dot(inc, N) < 0.0) {\n"
	"		float cosv = clamp(-dot(inc, normal), 0.0, 1.0);\n"
	"		vec3 above = scene_at(clamp(uv + slope_shading * 0.03, vec2(0.001), vec2(0.999)));\n"
	"		vec3 murk = water_color * 0.6;\n"
	"		float window = smoothstep(0.55, 0.75, cosv);\n"
	"		c = mix(murk, mix(above, murk, 0.35), window);\n"
	"		bed = vec3(0.0);\n"
	"		bed_share = 0.0;\n"
	"	}\n"
	"	float fogged = clamp((dist - h2u[22].x) / max(h2u[22].y - h2u[22].x, 0.001), 0.0, 1.0) * h2u[22].z;\n"
	"	c -= bed * bed_share;\n"
	"	c *= h2u[15].w;\n"
	"	c = c * (1.0 - fogged) + fog_color.rgb * fog_color.rgb * fogged * (1.0 - bed_share);\n"
	"	c += bed * bed_share;\n"
	"	float debug = h2u[19].w;\n"
	"	if (debug > 13.5) { fragment_color = vec4(fract(xT0.xy), 0.0, 1.0); return; }\n"
	"	if (debug > 12.5) { fragment_color = vec4(xT3.xyz * 0.5 + 0.5, 1.0); return; }\n"
	"	if (debug > 11.5) { fragment_color = vec4(xT2.xyz * 0.5 + 0.5, 1.0); return; }\n"
	"	if (debug > 10.5) { fragment_color = vec4(xT1.xyz * 0.5 + 0.5, 1.0); return; }\n"
	"	if (debug > 9.5) { fragment_color = vec4(shape.rgb, 1.0); return; }\n"
	"	if (debug > 8.5) { fragment_color = vec4(fract(tc), 0.0, 1.0); return; }\n"
	"	if (debug > 7.5) { fragment_color = vec4(vec3(fresnel), 1.0); return; }\n"
	"	if (debug > 6.5) { fragment_color = vec4(slope_shading + 0.5, 0.5, 1.0); return; }\n"
	"	if (debug > 5.5) { fragment_color = vec4(fract(base), shape.b, 1.0); return; }\n"
	"	if (debug > 4.5) { fragment_color = vec4(sqrt(bed), 1.0); return; }\n"
	"	if (debug > 3.5) { fragment_color = vec4(sqrt(clamp(reflection, 0.0, 1.0)), 1.0); return; }\n"
	"	if (debug > 2.5) { fragment_color = vec4(vec3(clamp(water_depth, 0.0, 1.0)), 1.0); return; }\n"
	"	if (debug > 1.5) { fragment_color = vec4(fract(P * 0.25), 1.0); return; }\n"
	"	if (debug > 0.5) { fragment_color = vec4(normal * 0.5 + 0.5, 1.0); return; }\n"
	"	if (h2u[23].y > 0.0) {\n"
	"		float under = 1.0 - exp(-h2u[23].y * dist);\n"
	"		c = mix(c, h2u[12].rgb * h2u[24].rgb, clamp(h2u[23].z + (1.0 - h2u[23].z) * under, 0.0, 1.0));\n"
	"	}\n"
	"	fragment_color = vec4(sqrt(clamp(c, 0.0, h2u[7].w)), 1.0);\n"
	"}\n";

/* the water passes' fragment programs, for a device that makes them ahead
and for its shader check: Halo 2's, its form with a cube, Halo 3's; NULL past
them */
char const *rasterizer_halo2_water_program_source(int index)
{
	return index == 0 ? h2_water_fragment_source : index == 1 ? h2_water_fragment_source_cube :
		index == 2 ? h3_water_fragment_source : NULL;
}

static void h3_water_stage(int stage, boolean wrap, boolean mips)
{
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_ADDRESSU, wrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_ADDRESSV, wrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MIPFILTER, mips ? D3DTEXF_LINEAR : D3DTEXF_POINT);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MAXMIPLEVEL, 0);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, D3DTSS_MIPMAPLODBIAS, 0);
}

static boolean h3_water_pass_draw(struct transparent_geometry_group *group, struct shader_transparent_water_definition *water,
	short vertex_type, short permutation_index, boolean write_depth)
{
	float u[26][4];
	long maps[2] = { NONE, NONE };
	struct render_fog const *fog = &global_window_parameters.fog;
	struct render_camera const *camera = &global_window_parameters.camera;
	real_vector3d right;
	long width = camera->viewport_bounds.x1 - camera->viewport_bounds.x0;
	long height = camera->viewport_bounds.y1 - camera->viewport_bounds.y0;
	float time = global_frame_parameters.game_time_sec;

	csmemset(u, 0, sizeof(u));
	if (!h3_level_water_pass_values((water->flags >> 12) & 7, time, water->base_map.index != NONE, (float (*)[4])u, maps))
		return FALSE;
	/* the maps past the device's four stages, each bound at stage 0 in turn:
	the scene's depth, the foam, the shape map */
	halo_custom_fragment_extra(-1, 0, 0);
	halo_custom_fragment_extra(0, -1, 0);
	if (maps[0] != NONE)
	{
		rasterizer_set_texture(0, 0, 0, maps[0], 0);
		halo_custom_fragment_extra(1, 0, 0);
	}
	if (maps[1] != NONE)
	{
		rasterizer_set_texture(0, 0, 0, maps[1], 0);
		halo_custom_fragment_extra(2, 0, 1);
	}
	/* the wave slope sheet, the colour texture, the scene, the cube (and
	the cube with mips made by the device from its one level, tex8) */
	rasterizer_set_texture(0, 0, 0, water->ripple_maps.index, 0);
	h3_water_stage(0, TRUE, TRUE);
	rasterizer_set_texture(1, 0, 0, water->base_map.index, group->shader_permutation_index);
	h3_water_stage(1, FALSE, TRUE);
	rasterizer_halo2_scene_texture(2);
	rasterizer_set_texture(3, 2, 0, water->reflection_map.index, group->shader_permutation_index);
	h3_water_stage(3, FALSE, FALSE);
	halo_custom_fragment_extra(4, 3, 3);
	IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_CULLMODE, D3DCULL_NONE);
	SetRenderStateSmart(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
	SetRenderStateSmart(D3DRS_ALPHABLENDENABLE, FALSE);
	SetRenderStateSmart(D3DRS_ALPHATESTENABLE, FALSE);
	SetRenderStateSmart(D3DRS_ZENABLE, TRUE);
	SetRenderStateSmart(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	SetRenderStateSmart(D3DRS_ZWRITEENABLE, write_depth);
	rasterizer_set_vertex_shader_permutation(_vertex_shader_transparent_water_reflection, vertex_type, permutation_index);
	/* (the mesh's own texture coordinates to the fragment: the ripple
	scale 1, no scroll) */
	{
		real vertex_constants[3][4] = { { 1.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };

		IDirect3DDevice8_SetVertexShaderConstant(global_d3d_device, -84, vertex_constants, 3);
	}
	{
		struct pixel_shader_definition pixel_shader;

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 0x01 | (0x01 << 5) | (0x01 << 10) | (0x01 << 15);
		rasterizer_set_pixel_shader(&pixel_shader);
	}
	cross_product3d(&camera->forward, &camera->up, &right);
	u[0][0] = camera->position.x, u[0][1] = camera->position.y, u[0][2] = camera->position.z, u[0][3] = time;
	u[1][0] = camera->forward.i, u[1][1] = camera->forward.j, u[1][2] = camera->forward.k;
	u[1][3] = (float)tan(camera->vertical_field_of_view * 0.5f);
	u[2][0] = right.i, u[2][1] = right.j, u[2][2] = right.k;
	u[2][3] = height > 0 ? (float)width / (float)height : 1.0f;
	u[3][0] = camera->up.i, u[3][1] = camera->up.j, u[3][2] = camera->up.k;
	u[3][3] = h2_water_env("HALO_H2_DISTORTION_FLIP", 1.0f);
	u[9][2] = camera->z_near, u[9][3] = camera->z_far;
	u[21][0] = fog->atmospheric_minimum_distance;
	u[21][1] = fog->atmospheric_maximum_distance;
	/* (the atmospheric fog: off by default - HALO_H3_WATER_ATMOSPHERE=1 on -:
	the Halo 3 level's opaque surfaces are not fogged by this engine's
	atmospheric fog, and the water fogged to its pale colour at a few world
	units read as the rapid's milky white) */
	u[21][2] = TEST_FLAG(water->flags, _shader_transparent_water_atmospheric_fog_bit) ?
		fog->atmospheric_maximum_density * h2_water_env("HALO_H3_WATER_ATMOSPHERE", 0.0f) : 0.0f;
	/* (Halo 3's ripple buffer around the camera, tex9: u[24] its corner,
	side and whether there is one) */
	{
		long side = 0;
		unsigned char const *buffer = halo_custom_fragment_image ?
			h3_water_ripple_buffer(camera->position.x, camera->position.y, time, &side, u[24]) : NULL;

		if (buffer)
		{
			halo_custom_fragment_image(5, (int)side, (int)side, buffer);
			u[24][3] = 1.0f;
		}
	}
	/* (the camera under the water: every water surface fogged as the
	frame is, h3_water_under_draw - the lake's seen from the pool too) */
	{
		float at[3] = { camera->position.x, camera->position.y, camera->position.z }, depth, surface;

		u[22][1] = u[22][2] = 0.0f;
		if (h3_water_camera_under(at, &depth, &surface))
		{
			u[22][1] = MAX(u[11][3], 0.5f) * h2_water_env("HALO_H3_WATER_UNDER_FOG", 0.5f);
			u[22][2] = h2_water_env("HALO_H3_WATER_UNDER_TINT", 0.25f);
		}
	}
	/* (the map of the water's colour and shape map coordinates by world place, tex10: u[25] where it lies) */
	u[25][0] = u[25][1] = u[25][2] = u[25][3] = 0.0f;
	if (halo_custom_fragment_image)
	{
		long side = 0;
		unsigned char const *map = h3_level_water_coordinate_map(&side, u[25]);

		if (map)
			halo_custom_fragment_image(6, (int)side, (int)side, map);
		else
			u[25][2] = u[25][3] = 0.0f;
	}
	halo_custom_fragment_program(h3_water_fragment_source, &u[0][0], 26);
	rasterizer_transparent_geometry_group_draw__internal(group, FALSE);
	halo_custom_fragment_program(NULL, NULL, 0);
	/* (the splashes' particles, once a frame, over the water: the scene's
	depth copy still in slot 0) */
	/* (flip: the device's clip space is not the scene copy's - the copy's
	flip, HALO_H2_DISTORTION_FLIP, is the opposite of the vertices': with it
	the sprites of the bottom of the frame were drawn at its top, the tyres'
	spray in the sky, the fog's rays upside down) */
	h3_water_sprites_draw(camera, width, height, time, u[3][3] < 0.5f, u[23]);
	h3_water_under_draw(camera, width, height, time, u[3][3] < 0.5f, (float const (*)[4])u);
	halo_custom_fragment_extra(-1, 0, 0);
	return TRUE;
}

/* this draw's water by Halo 2's pass (decided before the ripple target is
bound: the scene's copy draws through stage 0) */
static boolean halo2_water_pass;
/* (and by Halo 3's: a made Halo 3 level's water, over the scene's copy too) */
static boolean halo3_water_pass;

void rasterizer_halo2_water_begin(struct transparent_geometry_group const *group,
	struct shader_transparent_water_definition const *water)
{
	(void)group;
	halo2_water_pass = halo2_mode_active() && TEST_FLAG(water->flags, _shader_transparent_water_h2_pass_bit) &&
		!HALO2_WATER_ENV_ONCE("HALO_H2_WATER_PASS_OFF") && halo_custom_fragment_program && rasterizer_halo2_copy_screen();
	/* (a device with the pass's textures: the depth buffer's copy and the device's own stages at a slot, the ripples'
	image - a renderer that sets the slots alone draws the water as before) */
	halo3_water_pass = !halo2_water_pass && TEST_FLAG(water->flags, _shader_transparent_water_h3_pass_bit) && halo3_mode_active() &&
		halo_custom_fragment_program && halo_custom_fragment_extra && halo_custom_fragment_image && rasterizer_halo2_copy_screen();
}

/* (rasterizer_water_draw) whether the reflection map, bound
before Halo 2's pass takes the draw, is a pool's own 2D map: bound as a 2D
texture, not asked for as a cube - the pass binds it again as its kind
(h2_water_pass_draw); asked as a cube, 07a's garden and Gravemind pools
logged "2d texture expected cube map" every frame */
boolean rasterizer_halo2_water_reflection_2d(struct shader_transparent_water_definition const *water)
{
	return halo2_water_pass && water->reflection_map.index != NONE && !h2_water_reflection_cube(water);
}

boolean rasterizer_halo2_water_draw(struct transparent_geometry_group const *group,
	struct shader_transparent_water_definition *water, short vertex_type, short permutation_index, boolean write_depth)
{
	if (halo3_water_pass)
	{
		halo3_water_pass = FALSE;
		return h3_water_pass_draw((struct transparent_geometry_group *)group, water, vertex_type, permutation_index, write_depth);
	}
	if (!halo2_water_pass)
		return FALSE;
	halo2_water_pass = FALSE;
	return h2_water_pass_draw((struct transparent_geometry_group *)group, water, vertex_type, permutation_index, write_depth);
}
#endif
