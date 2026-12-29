/*
OPENSAUCE_SHADER_EXTENSIONS.C

OpenSauce's shader extensions (opensauce_shader_extensions.h). A model shader
(soso) of a map built with OpenSauce's tools keeps, in the shader's padding,
which extensions it uses (the word at 0x26, after its type: OpenSauce's
extension_usage, set by its build-cache-file-ex) and, in the model maps'
padding (0xF0, after the detail map's v scale), a block of one extension:

  0x00 specular color map: bitmap, coefficient (0x10), exponent (0x18),
       flags (0x1C: alpha as the exponent's mask)
  0x20 base normal map: bitmap, coefficient (0x30)
  0x40 detail normal map 1: bitmap, coefficient (0x50), scale (0x54), v scale
       (0x58)
  0x60 detail normal map 2: the same
  0x80 perpendicular brightness and tint, 0x90 parallel brightness and tint:
       the shader's own reflection tints, in their place
  0xA8 specular lighting exponent, 0xAC its coefficient (0xC0 bytes)

The layout is OpenSauce's (Kornner Studios, GPL-3.0-or-later):
shader_definitions.hpp's s_shader_model_extension, with reclaimer's
os_hek soso definition (Sigmmma, GPL-3.0) as a second reading. What each part
does is OpenSauce's ShaderExtension_Model.inl and its model pixel shaders
(normals.fx, lighting.fx, specular_color.fx), read as facts:
  - the base normal map's x and y are scaled by its coefficient and its z by
    1 / coefficient (at most 1);
  - the detail normal maps add to the base's x and y, each by its
    coefficient, at its scale of the base map's coordinates; with a base
    normal map, its alpha blends from none (0) to the first (1/3) to the
    second (2/3) to none (1);
  - the specular color map's color, raised to its exponent and scaled by its
    coefficient, tints the reflection and the specular lighting; its alpha
    masks the specular lighting's exponent when the flag says so;
  - the specular lighting: each of the model's lights (the two point lights
    and two distant lights) adds its highlight, its reflection about the
    normal toward the eye raised to the exponent and scaled by the
    coefficient, times its own light, tinted by the specular color and
    masked by the multipurpose map's specular mask;
  - the extension's reflection tints stand for the shader's own.
The code is this game's. The pixel shader that draws them is nv2a_psh.c's
(opensauce_model), drawn by bgfx alone (d3d8_bgfx.inl); OpenGL draws these
maps as before.

An environment shader (senv) whose usage word asks for directional
lightmaps (bit 4) draws its lightmap pass from the three directional
lightmaps of the current BSP's lightmap set (opensauce_bsp_sets.c) in place
of the standard one, where that set has them, as OpenSauce's lighting shader
does (ShaderExtension_Environment.inl, environment_lightmap_normal.fx): each
lightmap weighs as the surface's normal faces its direction, one of three
spread around the normal (Half-Life 2's basis), the weights squared and
summed to one, and the bump map's dot product with the light's direction
left out (the directions stand for it). With the normal map bit (0), the
normal is the shader's bump map, its x and y scaled by the extension's bump
amount (its block at 0x40: flags, bump amount at 0x04) and its z by 1 /
that (at most 1); without, the surface's own.

Only a map with an OpenSauce header reaches any of this. Each shader's
extension is read once, at the map's load, with its block checked to lie in
the map's tags and each bitmap it names looked up as a bitmap; a draw looks
its shader up by its address.
*/

#include "cseries.h"
#include "errors.h"
#include "opensauce_shader_extensions.h"

#ifdef OPENSAUCE_SHADER_EXTENSIONS

#include "../../../../linux/game/ce_map_checks.h"
#include "../../../../linux/game/content_bytes.h"
#include "opensauce.h"
#include "opensauce_bsp_sets.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_group_lookup.h"
#include "cache/texture_cache.h"
#include "structures/structure_bsp_definitions.h"
#include "scenario/scenario.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int config_opensauce_effects(void);

/* ---------- constants */

enum
{
	TAG_INSTANCE_SIZE = 0x20,
	SHADER_MODEL_SIZE = 0x1B8,

