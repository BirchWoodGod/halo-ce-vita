/*
CONTRACT.C

render_device.h's contract, the same on every target a backend is built for
(tools/test_render_device.py builds this for several; made by
tools/tests/render_device/make_contract.py from the header, then kept):

- the layouts of every structure without pointers: a record, key or
  description a backend writes on one target is read alike on another;
  those that hold pointers (rd_texture_source, rd_vertex_program_source,
  rd_ring_space: never recorded) differ between 32- and 64-bit targets, and
  only their fields before the first pointer are pinned;
- the value of every list and constant: a backend's tables stay right, and
  a value moved is a major version (RD_INTERFACE_MAJOR);
- every call (calls.inc), so that a backend missing one, or defining one in
  another form, fails here (the test also checks every declared call is
  used).
*/

#include <stddef.h>
#include "rasterizer/render_device.h"

#ifdef RD_STUB_FUNCTIONS
#include "stub_backend.h"
#endif

#define RD_CHECK(condition, what) _Static_assert(condition, what)
#define RD_LAYOUT_SIZE(type, bytes) RD_CHECK(sizeof(type) == (bytes), #type "'s size")
#define RD_AT(type, field, at) RD_CHECK(offsetof(type, field) == (at), #type "." #field "'s place")
#define RD_VALUE(name, value) RD_CHECK((name) == (value), #name "'s value")

/* ---------- versions */

RD_CHECK(RD_INTERFACE_MAJOR == 1, "the major version this contract is for");
RD_CHECK(RD_INTERFACE_MINOR == 9, "the minor version this contract is for");

/* ---------- layouts */

RD_LAYOUT_SIZE(rd_buffer, 4);
RD_LAYOUT_SIZE(rd_texture, 4);
RD_LAYOUT_SIZE(rd_target, 4);
RD_LAYOUT_SIZE(rd_vertex_program, 4);
RD_LAYOUT_SIZE(rd_pixel_program, 4);
RD_LAYOUT_SIZE(rd_pipeline, 4);
RD_LAYOUT_SIZE(rd_layout, 4);

