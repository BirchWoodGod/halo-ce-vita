/*
HALO_UI_MAP_LIST.H

The menus' list of multiplayer maps on the native builds
(port/common/ui/game/ui_map_list.c): the Xbox's thirteen, as they were, then the
Custom Edition maps, named with [CE], with Halo PC's names, descriptions and
pictures of them, then HaloMD's maps, named with [MD] (halo_map_families.h).
The multiplayer map list, its rows and the lobby (source/interface) ask it in
place of the game's fixed thirteen.
*/

#ifndef HALO_UI_MAP_LIST_H
#define HALO_UI_MAP_LIST_H

struct bitmap_data;

/* a row's strings (ui_map_list_string_index) */
enum
{
	/* its name in the map list's narrow boxes: two lines, the name then [CE]
	or [MD] */
	_ui_map_list_string_name,
	_ui_map_list_string_description,
	/* its name on one line, for the lobby */
	_ui_map_list_string_lobby_name,
	/* its game's type in the lobby (a campaign level's: co-op) */
	_ui_map_list_string_game_type,
	/* its name over its picture in the map lists' description pane: the
	lobby's, but an MCC map's plain name, broken between words to fit */
	_ui_map_list_string_pane_name,
	NUMBER_OF_UI_MAP_LIST_STRINGS
};

/* the list anew: the game's thirteen Xbox map names, then those found */
void ui_map_list_refresh(char *const *xbox_maps);

