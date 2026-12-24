/*
The call trace's driver for rasterizer_xbox_dynavobgeom.c's screen quads
(the HUD's and the menus' pictures, frames and meters): the quad with the
screen geometry off and drawn to another target; one map, clamped and
linear; three maps, wrapped and mirrored, point sampled, with an offset,
tints and fades, through every blend function from the first map to the
second and from the second to the third (the alpha blend after a min, with
and without the plasma effect); and a meter, flashing and not, with a
negative flash, point sampled and filtered, and a Custom Edition meter in
Halo PC's channels with and without its minimum alpha.
*/

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct pixel_shader_definition pixel_shader;

static union real_rgb_color const white = { { 1.0f, 1.0f, 1.0f } };
union real_rgb_color const *global_real_rgb_white = &white;

void _rasterizer_psuedo_dynamic_screen_quad_draw(struct rasterizer_dynamic_screen_geometry_parameters *parameters,
	struct dynamic_screen_vertex *vertices);

/* (a meter's parameters, as rasterizer_xbox_dynavobgeom.c has them) */
struct driver_meter_parameters
{
	pixel32 gradient_min_color;
	pixel32 gradient_max_color;
	pixel32 background_color;
	pixel32 flash_color;
	boolean flash_color_is_negative;
	boolean tint_mode_2;
	byte port_minimum_alpha;
	byte pad13;
	pixel32 tint_color;
	real gradient;
};

static struct bitmap_data bitmaps[3];
static boolean meter_in_pc_channels;

static int bitmap_index(void const *bitmap)
{
	return bitmap ? (int)((struct bitmap_data const *)bitmap - bitmaps) : -1;
}

void rasterizer_set_framebuffer_blend_function(short framebuffer_blend_function)
{
	trace("rasterizer_set_framebuffer_blend_function %d\n", framebuffer_blend_function);
}

boolean rasterizer_set_texture_bitmap_data(short stage, struct bitmap_data const *bitmap)
{
	trace("rasterizer_set_texture_bitmap_data %d %d\n", stage, bitmap_index(bitmap));
	return TRUE;
}

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}

void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned int const *words = (unsigned int const *)definition;
	unsigned int index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / 4; index++)
		trace(" %x", words[index]);
	trace("\n");
}

/* (the color asserts of real_argb_color_to_pixel32: the colors here are
valid, so these only say so) */
boolean valid_real_argb_color(real_argb_color const *color)
{
	return color->alpha >= 0.0f && color->alpha <= 1.0f && color->rgb.red >= 0.0f && color->rgb.red <= 1.0f &&
		color->rgb.green >= 0.0f && color->rgb.green <= 1.0f && color->rgb.blue >= 0.0f && color->rgb.blue <= 1.0f;
}

char *csprintf(char *buffer, char *format, ...)
{
	(void)format;
	return buffer;
}

#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
real rasterizer_interface_offset_x(void)
{
	return 16.0f;
}
#endif

#if defined(HALO_CUSTOM_EDITION) && defined(HALO_CONSOLE_CE_BITMAPS)
boolean platform_ce_meter_in_pc_channels(struct bitmap_data const *bitmap)
{
	trace("platform_ce_meter_in_pc_channels %d -> %d\n", bitmap_index(bitmap), meter_in_pc_channels);
	return meter_in_pc_channels;
}
#elif defined(HALO_CUSTOM_EDITION)
boolean ce_hud_bitmap_is_meter(void const *bitmap)
{
	trace("ce_hud_bitmap_is_meter %d -> %d\n", bitmap_index(bitmap), meter_in_pc_channels);
	return meter_in_pc_channels;
}
#endif

#ifdef HALO_PORT_HDR
void halo_hdr_draw_kind(int kind)
{
	trace("halo_hdr_draw_kind %d\n", kind);
}
#endif

static struct dynamic_screen_vertex vertices[4];

static void quad(char const *what, struct rasterizer_dynamic_screen_geometry_parameters *parameters)
{
	trace("== %s\n", what);
	_rasterizer_psuedo_dynamic_screen_quad_draw(parameters, vertices);
}

/* the parameters every quad starts from: one map, clamped, linear, no
offset, no tints or fades */
static void one_map(struct rasterizer_dynamic_screen_geometry_parameters *parameters)
{
	short index;

	csmemset(parameters, 0, sizeof(*parameters));
	parameters->map[0] = &bitmaps[0];
	for (index = 0; index < 3; index++)
	{
		parameters->map_scale[index].i = 1.0f + index;
		parameters->map_scale[index].j = 0.5f + index;
		parameters->map_texture_scale[index].i = 1.0f / (64 << index);
		parameters->map_texture_scale[index].j = 1.0f / (32 << index);
	}
	parameters->plasma_fade.alpha = 0.75f;
	parameters->plasma_fade.rgb.red = 0.25f;
	parameters->plasma_fade.rgb.green = 0.5f;
	parameters->plasma_fade.rgb.blue = 1.0f;
	parameters->framebuffer_blend_function = 3;
}

