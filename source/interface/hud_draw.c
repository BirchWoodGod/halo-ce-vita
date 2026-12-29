/*
HUD_DRAW.C

symbols in this file:
000C08E0 0010:
	_get_return_eip (0000)
000C08F0 0030:
	_check_stack_buffer (0000)
000C0920 0110:
	_code_000c0920 (0000)
000C0A30 0010:
	_hud_globals_get_scale (0000)
000C0A40 01f0:
	_hud_retrieve_bitmap_and_bounding_rect (0000)
000C0C30 01e0:
	_code_000c0c30 (0000)
000C0E10 01e0:
	_code_000c0e10 (0000)
000C0FF0 0038:
	_fast_ftol_C (0000)
000C1030 0140:
	_real_argb_color_to_pixel32 (0000)
000C1170 00c0:
	_real_rgb_color_to_pixel32 (0000)
000C1230 00b0:
	_real_alpha_intensity_to_pixel32 (0000)
000C12E0 03c0:
	_hud_calculate_point (0000)
000C16A0 0020:
	_get_flash_duration (0000)
000C16C0 0260:
	_get_flash_color (0000)
000C1920 0220:
	_code_000c1920 (0000)
000C1B40 08e0:
	_code_000c1b40 (0000)
000C2420 0180:
	_code_000c2420 (0000)
000C25A0 0140:
	_hud_draw_bitmap_direct (0000)
000C26E0 0520:
	_hud_draw_meter (0000)
000C2C00 0740:
	_hud_draw_numbers (0000)
000C3340 0040:
	_hud_draw_bitmap (0000)
000C3380 0280:
	_hud_draw_static_element (0000)
000C3600 0210:
	_hud_draw_weapon_overlays (0000)
0026FD68 0015:
	??_C@_0BF@LPAPHBIL@corrupt?5stack?5at?5?$CFd?$CB?$AA@ (0000)
0026FD80 0018:
	??_C@_0BI@PIKMLAKB@corrupt?5return?5address?$CB?$AA@ (0000)
0026FD98 0024:
	??_C@_0CE@JPFFJICF@c?3?2halo?2SOURCE?2interface?2hud_dra@ (0000)
0026FDBC 0011:
	??_C@_0BB@HJJFJKIM@frame_index?5?$DO?$DN?50?$AA@ (0000)
0026FDD0 0005:
	??_C@_04POIGMEJN@clip?$AA@ (0000)
0026FDD8 0036:
	??_C@_0DG@HKMKFIHC@player?9?$DOlocal_player_index?$DN?$DNrend@ (0000)
0026FE10 0011:
	??_C@_0BB@NLHGFKHK@verify?5?$DN?$DN?5result?$AA@ (0000)
0026FE24 0023:
	??_C@_0CD@KHKIMBNF@intensity?$DO?$DN0?40f?5?$CG?$CG?5intensity?$DM?$DN1?4@ (0000)
0026FE48 000a:
	??_C@_09MKANOGAA@placement?$AA@ (0000)
0026FE54 0013:
	??_C@_0BD@GFIGJECD@absolute_placement?$AA@ (0000)
0026FE68 002e:
	??_C@_0CO@FKHKBGNC@render?4local_player_index?$DN?$DNlocal@ (0000)
0026FE98 0004:
	__real@40c90e56 (0000)
0026FE9C 0025:
	??_C@_0CF@FIKNBIIH@dest_value?$DO?$DN0?40f?5?$CG?$CG?5dest_value?$DM?$DN@ (0000)
0026FEC4 001d:
	??_C@_0BN@IFLKFMOJ@source_bitmap?$DN?$DNnumber_bitmap?$AA@ (0000)
00453AB4 0004:
	_bss_00453ab4 (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "math/real_math.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps_inlines.h"
#include "bitmaps/bitmap_utilities.h"
#include "cache/cache_files.h"
#include "cache/texture_cache.h"
#include "mcc_cache.h"
#include "mcc_hud_draw.h"
#include "effects/particles.h"
#include "game/game.h"
#include "game/players.h"
#include "interface/hud_definitions.h"
#include "interface/hud_draw.h"
#include "interface/interface.h"
#include "interface/unit_hud_interface_definition.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "units/unit_definitions.h"
#include "units/units.h"

/* ---------- constants */

enum
{
	_hud_dont_scale_offset_bit = 0,
	/* port: Halo PC's "use high resolution scale" (port/common/content/game/ce_hud.c),
	which only a Custom Edition map's numbers keep: their digits are drawn
	at half size, as Halo PC draws them (no Xbox map sets it) */
	_hud_port_high_resolution_scale_bit = 2,
};

/* hud number and meter definitions (no shared header declares these yet;
   number_hud_element_definition, hud_number_definition and
   rasterizer_meter_parameters have identical TU-local copies in hud_messaging.c,
   hud_nav_points.c, hud_weapon.c and rasterizer_xbox_dynavobgeom.c) */
enum
{
	hud_number_group_tag = 'hud#',
};

enum hud_number_show_flags
{
	_hud_number_show_all_leading_zeros_bit = 0,
	_hud_number_show_only_when_zoomed_bit,
	_hud_number_show_trailing_m_bit,

	NUMBER_OF_HUD_NUMBER_SHOW_FLAGS
};

enum hud_number
{
	_hud_number_decimal_index = 10,
	_hud_number_colon_index,
	_hud_number_negative_sign_index,
	_hud_number_meters_index,
	_hud_number_kilometers_index
};

enum hud_meter_flags
{
	_hud_meter_switch_color_on_state_change_bit = 0,
	_hud_meter_interpolates_between_min_max_bit,
	_hud_meter_interpolate_in_hsv_space_bit,
	_hud_meter_interpolate_along_farthest_hue_path_bit,
	_hud_meter_invert_interpolation_value_bit,

	NUMBER_OF_HUD_METER_FLAGS
};

enum hud_flash_flags
{
	_hud_flash_reverse_colors_bit = 0,
};

enum hud_weapon_overlay_flags
{
	_hud_overlay_flashes_bit = 0,
	_hud_overlay_runtime_invalid_bit,
};

enum hud_multitexture_overlay_effector_type
{
	_hud_multitexture_overlay_effector_type_tint = 0,
	_hud_multitexture_overlay_effector_type_horizontal_offset,
	_hud_multitexture_overlay_effector_type_vertical_offset,
	_hud_multitexture_overlay_effector_type_alpha,

	NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_EFFECTOR_TYPES
};

enum hud_multitexture_overlay_effector_destination
{
	_hud_multitexture_overlay_effector_destination_geometry_offset = 0,
	_hud_multitexture_overlay_effector_destination_primary_map,
	_hud_multitexture_overlay_effector_destination_secondary_map,
	_hud_multitexture_overlay_effector_destination_tertiary_map,

	NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_EFFECTOR_DESTINATIONS
};

enum hud_multitexture_overlay_effector_source
{
	_hud_multitexture_overlay_effector_source_player_pitch = 0,
	_hud_multitexture_overlay_effector_source_player_pitch_tangent,
	_hud_multitexture_overlay_effector_source_player_yaw,
	_hud_multitexture_overlay_effector_source_weapon_ammo_loaded,
	_hud_multitexture_overlay_effector_source_weapon_ammo_total,
	_hud_multitexture_overlay_effector_source_weapon_heat,
	_hud_multitexture_overlay_effector_source_explicit,
	_hud_multitexture_overlay_effector_source_zoom_level,

	NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_EFFECTOR_SOURCES
};

enum hud_multitexture_overlay_blend_function
{
	_hud_multitexture_overlay_blend_function_add = 0,
	_hud_multitexture_overlay_blend_function_subtract,
	_hud_multitexture_overlay_blend_function_multiply,
	_hud_multitexture_overlay_blend_function_multiply2x,
	_hud_multitexture_overlay_blend_function_dot,

	NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS
};

enum bitmap_group_type
{
	_bitmap_group_type_interface_bitmaps = 4,
};

enum
{
	_shader_framebuffer_blend_function_alpha_blend = 0,
	_shader_framebuffer_blend_function_multiply,
	_shader_framebuffer_blend_function_double_multiply,
	_shader_framebuffer_blend_function_add,
	_shader_framebuffer_blend_function_subtract,
	_shader_framebuffer_blend_function_component_min,
	_shader_framebuffer_blend_function_component_max,
	_shader_framebuffer_blend_function_alpha_multiply_add,
};

/* ---------- macros */

#define hud_number_definition_get(index) \
	((struct hud_number_definition *)tag_get(hud_number_group_tag, (index)))

#define _hud_anchor_right_bit 0
#define _hud_anchor_bottom_bit 1

/* ---------- structures */

struct number_hud_element_definition
{
	struct hud_placement_definition placement;
	struct hud_color_definition colors;
	char digits;
	byte number_flags;
	char fractional_digits;
	byte pad;
	long unused[3];
};

struct hud_number_definition
{
	struct tag_reference number_bitmap;
	char character_width;
	char screen_width;
	char x_offset;
	char y_offset;
	char decimal_point_width;
	char colon_width;
	short pad;
	long unused[19];
};

struct rasterizer_meter_parameters
{
	pixel32 gradient_min_color;
	pixel32 gradient_max_color;
	pixel32 background_color;
	pixel32 flash_color;
	boolean flash_color_is_negative;
	boolean tint_mode_2;
	/* port: a Custom Edition meter's minimum alpha, as a byte, or zero
	(rasterizer_xbox_dynavobgeom.c) */
	byte port_minimum_alpha;
	byte pad13;
	pixel32 tint_color;
	real gradient;
};

struct weapon_hud_overlay_item
{
	struct hud_placement_definition placement;
	struct hud_color_definition colors;
	short frame_rate;
	short pad;
	short sequence_index;
	short type;
	long flags;
	long unused[14];
};

struct weapon_hud_overlay_definition
{
	struct tag_reference bitmap;
	struct tag_block items;
};

struct weapon_interface_magazine_state
{
	boolean reloading;
	boolean can_fire;
	short rounds_loaded;
	short rounds_loaded_maximum;
	short rounds_remaining;
	short rounds_remaining_maximum;
};

struct weapon_interface_state
{
	real heat;
	real age;
	boolean overheated;
	byte pad09;
	short magazine_count;
	struct weapon_interface_magazine_state magazines[2];
};

struct multitexture_overlay_hud_element_effector_definition
{
	long unused0[16];
	short destination_type;
	short destination;
	short source;
	word pad46;
	real in_bounds[2];
	real out_bounds[2];
	long unused58[16];
	real_rgb_color tint_color_lower_bounds;
	real_rgb_color tint_color_upper_bounds;
	short periodic_function;
	word padB2;
	real periodic_function_period;
	real periodic_function_phase;
	long unusedBC[8];
};

struct multitexture_overlay_hud_element_definition
{
	word flags;
	short type;
	short framebuffer_blend_function;
	word pad06;
	long unused08[8];
	word map_flags[3];
	short map_blending_function[2];
	short pad32;
	real_vector2d map_scale[3];
	real_vector2d map_offset[3];
	struct tag_reference map[3];
	short map_clamp[3];
	short pad9A;
	long unused9C[46];
	struct tag_block functions;
	long unused160[32];
};

