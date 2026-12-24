/*
SWEEP.C

tools/test_rd_lower.py's: rd_lower.h's lowering against stub state. Each of
the game's render states, each stage's texture stage states and each of
the lowering's other inputs is set in turn to a run of marker values, from a
state with every enable on; a line names the input and the fields of the
pipeline key, the pixel variant, the draw record and the stages' values
that any marker changed. The render states the rd_ draw hash takes as they
are (the pixel program's words, 0 to D3DRS_PS_MAX - 1) show as
program_words.
*/

#include <stddef.h>
#include <stdio.h>
#include <string.h>
/* (xdk_pdb.h sizes its socket sets by the Xbox's) */
#ifndef FD_SETSIZE
#define FD_SETSIZE 64
#endif
#include "xdk/xdk_pdb.h"
#include "rd_lower.h"

struct lowered
{
	struct rd_pipeline_key key;
	struct rd_pixel_variant variant;
	struct rd_draw_record record;
	struct rd_stage_values stage_values[RD_TEXTURE_STAGES];
	uint32_t program_words[D3DRS_PS_MAX];
};

struct field
{
	char name[64];
	size_t offset, size;
};

static struct field fields[512];
static int field_count;

static void add(const char *name, size_t offset, size_t size)
{
	snprintf(fields[field_count].name, sizeof(fields[field_count].name), "%s", name);
	fields[field_count].offset = offset;
	fields[field_count].size = size;
	field_count++;
}

/* a field, or each element of an array field as name[n] */
static void add_array(const char *prefix, const char *name, size_t offset, size_t size, int count)
{
	char text[64];
	int index;

	if (count == 1)
	{
		snprintf(text, sizeof(text), "%s.%s", prefix, name);
		add(text, offset, size);
		return;
	}
	for (index = 0; index < count; index++)
	{
		snprintf(text, sizeof(text), "%s.%s[%d]", prefix, name, index);
		add(text, offset + index * size, size);
	}
}

#define FIELD(prefix, base, type, member, count) \
	add_array(prefix, #member, offsetof(struct lowered, base) + offsetof(type, member), \
		sizeof(((type *)0)->member) / (count), count)

