/*
RD_LOWER.H

The game's Direct3D 8 state lowered to render_device.h's terms
(docs/renderer/DESIGN.md): the pipeline key, the pixel variant, the values a
draw record holds and the stages' values, from the game's own render and
texture stage states, its primitive, its viewport and targets, and its
content's facts. Never from what a backend made of them: so a calling file
moved onto the interface, which sets the same values through the rd_
setters, lowers to the same.

Used by bgfx's rd_ draw hash (d3d8_bgfx.inl, debug.draw_hash), and by the
host test that sets each input in turn and checks the field it lands in
(tools/test_rd_lower.py). Pure functions of their input: the includer has
the Xbox's Direct3D 8 names (D3DRS_*, D3DTSS_*, D3DFMT_*, D3DFILL_*).
*/

#ifndef RD_LOWER_H
#define RD_LOWER_H

#include <string.h>
#include "rasterizer/render_device.h"

#define RD_LOWER_RENDER_STATES 144 /* D3DRS_MAX */
#define RD_LOWER_STAGE_STATES 32 /* D3DTSS_MAX */
/* a target the game hasn't set */
#define RD_LOWER_NO_TARGET 0xffffffffu

struct rd_lower_input
{
	/* the game's render states and each stage's texture stage states, as
	words */
	uint32_t render_state[RD_LOWER_RENDER_STATES];
	uint32_t stage_state[RD_TEXTURE_STAGES][RD_LOWER_STAGE_STATES];
	/* the game's viewport (D3DVIEWPORT8) */
	uint32_t viewport[4];
	float minimum_z, maximum_z;
	/* its targets' formats (D3DFMT_*, the surfaces' as it made them), or
	RD_LOWER_NO_TARGET */
	uint32_t color_format, depth_format;
	/* the kind of texture bound on each stage (_rd_texture_*) */
	uint32_t texture_kind[RD_TEXTURE_STAGES];
	/* what only the game's code and content know: halo_hdr_draw_kind's bits,
	OpenSauce's model and lightmap bits, MCC's bump attenuation */
	uint32_t hdr_kind, opensauce_model, opensauce_lightmap, mcc_bump_attenuation;
};

static inline float rd_lower_float(uint32_t word)
{
	float value;

	memcpy(&value, &word, sizeof(value));
	return value;
}

/* a target's format as the game made it. Everything but the Xbox's 16-bit
color (R5G6B5, the shadow maps') and its depth formats is drawn as ARGB8:
the game's color targets are A8R8G8B8 or X8R8G8B8, swizzled or linear */
static inline uint8_t rd_lower_target_format(uint32_t format)
{
	if (format == RD_LOWER_NO_TARGET)
		return _rd_target_none;
	switch (format)
	{
	case D3DFMT_R5G6B5:
	case D3DFMT_LIN_R5G6B5:
		return _rd_target_r5g6b5;
	case D3DFMT_D24S8:
	case D3DFMT_LIN_D24S8:
		return _rd_target_depth24_stencil8;
	case D3DFMT_F24S8:
	case D3DFMT_LIN_F24S8:
		return _rd_target_depth24f_stencil8;
	default:
		return _rd_target_argb8;
	}
}

static inline void rd_lower_pixel_variant(const struct rd_lower_input *input, struct rd_pixel_variant *variant)
{
	const uint32_t *rs = input->render_state;
	int stage;

	memset(variant, 0, sizeof(*variant));
	variant->size = RD_SIZE(struct rd_pixel_variant);
	variant->alpha_test = rs[D3DRS_ALPHATESTENABLE] != 0;
	variant->alpha_compare = variant->alpha_test ? rs[D3DRS_ALPHAFUNC] : 0;
	variant->fog = rs[D3DRS_FOGENABLE] != 0;
	variant->fog_mode = variant->fog ? rs[D3DRS_FOGTABLEMODE] : 0;
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
	{
		const uint32_t *ts = input->stage_state[stage];

		variant->alpha_kill[stage] = ts[D3DTSS_ALPHAKILL];
		variant->color_sign[stage] = ts[D3DTSS_COLORSIGN];
		variant->texture_coordinate_index[stage] = ts[D3DTSS_TEXCOORDINDEX];
		variant->color_key_operation[stage] = ts[D3DTSS_COLORKEYOP];
		variant->texture_kind[stage] = input->texture_kind[stage];
	}
	variant->texture_modes = rs[D3DRS_PSTEXTUREMODES];
	variant->dot_mapping = rs[D3DRS_PSDOTMAPPING];
	variant->input_texture = rs[D3DRS_PSINPUTTEXTURE];
	variant->extensions = (input->hdr_kind << RD_EXTENSION_HDR_KIND_SHIFT & RD_EXTENSION_HDR_KIND_MASK) |
		(input->opensauce_model << RD_EXTENSION_OPENSAUCE_MODEL_SHIFT & RD_EXTENSION_OPENSAUCE_MODEL_MASK) |
		(input->opensauce_lightmap << RD_EXTENSION_OPENSAUCE_LIGHTMAP_SHIFT & RD_EXTENSION_OPENSAUCE_LIGHTMAP_MASK) |
		(input->mcc_bump_attenuation ? RD_EXTENSION_MCC_BUMP_ATTENUATION : 0);
	/* (the combiner words go with the pixel program: the game's, as it set
	them, render states 0 to RD_PIXEL_WORDS - 1. The constant words among
	them, RD_PIXEL_CONSTANT_WORD, are never the variant's: they're values
	with each draw, so no word_mask bit is set for them here or anywhere) */
}

