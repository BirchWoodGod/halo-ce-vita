/*
HUD_BUTTONS.H

A game's prompts' buttons in HD (input.hud_buttons: hud_buttons.c).
*/

#ifndef HUD_BUTTONS_H
#define HUD_BUTTONS_H

/* a HUD message's button icon (the HUD globals' button icons' index) drawn
in HD in the box the map's picture takes (the HUD's pixels: x, top, width,
height), at alpha; FALSE where it is not (input.hud_buttons is "classic",
or the button has no HD picture): the map's picture is drawn then */
boolean hud_buttons_draw(short icon_index, real x, real top, real width, real height, real alpha);

/* a point of the menus' drawn in the overlay's place (its 640x480 of the
window) for the view being drawn: moved by the view's corner, so a split
screen player's menu's prompts are drawn in that player's view */
void hud_buttons_view_origin(float *x, float *y);

#endif
