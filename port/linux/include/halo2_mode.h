/*
HALO2_MODE.H

Halo 2's maps as an early mode (port/linux/game/halo2_mode.c): whether it is
on, and where the player's own Halo 2 files are. The mode is picked as the
packs' menus are (game.pack_menus = "halo2", the setup screen's Play list,
--mode halo2), but it has no ui.map: the menus stay the game's own.

A build has the mode only with HALO_HALO2 (configure.py --halo2, on for the
Linux desktop builds); without it every function here is constant and the
engine's calls into the mode compile away.
*/

#ifndef HALO2_MODE_H
#define HALO2_MODE_H

/* the mode's id: game.pack_menus = "halo2", --mode halo2 */
#define HALO2_MODE_PACK_ID "halo2"

/* the folder beside maps for a copy of MCC's halo2/h2_maps_win64_dx11 */
#define HALO2_MODE_FOLDER "maps_halo2"

/* the folder's Xbox path, with its separator: Halo 2's map files and its
.dat files are read from here (xbox_files.c gives MCC's own folder for it
when the data root has none) */
#define HALO2_MODE_MAPS_PATH "d:\\" HALO2_MODE_FOLDER "\\"

/* Halo 3 mode the same way (game.pack_menus = "halo3", --mode halo3): Halo
3's maps from MCC's halo3/maps, or a maps_halo3 folder beside maps */
#define HALO3_MODE_PACK_ID "halo3"
#define HALO3_MODE_FOLDER "maps_halo3"
#define HALO3_MODE_MAPS_PATH "d:\\" HALO3_MODE_FOLDER "\\"
/* Halo 3: ODST, an Alpha (game.pack_menus = "halo3odst": its Play pick,
launcher.c, listed only with ODST's files here): Halo 3 mode on ODST's maps, which are Halo 3's engine's. Its
maps keep the mode's maps_halo3 paths and "@halo3" names (halo2_files.c
gives ODST's folder for them). Offline only */
#define HALO3ODST_MODE_PACK_ID "halo3odst"
#define HALO3ODST_MODE_FOLDER "maps_halo3odst"
/* which of Project Ark's games' modes is on: 2 Halo 2's, 3 Halo 3's, 0 none
(picked, in this build, with the player's files here) */
int halo2_mode_game(void);
/* (h2_menu.c, h3_menu.c) the game's button layout changed on its own menu:
every controller's buttons made again (controller_layout.c) */
void halo2_mode_controls_changed(void);
/* whether one of them is on (the two share the mode's memory layout, its
offline rules and its fixed tick); halo3_mode_active: Halo 3's */
boolean halo2_mode_active(void);
boolean halo3_mode_active(void);
/* whether Halo 3 mode plays ODST's maps (ODST's id picked, with its files here) */
boolean halo3odst_mode_active(void);
/* (render.c, models.c) Halo 3 mode: the sky model drawn depth-tested - its parts hide one another
by distance (a level's backdrop mountains in front of its cloud layers and dome) - before the scene,
the depth cleared after it. HALO_H3_SKY_DEPTH=0: drawn as Halo CE draws a sky, in part order */
#ifdef HALO_HALO2
boolean halo3_mode_sky_depth(void);
/* (render.c, h3_frame.c) the near plane that sky is drawn with; 0: the scene's */
float halo3_mode_sky_z_near(void);
#else
/* (combined build: compiled out where there is no Halo 3 mode, so those builds'
render.c and models.c stay as they were) */
#define halo3_mode_sky_depth() FALSE
#define halo3_mode_sky_z_near() 0.0f
#endif

/* a line in debug.txt, in Halo 2 mode only */
void halo2_mode_log(char const *format, ...);

/* (cache_files_windows.c) the file for map_name in Halo 2 mode: the player's
MCC map itself (maps_halo2's, or MCC's own folder), read in place, its level
prepared to be made in memory as it loads (halo2_mode_direct_header) - no
level file is made. FALSE, path untouched, for a map that is not Halo 2's or
outside the mode; TRUE with path empty if it is Halo 2's and could not be
prepared (logged) */
boolean halo2_mode_map_path(char const *map_name, char *path, long size);