/* the map choosers' view of the multiplayer maps: those of a source (where
they come from), in an order, matching a search; the default view (all, the
list's own order, no search) is the list as it is built. The rows below
count the view: a map it leaves out is still found by name
(ui_map_list_find), after the campaign's levels */
enum
{
	_ui_map_list_source_all,
	_ui_map_list_source_xbox,
	_ui_map_list_source_ce,
	_ui_map_list_source_md,
	_ui_map_list_source_mcc,
	NUMBER_OF_UI_MAP_LIST_SOURCES
};
enum
{
	_ui_map_list_sort_default,
	_ui_map_list_sort_name,
	_ui_map_list_sort_recent,
	NUMBER_OF_UI_MAP_LIST_SORTS
};
/* search (UTF-8; NULL or "" for none) matches a map's name, and an MCC
map's package's ModInfo.json and CampaignInfo.json (its title, author and
words), letters in any case */
void ui_map_list_view_set(short source, short sort, char const *search);
/* whether the lists offer MCC maps now: not while hosting a network game */
boolean ui_map_list_mcc_offered(void);
/* changes with each new view or list, for a list widget to take its rows again */
unsigned long ui_map_list_view_serial(void);
/* whether the list has maps of a source (all: any) */
boolean ui_map_list_source_present(short source);
/* their words, the same in every menu set: "All", "Xbox", "CE", "MD",
"MCC"; "Default order", "A-Z", "Recently added"; and as config has them:
"all", "xbox", "ce", "md", "mcc"; "default", "az", "recent" */
char const *ui_map_list_source_name(short source);
char const *ui_map_list_sort_name(short sort);
char const *ui_map_list_source_key(short source);
char const *ui_map_list_sort_key(short sort);
short ui_map_list_source_from_key(char const *key);
short ui_map_list_sort_from_key(char const *key);
/* the map sets (the Guide's builds: ui_map_list.c): the multiplayer maps by
where they come from, the Xbox's, Custom Edition's, HaloMD's, Halo PC's,
MCC's, then each map pack's, in the list's order; each one's name ("Custom
Edition", a pack's "Halo CE+ Xbox") and tag (HCE, CE+X); the view of one
set's maps alone (NONE: all; UI_MAP_LIST_SET_CAMPAIGN: the campaign's
levels a co-op host picks, alone), which a search looks past; and a row's
set (NONE: none, a level the campaign set's) */
#define UI_MAP_LIST_SET_CAMPAIGN (-2)
short ui_map_list_set_count(void);
void ui_map_list_set_names(short set, char *name, long name_size, char *tag, long tag_size);
void ui_map_list_set_view(short set);
short ui_map_list_set_viewed(void);
short ui_map_list_row_set(long row);
/* a row's map as Select Map details it (UTF-8): its name (without its tag),
its description (the card's text), whether every player has it without a
download (the Xbox's own maps and Halo PC's own), its author (a pack's map
the library knows), and its file as the game opens it (none: FALSE) */
void ui_map_list_row_title(long row, char *name, long size);
void ui_map_list_row_description(long row, char *text, long size);
boolean ui_map_list_row_stock(long row);
boolean ui_map_list_row_author(long row, char *author, long size);
boolean ui_map_list_row_path(long row, char *path, long size);
/* the rows that are multiplayer maps */
long ui_map_list_count(void);
/* those and then the campaign's levels, for hosting network co-op from the
Xbox's map list (builds with HALO_GAME_BROWSER; the maps alone on others) */
long ui_map_list_count_with_campaign(void);
boolean ui_map_list_row_is_campaign(long row);
/* a co-op game's Select Map (ONLINE CO-OP's): the campaign's levels alone,
no multiplayer map (ui_map_list_count then 0, the levels from row 0), on
only while that list is up (ui_widget_port_level_list_deleted turns it
off); every other Select Map has the maps too (#1736) */
void ui_map_list_coop_only(boolean only);
/* whether that view is on: its rows are the levels
(ui_map_list_count_with_campaign), which its search narrows by name */
boolean ui_map_list_coop_only_shown(void);
/* the campaign maps that aren't the Xbox's levels (the maps folder's own,
the map packs', then Custom Edition's, HaloMD's and Halo PC's), found with
the list, and the map name of each, in that order (NULL past them); their
rows come after all the others */
long ui_map_list_custom_campaign_count(void);
char const *ui_map_list_custom_campaign_name(long index);
/* every row, those the view leaves out too (ui_map_list_names has them all) */
long ui_map_list_count_all(void);
/* the rows' map names, for the list widget's items */
char **ui_map_list_names(void);
/* the row of a map's name, or NONE */
long ui_map_list_find(char const *map_name);
/* as ui_map_list_find, the list filled anew for a name it lacks
(ui_widget_event_handler_functions.c, which has the Xbox's names) */
long ui_map_list_lookup(char const *map_name);
/* a row's string list index for one of its strings: an Xbox map's own in
ui.map, or one of this list's (ui_map_list_text) */
short ui_map_list_string_index(long row, short kind);
/* a string of the menus' own past the rows' (a game type's name ui.map
lacks), for a text box's string list index */
enum
{
	_ui_map_list_text_shadowrun_2004,
	_ui_map_list_text_shadowrun_assault,
	_ui_map_list_text_shadowrun_reversed,
	NUMBER_OF_UI_MAP_LIST_TEXTS
};
short ui_map_list_text_index(short text);
/* a row's bitmap frame: an Xbox map's in ui.map, or one of this list's
(ui_map_list_picture) */
short ui_map_list_picture_index(long row);
/* the bitmap of a frame of this list's, or NULL for ui.map's */
struct bitmap_data *ui_map_list_picture(short frame_index);
/* Halo PC's picture of a row of its profile settings (frame of its ui.map's
...\player_profile_edit\profile_options: 4 the speakers, 5 the monitor, 6
the tower with network callouts, 8 the tower with an arrow), read from the
player's Custom Edition ui.map and bitmaps.map, as a frame for
ui_map_list_picture: NONE without them */
short ui_map_list_profile_picture_index(short frame);
/* an MCC catalog map's frame (MCC_MAPS_FIRST_DISPLAY_INDEX and up): its
catalog index, whose own picture (its package's, else Steam's picture of
its Workshop item) mcc_menu_preview_draw draws; NONE for another frame */
short ui_map_list_mcc_picture(short frame_index);
/* the site's picture of a map that has none of its own (a custom map's, a
map pack's, Halo PC's without Halo PC's ui.map: map_art.h; builds with the
game list): a frame of its own for each such row, its entry's, or NONE for
another frame; its pixels (RGBA, rows from the top: map_art_get's rules, never
waits) once had, and the same drawn in a card's box as the menus' cards draw
their pictures (FALSE until had: the unknown level's picture shows) */
short ui_map_list_site_picture(short frame_index);
boolean ui_map_list_site_picture_pixels(short frame_index, unsigned char const **pixels, int *width, int *height, int *serial);
boolean ui_map_list_site_path(short family, char const *file, char *path, long size);
struct rasterizer_dynamic_screen_geometry_parameters;
union rectangle2d;
boolean ui_map_list_site_picture_draw(short frame_index, union rectangle2d const *box, union rectangle2d const *parent_clip,
	unsigned long color, struct rasterizer_dynamic_screen_geometry_parameters *parameters);
