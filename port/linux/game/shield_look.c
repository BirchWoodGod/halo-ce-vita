/*
SHIELD_LOOK.C

The player shield's look (display.shield_look). Classic is the map's own,
as the Xbox draws it. Enhanced keeps the player's own plasma shader and
changes only how it is drawn: a closer stand-off, a short flare as the
shield recharges, and electric arcs over the body while it is down.

Drawn on bgfx only; OpenGL keeps Classic.

Only the stock player shield is changed: a map whose players have their
own shield (another shader, model, noise volume or hit function) keeps all
of its look. Drawing only: nothing the game plays changes.

In a network game the host decides whether players may pick it (a player's
host's network.allow_shield_look, a dedicated server's allow_shield_look;
OpenCE's message 113 tells a client, network_distributed.c). Online co-op
and games of this machine's own always allow it.

Based on work by chester (OpenCE #939), relicensed under the 12-05 grant
from chester and Guven: the stock shield's checks, the recharge flare, the
stand-off and the generated arcs (shield_arcs.inl), rewritten for this
tree's 64-bit tag layout and the body only.
*/

#include "cseries.h"
#include "halo_port_limits.h"
#ifndef HALO_CONSOLE_NO_SHIELD_LOOK /* (a console keeps Classic: halo_port_features.h) */
#include "cseries_windows.h"
#include "errors.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cache/cache_files.h"
#include "game/game_globals.h"
#include "math/periodic_functions.h"
#include "models/model_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_memory_pool.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "render/render.h"
#include "render/render_sprite.h"
#include "scenario/scenario.h"
#include "shaders/shader_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "halo_port_limits.h"
#include "mods.h"
#include "shield_look.h"

#include <stdint.h>
#include <string.h>

char const *config_string(char const *name);
unsigned long config_changes(void);
boolean tag_index_is_group(long tag_index, long group_tag);
int opence_wire_shield_look_allowed(void);
int halo_ml_renderer_bgfx(void);

/* (bitmaps.c, shaders.c and the Xbox rasterizer keep these enums to
themselves) */
enum
{
	_shield_bitmap_type_3d = 1,
	_shield_bitmap_format_a8y8 = 3,
	_shield_bitmap_format_a8r8g8b8 = 11,
	_shield_bitmap_compressed_bit = 1,
	_shield_bitmap_palettized_bit = 2,
	_shield_bitmap_swizzled_bit = 3,
	_shield_bitmap_linear_bit = 4,
	_shield_shader_type_transparent_plasma = 10,
	_shield_shader_model_alpha_blended_decal_bit = 3,
	_shield_shader_transparent_flag_decal_bit = 1,
	_shield_framebuffer_blend_function_add = 3
};

/* a transparent generic shader's fields after its shader (schi) */
struct shield_transparent
{
	byte numeric_counter_limit, flags;
	short first_map_type, framebuffer_blend_function, framebuffer_fade_mode, framebuffer_fade_source, pad32;
	real lens_flare_spacing;
	struct tag_reference lens_flare;
	struct tag_block extra_layers, maps;
};

/* the plasma shader (spla), as the map has it */
struct shield_plasma
{
	struct shader shader;
	byte reserved28[4];
	short intensity_exponent_source, pad2E;
	real intensity_exponent;
	short offset_exponent_source, pad36;
	real offset_amount, offset_exponent;
	byte reserved40[0x20];
	real perpendicular_alpha;
	real_rgb_color perpendicular_color;
	real parallel_alpha;
	real_rgb_color parallel_color;
	short color_source;
	byte reserved82[0x3E];
	real primary_noise_map_animation_period;
	real_vector3d primary_noise_map_animation_direction;
	real primary_noise_map_scale;
	struct tag_reference primary_noise_map;
	byte reservedE4[0x24];
	real secondary_noise_map_animation_period;
	real_vector3d secondary_noise_map_animation_direction;
	real secondary_noise_map_scale;
	struct tag_reference secondary_noise_map;
	byte reserved12C[0x20];
};

typedef char shield_plasma_size_assert[sizeof(struct shield_plasma) == 0x14C ? 1 : -1];
typedef char shield_plasma_noise_offset_assert[offsetof(struct shield_plasma, primary_noise_map) == 0xD4 ? 1 : -1];

/* a model's shader (models.c keeps its own) */
struct shield_model_shader
{
	struct tag_reference shader;
	short permutation_index;
	word pad;
	long unused[3];
};

struct shield_recharge
{
	long object_index;
	real seen, full;
	boolean charging, retreating;
};