RD_LAYOUT_SIZE(struct rd_capabilities, 28);
RD_AT(struct rd_capabilities, size, 0);
RD_AT(struct rd_capabilities, flags, 4);
RD_AT(struct rd_capabilities, maximum_samples, 8);
RD_AT(struct rd_capabilities, maximum_color_targets, 12);
RD_AT(struct rd_capabilities, maximum_texture_size, 16);
RD_AT(struct rd_capabilities, query_slots, 20);
RD_AT(struct rd_capabilities, frame_memory, 24);
RD_LAYOUT_SIZE(struct rd_vertex_element, 8);
RD_AT(struct rd_vertex_element, reg, 0);
RD_AT(struct rd_vertex_element, stream, 1);
RD_AT(struct rd_vertex_element, format, 2);
RD_AT(struct rd_vertex_element, flags, 3);
RD_AT(struct rd_vertex_element, offset, 4);
RD_LAYOUT_SIZE(struct rd_stream, 12);
RD_AT(struct rd_stream, buffer, 0);
RD_AT(struct rd_stream, offset, 4);
RD_AT(struct rd_stream, stride, 8);
RD_AT(struct rd_stream, byte_order, 10);
RD_AT(struct rd_texture_source, size, 0);
RD_AT(struct rd_texture_source, format, 4);
RD_AT(struct rd_texture_source, layout, 8);
RD_AT(struct rd_texture_source, kind, 12);
RD_AT(struct rd_texture_source, width, 16);
RD_AT(struct rd_texture_source, height, 20);
RD_AT(struct rd_texture_source, depth, 24);
RD_AT(struct rd_texture_source, levels, 28);
RD_AT(struct rd_texture_source, pitch, 32);
RD_AT(struct rd_texture_mapping, size, 0);
RD_AT(struct rd_texture_mapping, row_bytes, 4);
RD_AT(struct rd_texture_mapping, slice_bytes, 8);
RD_LAYOUT_SIZE(struct rd_target_description, 28);
RD_AT(struct rd_target_description, size, 0);
RD_AT(struct rd_target_description, format, 4);
RD_AT(struct rd_target_description, width, 8);
RD_AT(struct rd_target_description, height, 12);
RD_AT(struct rd_target_description, samples, 16);
RD_AT(struct rd_target_description, flags, 20);
RD_AT(struct rd_target_description, levels, 24);
RD_LAYOUT_SIZE(struct rd_pass_description, 56);
RD_AT(struct rd_pass_description, size, 0);
RD_AT(struct rd_pass_description, color, 4);
RD_AT(struct rd_pass_description, depth, 20);
RD_AT(struct rd_pass_description, color_level, 24);
RD_AT(struct rd_pass_description, depth_level, 28);
RD_AT(struct rd_pass_description, color_load, 32);
RD_AT(struct rd_pass_description, color_store, 36);
RD_AT(struct rd_pass_description, depth_load, 40);
RD_AT(struct rd_pass_description, depth_store, 41);
RD_AT(struct rd_pass_description, clear_color, 44);
RD_AT(struct rd_pass_description, clear_depth, 48);
RD_AT(struct rd_pass_description, clear_stencil, 52);
RD_LAYOUT_SIZE(struct rd_resolve, 40);
RD_AT(struct rd_resolve, size, 0);
RD_AT(struct rd_resolve, rectangle, 4);
RD_AT(struct rd_resolve, at, 12);
RD_AT(struct rd_resolve, texture, 16);
RD_AT(struct rd_resolve, level, 20);
RD_AT(struct rd_resolve, clear_flags, 24);
RD_AT(struct rd_resolve, clear_color, 28);
RD_AT(struct rd_resolve, clear_depth, 32);
RD_AT(struct rd_resolve, clear_stencil, 36);
RD_AT(struct rd_vertex_program_source, size, 0);
RD_LAYOUT_SIZE(struct rd_pixel_variant, 352);
RD_AT(struct rd_pixel_variant, size, 0);
RD_AT(struct rd_pixel_variant, alpha_test, 4);
RD_AT(struct rd_pixel_variant, alpha_compare, 8);
RD_AT(struct rd_pixel_variant, fog, 12);
RD_AT(struct rd_pixel_variant, fog_mode, 16);
RD_AT(struct rd_pixel_variant, alpha_kill, 20);
RD_AT(struct rd_pixel_variant, color_sign, 36);
RD_AT(struct rd_pixel_variant, texture_coordinate_index, 52);
RD_AT(struct rd_pixel_variant, color_key_operation, 68);
RD_AT(struct rd_pixel_variant, texture_kind, 84);
RD_AT(struct rd_pixel_variant, texture_modes, 100);
RD_AT(struct rd_pixel_variant, dot_mapping, 104);
RD_AT(struct rd_pixel_variant, input_texture, 108);
RD_AT(struct rd_pixel_variant, extensions, 112);
RD_AT(struct rd_pixel_variant, word_mask, 116);
RD_AT(struct rd_pixel_variant, words, 124);
RD_LAYOUT_SIZE(struct rd_pipeline_key, 56);
RD_AT(struct rd_pipeline_key, vertex_program, 0);
RD_AT(struct rd_pipeline_key, pixel_program, 4);
RD_AT(struct rd_pipeline_key, pixel_variant, 8);
RD_AT(struct rd_pipeline_key, layout, 16);
RD_AT(struct rd_pipeline_key, primitive, 20);
RD_AT(struct rd_pipeline_key, cull, 21);
RD_AT(struct rd_pipeline_key, color_write, 22);
RD_AT(struct rd_pipeline_key, flags, 23);
RD_AT(struct rd_pipeline_key, blend_source, 24);
RD_AT(struct rd_pipeline_key, blend_destination, 25);
RD_AT(struct rd_pipeline_key, blend_operation, 26);
RD_AT(struct rd_pipeline_key, line_width, 27);
RD_AT(struct rd_pipeline_key, alpha_source, 28);
RD_AT(struct rd_pipeline_key, alpha_destination, 29);
RD_AT(struct rd_pipeline_key, alpha_operation, 30);
RD_AT(struct rd_pipeline_key, front_face, 31);
RD_AT(struct rd_pipeline_key, depth_compare, 32);
RD_AT(struct rd_pipeline_key, stencil_compare, 33);
RD_AT(struct rd_pipeline_key, stencil_read_mask, 34);
RD_AT(struct rd_pipeline_key, stencil_write_mask, 35);
RD_AT(struct rd_pipeline_key, stencil_operations, 36);
RD_AT(struct rd_pipeline_key, back_stencil_compare, 42);
RD_AT(struct rd_pipeline_key, more_flags, 43);
RD_AT(struct rd_pipeline_key, color_format, 44);
RD_AT(struct rd_pipeline_key, depth_format, 48);
RD_AT(struct rd_pipeline_key, samples, 49);
RD_AT(struct rd_pipeline_key, color_count, 50);
RD_LAYOUT_SIZE(struct rd_sampler, 28);
RD_AT(struct rd_sampler, size, 0);
RD_AT(struct rd_sampler, texture, 4);
RD_AT(struct rd_sampler, address, 8);
RD_AT(struct rd_sampler, magnify, 11);
RD_AT(struct rd_sampler, minify, 12);
RD_AT(struct rd_sampler, mip, 13);
RD_AT(struct rd_sampler, anisotropy, 14);
RD_AT(struct rd_sampler, border, 16);
RD_AT(struct rd_sampler, lod_bias, 20);
RD_AT(struct rd_sampler, top_level, 24);
RD_LAYOUT_SIZE(struct rd_texture_stage, 48);
RD_AT(struct rd_texture_stage, size, 0);
RD_AT(struct rd_texture_stage, alpha_kill, 4);
RD_AT(struct rd_texture_stage, color_key_operation, 8);
RD_AT(struct rd_texture_stage, color_key_color, 12);
RD_AT(struct rd_texture_stage, color_sign, 16);
RD_AT(struct rd_texture_stage, texture_coordinate_index, 20);
RD_AT(struct rd_texture_stage, bump_matrix, 24);
RD_AT(struct rd_texture_stage, bump_scale, 40);
RD_AT(struct rd_texture_stage, bump_offset, 44);
RD_LAYOUT_SIZE(struct rd_command, 8);
RD_AT(struct rd_command, kind, 0);
RD_AT(struct rd_command, index, 4);
RD_LAYOUT_SIZE(struct rd_clear_record, 32);
RD_AT(struct rd_clear_record, flags, 0);
RD_AT(struct rd_clear_record, color, 4);
RD_AT(struct rd_clear_record, stencil, 8);
RD_AT(struct rd_clear_record, depth, 12);
RD_AT(struct rd_clear_record, rectangles_offset, 16);
RD_AT(struct rd_clear_record, rectangle_count, 20);
RD_AT(struct rd_clear_record, viewport, 24);
RD_LAYOUT_SIZE(struct rd_resolve_record, 44);
RD_AT(struct rd_resolve_record, target, 0);
RD_AT(struct rd_resolve_record, resolve, 4);
RD_LAYOUT_SIZE(struct rd_copy_record, 20);
RD_AT(struct rd_copy_record, from, 0);
RD_AT(struct rd_copy_record, to, 4);
RD_AT(struct rd_copy_record, rectangle, 8);
RD_AT(struct rd_copy_record, at, 16);
RD_LAYOUT_SIZE(struct rd_post_record, 8);
RD_AT(struct rd_post_record, step, 0);
RD_AT(struct rd_post_record, target, 4);
RD_LAYOUT_SIZE(struct rd_stage_values, 28);
RD_AT(struct rd_stage_values, bump_matrix, 0);
RD_AT(struct rd_stage_values, bump_scale, 16);
RD_AT(struct rd_stage_values, bump_offset, 20);
RD_AT(struct rd_stage_values, color_key_color, 24);
RD_LAYOUT_SIZE(struct rd_draw_record, 292);
RD_AT(struct rd_draw_record, pipeline, 0);
RD_AT(struct rd_draw_record, indices, 4);
RD_AT(struct rd_draw_record, indices_offset, 8);
RD_AT(struct rd_draw_record, index_count, 12);
RD_AT(struct rd_draw_record, first_vertex, 16);
RD_AT(struct rd_draw_record, vertex_count, 20);
RD_AT(struct rd_draw_record, base_vertex, 24);
RD_AT(struct rd_draw_record, vertex_constants_offset, 28);
RD_AT(struct rd_draw_record, vertex_constants_count, 32);
RD_AT(struct rd_draw_record, first_vertex_constant, 36);
RD_AT(struct rd_draw_record, pixel_constants_offset, 40);
RD_AT(struct rd_draw_record, pixel_constants_count, 44);
RD_AT(struct rd_draw_record, attributes_offset, 48);
RD_AT(struct rd_draw_record, attribute_mask, 52);
RD_AT(struct rd_draw_record, pass, 54);
RD_AT(struct rd_draw_record, stencil_reference, 56);
RD_AT(struct rd_draw_record, blend_constant, 60);
RD_AT(struct rd_draw_record, alpha_reference, 64);
RD_AT(struct rd_draw_record, fog_color, 68);
RD_AT(struct rd_draw_record, texture_factor, 72);
RD_AT(struct rd_draw_record, fog_start, 76);
RD_AT(struct rd_draw_record, fog_end, 80);
RD_AT(struct rd_draw_record, fog_density, 84);
RD_AT(struct rd_draw_record, depth_bias, 88);
RD_AT(struct rd_draw_record, slope_bias, 92);
RD_AT(struct rd_draw_record, viewport, 96);
RD_AT(struct rd_draw_record, scissor, 104);
RD_AT(struct rd_draw_record, depth_range, 112);
RD_AT(struct rd_draw_record, query_slot, 120);
RD_AT(struct rd_draw_record, stream_count, 122);
RD_AT(struct rd_draw_record, sampler_count, 123);
RD_AT(struct rd_draw_record, index_byte_order, 124);
RD_AT(struct rd_draw_record, scissor_enabled, 125);
RD_AT(struct rd_draw_record, stage_values_offset, 128);
RD_AT(struct rd_draw_record, streams, 132);
RD_AT(struct rd_draw_record, samplers, 180);

