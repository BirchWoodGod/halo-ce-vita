/*
H3_FONT.H

Halo 3's fonts from the disc's maps\fonts\font_package.bin (h3_font.c). A
font is named by Halo 3's text widget "custom font" id (0 terminal, 1 body,
2 title, 3 super large, 4 large body, 6 full screen HUD, 7 English body,
8 HUD numbers, 9 subtitle, 10 main menu: Assembly's plugin names).
*/

#ifndef __H3_FONT_H
#define __H3_FONT_H

boolean h3_font_ready(void);
boolean h3_font_has(short font_id, wchar_t character);
short h3_font_ascent(short font_id);
short h3_font_descent(short font_id);
float h3_font_measure(short font_id, wchar_t const *text, long count);
boolean h3_font_draw(short font_id, wchar_t const *text, long count, float x, float baseline, float scale, pixel32 color, short blend);
void h3_font_transform(float const *matrix);
void h3_font_discard(void);

#endif