/* (physical_memory_map.h) the tag cache's size: Halo 2 mode's 64 MB, Halo 3
mode's HALO3_MODE_TAG_CACHE_SIZE, else halo_size - asked for before the
first allocation, the same all run */
unsigned long halo2_mode_tag_cache_size(unsigned long halo_size);
/* (Halo 2 mode's: 64 MB, a mission's tags and a structure BSP's part; a
console may have less - HALO_CONSOLE_HALO2_TAG_CACHE_SIZE,
halo_console_features.h: Lockout's tags and BSP are 21 MB) */
#ifdef HALO_CONSOLE_HALO2_TAG_CACHE_SIZE
#define HALO2_MODE_TAG_CACHE_SIZE ((unsigned long)(HALO_CONSOLE_HALO2_TAG_CACHE_SIZE))
#else
#define HALO2_MODE_TAG_CACHE_SIZE 0x4000000UL
#endif
/* (Halo 3 mode only: its missions' tags and a structure BSP's part; no more
than physical_memory_map.h's TAG_CACHE_MAXIMUM_SIZE. 96 MB, and more in
the 64-bit desktop clients: halo_port_capacity.h, a Halo 3 level's room) */
#if defined(HALO_CONSOLE_HALO2_TAG_CACHE_SIZE)
/* (a console with a smaller Halo 2 mode cache has no room for a larger one
in Halo 3 mode: a Halo 3 map with more is refused as too big) */
#define HALO3_MODE_TAG_CACHE_SIZE HALO2_MODE_TAG_CACHE_SIZE
#elif defined(HALO_VITA_CONSOLE)
/* (the Vita: its 128 MB of contiguous memory holds the game state and the
texture cache too. 56 MB: a multiplayer map's tags and structure BSP -
Guardian's are 47 MB -, no mission's) */
#define HALO3_MODE_TAG_CACHE_SIZE 0x3800000UL
#else
#include "halo_port_capacity.h"
#define HALO3_MODE_TAG_CACHE_SIZE HALO_PORT_H3_TAG_CACHE_SIZE
#endif

/* (cache_files.c) the tag cache's fill before a map's tags and around its
structure BSPs, size bytes at start: TRUE when Halo 3 mode did it (the
64-bit desktop clients' larger tag cache, cleared only as far as levels
have written: halo2_mode.c), FALSE for the loader to fill them with 0xCD */
boolean halo3_mode_tag_cache_fill(void *tag_cache, void *start, unsigned long size);

/* (halo_port_capacity.h) the game state's address: Halo 2 mode's, above its
tag cache, else halo_base */
unsigned long halo2_mode_game_state_base(unsigned long halo_base);

/* (cache_files.c) whether map_name (as a game names it, its path or its bare
name) is a Halo 2 map in maps_halo2: Halo 2 mode only */
boolean halo2_mode_map_installed(char const *map_name);
/* whether the mode is on and map_name is no map of its game (nor Halo's ui
map, its menus' level): cache_files_map_loadable refuses it, the reason in
reason when given */
boolean halo2_mode_refuses_map(char const *map_name, char *reason, long reason_size);
/* (the dedicated server's playlist and sv_map) whether map_name is one of
Halo 2's multiplayer maps in maps_halo2: Halo 2 mode only, never a campaign
level */
boolean halo2_mode_multiplayer_map(char const *map_name);
/* whether map_name's file in the mode's folder is a custom map, not one of
its title's stock maps: an MCC Workshop item's (its package beside it,
links followed), or one whose file name is no stock map's. A map's identity
is its package and its file's name, never its header's name or scenario
path (port/linux/game/halo2/mcc_custom_map.h). FALSE outside the modes */
boolean halo2_mode_map_custom(char const *map_name);
/* the same for the level loaded now: the stock maps' own fixes and looks,
keyed on their names, are for the stock maps alone */
boolean halo2_mode_loaded_map_custom(void);
/* a custom map's own name and description (its per-map JSON's Title and
Description, in the player's language where it has it; the name its file's
when it has none), UTF-8: FALSE for a stock map */
boolean halo2_mode_custom_map_text(char const *map_name, char *name, long name_size, char *description,
	long description_size);
