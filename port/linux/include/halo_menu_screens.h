/*
HALO_MENU_SCREENS.H

The Chupathingy menus' settings pages drawn on the overlay, as the Delta
Guide is (port/linux/game/menu_screens.c): Video Setup, Audio Setup,
Network Setup and Delta Privacy, in place of their pages of widgets while
display.menus_engine is "overlay". Only with HALO_GUIDE (not on the
consoles, which have the Xbox's menus).
*/

#ifndef HALO_MENU_SCREENS_H
#define HALO_MENU_SCREENS_H

struct halo_ui_pointer;

/* the page of widgets named (its tag's name, "pc\\chupathingy\\settings\\
video_settings_screen") opened on the overlay instead, when
display.menus_engine says so: TRUE if it was */
boolean menu_screens_open_in_place_of(char const *tag_name);
/* whether one is up, taking the input; each frame: update (debug.menu_open's
"settings/video" and so on, to look at one), process, the pointer, render */
boolean menu_screens_active(void);
void menu_screens_update(boolean menu_open);
void menu_screens_process(void);
void menu_screens_pointer(struct halo_ui_pointer const *pointer);
void menu_screens_render(void);

#endif
