/*
STUB_BACKEND.H

A backend of stubs for render_device.h (tools/test_render_device.py), made
from its declarations: every call, doing nothing. Included at the end of
render_device.h as a console's backend header is (RD_BACKEND_HEADER, with
RD_BACKEND_MINOR), its calls static inline (RD_API); or built as ordinary
functions (RD_STUB_FUNCTIONS, RD_API empty). Either way each definition is
checked against the header's declaration.
*/

#ifndef RD_STUB_BACKEND_H
#define RD_STUB_BACKEND_H

_Static_assert(RD_INTERFACE_MAJOR == 1 && RD_INTERFACE_MINOR >= 0, "render_device.h changed: see its history");

RD_API void rd_capabilities_get(struct rd_capabilities *capabilities)
{
	(void)capabilities;
}

RD_API void rd_frame_begin(void)
{
}

RD_API void rd_frame_end(rd_target picture, uint32_t output)
{
	(void)picture; (void)output;
}

RD_API void *rd_frame_alloc(uint32_t bytes, uint32_t *offset)
{
	(void)bytes; (void)offset;
	return NULL;
}

RD_API rd_buffer rd_buffer_make(uint32_t kind, uint32_t use, uint32_t bytes, const void *data)
{
	rd_buffer none = { 0 };

	(void)kind; (void)use; (void)bytes; (void)data;
	return none;
}

RD_API void rd_buffer_update(rd_buffer buffer, uint32_t offset, uint32_t bytes, const void *data)
{
	(void)buffer; (void)offset; (void)bytes; (void)data;
}

RD_API void rd_buffer_free(rd_buffer buffer)
{
	(void)buffer;
}

RD_API int rd_ring_write(rd_buffer ring, uint32_t bytes, struct rd_ring_space *space)
{
	(void)ring; (void)bytes; (void)space;
	return 0;
}

RD_API rd_layout rd_layout_make(const struct rd_vertex_element *elements, uint32_t count)
{
	rd_layout none = { 0 };

	(void)elements; (void)count;
	return none;
}

RD_API rd_texture rd_texture_register(const struct rd_texture_source *source)
{
	rd_texture none = { 0 };

	(void)source;
	return none;
}

RD_API void rd_texture_written(rd_texture texture, uint32_t level, uint32_t first_row, uint32_t last_row)
{
	(void)texture; (void)level; (void)first_row; (void)last_row;
}

RD_API void rd_texture_free(rd_texture texture)
{
	(void)texture;
}

RD_API rd_target rd_target_make(const struct rd_target_description *description)
{
	rd_target none = { 0 };

	(void)description;
	return none;
}

RD_API rd_texture rd_target_texture(rd_target target)
{
	rd_texture none = { 0 };

	(void)target;
	return none;
}

RD_API void rd_target_resolve(rd_target target, const struct rd_resolve *resolve)
{
	(void)target; (void)resolve;
}

RD_API void rd_target_copy(rd_target from, rd_target to, const uint16_t rectangle[4], const uint16_t at[2])
{
	(void)from; (void)to; (void)rectangle; (void)at;
}

RD_API void rd_target_read(rd_target target, const uint16_t rectangle[4], uint32_t slot)
{
	(void)target; (void)rectangle; (void)slot;
}

RD_API int rd_target_read_result(uint32_t slot, void *pixels, uint32_t bytes)
{
	(void)slot; (void)pixels; (void)bytes;
	return 0;
}

RD_API void rd_target_free(rd_target target)
{
	(void)target;
}

RD_API rd_vertex_program rd_vertex_program_make(const struct rd_vertex_program_source *source)
{
	rd_vertex_program none = { 0 };

	(void)source;
	return none;
}

RD_API void rd_vertex_program_free(rd_vertex_program program)
{
	(void)program;
}

RD_API rd_pixel_program rd_pixel_program_make(const uint32_t *words)
{
	rd_pixel_program none = { 0 };

	(void)words;
	return none;
}

RD_API void rd_pixel_program_free(rd_pixel_program program)
{
	(void)program;
}

RD_API void rd_pass_begin(const struct rd_pass_description *description)
{
	(void)description;
}

RD_API void rd_pass_end(void)
{
}

RD_API void rd_clear(uint32_t flags, const uint16_t *rectangles, uint32_t rectangle_count, uint32_t color, float depth, uint32_t stencil)
{
	(void)flags; (void)rectangles; (void)rectangle_count; (void)color; (void)depth; (void)stencil;
}

RD_API void rd_set_viewport(uint16_t x, uint16_t y, uint16_t width, uint16_t height, float minimum_z, float maximum_z)
{
	(void)x; (void)y; (void)width; (void)height; (void)minimum_z; (void)maximum_z;
}