static void fields_build(void)
{
	char prefix[32];
	int stage;

	FIELD("key", key, struct rd_pipeline_key, primitive, 1);
	FIELD("key", key, struct rd_pipeline_key, cull, 1);
	FIELD("key", key, struct rd_pipeline_key, color_write, 1);
	FIELD("key", key, struct rd_pipeline_key, flags, 1);
	FIELD("key", key, struct rd_pipeline_key, blend_source, 1);
	FIELD("key", key, struct rd_pipeline_key, blend_destination, 1);
	FIELD("key", key, struct rd_pipeline_key, blend_operation, 1);
	FIELD("key", key, struct rd_pipeline_key, line_width, 1);
	FIELD("key", key, struct rd_pipeline_key, alpha_source, 1);
	FIELD("key", key, struct rd_pipeline_key, alpha_destination, 1);
	FIELD("key", key, struct rd_pipeline_key, alpha_operation, 1);
	FIELD("key", key, struct rd_pipeline_key, front_face, 1);
	FIELD("key", key, struct rd_pipeline_key, depth_compare, 1);
	FIELD("key", key, struct rd_pipeline_key, stencil_compare, 1);
	FIELD("key", key, struct rd_pipeline_key, stencil_read_mask, 1);
	FIELD("key", key, struct rd_pipeline_key, stencil_write_mask, 1);
	FIELD("key", key, struct rd_pipeline_key, stencil_operations, 6);
	FIELD("key", key, struct rd_pipeline_key, back_stencil_compare, 1);
	FIELD("key", key, struct rd_pipeline_key, more_flags, 1);
	FIELD("key", key, struct rd_pipeline_key, color_format, RD_COLOR_TARGETS);
	FIELD("key", key, struct rd_pipeline_key, depth_format, 1);
	FIELD("key", key, struct rd_pipeline_key, samples, 1);
	FIELD("key", key, struct rd_pipeline_key, color_count, 1);
	FIELD("variant", variant, struct rd_pixel_variant, alpha_test, 1);
	FIELD("variant", variant, struct rd_pixel_variant, alpha_compare, 1);
	FIELD("variant", variant, struct rd_pixel_variant, fog, 1);
	FIELD("variant", variant, struct rd_pixel_variant, fog_mode, 1);
	FIELD("variant", variant, struct rd_pixel_variant, alpha_kill, RD_TEXTURE_STAGES);
	FIELD("variant", variant, struct rd_pixel_variant, color_sign, RD_TEXTURE_STAGES);
	FIELD("variant", variant, struct rd_pixel_variant, texture_coordinate_index, RD_TEXTURE_STAGES);
	FIELD("variant", variant, struct rd_pixel_variant, color_key_operation, RD_TEXTURE_STAGES);
	FIELD("variant", variant, struct rd_pixel_variant, texture_kind, RD_TEXTURE_STAGES);
	FIELD("variant", variant, struct rd_pixel_variant, texture_modes, 1);
	FIELD("variant", variant, struct rd_pixel_variant, dot_mapping, 1);
	FIELD("variant", variant, struct rd_pixel_variant, input_texture, 1);
	FIELD("variant", variant, struct rd_pixel_variant, extensions, 1);
	FIELD("variant", variant, struct rd_pixel_variant, word_mask, 2);
	FIELD("variant", variant, struct rd_pixel_variant, words, RD_PIXEL_WORDS);
	FIELD("record", record, struct rd_draw_record, vertex_count, 1);
	FIELD("record", record, struct rd_draw_record, index_count, 1);
	FIELD("record", record, struct rd_draw_record, stencil_reference, 1);
	FIELD("record", record, struct rd_draw_record, blend_constant, 1);
	FIELD("record", record, struct rd_draw_record, alpha_reference, 1);
	FIELD("record", record, struct rd_draw_record, fog_color, 1);
	FIELD("record", record, struct rd_draw_record, texture_factor, 1);
	FIELD("record", record, struct rd_draw_record, fog_start, 1);
	FIELD("record", record, struct rd_draw_record, fog_end, 1);
	FIELD("record", record, struct rd_draw_record, fog_density, 1);
	FIELD("record", record, struct rd_draw_record, depth_bias, 1);
	FIELD("record", record, struct rd_draw_record, slope_bias, 1);
	FIELD("record", record, struct rd_draw_record, viewport, 4);
	FIELD("record", record, struct rd_draw_record, scissor, 4);
	FIELD("record", record, struct rd_draw_record, depth_range, 2);
	FIELD("record", record, struct rd_draw_record, scissor_enabled, 1);
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
	{
		size_t sampler = offsetof(struct lowered, record) + offsetof(struct rd_draw_record, samplers) +
			stage * sizeof(struct rd_sampler);
		size_t values = offsetof(struct lowered, stage_values) + stage * sizeof(struct rd_stage_values);

		snprintf(prefix, sizeof(prefix), "record.samplers[%d]", stage);
		add_array(prefix, "address", sampler + offsetof(struct rd_sampler, address), 1, 3);
		add_array(prefix, "magnify", sampler + offsetof(struct rd_sampler, magnify), 1, 1);
		add_array(prefix, "minify", sampler + offsetof(struct rd_sampler, minify), 1, 1);
		add_array(prefix, "mip", sampler + offsetof(struct rd_sampler, mip), 1, 1);
		add_array(prefix, "anisotropy", sampler + offsetof(struct rd_sampler, anisotropy), 1, 1);
		add_array(prefix, "border", sampler + offsetof(struct rd_sampler, border), 4, 1);
		add_array(prefix, "lod_bias", sampler + offsetof(struct rd_sampler, lod_bias), 4, 1);
		add_array(prefix, "top_level", sampler + offsetof(struct rd_sampler, top_level), 4, 1);
		snprintf(prefix, sizeof(prefix), "stage_values[%d]", stage);
		add_array(prefix, "bump_matrix", values + offsetof(struct rd_stage_values, bump_matrix), 4, 4);
		add_array(prefix, "bump_scale", values + offsetof(struct rd_stage_values, bump_scale), 4, 1);
		add_array(prefix, "bump_offset", values + offsetof(struct rd_stage_values, bump_offset), 4, 1);
		add_array(prefix, "color_key_color", values + offsetof(struct rd_stage_values, color_key_color), 4, 1);
	}
	/* (one name for all of them) */
	add("program_words", offsetof(struct lowered, program_words), sizeof(((struct lowered *)0)->program_words));
}

/* as bg_rd_hash_draw lowers a draw: the key without the variant (its own
fields stand for it here) */
static void lower(const struct rd_lower_input *input, struct lowered *out)
{
	memset(out, 0, sizeof(*out));
	rd_lower_pixel_variant(input, &out->variant);
	rd_lower_pipeline_key(input, D3DPT_TRIANGLELIST, NULL, &out->key);
	rd_lower_draw_values(input, 3, 0, &out->record);
	rd_lower_stage_values(input, out->stage_values);
	memcpy(out->program_words, input->render_state, sizeof(out->program_words));
}

