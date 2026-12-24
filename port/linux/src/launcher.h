/*
LAUNCHER.H

Chupathingy's own screen before the game (launcher.c): the same window, run
before any map loads, with no map's art or fonts. It shows the player's maps
by family with their state and folders, adds maps from a disc image or an
installer, and sends the logs. Then PLAY hands the window to the game.

It opens on the first start without the Xbox maps (Welcome, in place of the
message boxes), when the maps folder isn't right (Maps), with --setup, with
Shift or a controller's Back (View) held while the game starts, or every
time with launcher.show_at_start = "always". A run nobody watches
(platform_run_is_unwatched), the dedicated server and Android never show
it. The Steam Deck's Game Mode does: it is drawn in the game's own window,
and its UPDATES tab installs with no system dialog (updater_install_begin).

The desktop builds with the overlay (HALO_GAME_BROWSER) have it; the others
keep the message boxes (sdl_platform.c), and a console with screens of its
own for the start (HALO_CONSOLE_SETUP_SCREENS) has those. A console with the
game list (HALO_CONSOLE) has neither: its own start, as before.
*/

#ifndef __HALO_LAUNCHER_H
#define __HALO_LAUNCHER_H

#if defined(HALO_GAME_BROWSER) && !defined(HALO_ANDROID) && !defined(HALO_SERVER) && \
	!defined(HALO_CONSOLE_SETUP_SCREENS) && !defined(HALO_CONSOLE)
#define HALO_LAUNCHER 1
#endif

#ifdef HALO_LAUNCHER
#include <stddef.h>
/* the first start without the Xbox maps (platform_offer_game_data): Welcome,
for the game folder destination (size bytes). Nonzero once destination has
the Xbox maps; the player may point at a folder that has them elsewhere
(paths.data is written), which destination then is. Quits if the player
does. */
int launcher_welcome(char *destination, unsigned long size);

/* the maps folder isn't the Xbox maps (data_check_maps): the launcher opens
on Maps when the window opens, rather than the game quitting */
void launcher_open_on_maps(void);
/* ... saying status there (Halo 2 mode without a map for its kit) */
void launcher_open_on_maps_saying(const char *status);

/* the window and its OpenGL context made (platform_video_initialize): the
launcher, when something asked for it; returns when the player picks PLAY */
void launcher_at_start(void);

/* the menus' SETUP (launcher.menu_entry): Chupathingy started again on this
screen (--setup), and this one quits; 0 if it could not be started */
int launcher_restart_to_setup(void);
/* a game of another title picked in a game list (titles.h): Chupathingy
started again in that title's mode (its id, "halo2"), which joins the game
by its invite link or its address and comes back to this copy's mode once
the player leaves it (launcher_title_return); 0 if it could not be */
int launcher_switch_title(const char *mode, const char *link, const char *address);
/* whether this copy was started for another title's game, and starting
again in the mode it came from */
int launcher_title_switched(void);
void launcher_title_return(void);
/* the title launcher_title_return starts again in, as players read it
("Halo 2 (Xbox)", "Halo: Combat Evolved") */
void launcher_title_return_name(char *text, size_t size);
#endif

#endif