int main(void)
{
	static real_vector2d const offset = { 12.0f, -7.5f };
	static real_point2d map_offsets[3] = { { 0.125f, 0.25f }, { -0.5f, 0.75f }, { 2.0f, -1.0f } };
	static real_rgb_color const tints[2] = { { 1.0f, 0.5f, 0.25f }, { 0.0f, 0.75f, 1.0f } };
	static real const fades[2] = { 0.5f, 0.25f };
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	struct driver_meter_parameters meter;
	short index, blend;

	d3d8_log_begin();
	global_window_parameters.rasterizer_target = 0;
	global_window_parameters.camera.viewport_bounds.x0 = 0;
	global_window_parameters.camera.viewport_bounds.y0 = 0;
	global_window_parameters.camera.viewport_bounds.x1 = 640;
	global_window_parameters.camera.viewport_bounds.y1 = 480;
	for (index = 0; index < 4; index++)
	{
		vertices[index].position.x = 100.0f + 50.0f * (index == 1 || index == 2);
		vertices[index].position.y = 200.0f + 25.0f * (index >= 2);
		vertices[index].texture_coordinates.x = (real)(index == 1 || index == 2);
		vertices[index].texture_coordinates.y = (real)(index >= 2);
		vertices[index].color = 0x80402010u + (unsigned)index * 0x01010101u;
	}

	one_map(&parameters);
	rasterizer_debug_options.draw_dynamic_screen_geometry = FALSE;
	quad("screen geometry off", &parameters);
	rasterizer_debug_options.draw_dynamic_screen_geometry = TRUE;
	global_window_parameters.rasterizer_target = 1;
	quad("another target", &parameters);
	global_window_parameters.rasterizer_target = 0;

	quad("one map", &parameters);

	for (blend = 0; blend < 7; blend++)
	{
		one_map(&parameters);
		parameters.offset = &offset;
		parameters.map[1] = &bitmaps[1];
		parameters.map[2] = &bitmaps[2];
		parameters.map_wrapped[0] = 1;
		parameters.map_wrapped[1] = 2;
		parameters.map_anchor_screen[1] = TRUE;
		parameters.map_offset[0] = &map_offsets[0];
		parameters.map_offset[2] = &map_offsets[2];
		parameters.map_tint[1] = &tints[0];
		parameters.map_tint[2] = &tints[1];
		parameters.map_fade[0] = &fades[0];
		parameters.map_fade[2] = &fades[1];
		parameters.point_sampled = TRUE;
		parameters.map0_to_1_blend_function = blend;
		parameters.map1_to_2_blend_function = (short)((blend + 3) % 6);
		parameters.doing_plasma_effect = blend & 1;
		trace("== three maps, %d then %d\n", blend, parameters.map1_to_2_blend_function);
		_rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	}
	for (blend = 0; blend < 6; blend++)
	{
		one_map(&parameters);
		parameters.map[1] = &bitmaps[1];
		parameters.map[2] = &bitmaps[2];
		parameters.map_wrapped[2] = 1;
		parameters.map0_to_1_blend_function = 5;
		parameters.map1_to_2_blend_function = blend;
		parameters.doing_plasma_effect = TRUE;
		trace("== three maps, min then %d, plasma\n", blend);
		_rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	}
	one_map(&parameters);
	parameters.map[1] = &bitmaps[1];
	parameters.map0_to_1_blend_function = 3;
	quad("two maps, add", &parameters);

	csmemset(&meter, 0, sizeof(meter));
	meter.gradient_min_color = 0xff102030u;
	meter.gradient_max_color = 0xc0405060u;
	meter.background_color = 0x40000000u;
	meter.flash_color = 0x00ff8000u;
	meter.tint_mode_2 = TRUE;
	meter.tint_color = 0xa0808080u;
	meter.gradient = 1.0f;
	for (index = 0; index < 8; index++)
	{
		one_map(&parameters);
		parameters.meter_parameters = &meter;
		parameters.point_sampled = index & 1;
		meter.flash_color = index & 2 ? 0x00ff8000u : 0xff000000u;
		meter.flash_color_is_negative = (index & 4) != 0;
		meter_in_pc_channels = FALSE;
		trace("== meter, point sampled %d, flash %d, negative %d\n", index & 1, (index & 2) != 0, (index & 4) != 0);
		_rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	}
	for (index = 0; index < 2; index++)
	{
		one_map(&parameters);
		parameters.meter_parameters = &meter;
		meter.flash_color = 0x00ff8000u;
		meter.flash_color_is_negative = FALSE;
		meter.port_minimum_alpha = index ? 96 : 0;
		meter_in_pc_channels = TRUE;
		trace("== meter in Halo PC's channels, minimum alpha %d\n", meter.port_minimum_alpha);
		_rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	}
	meter_in_pc_channels = FALSE;
	d3d8_log_end();
	return 0;
}