/* (titles.c) the title whose maps include map_name, as a closed game of
another title names it: 2 (Halo 2) when this build has Halo 2 mode and the
player's Halo 2 files have it as a multiplayer map; to a copy in Halo 3 mode,
3 (Halo 3) when its Halo 3 files have it as one; else 0 */
int halo2_mode_title_of_map(char const *map_name);
/* whether map_name is one of a title's (2: Halo 2, 3: Halo 3) multiplayer
maps in the player's files of that title, whichever this copy plays (a
listed game that does not say its title, on a map of both: browser.c) */
int halo2_mode_title_has_map(int title, char const *map_name);
/* (titles.c) whether this copy can play a game of title (2: Halo 2, with
this build's Halo 2 mode and the player's files here) */
int halo2_mode_title_playable(int title);
/* a game of title picked in a game list, by its invite link or its address
(host order; 0 for none): this copy started again in that title's mode to
join it (launcher.c); FALSE when it can't be */
boolean halo2_mode_switch_to_title(int title, char const *link, unsigned long address);

/* (cache_files_windows.c) the header of the Halo 2 level map_name, prepared
by its resolve (halo2_mode_map_path) and made in memory as it loads: no
file holds it. FALSE outside the mode or for any other map */
boolean halo2_mode_direct_header(char const *map_name, void *header);

/* (game.c) a map's blocking load begun (on) and over (off): a Halo 3
level's loading screen goes up for it, not for the lobby's precache, which
reads the level's header while the host's countdown runs */
void halo2_mode_level_load(char const *map_name, boolean on);

/* (cache_files_windows.c) size bytes at offset of the loading level's
virtual file (its kit's data, BSP stubs, pixels), into buffer */
boolean halo2_mode_direct_read(unsigned long offset, unsigned long size, void *buffer);

/* (cache_files_windows.c) the level map_name's slot holds another map now:
what was made for it let go */
void halo2_mode_direct_unload(char const *map_name);

/* (cache_files.c) the level map_name's tags made into tags (room bytes), its
header made whole; FALSE, why said, if it could not be made */
boolean halo2_mode_direct_make(char const *map_name, void *tags, unsigned long room, void *header, char *why,
	long why_size);

/* (cache_files.c) a level's tags made after its own as its header names
them, *tag_data_size grown by them; TRUE for a map with none */
boolean halo2_mode_tags_made(void const *header, void *tags, unsigned long *tag_data_size, unsigned long room,
	char const *map_name);

/* (cache_files.c) the largest file a map's header may give: a Halo 3 mode
mission made in parts ('h3lv' at 0x700) names its parts' windows of its
virtual file past the Xbox's 0x11600000 */
long halo2_mode_file_length_limit(void const *header);
/* (cache_files.c, the tag check) the size of the tags checked - a Halo 3
mission made in parts: with its first part's image after them -, the check's
graph rules set first (halo2_hooks.h), and the tags' own size set back after
it */
void halo2_mode_tags_check_begin(void);
long halo2_mode_tags_check_size(long tag_data_size);
void halo2_mode_tags_checked(long tag_data_size);
/* (cache_files.c) a Halo 2 level's tags loaded: its sounds and its bitmaps'
sources opened (the player's MCC .dat files, read in place) */
void halo2_mode_level_loaded(char const *map_name, long scenario_tag_index);

/* (cache_files.c) a map's tags unloaded: a Halo 2 level's sounds let go,
before the sound cache closes, then its bitmaps' sources, after the
texture cache */
void halo2_mode_level_sounds_unloaded(void);
void halo2_mode_level_unloaded(void);

/* (cache_files_windows.c) a read of a Halo 2 level's bitmap pixels that its
sources serve (a bitmap left in textures.dat, or made full size on demand):
TRUE with *read set, served; FALSE for any other read */
boolean halo2_mode_bitmap_read(long tag_index, long offset, long size, void *buffer, boolean *read);

