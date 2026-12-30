/*
H2_FONT.H

Halo 2's own font for the in-game text of a Halo 2 level (h2_font.c): the
HUD's font tag and the terminal's remade from the player's h2_fonts files.
*/

#ifndef __H2_FONT_H
#define __H2_FONT_H

#include "cseries.h"

/* (hud.c, a Halo 2 level's HUD each frame) the font tags remade when they
are not yet, or the screen's size has changed; nothing without the player's
Halo 2 font files */
void h2_font_ensure(void);
/* (hud_messaging.c) whether the font tag draws in Halo 2's font now (remade
here): its spaces are Halo 2's, narrow - the Halo CE font's 3-pixel tuck
after each run of a message ate them ("toopen the gate") */
boolean h2_font_is_halo2(long font_index);
boolean h2_font_button_middle(long font_index, union rectangle2d const *cursor, real *middle);
/* (h2_hud.c) the character a Halo 2 text's picture (U+E110..U+E12F) is
drawn by in that font, made from Halo 2's font file; 0: none */
wchar_t h2_font_picture_character(long font_index, wchar_t c);
/* (h2_hud.c) a character of Halo 2's HUD font file in its own colours: B G
R A bytes, *width x *height (the file's *units: 2 the Xbox's, drawn twice
its size); NULL none, else the caller's to free */
/* (h2_hud.c) the screen's pixels a pixel of the font file is drawn at in
font `font_index`, remade here; 0 where it is not */
real h2_font_file_scale(long font_index);
unsigned char *h2_font_glyph_bgra(long character, short *width, short *height, short *units);
/* (h2_hud.c's line pictures) the same at `scale` times the file's size,
resampled (by its area, or made much larger by a cubic curve): *width x
*height B G R A bytes; NULL none, else the caller's to free */
unsigned char *h2_font_glyph_bgra_scaled(long character, real scale, short *width, short *height);

/* (h2_hud.c) font `table_index` of the player's font table (font_table.txt)
at `scale` screen pixels a pixel of MCC's fonts: its characters 32..126
made from the family's size nearest the screen's, resampled to it - a
texel a screen pixel -, on one white page (bgra, width x height, the
coverage its alpha; the caller frees it); metrics in screen pixels */
enum
{
	H2_FONT_ATLAS_WIDTH = 512,     /* (the narrowest page: twice or four times it where the glyphs need it) */
	H2_FONT_ATLAS_GLYPHS = 95,     /* (characters 32..126, glyph character - 32) */
	/* (then 160..255 and the weapon pictures U+E110..U+E12F, as the font
	tag made from the file has them: h2_font_atlas_glyph) */
	H2_FONT_ATLAS_ALL = 95 + 96 + 32,
};

struct h2_font_atlas_glyph
{
	short x, y, width, height;      /* (on the page; width 0: none drawn) */
	real advance, origin_x, origin_y; /* (the left from the pen, the top above the baseline) */
	real origin_step;               /* (the Xbox disc's Conduit, h2_hud.c's and h2_menu.c's lines: what a glyph steps on by past its advance - its origin where that is to the right) */
};

struct h2_font_atlas
{
	unsigned char *bgra;
	short width, height;
	real scale;                     /* (the screen's pixels a pixel of the file made from) */
	real ascent, descent;
	char file[80];
	struct h2_font_atlas_glyph glyphs[H2_FONT_ATLAS_ALL];
};

boolean h2_font_atlas_make(long table_index, real scale, struct h2_font_atlas *atlas);
/* (h2_hud.c, h2_menu.c) the font made by h2_font_atlas_make at that scale
(the first time; the least used of those made let go for a new one), its
page *page: NULL none (no font files, or HALO_H2_SHARP_FONTS=0) */
struct bitmap_data;
struct h2_font_atlas const *h2_font_atlas_get(long table_index, real scale, struct bitmap_data **page);
/* (a map's tags let go) every page made */
void h2_font_atlases_let_go(void);
/* the atlas's glyph of a character of the font file (32..126, 160..255,
U+E110..U+E12F); NULL none */
struct h2_font_atlas_glyph const *h2_font_atlas_glyph(struct h2_font_atlas const *atlas, long character);
/* (rasterizer_text.c) the engine's text in font tag `font_index` - the
HUD's messages, kill lines, prompts and the scoreboard, the terminal's
lines -, when the tag is remade from Halo 2's font file: the same font at
the display's pixels (*pixels of them a unit of the 480 lines), its page
*page. NULL: the tag's own characters drawn (no font files, or
HALO_H2_SHARP_FONTS=0) */
struct h2_font_atlas const *h2_font_tag_atlas(long font_index, struct bitmap_data **page, real *pixels);
/* (h2_hud.c) whether the font files last found are the Xbox disc's (their
units 2), not MCC's */
boolean h2_font_files_xbox(void);
/* font `table_index`'s capitals' height (its H's) in MCC's pixels; 0 none */
real h2_font_cap_height(long table_index);

#endif