typedef char number_hud_element_definition_size_assert[
	sizeof(struct number_hud_element_definition) == 0x54 ? 1 : -1];
typedef char hud_number_definition_size_assert[
	sizeof(struct hud_number_definition) == 0x64 ? 1 : -1];
typedef char rasterizer_meter_parameters_size_assert[
	sizeof(struct rasterizer_meter_parameters) == 0x1C ? 1 : -1];
typedef char weapon_interface_state_size_assert[
	sizeof(struct weapon_interface_state) == 0x20 ? 1 : -1];
typedef char multitexture_overlay_hud_element_effector_definition_size_assert[
	sizeof(struct multitexture_overlay_hud_element_effector_definition) == 0xDC ? 1 : -1];
typedef char multitexture_overlay_hud_element_definition_size_assert[
	sizeof(struct multitexture_overlay_hud_element_definition) == 0x1E0 ? 1 : -1];

/* ---------- prototypes */

static real_rectangle2d const *get_sprite_clip_rect(
	long bitmap_group_index,
	short sequence_index,
	short frame_index);
static void hud_calculate_bitmap_bounds(
	struct bitmap_data const *bitmap,
	short placement_type,
	real_rectangle2d const *clip,
	real_rectangle2d *bounds,
	boolean is_interface_bitmap);
static void hud_draw_bitmap_internal(
	void *meter_parameters,
	struct bitmap_data const *bitmap,
	point2d const *point,
	real_rectangle2d const *clip,
	real_rectangle2d const *bounds,
	real_vector2d const *xy_scale,
	real theta,
	pixel32 color);
static void hud_draw_bitmap_with_meter(
	void *meter_parameters,
	struct bitmap_data const *bitmap,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct hud_placement_definition const *placement,
	real_rectangle2d const *clip,
	real scale,
	real theta,
	pixel32 color,
	boolean in_multiplayer,
	boolean is_interface_bitmap,
	boolean is_crosshair_bitmap);
static boolean hud_draw_multitexture_overlay_get_current_weapon_definition(
	struct player_datum const *player,
	struct weapon_interface_state *weapon_state);
static void hud_draw_multitexture_overlay(
	struct multitexture_overlay_hud_element_definition const *overlay,
	short local_player_index,
	point2d const *point,
	real_rectangle2d const *clip,
	real_rectangle2d const *bounds,
	real_vector2d const *xy_scale,
	real theta,
	pixel32 color);

#ifdef _WIN64
/* <execinfo.h>'s (port/windows/src/win32_posix.c) */
int backtrace(void **frames, int count);
#endif

/* ---------- globals */

/* port: a hud bitmap's bad sequence or sprite was reported (once) */
static boolean hud_bad_bitmap_reported = FALSE;

/* ---------- public code */

/* Inspect the guarded caller's frame, not the return site of this helper.
 * A normal prologue would replace EBP and defeat the paired stack check. */
#ifndef HALO_XBOX_CONSOLE
__attribute__((noinline)) long get_return_eip(
	void)
{
#ifdef _WIN64
	/* an x64 Windows frame pointer points into its frame, not at the saved
	one, so there is no chain to follow: the unwind information finds the
	caller's return address instead (the return addresses into this
	function, into the guarded caller, and the guarded caller's own) */
	void *frames[3];

	return backtrace(frames, 3) == 3 ? (long)(__INTPTR_TYPE__)frames[2] : 0;
#else
	/* the caller's return address, as [ebp+4] is in the naked original */
	return (long)(__INTPTR_TYPE__)__builtin_return_address(1);
#endif
}
#else
__declspec(naked) long get_return_eip(
	void)
{
	__asm
	{
		mov eax, [ebp+4]
		ret
	}
}
#endif

real hud_globals_get_scale(
	boolean in_multiplayer)
{
	return 1.0f;
}

#ifdef HALO_CUSTOM_EDITION
/* port: the scale of what the HUD draws from a bitmap group with no
placement of its own to scale it (the HUD globals' digits, the waypoints'
arrows, the triangle over teammates: hud.c): a bitmap group forcing the high resolution scale is drawn at half
its size, and one with the 0.5 HUD scale at half that (the elements of HUD
interfaces have it from their placements: ce_hud.c) */
real hud_bitmap_group_scale(
	long bitmap_group_index)
{
	real scale = 1.0f;

	if (bitmap_group_index != NONE)
	{
		struct bitmap_group const *group = bitmap_group_get(bitmap_group_index);

		if (TEST_FLAG(group->flags, _bitmap_group_force_hud_high_resolution_scale_bit))
			scale *= 0.5f;
		if (TEST_FLAG(group->flags, _bitmap_group_half_hud_scale_bit))
			scale *= 0.5f;
	}
	return scale;
}

/* port: the weapon's zoom mask (interface.c) and its group's high
resolution scale. The screen effect draws a mask at its bitmap's size
(rasterizer_xbox_screen_effect.c), so a Custom Edition map's high resolution
mask is drawn at that scale, as Halo PC with Chimera draws it
(fix/hud_bitmap_scale.cpp); any other mask (a cinematic's) at its size */
static struct bitmap_data const *hud_screen_effect_mask;
static real hud_screen_effect_mask_bitmap_scale = 1.0f;

void hud_set_screen_effect_mask(
	struct bitmap_data const *mask,
	long bitmap_group_index)
{
	hud_screen_effect_mask = mask;
	hud_screen_effect_mask_bitmap_scale = mask ? hud_bitmap_group_scale(bitmap_group_index) : 1.0f;
}

real hud_screen_effect_mask_scale(
	struct bitmap_data const *mask)
{
	return mask && mask == hud_screen_effect_mask ? hud_screen_effect_mask_bitmap_scale : 1.0f;
}
#endif

void hud_retrieve_bitmap_and_bounding_rect(
	long bitmap_group_index,
	short sequence_index,
	short frame_index,
	struct bitmap_data const **bitmap,
	real_rectangle2d const **clip)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	match_assert("c:\\halo\\SOURCE\\interface\\hud_draw.c", 193, bitmap);
	match_assert("c:\\halo\\SOURCE\\interface\\hud_draw.c", 194, clip);

	if (bitmap_group_index!=NONE)
	{
		struct bitmap_group *group = bitmap_group_get(bitmap_group_index);

		/* port: and not below the first sequence (the index is the map's) */
		if (sequence_index>=0 && sequence_index<group->sequences.count)
		{
			struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
				&group->sequences, sequence_index, struct bitmap_group_sequence);
			long sprite_count;

			frame_index &= 0x7FFF;
			match_assert("c:\\halo\\SOURCE\\interface\\hud_draw.c", 205, frame_index >= 0);

			sprite_count = sequence->sprites.count;
			if (sprite_count)
			{
				/* port: a negative sprite count would give a negative sprite.
				A sprite's bitmap must be one the group has, or the sprite is
				not drawn. */
				struct bitmap_group_sprite *sprite = sprite_count>0 ? TAG_BLOCK_GET_ELEMENT(
					&sequence->sprites, frame_index%sprite_count, struct bitmap_group_sprite) : NULL;

				if (sprite && sprite->bitmap_index>=0 && sprite->bitmap_index<group->bitmaps.count)
				{
					*bitmap = TAG_BLOCK_GET_ELEMENT(
						&group->bitmaps, sprite->bitmap_index, struct bitmap_data);
				}
				else
				{
					*bitmap = NULL;
					if (!hud_bad_bitmap_reported)
					{
						hud_bad_bitmap_reported = TRUE;
						error(_error_silent, "hud bitmap 0x%08lX sequence #%d has a bad sprite (not drawn)",
							(unsigned long)bitmap_group_index, sequence_index);
					}
				}
			}
			else
			{
				*bitmap = bitmap_group_get_bitmap_from_sequence(
					bitmap_group_index, sequence_index, frame_index);
			}
		}
	}

	if (*bitmap)
		*clip = get_sprite_clip_rect(bitmap_group_index, sequence_index, frame_index);
	else
		*clip = NULL;

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 228);

	return;
}

static boolean hud_draw_multitexture_overlay_get_current_weapon_definition(
	struct player_datum const *player,
	struct weapon_interface_state *weapon_state)
{
	boolean result = FALSE;
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	long weapon_index;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	weapon_index = unit_inventory_get_weapon(
		player->unit_index,
		unit_get(player->unit_index)->unit.current_weapon_index);
	if (weapon_index == NONE)
	{
		struct unit_datum *unit = unit_get(player->unit_index);

		if (unit->object.parent_object_index != NONE &&
			unit->unit.parent_seat_index != NONE)
		{
			struct unit_datum *parent_unit = unit_get(unit->object.parent_object_index);
			struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
				&unit_definition_get(parent_unit->definition_index)->unit.seats,
				unit->unit.parent_seat_index,
				struct unit_seat);

			if (TEST_FLAG(seat->flags, _unit_seat_gunner_bit))
			{
				weapon_index = unit_inventory_get_weapon(
					unit->object.parent_object_index,
					unit_get(
						unit->object.parent_object_index)->unit.current_weapon_index);
			}
		}
	}

	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud_draw.c",
		1021,
		player->local_player_index==render.local_player_index);

	if (weapon_index != NONE)
	{
		struct weapon_definition *weapon_definition = weapon_definition_get(
			weapon_get(weapon_index)->definition_index);

		weapon_build_weapon_interface_state(weapon_index, weapon_state);
		result = TRUE;
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 1032);

	return result;
}

/* port: the Xbox point sampled the HUD's multitexture overlays and meters
for one player, whose HUD it drew texel for pixel at 640x480, and filtered
them for split screen, whose HUD it scaled. Drawn at any other size they are
scaled too, and point sampling gives them blocky, uneven edges (the most on a
Custom Edition map's HUD, whose high resolution bitmaps are drawn at half
their size): filtered then, as split screen's were.
display.resolution_scaling = "original" draws at 640x480, texel for pixel.
A console's widescreen (HALO_CONSOLE_ANAMORPHIC_SCREEN) lays the HUD out
wider than its 640 pixels and draws it narrower by as much: scaled across,
so filtered too (point sampled, the Xbox's bars and ammunition ticks were
rough and uneven in widescreen). */
static boolean hud_point_sampled(
	real_vector2d const *xy_scale)
{
	return local_player_count() == 1 &&
		halo_screen_scale() == 1.0f &&
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
		halo_screen_width() == 640 &&
#endif
		xy_scale->i == 1.0f &&
		xy_scale->j == 1.0f;
}

/* the rasterizer's combine for a multitexture overlay's blending function */
static short hud_multitexture_blend_code(
	short blending_function)
{
	switch (blending_function)
	{
	case _hud_multitexture_overlay_blend_function_add:
		return _shader_framebuffer_blend_function_alpha_blend;
	case _hud_multitexture_overlay_blend_function_subtract:
		return _shader_framebuffer_blend_function_double_multiply;
	case _hud_multitexture_overlay_blend_function_multiply:
		return _shader_framebuffer_blend_function_multiply;
	case _hud_multitexture_overlay_blend_function_multiply2x:
		return _shader_framebuffer_blend_function_add;
	case _hud_multitexture_overlay_blend_function_dot:
		return _shader_framebuffer_blend_function_subtract;
	}
	return _shader_framebuffer_blend_function_alpha_blend;
}

