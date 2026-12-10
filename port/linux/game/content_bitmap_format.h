/*
CONTENT_BITMAP_FORMAT.H

Bitmap formats, one copy for the loaders and the renderer: each format's bits
per pixel (the retail game's bitmap_format_bits_per_pixel_table, which stays
in source/bitmaps/bitmaps.c as the decomp has it), and the BC7 decoder
(content_bitmap_format.c). The table is here, whole, so that a build that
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

#endif