	SHADER_EXTENSION_USAGE_OFFSET = 0x26,
	SHADER_ENVIRONMENT_SIZE = 0x344,
	SHADER_ENVIRONMENT_EXTENSION_OFFSET = 0x40,
	ENVIRONMENT_EXTENSION_SIZE = 0x64,
	ENVIRONMENT_EXTENSION_BUMP_AMOUNT_OFFSET = 0x04,
	/* the directional lightmaps' usage bit */
	DIRECTIONAL_LIGHTMAPS_BIT = 4,
	SHADER_MODEL_EXTENSION_OFFSET = 0xF0,
	SHADER_MODEL_PERPENDICULAR_OFFSET = 0x144,
	SHADER_MODEL_TINTS_SIZE = 0x20,

	EXTENSION_SIZE = 0xC0,
	EXTENSION_SPECULAR_COLOR_OFFSET = 0x00,
	EXTENSION_BASE_NORMAL_OFFSET = 0x20,
	EXTENSION_DETAIL_NORMAL_OFFSET = 0x40,
	EXTENSION_MAP_SIZE = 0x20,
	EXTENSION_MAP_COEFFICIENT_OFFSET = 0x10,
	EXTENSION_MAP_SCALE_OFFSET = 0x14,
	EXTENSION_MAP_V_SCALE_OFFSET = 0x18,
	EXTENSION_MAP_EXPONENT_OFFSET = 0x18,
	EXTENSION_MAP_FLAGS_OFFSET = 0x1C,
	EXTENSION_TINTS_OFFSET = 0x80,
	EXTENSION_SPECULAR_LIGHTING_OFFSET = 0xA8,

	/* the extensions a model shader draws (OpenSauce's usage bits 0 to 3) */
	MODEL_FEATURES = (1 << NUMBER_OF_OPENSAUCE_MODEL_BITS) - 1,
};

/* ---------- structures */

struct shader_extension
{
	void const *shader;
	/* an environment shader's directional lightmaps (draw's normal row) */
	boolean environment;
	unsigned char features;
	long bitmaps[NUMBER_OF_OPENSAUCE_MODEL_TEXTURES];
	struct opensauce_model_draw draw;
};

/* ---------- globals */

static struct
{
	void *tag_instances;
	long tag_count;
	/* the model shaders with an extension, and a table of them by address */
	struct shader_extension *extensions;
	long extension_count;
	long *table;
	long table_size;
	boolean drawn;
	/* the lightmap page the environment's lightmap draws are lit from */
	short lightmap_page;
} shader_extensions;

/* ---------- private code */

static void shader_extensions_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "OpenSauce shader extensions: %s", text);
}

static float extension_real(
	byte const *at)
{
	uint32_t bits = content_u32(at);
	float value;

	memcpy(&value, &bits, sizeof(value));
	/* (anything not a number, or not finite, taken as 0) */
	return value == value && value - value == 0.0f ? value : 0.0f;
}

/* the extension's reflection tints (a brightness and a color, across and
along the surface) in the shader's own place, each a fraction as the
shader's are */
static void extension_tints(
	byte *to,
	byte const *from)
{
	int index;

	for (index = 0; index < SHADER_MODEL_TINTS_SIZE / 4; index++)
	{
		float value = extension_real(from + index * 4);

		value = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
		memcpy(to + index * 4, &value, sizeof(value));
	}
}

/* a tag handle's root, if it is a tag of group in the map */
static void *shader_extensions_tag_get(
	unsigned long tag_index,
	unsigned long group_tag,
	unsigned long size)
{
	byte const *instance;
	unsigned long instance_group, instance_index, address;

	if (tag_index == 0xFFFFFFFFUL || !shader_extensions.tag_instances ||
		(long)(tag_index & 0xFFFF) >= shader_extensions.tag_count)
	{
		return NULL;
	}
	instance = (byte const *)shader_extensions.tag_instances + (tag_index & 0xFFFF) * TAG_INSTANCE_SIZE;
	memcpy(&instance_group, instance, sizeof(instance_group));
	memcpy(&instance_index, instance + 0x0C, sizeof(instance_index));
	memcpy(&address, instance + 0x14, sizeof(address));
	if (instance_group != group_tag || instance_index != tag_index)
		return NULL;
	return ce_loaded_pointer(address, size);
}

/* a map's bitmap, by the reference at 'at' (NONE for none, or not a bitmap
of the map's) */
static long extension_bitmap(
	byte const *at)
{
	unsigned long tag_index = content_u32(at + 0x0C);
	struct bitmap_group const *group = shader_extensions_tag_get(tag_index, 'bitm', sizeof(struct bitmap_group));

	return group && group->bitmaps.count > 0 ? (long)tag_index : NONE;
}