/* the key for a draw of primitive type (the game's D3DPRIMITIVETYPE, fans
and quads as they are). The programs are left 0: a session's numbers. The
Xbox's Direct3D 8 has one-sided stencil only, so the back's is the front's;
it blends alpha as it blends color */
static inline void rd_lower_pipeline_key(const struct rd_lower_input *input, uint32_t type, const uint32_t variant[2],
	struct rd_pipeline_key *key)
{
	const uint32_t *rs = input->render_state;
	uint32_t write = rs[D3DRS_COLORWRITEENABLE];
	float line_width = rd_lower_float(rs[D3DRS_LINEWIDTH]);
	int side;

	rd_pipeline_key_clear(key);
	if (variant)
	{
		key->pixel_variant[0] = variant[0];
		key->pixel_variant[1] = variant[1];
	}
	key->primitive = rd_primitive_code(type);
	key->cull = rd_cull_code(rs[D3DRS_CULLMODE]);
	key->front_face = rd_cull_code(rs[D3DRS_FRONTFACE]);
	/* (D3DCOLORWRITEENABLE_RED 1 << 16, GREEN 1 << 8, BLUE 1 << 0, ALPHA
	1 << 24) */
	key->color_write = (uint8_t)((write & (1u << 16) ? 1 : 0) | (write & (1u << 8) ? 2 : 0) | (write & 1u ? 4 : 0) |
		(write & (1u << 24) ? 8 : 0));
	/* (whole pixels) */
	key->line_width = (uint8_t)(line_width >= 1.0f && line_width < 255.0f ? line_width : 1.0f);
	if (rs[D3DRS_ALPHABLENDENABLE])
	{
		key->flags |= _rd_pipeline_blend_bit;
		key->blend_source = key->alpha_source = rd_blend_code(rs[D3DRS_SRCBLEND]);
		key->blend_destination = key->alpha_destination = rd_blend_code(rs[D3DRS_DESTBLEND]);
		key->blend_operation = key->alpha_operation = rd_blend_operation_code(rs[D3DRS_BLENDOP]);
	}
	if (rs[D3DRS_ZENABLE])
	{
		key->flags |= _rd_pipeline_depth_test_bit;
		key->depth_compare = rd_compare_code(rs[D3DRS_ZFUNC]);
	}
	if (rs[D3DRS_ZWRITEENABLE])
		key->flags |= _rd_pipeline_depth_write_bit;
	if (rs[D3DRS_SOLIDOFFSETENABLE])
		key->flags |= _rd_pipeline_depth_bias_bit;
	if (rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME)
		key->flags |= _rd_pipeline_wireframe_bit;
	if (rs[D3DRS_STENCILENABLE])
	{
		key->flags |= _rd_pipeline_stencil_bit;
		key->stencil_compare = key->back_stencil_compare = rd_compare_code(rs[D3DRS_STENCILFUNC]);
		key->stencil_read_mask = (uint8_t)rs[D3DRS_STENCILMASK];
		key->stencil_write_mask = (uint8_t)rs[D3DRS_STENCILWRITEMASK];
		for (side = 0; side < 2; side++)
		{
			key->stencil_operations[side * 3 + 0] = rd_stencil_code(rs[D3DRS_STENCILFAIL]);
			key->stencil_operations[side * 3 + 1] = rd_stencil_code(rs[D3DRS_STENCILZFAIL]);
			key->stencil_operations[side * 3 + 2] = rd_stencil_code(rs[D3DRS_STENCILPASS]);
		}
	}
	/* (the game's targets; alpha to coverage and samples are the port's
	anti-aliasing, a look, not the game's) */
	key->color_format[0] = rd_lower_target_format(input->color_format);
	key->color_count = (uint8_t)(key->color_format[0] != _rd_target_none);
	key->depth_format = rd_lower_target_format(input->depth_format);
}