static const uint32_t markers[] =
{
	0, 1, 2, 3, 4, 5, 6, 7, 8, 0x80, 0xff,
	/* comparisons, blend factors and operations, stencil operations,
	cull and front face, fill (the Xbox's Direct3D 8 values, OpenGL's) */
	0x200, 0x201, 0x202, 0x203, 0x204, 0x205, 0x206, 0x207,
	0x300, 0x301, 0x302, 0x303, 0x304, 0x305, 0x306, 0x307, 0x308, 0x8001, 0x8002, 0x8003, 0x8004,
	0x8006, 0x8007, 0x8008, 0x800a, 0x800b, 0xf005, 0xf006,
	0x1e00, 0x1e01, 0x1e02, 0x1e03, 0x150a, 0x8507, 0x8508,
	0x900, 0x901, 0x404, 0x405, 0x408, 0x1b00, 0x1b01, 0x1b02,
	/* floats, colors, masks */
	0x3f800000, 0x40000000, 0x40400000, 0xbf800000, 0x12345678, 0x01010101, 0x00010000, 0x01000000,
	0xffffffff,
};

static struct rd_lower_input base;

static void base_build(void)
{
	int stage;

	memset(&base, 0, sizeof(base));
	base.render_state[D3DRS_ALPHATESTENABLE] = 1;
	base.render_state[D3DRS_FOGENABLE] = 1;
	base.render_state[D3DRS_ALPHABLENDENABLE] = 1;
	base.render_state[D3DRS_ZENABLE] = 1;
	base.render_state[D3DRS_STENCILENABLE] = 1;
	base.color_format = D3DFMT_A8R8G8B8;
	base.depth_format = D3DFMT_D24S8;
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
		base.texture_kind[stage] = _rd_texture_2d;
}

/* each marker written through write into a copy of the base; the fields
any of them changed */
static void sweep(const char *name, uint32_t *(*slot)(struct rd_lower_input *, int), int which)
{
	static struct lowered before, after;
	static unsigned char changed[512];
	size_t marker;
	int field, any = 0;

	memset(changed, 0, sizeof(changed));
	lower(&base, &before);
	for (marker = 0; marker < sizeof(markers) / sizeof(markers[0]); marker++)
	{
		struct rd_lower_input input = base;

		*slot(&input, which) = markers[marker];
		lower(&input, &after);
		for (field = 0; field < field_count; field++)
		{
			if (memcmp((const char *)&before + fields[field].offset, (const char *)&after + fields[field].offset,
				fields[field].size))
				changed[field] = 1;
		}
	}
	printf("%s:", name);
	for (field = 0; field < field_count; field++)
	{
		if (changed[field])
		{
			printf("%s%s", any ? "," : " ", fields[field].name);
			any = 1;
		}
	}
	printf("\n");
}

static uint32_t *render_state(struct rd_lower_input *input, int which) { return &input->render_state[which]; }
static uint32_t *stage_state(struct rd_lower_input *input, int which)
{
	return &input->stage_state[which / RD_LOWER_STAGE_STATES][which % RD_LOWER_STAGE_STATES];
}
static uint32_t *other(struct rd_lower_input *input, int which)
{
	uint32_t *slots[] =
	{
		&input->viewport[0], &input->viewport[1], &input->viewport[2], &input->viewport[3],
		(uint32_t *)&input->minimum_z, (uint32_t *)&input->maximum_z, &input->color_format, &input->depth_format,
		&input->texture_kind[0], &input->texture_kind[1], &input->texture_kind[2], &input->texture_kind[3],
		&input->hdr_kind, &input->opensauce_model, &input->opensauce_lightmap, &input->mcc_bump_attenuation,
	};

	return slots[which];
}

int main(void)
{
	static const char *const others[] =
	{
		"viewport.x", "viewport.y", "viewport.width", "viewport.height", "minimum_z", "maximum_z",
		"color_format", "depth_format", "texture_kind[0]", "texture_kind[1]", "texture_kind[2]",
		"texture_kind[3]", "hdr_kind", "opensauce_model", "opensauce_lightmap", "mcc_bump_attenuation",
	};
	char name[32];
	int index, stage;

	fields_build();
	base_build();
	for (index = 0; index < RD_LOWER_RENDER_STATES; index++)
	{
		snprintf(name, sizeof(name), "rs %d", index);
		sweep(name, render_state, index);
	}
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
	{
		for (index = 0; index < RD_LOWER_STAGE_STATES; index++)
		{
			snprintf(name, sizeof(name), "ts%d %d", stage, index);
			sweep(name, stage_state, stage * RD_LOWER_STAGE_STATES + index);
		}
	}
	for (index = 0; index < (int)(sizeof(others) / sizeof(others[0])); index++)
	{
		snprintf(name, sizeof(name), "input %s", others[index]);
		sweep(name, other, index);
	}
	return 0;
}