static unsigned long table_hash(
	void const *shader)
{
	unsigned long long value = (unsigned long long)(uintptr_t)shader;

	value ^= value >> 17;
	value *= 0x9E3779B97F4A7C15ULL;
	return (unsigned long)(value >> 32);
}

/* a model shader's extension read into extension; FALSE if it draws none */
static boolean shader_extension_read(
	byte *root,
	struct shader_extension *extension)
{
	unsigned short usage;
	long count;
	byte const *block;
	struct opensauce_model_draw *draw = &extension->draw;
	int detail;
	float coefficient;

	usage = content_u16(root + SHADER_EXTENSION_USAGE_OFFSET);
	usage &= MODEL_FEATURES;
	count = (long)content_u32(root + SHADER_MODEL_EXTENSION_OFFSET);
	/* (OpenSauce reads the block only when it has exactly one) */
	if (!usage || count != 1)
		return FALSE;
	block = ce_loaded_pointer(content_u32(root + SHADER_MODEL_EXTENSION_OFFSET + 4), EXTENSION_SIZE);
	if (!block)
		return FALSE;

	memset(extension, 0, sizeof(*extension));
	extension->shader = root;
	extension->bitmaps[_opensauce_model_texture_base_normal] = extension_bitmap(block + EXTENSION_BASE_NORMAL_OFFSET);
	extension->bitmaps[_opensauce_model_texture_detail_normal_1] = extension_bitmap(block + EXTENSION_DETAIL_NORMAL_OFFSET);
	extension->bitmaps[_opensauce_model_texture_detail_normal_2] =
		extension_bitmap(block + EXTENSION_DETAIL_NORMAL_OFFSET + EXTENSION_MAP_SIZE);
	extension->bitmaps[_opensauce_model_texture_specular_color] =
		extension_bitmap(block + EXTENSION_SPECULAR_COLOR_OFFSET);

	/* (the defaults OpenSauce sets before each draw) */
	draw->rows[_opensauce_model_row_normal][0] = 1.0f;
	draw->rows[_opensauce_model_row_normal][1] = 1.0f;
	draw->rows[_opensauce_model_row_detail][2] = 1.0f;
	draw->rows[_opensauce_model_row_detail][3] = 1.0f;
	draw->rows[_opensauce_model_row_specular][0] = 1.0f;
	draw->rows[_opensauce_model_row_specular][1] = 1.0f;
	draw->rows[_opensauce_model_row_specular][2] = 1.0f;

