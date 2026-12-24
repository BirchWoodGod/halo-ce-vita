/*
The call trace's driver for rasterizer_xbox_hardware_bitmaps.c: every bitmap
type (2D, volume, cube map), formats of 1, 2 and 4 bytes a texel and DXT,
compressed and not, then a failed and an empty create and a lock failing at
each of the first three, then an unlock failing at each of the first three,
through new, changed and delete.
*/

#include "cseries.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"

void trace(char const *format, ...);
long d3d8_log_place(void const *pointer);
void d3d8_log_begin(void);
void d3d8_log_end(void);
extern int d3d8_log_fail_create, d3d8_log_create_null, d3d8_log_fail_lock_at, d3d8_log_lock_count;
extern int d3d8_log_fail_unlock_at, d3d8_log_unlock_count;

static unsigned char source_texels[1 << 16];

short rasterizer_xbox_bitmap_get_max_mipmap_count(struct bitmap_data *bitmap)
{
	(void)bitmap;
	return 2;
}

void *bitmap_mipmap_address(struct bitmap_data *bitmap, short mipmap_index)
{
	(void)bitmap;
	return source_texels + mipmap_index * 512;
}

void *bitmap_cube_map_address(struct bitmap_data *bitmap, short x, short y, short face, short mipmap_index)
{
	(void)bitmap;
	return source_texels + mipmap_index * 512 + face * 64 + x + y;
}

short bitmap_mipmap_get_width(struct bitmap_data *bitmap, short mipmap_index)
{
	return (short)(bitmap->width >> mipmap_index);
}

short bitmap_mipmap_get_height(struct bitmap_data *bitmap, short mipmap_index)
{
	return (short)(bitmap->height >> mipmap_index);
}

short bitmap_mipmap_get_depth(struct bitmap_data *bitmap, short mipmap_index)
{
	return (short)(bitmap->depth >> mipmap_index);
}

long bitmap_mipmap_get_pixel_data_size(struct bitmap_data *bitmap, short mipmap_index)
{
	return (long)(bitmap->width >> mipmap_index) * 24;
}

short bitmap_format_get_bits_per_pixel(short format)
{
	static short const bits[18] = { 8, 8, 8, 16, 0, 0, 16, 0, 16, 16, 32, 32, 0, 0, 4, 8, 8, 8 };

	return bits[format];
}

#define SWIZZLE_2D(name) void name(void *destination, void const *source, short width, short height) \
	{ trace(#name " %ld %ld %d %d\n", d3d8_log_place(destination), \
	(long)((unsigned char const *)source - source_texels), width, height); }
#define SWIZZLE_3D(name) void name(void *destination, void const *source, short width, short height, short depth) \
	{ trace(#name " %ld %ld %d %d %d\n", d3d8_log_place(destination), \
	(long)((unsigned char const *)source - source_texels), width, height, depth); }
SWIZZLE_2D(rasterizer_xbox_bitmap_swizzle2d_byte)
SWIZZLE_2D(rasterizer_xbox_bitmap_swizzle2d_word)
SWIZZLE_2D(rasterizer_xbox_bitmap_swizzle2d_long)
SWIZZLE_3D(rasterizer_xbox_bitmap_swizzle3d_byte)
SWIZZLE_3D(rasterizer_xbox_bitmap_swizzle3d_word)
SWIZZLE_3D(rasterizer_xbox_bitmap_swizzle3d_long)

void texture_cache_bitmap_delete(struct bitmap_data *bitmap)
{
	(void)bitmap;
	trace("texture_cache_bitmap_delete\n");
}

static void bitmap_trace(short type, short format, unsigned short flags)
{
	struct bitmap_data bitmap;
	boolean success;

	csmemset(&bitmap, 0, sizeof(bitmap));
	bitmap.width = 16;
	bitmap.height = 8;
	bitmap.depth = 4;
	bitmap.type = type;
	bitmap.format = format;
	/* power of two, and compressed or not */
	bitmap.flags = (unsigned short)(flags | 1);
#ifdef HALO_64BIT
	bitmap.base_address = 0x1234;
#else
	bitmap.base_address = (void *)0x1234;
#endif
	trace("== type %d format %d flags %d fail_create %d create_null %d fail_lock_at %d fail_unlock_at %d\n", type,
		format, flags, d3d8_log_fail_create, d3d8_log_create_null, d3d8_log_fail_lock_at, d3d8_log_fail_unlock_at);
	d3d8_log_lock_count = 0;
	d3d8_log_unlock_count = 0;
	success = rasterizer_bitmap_new(&bitmap);
	trace("new %d hardware format %ld mipmaps %d\n", success, d3d8_log_place(xbox_pointer(bitmap.hardware_format)),
		bitmap.mipmap_count);
	rasterizer_bitmap_changed(&bitmap);
	trace("lock operation %d\n", rasterizer_globals.current_lock_operation);
	rasterizer_bitmap_delete(&bitmap);
	trace("deleted %d\n", bitmap.hardware_format == XBOX_NULL);
}

int main(void)
{
	static short const formats[] = { 0, 3, 11, 14, 17 };
	short type, format_index;
	unsigned short flags;

	d3d8_log_begin();
	for (type = 0; type <= 3; type++)
		for (format_index = 0; format_index < 5; format_index++)
			for (flags = 0; flags <= 2; flags += 2)
				bitmap_trace(type, formats[format_index], flags);
	d3d8_log_fail_create = 1;
	for (type = 0; type < 3; type++)
		bitmap_trace(type, 11, 0);
	d3d8_log_fail_create = 0;
	d3d8_log_create_null = 1;
	for (type = 0; type < 3; type++)
		bitmap_trace(type, 11, 0);
	d3d8_log_create_null = 0;
	for (d3d8_log_fail_lock_at = 0; d3d8_log_fail_lock_at < 3; d3d8_log_fail_lock_at++)
		for (type = 0; type < 3; type++)
			bitmap_trace(type, 11, 0);
	d3d8_log_fail_lock_at = -1;
	for (d3d8_log_fail_unlock_at = 0; d3d8_log_fail_unlock_at < 3; d3d8_log_fail_unlock_at++)
		for (type = 0; type < 3; type++)
			bitmap_trace(type, 11, 0);
	d3d8_log_end();
	return 0;
}
