/*
STUBBS_LOOKS.C

Stubbs mode's looks (stubbs_looks.h): what its maps' tags need, beyond their
layouts (stubbs_mode.c), to be drawn as the retail game drew them. Layouts
from Sigmmma's reclaimer (GPL-3.0, stubbs/defs) and the maps' own data.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "stubbs_mode.h"
#include "stubbs_looks.h"
#include "objects/objects.h"

#include <string.h>
#include "../../../../linux/game/content_bytes.h"
#include "math/real_math.h"
#include "render/render_cameras.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "opensauce_shader_extensions.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_group_lookup.h"
#include "cache/texture_cache.h"
#include "game/players.h"
#include "rasterizer/rasterizer_console_vars.h"

#ifndef HALO_CONSOLE_NO_STUBBS

enum
{
	TAG_INSTANCE_SIZE = 0x20,
	TAG_INSTANCE_GROUP_OFFSET = 0x00,
	TAG_INSTANCE_INDEX_OFFSET = 0x0C,
	TAG_INSTANCE_ADDRESS_OFFSET = 0x14,
	TAG_REFERENCE_INDEX_OFFSET = 0x0C,
	/* a unit HUD interface's image effect (Stubbs's own field; the maps'
	unhi tags, e.g. ui\hud\stubbs: image_effects\zombie_color) */
	STUBBS_UNIT_HUD_IMAGE_EFFECT_OFFSET = 0x3D8,
	MAXIMUM_UNIT_HUD_IMAGE_EFFECTS = 32,
	/* a unit's HUDs (Stubbs's unit block at 0x378, read before the unit is
	rewritten in Halo's layout: the first one's interface, ui\hud\stubbs
	for Stubbs) */
	STUBBS_UNIT_HUDS_OFFSET = 0x378,
	MAXIMUM_UNIT_HUDS = 64,
	/* a scenery's vegetation (Stubbs's own field, past Halo's scenery: b10's
	scenery\corn\corn_vegetation names scenery\corn\corn) */
	STUBBS_SCENERY_VEGETATION_OFFSET = 0x1FC,
};

static void stubbs_looks_video_reset(void);

static unsigned char *looks_base;
static unsigned long looks_size;

static unsigned char *looks_host(unsigned long address, unsigned long length)
{
	unsigned long offset = address - STUBBS_XBOX_TAG_CACHE_BASE;

	if (address < STUBBS_XBOX_TAG_CACHE_BASE || offset > looks_size || length > looks_size - offset)
		return NULL;
	return looks_base + offset;
}

static struct
{
	long unit_hud_interface;
	long image_effect;
} unit_hud_image_effects[MAXIMUM_UNIT_HUD_IMAGE_EFFECTS];
static short unit_hud_image_effect_count;
static struct
{
	long unit;
	long unit_hud_interface;
} unit_huds[MAXIMUM_UNIT_HUDS];
static short unit_hud_count;

long stubbs_looks_unit_image_effect(
	long unit_definition_index)
{
	short index;
	long unit_hud_interface_index = NONE;

	if (unit_definition_index == NONE)
		return NONE;
	for (index = 0; index < unit_hud_count; index++)
	{
		if (unit_huds[index].unit == unit_definition_index)
			unit_hud_interface_index = unit_huds[index].unit_hud_interface;
	}
	if (unit_hud_interface_index == NONE)
		return NONE;
	for (index = 0; index < unit_hud_image_effect_count; index++)
	{
		if (unit_hud_image_effects[index].unit_hud_interface == unit_hud_interface_index)
			return unit_hud_image_effects[index].image_effect;
	}
	return NONE;
}

boolean stubbs_looks_object_lit_at_body(
	long object_index)
{
	struct object_datum *object;

	if (!stubbs_mode_active() || object_index == NONE)
		return FALSE;
	object = object_get(object_index);
	return TEST_FLAG(_object_mask_unit, object->object.type) ? TRUE : FALSE;
}

void stubbs_looks_object_body_point(
	long object_index,
	real_point3d *point)
{
	struct object_datum *object = object_get(object_index);
	real_matrix4x3 const *nodes = object_get_node_matrices(object_index);

	*point = nodes ? nodes[0].position : object->object.bounding_sphere_center;
}

