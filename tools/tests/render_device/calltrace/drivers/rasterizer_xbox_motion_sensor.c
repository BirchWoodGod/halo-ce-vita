/*
The call trace's driver for rasterizer_xbox_motion_sensor.c: the blips begun
with the sensor off, with each of the two blip bitmaps not loaded, and
drawn; blips drawn small and large, with the sensor off and with no begin;
the sweep ended with the sensor off, with no begin, with the sweep and its
mask each not loaded, and drawn for one and for two local players.
*/

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "interface/interface.h"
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

void _rasterizer_hud_motion_sensor_blip_begin(void);
void _rasterizer_hud_motion_sensor_blip_draw(real_point2d const *position, real intensity, real size,
	real_rgb_color const *color, boolean large_blip);
void _rasterizer_hud_motion_sensor_blip_end(real_point2d const *center, real scale);

/* the interface's bitmaps, by tag index (blip, large blip, sweep, sweep
mask): each loaded or not */
static struct bitmap_data bitmaps[4];
static boolean bitmap_loaded[4];
static short player_count;

long interface_get_tag_index(short interface_tag_index)
{
	return 100 + interface_tag_index;
}

struct bitmap_data *bitmap_group_try_and_get_bitmap(long bitmap_group_index, short bitmap_index)
{
	struct bitmap_data *bitmap = NULL;

	if (bitmap_group_index == 100 + _interface_bitmap_motion_blip)
		bitmap = &bitmaps[0];
	else if (bitmap_group_index == 100 + _interface_bitmap_iface_map1)
		bitmap = &bitmaps[1];
	else if (bitmap_group_index == 100 + _interface_bitmap_motion_sweep)
		bitmap = &bitmaps[2];
	else if (bitmap_group_index == 100 + _interface_bitmap_motion_sweep_mask)
		bitmap = &bitmaps[3];
	trace("bitmap_group_try_and_get_bitmap %ld %d -> %d\n", bitmap_group_index, bitmap_index,
		bitmap ? (int)(bitmap - bitmaps) : -1);
	return bitmap;
}

void *_texture_cache_bitmap_get_hardware_format(struct bitmap_data *bitmap, boolean block, boolean load)
{
	int index = (int)(bitmap - bitmaps);

	trace("_texture_cache_bitmap_get_hardware_format %d %d %d -> %d\n", index, block, load, bitmap_loaded[index]);
	return bitmap_loaded[index] ? bitmap : NULL;
}

#ifdef HALO_64BIT
void rasterizer_set_target(short target, short mipmap_index, pixel32 clear_color, boolean clear, boolean zbuffer)
{
	trace("rasterizer_set_target %d %d %u %d %d\n", target, mipmap_index, (unsigned)clear_color, clear, zbuffer);
}

void rasterizer_set_target_as_texture(short stage, short target, short maximum_mipmap_level)
{
	trace("rasterizer_set_target_as_texture %d %d %d\n", stage, target, maximum_mipmap_level);
}

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}
#else
void rasterizer_set_target(word target, boolean use_depth_buffer, boolean clear_color, boolean clear_depth,
	boolean clear_stencil)
{
	trace("rasterizer_set_target %d %d %d %d %d\n", target, use_depth_buffer, clear_color, clear_depth,
		clear_stencil);
}

void rasterizer_set_target_as_texture(short stage, long target, boolean filtered)
{
	trace("rasterizer_set_target_as_texture %d %ld %d\n", stage, target, filtered);
}

void rasterizer_set_vertex_shader_permutation(short vertex_type, short permutation, boolean one_node)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_type, permutation, one_node);
}
#endif

void rasterizer_set_texture_bitmap_data(short stage, struct bitmap_data const *bitmap)
{
	trace("rasterizer_set_texture_bitmap_data %d %d\n", stage, bitmap ? (int)(bitmap - bitmaps) : -1);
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

void SetRenderStateSmart(unsigned long state, unsigned long value)
{
	trace("SetRenderStateSmart %lu %lu\n", state, value);
}

short local_player_count(void)
{
	return player_count;
}

#ifdef HALO_PORT_HDR
void halo_hdr_draw_kind(int kind)
{
	trace("halo_hdr_draw_kind %d\n", kind);
}
#endif

static void blips(void)
{
	static real_point2d const positions[2] = { { 3.0f, -5.5f }, { -12.25f, 7.0f } };
	static real_rgb_color const colors[2] = { { 1.0f, 0.5f, 0.25f }, { 0.0f, 0.75f, 1.0f } };

	_rasterizer_hud_motion_sensor_blip_draw(&positions[0], 0.5f, 2.0f, &colors[0], FALSE);
	_rasterizer_hud_motion_sensor_blip_draw(&positions[1], 1.0f, 3.5f, &colors[1], TRUE);
}

static void sensor(char const *what, boolean on, int loaded, short players)
{
	static real_point2d const center = { 60.0f, 400.0f };
	int index;

	trace("== %s\n", what);
	rasterizer_debug_options.draw_hud_motion_sensor = on;
	for (index = 0; index < 4; index++)
		bitmap_loaded[index] = (loaded >> index) & 1;
	player_count = players;
	_rasterizer_hud_motion_sensor_blip_begin();
	blips();
	_rasterizer_hud_motion_sensor_blip_end(&center, 0.75f);
}

int main(void)
{
	d3d8_log_begin();
	global_window_parameters.rasterizer_target = 1;
	global_window_parameters.camera.viewport_bounds.x0 = 0;
	global_window_parameters.camera.viewport_bounds.y0 = 0;
	global_window_parameters.camera.viewport_bounds.x1 = 640;
	global_window_parameters.camera.viewport_bounds.y1 = 480;

	sensor("off", FALSE, 0xf, 1);
	sensor("no blip bitmap", TRUE, 0xe, 1);
	sensor("no large blip bitmap", TRUE, 0xd, 1);
	sensor("no sweep bitmap", TRUE, 0xb, 1);
	sensor("no sweep mask", TRUE, 0x7, 1);
	sensor("drawn, one player", TRUE, 0xf, 1);
	sensor("drawn, two players", TRUE, 0xf, 2);
	trace("== blips after the sensor is turned off\n");
	rasterizer_debug_options.draw_hud_motion_sensor = FALSE;
	blips();
	d3d8_log_end();
	return 0;
}