/* ---------- values (every list's, and the constants') */

RD_VALUE(_rd_capability_two_sided_stencil_bit, 1 << 0);
RD_VALUE(_rd_capability_target_read_bit, 1 << 1);
RD_VALUE(_rd_capability_wide_targets_bit, 1 << 2);
RD_VALUE(_rd_capability_timers_bit, 1 << 3);
RD_VALUE(_rd_capability_compute_bit, 1 << 4);
RD_VALUE(_rd_capability_bc7_bit, 1 << 5);
RD_VALUE(_rd_capability_xbox_target_formats_bit, 1 << 6);
RD_VALUE(_rd_capability_records_bit, 1 << 7);
RD_VALUE(_rd_buffer_static, 0);
RD_VALUE(_rd_buffer_ring, 1);
RD_VALUE(NUMBER_OF_RD_BUFFER_KINDS, 2);
RD_VALUE(_rd_buffer_vertices, 0);
RD_VALUE(_rd_buffer_indices16, 1);
RD_VALUE(NUMBER_OF_RD_BUFFER_USES, 2);
RD_VALUE(_rd_map_discard, 0);
RD_VALUE(_rd_map_no_overwrite, 0x80);
RD_VALUE(_rd_vertex_none, 0);
RD_VALUE(_rd_vertex_float1, 1);
RD_VALUE(_rd_vertex_float2, 2);
RD_VALUE(_rd_vertex_float3, 3);
RD_VALUE(_rd_vertex_float4, 4);
RD_VALUE(_rd_vertex_color, 5);
RD_VALUE(_rd_vertex_short2, 6);
RD_VALUE(_rd_vertex_short4, 7);
RD_VALUE(_rd_vertex_short2n, 8);
RD_VALUE(_rd_vertex_short4n, 9);
RD_VALUE(_rd_vertex_ubyte4n, 10);
RD_VALUE(_rd_vertex_normpacked3, 11);
RD_VALUE(_rd_vertex_ubyte3n, 12);
RD_VALUE(_rd_vertex_short1, 13);
RD_VALUE(_rd_vertex_ubyte2n, 14);
RD_VALUE(_rd_vertex_short1n, 15);
RD_VALUE(NUMBER_OF_RD_VERTEX_FORMATS, 16);
RD_VALUE(_rd_vertex_element_held_bit, 1 << 0);
RD_VALUE(_rd_texture_2d, 0);
RD_VALUE(_rd_texture_cube, 1);
RD_VALUE(_rd_texture_volume, 2);
RD_VALUE(NUMBER_OF_RD_TEXTURE_KINDS, 3);
RD_VALUE(_rd_texture_swizzled_bit, 1 << 0);
RD_VALUE(_rd_texture_linear_bit, 1 << 1);
RD_VALUE(_rd_texture_pc_layout_bit, 1 << 2);
RD_VALUE(_rd_texture_little_endian_bit, 1 << 3);
RD_VALUE(_rd_texture_pc_multipurpose_bit, 1 << 4);
RD_VALUE(_rd_texture_pc_meter_bit, 1 << 5);
RD_VALUE(_rd_texture_format_bc7, 18);
RD_VALUE(NUMBER_OF_RD_TEXTURE_FORMATS, 19);
RD_VALUE(_rd_cube_face_positive_x, 0);
RD_VALUE(_rd_cube_face_negative_x, 1);
RD_VALUE(_rd_cube_face_positive_y, 2);
RD_VALUE(_rd_cube_face_negative_y, 3);
RD_VALUE(_rd_cube_face_positive_z, 4);
RD_VALUE(_rd_cube_face_negative_z, 5);
RD_VALUE(NUMBER_OF_RD_CUBE_FACES, 6);
RD_VALUE(_rd_target_none, 0);
RD_VALUE(_rd_target_argb8, 1);
RD_VALUE(_rd_target_rgba16f, 2);
RD_VALUE(_rd_target_depth24_stencil8, 3);
RD_VALUE(_rd_target_r5g6b5, 4);
RD_VALUE(_rd_target_depth24f_stencil8, 5);
RD_VALUE(NUMBER_OF_RD_TARGET_FORMATS, 6);
RD_VALUE(_rd_target_readable_bit, 1 << 0);
RD_VALUE(_rd_target_shown_bit, 1 << 1);
RD_VALUE(_rd_target_linear_bit, 1 << 2);
RD_VALUE(_rd_load_keep, 0);
RD_VALUE(_rd_load_clear, 1);
RD_VALUE(_rd_load_any, 2);
RD_VALUE(_rd_store_keep, 0);
RD_VALUE(_rd_store_discard, 1);
RD_VALUE(_rd_output_sdr, 0);
RD_VALUE(_rd_output_hdr10, 1);
RD_VALUE(_rd_output_scrgb, 2);
RD_VALUE(_rd_compare_never, 0x200);
RD_VALUE(_rd_compare_less, 0x201);
RD_VALUE(_rd_compare_equal, 0x202);
RD_VALUE(_rd_compare_less_equal, 0x203);
RD_VALUE(_rd_compare_greater, 0x204);
RD_VALUE(_rd_compare_not_equal, 0x205);
RD_VALUE(_rd_compare_greater_equal, 0x206);
RD_VALUE(_rd_compare_always, 0x207);
RD_VALUE(_rd_blend_zero, 0);
RD_VALUE(_rd_blend_one, 1);
RD_VALUE(_rd_blend_source_color, 0x300);
RD_VALUE(_rd_blend_inverse_source_color, 0x301);
RD_VALUE(_rd_blend_source_alpha, 0x302);
RD_VALUE(_rd_blend_inverse_source_alpha, 0x303);
RD_VALUE(_rd_blend_destination_alpha, 0x304);
RD_VALUE(_rd_blend_inverse_destination_alpha, 0x305);
RD_VALUE(_rd_blend_destination_color, 0x306);
RD_VALUE(_rd_blend_inverse_destination_color, 0x307);
RD_VALUE(_rd_blend_source_alpha_saturate, 0x308);
RD_VALUE(_rd_blend_constant_color, 0x8001);
RD_VALUE(_rd_blend_inverse_constant_color, 0x8002);
RD_VALUE(_rd_blend_constant_alpha, 0x8003);
RD_VALUE(_rd_blend_inverse_constant_alpha, 0x8004);
RD_VALUE(_rd_blend_add, 0x8006);
RD_VALUE(_rd_blend_minimum, 0x8007);
RD_VALUE(_rd_blend_maximum, 0x8008);
RD_VALUE(_rd_blend_subtract, 0x800a);
RD_VALUE(_rd_blend_reverse_subtract, 0x800b);
RD_VALUE(_rd_stencil_zero, 0);
RD_VALUE(_rd_stencil_invert, 0x150a);
RD_VALUE(_rd_stencil_keep, 0x1e00);
RD_VALUE(_rd_stencil_replace, 0x1e01);
RD_VALUE(_rd_stencil_increment_saturate, 0x1e02);
RD_VALUE(_rd_stencil_decrement_saturate, 0x1e03);
RD_VALUE(_rd_stencil_increment, 0x8507);
RD_VALUE(_rd_stencil_decrement, 0x8508);
RD_VALUE(_rd_cull_none, 0);
RD_VALUE(_rd_cull_clockwise, 0x900);
RD_VALUE(_rd_cull_counterclockwise, 0x901);
RD_VALUE(_rd_fill_point, 0x1b00);
RD_VALUE(_rd_fill_wireframe, 0x1b01);
RD_VALUE(_rd_fill_solid, 0x1b02);
RD_VALUE(_rd_fog_none, 0);
RD_VALUE(_rd_fog_exponential, 1);
RD_VALUE(_rd_fog_exponential_squared, 2);
RD_VALUE(_rd_fog_linear, 3);
RD_VALUE(_rd_primitive_points, 1);
RD_VALUE(_rd_primitive_lines, 2);
RD_VALUE(_rd_primitive_line_strip, 4);
RD_VALUE(_rd_primitive_triangles, 5);
RD_VALUE(_rd_primitive_triangle_strip, 6);
RD_VALUE(_rd_primitive_triangle_fan, 7);
RD_VALUE(_rd_primitive_quads, 8);
RD_VALUE(_rd_pipeline_blend_bit, 1 << 0);
RD_VALUE(_rd_pipeline_depth_test_bit, 1 << 1);
RD_VALUE(_rd_pipeline_depth_write_bit, 1 << 2);
RD_VALUE(_rd_pipeline_stencil_bit, 1 << 3);
RD_VALUE(_rd_pipeline_two_sided_stencil_bit, 1 << 4);
RD_VALUE(_rd_pipeline_wireframe_bit, 1 << 5);
RD_VALUE(_rd_pipeline_alpha_to_coverage_bit, 1 << 6);
RD_VALUE(_rd_pipeline_depth_bias_bit, 1 << 7);
RD_VALUE(_rd_address_wrap, 1);
RD_VALUE(_rd_address_mirror, 2);
RD_VALUE(_rd_address_clamp, 3);
RD_VALUE(_rd_address_border, 4);
RD_VALUE(_rd_address_clamp_to_edge, 5);
RD_VALUE(_rd_filter_none, 0);
RD_VALUE(_rd_filter_point, 1);
RD_VALUE(_rd_filter_linear, 2);
RD_VALUE(_rd_filter_anisotropic, 3);
RD_VALUE(_rd_filter_quincunx, 4);
RD_VALUE(_rd_filter_gaussian_cubic, 5);
RD_VALUE(_rd_sampler_texture_bit, 1 << 0);
RD_VALUE(_rd_sampler_address_u_bit, 1 << 1);
RD_VALUE(_rd_sampler_address_v_bit, 1 << 2);
RD_VALUE(_rd_sampler_address_w_bit, 1 << 3);
RD_VALUE(_rd_sampler_magnify_bit, 1 << 4);
RD_VALUE(_rd_sampler_minify_bit, 1 << 5);
RD_VALUE(_rd_sampler_mip_bit, 1 << 6);
RD_VALUE(_rd_sampler_anisotropy_bit, 1 << 7);
RD_VALUE(_rd_sampler_border_bit, 1 << 8);
RD_VALUE(_rd_sampler_lod_bias_bit, 1 << 9);
RD_VALUE(_rd_sampler_top_level_bit, 1 << 10);
RD_VALUE(_rd_sampler_all, 0x7ff);
RD_VALUE(_rd_cull_mode_bit, 1 << 0);
RD_VALUE(_rd_cull_front_face_bit, 1 << 1);
RD_VALUE(_rd_depth_test_bit, 1 << 0);
RD_VALUE(_rd_depth_write_bit, 1 << 1);
RD_VALUE(_rd_depth_compare_bit, 1 << 2);
RD_VALUE(_rd_blend_enable_bit, 1 << 0);
RD_VALUE(_rd_blend_source_bit, 1 << 1);
RD_VALUE(_rd_blend_destination_bit, 1 << 2);
RD_VALUE(_rd_blend_operation_bit, 1 << 3);
RD_VALUE(_rd_stage_alpha_kill_bit, 1 << 0);
RD_VALUE(_rd_stage_color_key_operation_bit, 1 << 1);
RD_VALUE(_rd_stage_color_key_color_bit, 1 << 2);
RD_VALUE(_rd_stage_color_sign_bit, 1 << 3);
RD_VALUE(_rd_stage_texture_coordinate_index_bit, 1 << 4);
RD_VALUE(_rd_stage_bump_matrix_bit, 1 << 5);
RD_VALUE(_rd_stage_bump_scale_bit, 1 << 6);
RD_VALUE(_rd_stage_bump_offset_bit, 1 << 7);
RD_VALUE(_rd_stage_all, 0xff);
RD_VALUE(_rd_alpha_test_enable_bit, 1 << 0);
RD_VALUE(_rd_alpha_test_compare_bit, 1 << 1);
RD_VALUE(_rd_alpha_test_reference_bit, 1 << 2);
RD_VALUE(_rd_command_pass_begin, 0);
RD_VALUE(_rd_command_pass_end, 1);
RD_VALUE(_rd_command_clear, 2);
RD_VALUE(_rd_command_resolve, 3);
RD_VALUE(_rd_command_copy, 4);
RD_VALUE(_rd_command_query_begin, 5);
RD_VALUE(_rd_command_query_end, 6);
RD_VALUE(_rd_command_timer_begin, 7);
RD_VALUE(_rd_command_timer_end, 8);
RD_VALUE(_rd_command_post, 9);
RD_VALUE(_rd_command_marker_push, 10);
RD_VALUE(_rd_command_marker_pop, 11);
RD_VALUE(_rd_command_draw, 12);
RD_VALUE(NUMBER_OF_RD_COMMANDS, 13);
RD_VALUE(_rd_post_view_done, 0);
RD_VALUE(_rd_post_frame_done, 1);
RD_VALUE(NUMBER_OF_RD_POSTS, 2);