#ifdef HALO_CUSTOM_EDITION
#include "opensauce.h"
#include "ce_gearbox_maps.h" /* port/common/content/game/ce_gearbox_maps.c */

/* port: Halo PC picks the pixel shader of a three map overlay from a list of
its 25 pairs of blending functions (add, dot, multiply, multiply 2x, subtract
for each of the two), but one place too early: it draws the pair before the
one the tag asks for, and for add then add the first map alone. Chimera
fixes the order for every map and keeps Halo PC's order only for a list of
older Custom Edition maps (matched by name and tag checksum), and so do we:
those on its list that rely on it (port/common/content/game/ce_gearbox_maps.c, from
Chimera's fix/multitexture_overlay_fix.cpp by SnowyMouse, Aerocatia and
Cambidd; GPL-3.0). OpenSauce maps (SPV3's) were made against Halo PC's
order, so we keep it for them too: their overlays are drawn with the pair
Halo PC draws (SPV3's dynamic reticles drew a flat square at the crosshair
with the pair asked for). FALSE, and the overlay drawn as the Xbox draws
it, for any other map. Two map overlays are left as they are: Halo PC's
second pair there reads a texture stage nothing set. */
static boolean hud_multitexture_overlay_gearbox_pair(
	short const blending_function[2],
	short pc_blending_function[2],
	boolean *first_map_only)
{
	/* each blending function's place in Halo PC's list, and back */
	static short const place[NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS] =
	{
		0, /* add */
		4, /* subtract */
		2, /* multiply */
		3, /* multiply 2x */
		1, /* dot */
	};
	static short const function_at[NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS] =
	{
		_hud_multitexture_overlay_blend_function_add,
		_hud_multitexture_overlay_blend_function_dot,
		_hud_multitexture_overlay_blend_function_multiply,
		_hud_multitexture_overlay_blend_function_multiply2x,
		_hud_multitexture_overlay_blend_function_subtract,
	};
	/* (said once for each map loaded: ce_gearbox_maps_loads) */
	static unsigned long logged_load = 0;
	boolean listed = ce_gearbox_map_relies_on(_ce_look_gearbox_multitexture_blend_modes);
	short pair;

	if ((!opensauce_map_active() && !listed) ||
		blending_function[0] < 0 || blending_function[0] >= NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS ||
		blending_function[1] < 0 || blending_function[1] >= NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS)
	{
		return FALSE;
	}
	if (logged_load != ce_gearbox_maps_loads())
	{
		logged_load = ce_gearbox_maps_loads();
		error(_error_silent, "%s: HUD multitexture overlays drawn with Halo PC's blending functions",
			listed ? "Custom Edition map on Chimera's list" : "OpenSauce map");
	}
	pair = place[blending_function[0]] * NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS +
		place[blending_function[1]] - 1;
	*first_map_only = pair < 0;
	if (pair >= 0)
	{
		pc_blending_function[0] = function_at[pair / NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS];
		pc_blending_function[1] = function_at[pair % NUMBER_OF_HUD_MULTITEXTURE_OVERLAY_BLEND_FUNCTIONS];
	}
	return TRUE;
}
#endif

static void hud_draw_multitexture_overlay(
	struct multitexture_overlay_hud_element_definition const *overlay,
	short local_player_index,
	point2d const *point,
	real_rectangle2d const *clip,
	real_rectangle2d const *bounds,
	real_vector2d const *xy_scale,
	real theta,
	pixel32 color)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	struct player_datum *player;
	struct weapon_interface_state weapon_state;
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	real_point2d texture_offset[3];
	real_rgb_color texture_tint[3];
	real texture_fade[3];
	real_vector2d geometry_offset;
	real sin_theta;
	real cos_theta;
	short vertex_index;
	short map_index;
	short function_index;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	sin_theta = (real)sin(theta);
	texture_offset[0].x = overlay->map_offset[0].i;
	texture_offset[0].y = overlay->map_offset[0].j;
	texture_offset[1].x = overlay->map_offset[1].i;
	texture_offset[1].y = overlay->map_offset[1].j;
	texture_offset[2].x = overlay->map_offset[2].i;
	texture_offset[2].y = overlay->map_offset[2].j;
	texture_tint[0].red = 0.0f;
	texture_tint[0].green = 0.0f;
	texture_tint[0].blue = 0.0f;
	texture_tint[1].red = 0.0f;
	texture_tint[1].green = 0.0f;
	texture_tint[1].blue = 0.0f;
	texture_tint[2].red = 0.0f;
	texture_tint[2].green = 0.0f;
	texture_tint[2].blue = 0.0f;
	texture_fade[0] = 1.0f;
	texture_fade[1] = 1.0f;
	texture_fade[2] = 1.0f;
	geometry_offset.i = 0.0f;
	geometry_offset.j = 0.0f;
	cos_theta = (real)cos(theta);

	player = player_get(local_player_get_player_index(local_player_index));
	hud_draw_multitexture_overlay_get_current_weapon_definition(
		player,
		&weapon_state);

	for (vertex_index = 0; vertex_index < 4; vertex_index++)
	{
		real texture_x = ((vertex_index + 1) & 2) ? clip->x1 : clip->x0;
		real texture_y = vertex_index > 1 ? clip->y1 : clip->y0;
		real bound_x = ((vertex_index + 1) & 2) ? bounds->x1 : bounds->x0;
		real bound_y = vertex_index > 1 ? bounds->y1 : bounds->y0;

		vertices[vertex_index].position.x = (real)(point->x + fast_ftol(
			(bound_x*cos_theta-bound_y*sin_theta)*xy_scale->i));
		vertices[vertex_index].position.y = (real)(point->y + fast_ftol(
			(bound_y*cos_theta+bound_x*sin_theta)*xy_scale->j));
		vertices[vertex_index].texture_coordinates.x = texture_x;
		vertices[vertex_index].texture_coordinates.y = texture_y;
		vertices[vertex_index].color = color;
	}

	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_texture_scale[0].i = 1.0f;
	parameters.map_scale[0].j = 1.0f;
	parameters.map_scale[0].i = 1.0f;
	parameters.meter_parameters = NULL;
	parameters.point_sampled = hud_point_sampled(xy_scale);
	parameters.map[0] = bitmap_group_get_bitmap_from_sequence(
		overlay->map[0].index,
		0,
		0);
	parameters.map[1] = bitmap_group_get_bitmap_from_sequence(
		overlay->map[1].index,
		0,
		0);
	parameters.map[2] = bitmap_group_get_bitmap_from_sequence(
		overlay->map[2].index,
		0,
		0);

	for (map_index = 0; map_index < 3; map_index++)
	{
		if (parameters.map[map_index])
		{
			real scale_x = overlay->map_scale[map_index].i == 0.0f ?
				1.0f : 1.0f/overlay->map_scale[map_index].i;
			real scale_y = overlay->map_scale[map_index].j == 0.0f ?
				1.0f : 1.0f/overlay->map_scale[map_index].j;
			boolean non_power_of_two =
				((parameters.map[map_index]->width-1)&parameters.map[map_index]->width) != 0 ||
				((parameters.map[map_index]->height-1)&parameters.map[map_index]->height) != 0;

			if (non_power_of_two)
			{
				parameters.map_texture_scale[map_index].i =
					1.0f/(real)parameters.map[map_index]->width;
				parameters.map_texture_scale[map_index].j =
					1.0f/(real)parameters.map[map_index]->height;
			}
			else
			{
				parameters.map_texture_scale[map_index].i = 1.0f;
				parameters.map_texture_scale[map_index].j = 1.0f;
			}

			parameters.map_offset[map_index] = &texture_offset[map_index];
			if (mcc_cache_tags_loaded())
			{
				boolean mcc_linear = TEST_FLAG(parameters.map[map_index]->flags, 4); /* (_bitmap_linear_bit: xbox_texture_cache.c) */
				parameters.map_texture_scale[map_index].i = mcc_linear ? (real)parameters.map[map_index]->width : 1.0f;
				parameters.map_texture_scale[map_index].j = mcc_linear ? (real)parameters.map[map_index]->height : 1.0f;
			}
			parameters.map_scale[map_index].i = scale_x;
			parameters.map_scale[map_index].j = scale_y;
			parameters.map_wrapped[map_index] = (boolean)overlay->map_clamp[map_index];
		}

		if (map_index < 2)
		{
			short *out_modes[2] =
			{
				&parameters.map0_to_1_blend_function,
				&parameters.map1_to_2_blend_function
			};

			*out_modes[map_index] =
				hud_multitexture_blend_code(overlay->map_blending_function[map_index]);
		}
		else
		{
			parameters.framebuffer_blend_function =
				overlay->framebuffer_blend_function;
		}
	}

	for (function_index = 0;
		function_index < overlay->functions.count;
		function_index++)
	{
		static real theta;
		struct multitexture_overlay_hud_element_effector_definition *effector;
		real source_value = 0.0f;
		real dest_value;
		real_rgb_color dest_color;

		theta += 0.05f;
		effector = TAG_BLOCK_GET_ELEMENT(
			&overlay->functions,
			function_index,
			struct multitexture_overlay_hud_element_effector_definition);

		switch (effector->source)
		{
		case _hud_multitexture_overlay_effector_source_player_pitch:
			{
				long unit_index = local_player_get_player_index(local_player_index) == NONE ?
					NONE :
					player_get(local_player_get_player_index(local_player_index))->unit_index;
				real_vector3d direction;
				real_euler_angles2d angles;

				unit_get_aiming_vector(unit_index, &direction);
				euler_angles2d_from_vector3d(&angles, &direction);
				source_value = angles.pitch;
			}
			break;

		case _hud_multitexture_overlay_effector_source_player_pitch_tangent:
		case _hud_multitexture_overlay_effector_source_player_yaw:
			source_value = 0.0f;
			break;

		case _hud_multitexture_overlay_effector_source_weapon_ammo_loaded:
			source_value = (real)weapon_state.magazines[0].rounds_loaded;
			break;

		case _hud_multitexture_overlay_effector_source_weapon_ammo_total:
			source_value = (real)weapon_state.magazines[0].rounds_remaining;
			break;

		case _hud_multitexture_overlay_effector_source_weapon_heat:
			source_value = weapon_state.heat;
			break;

		case _hud_multitexture_overlay_effector_source_explicit:
			source_value = effector->in_bounds[0];
			break;

		case _hud_multitexture_overlay_effector_source_zoom_level:
			source_value = (real)player_control_get_zoom_level(local_player_index);
			break;
		}

		if (effector->in_bounds[1] == effector->in_bounds[0] ||
			effector->out_bounds[1] == effector->out_bounds[0])
		{
			dest_value = effector->out_bounds[0];
			dest_color = effector->tint_color_lower_bounds;
		}
		else
		{
			real fraction = PIN(
				(source_value-effector->in_bounds[0])/
					(effector->in_bounds[1]-effector->in_bounds[0]),
				0.0f,
				1.0f);

			scalars_interpolate(
				effector->out_bounds[0],
				effector->out_bounds[1],
				fraction,
				&dest_value);
			rgb_colors_interpolate(
				&dest_color,
				0,
				&effector->tint_color_lower_bounds,
				&effector->tint_color_upper_bounds,
				fraction);
		}

		switch (effector->destination)
		{
		case _hud_multitexture_overlay_effector_destination_geometry_offset:
			geometry_offset.i =
				effector->destination_type ==
					_hud_multitexture_overlay_effector_type_horizontal_offset ?
				dest_value : 0.0f;
			geometry_offset.j =
				effector->destination_type ==
					_hud_multitexture_overlay_effector_type_vertical_offset ?
				dest_value : 0.0f;
			parameters.offset = &geometry_offset;
			break;

		case _hud_multitexture_overlay_effector_destination_primary_map:
			if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_tint)
			{
				texture_tint[0] = dest_color;
				parameters.map_tint[0] = &texture_tint[0];
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_horizontal_offset)
			{
				parameters.map_offset[0]->x += dest_value;
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_vertical_offset)
			{
				parameters.map_offset[0]->y += dest_value;
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_alpha)
			{
				texture_fade[0] = dest_value;
				parameters.map_fade[0] = &texture_fade[0];
				match_assert(
					"c:\\halo\\SOURCE\\interface\\hud_draw.c",
					1287,
					dest_value>=0.0f && dest_value<=1.0f);
			}
			break;

		case _hud_multitexture_overlay_effector_destination_secondary_map:
			if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_tint)
			{
				texture_tint[1] = dest_color;
				parameters.map_tint[1] = &texture_tint[1];
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_horizontal_offset)
			{
				parameters.map_offset[1]->x += dest_value;
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_vertical_offset)
			{
				parameters.map_offset[1]->y += dest_value;
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_alpha)
			{
				texture_fade[1] = dest_value;
				parameters.map_fade[1] = &texture_fade[1];
				match_assert(
					"c:\\halo\\SOURCE\\interface\\hud_draw.c",
					1310,
					dest_value>=0.0f && dest_value<=1.0f);
			}
			break;

		case _hud_multitexture_overlay_effector_destination_tertiary_map:
			if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_tint)
			{
				texture_tint[2] = dest_color;
				parameters.map_tint[2] = &texture_tint[2];
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_horizontal_offset)
			{
				parameters.map_offset[2]->x += dest_value;
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_vertical_offset)
			{
				parameters.map_offset[2]->y += dest_value;
			}
			else if (effector->destination_type ==
				_hud_multitexture_overlay_effector_type_alpha)
			{
				texture_fade[2] = dest_value;
				parameters.map_fade[2] = &texture_fade[2];
				match_assert(
					"c:\\halo\\SOURCE\\interface\\hud_draw.c",
					1333,
					dest_value>=0.0f && dest_value<=1.0f);
			}
			break;
		}
	}

	/* port: an overlay without a first map has nothing to draw. The
	rasterizer asserts it has one; without it the quad took whatever texture
	and pixel shader the last screen quad left (CE+ Xbox's cex_overscan has
	such an empty overlay: #1460) */