RD_API void rd_set_scissor(int enabled, const uint16_t rectangle[4])
{
	(void)enabled; (void)rectangle;
}

RD_API void rd_post(uint32_t step, rd_target target)
{
	(void)step; (void)target;
}

RD_API void rd_set_vertex_program(rd_vertex_program program)
{
	(void)program;
}

RD_API void rd_set_pixel_program(rd_pixel_program program)
{
	(void)program;
}

RD_API void rd_set_pixel_word(uint32_t word, uint32_t value)
{
	(void)word; (void)value;
}

RD_API void rd_set_layout(rd_layout layout)
{
	(void)layout;
}

RD_API void rd_set_blend(int enabled, uint32_t source, uint32_t destination, uint32_t operation)
{
	(void)enabled; (void)source; (void)destination; (void)operation;
}

RD_API void rd_set_alpha_blend(uint32_t source, uint32_t destination, uint32_t operation)
{
	(void)source; (void)destination; (void)operation;
}

RD_API void rd_set_color_write(uint32_t channels)
{
	(void)channels;
}

RD_API void rd_set_depth(int test, int write, uint32_t compare)
{
	(void)test; (void)write; (void)compare;
}

RD_API void rd_set_depth_bias(int enabled)
{
	(void)enabled;
}

RD_API void rd_set_stencil(int enabled, uint32_t compare, uint32_t read_mask, uint32_t write_mask, uint32_t fail, uint32_t depth_fail, uint32_t pass)
{
	(void)enabled; (void)compare; (void)read_mask; (void)write_mask; (void)fail; (void)depth_fail; (void)pass;
}

RD_API void rd_set_back_stencil(int two_sided, uint32_t compare, uint32_t fail, uint32_t depth_fail, uint32_t pass)
{
	(void)two_sided; (void)compare; (void)fail; (void)depth_fail; (void)pass;
}

RD_API void rd_set_cull(uint32_t cull, uint32_t front_face)
{
	(void)cull; (void)front_face;
}

RD_API void rd_set_fill(uint32_t fill)
{
	(void)fill;
}

RD_API void rd_set_line_width(float width)
{
	(void)width;
}

RD_API void rd_set_alpha_to_coverage(int enabled)
{
	(void)enabled;
}

RD_API void rd_set_alpha_test(int enabled, uint32_t compare, uint32_t reference)
{
	(void)enabled; (void)compare; (void)reference;
}

RD_API void rd_set_fog(int enabled, uint32_t mode, uint32_t color, float start, float end, float density)
{
	(void)enabled; (void)mode; (void)color; (void)start; (void)end; (void)density;
}

RD_API void rd_set_pixel_modes(uint32_t texture_modes, uint32_t dot_mapping, uint32_t input_texture)
{
	(void)texture_modes; (void)dot_mapping; (void)input_texture;
}

RD_API void rd_set_texture_stage(uint32_t stage, const struct rd_texture_stage *texture_stage)
{
	(void)stage; (void)texture_stage;
}

RD_API void rd_set_pixel_extensions(uint32_t extensions)
{
	(void)extensions;
}

RD_API void rd_set_stencil_reference(uint32_t reference)
{
	(void)reference;
}

RD_API void rd_set_blend_constant(uint32_t argb)
{
	(void)argb;
}

RD_API void rd_set_depth_bias_amounts(float constant, float slope)
{
	(void)constant; (void)slope;
}

RD_API void rd_set_texture_factor(uint32_t argb)
{
	(void)argb;
}

RD_API void rd_set_pixel_constants(uint32_t stage, uint32_t constant0, uint32_t constant1)
{
	(void)stage; (void)constant0; (void)constant1;
}

RD_API void rd_set_final_constants(uint32_t constant0, uint32_t constant1)
{
	(void)constant0; (void)constant1;
}

RD_API void rd_set_sampler(uint32_t stage, const struct rd_sampler *sampler)
{
	(void)stage; (void)sampler;
}

RD_API void rd_set_constants(int32_t first, const float *vectors, uint32_t count)
{
	(void)first; (void)vectors; (void)count;
}

RD_API void rd_set_vertex_attribute(uint32_t reg, const float value[4])
{
	(void)reg; (void)value;
}

RD_API void rd_set_streams(const struct rd_stream *streams, uint32_t count)
{
	(void)streams; (void)count;
}

RD_API void rd_set_indices(rd_buffer buffer, uint32_t offset, uint32_t byte_order)
{
	(void)buffer; (void)offset; (void)byte_order;
}

RD_API void rd_draw(uint32_t primitive, uint32_t first_vertex, uint32_t vertex_count)
{
	(void)primitive; (void)first_vertex; (void)vertex_count;
}

