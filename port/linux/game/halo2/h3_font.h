/*
H3_FONT.H

Halo 3's fonts from the disc's maps\fonts\font_package.bin (h3_font.c). A
font is named by Halo 3's text widget "custom font" id (0 terminal, 1 body,
2 title, 3 super large, 4 large body, 6 full screen HUD, 7 English body,
8 HUD numbers, 9 subtitle, 10 main menu: Assembly's plugin names).
*/

#ifndef __H3_FONT_H
#define __H3_FONT_H

/* (a font id past Halo 3's: this port's own small-text face, Cyborg Interface Gothic, as a Halo 3 font - a capital
11 font pixels tall, Halo 3's HUD lines' -, for text that has no Halo 3 font to draw it: MCC's files have no font
package. Ready by itself, whatever h3_font_ready says; none where the build has no overlay fonts) */
#define H3_FONT_OURS 16
/* (MCC's icon package's menu font - the controller's buttons at U+E100..., no letters -, h3_font.c's
icons_load; also drawn by every font for a button's picture it lacks. None with the disc's files) */
#define H3_FONT_ICONS 17

boolean h3_font_ready(void);
boolean h3_font_has(short font_id, wchar_t character);
short h3_font_ascent(short font_id);
short h3_font_descent(short font_id);
float h3_font_measure(short font_id, wchar_t const *text, long count);
boolean h3_font_draw(short font_id, wchar_t const *text, long count, float x, float baseline, float scale, pixel32 color, short blend);
void h3_font_transform(float const *matrix);
/* one character's glyph of a font: its advance, its bitmap's size and place from the pen (origin x right of it, origin
y up from the baseline to the bitmap's top), all in font pixels, and its window in the font's texture; FALSE none */
struct bitmap_data;
struct h3_font_glyph
{
	short advance, width, height, origin_x, origin_y;
	float u0, v0, u1, v1;
	struct bitmap_data *texture;
};
boolean h3_font_glyph(short font_id, wchar_t character, struct h3_font_glyph *glyph);
/* a weapon's picture, a character of the HUD's font (U+E112 up), from the font package or, where there is none, MCC's
icon package; FALSE none */
boolean h3_font_picture(wchar_t character, struct h3_font_glyph *glyph);
void h3_font_picture_draw(struct h3_font_glyph const *glyph, float x, float bottom, float scale, pixel32 color);
void h3_font_discard(void);

#endif