#ifdef HALO_CUSTOM_EDITION
	if (parameters.map[0] && parameters.map[1] && parameters.map[2])
	{
		short pc_blending_function[2];
		boolean first_map_only = FALSE;

		if (hud_multitexture_overlay_gearbox_pair(overlay->map_blending_function, pc_blending_function, &first_map_only))
		{
			if (first_map_only)
			{
				parameters.map[1] = NULL;
				parameters.map[2] = NULL;
			}
			else
			{
				parameters.map0_to_1_blend_function = hud_multitexture_blend_code(pc_blending_function[0]);
				parameters.map1_to_2_blend_function = hud_multitexture_blend_code(pc_blending_function[1]);
			}
		}
	}
	/* port: a map on Chimera's list that relies on Halo PC not drawing its
	multitexture overlays draws none, as Chimera does
	(port/common/content/game/ce_gearbox_maps.c) */
	if (ce_gearbox_map_relies_on(_ce_look_block_multitexture_overlays))
		parameters.map[0] = NULL;
#endif
	if (parameters.map[0])
		rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 1372);

	return;
}

pixel32 real_alpha_intensity_to_pixel32(
	real alpha,
	real intensity)
{
	real_argb_color color;

	match_assert(
		"..\\bitmaps\\bitmaps_inlines.h",
		0x13F,
		alpha>=0.0f && alpha<=1.0f);
	match_assert(
		"..\\bitmaps\\bitmaps_inlines.h",
		0x140,
		intensity>=0.0f && intensity<=1.0f);

	color.alpha = alpha;
	color.red = intensity;
	color.green = intensity;
	color.blue = intensity;

	return real_argb_color_to_pixel32(&color);
}

void hud_calculate_point(
	short local_player_index,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct hud_placement_definition const *placement,
	struct bitmap_data const *bitmap_data,
	boolean in_multiplayer,
	real override_scale,
	point2d *result)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	real_point2d point;
	real scale;
	short corner;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	if (in_multiplayer && override_scale != 0.0f)
	{
		scale = override_scale;
	}
	else
	{
		scale = hud_globals_get_scale(in_multiplayer);
	}

	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud_draw.c",
		125,
		render.local_player_index==local_player_index);
	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud_draw.c",
		126,
		absolute_placement);
	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud_draw.c",
		127,
		placement);

	/* port: MCC edge-center anchors use the current player's viewport. */
	if (mcc_hud_anchor_point(absolute_placement->corner, placement, bitmap_data,
		scale, &render.camera.window_bounds, &render.camera.viewport_bounds, result))
		return;

	corner = absolute_placement->corner;
	if (corner < _hud_anchor_center)
	{
		/* port: the corners in display.hud_safe_zone's frame ("xbox": the
		Xbox's window) */
		rectangle2d safe_bounds;

		hud_safe_zone_bounds(&safe_bounds);
		point.x = placement->offset.x *
			(TEST_FLAG(corner, _hud_anchor_right_bit) ? -1 : 1) * scale +
			safe_bounds.v[
				((corner & FLAG(_hud_anchor_right_bit)) << 1) |
					FLAG(_hud_anchor_right_bit)] -
			render.camera.viewport_bounds.x0;
		point.y = placement->offset.y *
			(TEST_FLAG(corner, _hud_anchor_bottom_bit) ? -1 : 1) * scale +
			safe_bounds.v[corner & FLAG(_hud_anchor_bottom_bit)] -
			render.camera.viewport_bounds.y0;
	}
	else
	{
		point2d window_center;

		window_center.x = (short)(
			(render.camera.window_bounds.x1 + render.camera.window_bounds.x0) / 2);
		window_center.y = (short)(
			(render.camera.window_bounds.y1 + render.camera.window_bounds.y0) / 2);

		point.x = window_center.x - render.camera.viewport_bounds.x0 +
			placement->offset.x * scale;
		point.y = window_center.y - render.camera.viewport_bounds.y0 +
			placement->offset.y * scale;
	}

	if (bitmap_data)
	{
		switch (corner)
		{
		case _hud_anchor_top_left:
			point.x += bitmap_data->registration_point.x * scale;
			point.y += bitmap_data->registration_point.y * scale;
			break;

		case _hud_anchor_top_right:
			point.x += (bitmap_data->registration_point.x - bitmap_data->width) * scale;
			point.y += bitmap_data->registration_point.y * scale;
			break;

		case _hud_anchor_bottom_left:
			point.x += bitmap_data->registration_point.x * scale;
			point.y += (bitmap_data->registration_point.y - bitmap_data->height) * scale;
			break;

		case _hud_anchor_bottom_right:
			point.x += (bitmap_data->registration_point.x - bitmap_data->width) * scale;
			point.y += (bitmap_data->registration_point.y - bitmap_data->height) * scale;
			break;

		case _hud_anchor_center:
			point.x += (bitmap_data->registration_point.x + bitmap_data->width / 2) * scale;
			point.y += (bitmap_data->registration_point.y + bitmap_data->width / 2) * scale;
			break;

		default:
			match_assert(
				"c:\\halo\\SOURCE\\interface\\hud_draw.c",
				174,
				!"unreachable");
			break;
		}
	}

	result->x = (short)fast_ftol(point.x);
	result->y = (short)fast_ftol(point.y);

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 181);

	return;
}

long get_flash_duration(
	struct hud_color_definition const *hud_color)
{
	return fast_ftol(hud_color->flash_period * 30.0f);
}

pixel32 get_flash_color(
	struct hud_color_definition const *hud_color,
	long reference_value)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	real_argb_color result;
	real_argb_color base_color;
	real_argb_color flash_color;
	real flash_phase;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	/* port: the phase of the frame, not the tick
	(port/linux/game/render_interpolation.c) */
	flash_phase = (real)fmod(
		render_interpolation_ticks_since(game_time_get(), reference_value) * (1.0f / TICKS_PER_SECOND),
		hud_color->flash_period);
	pixel32_to_real_argb_color(hud_color->color, &base_color);
	pixel32_to_real_argb_color(hud_color->flash_color, &flash_color);

	if (flash_phase < hud_color->number_of_flashes *
		(hud_color->flash_delay + hud_color->flash_length))
	{
		flash_phase = (real)fmod(
			flash_phase,
			hud_color->flash_delay + hud_color->flash_length);

		if (!reference_value)
		{
			if (TEST_FLAG(
				hud_color->flash_flags,
				_hud_flash_reverse_colors_bit))
			{
				result = base_color;
			}
			else
			{
				result = flash_color;
			}
		}
		else if (flash_phase < hud_color->flash_length)
		{
			/* the color is blended as a vector of its first three components
			 * followed by a scalar for the fourth (n[3]) */
			real fraction = square_root(
				PIN(
					(real)(1.0 -
						(cos(flash_phase / hud_color->flash_length * 6.283f) + 1.0) * 0.5),
					0.0f,
					1.0f));

			if (TEST_FLAG(
				hud_color->flash_flags,
				_hud_flash_reverse_colors_bit))
			{
				vectors_interpolate(
					(real_vector3d const *)&flash_color,
					(real_vector3d const *)&base_color,
					fraction,
					(real_vector3d *)&result);
				scalars_interpolate(
					flash_color.n[3],
					base_color.n[3],
					fraction,
					&result.n[3]);
			}
			else
			{
				vectors_interpolate(
					(real_vector3d const *)&base_color,
					(real_vector3d const *)&flash_color,
					fraction,
					(real_vector3d *)&result);
				scalars_interpolate(
					base_color.n[3],
					flash_color.n[3],
					fraction,
					&result.n[3]);
			}
		}
		else
		{
			if (TEST_FLAG(
				hud_color->flash_flags,
				_hud_flash_reverse_colors_bit))
			{
				result = flash_color;
			}
			else
			{
				result = base_color;
			}
		}
	}
	else
	{
		result = base_color;
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 311);

	return real_argb_color_to_pixel32(&result);
}

