/*
CONTENT_BITMAP_FORMAT.H

Bitmap formats, one copy for the loaders and the renderer: each format's bits
per pixel (the retail game's bitmap_format_bits_per_pixel_table, which stays
in source/bitmaps/bitmaps.c as the decomp has it), the Xbox's swizzled texel
order, and the DXT and BC7 decoders (content_bitmap_format.c). The table is here, whole, so that a build that
takes only some of the port's units (the original Xbox's) needs no other.
*/

#ifndef CONTENT_BITMAP_FORMAT_H
#define CONTENT_BITMAP_FORMAT_H

#include <stdint.h>

/* the bitmap formats with bits per pixel (A8 to P8 bump: bitmaps.h's
NUMBER_OF_BITMAP_FORMATS); past them only the port's own marks */
#define CONTENT_BITMAP_FORMATS 18
/* the block-compressed ones (DXT1, DXT3, DXT5) */
#define CONTENT_BITMAP_FORMAT_DXT1 14
#define CONTENT_BITMAP_FORMAT_DXT3 15
#define CONTENT_BITMAP_FORMAT_DXT5 16

/* a format's bits per pixel, 0 for none or one past the table */
static inline int content_bitmap_format_bits(int format)
{
	static signed char const bits[CONTENT_BITMAP_FORMATS] =
	{
		8, 8, 8, 16, 0, 0, 16, 0, 16, 16, 32, 32, 0, 0, 4, 8, 8, 8,
	};

	return format >= 0 && format < CONTENT_BITMAP_FORMATS ? bits[format] : 0;
}

/* an uncompressed format's bytes per pixel, 0 for a block-compressed one or
none */
static inline int content_bitmap_format_bytes(int format)
{
	if (format >= CONTENT_BITMAP_FORMAT_DXT1 && format <= CONTENT_BITMAP_FORMAT_DXT5)
		return 0;
	return content_bitmap_format_bits(format) / 8;
}

/* whether a format has a Direct3D format (xbox_texture_cache.c's
bitmap_format_to_d3d_format, or bitmap_format_to_d3d_linear_format for a
linear bitmap, which asserts there is one): every format with bits per
pixel; for a linear bitmap, the uncompressed ones that are not palettized */
static inline int content_bitmap_format_d3d(int format, int linear)
{
	return content_bitmap_format_bits(format) && (!linear || format < CONTENT_BITMAP_FORMAT_DXT1);
}

/* how a DXT block's mixed colors are rounded: as the retail game's own
decoder rounds them (source/bitmaps/s3tc/s3tc.c: the 5:6:5 ends widened by
repeating their top bits, then 2/3 a + 1/3 b rounded half up, (a + b) / 2
cut), for the Xbox's content; or as a PC's GPU decodes them (each mixed
color rounded to the nearest from the 5:6:5 values, as Halo PC's Direct3D
and MCC draw them), for Custom Edition's and MCC's */
enum
{
	_content_dxt_rounding_retail,
	_content_dxt_rounding_pc,
};

/* one DXT1, DXT3 or DXT5 4x4 block's (CONTENT_BITMAP_FORMAT_DXT1 to _DXT5)
16 texels, row by row, as 32-bit ARGB words (alpha in the top byte). DXT3's
and DXT5's color blocks always have four colors, as GPUs decode them;
DXT1's three-color blocks have a transparent black. Every value is read a
byte at a time, so a big-endian build decodes a block as a little-endian
one does. format must be one of the three */
void content_dxt_decode_block(int format, const unsigned char *block, int rounding, uint32_t texels[16]);

/* one BC7 4x4 block's 16 texels, row by row, as 32-bit ARGB words (alpha in
the top byte); a block of the reserved mode is transparent black */
void content_bc7_decode_block(const unsigned char *block, uint32_t texels[16]);

/* the Xbox's swizzled texel order (Morton order: the bits of x, y and z
taken in turn, x first, each while its dimension has bits left; the source/
rasterizer_swizzle.c the retail game swizzles with): the bits of a texel's
address each coordinate goes to (masks[0] x's, [1] y's, [2] z's) */
static inline void content_swizzle_masks(unsigned long width, unsigned long height, unsigned long depth,
	unsigned long masks[3])
{
	unsigned long bit = 1, mask_bit = 1;
	int done;

	masks[0] = masks[1] = masks[2] = 0;
	do
	{
		done = 1;
		if (bit < width)
		{
			masks[0] |= mask_bit;
			mask_bit <<= 1;
			done = 0;
		}
		if (bit < height)
		{
			masks[1] |= mask_bit;
			mask_bit <<= 1;
			done = 0;
		}
		if (bit < depth)
		{
			masks[2] |= mask_bit;
			mask_bit <<= 1;
			done = 0;
		}
		bit <<= 1;
	} while (!done);
}

/* a coordinate's part of a texel's swizzled address: its bits, lowest
first, put in the bits of its mask (content_swizzle_masks) */
static inline unsigned long content_swizzle_spread(unsigned long mask, unsigned long value)
{
	unsigned long result = 0, bit = 1;

	while (value && bit)
	{
		if (mask & bit)
		{
			if (value & 1)
				result |= bit;
			value >>= 1;
		}
		bit <<= 1;
	}
	return result;
}

#endif