void stubbs_looks_convert_tags(
	void *tag_cache,
	unsigned long tag_data_size)
{
	unsigned long instances, count, index;
	unsigned char *instance_table;

	if (!stubbs_mode_active() || tag_data_size < 0x28)
		return;
	stubbs_image_effects_reset();
	stubbs_vegetation_reset();
	stubbs_looks_video_reset();
	looks_base = tag_cache;
	looks_size = tag_data_size;
	unit_hud_image_effect_count = 0;
	unit_hud_count = 0;
	instances = content_u32(looks_base);
	count = content_u32(looks_base + 0x0C);
	/* (no more instances than the tag data could hold, before the
	multiply: a 32-bit long could wrap on a bad count) */
	if (count > (unsigned long)tag_data_size / TAG_INSTANCE_SIZE)
		return;
	instance_table = looks_host(instances, count * TAG_INSTANCE_SIZE);
	if (!instance_table)
		return;
	for (index = 0; index < count; index++)
	{
		unsigned char *instance = instance_table + index * TAG_INSTANCE_SIZE;
		unsigned long group = content_u32(instance + TAG_INSTANCE_GROUP_OFFSET);
		unsigned long address = content_u32(instance + TAG_INSTANCE_ADDRESS_OFFSET);
		unsigned char *definition;

		if (group == 'unhi' && (definition = looks_host(address, STUBBS_UNIT_HUD_IMAGE_EFFECT_OFFSET + 0x10)) != NULL)
		{
			unsigned char *reference = definition + STUBBS_UNIT_HUD_IMAGE_EFFECT_OFFSET;
			long image_effect = content_s32(reference + TAG_REFERENCE_INDEX_OFFSET);

			if (content_u32(reference) == 'imef' && image_effect != NONE &&
				unit_hud_image_effect_count < MAXIMUM_UNIT_HUD_IMAGE_EFFECTS)
			{
				unit_hud_image_effects[unit_hud_image_effect_count].unit_hud_interface =
					content_s32(instance + TAG_INSTANCE_INDEX_OFFSET);
				unit_hud_image_effects[unit_hud_image_effect_count].image_effect = image_effect;
				unit_hud_image_effect_count++;
			}
		}
		else if ((group == 'bipd' || group == 'vehi') &&
			(definition = looks_host(address, STUBBS_UNIT_HUDS_OFFSET + 0x0C)) != NULL &&
			content_u32(definition + STUBBS_UNIT_HUDS_OFFSET) > 0 && unit_hud_count < MAXIMUM_UNIT_HUDS)
		{
			unsigned char const *reference = looks_host(content_u32(definition + STUBBS_UNIT_HUDS_OFFSET + 4), 0x10);

			if (reference && content_u32(reference) == 'unhi')
			{
				unit_huds[unit_hud_count].unit = content_s32(instance + TAG_INSTANCE_INDEX_OFFSET);
				unit_huds[unit_hud_count].unit_hud_interface = content_s32(reference + TAG_REFERENCE_INDEX_OFFSET);
				unit_hud_count++;
			}
		}
		else if (group == 'scen' &&
			(definition = looks_host(address, STUBBS_SCENERY_VEGETATION_OFFSET + 0x10)) != NULL &&
			content_u32(definition + STUBBS_SCENERY_VEGETATION_OFFSET) == 'vege')
		{
			stubbs_vegetation_note(content_s32(instance + TAG_INSTANCE_INDEX_OFFSET),
				content_s32(definition + STUBBS_SCENERY_VEGETATION_OFFSET + TAG_REFERENCE_INDEX_OFFSET));
		}
	}
	stubbs_mode_log("%d unit HUD interfaces name an image effect, %d units a HUD", unit_hud_image_effect_count, unit_hud_count);
}

/* ---------- the video camera */

/* (as the retail game keeps it: off, at the origin facing along i, its
field of view a camera point's default, 70 degrees, until the scripts set
it) */
static struct
{
	real_point3d position;
	real_vector3d forward;
	real_vector3d up;
	real field_of_view;
	boolean enabled;
} video;

static void stubbs_looks_video_reset(
	void)
{
	memset(&video, 0, sizeof(video));
	video.forward.i = 1.0f;
	video.up.k = 1.0f;
	video.field_of_view = 1.22173047f;
}