void hud_draw_weapon_overlays(
	short local_player_index,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct weapon_hud_overlay_definition const *overlays,
	long type_flags,
	long reference_time,
	short draw_flags,
	boolean in_multiplayer)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	long item_index;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	for (item_index = 0; item_index < overlays->items.count; item_index++)
	{
		struct weapon_hud_overlay_item const *item = TAG_BLOCK_GET_ELEMENT(
			&overlays->items,
			item_index,
			struct weapon_hud_overlay_item);

		if (!TEST_FLAG(item->flags, _hud_overlay_runtime_invalid_bit) &&
			(item->type & type_flags))
		{
			struct bitmap_group_sequence *sequence = NULL;
			pixel32 color;
			short frame_index;

			/* port: the item's sequence is the map's. Only one the bitmap has
			is looked at, and a sequence with no sprites stays on frame 0
			(it was a divide by zero). The bad sequence itself isn't drawn
			(hud_retrieve_bitmap_and_bounding_rect). */
			if (overlays->bitmap.index!=NONE)
			{
				struct bitmap_group *group = bitmap_group_get(overlays->bitmap.index);

				if (item->sequence_index>=0 && item->sequence_index<group->sequences.count)
				{
					sequence = TAG_BLOCK_GET_ELEMENT(
						&group->sequences,
						item->sequence_index,
						struct bitmap_group_sequence);
				}
				else if (!hud_bad_bitmap_reported)
				{
					hud_bad_bitmap_reported = TRUE;
					error(_error_silent, "hud overlay bitmap 0x%08lX has no sequence #%d (not drawn)",
						(unsigned long)overlays->bitmap.index, item->sequence_index);
				}
			}

			if (TEST_FLAG(item->flags, _hud_overlay_flashes_bit) &&
				TEST_FLAG(draw_flags, _hud_draw_flashing_bit))
			{
				color = get_flash_color(&item->colors, reference_time);
			}
			else
			{
				color = item->colors.color;
			}

			if (TEST_FLAG(item->flags, _hud_overlay_flashes_bit) &&
				TEST_FLAG(draw_flags, _hud_draw_flashing_bit) &&
				item->frame_rate > 0 &&
				sequence && sequence->sprites.count > 0)
			{
				frame_index = (short)(((game_time_get() - reference_time) /
					item->frame_rate / TICKS_PER_SECOND) % sequence->sprites.count);
			}
			else
			{
				frame_index = 0;
			}

			{
				struct bitmap_data const *bitmap = NULL;
				real_rectangle2d const *clip = NULL;

				hud_retrieve_bitmap_and_bounding_rect(
					overlays->bitmap.index,
					item->sequence_index,
					frame_index,
					&bitmap,
					&clip);

				if (bitmap && _texture_cache_bitmap_get_hardware_format(
					(struct bitmap_data *)bitmap,
					FALSE,
					TRUE))
				{
					hud_draw_bitmap_with_meter(
						NULL,
						bitmap,
						absolute_placement,
						&item->placement,
						clip,
						1.0f,
						0.0f,
						color,
						in_multiplayer,
						FALSE,
						FALSE);
				}
			}
		}
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 748);

	return;
}

void hud_draw_bitmap(
	struct bitmap_data const *bitmap,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct hud_placement_definition const *placement,
	real_rectangle2d const *clip,
	real scale,
	real theta,
	pixel32 color,
	boolean in_multiplayer,
	boolean is_interface_bitmap,
	boolean is_crosshair_bitmap)
{
	hud_draw_bitmap_with_meter(
		NULL,
		bitmap,
		absolute_placement,
		placement,
		clip,
		scale,
		theta,
		color,
		in_multiplayer,
		is_interface_bitmap,
		is_crosshair_bitmap);

	return;
}

#ifdef HALO_PORT_WIDE_INTERFACE
/* port: a screen wider than 640 widens the HUD's window, which the HUD's
elements keep to by their corners (the ammo counter to the left edge). The
zoomed view's elements (the sniper rifle's angle ticks and range numbers)
are placed by a corner too, but where they meet the scope, which is at the
middle: drawn in a 640 wide window at the middle of the wide one, they meet
it again. An element is the zoomed view's when its overlays follow the zoom
level, or a number is shown only when zoomed. */
boolean hud_multitexture_overlays_follow_zoom(
	struct tag_block const *multitexture_overlays)
{
	long overlay_index;

	for (overlay_index = 0; overlay_index < multitexture_overlays->count; overlay_index++)
	{
		struct multitexture_overlay_hud_element_definition const *overlay = TAG_BLOCK_GET_ELEMENT(
			multitexture_overlays,
			overlay_index,
			struct multitexture_overlay_hud_element_definition);
		long effector_index;

		for (effector_index = 0; effector_index < overlay->functions.count; effector_index++)
		{
			struct multitexture_overlay_hud_element_effector_definition const *effector = TAG_BLOCK_GET_ELEMENT(
				&overlay->functions,
				effector_index,
				struct multitexture_overlay_hud_element_effector_definition);

			if (effector->source == _hud_multitexture_overlay_effector_source_zoom_level)
				return TRUE;
		}
	}
	return FALSE;
}

boolean hud_number_shows_only_when_zoomed(
	struct number_hud_element_definition const *number)
{
	return TEST_FLAG(number->number_flags, _hud_number_show_only_when_zoomed_bit);
}

/* the window as it would be 640 wide, at the middle of the wide one (each
split screen window its share) */
void hud_zoomed_layout_begin(
	rectangle2d *saved_window_bounds)
{
	long width = render.camera.window_bounds.x1 - render.camera.window_bounds.x0;
	short inset = (short)((width - width * 640 / halo_screen_width()) / 2);

	*saved_window_bounds = render.camera.window_bounds;
	render.camera.window_bounds.x0 += inset;
	render.camera.window_bounds.x1 -= inset;
}

void hud_zoomed_layout_end(
	rectangle2d const *saved_window_bounds)
{
	render.camera.window_bounds = *saved_window_bounds;
}

#endif

/* port: display.hud_safe_zone, how far the HUD sits from the screen's edges.
The Xbox lays a view's HUD out in its window: the title-safe frame of the
640x480 screen (48 columns and 36 lines in from each edge, 7.5%:
_rasterizer_initialize), split for split screen with only 4 pixels between
a view's window and the line between views (compute_window_bounds). So in
split screen a view's window sits off its view's middle, far in from the
screen's edges and close to the other views', as on the Xbox (retail:
compute_window_bounds at 0x000bba00, the frame set at 0x0007fadc). "xbox"
keeps that (the consoles' default: televisions overscan); "pc" puts the HUD
8 in from each view's edges, as Halo PC does; "auto" (the desktop's and
Android's default: port_config.c's DEFAULT_HUD_SAFE_ZONE) is the Xbox's
alone and Halo PC's in split screen; two numbers ("24 18") set the columns
and the lines, 8 to 48 and 8 to 36. The range and the two-number form follow
Chimera's chimera_safe_zones, by SnowyMouse (GPL-3.0), thanks!

With other than the Xbox's margins, each split screen view's window is also
put in the middle of its view (compute_window_bounds, at its end:
hud_safe_zone_centers_windows), so its crosshair, its aim (the view's
projection is built about the window's middle), its first-person weapon and
the HUD's middle pieces are in the view's middle, and every view looks the
same. Only drawing changes: nothing here is sent or simulated. */
enum
{
	HUD_SAFE_ZONE_XBOX_COLUMNS = 48,
	HUD_SAFE_ZONE_XBOX_LINES = 36,
	HUD_SAFE_ZONE_PC_MARGIN = 8,
	HUD_SAFE_ZONE_SCREEN_COLUMNS = 640,
	HUD_SAFE_ZONE_SCREEN_LINES = 480,
};

enum
{
	_hud_safe_zone_xbox = 0,
	_hud_safe_zone_pc,
	_hud_safe_zone_auto,
	_hud_safe_zone_custom,
};

int config_text(const char *name, char *text, size_t size);
unsigned long config_changes(void);
short main_get_window_count(void);
void platform_log(char const *format, ...);

static void hud_safe_zone_margins(
	short *columns,
	short *lines)
{
	static unsigned long read_at = (unsigned long)-1;
	static short mode = _hud_safe_zone_xbox;
	static short custom_columns = HUD_SAFE_ZONE_XBOX_COLUMNS;
	static short custom_lines = HUD_SAFE_ZONE_XBOX_LINES;
	/* (the value last said in the log, so a wrong one is said once) */
	static char said[32];

	if (read_at != config_changes())
	{
		char text[32];
		int h;
		int v;

		read_at = config_changes();
		mode = _hud_safe_zone_xbox;
		if (config_text("display.hud_safe_zone", text, sizeof(text)))
		{
			boolean say = strcmp(text, said) != 0;

			if (!strcmp(text, "pc"))
				mode = _hud_safe_zone_pc;
			else if (!strcmp(text, "auto"))
				mode = _hud_safe_zone_auto;
			else if (sscanf(text, "%d%*[ ,]%d", &h, &v) == 2)
			{
				mode = _hud_safe_zone_custom;
				custom_columns = (short)PIN(h, HUD_SAFE_ZONE_PC_MARGIN, HUD_SAFE_ZONE_XBOX_COLUMNS);
				custom_lines = (short)PIN(v, HUD_SAFE_ZONE_PC_MARGIN, HUD_SAFE_ZONE_XBOX_LINES);
				if (say && (custom_columns != h || custom_lines != v))
					platform_log("settings: display.hud_safe_zone = \"%s\" is out of 8 to 48 and 8 to 36; using \"%d %d\"",
						text, custom_columns, custom_lines);
			}
			else if (say && text[0] && strcmp(text, "xbox"))
				platform_log("settings: display.hud_safe_zone = \"%s\" is not \"xbox\", \"pc\", \"auto\" or two numbers; "
					"using \"xbox\"", text);
			snprintf(said, sizeof(said), "%s", text);
		}
	}

	if (mode == _hud_safe_zone_pc ||
		(mode == _hud_safe_zone_auto && main_get_window_count() > 1))
	{
		*columns = HUD_SAFE_ZONE_PC_MARGIN;
		*lines = HUD_SAFE_ZONE_PC_MARGIN;
	}
	else if (mode == _hud_safe_zone_custom)
	{
		*columns = custom_columns;
		*lines = custom_lines;
	}
	else
	{
		*columns = HUD_SAFE_ZONE_XBOX_COLUMNS;
		*lines = HUD_SAFE_ZONE_XBOX_LINES;
	}
}

boolean hud_safe_zone_centers_windows(
	void)
{
	short columns;
	short lines;

	hud_safe_zone_margins(&columns, &lines);
	return columns != HUD_SAFE_ZONE_XBOX_COLUMNS || lines != HUD_SAFE_ZONE_XBOX_LINES;
}

void hud_safe_zone_bounds(
	rectangle2d *bounds)
{
	rectangle2d const *screen = &rasterizer_globals.reserved04.screen_bounds;
	rectangle2d const *viewport = &render.camera.viewport_bounds;
	short columns;
	short lines;

	*bounds = render.camera.window_bounds;
	hud_safe_zone_margins(&columns, &lines);
	if (columns == HUD_SAFE_ZONE_XBOX_COLUMNS && lines == HUD_SAFE_ZONE_XBOX_LINES)
		return;

	/* (in the screen's units: a wider screen's frame is as much wider,
	_rasterizer_initialize; the same in from each of the view's edges, so
	each view's HUD sits in it as the others' do, its window in its middle:
	compute_window_bounds) */
	columns = (short)(columns * (screen->x1 - screen->x0) / HUD_SAFE_ZONE_SCREEN_COLUMNS);
	lines = (short)(lines * (screen->y1 - screen->y0) / HUD_SAFE_ZONE_SCREEN_LINES);
	bounds->x0 = (short)(viewport->x0 + columns);
	bounds->x1 = (short)(viewport->x1 - columns);
	bounds->y0 = (short)(viewport->y0 + lines);
	bounds->y1 = (short)(viewport->y1 - lines);
}

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
/* port: whether performance mode keeps the HUD's frames and backgrounds */
boolean console_performance_hud_frames(void);
#endif

