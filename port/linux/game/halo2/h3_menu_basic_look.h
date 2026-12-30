/*
H3_MENU_BASIC_LOOK.H

The basic front end's Halo 3 look (h3_menu_basic_look.c): what
h3_menu_basic.c draws its screens over and with, from the pictures of the
player's own multiplayer maps. In the menus' 640 x 480 layout. Nothing is
drawn, and h3_menu_basic_look_on is FALSE, without the overlay, without the
pictures, or with HALO_H3_BASIC_PLAIN=1.
*/

#ifndef __H3_MENU_BASIC_LOOK_H
#define __H3_MENU_BASIC_LOOK_H

#include "cseries.h"

/* whether the screens are drawn with the look (the pictures read the first time it is asked) */
boolean h3_menu_basic_look_on(void);
/* the space behind the menu, the whole window */
void h3_menu_basic_look_backdrop(void);
/* the menu's field: header high, then its wash down */
void h3_menu_basic_look_panel(float x, float y, float width, float height, float header);
/* a focused row's band; FALSE: not drawn */
boolean h3_menu_basic_look_band(float x, float y, float width, float height);
/* a rule across the window at y (x and width: the plain look's); FALSE: not drawn */
boolean h3_menu_basic_look_line(float x, float y, float width);
/* the logo's text */
void h3_menu_basic_look_title(float x, float y, float size, char const *text);
/* a roster row of the player's own drawn over its bar: its emblem's width */
float h3_menu_basic_look_roster_own(float x, float y, float width, float height);
/* the lobby's card of the player: the emblem, size high, and the species */
void h3_menu_basic_look_card(float x, float y, float size);

#endif