void stubbs_looks_video_set(
	short camera_point_index)
{
	struct scenario *scenario = global_scenario_try_and_get();
	struct scenario_cutscene_camera_point *camera_point;

	if (!scenario || camera_point_index < 0 ||
		camera_point_index >= scenario->cutscene_camera_points.count)
	{
		return;
	}
	camera_point = TAG_BLOCK_GET_ELEMENT(
		&scenario->cutscene_camera_points,
		camera_point_index,
		struct scenario_cutscene_camera_point);
	video.position = camera_point->position;
	vectors3d_from_euler_angles3d(&video.forward, &video.up, &camera_point->orientation);
	video.field_of_view = camera_point->field_of_view != 0.0f ?
		camera_point->field_of_view :
		1.22173047f;
	video.enabled = TRUE;
}

void stubbs_looks_video_enable(
	boolean enabled)
{
	video.enabled = enabled ? TRUE : FALSE;
}

boolean stubbs_looks_video_enabled(
	void)
{
	return video.enabled;
}

void stubbs_looks_video_camera(
	struct render_camera *camera)
{
	camera->position = video.position;
	camera->forward = video.forward;
	camera->up = video.up;
	/* (the camera point's field of view is taken as the TV's: the view is
	narrowed by the screen's shape, as the retail game narrows it) */
	camera->vertical_field_of_view = 2.0f * (real)atan(tan(video.field_of_view * 0.5f) * 0.6375f);
}

/* ---------- the vector palette

A paletted bump map's pixels (P8 bump: Stubbs's model and environment bump
maps) are indices into the palette the renderer gives every texture stage.
Stubbs's is its own: the same 256 unit vectors' kind as Halo's
(global_vector_palette, bitmaps.c), in another order and spread (its first
the vector straight out of the surface), so a Stubbs bump map read through
Halo's comes out bent. The retail game's, as it fills its palette. */