void hud_draw_static_element(
	short local_player_index,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct static_hud_element_definition const *static_element,
	short draw_flags,
	long flash_reference_time)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	struct bitmap_group *bitmap_group;
	struct bitmap_data *bitmap;
	short overlay_index;

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	if (!console_performance_hud_frames())
	{
		return;
	}
#endif

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	bitmap_group = bitmap_group_get(
		verify_tag_reference(&static_element->interface_bitmap));
	bitmap = bitmap_group_get_bitmap_from_sequence(
		static_element->interface_bitmap.index,
		static_element->sequence_index,
		0);
	if (_texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE))
	{
		real_rectangle2d const *clip = get_sprite_clip_rect(
			verify_tag_reference(&static_element->interface_bitmap),
			static_element->sequence_index,
			0);
		pixel32 color;
		boolean is_interface_bitmap;

		if (TEST_FLAG(draw_flags, _hud_draw_disabled_bit))
			color = static_element->colors.disabled_color;
		else if (TEST_FLAG(draw_flags, _hud_draw_flashing_bit))
			color = get_flash_color(
				&static_element->colors,
				flash_reference_time);
		else
			color = static_element->colors.color;

		is_interface_bitmap =
			bitmap_group->type == _bitmap_group_type_interface_bitmaps;

		hud_draw_bitmap_with_meter(
			NULL,
			bitmap,
			absolute_placement,
			&static_element->placement,
			clip,
			1.0f,
			0.0f,
			color,
			TEST_FLAG(draw_flags, _hud_draw_in_multiplayer_bit),
			is_interface_bitmap,
			FALSE);

		for (overlay_index = 0;
			overlay_index < static_element->multitexture_overlays.count;
			overlay_index++)
		{
			struct multitexture_overlay_hud_element_definition const *overlay =
				TAG_BLOCK_GET_ELEMENT(
					&static_element->multitexture_overlays,
					overlay_index,
					struct multitexture_overlay_hud_element_definition);
			real_rectangle2d default_clip;
			real_vector2d xy_scale;
			point2d point;
			real_rectangle2d bounds;

			default_clip.x0 = 0.0f;
			default_clip.x1 = 1.0f;
			default_clip.y0 = 0.0f;
			default_clip.y1 = 1.0f;

			if (is_interface_bitmap)
			{
				default_clip.x1 = (real)bitmap->width;
				default_clip.y1 = (real)bitmap->height;
			}

			if (!clip)
				clip = &default_clip;

			xy_scale = static_element->placement.scale;

			hud_calculate_point(
				render.local_player_index,
				absolute_placement,
				&static_element->placement,
				NULL,
				TEST_FLAG(draw_flags, _hud_draw_in_multiplayer_bit) &&
					!TEST_FLAG(
						static_element->placement.multiplayer_scaling_flags,
						_hud_dont_scale_offset_bit),
				0.0f,
				&point);
			hud_calculate_bitmap_bounds(
				bitmap,
				absolute_placement->corner,
				clip,
				&bounds,
				is_interface_bitmap);
			hud_draw_multitexture_overlay(
				overlay,
				local_player_index,
				&point,
				clip,
				&bounds,
				&xy_scale,
				0.0f,
				color);
		}
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 685);

	return;
}

static void hud_draw_bitmap_internal(
	void *meter_parameters,
	struct bitmap_data const *bitmap,
	point2d const *point,
	real_rectangle2d const *clip,
	real_rectangle2d const *bounds,
	real_vector2d const *xy_scale,
	real theta,
	pixel32 color)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	real sin_theta;
	real cos_theta;
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	short vertex_index;
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_ANAMORPHIC_SCREEN)
	boolean mirrored_across = FALSE;
#endif

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	sin_theta = (real)sin(theta);
	cos_theta = (real)cos(theta);

	for (vertex_index = 0; vertex_index < 4; vertex_index++)
	{
		real texture_x = ((vertex_index + 1) & 2) ? clip->x1 : clip->x0;
		real texture_y = vertex_index > 1 ? clip->y1 : clip->y0;
		real bound_x = ((vertex_index + 1) & 2) ? bounds->x1 : bounds->x0;
		real bound_y = vertex_index > 1 ? bounds->y1 : bounds->y0;

		vertices[vertex_index].position.x = (real)(point->x + fast_ftol(
			(bound_x*cos_theta-bound_y*sin_theta)*xy_scale->i));
		vertices[vertex_index].position.y = (real)(point->y + fast_ftol(
			(bound_y*cos_theta+bound_x*sin_theta)*xy_scale->j));
		vertices[vertex_index].texture_coordinates.x = texture_x;
		vertices[vertex_index].texture_coordinates.y = texture_y;
		vertices[vertex_index].color = color;
	}

#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_ANAMORPHIC_SCREEN)
	/* port: on a screen wider than 4:3, a HUD bitmap that covers the
	window's whole 4:3 middle (a full-screen tint, vignette or scope mask)
	reaches the window's edges: its quad is widened and its texture carried
	on at the same rate, so the middle is drawn as before, and the bitmap,
	mirrored past its edges, fills the sides: a scope mask's black border
	stays black, a tint or vignette carries on without a seam or streaks.
	A Custom Edition map's only, as Halo PC's HUD is laid out for any screen;
	the Xbox's maps keep their 4:3 HUD. The mirroring is the whole texture's
	(its addressing): fine for a bitmap that covers the screen, the only kind
	widened */
	if (theta == 0.0f && CACHE_FILE_TAGS_ARE_CE())
	{
		/* (the viewport's: the window is the HUD's safe area within it) */
		real window_x0 = 0.0f;
		real window_x1 = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
		real window_y0 = 0.0f;
		real window_y1 = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
		real middle_width = (window_y1 - window_y0) * 4.0f / 3.0f;
		real x0 = vertices[0].position.x, x1 = vertices[1].position.x;
		real y0 = vertices[0].position.y, y1 = vertices[2].position.y;

		if (window_x1 - window_x0 > middle_width + 2.0f && x1 > x0 &&
			x1 - x0 >= middle_width - 2.0f && y0 <= window_y0 + 1.0f && y1 >= window_y1 - 1.0f &&
			x0 > window_x0 && x1 < window_x1)
		{
			real texels_per_unit = (vertices[1].texture_coordinates.x - vertices[0].texture_coordinates.x) / (x1 - x0);

			for (vertex_index = 0; vertex_index < 4; vertex_index++)
			{
				boolean left = vertices[vertex_index].position.x == x0;
				real edge = left ? window_x0 : window_x1;

				vertices[vertex_index].texture_coordinates.x += (edge - vertices[vertex_index].position.x) *
					texels_per_unit;
				vertices[vertex_index].position.x = edge;
			}
			mirrored_across = TRUE;
		}
	}
#endif
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_texture_scale[0].i = 1.0f;
	parameters.map_scale[0].j = 1.0f;
	parameters.map_scale[0].i = 1.0f;
	parameters.meter_parameters = meter_parameters;
	/* port: and an MCC map's own meter sheet, drawn larger than its texels
	(mcc_hud_meter_point_sampled) */
	parameters.point_sampled = meter_parameters &&
		(hud_point_sampled(xy_scale) || mcc_hud_meter_point_sampled(bitmap));
	parameters.framebuffer_blend_function =
		_shader_framebuffer_blend_function_alpha_multiply_add;
	parameters.map[0] = (struct bitmap_data *)bitmap;
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_ANAMORPHIC_SCREEN)
	if (mirrored_across)
		parameters.map_wrapped[0] = 2;
#endif

	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 985);

	return;
}

static void hud_draw_bitmap_with_meter(
	void *meter_parameters,
	struct bitmap_data const *bitmap,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct hud_placement_definition const *placement,
	real_rectangle2d const *clip,
	real scale,
	real theta,
	pixel32 color,
	boolean in_multiplayer,
	boolean is_interface_bitmap,
	boolean is_crosshair_bitmap)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	real_rectangle2d default_clip;
	real_vector2d xy_scale;
	point2d point;
	real_rectangle2d bounds;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	default_clip.x0 = 0.0f;
	default_clip.x1 = 1.0f;
	default_clip.y0 = 0.0f;
	default_clip.y1 = 1.0f;

	if (is_interface_bitmap)
	{
		default_clip.x1 = (real)bitmap->width;
		default_clip.y1 = (real)bitmap->height;
	}

	if (!clip)
	{
		clip = &default_clip;
	}

	xy_scale.i = placement->scale.i*scale;
	xy_scale.j = placement->scale.j*scale;

	hud_calculate_point(
		render.local_player_index,
		absolute_placement,
		placement,
		NULL,
		in_multiplayer && !TEST_FLAG(
			placement->multiplayer_scaling_flags,
			_hud_dont_scale_offset_bit),
		0.0f,
		&point);
	hud_calculate_bitmap_bounds(
		bitmap,
		absolute_placement->corner,
		clip,
		&bounds,
		is_interface_bitmap);
	hud_draw_bitmap_internal(
		meter_parameters,
		bitmap,
		&point,
		clip,
		&bounds,
		&xy_scale,
		theta,
		color);

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 814);

	return;
}

/* ---------- private code */

static real_rectangle2d const *get_sprite_clip_rect(
	long bitmap_group_index,
	short sequence_index,
	short frame_index)
{
	real_rectangle2d const *result = NULL;
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	if (bitmap_group_index!=NONE && sequence_index!=NONE && frame_index!=NONE)
	{
		struct bitmap_group *group = bitmap_group_get(bitmap_group_index);

		/* port: no sequence below the first, and no sprite from a negative
		sprite count or frame (all the map's) */
		if (sequence_index>=0 && sequence_index<group->sequences.count)
		{
			struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
				&group->sequences, sequence_index, struct bitmap_group_sequence);
			long sprite_count = sequence->sprites.count;

			if (sprite_count>0 && frame_index>=0)
			{
				struct bitmap_group_sprite *sprite = TAG_BLOCK_GET_ELEMENT(
					&sequence->sprites, frame_index%sprite_count, struct bitmap_group_sprite);

				result = &sprite->bounds;
			}
		}
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 100);

	return result;
}