RD_VALUE(RD_INTERFACE_MAJOR, 1);
RD_VALUE(RD_INTERFACE_MINOR, 9);
RD_VALUE(RD_FRAMES_IN_FLIGHT, 2);
RD_VALUE(RD_LITTLE_ENDIAN, 1);
RD_VALUE(RD_FRAME_MEMORY, 0xffffffffu);
RD_VALUE(RD_NO_OFFSET, 0xffffffffu);
RD_VALUE(RD_VERTEX_STREAMS, 16);
RD_VALUE(RD_VERTEX_REGISTERS, 16);
RD_VALUE(RD_PALETTE_LEVEL, 0xffffffffu);
RD_VALUE(RD_COLOR_TARGETS, 4);
RD_VALUE(RD_PIXEL_WORDS, 57);
RD_VALUE(RD_WRITE_ALL, 0xf);
RD_VALUE(RD_EXTENSION_HDR_KIND_MASK, 0x000000ffu);
RD_VALUE(RD_EXTENSION_HDR_KIND_SHIFT, 0);
RD_VALUE(RD_EXTENSION_OPENSAUCE_MODEL_MASK, 0x0000ff00u);
RD_VALUE(RD_EXTENSION_OPENSAUCE_MODEL_SHIFT, 8);
RD_VALUE(RD_EXTENSION_OPENSAUCE_LIGHTMAP_MASK, 0x00ff0000u);
RD_VALUE(RD_EXTENSION_OPENSAUCE_LIGHTMAP_SHIFT, 16);
RD_VALUE(RD_EXTENSION_MCC_BUMP_ATTENUATION, 0x01000000u);
RD_VALUE(RD_TEXTURE_STAGES, 4);
RD_VALUE(RD_RECORD_STREAMS, 4);