static unsigned long const stubbs_vector_palette[256] =
{
	0xFF8080FF, 0xFF8880FF, 0xFF9280FE, 0xFF9C80FC, 0xFFA880F8, 0xFFB480F4, 0xFFC180ED, 0xFFCE80E4,
	0xFFE480CE, 0xFFED80C1, 0xFF8088FF, 0xFF8092FE, 0xFF809CFC, 0xFF80A8F8, 0xFF80B4F4, 0xFF80C1ED,
	0xFF80CEE4, 0xFF80DADA, 0xFF80E4CE, 0xFF80EDC1, 0xFF8989FE, 0xFF9389FD, 0xFF8993FD, 0xFF9E8AFB,
	0xFF9494FC, 0xFF8A9EFB, 0xFFAB8AF7, 0xFFA196F9, 0xFF96A1F9, 0xFF8AABF7, 0xFFB88BF1, 0xFFAE97F4,
	0xFFA3A3F5, 0xFF97AEF4, 0xFF8BB8F1, 0xFFC68BE9, 0xFFBC98ED, 0xFFB1A5EF, 0xFFA5B1EF, 0xFF98BCED,
	0xFF8BC6E9, 0xFFD38BDF, 0xFFCB99E4, 0xFFC0A6E7, 0xFFB4B4E8, 0xFFA6C0E7, 0xFF99CBE4, 0xFF8BD3DF,
	0xFFDF8BD3, 0xFFD899D8, 0xFFCEA7DC, 0xFFC3B5DE, 0xFFB5C3DE, 0xFFA7CEDC, 0xFF99D8D8, 0xFF8BDFD3,
	0xFFE98BC6, 0xFFE499CB, 0xFFDCA7CE, 0xFFD1B6D1, 0xFFC4C4D2, 0xFFB6D1D1, 0xFFA7DCCE, 0xFF99E4CB,
	0xFF8BE9C6, 0xFFED98BC, 0xFFE7A6C0, 0xFFDEB5C3, 0xFFD2C4C4, 0xFFC4D2C4, 0xFFB5DEC3, 0xFFA6E7C0,
	0xFF98EDBC, 0xFF8077FF, 0xFF806DFE, 0xFF8063FC, 0xFF8057F8, 0xFF804BF4, 0xFF803EED, 0xFF8031E4,
	0xFF8025DA, 0xFF801BCE, 0xFF8012C1, 0xFF8976FE, 0xFF896CFD, 0xFF9376FD, 0xFF8A61FB, 0xFF946BFC,
	0xFF9E75FB, 0xFF8A54F7, 0xFF965EF9, 0xFFA169F9, 0xFFAB75F7, 0xFF8B47F1, 0xFF9751F4, 0xFFA35CF5,
	0xFFAE68F4, 0xFFB874F1, 0xFF8B39E9, 0xFF9843ED, 0xFFA54EEF, 0xFFB15AEF, 0xFFBC67ED, 0xFFC674E9,
	0xFF8B2CDF, 0xFF9934E4, 0xFFA63FE7, 0xFFB44BE8, 0xFFC059E7, 0xFFCB66E4, 0xFFD374DF, 0xFF8B20D3,
	0xFF9927D8, 0xFFA731DC, 0xFFB53CDE, 0xFFC34ADE, 0xFFCE58DC, 0xFFD866D8, 0xFFDF74D3, 0xFF8B16C6,
	0xFF991BCB, 0xFFA723CE, 0xFFB62ED1, 0xFFC43BD2, 0xFFD149D1, 0xFFDC58CE, 0xFFE466CB, 0xFFE974C6,
	0xFF9812BC, 0xFFA618C0, 0xFFB521C3, 0xFFC42DC4, 0xFFD23BC4, 0xFFDE4AC3, 0xFFE759C0, 0xFFED67BC,
	0xFF7780FF, 0xFF6D80FE, 0xFF6380FC, 0xFF5780F8, 0xFF4B80F4, 0xFF3E80ED, 0xFF3180E4, 0xFF2580DA,
	0xFF1B80CE, 0xFF1280C1, 0xFF7676FE, 0xFF6C76FD, 0xFF766CFD, 0xFF6175FB, 0xFF6B6BFC, 0xFF7561FB,
	0xFF5475F7, 0xFF5E69F9, 0xFF695EF9, 0xFF7554F7, 0xFF4774F1, 0xFF5168F4, 0xFF5C5CF5, 0xFF6851F4,
	0xFF7447F1, 0xFF3974E9, 0xFF4367ED, 0xFF4E5AEF, 0xFF5A4EEF, 0xFF6743ED, 0xFF7439E9, 0xFF2C74DF,
	0xFF3466E4, 0xFF3F59E7, 0xFF4B4BE8, 0xFF593FE7, 0xFF6634E4, 0xFF742CDF, 0xFF2074D3, 0xFF2766D8,
	0xFF3158DC, 0xFF3C4ADE, 0xFF4A3CDE, 0xFF5831DC, 0xFF6627D8, 0xFF7420D3, 0xFF1674C6, 0xFF1B66CB,
	0xFF2358CE, 0xFF2E49D1, 0xFF3B3BD2, 0xFF492ED1, 0xFF5823CE, 0xFF661BCB, 0xFF7416C6, 0xFF1267BC,
	0xFF1859C0, 0xFF214AC3, 0xFF2D3BC4, 0xFF3B2DC4, 0xFF4A21C3, 0xFF5918C0, 0xFF6712BC, 0xFF7689FE,
	0xFF7693FD, 0xFF6C89FD, 0xFF759EFB, 0xFF6B94FC, 0xFF618AFB, 0xFF75ABF7, 0xFF69A1F9, 0xFF5E96F9,
	0xFF548AF7, 0xFF74B8F1, 0xFF68AEF4, 0xFF5CA3F5, 0xFF5197F4, 0xFF478BF1, 0xFF74C6E9, 0xFF67BCED,
	0xFF5AB1EF, 0xFF4EA5EF, 0xFF4398ED, 0xFF398BE9, 0xFF74D3DF, 0xFF66CBE4, 0xFF59C0E7, 0xFF4BB4E8,
	0xFF3FA6E7, 0xFF3499E4, 0xFF2C8BDF, 0xFF74DFD3, 0xFF66D8D8, 0xFF58CEDC, 0xFF4AC3DE, 0xFF3CB5DE,
	0xFF31A7DC, 0xFF2799D8, 0xFF208BD3, 0xFF74E9C6, 0xFF66E4CB, 0xFF58DCCE, 0xFF49D1D1, 0xFF3BC4D2,
	0xFF2EB6D1, 0xFF23A7CE, 0xFF1B99CB, 0xFF168BC6, 0xFF67EDBC, 0xFF59E7C0, 0xFF4ADEC3, 0xFF3BD2C4,
	0xFF2DC4C4, 0xFF21B5C3, 0xFF18A6C0, 0xFF1298BC, 0xFFDA80DA, 0x00000000, 0x00000000, 0x008080FF,
};

unsigned long const *stubbs_looks_vector_palette(
	void)
{
	return stubbs_vector_palette;
}

