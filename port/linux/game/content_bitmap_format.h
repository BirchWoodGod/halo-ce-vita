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

/* one BC7 4x4 block's 16 texels, row by row, as 32-bit ARGB words (alpha in
the top byte); a block of the reserved mode is transparent black */
void content_bc7_decode_block(const unsigned char *block, uint32_t texels[16]);

#endif