static void hud_calculate_bitmap_bounds(
	struct bitmap_data const *bitmap,
	short placement_type,
	real_rectangle2d const *clip,
	real_rectangle2d *bounds,
	boolean is_interface_bitmap)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	real width;
	real height;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	width = (clip->x1-clip->x0)*(is_interface_bitmap ? 1 : bitmap->width);
	height = (clip->y1-clip->y0)*(is_interface_bitmap ? 1 : bitmap->height);

	/* port: MCC-only bounds for its additional HUD anchors. */
	if (mcc_hud_anchor_bounds(placement_type, width, height, bounds))
		return;

	switch (placement_type)
	{
	case _hud_anchor_top_left:
		bounds->x0 = 0.0f;
		bounds->x1 = width;
		bounds->y0 = 0.0f;
		bounds->y1 = height;
		break;

	case _hud_anchor_top_right:
		bounds->x0 = -width;
		bounds->x1 = 0.0f;
		bounds->y0 = 0.0f;
		bounds->y1 = height;
		break;

	case _hud_anchor_bottom_left:
		bounds->x0 = 0.0f;
		bounds->x1 = width;
		bounds->y0 = -height;
		bounds->y1 = 0.0f;
		break;

	case _hud_anchor_bottom_right:
		bounds->x0 = -width;
		bounds->x1 = 0.0f;
		bounds->y0 = -height;
		bounds->y1 = 0.0f;
		break;

	case _hud_anchor_center:
		bounds->x0 = width*-0.5f;
		bounds->x1 = width*0.5f;
		bounds->y0 = height*-0.5f;
		bounds->y1 = height*0.5f;
		break;

	default:
		match_assert("c:\\halo\\SOURCE\\interface\\hud_draw.c", 904, !"unreachable");
		break;
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 907);

	return;
}

void hud_draw_bitmap_direct(
	struct bitmap_data const *bitmap,
	short placement,
	point2d const *point,
	real_rectangle2d const *clip,
	real scale,
	real theta,
	pixel32 color,
	boolean is_interface_bitmap)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	real_rectangle2d default_clip;
	real_vector2d xy_scale;
	real_rectangle2d bounds;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	/* port: no bitmap (a HUD number's digit whose sprite is bad or missing,
	reported once by hud_retrieve_bitmap_and_bounding_rect) is not drawn: a
	release build carried on past the asserts and read it here */
	if (!bitmap)
		return;

	default_clip.x0 = 0.0f;
	default_clip.x1 = 1.0f;
	default_clip.y0 = 0.0f;
	default_clip.y1 = 1.0f;

	if (is_interface_bitmap)
	{
		default_clip.x1 = (real)bitmap->width;
		default_clip.y1 = (real)bitmap->height;
	}

	if (!clip)
	{
		clip = &default_clip;
	}

	xy_scale.i = scale;
	xy_scale.j = scale;

	hud_calculate_bitmap_bounds(
		bitmap,
		placement,
		clip,
		&bounds,
		is_interface_bitmap);
	hud_draw_bitmap_internal(
		NULL,
		bitmap,
		point,
		clip,
		&bounds,
		&xy_scale,
		theta,
		color);

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 856);

	return;
}

#ifdef HALO_CUSTOM_EDITION
/* port: a Custom Edition map's meter whose bitmap is in Halo PC's channels
(ce_hud_bitmap_is_meter: the shape in its color, the fill order in its
alpha) is drawn as Chimera (SnowyMouse, GPL-3) draws Halo PC's meters with
the Xbox's shader:
- its opacity doesn't darken its color: Halo PC's meters ignore it, and a
  meter made for them with an opacity of 1 drew black (Shipment's cracked
  glass; mcc_bitmaps.c does the same for MCC's Gearbox meters);
- its minimum alpha (MCC's and Chimera's field) says how much of the shape
  a pixel needs to be drawn whole, and less fades it into what's behind.
  Left at zero, as in nearly every map, it is 1, or 0.5 for a meter with a
  fade of half or more, Chimera's choice from the maps it was tried on.
The renderer reads the shape and fill order from where Halo PC keeps them
(rasterizer_xbox_dynavobgeom.c), so a static element drawing the same
bitmap, as many custom HUDs do for a meter's empty marks, keeps its own
colors. */
static void hud_meter_custom_edition(
	struct meter_hud_element_definition const *meter,
	struct bitmap_data const *bitmap,
	struct rasterizer_meter_parameters *parameters)
{
	extern boolean ce_hud_bitmap_is_meter(void const *bitmap);
	real minimum_alpha;

	if (!ce_hud_bitmap_is_meter(bitmap))
		return;
	parameters->tint_color = real_alpha_intensity_to_pixel32(PIN(meter->fade, 0.0f, 1.0f), 1.0f);
	if (meter->min_alpha > 0.0f)
		minimum_alpha = PIN(meter->min_alpha, 0.001f, 1.0f);
	else
		minimum_alpha = meter->fade < 0.5f ? 1.0f : 0.5f;
	parameters->port_minimum_alpha = (byte)MAX(1, fast_ftol_C(minimum_alpha * UNSIGNED_CHAR_MAX));
}
#endif

void hud_draw_meter(
	short local_player_index,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct meter_hud_element_definition const *meter,
	byte min_value,
	byte max_value,
	short draw_flags,
	real reference_time,
	real reference_value)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	struct bitmap_group *bitmap_group;
	struct bitmap_data *bitmap;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	bitmap_group = bitmap_group_get(
		verify_tag_reference(&meter->meter_bitmap));
	bitmap = bitmap_group_get_bitmap_from_sequence(
		meter->meter_bitmap.index,
		meter->sequence_index,
		0);
	if (_texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE))
	{
		real_rectangle2d const *clip = get_sprite_clip_rect(
			verify_tag_reference(&meter->meter_bitmap),
			meter->sequence_index,
			0);
		boolean is_interface_bitmap =
			bitmap_group->type == _bitmap_group_type_interface_bitmaps;
		short min_alpha = MAX(meter->minimum_value,
			PIN(fast_ftol_C(meter->alpha_multiplier*min_value + meter->alpha_bias), 0, UNSIGNED_CHAR_MAX));
		short max_alpha = MAX(meter->minimum_value,
			PIN(fast_ftol_C(meter->alpha_multiplier*max_value + meter->alpha_bias), 0, UNSIGNED_CHAR_MAX));
		struct rasterizer_meter_parameters meter_parameters;

		if (TEST_FLAG(draw_flags, _hud_draw_disabled_bit))
		{
			meter_parameters.gradient_min_color = 0;
			meter_parameters.flash_color = 0;
			meter_parameters.gradient_max_color = 0;
		}
		else if (!TEST_FLAG(meter->meter_flags, _hud_meter_switch_color_on_state_change_bit))
		{
			real fade = reference_time<0.0f ? 0.0f : PIN(1.0f-reference_time, 0.0f, 1.0f);
			real_rgb_color flash_color;

			pixel32_to_real_rgb_color(meter->flash_color, &flash_color);
			flash_color.red *= fade;
			flash_color.green *= fade;
			flash_color.blue *= fade;

			meter_parameters.gradient_min_color = (meter->min_color&0xFFFFFF) | (min_alpha<<24);
			meter_parameters.gradient_max_color = meter->max_color&0xFFFFFF;
			meter_parameters.flash_color = (real_rgb_color_to_pixel32(&flash_color)&0xFFFFFF) | (max_alpha<<24);
		}
		else if (TEST_FLAG(draw_flags, _hud_draw_flashing_bit))
		{
			if (TEST_FLAG(meter->meter_flags, _hud_meter_interpolates_between_min_max_bit))
			{
				real_rgb_color min_color;
				real_rgb_color max_color;
				real_rgb_color color;
				real interpolation_value;

				pixel32_to_real_rgb_color(meter->min_color, &min_color);
				pixel32_to_real_rgb_color(meter->max_color, &max_color);
				if (TEST_FLAG(meter->meter_flags, _hud_meter_invert_interpolation_value_bit))
					interpolation_value = 1.0f-reference_value;
				else
					interpolation_value = reference_value;
				rgb_colors_interpolate(&color, 0, &min_color, &max_color, interpolation_value);

				meter_parameters.gradient_min_color = real_rgb_color_to_pixel32(&color) | (min_alpha<<24);
				meter_parameters.gradient_max_color = real_rgb_color_to_pixel32(&color);
				meter_parameters.flash_color = min_alpha<<24;
			}
			else
			{
				meter_parameters.gradient_min_color = (meter->max_color&0xFFFFFF) | (min_alpha<<24);
				meter_parameters.flash_color = min_alpha<<24;
				meter_parameters.gradient_max_color = meter->max_color&0xFFFFFF;
			}
		}
		else
		{
			meter_parameters.gradient_min_color = (min_alpha<<24) | (meter->min_color&0xFFFFFF);
			meter_parameters.flash_color = min_alpha<<24;
			meter_parameters.gradient_max_color = meter->min_color&0xFFFFFF;
		}

		meter_parameters.background_color =
			((UNSIGNED_CHAR_MAX - (meter->empty_color>>24))<<24) | (meter->empty_color&0xFFFFFF);
		/* port: the meter's fade and opacity taken within [0, 1], as the
		tool keeps them: a Halo PC map's may be past them (Chronopolis's
		weapon meters), which asserted */
		meter_parameters.tint_color = real_alpha_intensity_to_pixel32(
			PIN(meter->fade, 0.0f, 1.0f),
			PIN(1.0f-meter->opacity, 0.0f, 1.0f));
		meter_parameters.gradient = 1.0f;
		meter_parameters.flash_color_is_negative = FALSE;
		meter_parameters.tint_mode_2 = TRUE;
		meter_parameters.port_minimum_alpha = 0;
		meter_parameters.pad13 = 0;
#ifdef HALO_CUSTOM_EDITION
		hud_meter_custom_edition(meter, bitmap, &meter_parameters);
#endif

		hud_draw_bitmap_with_meter(
			&meter_parameters,
			bitmap,
			absolute_placement,
			&meter->placement,
			clip,
			1.0f,
			0.0f,
			0xFFFFFFFF,
			TEST_FLAG(draw_flags, _hud_draw_in_multiplayer_bit),
			is_interface_bitmap,
			FALSE);
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 428);

	return;
}

#ifdef HALO_CUSTOM_EDITION
#include "opensauce.h"

/* port: an OpenSauce map's weapon HUDs (SPV3's) draw a digit from a sprite
of another bitmap than the number bitmap's first: it is drawn from that one,
as Halo PC's engine draws it, and said once, on an OpenSauce map only */
static boolean hud_digits_elsewhere_allowed(
	struct bitmap_data const *source_bitmap,
	struct bitmap_data const *number_bitmap)
{
	static boolean logged = FALSE;

	/* (not a digit with no bitmap at all, a bad sprite's: it would be drawn
	from none) */
	if (!number_bitmap || source_bitmap == number_bitmap || !opensauce_map_active())
		return FALSE;
	if (!logged)
	{
		logged = TRUE;
		error(_error_silent, "OpenSauce map: a HUD number's digits are sprites of another bitmap than its first: "
			"drawn from theirs");
	}
	return TRUE;
}

/* port: a HUD number's width (characters of it) and its digits' height,
before the HUD's scale, in its placement offset's units: for an OpenSauce
map's waypoint labels (hud_nav_points.c). FALSE without the HUD's digits */
boolean hud_numbers_unscaled_size(
	short characters,
	real *width,
	real *height)
{
	long hud_number_index = interface_get_tag_index(_interface_hud_digits);
	struct hud_number_definition const *hud_number;
	struct bitmap_data const *bitmap = NULL;
	real_rectangle2d const *clip = NULL;

	if (hud_number_index == NONE)
		return FALSE;
	hud_number = hud_number_definition_get(hud_number_index);
	hud_retrieve_bitmap_and_bounding_rect(hud_number->number_bitmap.index, 0, 0, &bitmap, &clip);
	if (!bitmap)
		return FALSE;
	*width = (real)characters*hud_number->screen_width;
	*height = (clip ? clip->y1 - clip->y0 : 1.0f)*bitmap->height*hud_bitmap_group_scale(hud_number->number_bitmap.index);
	return TRUE;
}
#else
#define hud_digits_elsewhere_allowed(source_bitmap, number_bitmap) FALSE
#endif

