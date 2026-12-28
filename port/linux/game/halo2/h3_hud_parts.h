/*
H3_HUD_PARTS.H

What the parts of Halo 3's HUD kept in files of their own draw with
(h3_hud.c's canvas, textures and text): the HUD's canvas is the HUD globals'
resolution high and as wide as the view; a point of it goes to the screen
through the helmet's curve.
*/

#ifndef __H3_HUD_PARTS_H
#define __H3_HUD_PARTS_H

#include "cseries.h"
#include "math/integer_math.h"

struct bitmap_data;
struct h3_cache;

/* whether Halo 3's HUD is read for this level (Halo 3's, not ODST's), and a
number that changes each time it is read again: what a part made from the
map is dropped by */
boolean h3_hud_parts_ready(void);
unsigned long h3_hud_parts_serial(void);
/* the level's map, open (NULL: none) */
struct h3_cache *h3_hud_parts_cache(void);

/* the canvas of the view being drawn: its size (canvas units), a canvas
unit in screen pixels, and a point of it on the screen - through the
helmet's curve, or flat */
float h3_hud_parts_width(void);
float h3_hud_parts_height(void);
float h3_hud_parts_scale(void);
void h3_hud_parts_point(float x, float y, boolean curved, float *screen_x, float *screen_y);
/* the HUD globals' dynamic colour (0..31; red, green, blue, each 0..1) */
float const *h3_hud_parts_global_color(short index);
/* a HUD colour channel (0..1) as the HUD's colour write puts it on the screen */
float h3_hud_parts_encode(float c);
/* the motion sensor's middle on the canvas and its radius (the HUD globals') */
void h3_hud_parts_sensor(float *center, float *radius);

/* a texture of the HUD's own (BGRA bytes, a power of two each way) */
struct bitmap_data *h3_hud_parts_texture_new(long width, long height, unsigned char const *bgra);
void h3_hud_parts_texture_update(struct bitmap_data *bitmap, unsigned char const *bgra);
void h3_hud_parts_texture_free(struct bitmap_data *bitmap);

/* a quad on the screen (pixels: top left, top right, bottom right, bottom
left), a texture's window on it (NULL: plain white), tinted; premultiplied:
drawn source + destination x (1 - alpha) */
void h3_hud_parts_quad(struct bitmap_data *bitmap, float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color,
	boolean premultiplied);
/* a rectangle of the canvas, through the curve or flat: a texture's window
(NULL: plain white), tinted */
void h3_hud_parts_rectangle(struct bitmap_data *bitmap, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
	pixel32 color, boolean curved);
/* the HUD's stroke text (where Halo 3's fonts are not installed): a line's
width, and a line drawn with its cap top at the canvas's (x, y) */
float h3_hud_parts_text_width(char const *text, float height);
void h3_hud_parts_text(char const *text, float x, float y, float height, float const *rgb, float alpha);

/* whether the HUD's sprites are drawn premultiplied (source x 1 + destination
x (1 - alpha)), and a colour (0..1 each) at an alpha written as the HUD writes
its colours: premultiplied, the colour times the alpha */
boolean h3_hud_parts_premultiplied(void);
pixel32 h3_hud_parts_color(float const *rgb, float alpha, boolean premultiplied);

/* Halo 3's film bar, the map's ui\chud\saved_film, drawn on the canvas (h3_hud_canvas_begin's) for a film's length and
time played (seconds), its progress and how far it has played (shares of its length), and a clip's start (a share of
its length) while one is recorded: FALSE when the map has none */
boolean h3_hud_saved_film_draw(short local_player_index, float duration, float position, float progress, float buffered, float rate);

#endif