	/* the base normal map: without its bitmap, none (OpenSauce would draw
	with whatever the sampler held) */
	if ((usage & FLAG(_opensauce_model_normal_map_bit)) &&
		extension->bitmaps[_opensauce_model_texture_base_normal] != NONE)
	{
		extension->features |= FLAG(_opensauce_model_normal_map_bit);
		coefficient = extension_real(block + EXTENSION_BASE_NORMAL_OFFSET + EXTENSION_MAP_COEFFICIENT_OFFSET);
		draw->rows[_opensauce_model_row_normal][0] = coefficient;
		draw->rows[_opensauce_model_row_normal][1] = coefficient > 0.0f ? MIN(1.0f / coefficient, 1.0f) : 0.0f;
	}
	/* the detail normal maps: the second only with a base normal map */
	if (usage & FLAG(_opensauce_model_detail_normal_bit))
	{
		for (detail = 0; detail < 2; detail++)
		{
			byte const *map = block + EXTENSION_DETAIL_NORMAL_OFFSET + detail * EXTENSION_MAP_SIZE;
			float scale = extension_real(map + EXTENSION_MAP_SCALE_OFFSET);

			if (extension->bitmaps[_opensauce_model_texture_detail_normal_1 + detail] == NONE ||
				(detail == 1 && !(extension->features & FLAG(_opensauce_model_normal_map_bit))))
			{
				extension->bitmaps[_opensauce_model_texture_detail_normal_1 + detail] = NONE;
				continue;
			}
			draw->rows[_opensauce_model_row_detail][detail] = 1.0f;
			draw->rows[_opensauce_model_row_detail][2 + detail] = extension_real(map + EXTENSION_MAP_COEFFICIENT_OFFSET);
			draw->rows[_opensauce_model_row_detail_scale][detail * 2] = scale;
			draw->rows[_opensauce_model_row_detail_scale][detail * 2 + 1] =
				scale * extension_real(map + EXTENSION_MAP_V_SCALE_OFFSET);
			extension->features |= FLAG(_opensauce_model_detail_normal_bit);
		}
	}
	else
	{
		extension->bitmaps[_opensauce_model_texture_detail_normal_1] = NONE;
		extension->bitmaps[_opensauce_model_texture_detail_normal_2] = NONE;
	}
	if ((usage & FLAG(_opensauce_model_specular_map_bit)) &&
		extension->bitmaps[_opensauce_model_texture_specular_color] != NONE)
	{
		extension->features |= FLAG(_opensauce_model_specular_map_bit);
		draw->rows[_opensauce_model_row_specular][0] =
			extension_real(block + EXTENSION_SPECULAR_COLOR_OFFSET + EXTENSION_MAP_EXPONENT_OFFSET);
		draw->rows[_opensauce_model_row_specular][1] =
			extension_real(block + EXTENSION_SPECULAR_COLOR_OFFSET + EXTENSION_MAP_COEFFICIENT_OFFSET);
	}
	else
	{
		extension->bitmaps[_opensauce_model_texture_specular_color] = NONE;
	}
	if (usage & FLAG(_opensauce_model_specular_lighting_bit))
	{
		extension->features |= FLAG(_opensauce_model_specular_lighting_bit);
		draw->rows[_opensauce_model_row_specular][2] = extension_real(block + EXTENSION_SPECULAR_LIGHTING_OFFSET);
		draw->rows[_opensauce_model_row_specular][3] = extension_real(block + EXTENSION_SPECULAR_LIGHTING_OFFSET + 4);
		if ((extension->features & FLAG(_opensauce_model_specular_map_bit)) &&
			(content_u32(block + EXTENSION_SPECULAR_COLOR_OFFSET + EXTENSION_MAP_FLAGS_OFFSET) & 1))
		{
			draw->rows[_opensauce_model_row_normal][2] = 1.0f;
		}
	}
	if (!extension->features)
		return FALSE;
	/* the extension's reflection tints in the shader's place, as OpenSauce
	puts them there (only where bgfx draws the rest) */
	extension_tints(root + SHADER_MODEL_PERPENDICULAR_OFFSET, block + EXTENSION_TINTS_OFFSET);
	return TRUE;
}

/* an environment shader's directional lightmaps read into extension; FALSE
if it draws none */
static boolean environment_extension_read(
	byte *root,
	struct shader_extension *extension)
{
	unsigned short usage;
	long count;
	float coefficient = 1.0f;

	usage = content_u16(root + SHADER_EXTENSION_USAGE_OFFSET);
	if (!TEST_FLAG(usage, DIRECTIONAL_LIGHTMAPS_BIT))
		return FALSE;
	memset(extension, 0, sizeof(*extension));
	extension->shader = root;
	extension->environment = TRUE;
	extension->bitmaps[0] = extension->bitmaps[1] = extension->bitmaps[2] = extension->bitmaps[3] = NONE;
	if (TEST_FLAG(usage, _opensauce_model_normal_map_bit))
	{
		/* (the bump amount from the block, as OpenSauce reads it when there
		is exactly one; else 1) */
		count = (long)content_u32(root + SHADER_ENVIRONMENT_EXTENSION_OFFSET);
		if (count == 1)
		{
			byte const *block = ce_loaded_pointer(content_u32(root + SHADER_ENVIRONMENT_EXTENSION_OFFSET + 4),
				ENVIRONMENT_EXTENSION_SIZE);

			if (block)
				coefficient = extension_real(block + ENVIRONMENT_EXTENSION_BUMP_AMOUNT_OFFSET);
		}
		extension->features |= FLAG(_opensauce_model_normal_map_bit);
	}
	extension->draw.rows[_opensauce_model_row_normal][0] = coefficient;
	extension->draw.rows[_opensauce_model_row_normal][1] = coefficient > 0.0f ? MIN(1.0f / coefficient, 1.0f) : 0.0f;
	return TRUE;
}

static struct shader_extension const *shader_extension_find(
	void const *shader)
{
	unsigned long slot;

	if (!shader_extensions.table_size)
		return NULL;
	for (slot = table_hash(shader) % (unsigned long)shader_extensions.table_size;;
		slot = (slot + 1) % (unsigned long)shader_extensions.table_size)
	{
		long index = shader_extensions.table[slot];

		if (index == NONE)
			return NULL;
		if (shader_extensions.extensions[index].shader == shader)
			return &shader_extensions.extensions[index];
	}
}