/* ---------- a later minor version's call, as the header adds one: declared
only for a backend that implements it, so an older backend builds without
a warning (tools/test_render_device.py builds this with GCC's
-Wunused-function as an error) */

#if RD_BACKEND_MINOR >= RD_INTERFACE_MINOR + 1
RD_API void rd_contract_later_call(void);
#endif

/* ---------- every call */

void rd_contract_calls(void);
void rd_contract_calls(void)
{
	struct rd_capabilities capabilities = { RD_SIZE(struct rd_capabilities) };
	struct rd_pipeline_key key;
	struct rd_pixel_variant variant = { RD_SIZE(struct rd_pixel_variant) };
	struct rd_sampler sampler = { RD_SIZE(struct rd_sampler) };
	struct rd_texture_stage texture_stage = { RD_SIZE(struct rd_texture_stage) };
	struct rd_stream stream = { { RD_FRAME_MEMORY }, 0, 32, RD_LITTLE_ENDIAN, 0 };
	struct rd_ring_space space;
	struct rd_vertex_element element = { 0, 0, _rd_vertex_float3, 0, 0, 0 };
	struct rd_texture_source texture_source = { RD_SIZE(struct rd_texture_source) };
	struct rd_texture_mapping mapping = { RD_SIZE(struct rd_texture_mapping) };
	struct rd_target_description target_description = { RD_SIZE(struct rd_target_description), _rd_target_argb8,
		640, 480, 1, 0, 1 };
	struct rd_pass_description pass = { RD_SIZE(struct rd_pass_description) };
	struct rd_resolve resolve = { RD_SIZE(struct rd_resolve) };
	struct rd_vertex_program_source vertex_source = { RD_SIZE(struct rd_vertex_program_source) };
	uint32_t pixel_words[RD_PIXEL_WORDS] = { 0 };
	rd_buffer buffer;
	rd_target target;
	rd_texture texture;
	rd_vertex_program vertex_program;
	rd_pixel_program pixel_program;
	uint16_t rectangle[4] = { 0, 0, 640, 480 }, at[2] = { 0, 0 };
	uint32_t offset, samples, test, microseconds, pixels[4];
	void *mapped = NULL;
	float vector[4] = { 0 };

	rd_capabilities_get(&capabilities);
	rd_pipeline_key_clear(&key);
	key.blend_source = rd_blend_code(_rd_blend_source_alpha);
	key.blend_operation = rd_blend_operation_code(_rd_blend_add);
	key.depth_compare = rd_compare_code(_rd_compare_less_equal);
	key.stencil_operations[0] = rd_stencil_code(_rd_stencil_keep);
	key.cull = rd_cull_code(_rd_cull_clockwise);
	key.primitive = rd_primitive_code(_rd_primitive_triangles);
	rd_pixel_variant_hash(&variant, key.pixel_variant);
	rd_frame_begin();
	(void)rd_frame_alloc(16, &offset);
	buffer = rd_buffer_make(_rd_buffer_ring, _rd_buffer_vertices, 64, NULL);
	rd_buffer_update(buffer, 0, 0, NULL);
	(void)mapped;
#if RD_BACKEND_MINOR >= 5
	rd_buffer_map(buffer, _rd_buffer_vertices, 0, 16, &mapped);
#endif
#if RD_BACKEND_MINOR >= 5
	rd_buffer_unmap(buffer, _rd_buffer_vertices);
#endif
#if RD_BACKEND_MINOR >= 8
	rd_buffer_map_as(buffer, _rd_buffer_vertices, 16, 16, _rd_map_no_overwrite, &mapped);
#endif
#if RD_BACKEND_MINOR >= 8
	rd_buffer_register(_rd_buffer_vertices, NULL, 64);
#endif
	(void)rd_ring_write(buffer, 16, &space);
	(void)rd_layout_make(&element, 1);
	texture_source.format = 14;
	texture_source.layout = _rd_texture_swizzled_bit | _rd_texture_little_endian_bit;
	texture = rd_texture_register(&texture_source);
	rd_texture_written(texture, RD_PALETTE_LEVEL, 0, 0);
	(void)mapping;
#if RD_BACKEND_MINOR >= 3
	rd_texture_map(texture, _rd_texture_cube, _rd_cube_face_negative_z, 0, &mapping);
#endif
#if RD_BACKEND_MINOR >= 3
	rd_texture_unmap(texture, _rd_texture_cube, _rd_cube_face_negative_z, 0);
#endif
	target = rd_target_make(&target_description);
	(void)rd_target_texture(target);
	resolve.texture = texture;
	resolve.clear_flags = 1;
	rd_target_resolve(target, &resolve);
	rd_target_copy(target, target, rectangle, at);
	rd_target_read(target, rectangle, 0);
	(void)rd_target_read_result(0, pixels, sizeof(pixels));
	vertex_program = rd_vertex_program_make(&vertex_source);
	pixel_program = rd_pixel_program_make(pixel_words);
	pass.color[0] = target;
	pass.color_load[0] = _rd_load_clear;
	pass.depth_store = _rd_store_discard;
	rd_pass_begin(&pass);
	rd_clear(1, rectangle, 1, 0, 1.0f, 0);
	rd_set_viewport(0, 0, 640, 480, 0.0f, 1.0f);
	rd_set_scissor(0, rectangle);
	rd_set_vertex_program(vertex_program);
	rd_set_pixel_program(pixel_program);
	rd_set_pixel_word(0, 0);
	rd_set_layout(key.layout);
	rd_set_blend(1, _rd_blend_source_alpha, _rd_blend_inverse_source_alpha, _rd_blend_add);
#if RD_BACKEND_MINOR >= 2
	rd_set_blend_parts(_rd_blend_enable_bit, 1, _rd_blend_one, _rd_blend_zero, _rd_blend_add);
#endif
	rd_set_alpha_blend(_rd_blend_one, _rd_blend_zero, _rd_blend_add);
	rd_set_color_write(RD_WRITE_ALL);
	rd_set_depth(1, 1, _rd_compare_less_equal);
#if RD_BACKEND_MINOR >= 2
	rd_set_depth_parts(_rd_depth_test_bit, 0, 0, _rd_compare_less_equal);
#endif
	rd_set_depth_bias(0);
	rd_set_stencil(0, _rd_compare_always, 0xff, 0xff, _rd_stencil_keep, _rd_stencil_keep, _rd_stencil_keep);
	rd_set_back_stencil(0, _rd_compare_always, _rd_stencil_keep, _rd_stencil_keep, _rd_stencil_keep);
	rd_set_cull(_rd_cull_none, _rd_cull_counterclockwise);
#if RD_BACKEND_MINOR >= 2
	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, _rd_cull_clockwise);