/* the frame of the unknown level's picture, drawn when an MCC map has none */
short ui_map_list_unknown_picture(void);
#ifndef HALO_GAME_BROWSER
#define ui_map_list_site_picture(a0) ((void)sizeof(a0), (short)NONE)
#define ui_map_list_site_picture_pixels(a0, a1, a2, a3, a4) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), (void)sizeof(a4), (boolean)0)
#define ui_map_list_site_picture_draw(a0, a1, a2, a3, a4) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), (void)sizeof(a4), (boolean)0)
#endif
/* the text of a string list index of this list's, or NULL for ui.map's */
wchar_t const *ui_map_list_text(short string_list_index);

/* a Custom Edition or HaloMD map (a family of halo_map_families.h), by its
file's name (the server browser's): its name (Halo PC's own, HaloMD's mod
list's, or the file's made readable; every build), Halo PC's picture of it
(one of Halo PC's own maps; else NULL), and whether its family's folders have it (builds with
HALO_CUSTOM_EDITION) */
void ui_map_list_family_name(short family, char const *file, wchar_t *name, long size);
struct bitmap_data *ui_map_list_family_picture(short family, char const *file);
boolean ui_map_list_family_present(short family, char const *file);

/* the same by a game's map's name (<file>, <file>@ce, <file>@<pack>: a map
pack's needs its pack's name), and its tag and what the tag stands for (a
pack's map's its pack's: CE+, Halo CE+); builds with HALO_MAP_LIST */
void ui_map_list_map_name(char const *map, wchar_t *name, long size);
boolean ui_map_list_map_present(char const *map);
void ui_map_list_map_tag(char const *map, char *tag, long tag_size, char *title, long title_size);

/* (ui_map_list.c) Halo 2 mode's maps among the menus' (port/linux/game/
halo2_mode.c): the refresh's rows of them, and whether a row is one, shown
first; nothing without the mode */
#ifdef HALO_HALO2
void ui_map_list_halo2_rows(void *found);
boolean ui_map_list_halo2_first(void const *row);
#define UI_MAP_LIST_HALO2_ROWS(found) ui_map_list_halo2_rows(found)
#define UI_MAP_LIST_HALO2_FIRST(row) ui_map_list_halo2_first(row)
/* (ui_map_list_picture: a Halo 2 map's own picture, NULL while it is made) */
struct bitmap_data *ui_map_list_halo2_picture(short frame_index, boolean *mine);
#define UI_MAP_LIST_HALO2_PICTURE(frame) \
	{ boolean halo2_mine; struct bitmap_data *halo2_picture = ui_map_list_halo2_picture(frame, &halo2_mine); \
	if (halo2_mine) return halo2_picture; }
#else
#define UI_MAP_LIST_HALO2_ROWS(found) ((void)0)
#define UI_MAP_LIST_HALO2_FIRST(row) FALSE
#define UI_MAP_LIST_HALO2_PICTURE(frame) ((void)0)
#endif

#endif