/* ---------- public code */

void opensauce_shader_extensions_tags_loaded(
	void *tag_instances,
	long tag_count)
{
	long index, count = 0, environments = 0, features[NUMBER_OF_OPENSAUCE_MODEL_BITS] = { 0 };
	int bit;

	opensauce_shader_extensions_map_unloaded();
	if (!tag_instances || tag_count <= 0)
		return;
	if (!xgpu_opensauce_model_supported())
	{
		shader_extensions_log("model shaders' normal maps, specular maps and specular lighting are drawn by "
			"the bgfx renderer only: drawn without them");
		return;
	}
	if (!config_opensauce_effects())
	{
		shader_extensions_log("display.opensauce_effects is off: model shaders drawn without their extensions");
		return;
	}
	shader_extensions.tag_instances = tag_instances;
	shader_extensions.tag_count = tag_count;
	for (index = 0; index < tag_count; index++)
	{
		unsigned long group;

		memcpy(&group, (byte const *)tag_instances + index * TAG_INSTANCE_SIZE, sizeof(group));
		if (group == 'soso' || group == 'senv')
			count++;
	}
	if (!count)
		return;
	/* (malloc, the game's, as free is: calloc is the C library's, which the
	game's free refused when the map was unloaded) */
	shader_extensions.extensions = malloc((size_t)count * sizeof(*shader_extensions.extensions));
	shader_extensions.table_size = count * 2 + 1;
	shader_extensions.table = malloc((size_t)shader_extensions.table_size * sizeof(*shader_extensions.table));
	if (!shader_extensions.extensions || !shader_extensions.table)
	{
		opensauce_shader_extensions_map_unloaded();
		return;
	}
	memset(shader_extensions.extensions, 0, (size_t)count * sizeof(*shader_extensions.extensions));
	for (index = 0; index < shader_extensions.table_size; index++)
		shader_extensions.table[index] = NONE;
	for (index = 0; index < tag_count; index++)
	{
		byte const *instance = (byte const *)tag_instances + index * TAG_INSTANCE_SIZE;
		unsigned long group, tag_index;
		byte *root;
		struct shader_extension *extension = &shader_extensions.extensions[shader_extensions.extension_count];
		unsigned long slot;

		memcpy(&group, instance, sizeof(group));
		memcpy(&tag_index, instance + 0x0C, sizeof(tag_index));
		if ((group != 'soso' && group != 'senv') || shader_extensions.extension_count >= count)
			continue;
		root = group == 'soso' ? shader_extensions_tag_get(tag_index, 'soso', SHADER_MODEL_SIZE) :
			shader_extensions_tag_get(tag_index, 'senv', SHADER_ENVIRONMENT_SIZE);
		if (!root || !(group == 'soso' ? shader_extension_read(root, extension) :
			environment_extension_read(root, extension)))
		{
			continue;
		}
		for (slot = table_hash(root) % (unsigned long)shader_extensions.table_size; shader_extensions.table[slot] != NONE;
			slot = (slot + 1) % (unsigned long)shader_extensions.table_size)
		{
		}
		shader_extensions.table[slot] = shader_extensions.extension_count++;
		if (extension->environment)
		{
			environments++;
			continue;
		}
		for (bit = 0; bit < NUMBER_OF_OPENSAUCE_MODEL_BITS; bit++)
			features[bit] += TEST_FLAG(extension->features, bit) ? 1 : 0;
	}
	shader_extensions.drawn = shader_extensions.extension_count > 0;
	shader_extensions_log("%ld model shaders drawn with their extensions: %ld normal maps, %ld detail normal "
		"maps, %ld specular maps, %ld specular lighting; %ld environment shaders with directional lightmaps",
		shader_extensions.extension_count - environments, features[_opensauce_model_normal_map_bit],
		features[_opensauce_model_detail_normal_bit], features[_opensauce_model_specular_map_bit],
		features[_opensauce_model_specular_lighting_bit], environments);
}

void opensauce_shader_extensions_map_unloaded(
	void)
{
	xgpu_opensauce_model_draw(NULL);
	xgpu_opensauce_lightmap_draw(NULL);
	/* (the debug build's free refuses NULL) */
	if (shader_extensions.extensions)
		free(shader_extensions.extensions);
	if (shader_extensions.table)
		free(shader_extensions.table);
	memset(&shader_extensions, 0, sizeof(shader_extensions));
	shader_extensions.lightmap_page = NONE;
}

