/*
H3_EMBLEM.H

(Halo 3 mode) a player's emblem as Halo 3's interface shows it, made from the
open map's own tags for the screens that have a place for one - the lobby's
roster, the scoreboard, the carnage report (h3_emblem.c). The emblem is the
appearance's six numbers (h3_appearance.h): its icon, its background, its
toggle and its three colours, each colour a number in the profile colours
(the globals' list, matg). It is made by the rule the front end makes the
profile's own emblem by for its roster (h3_menu.c): the icon - an image of
ui\halox\common\common_bitmaps\emblems, its red, green and blue masks in the
emblem's first, second and third colour - over its field in the third
colour, cut to the background's shape (an image of the EMBLEM pane's
emblem_backgrounds_ui, where the map has it; the whole field where not).
*/

#ifndef H3_EMBLEM_H
#define H3_EMBLEM_H

#include "h3_cache.h"

enum
{
	/* the most profile colours kept (the 360's and MCC's lists have 30) */
	H3_EMBLEM_PALETTE = 32,
	/* the emblem's six numbers: icon, background, toggle, then the three colours' */
	H3_EMBLEM_NUMBERS = 6,
};

/* the profile colours (0xRRGGBB) of the map's globals, up to most: their count, 0 none */
long h3_emblem_palette(struct h3_cache *cache, unsigned long *colours, long most);

/* the profile colours of the Halo 3 level being played (its own globals'), read once a map; 0 none (no Halo 3 level
in, or none it can read) */
long h3_emblem_level_palette(unsigned long *colours, long most);

/* the emblem made from the map's sheets in the palette's colours (a colour number past the palette's the first
colour): RGBA, side by side texels, a power of two (its own heap: h3_emblem_free); NULL where the map has no emblem sheet,
or no pixels of it */
unsigned char *h3_emblem_rgba(struct h3_cache *cache, unsigned char const *emblem, unsigned long const *palette, long palette_count,
	unsigned long *side);
void h3_emblem_free(unsigned char *rgba);

/* the emblem's three colours (0xRRGGBB) by the palette, as the front end colours the profile's own: the first, the
second (the first again where the toggle number is 1, its Toggle Icon Off), the background's; an emblem of six 0s (none
chosen) in the front end's stand-in colours for a profile that has chosen none */
void h3_emblem_colours(unsigned char const *emblem, unsigned long const *palette, long palette_count, unsigned long *colours);

#endif