/* ---------- the model shaders' bump maps

Stubbs's model shader has a bump map and its scale where Halo's has padding
(240 of a60's 370 model shaders have one: Stubbs, the people, the zombies).
The retail game draws a model shader with one, at a model's high or super
high detail level with no more than one local player, lit for each pixel:
its vertex shader hands on the two distant lights' directions along the
surface's tangent, binormal and normal, and its pixel shader dots each with
the bump map's normal (its coordinates the base map's by the bump scale),
scales them by the lights' colors and adds the ambient light (and its point
lights, by the same normal, in a pass of their own); its reflection is
looked up about that normal. Everything else, and every other model shader,
it draws as Halo does.

Here the bgfx renderer draws it so: its per-pixel model lighting by the bump
map's normal, the way it draws an OpenSauce map's base normal map
(opensauce_shader_extensions.h, nv2a_psh.c), with the bump scale as the
normal map's coordinates' scale. OpenGL draws it as before. */

enum
{
	/* the model shader's bump scale (real) and bump map (bitmap reference) */
	STUBBS_MODEL_SHADER_BUMP_SCALE_OFFSET = 0x184,
	STUBBS_MODEL_SHADER_BUMP_MAP_OFFSET = 0x188,
	/* the lowest detail level drawn so (high) */
	STUBBS_MODEL_BUMP_MINIMUM_DETAIL_LEVEL = 3,
};

static short model_detail_level = NONE;

void stubbs_looks_model_detail_level(
	short detail_level)
{
	model_detail_level = detail_level;
}

#ifdef OPENSAUCE_SHADER_EXTENSIONS

static boolean model_bump_drawn;

void stubbs_looks_model_shader_begin(
	struct shader const *shader,
	short shader_permutation_index)
{
	unsigned char const *definition = (unsigned char const *)shader;
	struct opensauce_model_draw draw;
	struct bitmap_data *bitmap;
	long bitmap_count;
	long bump_map_index;
	real bump_scale;

	model_bump_drawn = FALSE;
	if (!stubbs_mode_active() || !shader || model_detail_level < STUBBS_MODEL_BUMP_MINIMUM_DETAIL_LEVEL ||
		local_player_count() > 1 || !rasterizer_debug_options.bump_mapping_enabled ||
		!xgpu_opensauce_model_supported())
	{
		return;
	}
	memcpy(&bump_map_index, definition + STUBBS_MODEL_SHADER_BUMP_MAP_OFFSET + TAG_REFERENCE_INDEX_OFFSET,
		sizeof(bump_map_index));
	memcpy(&bump_scale, definition + STUBBS_MODEL_SHADER_BUMP_SCALE_OFFSET, sizeof(bump_scale));
	if (bump_map_index == NONE || (bitmap_count = bitmap_group_get(bump_map_index)->bitmaps.count) <= 0)
		return;
	/* (as rasterizer_set_texture picks it; not waited for: a map still
	streaming in is drawn without it for those frames) */
	bitmap = bitmap_group_try_and_get_bitmap(bump_map_index, (short)(shader_permutation_index % bitmap_count));
	if (!bitmap || bitmap->type != 0)
		return;
	memset(&draw, 0, sizeof(draw));
	draw.features = OPENSAUCE_MODEL_FLAG(_opensauce_model_normal_map_bit);
	draw.textures[_opensauce_model_texture_base_normal] = _texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE);
	if (!draw.textures[_opensauce_model_texture_base_normal])
		return;
	/* (the normal map's x and y and its z as they are; its coordinates the
	base map's by the bump scale) */
	draw.rows[_opensauce_model_row_normal][0] = 1.0f;
	draw.rows[_opensauce_model_row_normal][1] = 1.0f;
	draw.rows[_opensauce_model_row_normal][3] = bump_scale;
	xgpu_opensauce_model_draw(&draw);
	model_bump_drawn = TRUE;
}

void stubbs_looks_model_shader_end(
	void)
{
	if (model_bump_drawn)
		xgpu_opensauce_model_draw(NULL);
	model_bump_drawn = FALSE;
}

#else

void stubbs_looks_model_shader_begin(
	struct shader const *shader,
	short shader_permutation_index)
{
	(void)shader;
	(void)shader_permutation_index;
}

void stubbs_looks_model_shader_end(
	void)
{
}

#endif

#endif