RD_API void rd_draw_indexed(uint32_t primitive, uint32_t first_index, uint32_t index_count, uint32_t base_vertex)
{
	(void)primitive; (void)first_index; (void)index_count; (void)base_vertex;
}

RD_API void rd_pipeline_prepare(const struct rd_pipeline_key *key, const struct rd_pixel_variant *variant)
{
	(void)key; (void)variant;
}

RD_API void rd_query_begin(uint32_t slot)
{
	(void)slot;
}

RD_API void rd_query_end(uint32_t slot)
{
	(void)slot;
}

RD_API int rd_query_result(uint32_t slot, uint32_t *samples)
{
	(void)slot; (void)samples;
	return 0;
}

RD_API void rd_timer_begin(uint32_t slot)
{
	(void)slot;
}

RD_API void rd_timer_end(uint32_t slot)
{
	(void)slot;
}

RD_API int rd_timer_result(uint32_t slot, uint32_t *microseconds)
{
	(void)slot; (void)microseconds;
	return 0;
}

RD_API void rd_marker_push(const char *name)
{
	(void)name;
}

RD_API void rd_marker_pop(void)
{
}

#if RD_BACKEND_MINOR >= 1
RD_API void rd_set_sampler_parts(uint32_t stage, uint32_t parts, const struct rd_sampler *sampler)
{
	(void)stage; (void)parts; (void)sampler;
}
#endif

#if RD_BACKEND_MINOR >= 2
RD_API void rd_set_cull_parts(uint32_t parts, uint32_t cull, uint32_t front_face)
{
	(void)parts; (void)cull; (void)front_face;
}
#endif

#if RD_BACKEND_MINOR >= 2
RD_API void rd_set_depth_parts(uint32_t parts, int test, int write, uint32_t compare)
{
	(void)parts; (void)test; (void)write; (void)compare;
}
#endif

#if RD_BACKEND_MINOR >= 2
RD_API void rd_set_blend_parts(uint32_t parts, int enabled, uint32_t source, uint32_t destination, uint32_t operation)
{
	(void)parts; (void)enabled; (void)source; (void)destination; (void)operation;
}
#endif

#if RD_BACKEND_MINOR >= 2
RD_API void rd_set_texture_stage_parts(uint32_t stage, uint32_t parts, const struct rd_texture_stage *texture_stage)
{
	(void)stage; (void)parts; (void)texture_stage;
}
#endif

#if RD_BACKEND_MINOR >= 3
RD_API int rd_texture_map(rd_texture texture, uint32_t kind, uint32_t face, uint32_t level, struct rd_texture_mapping *mapping)
{
	(void)texture; (void)kind; (void)face; (void)level; (void)mapping;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 3
RD_API int rd_texture_unmap(rd_texture texture, uint32_t kind, uint32_t face, uint32_t level)
{
	(void)texture; (void)kind; (void)face; (void)level;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 4
RD_API void rd_set_alpha_test_parts(uint32_t parts, int enabled, uint32_t compare, uint32_t reference)
{
	(void)parts; (void)enabled; (void)compare; (void)reference;
}
#endif

#if RD_BACKEND_MINOR >= 5
RD_API int rd_buffer_map(rd_buffer buffer, uint32_t use, uint32_t offset, uint32_t bytes, void **data)
{
	(void)buffer; (void)use; (void)offset; (void)bytes; (void)data;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 5
RD_API int rd_buffer_unmap(rd_buffer buffer, uint32_t use)
{
	(void)buffer; (void)use;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 6
RD_API void rd_set_z_bias(uint32_t bias)
{
	(void)bias;
}
#endif

#if RD_BACKEND_MINOR >= 7
RD_API int rd_query_finish(uint32_t slot)
{
	(void)slot;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 7
RD_API int rd_query_poll(uint32_t slot, uint32_t *samples, uint32_t *test)
{
	(void)slot; (void)samples; (void)test;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 8
RD_API rd_buffer rd_buffer_register(uint32_t use, void *memory, uint32_t bytes)
{
	rd_buffer none = { 0 };

	(void)use; (void)memory; (void)bytes;
	return none;
}
#endif

#if RD_BACKEND_MINOR >= 8
RD_API int rd_buffer_map_as(rd_buffer buffer, uint32_t use, uint32_t offset, uint32_t bytes, uint32_t how, void **data)
{
	(void)buffer; (void)use; (void)offset; (void)bytes; (void)how; (void)data;
	return 0;
}
#endif

#if RD_BACKEND_MINOR >= 8
RD_API void rd_set_vertex_attribute_as(uint32_t reg, uint32_t format, const void *value)
{
	(void)reg; (void)format; (void)value;
}
#endif

#endif