#endif
	rd_set_fill(_rd_fill_solid);
	rd_set_line_width(1.0f);
	rd_set_alpha_to_coverage(0);
	rd_set_alpha_test(1, _rd_compare_greater, 0x7f);
#if RD_BACKEND_MINOR >= 4
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, 0, _rd_compare_always, 0);
#endif
	rd_set_fog(0, _rd_fog_linear, 0, 0.0f, 1.0f, 0.0f);
	rd_set_pixel_modes(0, 0, 0);
	rd_set_texture_stage(0, &texture_stage);
#if RD_BACKEND_MINOR >= 2
	rd_set_texture_stage_parts(0, _rd_stage_alpha_kill_bit, &texture_stage);
#endif
	rd_set_pixel_extensions(RD_EXTENSION_MCC_BUMP_ATTENUATION);
	rd_set_stencil_reference(0);
	rd_set_blend_constant(0);
	rd_set_depth_bias_amounts(0.0f, 0.0f);
#if RD_BACKEND_MINOR >= 6
	rd_set_z_bias(2);
#endif
#if RD_BACKEND_MINOR >= 8
	rd_set_vertex_attribute_as(9, _rd_vertex_ubyte4n, &offset);
#endif
	rd_set_texture_factor(0);
	rd_set_pixel_constants(0, 0, 0);
	rd_set_final_constants(0, 0);
	sampler.texture = texture;
	rd_set_sampler(0, &sampler);