void opensauce_shader_extensions_model_begin(
	struct shader const *shader)
{
	struct shader_extension const *extension;
	struct opensauce_model_draw draw;
	int texture;

	if (!shader_extensions.drawn || (extension = shader_extension_find(shader)) == NULL || extension->environment)
		return;
	draw = extension->draw;
	draw.features = extension->features;
	for (texture = 0; texture < NUMBER_OF_OPENSAUCE_MODEL_TEXTURES; texture++)
	{
		struct bitmap_data *bitmap;

		draw.textures[texture] = NULL;
		if (extension->bitmaps[texture] == NONE)
			continue;
		/* (not waited for: a map still streaming in is drawn without it for
		those frames) */
		bitmap = bitmap_group_try_and_get_bitmap(extension->bitmaps[texture], 0);
		draw.textures[texture] = bitmap ? _texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE) : NULL;
	}
	if (!draw.textures[_opensauce_model_texture_base_normal])
		draw.features &= ~FLAG(_opensauce_model_normal_map_bit);
	if (!draw.textures[_opensauce_model_texture_specular_color])
		draw.features &= ~FLAG(_opensauce_model_specular_map_bit);
	if (!draw.textures[_opensauce_model_texture_detail_normal_1] &&
		!draw.textures[_opensauce_model_texture_detail_normal_2])
	{
		draw.features &= ~FLAG(_opensauce_model_detail_normal_bit);
	}
	if (!draw.textures[_opensauce_model_texture_detail_normal_1])
		draw.rows[_opensauce_model_row_detail][0] = 0.0f;
	if (!draw.textures[_opensauce_model_texture_detail_normal_2])
		draw.rows[_opensauce_model_row_detail][1] = 0.0f;
	if (draw.features)
		xgpu_opensauce_model_draw(&draw);
}

void opensauce_shader_extensions_model_end(
	void)
{
	if (shader_extensions.drawn)
		xgpu_opensauce_model_draw(NULL);
}

void opensauce_shader_extensions_lightmap_page(
	struct bitmap_data const *lightmap_bitmap)
{
	struct structure_bsp *structure_bsp;
	struct bitmap_group *group;

	shader_extensions.lightmap_page = NONE;
	if (!shader_extensions.drawn || !lightmap_bitmap || (structure_bsp = global_structure_bsp_get()) == NULL ||
		structure_bsp->lightmap_group.index == NONE ||
		(group = bitmap_group_get(structure_bsp->lightmap_group.index)) == NULL || group->bitmaps.count <= 0)
	{
		return;
	}
	/* (its place among the BSP's lightmap bitmaps) */
	{
		struct bitmap_data const *first = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
		ptrdiff_t page = lightmap_bitmap - first;

		if (page >= 0 && page < group->bitmaps.count)
			shader_extensions.lightmap_page = (short)page;
	}
}

void opensauce_shader_extensions_lightmap_begin(
	struct shader const *shader)
{
	struct shader_extension const *extension;
	struct opensauce_model_draw draw;
	long bitmaps[3];
	int texture;

	if (!shader_extensions.drawn || shader_extensions.lightmap_page == NONE ||
		(extension = shader_extension_find(shader)) == NULL || !extension->environment ||
		!opensauce_bsp_sets_directional_lightmaps(bitmaps))
	{
		return;
	}
	draw = extension->draw;
	draw.features = extension->features | FLAG(DIRECTIONAL_LIGHTMAPS_BIT);
	for (texture = 0; texture < 3; texture++)
	{
		/* (the page this draw's surfaces are lit from; a set without it, or
		one still streaming in, is drawn as the standard lightmap) */
		struct bitmap_data *bitmap = bitmap_group_try_and_get_bitmap(bitmaps[texture], shader_extensions.lightmap_page);

		draw.textures[texture] = bitmap ? _texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE) : NULL;
		if (!draw.textures[texture])
			return;
	}
	draw.textures[3] = NULL;
	xgpu_opensauce_lightmap_draw(&draw);
}

void opensauce_shader_extensions_lightmap_end(
	void)
{
	if (shader_extensions.drawn)
		xgpu_opensauce_lightmap_draw(NULL);
}

#endif
