/*
RASTERIZER_TEXT.H
*/

#ifndef __RASTERIZER_TEXT_H
#define __RASTERIZER_TEXT_H
#pragma once

/* ---------- headers */

#include "cseries.h"

/* ---------- structures */

struct bitmap_data;
struct dynamic_screen_vertex;
struct font_character;
struct font_header;
struct parse_string_state;
struct rasterizer_dynamic_screen_geometry_parameters;

/* ---------- prototypes/RASTERIZER_TEXT.C */

void lock_rasterizer_text_data(
	void);
void unlock_rasterizer_text_data(
	void);
boolean rasterizer_text_cache_initialize(
	void);
void rasterizer_text_draw_character(
	struct dynamic_screen_vertex const *vertices);
void rasterizer_text_begin(
	struct rasterizer_dynamic_screen_geometry_parameters const *parameters);
void rasterizer_text_end(
	void);

/* port: a string laid out as rasterizer_draw_unicode_string lays it out in
bounds (the draw mode draw_string_set_draw_mode set: its font, justification,
wrapping and color), each character handed to glyph in the order it would
be drawn: its code, the left and width of its font tag's cell, its baseline
(the menus' 640 by 480 units) and its color. The high-res text draws its
font's glyph centred in the cell (port/linux/src/text_hires.c), at scale
(units of the 480 lines a font unit) and width, the large role's font or
the small's: so does the Chupathingy menus' overlay
(port/common/ui/game/menu_screens.c). FALSE, and nothing handed, where the
high-res text would not draw the string. */
typedef void (*rasterizer_text_glyph_proc)(void *context, unsigned long code, real left, real width, real baseline,
	unsigned long color);
boolean rasterizer_text_lay_out(
	rectangle2d const *bounds,
	wchar_t const *string,
	rasterizer_text_glyph_proc glyph,
	void *context,
	real *scale,
	real *width,
	boolean *large);

#endif // __RASTERIZER_TEXT_H
