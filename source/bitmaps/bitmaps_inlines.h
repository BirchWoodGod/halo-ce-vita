/*
BITMAPS_INLINES.H

file has inline function assertions.
*/

#ifndef __BITMAPS_INLINES_H
#define __BITMAPS_INLINES_H
#pragma once

/* ---------- headers */

#include "cseries/cseries.h"
#include "bitmaps/bitmaps.h"
#include "math/integer_math.h"
#include "math/real_math.h"
#include "effects/particles.h"

/* ---------- constants */

/* ---------- macros */

#define match_assert_valid_real_rgb_color(file, line, rgb) \
	match_vassert( \
		file, \
		line, \
		valid_real_rgb_color(rgb), \
		csprintf( \
			temporary, \
			"%s: assert_valid_real_rgb_color(%f, %f, %f)", \
			#rgb, \
			(*rgb).red, \
			(*rgb).green, \
			(*rgb).blue))

/* ---------- structures */

/* ---------- prototypes/EXAMPLE.C */

/* ---------- globals */

/* ---------- public code */

/* port: a color past 0 to 1 or not a number (bitmaps.c): said once a run,
with its values and the code that drew it. On a map that isn't the Xbox's
(MCC's, Custom Edition's) it writes the color held to 0 to 1 into clamped
and returns TRUE; on the Xbox's maps FALSE, and the color stays as it was */
boolean real_argb_color_out_of_range(real_argb_color const *color, real_argb_color *clamped, void const *caller);

__inline pixel32 real_argb_color_to_pixel32(
	real_argb_color const *color)
{
	real scale = 255.0f;
	pixel32 result;
	boolean valid = valid_real_argb_color(color);
	real_argb_color clamped;

	/* port: a release build doesn't format the assert's message, which
	left #2618's and #1380's reports without the color or its caller: said
	first. On the Xbox's maps the assert and the color are as they were; on
	other maps (MCC Workshop's, #2618) the color is drawn held to 0 to 1
	instead of one channel spilling into the next */
	if (!valid && real_argb_color_out_of_range(color, &clamped, __builtin_return_address(0)))
	{
		color = &clamped;
		valid = TRUE;
	}

	match_vassert(
		"..\\bitmaps\\bitmaps_inlines.h",
		89,
		valid,
		csprintf(
			temporary,
			"%s: assert_valid_real_argb_color(%f, %f, %f, %f)",
			"color",
			color->alpha,
			color->red,
			color->green,
			color->blue));

	{
		long alpha;
		long red;
		long green;
		long blue;

		result = (pixel32)(
			(long)__builtin_rint((double)color->blue * scale) |
			((long)__builtin_rint((double)color->green * scale) << 8) |
			((long)__builtin_rint((double)color->red * scale) << 16) |
			((long)__builtin_rint((double)color->alpha * scale) << 24));
	}

	{
		pixel32 verify;

		verify = (pixel32)(
			((long)__builtin_rint((double)color->blue * scale) & 0xff) |
			(((long)__builtin_rint((double)color->green * scale) & 0xff) << 8) |
			(((long)__builtin_rint((double)color->red * scale) & 0xff) << 16) |
			((long)__builtin_rint((double)color->alpha * scale) << 24));

		match_assert(
			"..\\bitmaps\\bitmaps_inlines.h",
			188,
			verify == result);
	}

	return result;
}

__inline pixel32 real_rgb_color_to_pixel32(
	real_rgb_color const *color)
{
	pixel32 result;
	real scale = (real)UNSIGNED_CHAR_MAX;

	match_assert_valid_real_rgb_color("..\\bitmaps\\bitmaps_inlines.h", 0xC9, color);

	result = (pixel32)(
		((long)__builtin_rint((double)color->blue * scale) & 0xff) |
		(((long)__builtin_rint((double)color->green * scale) & 0xff) << 8) |
		(((long)__builtin_rint((double)color->red * scale) & 0xff) << 16));

	return result;
}

/* January retains an out-of-line copy of this inline in
 * rasterizer_xbox_active_camouflage.obj. Its assertion records this header
 * and line 291. The stack-local scale, 32-bit FISTP, and in-memory shift are
 * the characteristic packet of the original small x87 helper. */
/* port: an alpha past 0 to 1 (bitmaps.c): said once, and the alpha clamped */
real real_alpha_out_of_range(real alpha);

__inline pixel32 real_alpha_to_pixel32(
	real alpha)
{
	real scale = 255.0f;
	pixel32 result;

	/* port: a map's tags can give one (an MCC map's self-illumination with a
	negative animation period: periodic_function_evaluate of a negative time
	leaves 0 to 1), which the Xbox's packed it to another color */
	if (!(alpha >= 0.0f && alpha <= 1.0f))
		alpha = real_alpha_out_of_range(alpha);

	match_assert(
		"..\\bitmaps\\bitmaps_inlines.h",
		291,
		alpha>=0.0f && alpha<=1.0f);

	result = (pixel32)((long)__builtin_rint((double)alpha * scale) << 24);

	return result;
}
#endif // __BITMAPS_INLINES_H
