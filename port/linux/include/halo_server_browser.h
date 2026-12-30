/*
HALO_SERVER_BROWSER.H

The PC menus' Server Browser (Join Game's SERVER BROWSER mode,
port/linux/game/menu_functions.c) and the games on Halo PC (Custom Edition)
maps among those it lists (port/linux/game/server_browser.c).

The browser lists the public games' listings (p2p_lobby.c) and, with the
game list (HALO_GAME_BROWSER), the games of stats.chupathingy.org's list. A game
on a Halo PC map has its map as <file>@ce (Custom Edition) or <file>@md
(HaloMD) in either (halo_map_families.h). Such a game is named as the menus'
map list names the map (ui_map_list.c), marked HALO PC or HALOMD, and joined
only where it can be played: with the map in its family's folders, on a
build with Halo PC map support (HALO_CUSTOM_EDITION).
*/

#ifndef HALO_SERVER_BROWSER_H
#define HALO_SERVER_BROWSER_H

/* why a game on this map can't be joined here (its family's folders lack
the map, or the build plays no Halo PC maps), in message; FALSE if nothing
stops it */
boolean server_browser_map_blocked(char const *map, wchar_t *message, short length);
/* whether a game's missing map may be downloaded (a Custom Edition map, as
network.map_downloads says): its join goes on, and Online Games offers the
map once the host names it (port/linux/game/browser_screen.c) */
boolean server_browser_map_downloadable(char const *map);

#endif