#if RD_BACKEND_MINOR >= 1
	rd_set_sampler_parts(0, _rd_sampler_address_u_bit | _rd_sampler_minify_bit, &sampler);
#endif
	rd_set_constants(-96, vector, 1);
	rd_set_vertex_attribute(3, vector);
	rd_set_streams(&stream, 1);
	rd_set_indices(buffer, 0, RD_LITTLE_ENDIAN);
	rd_marker_push("contract");
	rd_query_begin(0);
	rd_timer_begin(0);
	rd_draw(_rd_primitive_triangles, 0, 3);
	rd_draw_indexed(_rd_primitive_triangle_strip, 0, 4, 0);
	rd_timer_end(0);
	rd_query_end(0);
	rd_marker_pop();
	(void)rd_query_result(0, &samples);
	rd_query_begin(1);
#if RD_BACKEND_MINOR >= 7
	rd_query_finish(1);
#endif
#if RD_BACKEND_MINOR >= 7
	rd_query_poll(1, &samples, &test);
#endif
	(void)test;
	(void)rd_timer_result(0, &microseconds);
	rd_post(_rd_post_view_done, target);
	rd_pipeline_prepare(&key, &variant);
	rd_pass_end();
	rd_frame_end(target, _rd_output_sdr);
	rd_vertex_program_free(vertex_program);
	rd_pixel_program_free(pixel_program);
	rd_buffer_free(buffer);
	rd_texture_free(texture);
	rd_target_free(target);
}