/* (tag_schema_render.c) whether size bytes of pixels at offset are a Halo 2
mode level's left in the player's textures.dat (h2_texture_source.h's
range, above any file's length), which the level's reads serve */
boolean halo2_mode_pixels_range_contains(long offset, long size);

/* (cache_files.c) a map was loaded: the mode's per-map answers asked again */
void halo2_mode_map_loaded(void);
/* tests: HALO_MADE_TAGS_LOG=1 logs the loaded level's tags by number */
void halo2_mode_made_tags_log(void);

/* (ui_map_list.c) the Halo 2 maps of the player's folder, multiplayer or
campaign ones, each given to found with its title (its file's name for one
of no known title); how many. None outside the mode. A map's game name is
<file>@halo2 (Chupathingy's pack notation), or its bare file name */
long halo2_mode_list_maps(boolean campaign, void (*found)(char const *file, char const *title, void *context),
	void *context);

/* (ui_map_list.c) a Halo 2 map's own picture (Project Ark's h2_map_picture.c:
its MCC map's preview, made as it is first shown): the menus' frame for it,
NONE for none; and the picture of such a frame - TRUE for one of them, the
bitmap NULL while it is made */
short halo2_mode_map_picture_frame(char const *file);
boolean halo2_mode_map_picture(short frame, void **bitmap);

/* Halo 2's own name for the map file (zanzibar: Zanzibar), else file */
char const *halo2_mode_map_title(char const *file);
char const *halo2_mode_title_map_title(int title, char const *file);

/* whether a game on another machine is not joined: in Halo 2 mode, one
whose host is not on this network (system link plays: the host's address
private, link-local or loopback - network_rules_address_is_local); online
games not yet (the player is told) */
struct network_game_client;
/* (map_name: the game record's map name field, 128 bytes, a custom map's
whole identity in its last 64: halo2_mode_map_name_identity) */
boolean halo2_mode_join_refused(char const *map_name, unsigned long version, struct network_game_client *client);
/* (cache_files_map_choose) a host's game record's map name (size bytes):
on a custom map, its whole identity after the name (bytes 64 to 127: its
Workshop item, ModVersion and the SHA-256 of the whole map file and its
package's metadata, delta_content_custom_pack), else those bytes cleared.
Nothing outside the modes */
void halo2_mode_map_name_identity(char *map_name, long size);

/* (builds with the modes) Halo 3 mode with its front end in use: a refused join's reason is taken for the front
end's own dialog (TRUE); FALSE: the caller says it as before, in the system's message box */
boolean halo2_mode_join_message(char const *text);
/* (builds with the modes) whether joins are made from Halo 3's front end, which then opens its lobby for them */
boolean halo2_mode_front_end_joins(void);
/* (builds with the modes) a refused join's line said as the mode says its own: Halo 2's error dialog, Halo 3's front
end's dialog, else the system's message box (halo2/h2_workshop_join.c's lines) */
void halo2_mode_join_refusal_show(char const *message);
/* why the mode refused the last join, as the player was told ("" none) */
char const *halo2_mode_join_refusal(void);
/* whether the mode's files are MCC's, which a Halo 2 or Halo 3 Workshop map plays on */
boolean halo2_mode_workshop_files_mcc(void);

/* a Halo 2 or Halo 3 mode map's identity, the version a host sends in its
game record (cache_files_map_version): which files it is (its top 4 bits:
1 the Xbox's, 2 MCC's, 3 the Xbox 360's) and a digest of the map file and
of its shared.map, so a client of other files is told before the game
starts (halo2_mode_join_refused) rather than never loading the level. 0 for
any other map, or outside those modes; a host of 0 is checked for nothing,
except on a custom map. A custom map's has its top bit set (8 above its
files' kind) and its 16 map bits from its whole digest; 0 if it can't be
read whole */
unsigned long halo2_mode_map_identity(char const *map_name);

/* whether a machine from elsewhere is kept out of this one's game: in Halo
2 mode, one whose address (host order) is not on this network */
boolean halo2_mode_remote_machine_refused(unsigned long address);

#endif