static struct shield_recharge recharges[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
static struct
{
	long definition_index, hands_index;
	boolean stock;
} shield_definitions[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
static short shield_definition_count;
static long shield_noise_index = NONE;
static boolean enhanced;

#include "shield_arcs.inl"

void shield_look_reset(void)
{
	shield_arcs_dispose();
	shield_definition_count = 0;
	shield_noise_index = NONE;
	memset(recharges, 0, sizeof(recharges));
}

boolean shield_look_wanted(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static boolean wanted;
	unsigned long changes = config_changes();

	if (read_at != changes)
	{
		read_at = changes;
		wanted = !strcmp(config_string("display.shield_look"), "enhanced");
	}
	return wanted;
}

void shield_look_update(void)
{
	static unsigned long scans;
	unsigned long current_scans;
	/* (bgfx only: OpenGL takes no new looks) */
	boolean enabled = shield_look_wanted() && opence_wire_shield_look_allowed() && halo_ml_renderer_bgfx();

	if (!enabled && !enhanced)
		return;
#ifdef HALO_MODS
	current_scans = port_mods_scans();
#else
	/* (no mods folder: the dedicated server) */
	current_scans = 0;
#endif
	if (enhanced && (!enabled || scans != current_scans))
		shield_look_reset();
	scans = current_scans;
	enhanced = enabled;
}

/* ---------- the stock player shield */

static boolean shield_stock_plasma(struct shield_plasma const *p)
{
	return p->shader.base.type == _shield_shader_type_transparent_plasma &&
		p->intensity_exponent_source == _object_function_reference_b &&
		p->intensity_exponent == 1.f && p->offset_exponent_source == _object_function_reference_b &&
		p->offset_amount == .03f && p->offset_exponent == 2.f &&
		p->perpendicular_alpha == 1.f && p->parallel_alpha == 1.f && p->color_source == 0 &&
		p->perpendicular_color.red == 1.f && p->perpendicular_color.green == .545098f &&
		p->perpendicular_color.blue == .243137f && p->parallel_color.red == .0666667f &&
		p->parallel_color.green == .0666667f && p->parallel_color.blue == 1.f &&
		p->primary_noise_map_animation_period == 2.2f && p->primary_noise_map_scale == 10.f &&
		p->primary_noise_map_animation_direction.i == 2.f && p->primary_noise_map_animation_direction.j == 0.f &&
		p->primary_noise_map_animation_direction.k == -.3f &&
		p->secondary_noise_map_animation_period == 3.f && p->secondary_noise_map_scale == 6.f &&
		p->secondary_noise_map_animation_direction.i == 0.f && p->secondary_noise_map_animation_direction.j == 2.f &&
		p->secondary_noise_map_animation_direction.k == .5f &&
		p->primary_noise_map.index != NONE && p->primary_noise_map.index == p->secondary_noise_map.index;
}

/* the FNV-1a hash of a noise volume's pixels, as the map's file has them */
static uint32_t shield_noise_hash(byte const *pixels, long size)
{
	uint32_t hash = 2166136261u;
	long i;

	for (i = 0; i < size; i++)
		hash = (hash ^ pixels[i]) * 16777619u;
	return hash;
}

/* the hash a stock noise volume has in the format and layout it is in: an
Xbox map's (A8Y8, swizzled), or a Halo PC map's (A8R8G8B8) */
static uint32_t shield_stock_noise_hash(short format, boolean swizzled)
{
	if (format == _shield_bitmap_format_a8y8)
		return swizzled ? 0xf2f70788u : 0;
	if (format == _shield_bitmap_format_a8r8g8b8)
		return swizzled ? 0x18ac1e94u : 0xe7f72da4u;
	return 0;
}

/* A replacement volume can keep every shader field, so the noise is read
and checked too. Player definitions often share one noise map: the last
one checked is remembered. */
static boolean shield_stock_noise(long index)
{
	struct bitmap_group *group;
	struct bitmap_data *bitmap;
	boolean complete = FALSE;
	uint32_t expected;
	byte *pixels;
	long size;

	if (index == shield_noise_index && index != NONE)
		return TRUE;
	if (!tag_index_is_group(index, BITMAP_GROUP_TAG))
		return FALSE;
	group = bitmap_group_get(index);
	if (group->bitmaps.count != 1)
		return FALSE;
	bitmap = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
	if (bitmap->width != 32 || bitmap->height != 32 || bitmap->depth != 32 ||
		bitmap->type != _shield_bitmap_type_3d || bitmap->mipmap_count != 5 || bitmap->pixels_offset < 0 ||
		(bitmap->flags & (FLAG(_shield_bitmap_compressed_bit) | FLAG(_shield_bitmap_palettized_bit) |
			FLAG(_shield_bitmap_linear_bit))))
	{
		return FALSE;
	}
	expected = shield_stock_noise_hash(bitmap->format, TEST_FLAG(bitmap->flags, _shield_bitmap_swizzled_bit));
	if (!expected)
		return FALSE;
	size = bitmap_get_pixel_data_size(bitmap);
	if (size <= 0 || bitmap->pixels_size < size)
		return FALSE;
	/* (a cache read rounds up to the end of a sector) */
	pixels = debug_malloc((unsigned int)((size + 511) & ~511), TRUE, __FILE__, __LINE__);
	if (!pixels)
		return FALSE;
	cache_file_read(index, bitmap->pixels_offset, size, pixels, &complete, TRUE);
	while (!*(volatile boolean *)&complete)
		SwitchToThread();
	CACHE_FILE_READ_SEEN();
	if (complete == TRUE && shield_noise_hash(pixels, size) == expected)
		shield_noise_index = index;
	debug_free(pixels, __FILE__, __LINE__);
	return shield_noise_index == index;
}

static boolean shield_stock_model(long model_index, boolean hands)
{
	struct model *model;
	long i;

	if (!tag_index_is_group(model_index, MODELS_GROUP_TAG))
		return FALSE;
	model = model_definition_get(model_index);
	if (model->shaders.count <= 0 || model->shaders.count > MAXIMUM_SHADERS_PER_MODEL)
		return FALSE;
	for (i = 0; i < model->shaders.count; i++)
	{
		struct shield_model_shader const *reference =
			TAG_BLOCK_GET_ELEMENT(&model->shaders, i, struct shield_model_shader);
		long index = reference->shader.index;
		struct shader *shader;
		word flags;

		if (!tag_index_is_group(index, SHADER_DEFINITION_TAG))
			return FALSE;
		shader = shader_definition_get(index);
		/* (the body's additive generator lights have no counterpart on the
		hands) */
		if (!hands && tag_get_group_tag(index) == 'schi')
		{
			struct shield_transparent const *transparent = (struct shield_transparent const *)(shader + 1);

			if (transparent->flags != FLAG(_shield_shader_transparent_flag_decal_bit) ||
				transparent->first_map_type ||
				transparent->framebuffer_blend_function != _shield_framebuffer_blend_function_add ||
				transparent->framebuffer_fade_mode || transparent->lens_flare.index != NONE ||
				transparent->extra_layers.count || transparent->maps.count != 1)
			{
				return FALSE;
			}
			continue;
		}
		/* (an alpha-blended model decal can be a shell of its own) */
		memcpy(&flags, shader + 1, sizeof(flags));
		if (tag_get_group_tag(index) != 'soso' || TEST_FLAG(flags, _shield_shader_model_alpha_blended_decal_bit))
			return FALSE;
	}
	return TRUE;
}

static boolean shield_stock_definition(long index, long hands_index, struct shield_plasma const *plasma)
{
	struct _object_definition const *definition = &object_definition_get(index)->object;
	struct object_function_definition const *hit;
	long i;

	if (!tag_index_is_group(definition->modifier_shader.index, 'spla') || !shield_stock_plasma(plasma) ||
		definition->model.index == NONE || definition->widgets.count ||
		definition->function_modes[0] != _object_function_recent_shield_damage ||
		definition->function_modes[1] != _object_function_shield_vitality ||
		definition->function_modes[2] || definition->function_modes[3] || definition->functions.count != 2)
	{
		return FALSE;
	}
	hit = TAG_BLOCK_GET_ELEMENT(&definition->functions, 1, struct object_function_definition);
	if (hit->flags || hit->function_type || hit->period != 1.f ||
		hit->scale_function_by_function_index != _object_function_reference_a ||
		hit->map_result_to_transition_function != _transition_function_very_early ||
		hit->wobble_magnitude || hit->square_wave_threshold || hit->step_count ||
		hit->sawtooth_count || hit->add_function_index || hit->scale_result_by_function_index ||
		hit->bounds_mode != _object_function_clip_to_bounds || hit->lower_bound != 0.f || hit->upper_bound != 1.f ||
		hit->turn_off_with_function_index != NONE || hit->scale_by)
	{
		return FALSE;
	}
	if (definition->attachments.count < 0 || definition->attachments.count > MAXIMUM_NUMBER_OF_ATTACHMENTS_PER_OBJECT)
		return FALSE;
	for (i = 0; i < definition->attachments.count; i++)
	{
		struct object_attachment_definition const *attachment =
			TAG_BLOCK_GET_ELEMENT(&definition->attachments, i, struct object_attachment_definition);

		if (attachment->type.group_tag != 'ligh')
			return FALSE;
	}
	return shield_stock_model(definition->model.index, FALSE) && shield_stock_model(hands_index, TRUE) &&
		shield_stock_noise(plasma->primary_noise_map.index);
}

/* whether the unit's definition draws the stock player shield (checked
once for each definition and first-person hands a map has) */
static boolean shield_stock(long definition_index, struct shield_plasma const *plasma)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct game_globals_first_person_interface const *first_person;
	long hands_index;
	short i;

	if (!globals || globals->first_person_interface.count != 1)
		return FALSE;
	first_person = TAG_BLOCK_GET_ELEMENT(&globals->first_person_interface, 0,
		struct game_globals_first_person_interface);
	hands_index = first_person->hands.index;
	if (hands_index == NONE)
		return FALSE;
	for (i = 0; i < shield_definition_count; i++)
	{
		if (shield_definitions[i].definition_index == definition_index &&
			shield_definitions[i].hands_index == hands_index)
		{
			return shield_definitions[i].stock;
		}
	}
	if (i == NUMBEROF(shield_definitions))
		return FALSE;
	shield_definition_count++;
	shield_definitions[i].definition_index = definition_index;
	shield_definitions[i].hands_index = hands_index;
	shield_definitions[i].stock = shield_stock_definition(definition_index, hands_index, plasma);
	return shield_definitions[i].stock;
}

/* ---------- presentation */

static real shield_ease(real value)
{
	value = PIN(value, 0.f, 1.f);
	return value * value * (3.f - 2.f * value);
}

/* how much of the recharge flare to draw: up as the shield starts to
charge, and back down over half a second once it is full */
static real shield_recharge_fade(struct shield_recharge *state, long object_index, real now, real vitality,
	boolean charging)
{
	if (state->object_index != object_index || now < state->seen || now - state->seen > 1.f)
	{
		state->object_index = object_index;
		state->charging = state->retreating = FALSE;
	}
	state->seen = now;
	if (vitality > 0.f && vitality < 1.f && charging)
	{
		state->charging = TRUE;
		state->retreating = FALSE;
		return shield_ease(vitality / .06f);
	}
	if (vitality == 1.f)
	{
		if (state->charging)
		{
			state->charging = FALSE;
			state->retreating = TRUE;
			state->full = now;
		}
		if (state->retreating && now - state->full < .5f)
			return 1.f - shield_ease((now - state->full) * 2.f);
	}
	state->charging = state->retreating = FALSE;
	return 0.f;
}

void shield_look_apply(long object_index, long model_index, real_matrix4x3 const *nodes,
	struct render_model_effect *effect)
{
	struct unit_datum *unit;
	struct shield_plasma *plasma;
	struct shield_recharge *state;
	long player;
	real now, vitality, fade, hit;

	if (!enhanced || !effect->modifier_shader || !effect->modifier_animation.values || !nodes)
		return;
	unit = (struct unit_datum *)object_try_and_get(object_index);
	if (!unit || unit->object.type != _object_type_biped || unit->unit.player_index == NONE)
		return;
	player = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	plasma = (struct shield_plasma *)effect->modifier_shader;
	if (player < 0 || player >= NUMBEROF(recharges) || !shield_stock(unit->definition_index, plasma))
		return;
	state = &recharges[player];
	now = global_frame_parameters.game_time_sec;
	vitality = unit->object.shield_vitality;
	if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || unit->unit.active_camouflage > 0.f ||
		!(now >= 0.f && now < 10000000.f))
	{
		state->charging = state->retreating = FALSE;
		return;
	}
	/* (the overshield has its own rise and strength: the body keeps the
	closer stand-off through it) */
	if (TEST_FLAG(unit->object.damage_flags, _object_shield_over_charging_bit) || vitality > 1.f)
	{
		state->charging = state->retreating = FALSE;
		fade = 0.f;
	}
	else
	{
		fade = shield_recharge_fade(state, object_index, now, vitality,
			TEST_FLAG(unit->object.damage_flags, _object_shield_charging_bit));
		if (vitality <= 0.f && TEST_FLAG(unit->object.damage_flags, _object_shield_depleted_bit))
		{
			shield_arcs_draw(object_index, model_index, nodes,
				(short)(unit->object.node_matrices.size / (short)sizeof(*nodes)), now);
		}
	}

	hit = effect->modifier_animation.values[1];
	if (!fade && !(hit > 0.f))
		return;
	/* (a copy for this frame's draw: the map's textures and the shield's
	own animation values are kept) */
	plasma = rasterizer_memory_alloc(plasma, sizeof(*plasma));
	if (!plasma)
		return;
	effect->modifier_shader = &plasma->shader;
	if (fade > 0.f)
	{
		real progress = shield_ease(vitality);
		real intensity = (.22f + .25f * progress) * fade * (1.f + .75f * (1.f - fade));

		/* (the hit function can be zero all through a recharge) */
		plasma->intensity_exponent_source = 0;
		plasma->perpendicular_alpha = plasma->parallel_alpha = MAX(hit, intensity);
		plasma->offset_exponent = 0.f;
		plasma->offset_amount = .0125f * 1.15f * (.3f + .7f * progress) * fade;
	}
	else
	{
		plasma->offset_amount = .0125f;
		plasma->offset_exponent = .5f;
	}
}
#endif