void hud_draw_numbers(
	short local_player_index,
	struct hud_absolute_placement_definition const *absolute_placement,
	struct number_hud_element_definition const *numbers,
	short value,
	short decimal_value,
	short draw_flags,
	long flash_reference_time,
	real override_scale)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	long hud_number_index;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	hud_number_index = interface_get_tag_index(_interface_hud_digits);
	if (hud_number_index != NONE)
	{
		struct hud_number_definition const *hud_number =
			hud_number_definition_get(hud_number_index);
		/* port: a map's HUD number may name no bitmap, or one with no
		bitmap for its first digit: nothing is drawn (the texture cache read
		the missing bitmap and crashed) */
		struct bitmap_group const *bitmap_group = hud_number->number_bitmap.index != NONE ?
			bitmap_group_get(hud_number->number_bitmap.index) : NULL;
		struct bitmap_data *source_bitmap = bitmap_group_get_bitmap_from_sequence(
			hud_number->number_bitmap.index,
			0,
			0);
		boolean kilometers = value > 999;
		/* port: the digits are sprites of one bitmap, as the Xbox's are, or
		a Halo PC map's may give each its own bitmap (a sequence of bitmaps
		without sprites: [h3]_sandtrap's), each drawn from its own as before */
		boolean digits_on_one_bitmap = !bitmap_group || bitmap_group->sequences.count <= 0 ||
			TAG_BLOCK_GET_ELEMENT(&bitmap_group->sequences, 0, struct bitmap_group_sequence)->sprites.count > 0;

		if (source_bitmap && _texture_cache_bitmap_get_hardware_format(source_bitmap, FALSE, TRUE))
		{
			boolean negative = value < 0;
			real digit_count = (real)(numbers->digits +
				(numbers->fractional_digits && decimal_value != NONE ?
					MIN(numbers->fractional_digits, 4) + 1 : 0));
			real decimal_point_width = (real)(numbers->fractional_digits ?
				hud_number->decimal_point_width : 0);
			real scale;
#ifdef HALO_CUSTOM_EDITION
			real digit_scale;
#else
#define digit_scale scale
#endif
			point2d origin;
			point2d cursor;
			short digit_index;

			if (override_scale > 0.0f)
			{
				scale = override_scale;
			}
			else
			{
				scale = hud_globals_get_scale(
					TEST_FLAG(draw_flags, _hud_draw_in_multiplayer_bit));
			}
			/* port: (not on a map made for the older number scale, whose
			digits' bitmap and widths are halved as it loads: ce_hud.c) */
			if (TEST_FLAG(numbers->placement.multiplayer_scaling_flags, _hud_port_high_resolution_scale_bit)
#ifdef HALO_CUSTOM_EDITION
				&& !ce_gearbox_map_relies_on(_ce_look_hud_number_scale)
#endif
				)
			{
				scale *= 0.5f;
			}
#ifdef HALO_CUSTOM_EDITION
			/* port: the digits' bitmap drawn at its HUD scale, their spacing
			(the HUD number's widths, in pixels of the screen) at the HUD's */
			digit_scale = scale*hud_bitmap_group_scale(hud_number->number_bitmap.index);
#endif

			if (mcc_cache_tags_loaded())
				digit_scale *= mcc_hud_canvas_scale();

			if (TEST_FLAG(numbers->number_flags, _hud_number_show_trailing_m_bit))
			{
				digit_count += 1.0f;
				if (kilometers)
				{
					decimal_value = value*10;
					value /= 1000;
				}
			}
			value = abs(value);

			hud_calculate_point(
				local_player_index,
				absolute_placement,
				&numbers->placement,
				NULL,
				TEST_FLAG(draw_flags, _hud_draw_in_multiplayer_bit),
				0.0f,
				&origin);

			/* port: MCC edge-center number alignment; native anchors keep their cases. */
			if (!mcc_hud_anchor_number(absolute_placement->corner,
				((digit_count-1.0f)*hud_number->screen_width+decimal_point_width)*scale,
				origin.x, &cursor.x))
			switch (absolute_placement->corner)
			{
			case _hud_anchor_top_left:
			case _hud_anchor_bottom_left:
				cursor.x = (short)(((digit_count-2.0f)*hud_number->screen_width +
					decimal_point_width)*scale + origin.x);
				break;

			case _hud_anchor_center:
				cursor.x = (short)(((digit_count-1.0f)*hud_number->screen_width +
					decimal_point_width)*scale*0.5f + origin.x);
				break;

			default:
				match_assert(
					"c:\\halo\\SOURCE\\interface\\hud_draw.c",
					493,
					!"unreachable");
			case _hud_anchor_top_right:
			case _hud_anchor_bottom_right:
				cursor.x = origin.x;
				break;
			}

			if (source_bitmap)
			{
				pixel32 color;

				if (TEST_FLAG(draw_flags, _hud_draw_disabled_bit))
					color = numbers->colors.disabled_color;
				else if (TEST_FLAG(draw_flags, _hud_draw_flashing_bit))
					color = get_flash_color(&numbers->colors, flash_reference_time);
				else
					color = numbers->colors.color;

				if (TEST_FLAG(numbers->number_flags, _hud_number_show_trailing_m_bit))
				{
					struct bitmap_data const *number_bitmap;
					real_rectangle2d const *clip;
					point2d point;

					point.x = cursor.x;
					point.y = origin.y;
					number_bitmap = NULL;
					clip = NULL;
					hud_retrieve_bitmap_and_bounding_rect(
						hud_number->number_bitmap.index,
						0,
						kilometers ? _hud_number_kilometers_index : _hud_number_meters_index,
						&number_bitmap,
						&clip);
					match_assert(
						"c:\\halo\\SOURCE\\interface\\hud_draw.c",
						515,
						!number_bitmap || !digits_on_one_bitmap || source_bitmap==number_bitmap ||
						hud_digits_elsewhere_allowed(source_bitmap, number_bitmap));
					hud_draw_bitmap_direct(
						number_bitmap,
						absolute_placement->corner,
						&point,
						clip,
						digit_scale,
						0.0f,
						color,
						bitmap_group->type == _bitmap_group_type_interface_bitmaps);
					cursor.x = (short)(cursor.x - hud_number->screen_width*scale);
				}

				if (numbers->fractional_digits && decimal_value >= 0)
				{
					short fractional_digits = MIN(numbers->fractional_digits, 4);

					for (digit_index = fractional_digits; digit_index < 4; digit_index++)
					{
						decimal_value /= 10;
					}

					for (digit_index = 0; digit_index < fractional_digits; digit_index++)
					{
						struct bitmap_data const *number_bitmap;
						real_rectangle2d const *clip;
						point2d point;

						point.x = cursor.x;
						point.y = origin.y;
						number_bitmap = NULL;
						clip = NULL;
						hud_retrieve_bitmap_and_bounding_rect(
							hud_number->number_bitmap.index,
							0,
							decimal_value % 10,
							&number_bitmap,
							&clip);
						match_assert(
							"c:\\halo\\SOURCE\\interface\\hud_draw.c",
							539,
							!number_bitmap || !digits_on_one_bitmap || source_bitmap==number_bitmap ||
							hud_digits_elsewhere_allowed(source_bitmap, number_bitmap));
						hud_draw_bitmap_direct(
							number_bitmap,
							absolute_placement->corner,
							&point,
							clip,
							digit_scale,
							0.0f,
							color,
							bitmap_group->type == _bitmap_group_type_interface_bitmaps);
						cursor.x = (short)(cursor.x - hud_number->screen_width*scale);
						decimal_value /= 10;
					}

					cursor.x = (short)(cursor.x + hud_number->screen_width*scale);
					cursor.x = (short)(cursor.x - hud_number->decimal_point_width*scale);

					{
						struct bitmap_data const *number_bitmap;
						real_rectangle2d const *clip;
						point2d point;

						point.x = cursor.x;
						point.y = origin.y;
						number_bitmap = NULL;
						clip = NULL;
						hud_retrieve_bitmap_and_bounding_rect(
							hud_number->number_bitmap.index,
							0,
							_hud_number_decimal_index,
							&number_bitmap,
							&clip);
						match_assert(
							"c:\\halo\\SOURCE\\interface\\hud_draw.c",
							556,
							!number_bitmap || !digits_on_one_bitmap || source_bitmap==number_bitmap ||
							hud_digits_elsewhere_allowed(source_bitmap, number_bitmap));
						hud_draw_bitmap_direct(
							number_bitmap,
							absolute_placement->corner,
							&point,
							clip,
							digit_scale,
							0.0f,
							color,
							bitmap_group->type == _bitmap_group_type_interface_bitmaps);
						cursor.x = (short)(cursor.x - hud_number->screen_width*scale);
					}
				}

				for (digit_index = 0; digit_index < numbers->digits; digit_index++)
				{
					short digit = value % 10;
					struct bitmap_data const *number_bitmap;
					real_rectangle2d const *clip;
					point2d point;

					if (!value && !TEST_FLAG(numbers->number_flags, _hud_number_show_all_leading_zeros_bit))
						break;

					point.x = cursor.x;
					point.y = origin.y;
					number_bitmap = NULL;
					clip = NULL;
					hud_retrieve_bitmap_and_bounding_rect(
						hud_number->number_bitmap.index,
						0,
						digit,
						&number_bitmap,
						&clip);
					match_assert(
						"c:\\halo\\SOURCE\\interface\\hud_draw.c",
						575,
						!number_bitmap || !digits_on_one_bitmap || source_bitmap==number_bitmap ||
						hud_digits_elsewhere_allowed(source_bitmap, number_bitmap));
					hud_draw_bitmap_direct(
						number_bitmap,
						absolute_placement->corner,
						&point,
						clip,
						digit_scale,
						0.0f,
						color,
						bitmap_group->type == _bitmap_group_type_interface_bitmaps);
					cursor.x = (short)(cursor.x - hud_number->screen_width*scale);
					value /= 10;
				}

				if (negative)
				{
					struct bitmap_data const *number_bitmap;
					real_rectangle2d const *clip;
					point2d point;

					point.x = cursor.x;
					point.y = origin.y;
					number_bitmap = NULL;
					clip = NULL;
					hud_retrieve_bitmap_and_bounding_rect(
						hud_number->number_bitmap.index,
						0,
						_hud_number_negative_sign_index,
						&number_bitmap,
						&clip);
					match_assert(
						"c:\\halo\\SOURCE\\interface\\hud_draw.c",
						595,
						!number_bitmap || !digits_on_one_bitmap || source_bitmap==number_bitmap ||
						hud_digits_elsewhere_allowed(source_bitmap, number_bitmap));
					hud_draw_bitmap_direct(
						number_bitmap,
						absolute_placement->corner,
						&point,
						clip,
						digit_scale,
						0.0f,
						color,
						bitmap_group->type == _bitmap_group_type_interface_bitmaps);
				}
			}
#ifndef HALO_CUSTOM_EDITION
#undef digit_scale
#endif
		}
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_draw.c", 602);

	return;
}
