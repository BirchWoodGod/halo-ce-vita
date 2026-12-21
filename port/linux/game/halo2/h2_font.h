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

#endif