/* the values a draw record holds besides its key, its handles and its
memory's offsets */
static inline void rd_lower_draw_values(const struct rd_lower_input *input, uint32_t vertex_count, uint32_t index_count,
	struct rd_draw_record *record)
{
	const uint32_t *rs = input->render_state;
	int stage;

	memset(record, 0, sizeof(*record));
	record->vertex_count = vertex_count;
	record->index_count = index_count;
	record->stencil_reference = rs[D3DRS_STENCILREF] & 0xff;
	record->blend_constant = rs[D3DRS_BLENDCOLOR];
	record->alpha_reference = rs[D3DRS_ALPHAREF];
	record->fog_color = rs[D3DRS_FOGCOLOR];
	record->texture_factor = rs[D3DRS_TEXTUREFACTOR];
	record->fog_start = rd_lower_float(rs[D3DRS_FOGSTART]);
	record->fog_end = rd_lower_float(rs[D3DRS_FOGEND]);
	record->fog_density = rd_lower_float(rs[D3DRS_FOGDENSITY]);
	record->depth_bias = rd_lower_float(rs[D3DRS_POLYGONOFFSETZOFFSET]);
	record->slope_bias = rd_lower_float(rs[D3DRS_POLYGONOFFSETZSLOPESCALE]);
	record->viewport[0] = (uint16_t)input->viewport[0];
	record->viewport[1] = (uint16_t)input->viewport[1];
	record->viewport[2] = (uint16_t)input->viewport[2];
	record->viewport[3] = (uint16_t)input->viewport[3];
	record->depth_range[0] = input->minimum_z;
	record->depth_range[1] = input->maximum_z;
	record->query_slot = -1;
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
	{
		const uint32_t *ts = input->stage_state[stage];
		struct rd_sampler *sampler = &record->samplers[stage];

		sampler->size = RD_SIZE(struct rd_sampler);
		sampler->address[0] = (uint8_t)ts[D3DTSS_ADDRESSU];
		sampler->address[1] = (uint8_t)ts[D3DTSS_ADDRESSV];
		sampler->address[2] = (uint8_t)ts[D3DTSS_ADDRESSW];
		sampler->magnify = (uint8_t)ts[D3DTSS_MAGFILTER];
		sampler->minify = (uint8_t)ts[D3DTSS_MINFILTER];
		sampler->mip = (uint8_t)ts[D3DTSS_MIPFILTER];
		sampler->anisotropy = (uint8_t)ts[D3DTSS_MAXANISOTROPY];
		sampler->border = ts[D3DTSS_BORDERCOLOR];
		sampler->lod_bias = rd_lower_float(ts[D3DTSS_MIPMAPLODBIAS]);
		sampler->top_level = ts[D3DTSS_MAXMIPLEVEL];
	}
	record->sampler_count = RD_TEXTURE_STAGES;
}

/* each stage's values that go with a draw (the record's stage values: the
water's bump environment, the color key) */
static inline void rd_lower_stage_values(const struct rd_lower_input *input, struct rd_stage_values values[RD_TEXTURE_STAGES])
{
	int stage;

	memset(values, 0, RD_TEXTURE_STAGES * sizeof(*values));
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
	{
		const uint32_t *ts = input->stage_state[stage];

		values[stage].bump_matrix[0] = rd_lower_float(ts[D3DTSS_BUMPENVMAT00]);
		values[stage].bump_matrix[1] = rd_lower_float(ts[D3DTSS_BUMPENVMAT01]);
		values[stage].bump_matrix[2] = rd_lower_float(ts[D3DTSS_BUMPENVMAT10]);
		values[stage].bump_matrix[3] = rd_lower_float(ts[D3DTSS_BUMPENVMAT11]);
		values[stage].bump_scale = rd_lower_float(ts[D3DTSS_BUMPENVLSCALE]);
		values[stage].bump_offset = rd_lower_float(ts[D3DTSS_BUMPENVLOFFSET]);
		values[stage].color_key_color = ts[D3DTSS_COLORKEYCOLOR];
	}
}

#endif
