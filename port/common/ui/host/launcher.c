/*
LAUNCHER.C

Chupathingy's screen before the game (launcher.h): its own small loop in
the game's window (read input, clear, draw, present) before the first map
loads, drawn with the overlay (ui_overlay.c) and its built-in fonts and
button glyphs, in the Guide's look (ui_overlay_style.c: translucent glass
panels and rows, and the Xbox menus' plasma, from the overlay's own noise,
on the selection alone). No map, tag or bitmap of the game's is read, so nothing of the
retail game's is on screen. It draws with OpenGL, or with bgfx when that is
the renderer (xgpu_bgfx_launcher_frame).

Screens: Welcome (the first start), and PLAY, MAPS, SETTINGS, LOGS & HELP
and ABOUT (about.c's page) with QUIT, as a list of sections on the left and the open one in a panel on the
right (PLAY a list of the ways to play, or with launcher.game_list =
"shelf" a shelf of banners: draw_shelf). Maps shows each family of maps (halo_map_families.h) by its folder,
with its state read from the files' headers; a family's own screen opens
its folder, checks its maps and adds them from a file (xiso.c, pc_disc.c,
ce_installer.c, through sdl_platform.c's import thread). Logs & help sends
debug.txt and the last crash report (and config.toml, if the player says
so) to the log dump site, with addresses and the home folder taken out
first (log_send.c, which the Delta Guide's SEND MY LOGS shares), and
copies the version.

Everything here runs on the game's main thread, but the import and the
upload, which have threads of their own.
*/

#include "../../../linux/src/launcher.h"

#ifdef HALO_LAUNCHER

#include "../../../linux/src/platform.h"
#include "../../../linux/src/sdl_platform.h"
#include "../../../linux/src/port_config.h"
#include "../../../linux/src/posix.h"
#include "../../../linux/src/gl.h"
#include "../../../linux/src/xgpu.h"
#include "../../../linux/src/ui_overlay.h"
#ifdef HALO_GAME_BROWSER
/* (posix_ui_image_decode: a banner's picture; posix_browser_send: SteamGridDB's) */
#include "../../../linux/src/ui_font.h"
#include "../../../linux/src/browser_http.h"
#include "../../../linux/src/network_gate.h"
#endif
#include "../../../linux/src/build_identity.h"
#include "../../../linux/src/about.h"
#include "../../../linux/src/settings_rows.h"
#include "../../../linux/src/map_download.h"
#include "../../../linux/src/update.h"
#include "../../../linux/src/log_send.h"
#include "../../../linux/src/map_pack_folders.h"
#include "../../../linux/src/spv3_updates.h"
#include "../../../linux/src/spv3_installer.h"
#include "../../../linux/game/content_map_header.h"
#include "../../../linux/game/game_assets.h"
#include "../../../linux/game/content_sha256.h"

#include <SDL3/SDL.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* (updater.c's) */
const char *updater_version(void);
/* (halo_port_limits.h's: the network version this build announces) */
int delta_legacy_announce(void);
/* (sdl_platform.c's) */
SDL_Window *platform_sdl_window(void);

/* the Discord invite */
#define LAUNCHER_DISCORD_URL "https://discord.gg/chupathingy"

enum
{
	MAXIMUM_FAMILIES = 16,
	MAXIMUM_ROWS = 128,
	MAXIMUM_MAP_ENTRIES = 512,
	MAXIMUM_TARGETS = 48,
	MAXIMUM_DIALOG_ROWS = 4,
	/* (Halo, the player's map packs, Stubbs, Shadowrun, the four Halo 2 and
	Halo 3 picks, ODST and the packs to get: room for them all, so no title
	is left off the list) */
	MAXIMUM_MODES = 24,
	PATH_SIZE = 1024,
};

/* ---------- colors: the look's palette, by name (ui_overlay_style.c's
ui_style_color) */

#define COLOR_TITLE ui_style_color(UI_COLOR_TITLE)
#define COLOR_TITLE_GLOW ui_style_color(UI_COLOR_TITLE_GLOW)
#define COLOR_NAV ui_style_color(UI_COLOR_NAV)
#define COLOR_NAV_GLOW ui_style_color(UI_COLOR_NAV_GLOW)
#define COLOR_WHITE ui_style_color(UI_COLOR_TEXT)
#define COLOR_GREY ui_style_color(UI_COLOR_TEXT_DIM)
#define COLOR_FAINT ui_style_color(UI_COLOR_FAINT)
#define COLOR_GREEN ui_style_color(UI_COLOR_GOOD)
#define COLOR_AMBER ui_style_color(UI_COLOR_WARNING)
#define COLOR_RED ui_style_color(UI_COLOR_BAD)
#define COLOR_HEAD ui_style_color(UI_COLOR_HEAD)
#define COLOR_HEAD_GLOW ui_style_color(UI_COLOR_HEAD_GLOW)
#define COLOR_ROW ui_style_color(UI_COLOR_LABEL)
#define COLOR_ROW_DIM ui_style_color(UI_COLOR_LABEL_DIM)
#define COLOR_ROW_GLOW ui_style_color(UI_COLOR_LABEL_GLOW)
#define COLOR_SELECTED_GLOW ui_style_color(UI_COLOR_SELECTED_GLOW)
#define COLOR_RULE ui_style_color(UI_COLOR_LINE)
#define COLOR_RULE_GLOW ui_style_color(UI_COLOR_LINE_GLOW)
#define COLOR_SEPARATOR ui_style_color(UI_COLOR_SEPARATOR)
#define COLOR_TAG_GREEN ui_style_color(UI_COLOR_GOOD)
#define COLOR_TAG_BLUE ui_style_color(UI_COLOR_TAG)
#define COLOR_SHADE ui_style_color(UI_COLOR_SHADE)
#define COLOR_PROMPT ui_style_color(UI_COLOR_PROMPT)
#define COLOR_PROMPT_GLOW ui_style_color(UI_COLOR_PROMPT_GLOW)
#define COLOR_EDGE ui_style_color(UI_COLOR_FIELD_EDGE)
#define COLOR_PATH_FIELD ui_style_color(UI_COLOR_FIELD)

/* a color, its alpha alpha (0 to 255) */
static unsigned int with_alpha(unsigned int color, unsigned int alpha)
{
	return (color & 0xFFFFFF00) | (alpha & 0xFF);
}

/* ---------- what is shown */

enum
{
	_screen_welcome,
	_screen_play,
	_screen_maps,
	_screen_family,
	_screen_map_list,
	_screen_logs,
	_screen_settings,
	/* ALL's: one section's keys */
	_screen_setting_keys,
	_screen_about,
#ifdef HALO_HALO2
	/* (Maps: MAKE VITA MAPS) */
	_screen_vita_maps,
	/* (Maps: SET UP YOUR VITA, the guide: vita_wizard_page.h) */
	_screen_vita_wizard,
#endif
};

enum
{
	_section_play,
	_section_maps,
	_section_settings,
	_section_logs,
	_section_about,
	_section_quit,
	NUMBER_OF_SECTIONS
};

/* (MAKE VITA MAPS' screen and the Vita guide's, sub-screens of Maps: Halo 2 mode builds') */
#ifdef HALO_HALO2
#define launcher_screen_vita_maps() (launcher.screen == _screen_vita_maps || launcher.screen == _screen_vita_wizard)
#else
#define launcher_screen_vita_maps() 0
#endif

#ifdef HALO_VITA_SETUP_TOOL
/* (Warthog Vita Setup: its Maps section is SET UP YOUR VITA, the page; the others are not drawn: draw_sections) */
static const char *const section_names[NUMBER_OF_SECTIONS] = { "PLAY", "SET UP YOUR VITA", "SETTINGS", "LOGS & HELP",
	"ABOUT", "QUIT" };
#else
static const char *const section_names[NUMBER_OF_SECTIONS] = { "PLAY", "MAPS", "SETTINGS", "LOGS & HELP", "ABOUT",
	"QUIT" };
#endif

/* Settings' tabs: the Guide's SETTINGS pages but ABOUT (settings_rows.h's
SETTINGS_PAGE_*, in their order), with the setup screen's own rows too, then
NETWORK, PATHS, UPDATES and ALL */
enum
{
	_tab_display,
	_tab_sound,
	_tab_game,
	_tab_mods,
	_tab_guide,
	_tab_network,
	_tab_paths,
	_tab_updates,
	_tab_all,
	NUMBER_OF_TABS
};

static const char *const tab_names[NUMBER_OF_TABS] = { "DISPLAY", "SOUND", "GAME", "MODS", "GUIDE", "NETWORK",
	"PATHS", "UPDATES", "ALL" };

enum
{
	_action_none,
	_action_play,
	_action_play_mode,
	_action_start_mode,
	_action_family,
	_action_move_old_folders,
	_action_add_file,
	_action_add_halo_pc,
	_action_add_spv3,
	_action_spv3_updates,
	_action_make_folders,
	_action_open_game_folder,
	_action_open_family_folder,
	_action_check_family,
	_action_pick_folder,
	_action_add_shadowrun,
	/* a game's files from the player's own MCC (argument: STEAM_TITLE_*) */
	_action_get_title,
	_action_send_logs,
	_action_open_logs,
	_action_open_crashes,
	_action_copy_version,
	_action_discord,
	/* Settings' */
	_action_setting,
	_action_setting_key,
	_action_settings_section,
	_action_open_path,
	_action_check_updates,
	_action_install_update,
	/* the dialogs' */
	_action_send_with_settings,
	_action_send_without_settings,
	_action_ask_each_time,
	_action_always_play,
	_action_spv3_keep_files,
	_action_spv3_replace_files,
	_action_close_dialog,
	/* the shelf's art (argument: the mode) */
	_action_get_art,
	_action_open_banners,
	/* Settings': the player's SteamGridDB key, from the clipboard */
	_action_steamgriddb_key,
#ifdef HALO_HALO2
	/* Maps' MAKE VITA MAPS: its screen, its button, its folder, a level ticked (argument: the level) */
	_action_vita_maps,
	_action_vita_maps_make,
	_action_vita_maps_folder,
	_action_vita_map_toggle,
	/* Maps' SET UP YOUR VITA: its screens, a row of one (argument: the row) */
	_action_vita_wizard,
	_action_vita_wizard_row,
#endif
};

/* a family of maps, as its folder holds it */
enum
{
	_family_xbox,
	_family_custom_edition,
	_family_halo_pc,
	_family_halomd,
	_family_pack,
};

struct family
{
	int kind;
	/* its folder by the name the game's paths give it ("maps", "maps_ce",
	"maps_cex": in assets_halo, game_assets.h) */
	char folder[64];
	char name[48];
	char tag[8];
	/* (packs: known to the library, and its name for the library's maps) */
	char pack_id[16];
	int exists;
	int good;
	int broken;
	/* MCC maps (cache version 13): not played yet */
	int unsupported;
	/* Halo PC maps in the Xbox's folder */
	int stray;
	/* Halo 2's or Halo 3's maps in a Halo folder, which their own modes play
	(other_kind the last one's kind: content_map_kind_of) */
	int other_game;
	int other_kind;
	/* the folder of Halo 2's or Halo 3's own maps (maps_halo2, maps_halo3:
	halo2_files.h), its maps of that game good: the kind's game, 2 or 3, 0
	for a Halo folder */
	int title_game;
	/* a known pack's maps the folder doesn't have; Custom Edition's resource
	maps it doesn't have */
	int missing;
	char missing_names[160];
	/* the Xbox's ui.map's family (content_map_header.h; unknown: none) */
	int ui_family;
};

struct row
{
	int action;
	int argument;
	char tag[8];
	unsigned int tag_color;
	char label[72];
	char sub[96];
	char value[72];
	unsigned int value_color;
	char help[320];
	int disabled;
	/* drawn dimmed, still picked (a mode not installed) */
	int dim;
	/* left and right change its value */
	int cycles;
	/* a gap above it */
	int gap;
	/* Settings': its row of settings_rows.h's, or (ALL) its key, and the
	tag after its label */
	const struct settings_row *setting;
	char key[64];
	char badge[24];
};

/* a way to play: the game as it is (vanilla), or a pack with its own menus
(game.pack_menus: Halo CE+'s maps_cex/ui.map) */
struct mode
{
	/* "vanilla", or the pack's id ("cex") */
	char id[16];
	/* its name on its row ("HALO CE+"), and in a sentence ("Halo CE+") */
	char name[48];
	char title[48];
	char tag[8];
	char folder[64];
	int installed;
};

struct map_entry
{
	char name[96];
	char state[48];
	unsigned int color;
};

/* a place the mouse can point at (layout coordinates) */
enum
{
	_target_row,
	_target_section,
	_target_dialog_row,
	_target_button,
	_target_tab,
	/* (the shelf's: a title's banner, by its place; the banner's PLAY) */
	_target_shelf_title,
	_target_shelf_play,
};

struct target
{
	float x0, y0, x1, y1;
	int kind;
	int index;
	/* a row's arrows (ui_style_setting_arrows; 0: none) */
	float arrow_left, arrow_middle;
};

/* the input, as the screens take it */
enum
{
	_button_none,
	_button_up,
	_button_down,
	_button_left,
	_button_right,
	_button_a,
	_button_b,
	_button_x,
	_button_y,
	_button_previous,
	_button_next,
};

enum
{
	_dialog_none,
	_dialog_picking,
	_dialog_import,
	_dialog_message,
	_dialog_send_ask,
	_dialog_sending,
	_dialog_sent,
	_dialog_mode_question,
	_dialog_spv3_replace,
	/* the shelf's Y with a SteamGridDB key: GET ART, or the banners folder */
	_dialog_art,
};

/* the file chooser's answer (SDL's dialogs answer through a callback, on
some systems on another thread) */
struct chooser
{
	SDL_AtomicInt done;
	char path[PATH_SIZE];
};
/* (the pickers whose late answers are kept apart: more than this many
opened and given up on while the first still hasn't answered is not a
case; the oldest slot is taken again) */
#define NUMBER_OF_CHOOSERS 4

static struct
{
	int shown;
	int open_on_maps;
	/* (what the Maps page says then, when not the Xbox maps': Halo 2 mode's
	kit, data_check_maps) */
	char open_on_maps_status[160];
	int done;
	/* the player did something here that changed what it shows: focus
	moved, a screen or dialog opened, a setting changed (closing_from_setup;
	a quit or a stray click is not that, used_check) */
	int used;

	/* the first start: the game folder, which may change ("I already have a
	maps folder") */
	int welcome;
	char *destination;
	unsigned long destination_size;

	/* the data root, whole */
	char root[PATH_SIZE];

	int screen;
	int section;
	int in_panel;
	int selected;
	int scroll;
	/* the family screen's family, and the Maps row to go back to */
	int family;
	int maps_row;
	int family_row;

	struct family families[MAXIMUM_FAMILIES];
	int family_count;
	int old_folders;

	struct mode modes[MAXIMUM_MODES];
	int mode_count;
	int installed_modes;
	/* the mode PLAY starts (the last one picked, else the default) */
	int mode;
	/* the shelf (launcher.game_list): whether the title picked was placed
	since PLAY opened, and its first line shown */
	int shelf_placed;
	int shelf_scroll;
	/* its banners folder was opened: its pictures are looked for again when
	the window has the focus back */
	int shelf_art_stale;

	/* Settings: the tab, ALL's section (its name) and row, and whether a
	setting that shows only after a restart was changed */
	int tab;
	char setting_section[32];
	int settings_row;
	int restart_needed;

	struct map_entry map_entries[MAXIMUM_MAP_ENTRIES];
	int map_entry_count;

	struct row rows[MAXIMUM_ROWS];
	int row_count;

	/* the last action's result, shown in place of the help line until the
	selection moves */
	char status[256];
	unsigned int status_color;

	int dialog;
	char dialog_title[64];
	char dialog_text[512];
	unsigned int dialog_text_color;
	struct row dialog_rows[MAXIMUM_DIALOG_ROWS];
	int dialog_row_count;
	int dialog_selected;

	/* (a slot per picker opened, in turn: a picker given up on (B) can
	still answer later, on its own thread, and its answer then lands in its
	own slot, not the picker opened after it: #1017. The current picker's
	is choosers[chooser_generation % NUMBER_OF_CHOOSERS]) */
	struct chooser choosers[NUMBER_OF_CHOOSERS];
	unsigned chooser_generation;
	/* what the chosen file or folder is for (_action_add_file, ...) */
	int chooser_purpose;

	int import_kind;
	/* (what was picked: SPV3's install runs again from it on a yes) */
	char import_path[PATH_SIZE];
	char import_file[256];
	unsigned long long import_done, import_total;

	char sent_code[32];

	/* the layout: its left and right edges (the 640 columns, and what a
	wider window adds either side) */
	float left, right;
	/* the picture's place in the window (GL's: from the lower left) */
	int picture_x, picture_y, picture_width, picture_height;
	int window_width, window_height;

	struct target targets[MAXIMUM_TARGETS];
	int target_count;
	int hovered_kind, hovered_index;

	/* a held direction, repeated */
	int held_button;
	Uint64 held_next;
	int stick_direction;

	/* debug.launcher_test */
	char script[2048];
	const char *script_cursor;
	Uint64 script_next;
	char screenshot[128];

	/* ABOUT's page */
	struct about_view about;
} launcher;

static void modes_find(void);

/* ---------- small helpers */

static int ends_with(const char *name, const char *ending)
{
	size_t length = strlen(name), ending_length = strlen(ending), index;

	if (length < ending_length)
		return 0;
	for (index = 0; index < ending_length; index++)
	{
		if (tolower((unsigned char)name[length - ending_length + index]) != tolower((unsigned char)ending[index]))
			return 0;
	}
	return 1;
}

static void upper(char *text)
{
	for (; *text; text++)
		*text = (char)toupper((unsigned char)*text);
}

static int is_directory(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && (information.flags & _posix_file_is_directory);
}

static int file_exists(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && !(information.flags & _posix_file_is_directory);
}

/* every missing folder along path made */
static void make_directories(const char *path)
{
	char partial[PATH_SIZE];
	size_t index;

	snprintf(partial, sizeof(partial), "%s", path);
	for (index = 1; partial[index]; index++)
	{
		if ((partial[index] == '/' || partial[index] == '\\') && partial[index - 1] != ':')
		{
			char separator = partial[index];

			partial[index] = '\0';
			if (!is_directory(partial))
				posix_make_directory(partial);
			partial[index] = separator;
		}
	}
	if (!is_directory(partial))
		posix_make_directory(partial);
}

/* a folder in the data root by the name the game's paths give it (maps,
maps_ce, maps_<pack>): in its game's folder (assets_halo/ce), else where it
was when only that is there (platform_assets_folder, game_assets.h) */
static void root_path(const char *name, char *path, size_t size)
{
	platform_assets_folder(launcher.root, name, path, (unsigned long)size);
}

/* the data root's folders by the names the game's paths give them, each
once: those in the root itself (maps_cex, as before 0.9.3), then those in
each game's folder (assets_halo/cex is maps_cex): how many, into names */
static int root_folder_names(char names[][64], int maximum)
{
	char name[256], game_path[PATH_SIZE + 64], old[GAME_ASSETS_NAME_LENGTH + 1];
	int count = 0, game, index;
	void *directory = posix_directory_open(launcher.root);

	while (directory && count < maximum && posix_directory_next(directory, name, sizeof(name)))
	{
		if (strlen(name) < 64)
			snprintf(names[count++], 64, "%s", name);
	}
	if (directory)
		posix_directory_close(directory);
	for (game = 0; game < GAME_ASSETS_GAME_COUNT; game++)
	{
		char on_disk[256];

		if (!posix_find_entry_case_insensitive(launcher.root, game_assets_games[game], on_disk, sizeof(on_disk)))
			continue;
		snprintf(game_path, sizeof(game_path), "%s/%s", launcher.root, on_disk);
		directory = posix_directory_open(game_path);
		while (directory && count < maximum && posix_directory_next(directory, name, sizeof(name)))
		{
			if (!game_assets_old_name(game_assets_games[game], name, old))
				continue;
			for (index = 0; index < count && SDL_strcasecmp(names[index], old); index++)
				;
			if (index == count)
				snprintf(names[count++], 64, "%s", old);
		}
		if (directory)
			posix_directory_close(directory);
	}
	return count;
}

/* a path as the player's system writes it (Windows' separators) */
static void shown_path(const char *path, char *shown, size_t size)
{
	snprintf(shown, size, "%s", path);
#ifdef _WIN32
	for (; *shown; shown++)
	{
		if (*shown == '/')
			*shown = '\\';
	}
#endif
}

/* the data root, whole: a relative one from the working folder */
static void set_root(const char *root)
{
	char *working = port_folder_absolute(root) ? NULL : SDL_GetCurrentDirectory();

	if (working)
	{
		/* (SDL's ends with its separator) */
		if (!strcmp(root, "."))
			snprintf(launcher.root, sizeof(launcher.root), "%s", working);
		else
			snprintf(launcher.root, sizeof(launcher.root), "%s%s", working, !strncmp(root, "./", 2) ? root + 2 : root);
		SDL_free(working);
	}
	else
		snprintf(launcher.root, sizeof(launcher.root), "%s", root);
	while (strlen(launcher.root) > 1 && (launcher.root[strlen(launcher.root) - 1] == '/' ||
		launcher.root[strlen(launcher.root) - 1] == '\\'))
	{
		launcher.root[strlen(launcher.root) - 1] = '\0';
	}
}

/* the logs folder (before the data root is known, as near as can be told) */
static void logs_folder(char *path, size_t size)
{
	if (launcher.welcome)
	{
		if (!platform_logs_folder_early(path, (unsigned long)size))
			snprintf(path, size, "%s/logs", launcher.root);
		return;
	}
	snprintf(path, size, "%s", platform_folder(_port_folder_logs));
}

static void set_status(unsigned int color, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void set_status(unsigned int color, const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(launcher.status, sizeof(launcher.status), format, arguments);
	va_end(arguments);
	launcher.status_color = color;
}

/* ---------- the maps on disk */

/* where Halo MCC's maps go, said when they are in another family's folder:
assets_halo/mcc, in a build that plays them (HALO_MCC: docs/mcc_maps.md). A
player who copies MCC's halo1/maps into the Xbox maps' folder is told so, not
that the disc's maps are damaged */
#if HALO_MCC
#define MCC_MAP_STATE "MCC map: goes in " GAME_ASSETS_SHOWN_MCC
#define MCC_FILES_PICKED "Those are Halo MCC maps. They go in " GAME_ASSETS_SHOWN_MCC \
	". Halo CE needs the Xbox maps here."
#define MCC_FILES_STATUS "Your maps folder has Halo MCC maps. They go in " GAME_ASSETS_SHOWN_MCC \
	". Halo CE needs the Xbox maps there."
#else
#define MCC_MAP_STATE "MCC map, not played here"
#define MCC_FILES_PICKED "Those are Halo MCC maps. Halo CE needs the Xbox maps."
#define MCC_FILES_STATUS "Your maps folder has Halo MCC maps. Halo CE needs the Xbox maps there."
#endif

/* a map file's cache version by its header (a compressed map's as its own),
0 when it is not a cache file; family its family (content_map_header.h) */
static long map_version(const char *path, int *family)
{
	unsigned char header[8];
	FILE *file = fopen(path, "rb");
	struct content_map_info map;
	long version = 0;

	*family = CONTENT_MAP_FAMILY_UNKNOWN;
	if (!file)
		return 0;
	if (fread(header, 1, sizeof(header), file) == sizeof(header) && content_map_probe(header, sizeof(header), &map))
	{
		version = (long)map.cache_version;
		*family = map.family;
	}
	fclose(file);
	return version;
}

/* which game's cache a map file is (content_map_kind_of: Halo 1's, Halo 2's
from the Xbox or MCC, Halo 3's from the Xbox 360 or MCC), unknown when it is
none of them */
static int map_kind(const char *path)
{
	static unsigned char header[CONTENT_MAP_KIND_HEADER_SIZE];
	FILE *file = fopen(path, "rb");
	size_t got;

	if (!file)
		return CONTENT_MAP_KIND_UNKNOWN;
	got = fread(header, 1, sizeof(header), file);
	fclose(file);
	return content_map_kind_of(header, got, NULL);
}

/* the other Halo game a kind's map is (2 or 3), 0 for Halo 1's or none */
static int map_kind_title(int kind)
{
	switch (kind)
	{
	case CONTENT_MAP_KIND_HALO2_XBOX:
	case CONTENT_MAP_KIND_HALO2_MCC:
		return 2;
	case CONTENT_MAP_KIND_HALO3_MCC:
	case CONTENT_MAP_KIND_HALO3_X360:
		return 3;
	default:
		return 0;
	}
}

/* whether an Xbox map's data is still compressed, as the game reads it: a
zlib stream right after the header (0x800). A map someone unpacked with a
tool (no zlib there) stops the game with an assert as it loads */
static int xbox_map_compressed(const char *path)
{
	unsigned char start[2];
	FILE *file = fopen(path, "rb");
	int compressed = 0;

	if (!file)
		return 0;
	if (fseek(file, 0x800, SEEK_SET) == 0 && fread(start, 1, sizeof(start), file) == sizeof(start))
		compressed = (start[0] & 0x0F) == 8 && (start[0] << 8 | start[1]) % 31 == 0;
	fclose(file);
	return compressed;
}

/* the library of known Xbox map packs (map_packs.c's, xbox_mod_maps.h):
their folders' names and their maps' files, for the packs' rows */
struct xbox_mod_pack
{
	char const *id;
	char const *aliases;
	char const *name;
	char const *tag;
	char const *team;
	char const *credits;
	char const *source;
};

struct xbox_mod_map
{
	unsigned long fingerprint;
	char const *pack;
	char const *file;
	char const *name;
	char const *pack_version;
	char const *author;
	char const *source;
};

#include "../../../linux/game/xbox_mod_maps.h"
#include "../../../linux/src/halo2_files.h"
#ifdef HALO_HALO2
#include "../../../linux/src/steam_client_bridge.h"
#include "../../../linux/src/steam_workshop.h"
#include "../../../linux/src/workshop_browser.h"
#include "../../../linux/src/vita_wizard_page.h"
#endif

#ifdef _WIN32
/* (Windows has no setenv or unsetenv: its _putenv_s, an empty value
removing the variable) */
static int launcher_setenv(const char *name, const char *value, int overwrite)
{
	if (!overwrite && getenv(name))
		return 0;
	return _putenv_s(name, value) ? -1 : 0;
}
#define setenv launcher_setenv
#define unsetenv(name) _putenv_s((name), "")
#endif

/* the known pack whose folder (maps_<name>) this is, by its id or one of
its aliases; NULL for none */
static const struct xbox_mod_pack *known_pack(const char *name)
{
	size_t index;

	for (index = 0; index < sizeof(xbox_mod_packs) / sizeof(*xbox_mod_packs); index++)
	{
		const char *alias = xbox_mod_packs[index].aliases;

		if (!SDL_strcasecmp(name, xbox_mod_packs[index].id))
			return &xbox_mod_packs[index];
		while (alias && *alias)
		{
			size_t length = strcspn(alias, ",");

			if (strlen(name) == length && !SDL_strncasecmp(name, alias, length))
				return &xbox_mod_packs[index];
			alias += length;
			if (*alias == ',')
				alias++;
		}
	}
	return NULL;
}

/* whether a map file is one the family's folder has besides its maps: the
Custom Edition's resource maps */
static int resource_map(const char *name)
{
	return !SDL_strcasecmp(name, "bitmaps.map") || !SDL_strcasecmp(name, "sounds.map") ||
		!SDL_strcasecmp(name, "loc.map");
}

/* whether a map's header family (content_map_header.h) is the one a
folder's family's maps have */
static int family_version_good(const struct family *family, int map_family)
{
	switch (family->kind)
	{
	case _family_custom_edition:
		return map_family == CONTENT_MAP_FAMILY_CUSTOM_EDITION;
	case _family_halo_pc:
	case _family_halomd:
		return map_family == CONTENT_MAP_FAMILY_HALO_PC;
	default:
		return map_family == CONTENT_MAP_FAMILY_XBOX;
	}
}

static void map_entry_add(const char *name, const char *state, unsigned int color)
{
	struct map_entry *entry;

	if (launcher.map_entry_count >= MAXIMUM_MAP_ENTRIES)
		return;
	entry = &launcher.map_entries[launcher.map_entry_count++];
	snprintf(entry->name, sizeof(entry->name), "%s", name);
	snprintf(entry->state, sizeof(entry->state), "%s", state);
	entry->color = color;
}

/* Halo 2's and Halo 3's maps in a Halo folder: what their row says, and the
log's where they go (the game, then its folder) */
#ifdef HALO_HALO2
#define OTHER_GAME_PLAYS "play it in %s (Beta)"
#define OTHER_GAME_PLAYS_LOG "%s (Beta) plays them from %s, beside assets_halo or in it"
#else
#define OTHER_GAME_PLAYS "not played here%.0s"
#define OTHER_GAME_PLAYS_LOG "%s isn't played by this build (its folder: %s)"
#endif
#define OTHER_GAME_FOLDER_2 HALO2_FILES_FOLDER
#define OTHER_GAME_FOLDER_3 HALO3_FILES_FOLDER

static void append_name(char *names, size_t size, const char *name)
{
	size_t length = strlen(names);

	if (length + strlen(name) + 3 < size)
		snprintf(names + length, size - length, "%s%s", length ? ", " : "", name);
}

/* whether a family's maps read Custom Edition's resource maps (every family
past the Xbox's: halo_map_families.h) */
static int family_needs_resources(const struct family *family)
{
	return family->kind == _family_custom_edition || family->kind == _family_halo_pc ||
		family->kind == _family_halomd;
}

/* whether a resource map's paths name one ending with ending: Custom
Edition's bitmaps.map has <path>__pixels, its sounds.map
<path>__permutations; Halo PC retail's are named <path>_0 and <path>__0__0
(map_families.c's map_family_resources_ready, which the game asks) */
static int resource_map_is_custom_edition(const char *path, uint32_t type, const char *ending)
{
	uint32_t header[4];
	FILE *file = fopen(path, "rb");
	int result = 0;

	if (!file)
		return 0;
	if (fread(header, sizeof(header), 1, file) == 1 && header[0] == type && header[3] && header[1] >= sizeof(header) &&
		header[1] <= header[2] && (!ending || header[2] - header[1] <= 0x400000))
	{
		uint32_t size = header[2] - header[1];
		char *paths = ending ? malloc((size_t)size + 1) : NULL;

		if (!ending)
			result = 1;
		else if (paths && fseek(file, (long)header[1], SEEK_SET) == 0 && fread(paths, 1, size, file) == size)
		{
			size_t ending_length = strlen(ending);
			uint32_t start = 0, at;

			paths[size] = '\0';
			for (at = 0; at <= size && !result; at++)
			{
				if (paths[at])
					continue;
				result = at - start >= ending_length && !memcmp(paths + at - ending_length, ending, ending_length);
				start = at + 1;
			}
		}
		free(paths);
	}
	fclose(file);
	return result;
}

/* Custom Edition's resource maps a family's maps need: each one missing from
assets_halo/ce (and its older places, maps_ce, maps/ce and custom_maps), or
not Custom Edition's, counted, named in the family's missing_names and, with
list, given an entry */
static void family_check_resources(struct family *family, int list)
{
	static const char *const resources[] = { "bitmaps.map", "sounds.map", "loc.map" };
	static const char *const endings[] = { "__pixels", "__permutations", NULL };
	static const char *const places[] = { GAME_ASSETS_HALO "/ce", "maps_ce", GAME_ASSETS_HALO "/maps/ce", "maps/ce",
		"custom_maps" };
	size_t index, place;
	int first_entry = launcher.map_entry_count;

	for (index = 0; index < sizeof(resources) / sizeof(*resources); index++)
	{
		char folder[PATH_SIZE], name[256], path[PATH_SIZE + 256];
		int found = 0, good = 0;

		for (place = 0; place < sizeof(places) / sizeof(*places) && !found; place++)
		{
			snprintf(folder, sizeof(folder), "%s/%s", launcher.root, places[place]);
			if (posix_find_entry_case_insensitive(folder, resources[index], name, sizeof(name)))
			{
				found = 1;
				snprintf(path, sizeof(path), "%s/%s", folder, name);
				good = resource_map_is_custom_edition(path, (uint32_t)index + 1, endings[index]);
			}
		}
		if (good)
			continue;
		family->missing++;
		append_name(family->missing_names, sizeof(family->missing_names), resources[index]);
		if (list)
			map_entry_add(resources[index], found ? "Not Custom Edition's" : "Missing", COLOR_AMBER);
	}
	/* (listed first, above the maps that need them) */
	if (list && launcher.map_entry_count > first_entry && first_entry > 0)
	{
		struct map_entry moved[3];
		int count = launcher.map_entry_count - first_entry;

		memcpy(moved, &launcher.map_entries[first_entry], count * sizeof(*moved));
		memmove(&launcher.map_entries[count], &launcher.map_entries[0], first_entry * sizeof(*moved));
		memcpy(&launcher.map_entries[0], moved, count * sizeof(*moved));
	}
}

/* a family's folder read: its maps counted by their headers; with list,
each one's entry for the map list */
static void family_scan(struct family *family, int list)
{
	char folder[PATH_SIZE];
	char name[256];
	void *directory;

	family->exists = 0;
	family->good = family->broken = family->unsupported = family->stray = family->missing = 0;
	family->other_game = 0;
	family->other_kind = CONTENT_MAP_KIND_UNKNOWN;
	family->missing_names[0] = '\0';
	family->ui_family = CONTENT_MAP_FAMILY_UNKNOWN;
	if (list)
		launcher.map_entry_count = 0;
	root_path(family->folder, folder, sizeof(folder));
	directory = posix_directory_open(folder);
	if (!directory)
		return;
	family->exists = 1;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		char path[PATH_SIZE + 256];
		long version;
		int map_family, kind, title;

		if (!ends_with(name, ".map"))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		/* (bitmaps.map, sounds.map and loc.map are resources, not maps: no
		map header, so not broken. Custom Edition's are checked below; the
		copies HaloMD and Halo PC keep beside their maps are not used) */
		if (family_needs_resources(family) && resource_map(name))
			continue;
		version = map_version(path, &map_family);
		if (family->kind == _family_xbox && !SDL_strcasecmp(name, "ui.map"))
			family->ui_family = map_family;
		/* (Halo 2's and Halo 3's maps, which their own modes play: good in
		their own folder, maps_halo2 or maps_halo3, and in a Halo folder
		named for what they are, never broken) */
		kind = map_kind(path);
		title = map_kind_title(kind);
		if (title && title == family->title_game)
		{
			family->good++;
			if (list)
				map_entry_add(name, "Good", COLOR_GREEN);
			continue;
		}
		if (title)
		{
			family->other_game++;
			family->other_kind = kind;
			if (list)
			{
				char state[48];

				snprintf(state, sizeof(state), "%s map: " OTHER_GAME_PLAYS, content_map_kind_game(kind),
					content_map_kind_game(kind));
				map_entry_add(name, state, COLOR_AMBER);
				platform_log("maps: %s/%s is a %s map: " OTHER_GAME_PLAYS_LOG, family->folder, name,
					content_map_kind_game(kind), title == 2 ? "Halo 2" : "Halo 3",
					title == 2 ? OTHER_GAME_FOLDER_2 : OTHER_GAME_FOLDER_3);
			}
			continue;
		}
		if (map_family == CONTENT_MAP_FAMILY_XBOX && family_version_good(family, map_family) &&
			!xbox_map_compressed(path))
		{
			/* (unpacked by a tool: the game can't load it) */
			family->broken++;
			if (list)
			{
				map_entry_add(name, "Unpacked: use the original", COLOR_RED);
				platform_log("maps: %s/%s can't be played here: its data was unpacked by a tool (no zlib at 0x800)",
					family->folder, name);
			}
		}
		else if (family_version_good(family, map_family))
		{
			family->good++;
			if (list)
				map_entry_add(name, "Good", COLOR_GREEN);
		}
		else if (family->kind == _family_xbox && content_map_family_is_halo_pc(map_family))
		{
			/* (Halo PC's maps, which play from their own folders) */
			family->stray++;
			if (list)
				map_entry_add(name, "Halo PC map", COLOR_AMBER);
		}
		else if (map_family == CONTENT_MAP_FAMILY_MCC)
		{
			family->unsupported++;
			if (list)
			{
				map_entry_add(name, MCC_MAP_STATE, COLOR_AMBER);
				platform_log("maps: %s/%s is a Halo MCC map (header version %ld): %s", family->folder, name,
					version, MCC_MAP_STATE);
			}
		}
		else
		{
			/* (why, as far as the header says: shown on the row, and in the
			log with the version found) */
			char state[48];

			family->broken++;
			if (version == 0)
				snprintf(state, sizeof(state), "Not a Halo map");
			else if (map_family == CONTENT_MAP_FAMILY_XBOX)
				snprintf(state, sizeof(state), "Xbox map: goes in " GAME_ASSETS_SHOWN_XBOX);
			else if (map_family == CONTENT_MAP_FAMILY_CUSTOM_EDITION)
				snprintf(state, sizeof(state), "CE map: goes in " GAME_ASSETS_SHOWN_CE);
			else if (map_family == CONTENT_MAP_FAMILY_HALO_PC)
				snprintf(state, sizeof(state), "Halo PC map: goes in " GAME_ASSETS_SHOWN_PC);
			else
				snprintf(state, sizeof(state), "Unknown format (v%ld)", version);
			if (list)
			{
				map_entry_add(name, state, COLOR_RED);
				platform_log("maps: %s/%s can't be played here: %s (header version %ld)", family->folder, name, state,
					version);
			}
		}
	}
	posix_directory_close(directory);
	/* what the folder should have and doesn't (Custom Edition's resource
	maps, for its maps, HaloMD's and Halo PC's) */
	if (family_needs_resources(family) && family->good)
		family_check_resources(family, list);
	if (family->kind == _family_pack && family->pack_id[0])
	{
		size_t index;

		for (index = 0; index < sizeof(xbox_mod_maps) / sizeof(*xbox_mod_maps); index++)
		{
			char file[128];

			if (strcmp(xbox_mod_maps[index].pack, family->pack_id))
				continue;
			snprintf(file, sizeof(file), "%s.map", xbox_mod_maps[index].file);
			if (!posix_find_entry_case_insensitive(folder, file, name, sizeof(name)))
			{
				family->missing++;
				append_name(family->missing_names, sizeof(family->missing_names), file);
				if (list)
					map_entry_add(file, "Missing", COLOR_AMBER);
			}
		}
	}
}

static struct family *family_add(int kind, const char *folder, const char *name, const char *tag)
{
	struct family *family;

	if (launcher.family_count >= MAXIMUM_FAMILIES)
		return NULL;
	family = &launcher.families[launcher.family_count++];
	memset(family, 0, sizeof(*family));
	family->kind = kind;
	snprintf(family->folder, sizeof(family->folder), "%s", folder);
	snprintf(family->name, sizeof(family->name), "%s", name);
	snprintf(family->tag, sizeof(family->tag), "%s", tag);
	return family;
}

/* every family's folder read again: the four of the families, then each
pack's folder (maps_<pack>) */
/* whether a folder is an OpenSauce mod's: its menus a ui.yelo, and no
ui.map (port/common/modes/opensauce/game/opensauce_maps.c) */
static int opensauce_mod_folder(const char *path)
{
	char on_disk[256];

	return posix_find_entry_case_insensitive(path, "ui.yelo", on_disk, sizeof(on_disk)) &&
		!posix_find_entry_case_insensitive(path, "ui.map", on_disk, sizeof(on_disk));
}

static void scan(void)
{
	char names[128][64];
	int index, count, entry;

	launcher.family_count = 0;
	family_add(_family_xbox, "maps", "XBOX MAPS", "XBX");
	family_add(_family_custom_edition, "maps_ce", "CUSTOM EDITION", "HCE");
	family_add(_family_halo_pc, "maps_pc", "HALO PC", "GBX");
	family_add(_family_halomd, "maps_md", "HALOMD", "HMD");
	/* (by the names the game's paths give them: maps_cex for assets_halo/cex) */
	count = root_folder_names(names, 128);
	for (entry = 0; entry < count; entry++)
	{
		const char *name = names[entry];
		char path[PATH_SIZE + 256];
		const char *id = name + 5;
		const struct xbox_mod_pack *pack;
		struct family *family;
		size_t length = strlen(id);
		size_t character;
		int valid = length >= 1 && length <= 8;

		if (SDL_strncasecmp(name, "maps_", 5))
			continue;
		for (character = 0; valid && character < length; character++)
			valid = isalnum((unsigned char)id[character]) || id[character] == '+';
		if (!valid || !SDL_strcasecmp(id, "ce") || !SDL_strcasecmp(id, "pc") || !SDL_strcasecmp(id, "md"))
			continue;
		/* (not Xbox map packs: Halo MCC's maps (maps_mcc), SPV3's (maps_spv3,
		a mode in Play once it is there) and OpenSauce's (maps_os), whose
		files these checks don't count; Make the folders makes them) */
		if (!SDL_strcasecmp(id, "mcc") || !SDL_strcasecmp(id, "spv3") || !SDL_strcasecmp(id, "os"))
			continue;
		root_path(name, path, sizeof(path));
		if (!is_directory(path))
			continue;
		/* (nor an OpenSauce mod's, its menus a ui.yelo: a mode in Play) */
		if (opensauce_mod_folder(path))
			continue;
		/* (Halo 2's and Halo 3's own folders, maps_halo2 and maps_halo3 by
		the names the game's paths give them: their maps good. #3646's
		folders per set, maps_halo3_xbox360 and the rest, are no pack's:
		their names aren't a pack's id) */
#ifdef HALO_HALO2
		if (!SDL_strcasecmp(name, HALO2_FILES_FOLDER) || !SDL_strcasecmp(name, HALO3_FILES_FOLDER))
		{
			int game = !SDL_strcasecmp(name, HALO2_FILES_FOLDER) ? 2 : 3;

			family = family_add(_family_pack, name, game == 2 ? "HALO 2 MAPS" : "HALO 3 MAPS",
				game == 2 ? "H2" : "H3");
			if (family)
				family->title_game = game;
			continue;
		}
#endif
		pack = known_pack(id);
		if (pack)
		{
			char title[48];

			snprintf(title, sizeof(title), "%s PACK", pack->name);
			upper(title);
			family = family_add(_family_pack, name, title, pack->tag);
			if (family)
				snprintf(family->pack_id, sizeof(family->pack_id), "%s", pack->id);
		}
		else
		{
			char title[48], tag[8];

			snprintf(title, sizeof(title), "%s PACK", id);
			upper(title);
			snprintf(tag, sizeof(tag), "%.4s", id);
			upper(tag);
			family_add(_family_pack, name, title, tag);
		}
	}
	for (index = 0; index < launcher.family_count; index++)
		family_scan(&launcher.families[index], 0);
	/* (Custom Edition's folder says so too when only HaloMD's or Halo PC's
	maps need its resource maps) */
	if (!launcher.families[1].good && (launcher.families[2].good || launcher.families[3].good))
		family_check_resources(&launcher.families[1], 0);
	/* (the older folders: never while the data root is still being found) */
	launcher.old_folders = launcher.welcome ? 0 : platform_old_map_folders(NULL, 0);
	modes_find();
}

static int xbox_maps_ready(void)
{
	return launcher.family_count && launcher.families[0].ui_family == CONTENT_MAP_FAMILY_XBOX;
}

#ifdef HALO_HALO2
static int launcher_title_ready(const char *id);
static const char *launcher_title_needed(const char *id);
#endif

/* whether a mode can play here: Shadowrun mode ("s") with its own maps (a
ui.map in assets_shadowrun, assets_shadowrun_2005 or assets_shadowrun_r6:
it plays from its own, not Halo's), Halo 2's and Halo 3's with what each
needs of Halo's (launcher_title_ready), every other with the Xbox maps */
static int mode_maps_ready(int mode_index)
{
	static const char *const shadowrun_folders[] = { "assets_shadowrun", "assets_shadowrun_2005", "assets_shadowrun_r6" };
	size_t index;

#ifdef HALO_HALO2
	if (mode_index >= 0 && mode_index < launcher.mode_count && launcher_title_ready(launcher.modes[mode_index].id) >= 0)
		return launcher_title_ready(launcher.modes[mode_index].id);
#endif
	/* (Stubbs with its PC release's maps, which it can't play: said so,
	STUBBS_PC_MAPS_WANTED) */
	if (mode_index >= 0 && mode_index < launcher.mode_count && !strcmp(launcher.modes[mode_index].id, "stubbs") &&
		platform_stubbs_pc_maps())
		return 0;
	if (mode_index < 0 || mode_index >= launcher.mode_count || strcmp(launcher.modes[mode_index].id, "s"))
		return xbox_maps_ready();
	for (index = 0; index < sizeof(shadowrun_folders) / sizeof(shadowrun_folders[0]); index++)
	{
		char on_disk[256], folder[PATH_SIZE + 256], maps[PATH_SIZE + 512];

		if (!posix_find_entry_case_insensitive(launcher.root, shadowrun_folders[index], on_disk, sizeof(on_disk)))
			continue;
		snprintf(folder, sizeof(folder), "%s/%s", launcher.root, on_disk);
		if (!posix_find_entry_case_insensitive(folder, "maps", on_disk, sizeof(on_disk)))
			continue;
		snprintf(maps, sizeof(maps), "%s/%s", folder, on_disk);
		if (posix_find_entry_case_insensitive(maps, "ui.map", on_disk, sizeof(on_disk)))
			return 1;
	}
	return 0;
}

/* what a mode without its maps asks for (mode_maps_ready) */
static const char *mode_maps_wanted(int mode_index)
{
#ifdef HALO_HALO2
	if (mode_index >= 0 && mode_index < launcher.mode_count && launcher_title_needed(launcher.modes[mode_index].id))
		return launcher_title_needed(launcher.modes[mode_index].id);
#endif
	if (mode_index >= 0 && mode_index < launcher.mode_count && !strcmp(launcher.modes[mode_index].id, "stubbs") &&
		xbox_maps_ready() && platform_stubbs_pc_maps())
		return STUBBS_PC_MAPS_WANTED;
	return mode_index >= 0 && mode_index < launcher.mode_count && !strcmp(launcher.modes[mode_index].id, "s") ?
		"Add Shadowrun maps in MAPS: ADD SHADOWRUN MAPS." : "Add your Xbox maps first.";
}

/* a family's state, in words, and its color */
/* a folder's Halo 2 or Halo 3 maps, in words: "Halo 3 maps: play them in
Halo 3 (Beta)" (short: "25 Halo 3 maps") */
static void family_other_game_words(const struct family *family, char *text, size_t size, int brief)
{
	const char *game = content_map_kind_game(family->other_kind);

	if (!game)
		game = "Other Halo";
	if (brief)
		snprintf(text, size, "%d %s map%s", family->other_game, game, family->other_game == 1 ? "" : "s");
	else
#ifdef HALO_HALO2
		snprintf(text, size, "%s maps: play them in %s (Beta)", game, game);
#else
		snprintf(text, size, "%s maps: not played here", game);
#endif
}

static void family_other_game_text(const struct family *family, char *text, size_t size)
{
	family_other_game_words(family, text, size, 1);
}

/* where they go, for the check's help line */
static void family_other_game_help(const struct family *family, char *text, size_t size)
{
	int title = map_kind_title(family->other_kind);
	const char *folder = title == 2 ? OTHER_GAME_FOLDER_2 : OTHER_GAME_FOLDER_3;

	family_other_game_words(family, text, size, 0);
#ifdef HALO_HALO2
	{
		size_t used = strlen(text);

		snprintf(text + used, size - used, ". They go in %s, beside " GAME_ASSETS_HALO " or in it.", folder);
	}
#else
	(void)folder;
#endif
}

static void family_state(const struct family *family, char *text, size_t size, unsigned int *color)
{
	*color = COLOR_GREEN;
	if (family->kind == _family_xbox)
	{
		if (family->ui_family == CONTENT_MAP_FAMILY_XBOX)
			snprintf(text, size, "Ready");
		else if (content_map_family_is_halo_pc(family->ui_family))
		{
			snprintf(text, size, "Halo PC maps, not Xbox");
			*color = COLOR_AMBER;
		}
		else if (family->ui_family == CONTENT_MAP_FAMILY_MCC)
		{
			snprintf(text, size, "Halo MCC maps, not Xbox");
			*color = COLOR_AMBER;
		}
		else if (family->other_game && !family->good && !family->broken)
		{
			family_other_game_text(family, text, size);
			*color = COLOR_AMBER;
		}
		else if (family->good || family->broken || family->stray || family->unsupported || family->other_game)
		{
			snprintf(text, size, "No ui.map");
			*color = COLOR_AMBER;
		}
		else
		{
			snprintf(text, size, "Not added yet");
			*color = COLOR_AMBER;
		}
		return;
	}
	if (!family->good && !family->broken && !family->unsupported && !family->other_game)
	{
		if (family_needs_resources(family) && family->missing)
			snprintf(text, size, "Resource maps missing");
		else if (family->missing)
			snprintf(text, size, "%d maps missing", family->missing);
		else
			snprintf(text, size, "Not added yet");
		*color = family->missing ? COLOR_AMBER : COLOR_GREY;
		return;
	}
	if (family_needs_resources(family) && family->missing)
	{
		snprintf(text, size, "Resource maps missing");
		*color = COLOR_AMBER;
		return;
	}
	if (family->missing)
	{
		snprintf(text, size, "%d map%s missing", family->missing, family->missing == 1 ? "" : "s");
		*color = COLOR_AMBER;
		return;
	}
	if (family->broken)
	{
		snprintf(text, size, "%d good, %d broken", family->good, family->broken);
		*color = COLOR_AMBER;
		return;
	}
	if (family->other_game && !family->good)
	{
		family_other_game_text(family, text, size);
		*color = COLOR_AMBER;
		return;
	}
	snprintf(text, size, "%d map%s", family->good, family->good == 1 ? "" : "s");
}

/* the result of a family's check, in words */
static void family_check_text(const struct family *family, char *text, size_t size, unsigned int *color)
{
	*color = COLOR_GREEN;
	if (!family->good && !family->broken && !family->unsupported && !family->stray && !family->other_game)
	{
		snprintf(text, size, "No maps yet");
		*color = COLOR_GREY;
	}
	else if (family_needs_resources(family) && family->missing)
	{
		snprintf(text, size, "Resource maps missing");
		*color = COLOR_AMBER;
	}
	else if (family->broken)
	{
		snprintf(text, size, "%d good, %d broken", family->good, family->broken);
		*color = COLOR_AMBER;
	}
	else if (family->other_game)
	{
		family_other_game_text(family, text, size);
		*color = COLOR_AMBER;
	}
	else if (family->stray)
	{
		snprintf(text, size, "%d good, %d Halo PC", family->good, family->stray);
		*color = COLOR_AMBER;
	}
	else
		snprintf(text, size, "%d good", family->good);
}

/* ---------- the ways to play

Read without opening any map but the menus' (this runs at every start):
vanilla, then each pack folder (maps_<pack>) with its own ui.map, then the
packs the library knows that aren't here. */

#ifdef HALO_HALO2
/* the other Halo games the Halo 2 mode plays, each a Play pick of its own:
one more row here is one more game (Delta's title number, its pick's name
and tag, the game's name, its maps folder and how its files are found) */
struct launcher_title
{
	int delta_title;
	const char *id;
	const char *title;
	const char *tag;
	const char *game;
	/* the game's own id (Steam's title, the shelf's art: halo2, halo3) */
	const char *game_id;
	/* its set of files (halo2_files.h's HALO2_FILES_SET_*), and the
	folder they go in, beside assets_halo or in it (the older single
	folder, maps_halo2 or maps_halo3, still read when its files are this
	set's) */
	const char *set;
	const char *set_folder;
	/* the files, as said to the player ("Xbox maps") */
	const char *files;
	/* what it needs of Halo's own Xbox maps: bloodgulch.map for its kit
	(halo2_files_kit_source), and ui.map too where the game needs it (none
	now: Halo 3 mode's main menu's map is bloodgulch.map without it,
	halo2_mode.c); said so by needed when missing */
	int needs_ui;
	const char *needed;
};

/* (one pick for each set of a game's files: each plays its own set alone,
from its own folder. Delta's title number is the game's; the set rides the
listing's files field. PLAY shows one row for each game, the pick of the
set it plays now: halo2_files_row_pick, [halo2] menus and [halo3] menus) */
static const struct launcher_title launcher_titles[] =
{
	{ 2, HALO2_FILES_MODE_ID_MCC, "Halo 2 (MCC)", "H2", "Halo 2", HALO2_FILES_MODE_ID, HALO2_FILES_SET_MCC,
		HALO2_FILES_FOLDER_MCC, "MCC maps", 0, HALO2_FILES_KIT_NEEDED(GAME_ASSETS_SHOWN_XBOX) },
	{ 2, HALO2_FILES_MODE_ID_XBOX, "Halo 2 (Xbox)", "H2X", "Halo 2", HALO2_FILES_MODE_ID, HALO2_FILES_SET_XBOX,
		HALO2_FILES_FOLDER_XBOX, "Xbox maps", 0, HALO2_FILES_KIT_NEEDED(GAME_ASSETS_SHOWN_XBOX) },
	{ 3, HALO3_FILES_MODE_ID_MCC, "Halo 3 (MCC)", "H3", "Halo 3", HALO3_FILES_MODE_ID, HALO2_FILES_SET_MCC,
		HALO3_FILES_FOLDER_MCC, "MCC maps", 0, HALO3_FILES_HALO_NEEDED(GAME_ASSETS_SHOWN_XBOX) },
	{ 3, HALO3_FILES_MODE_ID_XBOX360, "Halo 3 (Xbox 360)", "H3X", "Halo 3", HALO3_FILES_MODE_ID, HALO2_FILES_SET_XBOX360,
		HALO3_FILES_FOLDER_XBOX360, "Xbox 360 maps", 0, HALO3_FILES_HALO_NEEDED(GAME_ASSETS_SHOWN_XBOX) },
};

static const struct launcher_title *launcher_title_find(const char *id)
{
	size_t index;

	for (index = 0; index < sizeof(launcher_titles) / sizeof(*launcher_titles); index++)
	{
		if (!strcmp(launcher_titles[index].id, id))
			return &launcher_titles[index];
	}
	return NULL;
}

/* whether a title's pick (launcher_titles) has what it needs of Halo's:
1 or 0; -1 for a mode that is no title's */
static int launcher_title_ready(const char *id)
{
	const struct launcher_title *title = launcher_title_find(id);
	/* (asked once a run: the kit's sources don't come and go here) */
	static int kit = -1;

	/* (Halo 3: ODST's pick, below: Halo 3's needs) */
	if (!title && SDL_strcasecmp(id, HALO3ODST_FILES_MODE_ID))
		return -1;
	if (title && title->needs_ui && !xbox_maps_ready())
		return 0;
	if (kit < 0)
		kit = halo2_files_kit_source();
	return kit;
}

/* what a title's pick still needs, in words; NULL for a mode that is no
title's */
static const char *launcher_title_needed(const char *id)
{
	const struct launcher_title *title = launcher_title_find(id);

	if (!title && !SDL_strcasecmp(id, HALO3ODST_FILES_MODE_ID))
		return HALO3_FILES_HALO_NEEDED(GAME_ASSETS_SHOWN_XBOX);
	return title ? title->needed : NULL;
}

/* what a pick's files lack that its game uses, in short sentences ("" for
nothing): halo2_files.h's halo2_files_set_missing */
static void title_missing_help(const char *id, char *help, size_t size)
{
	const struct launcher_title *title = launcher_title_find(id);
	const char *missing;
	size_t used;

	help[0] = 0;
	if (!title)
		return;
	missing = halo2_files_set_missing(title->delta_title, title->set);
	if (strstr(missing, "mainmenu.map"))
		snprintf(help, size, "Missing mainmenu.map: %s uses its basic menu.", title->game);
	used = strlen(help);
	if (strstr(missing, "textures.dat"))
		snprintf(help + used, size - used, "%sMissing textures.dat: levels draw without their textures.", used ? " " : "");
	used = strlen(help);
	if (strstr(missing, "info"))
		snprintf(help + used, size - used, "%sMissing info folder: the map list is read from the map files.",
			used ? " " : "");
}

/* where a pick with no files here wants them, in short sentences ("" for
a mode that is no title's); when its folder is here but what is in it
isn't the pick's files, or not all of them, what was found there
(halo2_files_none_why) */
static void title_none_help(const char *id, char *help, size_t size)
{
	const struct launcher_title *title = launcher_title_find(id);
	const char *why;

	help[0] = 0;
	if (!title)
		return;
	why = halo2_files_none_why(title->delta_title, title->set);
	if (!strncmp(why, "Looked in ", 10))
		snprintf(help, size, "%s It needs the %s folder's files.", why, title->files);
	else
		snprintf(help, size, "Put the %s folder's files in %s, beside " GAME_ASSETS_HALO ".%s", title->files,
			title->set_folder, strcmp(title->set, HALO2_FILES_SET_MCC) ?
			" Or add your disc image in MAPS, or your MCC files." : "");
}

/* the pick by its set each game's row plays this run, where one was named
at the start (--mode, HALO_PACK_MENUS: title_row_pick), by the game's
number; NULL: the one its menus setting picks (modes_find runs again as
the screen opens, so the row keeps it) */
static const struct launcher_title *title_row_named[4];

/* a word on the row of a game whose two sets are both here: which plays,
and where the other is picked ("" for none) */
static void title_both_help(const char *id, char *help, size_t size)
{
	const struct launcher_title *title = launcher_title_find(id), *other = NULL;
	size_t index;

	help[0] = 0;
	if (!title || halo2_files_row_choices(title->delta_title) < 2)
		return;
	for (index = 0; index < sizeof(launcher_titles) / sizeof(*launcher_titles); index++)
	{
		if (launcher_titles[index].delta_title == title->delta_title && launcher_titles[index].set &&
			strcmp(launcher_titles[index].set, title->set))
		{
			other = &launcher_titles[index];
		}
	}
	if (other)
		snprintf(help, size, "Plays your %s. HALO %d MENUS in Settings switches to your %s.", title->files,
			title->delta_title, other->files);
}

/* a mode's game's own id: halo2 or halo3 for a pick by its set, else its own */
static const char *mode_game_id(const char *id)
{
	const struct launcher_title *title = launcher_title_find(id);

	return title ? title->game_id : id;
}
#else
#define mode_game_id(id) (id)
#endif

/* (Halo 3: ODST's pick, an Alpha, and its line on the Play list) */
#define LAUNCHER_ODST_NAME "Halo 3: ODST (Alpha)"
#define LAUNCHER_ODST_HELP "Early. Expect rough edges. Campaign and Firefight, offline."

static struct mode *mode_add(const char *id, const char *name, const char *tag, const char *folder, int installed)
{
	struct mode *mode;
	int index;

	for (index = 0; index < launcher.mode_count; index++)
	{
		if (!SDL_strcasecmp(launcher.modes[index].id, id))
			return NULL;
	}
	if (launcher.mode_count >= MAXIMUM_MODES)
	{
		platform_log("launcher: no room for %s on PLAY (%d titles already)", id, MAXIMUM_MODES);
		return NULL;
	}
	mode = &launcher.modes[launcher.mode_count++];
	memset(mode, 0, sizeof(*mode));
	snprintf(mode->id, sizeof(mode->id), "%s", id);
	snprintf(mode->name, sizeof(mode->name), "%s", name);
	upper(mode->name);
	snprintf(mode->title, sizeof(mode->title), "%s", name);
	snprintf(mode->tag, sizeof(mode->tag), "%s", tag);
	snprintf(mode->folder, sizeof(mode->folder), "%s", folder);
	mode->installed = installed;
	if (installed)
		launcher.installed_modes++;
	return mode;
}

static void modes_find(void)
{
	char names[128][64], on_disk[256];
	size_t index;
	int count, entry;

	launcher.mode_count = launcher.installed_modes = 0;
	mode_add("vanilla", "Halo", "XBX", "maps", 1);
	count = root_folder_names(names, 128);
	for (entry = 0; entry < count; entry++)
	{
		const char *name = names[entry];
		char path[PATH_SIZE + 256], id[16];
		const char *suffix = name + 5;
		const struct xbox_mod_pack *pack;
		size_t character, length = strlen(suffix);
		int valid = length >= 1 && length <= 8;

		if (SDL_strncasecmp(name, "maps_", 5))
			continue;
		for (character = 0; valid && character < length; character++)
			valid = isalnum((unsigned char)suffix[character]) || suffix[character] == '+';
		if (!valid || !SDL_strcasecmp(suffix, "ce") || !SDL_strcasecmp(suffix, "pc") || !SDL_strcasecmp(suffix, "md"))
			continue;
		/* (nor maps_mcc, Halo MCC's maps: its ui.map is MCC's, and MCC's
		levels show in the menus as they are. A launcher.mode (or an older
		launcher.default_mode) of mcc from before plays Vanilla: mode_default) */
		if (!SDL_strcasecmp(suffix, "mcc"))
			continue;
		root_path(name, path, sizeof(path));
		/* (SPV3: its menus are its ui.yelo, a Custom Edition map read
		with OpenSauce's larger tag window, port/common/modes/spv3/game/spv3_mode.c; only
		with the player's own install here, never a download) */
		if (!SDL_strcasecmp(suffix, "spv3"))
		{
#if defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
			if (posix_find_entry_case_insensitive(path, "ui.yelo", on_disk, sizeof(on_disk)))
				mode_add("spv3", "SPV3", "SPV3", name, 1);
#else
			/* (only the 64-bit desktop builds map the larger tag window its
			maps need: port/linux/src/xbox_heap.c) */
			platform_log("launcher: %s is here, but SPV3 needs a 64-bit desktop build", name);
#endif
			continue;
		}
		/* (maps_os holds OpenSauce maps, no one's menus: no mode) */
		if (!SDL_strcasecmp(suffix, "os"))
			continue;
		/* (an OpenSauce mod with its own menus, its ui.yelo: a mode as any
		map pack is, read as SPV3's is, port/common/modes/opensauce/game/opensauce_maps.c) */
		if (opensauce_mod_folder(path))
		{
#if defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
			char tag[8];

			snprintf(id, sizeof(id), "%s", suffix);
			for (character = 0; id[character]; character++)
				id[character] = (char)tolower((unsigned char)id[character]);
			snprintf(tag, sizeof(tag), "%.4s", suffix);
			upper(tag);
			mode_add(id, suffix, tag, name, 1);
#else
			platform_log("launcher: %s is here, but OpenSauce mods need a 64-bit desktop build", name);
#endif
			continue;
		}
		if (!posix_find_entry_case_insensitive(path, "ui.map", on_disk, sizeof(on_disk)))
			continue;
		pack = known_pack(suffix);
		if (pack)
			mode_add(pack->id, pack->name, pack->tag, name, 1);
		/* (Stubbs the Zombie's maps, early and rough still:
		port/common/modes/stubbs/game/stubbs_mode.c; not on a console. Only with the
		player's own copy here, never a download) */
		else if (!SDL_strcasecmp(suffix, "stubbs"))
		{
#if !defined(HALO_CONSOLE_NO_STUBBS)
			mode_add("stubbs", "Stubbs the Zombie (Beta)", "STUB", name, 1);
#endif
		}
		else
		{
			char tag[8];

			snprintf(id, sizeof(id), "%s", suffix);
			for (character = 0; id[character]; character++)
				id[character] = (char)tolower((unsigned char)id[character]);
			snprintf(tag, sizeof(tag), "%.4s", suffix);
			upper(tag);
			mode_add(id, suffix, tag, name, 1);
		}
	}
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	/* (the Shadowrun prototype: its maps in assets_shadowrun (or its 2005
	and R6 folders), the s pack's, port/common/modes/shadowrun/game/shadowrun_mode.c. Only
	with the player's own copy here: ADD SHADOWRUN MAPS) */
	{
		int platform_game_assets_present(const char *pack, char *game, unsigned long game_size);
		char game[64];

		if (platform_game_assets_present("s", game, sizeof(game)))
			mode_add("s", "Shadowrun", "SR", "assets_shadowrun", 1);
	}
#endif
#ifdef HALO_HALO2
	/* (the other Halo games the Halo 2 mode plays, launcher_titles above,
	port/linux/game/halo2_mode.c. No ui.map: the menus stay each game's own. Only with
	the player's own files here, in its maps folder or MCC's install, never
	a download) */
	for (index = 0; index < sizeof(launcher_titles) / sizeof(*launcher_titles); index++)
	{
		const struct launcher_title *title;

		/* (one row for each game, the pick of the set it plays now:
		halo2_files_row_pick. The game's other picks are that row's ids
		too, mode_find) */
		if (index && launcher_titles[index - 1].delta_title == launcher_titles[index].delta_title)
			continue;
		title = launcher_titles[index].delta_title < 4 ? title_row_named[launcher_titles[index].delta_title] : NULL;
		if (!title)
			title = launcher_title_find(halo2_files_row_pick(launcher_titles[index].delta_title));
		if (!title)
			title = &launcher_titles[index];
		mode_add(title->id, title->game, title->tag, title->set_folder,
			halo2_files_set_folder(title->delta_title, title->set, NULL, 1024));
	}
	/* (Halo 3: ODST, an Alpha: Halo 3 mode on ODST's maps, offline,
	halo2_mode.c. Listed only with the player's own ODST files here, in
	maps_halo3odst or MCC's halo3odst/maps; never offered to get) */
	if (halo3odst_files_folder(NULL, 1024))
		mode_add(HALO3ODST_FILES_MODE_ID, LAUNCHER_ODST_NAME, "ODST", HALO3ODST_FILES_FOLDER, 1);
#endif
	for (index = 0; index < sizeof(xbox_mod_packs) / sizeof(*xbox_mod_packs); index++)
	{
		char folder[64];

		snprintf(folder, sizeof(folder), "maps_%s", xbox_mod_packs[index].id);
		mode_add(xbox_mod_packs[index].id, xbox_mod_packs[index].name, xbox_mod_packs[index].tag, folder, 0);
	}
}

/* a mode by its id (or a pack's folder name or alias); -1 for none */
static int mode_find(const char *id)
{
	const struct xbox_mod_pack *pack;
	int index;

	if (!id || !*id)
		return -1;
	if (!SDL_strncasecmp(id, "maps_", 5))
		id += 5;
	pack = known_pack(id);
	if (pack)
		id = pack->id;
	for (index = 0; index < launcher.mode_count; index++)
	{
		if (!SDL_strcasecmp(launcher.modes[index].id, id))
			return index;
	}
#ifdef HALO_HALO2
	/* (a pick of a game, by its set, or a bare halo2 or halo3: the game's
	one row, whichever set it plays now. Which set a pick named plays is
	title_row_pick's, for the picks named at the start) */
	{
		int game = halo2_files_pick(id, NULL);

		for (index = 0; game && index < launcher.mode_count; index++)
		{
			if (halo2_files_pick(launcher.modes[index].id, NULL) == game)
				return index;
		}
	}
#endif
	return -1;
}

#ifdef HALO_HALO2
/* the game's row (one for each game: launcher_titles' picks of a game share
it) on a pick of the same game: its id, tag and folder; the name stays the
game's */
static void title_row_set(struct mode *mode, const struct launcher_title *title)
{
	if (!SDL_strcasecmp(mode->id, title->id))
		return;
	if (mode->installed)
		launcher.installed_modes--;
	snprintf(mode->id, sizeof(mode->id), "%s", title->id);
	snprintf(mode->tag, sizeof(mode->tag), "%s", title->tag);
	snprintf(mode->folder, sizeof(mode->folder), "%s", title->set_folder);
	mode->installed = halo2_files_set_folder(title->delta_title, title->set, NULL, 1024);
	if (mode->installed)
		launcher.installed_modes++;
}

/* a pick by its set named for this run (--mode, HALO_PACK_MENUS: a join on
the other set's files starts so, launcher_switch_title): its game's row
plays that set, when its files are here; 0 when they aren't */
static int title_row_pick(const char *id)
{
	const struct launcher_title *title = launcher_title_find(id);
	int index = title ? mode_find(id) : -1;

	if (index < 0 || !halo2_files_set_folder(title->delta_title, title->set, NULL, 1024))
		return 0;
	if (SDL_strcasecmp(launcher.modes[index].id, title->id))
		platform_log("launcher: %s named: Halo %d's row plays its %s for this run", id, title->delta_title,
			title->files);
	if (title->delta_title < 4)
		title_row_named[title->delta_title] = title;
	title_row_set(&launcher.modes[index], title);
	return 1;
}

/* each game's row on the set its setting names now (HALO 2 MENUS changed
in Settings) */
static void title_rows_follow(void)
{
	int index;

	memset(title_row_named, 0, sizeof(title_row_named));
	for (index = 0; index < launcher.mode_count; index++)
	{
		int game = halo2_files_pick(launcher.modes[index].id, NULL);
		const struct launcher_title *title = game ? launcher_title_find(halo2_files_row_pick(game)) : NULL;

		if (title)
			title_row_set(&launcher.modes[index], title);
	}
}

/* (an older file's launcher.mode naming a pick by its set, halo2_mcc and
the rest, from before the one row for each game: the set goes in the
game's menus setting, where that isn't set, and launcher.mode names the
game, halo2 or halo3. The same game, the same files) */
static void title_rows_move_default(void)
{
	const char *named = config_launcher_mode_named(), *set = NULL;
	const char *key, *bare;
	int game = halo2_files_pick(named, &set);
	char was[64];

	if (!game || !set || !(key = halo2_files_menus_key(game)))
		return;
	snprintf(was, sizeof(was), "%s", named);
	bare = game == 3 ? HALO3_FILES_MODE_ID : HALO2_FILES_MODE_ID;
	if (!config_chosen(key) && !config_write(key, set))
		return;
	if (config_launcher_mode_choose(bare))
		platform_log("launcher: launcher.mode %s is Halo %d's row now: %s = \"%s\", launcher.mode = \"%s\"", was, game,
			key, config_string(key), bare);
}
#endif

/* the mode the game starts in without asking: the one launcher.mode names
(config_launcher_mode_named), else the pack whose menus game.pack_menus
asks for, else vanilla */
static int mode_default(void)
{
	int index = mode_find(config_launcher_mode_named());

	if (index < 0 || !launcher.modes[index].installed)
		index = mode_find(config_string("game.pack_menus"));
	if (index < 0 || !launcher.modes[index].installed)
		index = 0;
	return index;
}

/* whether the player chose to be asked each time (or hasn't chosen yet) */
static int mode_asks(void)
{
	return config_launcher_mode_asks();
}

/* how to come back to this screen once a mode skips it (a pack's menus,
Halo CE+'s, have no way here of their own) */
static const char *reopen_hint(void)
{
	if (config_boolean("launcher.hold_to_open"))
		return "To come back here, hold Shift or a controller's Back as Chupathingy starts.";
	return "To come back here, start Chupathingy with --setup.";
}

/* the mode for this run: its menus (game.pack_menus, for this run only). A
player who never picked one keeps what config.toml says */
/* whether the game must start again for the mode mode_apply set: the
Shadowrun prototype's is read as the game starts (its look, its tag
cache's place: shadowrun_mode.c), so a run started without it starts again
with HALO_PACK_MENUS, as the tests start it */
static int mode_restart_needed;

static void mode_apply(int index, int picked)
{
	if (index < 0 || index >= launcher.mode_count || !launcher.modes[index].installed)
		return;
	/* (nor one HALO_PACK_MENUS gives for this run) */
	if (!picked && (!*config_launcher_mode_named() || getenv("HALO_PACK_MENUS")))
		return;
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	{
		/* (the run's mode read from the setting as the game started, as
		config_shadowrun_mode reads it: not shadowrun_mode_active, whose
		first ask keeps the menus' pack, map_pack_menus, for the whole run,
		before the line below sets the one picked) */
		const char *wanted = index ? launcher.modes[index].id : "";
		const char *started = config_string("game.pack_menus");
		int shadowrun = !SDL_strcasecmp(wanted, "s");

		if (shadowrun != (started && !SDL_strcasecmp(started, "s")))
		{
			SDL_setenv_unsafe("HALO_PACK_MENUS", wanted, 1);
			mode_restart_needed = 1;
		}
	}
#endif
	config_set("game.pack_menus", index ? launcher.modes[index].id : "");
	platform_log("launcher: playing %s", index ? launcher.modes[index].id : "vanilla");
}


/* the mode started in from now on, without asking: launcher.mode (the
older two commented out, config_launcher_mode_choose) */
static void mode_make_default(int index)
{
#ifdef HALO_HALO2
	/* (a game's row by the game's id: the set it plays is its menus
	setting's) */
	int game = halo2_files_pick(launcher.modes[index].id, NULL);

	if (game)
	{
		config_launcher_mode_choose(game == 3 ? HALO3_FILES_MODE_ID : HALO2_FILES_MODE_ID);
		return;
	}
#endif
	config_launcher_mode_choose(launcher.modes[index].id);
}

/* ---------- PLAY as a shelf (launcher.game_list = "shelf"): the title
picked in a banner over its PLAY, and every way to play as a banner of its
own below, the installed ones first, four to a line. The rows are Play's
list's (one for each mode, in the shelf's order), so A, X and the prompts
do what they do there; only the drawing and the moves differ. The logic
just below is plain C (tools/test_launcher_shelf.py runs it) */

enum
{
	SHELF_COLUMNS = 4,
	/* (a line of the shelf: a heading, or a line of banners) */
	SHELF_MAXIMUM_LINES = 2 + 2 * ((MAXIMUM_MODES + SHELF_COLUMNS - 1) / SHELF_COLUMNS),
};

/* the shelf's order of count modes: the installed ones, then the others,
each in the list's order; how many are installed */
static int shelf_order(const int *installed, int count, int *order)
{
	int index, placed = 0, ready;

	for (index = 0; index < count; index++)
	{
		if (installed[index])
			order[placed++] = index;
	}
	ready = placed;
	for (index = 0; index < count; index++)
	{
		if (!installed[index])
			order[placed++] = index;
	}
	return ready;
}

/* a move on the shelf (dx or dy, -1 or 1) from a place in its order, of
count, the first ready installed: the place it lands on, the same where it
can't go that way, or -1 left of the first column (out to the sections).
Up and down keep the column, as near as the line below has one, and go
from one shelf to the other */
static int shelf_move(int place, int count, int ready, int dx, int dy)
{
	int start = place < ready ? 0 : ready;
	int length = place < ready ? ready : count - ready;
	int line = (place - start) / SHELF_COLUMNS, column = (place - start) % SHELF_COLUMNS;

	if (place < 0 || place >= count)
		return count ? 0 : -1;
	if (dx < 0)
		return column ? place - 1 : -1;
	if (dx > 0)
		return column + 1 < SHELF_COLUMNS && place + 1 < start + length ? place + 1 : place;
	if (dy > 0)
	{
		if ((line + 1) * SHELF_COLUMNS < length)
		{
			int below = (line + 1) * SHELF_COLUMNS + column;

			return start + (below < length ? below : length - 1);
		}
		if (start == 0 && count > ready)
			return ready + (column < count - ready ? column : count - ready - 1);
		return place;
	}
	if (dy < 0)
	{
		if (line > 0)
			return place - SHELF_COLUMNS;
		if (start == ready && ready > 0)
		{
			int last = (ready - 1) / SHELF_COLUMNS * SHELF_COLUMNS + column;

			return last < ready ? last : ready - 1;
		}
		return place;
	}
	return place;
}

/* the shelf's lines, top to bottom: a heading (-1 INSTALLED, -2 NOT
INSTALLED) before each shelf that has any, then its lines of banners (the
place of each line's first); how many */
static int shelf_lines(int count, int ready, int *lines)
{
	int line_count = 0, place;

	if (ready > 0)
		lines[line_count++] = -1;
	for (place = 0; place < ready; place += SHELF_COLUMNS)
		lines[line_count++] = place;
	if (count > ready)
		lines[line_count++] = -2;
	for (place = ready; place < count; place += SHELF_COLUMNS)
		lines[line_count++] = place;
	return line_count;
}

/* the first line shown (from scroll, the last one's), so that the picked
place's line shows, with its heading when it is its shelf's first, in room
(each line heights[] high) */
static int shelf_scroll(const int *lines, const float *heights, int line_count, int ready, int place, int scroll,
	float room)
{
	int picked = 0, top, index;
	float used;

	for (index = 0; index < line_count; index++)
	{
		if (lines[index] >= 0 && place >= lines[index] && place < lines[index] + SHELF_COLUMNS &&
			(lines[index] < ready) == (place < ready))
		{
			picked = index;
		}
	}
	top = picked > 0 && lines[picked - 1] < 0 ? picked - 1 : picked;
	if (scroll > top)
		scroll = top;
	if (scroll < 0)
		scroll = 0;
	for (;;)
	{
		for (used = 0.0f, index = scroll; index <= picked; index++)
			used += heights[index];
		if (used <= room || scroll >= top)
			break;
		scroll++;
	}
	/* (and no room left empty below while lines above are hidden) */
	while (scroll > 0)
	{
		for (used = heights[scroll - 1], index = scroll; index < line_count; index++)
			used += heights[index];
		if (used > room)
			break;
		scroll--;
	}
	return scroll;
}

/* the shelf's pictures: a title's wide one over its PLAY (_hero) and its
banner's below (_banner) */
enum
{
	SHELF_ART_HERO,
	SHELF_ART_BANNER,
	NUMBER_OF_SHELF_ARTS,
};

/* MCC's Steam app, whose library art Steam keeps in its own cache */
#define SHELF_STEAM_APP "976730"
#define SHELF_STEAM_PATH 512

/* path is folder/name, as the folder has it (case-blind); whether it is there */
static int shelf_art_entry(const char *folder, const char *name, char *path, size_t size)
{
	char on_disk[256];

	if (!folder[0] || !posix_find_entry_case_insensitive(folder, name, on_disk, sizeof(on_disk)))
		return 0;
	return snprintf(path, size, "%s/%s", folder, on_disk) < (int)size;
}

/* where a title's picture of a kind is, in this order: the player's own in
the game data folder's banners (<id>_hero for the wide one first, then
<id>, each .png then .jpg); then, only for a title played from MCC's own
files (from_mcc), the art Steam's library shows for MCC, read in place
from a Steam folder's appcache/librarycache (steam, each folder once): its
older flat names (976730_library_hero.jpg), then its newer folder of the
app's (976730/library_hero.jpg, and in the folders inside that). 1 the
player's, 2 Steam's flat, 3 Steam's folder, with path; 0 none (the banner
is drawn) */
static int shelf_art_find(int kind, const char *data_root, const char *id, int from_mcc,
	const char (*steam)[SHELF_STEAM_PATH], int steam_count, char *path, size_t size)
{
	static const char *const endings[] = { ".png", ".jpg" };
	static const char *const steam_names[NUMBER_OF_SHELF_ARTS][2] =
	{
		[SHELF_ART_HERO] = { "library_hero.jpg", "header.jpg" },
		/* (its hero for a banner too: its header carries MCC's logo, and
		the banner's name says which title it is) */
		[SHELF_ART_BANNER] = { "library_hero.jpg", "header.jpg" },
	};
	char folder[SHELF_STEAM_PATH + 64], appcache[SHELF_STEAM_PATH + 32], name[64];
	int pass, ending, root, which;

	/* the player's */
	if (data_root && data_root[0] && shelf_art_entry(data_root, "banners", folder, sizeof(folder)))
	{
		for (pass = kind == SHELF_ART_HERO ? 0 : 1; pass < 2; pass++)
		{
			for (ending = 0; ending < 2; ending++)
			{
				snprintf(name, sizeof(name), "%s%s%s", id, pass ? "" : "_hero", endings[ending]);
				if (shelf_art_entry(folder, name, path, size))
					return 1;
			}
		}
	}
	if (!from_mcc)
		return 0;
	/* Steam's, by its older names */
	for (root = 0; root < steam_count; root++)
	{
		if (!shelf_art_entry(steam[root], "appcache", appcache, sizeof(appcache)) ||
			!shelf_art_entry(appcache, "librarycache", folder, sizeof(folder)))
		{
			continue;
		}
		for (which = 0; which < 2; which++)
		{
			snprintf(name, sizeof(name), SHELF_STEAM_APP "_%s", steam_names[kind][which]);
			if (shelf_art_entry(folder, name, path, size))
				return 2;
		}
	}
	/* and in its newer folder of the app's */
	for (root = 0; root < steam_count; root++)
	{
		char app[SHELF_STEAM_PATH + 96], inner[SHELF_STEAM_PATH + 384], entry[256];
		void *directory;

		if (!shelf_art_entry(steam[root], "appcache", appcache, sizeof(appcache)) ||
			!shelf_art_entry(appcache, "librarycache", folder, sizeof(folder)) ||
			!shelf_art_entry(folder, SHELF_STEAM_APP, app, sizeof(app)))
		{
			continue;
		}
		for (which = 0; which < 2; which++)
		{
			if (shelf_art_entry(app, steam_names[kind][which], path, size))
				return 3;
			directory = posix_directory_open(app);
			while (directory && posix_directory_next(directory, entry, sizeof(entry)))
			{
				if (snprintf(inner, sizeof(inner), "%s/%s", app, entry) < (int)sizeof(inner) &&
					shelf_art_entry(inner, steam_names[kind][which], path, size))
				{
					posix_directory_close(directory);
					return 3;
				}
			}
			if (directory)
				posix_directory_close(directory);
		}
	}
	return 0;
}

static int shelf_shown(void);
static void shelf_rows(void);
static void shelf_played(int mode);
static int shelf_can_fetch(const struct row *row);
static void shelf_art_question(int mode);
static void shelf_open_banners(int mode);
#ifdef HALO_GAME_BROWSER
static void shelf_key_row(void);
static const char *shelf_key(void);
static void shelf_key_paste(void);
static void shelf_key_forget(void);
static void shelf_fetch_start(int mode);
static void shelf_fetch_poll(void);
#endif

/* ---------- SteamGridDB art

A title's art from SteamGridDB, its community's banners and heroes, got
with the player's own API key (made in their SteamGridDB preferences, kept
in the save folder, readable by them alone): asked for only when they pick
GET ART on the shelf, for a title of shelf_fetch_games, with nothing but
its SteamGridDB game id and the key. The top picture of each kind (no adult,
joke or flashing art) is downloaded, at most SHELF_FETCH_LARGEST bytes,
checked to be a PNG or JPEG picture, and written to banners/ as <id> and
<id>_hero, never over a file there: a title with both of the player's own
is left as it is. Off the main thread (shelf_fetch_start). */
#ifdef HALO_GAME_BROWSER

#define SHELF_FETCH_API "https://www.steamgriddb.com/api/v2"
#define SHELF_FETCH_FILTERS "mimes=image/png,image/jpeg&types=static&nsfw=false&humor=false&epilepsy=false"
/* (Steam's banner sizes, then any: a game of few pictures may have none) */
#define SHELF_FETCH_SIZES "dimensions=460x215,920x430&"

enum
{
	/* a picture's file, at most (a hero is about 3 MB) */
	SHELF_FETCH_LARGEST = 8 * 1024 * 1024,
	/* an answer's, at most (a page of 50 is about 40 KB) */
	SHELF_FETCH_ANSWER = 512 * 1024,
	SHELF_FETCH_FOLDER = 1024,
};

/* what a fetch came to */
enum
{
	SHELF_FETCH_SAVED,
	/* the player's own pictures of it, both: nothing asked for */
	SHELF_FETCH_KEPT,
	SHELF_FETCH_NONE,
	SHELF_FETCH_KEY_REFUSED,
	SHELF_FETCH_FAILED,
	/* no key: nothing asked for */
	SHELF_FETCH_NO_KEY,
};

/* the titles SteamGridDB has a game of, by mode id (CE+ Xbox is Halo's) */
static const struct
{
	const char *mode;
	unsigned long game;
} shelf_fetch_games[] =
{
	{ "vanilla", 38383 },
	{ "cex", 38383 },
	{ "halo2", 35275 },
	{ "halo3", 37017 },
	{ "stubbs", 24676 },
	{ "spv3", 5252528 },
};

static unsigned long shelf_fetch_game(const char *mode)
{
	size_t index;

	for (index = 0; index < sizeof(shelf_fetch_games) / sizeof(*shelf_fetch_games); index++)
	{
		if (!strcmp(shelf_fetch_games[index].mode, mode))
			return shelf_fetch_games[index].game;
	}
	return 0;
}

/* a key as SteamGridDB makes them (letters and digits), from text with
spaces or a line's end around it: 1 with it in key */
static int shelf_fetch_key_take(const char *text, char *key, size_t size)
{
	size_t length;

	text += strspn(text, " \t\r\n");
	length = strspn(text, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
	if (length < 16 || length >= size || length > 64 || text[length + strspn(text + length, " \t\r\n")])
		return 0;
	memcpy(key, text, length);
	key[length] = '\0';
	return 1;
}

/* past a JSON string at text (at its quote), its characters copied into out
(\" \\ \/ undone; a \u.... is a ?); NULL if it doesn't end */
static const char *shelf_json_string(const char *text, char *out, size_t size)
{
	size_t used = 0;

	for (text++; *text && *text != '"'; )
	{
		char character = *text++;

		if (character == '\\')
		{
			character = *text++;
			if (!character)
				return NULL;
			if (character == 'u')
			{
				int digit;

				for (digit = 0; digit < 4 && *text; digit++)
					text++;
				character = '?';
			}
			else if (character != '"' && character != '\\' && character != '/')
				character = ' ';
		}
		if (out && used + 1 < size)
			out[used++] = character;
	}
	if (out && size)
		out[used] = '\0';
	return *text == '"' ? text + 1 : NULL;
}

/* past the JSON value at text, or NULL */
static const char *shelf_json_skip(const char *text)
{
	int depth = 0;

	text += strspn(text, " \t\r\n");
	do
	{
		if (!*text)
			return NULL;
		if (*text == '"')
		{
			if (!(text = shelf_json_string(text, NULL, 0)))
				return NULL;
		}
		else if (*text == '{' || *text == '[')
		{
			depth++;
			text++;
		}
		else if (*text == '}' || *text == ']')
		{
			if (!depth)
				return NULL;
			depth--;
			text++;
		}
		else if (!depth)
			text += strcspn(text, ",}] \t\r\n");
		else
			text++;
	} while (depth);
	return text;
}

/* the value of the object at text's member name (its own, not one of an
object inside it), or NULL */
static const char *shelf_json_member(const char *text, const char *name)
{
	char key[32];

	text += strspn(text, " \t\r\n");
	if (*text != '{')
		return NULL;
	for (text++; ; )
	{
		text += strspn(text, " \t\r\n,");
		if (*text != '"' || !(text = shelf_json_string(text, key, sizeof(key))))
			return NULL;
		text += strspn(text, " \t\r\n");
		if (*text++ != ':')
			return NULL;
		text += strspn(text, " \t\r\n");
		if (!strcmp(key, name))
			return text;
		if (!(text = shelf_json_skip(text)))
			return NULL;
	}
}

/* the first picture's address in an answer of SteamGridDB's
({"success":true,"data":[{...,"url":"..."},...]}): 1 with it in url, 0 if
it has none, -1 for an answer not of that shape */
static int shelf_fetch_first_url(const char *json, char *url, size_t size)
{
	const char *value = shelf_json_member(json, "success");

	if (!value || strncmp(value, "true", 4))
		return -1;
	value = shelf_json_member(json, "data");
	if (!value || *value != '[')
		return -1;
	value++;
	value += strspn(value, " \t\r\n");
	if (*value == ']')
		return 0;
	value = shelf_json_member(value, "url");
	if (!value || *value != '"' || !shelf_json_string(value, url, size) || !url[0])
		return -1;
	return 1;
}

struct shelf_fetch
{
	/* (the API's address: SHELF_FETCH_API, or a test's) */
	char api[256];
	char key[72];
	/* the banners folder, and the title's mode id */
	char folder[SHELF_FETCH_FOLDER];
	char id[32];
	unsigned long game;
	/* what it came to, which pictures were saved, and why it failed */
	int result;
	int saved[2];
	char why[160];
};

/* the picture at folder/name, of either kind of file */
static int shelf_fetch_have(const char *folder, const char *name)
{
	static const char *const kinds[] = { ".png", ".jpg" };
	size_t index;

	for (index = 0; index < 2; index++)
	{
		char path[SHELF_FETCH_FOLDER + 80];
		FILE *file;

		snprintf(path, sizeof(path), "%s/%s%s", folder, name, kinds[index]);
		file = fopen(path, "rb");
		if (file)
		{
			fclose(file);
			return 1;
		}
	}
	return 0;
}

/* SteamGridDB's first picture of a kind of the game's (what: "grids" or
"heroes"), of Steam's banner sizes when sized: 1 with its address in url,
else SHELF_FETCH_NONE, _KEY_REFUSED or _FAILED */
static int shelf_fetch_ask(struct shelf_fetch *fetch, const char *what, int sized, char *url, size_t url_size)
{
	char address[512], headers[160], error[160];
	char *answer = malloc(SHELF_FETCH_ANSWER);
	int status, found;

	if (!answer)
	{
		snprintf(fetch->why, sizeof(fetch->why), "out of memory");
		return SHELF_FETCH_FAILED;
	}
	snprintf(address, sizeof(address), "%s/%s/game/%lu?%s%s", fetch->api, what, fetch->game,
		sized ? SHELF_FETCH_SIZES : "", SHELF_FETCH_FILTERS);
	snprintf(headers, sizeof(headers), "Authorization: Bearer %s\r\nAccept: application/json\r\n", fetch->key);
	status = posix_browser_send(address, NULL, 0, NULL, headers, answer, SHELF_FETCH_ANSWER, error, sizeof(error));
	memset(headers, 0, sizeof(headers));
	if (status == 401 || status == 403)
	{
		free(answer);
		return SHELF_FETCH_KEY_REFUSED;
	}
	if (status == 404)
	{
		free(answer);
		return SHELF_FETCH_NONE;
	}
	if (status != 200)
	{
		if (status)
			snprintf(fetch->why, sizeof(fetch->why), "SteamGridDB answered %d", status);
		else
			snprintf(fetch->why, sizeof(fetch->why), "no answer (%s)", error);
		free(answer);
		return SHELF_FETCH_FAILED;
	}
	found = shelf_fetch_first_url(answer, url, url_size);
	free(answer);
	if (found < 0)
	{
		snprintf(fetch->why, sizeof(fetch->why), "an answer that isn't SteamGridDB's");
		return SHELF_FETCH_FAILED;
	}
	return found ? 1 : SHELF_FETCH_NONE;
}

/* the picture at url downloaded and checked, and kept as folder/name and
its kind's ending: 1, else 0 with why */
static int shelf_fetch_download(struct shelf_fetch *fetch, const char *url, const char *name)
{
	char error[160], path[SHELF_FETCH_FOLDER + 80], part[SHELF_FETCH_FOLDER + 88];
	unsigned char *data, *pixels;
	const char *ending;
	int status = 0, length = -1, used = 0, count = 0, width, height, download;
	FILE *file;

	/* (the pictures come from SteamGridDB's own servers, over HTTPS: a
	test's API, at an http:// address of this computer's, may send its own) */
	if (strncmp(url, "https://", 8) && strncmp(fetch->api, "http://", 7))
	{
		snprintf(fetch->why, sizeof(fetch->why), "a picture not at an https:// address");
		return 0;
	}
	download = posix_browser_download_open(url, build_identity_user_agent(), &status, &length, error, sizeof(error));
	if (!download)
	{
		if (status)
			snprintf(fetch->why, sizeof(fetch->why), "the picture's server answered %d", status);
		else
			snprintf(fetch->why, sizeof(fetch->why), "no picture (%s)", error);
		return 0;
	}
	/* (not the hours a map is given: other requests wait while it is open) */
	posix_browser_download_deadline(download, 60 * 1000);
	if (length > SHELF_FETCH_LARGEST)
	{
		posix_browser_download_close(download);
		snprintf(fetch->why, sizeof(fetch->why), "a picture too large (%d bytes)", length);
		return 0;
	}
	data = malloc(SHELF_FETCH_LARGEST + 1);
	if (!data)
	{
		posix_browser_download_close(download);
		snprintf(fetch->why, sizeof(fetch->why), "out of memory");
		return 0;
	}
	/* (one byte past the most, so a body that goes on is seen) */
	while (used <= SHELF_FETCH_LARGEST && (count = posix_browser_download_read(download, data + used,
		SHELF_FETCH_LARGEST + 1 - used < 65536 ? SHELF_FETCH_LARGEST + 1 - used : 65536)) > 0)
	{
		used += count;
	}
	posix_browser_download_close(download);
	if (used > SHELF_FETCH_LARGEST)
	{
		free(data);
		snprintf(fetch->why, sizeof(fetch->why), "a picture too large");
		return 0;
	}
	if (count < 0 || !used)
	{
		free(data);
		snprintf(fetch->why, sizeof(fetch->why), "the picture's download broke off");
		return 0;
	}
	ending = used > 8 && !memcmp(data, "\x89PNG\r\n\x1A\n", 8) ? ".png" :
		used > 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF ? ".jpg" : NULL;
	pixels = ending ? posix_ui_image_decode_up_to(data, used, 4096, &width, &height) : NULL;
	if (!pixels)
	{
		free(data);
		snprintf(fetch->why, sizeof(fetch->why), "not a PNG or JPEG picture");
		return 0;
	}
	posix_ui_image_free(pixels);
	snprintf(path, sizeof(path), "%s/%s%s", fetch->folder, name, ending);
	snprintf(part, sizeof(part), "%s.part", path);
	file = fopen(part, "wb");
	if (!file || fwrite(data, 1, (size_t)used, file) != (size_t)used || fclose(file) != 0 ||
		posix_replace_file(part, path) != 0)
	{
		if (file)
			remove(part);
		free(data);
		snprintf(fetch->why, sizeof(fetch->why), "the picture couldn't be written");
		return 0;
	}
	free(data);
	return 1;
}

/* the fetch: the banner and the hero the player has none of, from
SteamGridDB (fetch->result and fetch->saved say what it came to) */
static void shelf_fetch_run(struct shelf_fetch *fetch)
{
	static const char *const kinds[2] = { "grids", "heroes" };
	int kind, failed = 0, refused = 0, wanted = 0;

	fetch->saved[0] = fetch->saved[1] = 0;
	fetch->why[0] = '\0';
	if (!fetch->key[0] || !fetch->game)
	{
		fetch->result = SHELF_FETCH_NO_KEY;
		return;
	}
	for (kind = 0; kind < 2 && !refused; kind++)
	{
		char name[48], url[1024];
		int found;

		snprintf(name, sizeof(name), "%s%s", fetch->id, kind ? "_hero" : "");
		if (shelf_fetch_have(fetch->folder, name))
			continue;
		wanted++;
		found = shelf_fetch_ask(fetch, kinds[kind], !kind, url, sizeof(url));
		/* (a banner of any size, cut to the shelf's as a picture of the
		player's is) */
		if (found == SHELF_FETCH_NONE && !kind)
			found = shelf_fetch_ask(fetch, kinds[kind], 0, url, sizeof(url));
		if (found == SHELF_FETCH_KEY_REFUSED)
			refused = 1;
		else if (found == SHELF_FETCH_FAILED)
			failed = 1;
		else if (found == 1)
		{
			if (shelf_fetch_download(fetch, url, name))
				fetch->saved[kind] = 1;
			else
				failed = 1;
		}
	}
	memset(fetch->key, 0, sizeof(fetch->key));
	fetch->result = !wanted ? SHELF_FETCH_KEPT : refused ? SHELF_FETCH_KEY_REFUSED :
		fetch->saved[0] || fetch->saved[1] ? SHELF_FETCH_SAVED : failed ? SHELF_FETCH_FAILED : SHELF_FETCH_NONE;
}

#endif

/* ---------- the rows of each screen */

static struct row *row_add(int action, const char *label)
{
	struct row *row;

	if (launcher.row_count >= MAXIMUM_ROWS)
		return &launcher.rows[MAXIMUM_ROWS - 1];
	row = &launcher.rows[launcher.row_count++];
	memset(row, 0, sizeof(*row));
	row->action = action;
	row->value_color = COLOR_WHITE;
	row->tag_color = COLOR_TAG_BLUE;
	snprintf(row->label, sizeof(row->label), "%s", label);
	return row;
}

/* the newest crash report waiting in the logs folder: its time, 0 for none */
static time_t last_crash(void)
{
	char folder[PATH_SIZE + 16], name[256];
	void *directory;
	time_t newest = 0;

	logs_folder(folder, sizeof(folder));
	strncat(folder, "/crashes", sizeof(folder) - strlen(folder) - 1);
	directory = posix_directory_open(folder);
	while (directory && posix_directory_next(directory, name, sizeof(name)))
	{
		char path[PATH_SIZE + 300];
		struct posix_file_information information;

		if (!ends_with(name, ".txt"))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		if (posix_stat(path, &information) == 0 && (time_t)information.modification_seconds > newest)
			newest = (time_t)information.modification_seconds;
	}
	if (directory)
		posix_directory_close(directory);
	return newest;
}

/* ---------- Settings' rows */

/* ALL: each section of config.toml that has a setting no other tab shows,
in the file's order, with their count; or one section's settings
(settings_rows.h's settings_all_*: the settings table's, each with its
label, values and help) */
static void all_rows(void)
{
	const char *section, *name;
	int section_index, index;
	struct row *row;

	for (section_index = 0; (section = config_section_name(section_index)) != NULL; section_index++)
	{
		size_t length = strlen(section);
		int count = 0;

		if (launcher.screen == _screen_setting_keys && strcmp(section, launcher.setting_section))
			continue;
		for (index = 0; (name = config_setting_name(index)) != NULL; index++)
		{
			const char *help;

			if (strncmp(name, section, length) || name[length] != '.' || !settings_all_listed(name))
				continue;
			count++;
			if (launcher.screen != _screen_setting_keys)
				continue;
			row = row_add(_action_setting_key, settings_all_label(name));
			snprintf(row->key, sizeof(row->key), "%s", name);
			settings_all_value(name, row->value, sizeof(row->value));
			help = settings_all_help(name);
			if (help)
				snprintf(row->help, sizeof(row->help), "%s", help);
			row->cycles = 1;
		}
		if (launcher.screen != _screen_setting_keys && count)
		{
			char label[32];

			settings_all_section_name(section, label, sizeof(label));
			row = row_add(_action_settings_section, label);
			snprintf(row->key, sizeof(row->key), "%s", section);
			snprintf(row->value, sizeof(row->value), "%d", count);
			row->value_color = COLOR_GREY;
		}
	}
}

/* a row of settings_rows.h's */
static struct row *setting_row(const struct settings_row *setting)
{
	struct row *row = row_add(_action_setting, settings_row_label(setting));

	row->setting = setting;
	row->cycles = 1;
	settings_row_value(setting, row->value, sizeof(row->value));
	if (settings_row_restart(setting))
		snprintf(row->badge, sizeof(row->badge), "NEEDS A RESTART");
	return row;
}

/* a tab's rows of settings_rows.h's group: with on_pages 0, only those
no page of the Guide's lists (they are on that page's tab) */
static void group_rows(int group, int on_pages)
{
	const struct settings_row *setting;
	int index;

	for (index = 0; (setting = settings_row_at(group, index)) != NULL; index++)
	{
		if (on_pages || settings_key_page(settings_row_key(setting)) < 0)
			setting_row(setting);
	}
}

/* whether a setting is one of the setup screen's own groups' (a tab of its
own has it) */
static int setup_group_setting(const struct settings_row *setting)
{
	static const int groups[] = { SETTINGS_GROUP_DISPLAY, SETTINGS_GROUP_AUDIO, SETTINGS_GROUP_NETWORK,
		SETTINGS_GROUP_UPDATES };
	const struct settings_row *other;
	size_t group;
	int index;

	for (group = 0; group < sizeof(groups) / sizeof(groups[0]); group++)
	{
		for (index = 0; (other = settings_row_at(groups[group], index)) != NULL; index++)
		{
			if (other == setting)
				return 1;
		}
	}
	return 0;
}

/* a tab of a page of the Guide's SETTINGS: group's rows that no page lists
first (the setup screen's own: the display's mode, the sound's device; -1
for none), then the page's rows in its blocks, a gap above each, as the
Guide has them. The rows the Guide draws itself (its devices, logs and
About, and voice's, whose channel is the game's) aren't here; ALL has
their settings. GAME ends with the Guide's rows no page lists, as the
Guide's GAME does */
static void page_rows(int page, int group)
{
	const struct settings_row *setting;
	const char *const *line;
	int index, gap;

	if (group >= 0)
		group_rows(group, 0);
	gap = launcher.row_count > 0;
	for (line = settings_page_lines(page); line && *line; line++)
	{
		if ((*line)[0] == '#')
		{
			gap = launcher.row_count > 0;
			continue;
		}
		setting = settings_row_for_key(*line);
		if (!setting)
			continue;
		setting_row(setting)->gap = gap;
		gap = 0;
	}
	if (page != SETTINGS_PAGE_OTHER)
		return;
	gap = launcher.row_count > 0;
	for (index = 0; (setting = settings_row_at(SETTINGS_GROUP_GUIDE, index)) != NULL; index++)
	{
		if (settings_key_page(settings_row_key(setting)) >= 0 || setup_group_setting(setting))
			continue;
		setting_row(setting)->gap = gap;
		gap = 0;
	}
}

static void path_row(const char *label, int folder, const char *path)
{
	struct row *row = row_add(_action_open_path, label);

	char whole[PATH_SIZE];
	size_t length;

	row->argument = folder;
	shown_path(path, whole, sizeof(whole));
	/* (a long one: its end, where the folders differ) */
	length = strlen(whole);
	if (length > 72)
		snprintf(row->sub, sizeof(row->sub), "\xE2\x80\xA6%s", whole + length - 70);
	else
		snprintf(row->sub, sizeof(row->sub), "%s", whole);
}

static void settings_rows_build(void)
{
	struct row *row;

	if (launcher.screen == _screen_setting_keys)
	{
		all_rows();
		return;
	}
	switch (launcher.tab)
	{
	case _tab_display:
		page_rows(SETTINGS_PAGE_DISPLAY, SETTINGS_GROUP_DISPLAY);
#ifdef HALO_GAME_BROWSER
		/* (the shelf's: its art from SteamGridDB, with the player's key) */
		if (shelf_shown())
			shelf_key_row();
#endif
		break;
	case _tab_sound:
		page_rows(SETTINGS_PAGE_SOUND, SETTINGS_GROUP_AUDIO);
		break;
	case _tab_game:
		page_rows(SETTINGS_PAGE_GAME, -1);
		break;
	case _tab_mods:
		page_rows(SETTINGS_PAGE_MODS, -1);
		break;
	case _tab_guide:
		page_rows(SETTINGS_PAGE_GUIDE, -1);
		break;
	case _tab_network:
		group_rows(SETTINGS_GROUP_NETWORK, 0);
		/* (network.map_downloads_from_host's: the disclaimer, the one place
		besides the download's own question where "always" is picked) */
		{
			int index;

			for (index = 0; index < launcher.row_count; index++)
			{
				if (launcher.rows[index].setting &&
					!strcmp(settings_row_key(launcher.rows[index].setting), "network.map_downloads_from_host"))
				{
					snprintf(launcher.rows[index].help, sizeof(launcher.rows[index].help), "%s",
						MAP_HOST_DISCLAIMER_SETTING);
				}
			}
		}
		break;
	case _tab_paths:
	{
		char logs[PATH_SIZE];

		logs_folder(logs, sizeof(logs));
		path_row("GAME DATA", _port_folder_data, launcher.root);
		path_row("SAVES", -1, platform_save_root());
		path_row("LOGS", _port_folder_logs, logs);
		path_row("CACHE", _port_folder_cache, platform_folder(_port_folder_cache));
		break;
	}
	case _tab_updates:
	{
		char latest[32], progress[sizeof(launcher.status)];
		int state = updater_check_state(latest, sizeof(latest));
		/* (an install begun here: how it goes, in the status line, on this
		page, with no window or dialog, so under gamescope too) */
		int installing = updater_install_status(progress, sizeof(progress));

		row = row_add(_action_none, "THIS VERSION");
		snprintf(row->value, sizeof(row->value), "%s", build_identity_version());
		/* (the build's own channel; the one it updates from is CHANNEL,
		update.channel, below) */
		row = row_add(_action_none, "BUILD");
		snprintf(row->value, sizeof(row->value), "%s", updater_channel());
		upper(row->value);
		/* (started by RecompLauncher, which installs our releases itself: a
		line in place of the checks and UPDATE, updater_launcher_managed) */
		if (updater_launcher_managed())
		{
			row = row_add(_action_none, "UPDATES");
			snprintf(row->value, sizeof(row->value), "%s", UPDATER_LAUNCHER_LINE);
			break;
		}
		if (state != UPDATER_NOT_CHECKED)
		{
			row = row_add(_action_none, "NEWEST");
			row->value_color = state == UPDATER_NEWER ? COLOR_GREEN : COLOR_GREY;
			snprintf(row->value, sizeof(row->value), "%s", state == UPDATER_CHECKING ? "Checking\xE2\x80\xA6" :
				state == UPDATER_NEWER ? latest : state == UPDATER_LATEST ? "You have it" : "Couldn't check");
		}
		/* (the newer version's what's new, from its list: its heading, then a
		row a line, the line its label, the row's whole width) */
		if (state == UPDATER_NEWER)
		{
			char line[160];
			int index;

			for (index = 0; index < 3 && updater_whats_new(index, line, sizeof(line)); index++)
			{
				if (!index)
					row_add(_action_none, "WHAT'S NEW");
				row = row_add(_action_none, line);
				row->dim = 1;
			}
		}
		/* (a build that never looks for updates, a local one: no CHECK FOR
		UPDATES, CHANNEL or CHECK NOW, which would only say so) */
		if (updater_can_check())
			group_rows(SETTINGS_GROUP_UPDATES, 1);
		/* (update.channel's: what Testing and Nightly mean, and that going
		back never installs an older build) */
		{
			int index;

			for (index = 0; index < launcher.row_count; index++)
			{
				if (launcher.rows[index].setting &&
					!strcmp(settings_row_key(launcher.rows[index].setting), "update.channel"))
				{
					snprintf(launcher.rows[index].help, sizeof(launcher.rows[index].help), "%s",
						UPDATE_CHANNEL_HELP);
				}
			}
		}
		if (installing != UPDATER_INSTALL_IDLE)
		{
			snprintf(launcher.status, sizeof(launcher.status), "%s", progress);
			launcher.status_color = installing == UPDATER_INSTALL_FAILED ? COLOR_AMBER : COLOR_GREEN;
		}
		if (updater_can_check())
		{
			row = row_add(_action_check_updates, "CHECK NOW");
			row->gap = 1;
		}
		/* (in UPDATE's place while it installs, with no second check or
		install: the selection stays where it was) */
		if (installing == UPDATER_INSTALL_DOWNLOADING || installing == UPDATER_INSTALL_INSTALLING)
		{
			row = row_add(_action_none, "UPDATING");
			row->value_color = COLOR_GREEN;
			snprintf(row->value, sizeof(row->value), "%s", installing == UPDATER_INSTALL_INSTALLING ?
				"Restarting" : updater_install_amount(progress, sizeof(progress)));
		}
		else if (state == UPDATER_NEWER || updater_ready(NULL, 0))
		{
#ifdef __APPLE__
			row_add(_action_install_update, "OPEN THE DOWNLOAD PAGE");
#else
			row_add(_action_install_update, installing == UPDATER_INSTALL_FAILED ? "TRY AGAIN" : "UPDATE");
#endif
		}
		break;
	}
	default:
		all_rows();
		break;
	}
}

#if defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
/* SPV3's folder, when it is installed (a mode in Play) */
static int spv3_folder(char *path, size_t size)
{
	int index;

	for (index = 0; index < launcher.mode_count; index++)
	{
		if (!strcmp(launcher.modes[index].id, "spv3") && launcher.modes[index].installed)
		{
			root_path(launcher.modes[index].folder, path, size);
			return 1;
		}
	}
	return 0;
}

/* SPV3's updates and news, as SPV3.4's launcher shows them
(spv3_updates.c), once SPV3 is installed: its files from SPV3's own page */
static void spv3_update_rows(void)
{
	char folder[PATH_SIZE], news[sizeof(launcher.rows[0].help)];
	struct row *row;
	int count, state;

	if (!spv3_folder(folder, sizeof(folder)))
		return;
	spv3_updates_check(folder, 0);
	state = spv3_updates_state(&count, news, sizeof(news), NULL, 0);
	row = row_add(_action_spv3_updates, "SPV3 UPDATES");
	switch (state)
	{
	case SPV3_UPDATES_DONE:
		if (spv3_updates_newer_release())
		{
			/* (a 3.3.0 install held against the newer release's list: no
			count of files, which are right for 3.3.0) */
			snprintf(row->value, sizeof(row->value), "SPV3 %s is out", spv3_updates_newer_release());
			row->value_color = COLOR_GREY;
			snprintf(row->help, sizeof(row->help), "Yours is SPV3 %s, the version this game plays for now.",
				spv3_installer_release_name());
		}
		else if (count)
		{
			snprintf(row->value, sizeof(row->value), "%d file%s", count, count == 1 ? "" : "s");
			row->value_color = COLOR_AMBER;
			snprintf(row->help, sizeof(row->help), count == 1 ? "1 SPV3 file has an update." :
				"%d SPV3 files have updates.", count);
		}
		else
		{
			snprintf(row->value, sizeof(row->value), "Up to date");
			row->value_color = COLOR_GREEN;
		}
		break;
	case SPV3_UPDATES_OFF:
		snprintf(row->value, sizeof(row->value), "Off");
		row->value_color = COLOR_GREY;
		break;
	case SPV3_UPDATES_FAILED:
		snprintf(row->value, sizeof(row->value), "Couldn't check");
		row->value_color = COLOR_AMBER;
		break;
	default:
		snprintf(row->value, sizeof(row->value), "Checking");
		row->value_color = COLOR_GREY;
		break;
	}
	if (news[0])
	{
		row = row_add(_action_none, "SPV3 NEWS");
		snprintf(row->help, sizeof(row->help), "%s", news);
	}
}
#endif

#ifdef HALO_HALO2
static int executable_path(char *path, size_t size);

/* ---------- MAKE VITA MAPS (Maps): the Vita's level files made from the player's own maps

The Halo 3 and Halo 2 multiplayer levels found in the maps folders (Halo 3's Xbox 360 set first, the one Warthog Vita
plays), each ticked to make, and Halo 2's missions (the Vita cannot make them itself), listed unticked; MAKE VITA MAPS
runs this program again as chupathingy --make-vita-maps FOLDER LEVEL... in the
background (h3_vita_maps.c, one level at a time) and shows each level's progress and, in plain words, why one
failed. The folder it fills is laid out as the Vita's data folder: its contents go onto ux0:data/warthog-vita-dev/. */

enum
{
	VITA_MAPS_MOST = 40,
	_vita_map_idle = 0,
	_vita_map_waiting,
	_vita_map_making,
	_vita_map_done,
	_vita_map_failed,
};

static struct
{
	int scanned;
	int count;
	struct
	{
		char name[64];
		char shown[64];         /* the name players know it by (vita_map_shown_name), "" none found */
		char title[8];          /* halo3, halo2 */
		char set[32];           /* its maps folder's name (maps_halo3_xbox360, maps_halo3, maps_halo2_xbox ...) */
		unsigned long long bytes;
		int ticked;
		int state;
		int percent;
		char message[200];
	} levels[VITA_MAPS_MOST];
	char folder[PATH_SIZE];
	SDL_Process *process;
	char set[32];               /* the set being made */
	char line[2048];
	size_t used;
	int stopped;
} vita_maps;

/* a map that is a multiplayer level: not a mission (Halo 3's 010_jungle, Halo 2's 01a_tutorial), the main menu or a
shared map */
static int vita_map_multiplayer(const char *name)
{
	return name[0] && !isdigit((unsigned char)name[0]) && SDL_strcasecmp(name, "mainmenu") && SDL_strcasecmp(name, "shared") &&
		SDL_strcasecmp(name, "campaign") && SDL_strcasecmp(name, "single_player_shared");
}

/* a 32-character UTF-16 name (big-endian or not) as plain text: the font's ASCII, '?' for the rest */
static void vita_map_text16(const unsigned char *at, int big, char *out, size_t size)
{
	size_t used = 0;
	int k;

	for (k = 0; k < 32 && used + 1 < size; k++)
	{
		unsigned c = big ? (unsigned)at[2 * k] << 8 | at[2 * k + 1] : (unsigned)at[2 * k + 1] << 8 | at[2 * k];

		if (!c)
			break;
		out[used++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
	}
	out[used] = '\0';
}

static unsigned long vita_map_le32(const unsigned char *at)
{
	return (unsigned long)at[0] | (unsigned long)at[1] << 8 | (unsigned long)at[2] << 16 | (unsigned long)at[3] << 24;
}

/* the name players know a level by, from the player's own files ("" none):
- Halo 3 (the Xbox 360's disc and MCC alike): the maps folder's info/<level>.mapinfo, 'levl' at 0x30, its English name
  at 0x44 (32 UTF-16 big-endian characters); a "$..." placeholder (MCC's three newer levels) is no name.
- Halo 2's Xbox maps: the scenario's level data (scenario +0x398, a block of count and address), its multiplayer block
  (+0x10), the element's English name at +0x0C (32 UTF-16 characters). The map's header gives the tag index (offset
  0x10, size 0x14) and the tag data's size and the resident size (0x18, 0x1C): the tag data follows the index in the
  file and lies at 0x80061000 + resident - its size in the map's addresses; the index's word 8 is the tag table's
  address, word 12 the scenario's handle (its low half the entry, 16 bytes: group, handle, address, size). MCC's
  Halo 2 maps (compressed) are not read here. */
static void vita_map_shown_name(const char *path, const char *name, int halo3, char *out, size_t size)
{
	char file[PATH_SIZE + 300];
	FILE *stream;

	out[0] = '\0';
	if (halo3)
	{
		unsigned char data[0x84];

		snprintf(file, sizeof(file), "%s/info/%s.mapinfo", path, name);
		if (!(stream = fopen(file, "rb")))
			return;
		if (fread(data, 1, sizeof(data), stream) == sizeof(data) && !memcmp(data + 0x30, "levl", 4) &&
			!(data[0x44] == 0 && data[0x45] == '$'))
			vita_map_text16(data + 0x44, 1, out, size);
		fclose(stream);
		return;
	}
	snprintf(file, sizeof(file), "%s/%s.map", path, name);
	if (!(stream = fopen(file, "rb")))
		return;
	{
		enum { BASE = 0x80061000UL };
		unsigned char header[0x20], index[0x20], entry[16], block[8], element[0x4C];
		unsigned long index_offset, index_size, data_size, resident, tags, handle, address, data_address, count;
		int ok;

		/* (an address of the tag data and n bytes there read into `into`) */
#define VITA_MAP_AT(at, into) (at >= data_address && at - data_address < data_size && \
			fseek(stream, (long)(index_offset + index_size + (at - data_address)), SEEK_SET) == 0 && \
			fread(into, 1, sizeof(into), stream) == sizeof(into))
		ok = fread(header, 1, sizeof(header), stream) == sizeof(header) && !memcmp(header, "daeh", 4);
		index_offset = ok ? vita_map_le32(header + 0x10) : 0;
		index_size = vita_map_le32(header + 0x14);
		data_size = vita_map_le32(header + 0x18);
		resident = vita_map_le32(header + 0x1C);
		data_address = BASE + resident - data_size;
		ok = ok && index_size >= sizeof(index) && resident >= data_size && fseek(stream, (long)index_offset, SEEK_SET) == 0 &&
			fread(index, 1, sizeof(index), stream) == sizeof(index) && !memcmp(index + 0x1C, "sgat", 4);
		tags = ok ? vita_map_le32(index + 8) : 0;
		handle = vita_map_le32(index + 12);
		ok = ok && tags >= BASE && tags - BASE + 16 * ((handle & 0xFFFF) + 1) <= index_size &&
			fseek(stream, (long)(index_offset + tags - BASE + 16 * (handle & 0xFFFF)), SEEK_SET) == 0 &&
			fread(entry, 1, sizeof(entry), stream) == sizeof(entry) && !memcmp(entry, "rncs", 4);
		address = ok ? vita_map_le32(entry + 8) + 0x398 : 0;
		ok = ok && VITA_MAP_AT(address, block) && vita_map_le32(block) >= 1;
		address = ok ? vita_map_le32(block + 4) + 0x10 : 0;
		ok = ok && VITA_MAP_AT(address, block) && (count = vita_map_le32(block)) >= 1;
		address = ok ? vita_map_le32(block + 4) : 0;
		if (ok && VITA_MAP_AT(address, element))
			vita_map_text16(element + 0x0C, 0, out, size);
#undef VITA_MAP_AT
		(void)count;
	}
	fclose(stream);
}

static void vita_maps_scan(void)
{
	static const char *const sets[] = { HALO3_FILES_FOLDER_XBOX360, HALO3_FILES_FOLDER_MCC, HALO3_FILES_FOLDER,
		HALO2_FILES_FOLDER_XBOX, HALO2_FILES_FOLDER_MCC, HALO2_FILES_FOLDER };
	int set, index;

	if (vita_maps.process)
		return;
	vita_maps.count = 0;
	vita_maps.scanned = 1;
	if (!vita_maps.folder[0])
		snprintf(vita_maps.folder, sizeof(vita_maps.folder), "%s/" VW_MADE_FOLDER, launcher.root);
	for (set = 0; set < (int)(sizeof(sets) / sizeof(sets[0])); set++)
	{
		char path[PATH_SIZE], name[256];
		void *directory;

		root_path(sets[set], path, sizeof(path));
		directory = is_directory(path) ? posix_directory_open(path) : NULL;
		while (directory && vita_maps.count < VITA_MAPS_MOST && posix_directory_next(directory, name, sizeof(name)))
		{
			size_t length = strlen(name);
			char file[PATH_SIZE + 256];
			struct posix_file_information information;
			int known = 0;

			if (length < 5 || length >= 68 || SDL_strcasecmp(name + length - 4, ".map"))
				continue;
			name[length - 4] = '\0';
			/* (Halo 2's missions too: the Vita has no room to make one, so a PC makes it or nothing does) */
			if (!vita_map_multiplayer(name) && !(strstr(sets[set], "halo2") && isdigit((unsigned char)name[0])))
				continue;
			/* (the 360 set's first: the same level of the other set not listed again) */
			for (index = 0; index < vita_maps.count; index++)
				known |= !SDL_strcasecmp(vita_maps.levels[index].name, name) &&
					!strcmp(vita_maps.levels[index].title, strstr(sets[set], "halo3") ? "halo3" : "halo2");
			snprintf(file, sizeof(file), "%s/%s.map", path, name);
			if (known || posix_stat(file, &information) != 0)
				continue;
			index = vita_maps.count++;
			memset(&vita_maps.levels[index], 0, sizeof(vita_maps.levels[index]));
			snprintf(vita_maps.levels[index].name, sizeof(vita_maps.levels[index].name), "%s", name);
			snprintf(vita_maps.levels[index].set, sizeof(vita_maps.levels[index].set), "%s", sets[set]);
			snprintf(vita_maps.levels[index].title, sizeof(vita_maps.levels[index].title), "%s", strstr(sets[set], "halo3") ?
				"halo3" : "halo2");
			vita_map_shown_name(path, name, !strcmp(vita_maps.levels[index].title, "halo3"), vita_maps.levels[index].shown,
				sizeof(vita_maps.levels[index].shown));
			vita_maps.levels[index].bytes = (unsigned long long)information.size_low |
				((unsigned long long)information.size_high << 32);
			/* (a mission unticked: a big level, minutes to make) */
			vita_maps.levels[index].ticked = vita_map_multiplayer(name);
		}
		if (directory)
			posix_directory_close(directory);
	}
}

/* the next set's ticked levels started; 0 none left */
static int vita_maps_start_set(void)
{
	const char *arguments[VITA_MAPS_MOST + 4];
	char self[PATH_SIZE];
	SDL_Environment *environment;
	SDL_PropertiesID properties;
	int index, count = 0;

	vita_maps.set[0] = '\0';
	for (index = 0; index < vita_maps.count; index++)
	{
		if (vita_maps.levels[index].state == _vita_map_waiting)
		{
			snprintf(vita_maps.set, sizeof(vita_maps.set), "%s", vita_maps.levels[index].set);
			break;
		}
	}
	if (!vita_maps.set[0] || !executable_path(self, sizeof(self)))
		return 0;
	arguments[count++] = self;
	arguments[count++] = "--make-vita-maps";
	arguments[count++] = vita_maps.folder;
	for (index = 0; index < vita_maps.count; index++)
	{
		if (vita_maps.levels[index].state == _vita_map_waiting && !strcmp(vita_maps.levels[index].set, vita_maps.set))
		{
			static char named[VITA_MAPS_MOST][80];

			snprintf(named[count - 3], sizeof(named[0]), "%s:%s", vita_maps.levels[index].title, vita_maps.levels[index].name);
			arguments[count] = named[count - 3];
			count++;
		}
	}
	arguments[count] = NULL;
	environment = SDL_CreateEnvironment(true);
	/* (the set the copy reads: the Xbox 360 one's own folder, or Halo 3's MCC folder; Halo 2's Xbox or MCC folder) */
	if (environment)
		SDL_SetEnvironmentVariable(environment, "HALO_PACK_MENUS", !strcmp(vita_maps.set, HALO3_FILES_FOLDER_XBOX360) ?
			"halo3_xbox360" : !strcmp(vita_maps.set, HALO2_FILES_FOLDER_XBOX) ? "halo2_xbox" :
			!strcmp(vita_maps.set, HALO2_FILES_FOLDER_MCC) ? "halo2_mcc" : !strcmp(vita_maps.set, HALO2_FILES_FOLDER) ? "halo2" :
			"halo3", true);
	properties = SDL_CreateProperties();
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
	if (environment)
		SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, environment);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
	vita_maps.process = SDL_CreateProcessWithProperties(properties);
	SDL_DestroyProperties(properties);
	if (environment)
		SDL_DestroyEnvironment(environment);
	vita_maps.used = 0;
	if (!vita_maps.process)
	{
		for (index = 0; index < vita_maps.count; index++)
		{
			if (vita_maps.levels[index].state == _vita_map_waiting && !strcmp(vita_maps.levels[index].set, vita_maps.set))
			{
				vita_maps.levels[index].state = _vita_map_failed;
				snprintf(vita_maps.levels[index].message, sizeof(vita_maps.levels[index].message),
					"The maker could not start (%s).", SDL_GetError());
			}
		}
		return 0;
	}
	platform_log("launcher: MAKE VITA MAPS: making the %s levels into %s", vita_maps.set, vita_maps.folder);
	return 1;
}

static void vita_maps_make(void)
{
	int index, ticked = 0;

	if (vita_maps.process)
	{
		/* (pressed again: stopped) */
		vita_maps.stopped = 1;
		SDL_KillProcess(vita_maps.process, true);
		return;
	}
	for (index = 0; index < vita_maps.count; index++)
	{
		if (vita_maps.levels[index].ticked)
		{
			vita_maps.levels[index].state = _vita_map_waiting;
			vita_maps.levels[index].percent = 0;
			vita_maps.levels[index].message[0] = '\0';
			ticked++;
		}
		else if (vita_maps.levels[index].state != _vita_map_done)
			vita_maps.levels[index].state = _vita_map_idle;
	}
	if (!ticked)
	{
		set_status(COLOR_AMBER, "Tick the levels to make first.");
		return;
	}
	make_directories(vita_maps.folder);
	if (!is_directory(vita_maps.folder))
	{
		set_status(COLOR_AMBER, "That folder can't be made. Pick another one.");
		return;
	}
	vita_maps.stopped = 0;
	if (vita_maps_start_set())
		set_status(COLOR_GREEN, "Making %d level%s for the Vita. You can keep using this screen.", ticked, ticked == 1 ? "" : "s");
}

/* a line of the maker's: "level 2/5 guardian: 40%", "...: done (71 MB, 50 s)", "...: failed: why" */
static void vita_maps_line(const char *line)
{
	char title[16], name[64];
	int at, of, percent, index;
	const char *rest;

	if (sscanf(line, "level %d/%d %15[^/]/%63[^:]:", &at, &of, title, name) != 4 || !(rest = strchr(line, ':')))
		return;
	rest++;
	while (*rest == ' ')
		rest++;
	for (index = 0; index < vita_maps.count; index++)
	{
		if (SDL_strcasecmp(vita_maps.levels[index].name, name) || strcmp(vita_maps.levels[index].title, title))
			continue;
		if (!strncmp(rest, "done", 4))
		{
			vita_maps.levels[index].state = _vita_map_done;
			vita_maps.levels[index].percent = 100;
			snprintf(vita_maps.levels[index].message, sizeof(vita_maps.levels[index].message), "Made %s. Copy the folder onto the Vita.",
				rest + 4);
		}
		else if (!strncmp(rest, "failed:", 7))
		{
			vita_maps.levels[index].state = _vita_map_failed;
			snprintf(vita_maps.levels[index].message, sizeof(vita_maps.levels[index].message), "%s", rest + 8);
		}
		else if (sscanf(rest, "%d%%", &percent) == 1)
		{
			vita_maps.levels[index].state = _vita_map_making;
			vita_maps.levels[index].percent = percent;
		}
	}
}

/* (each frame) the maker's lines read; the next set started as one ends */
static void vita_maps_poll(void)
{
	SDL_IOStream *output;
	int exit_code = 0, index;

	if (!vita_maps.process)
		return;
	output = SDL_GetProcessOutput(vita_maps.process);
	for (;;)
	{
		char byte;
		size_t got = output ? SDL_ReadIO(output, &byte, 1) : 0;

		if (!got)
			break;
		if (byte == '\n' || vita_maps.used + 1 >= sizeof(vita_maps.line))
		{
			vita_maps.line[vita_maps.used] = '\0';
			vita_maps_line(vita_maps.line);
			vita_maps.used = 0;
		}
		else
			vita_maps.line[vita_maps.used++] = byte;
	}
	if (!SDL_WaitProcess(vita_maps.process, false, &exit_code))
		return;
	SDL_DestroyProcess(vita_maps.process);
	vita_maps.process = NULL;
	for (index = 0; index < vita_maps.count; index++)
	{
		if ((vita_maps.levels[index].state == _vita_map_waiting || vita_maps.levels[index].state == _vita_map_making) &&
			!strcmp(vita_maps.levels[index].set, vita_maps.set))
		{
			vita_maps.levels[index].state = _vita_map_failed;
			snprintf(vita_maps.levels[index].message, sizeof(vita_maps.levels[index].message), "%s",
				vita_maps.stopped ? "Stopped." : "The maker stopped before this level was made.");
		}
	}
	if (!vita_maps.stopped && vita_maps_start_set())
		return;
	{
		int done = 0, failed = 0;

		for (index = 0; index < vita_maps.count; index++)
		{
			done += vita_maps.levels[index].state == _vita_map_done;
			failed += vita_maps.levels[index].state == _vita_map_failed;
		}
		if (launcher.screen == _screen_vita_maps)
		{
			if (failed)
				set_status(COLOR_AMBER, "%d made, %d failed: each failed level says why.", done, failed);
			else
				set_status(COLOR_GREEN, "Done. Copy what's in %s onto ux0:data/warthog-vita-dev/ on the Vita.", vita_maps.folder);
		}
	}
}

static void vita_maps_rows(void)
{
	struct row *row;
	int index, making = vita_maps.process != NULL, ticked = 0;
	char shown[PATH_SIZE];

	if (!vita_maps.scanned)
		vita_maps_scan();
	for (index = 0; index < vita_maps.count; index++)
		ticked += vita_maps.levels[index].ticked;
	row = row_add(_action_vita_maps_make, making ? "STOP MAKING" : "MAKE VITA MAPS");
	snprintf(row->value, sizeof(row->value), "%d of %d", ticked, vita_maps.count);
	row->value_color = making ? COLOR_GREEN : COLOR_WHITE;
	snprintf(row->help, sizeof(row->help), "%s", making ? "Making the levels, one at a time. Press to stop." :
		vita_maps.count ? "Makes the ticked levels from your own maps, as the Vita would make them. Takes a minute or so each." :
		"No Halo 2 or Halo 3 maps found. Add your maps first (" HALO3_FILES_FOLDER "_xbox360, " HALO3_FILES_FOLDER ", "
		HALO2_FILES_FOLDER_XBOX " or " HALO2_FILES_FOLDER_MCC ").");
	row->disabled = !vita_maps.count && !making;
	row = row_add(_action_vita_maps_folder, "VITA MAPS FOLDER");
	shown_path(vita_maps.folder, shown, sizeof(shown));
	snprintf(row->help, sizeof(row->help), "%s. Its contents go onto ux0:data/warthog-vita-dev/ (VitaShell or USB). Press to "
		"pick another folder.", shown);
	row->disabled = making;
	for (index = 0; index < vita_maps.count; index++)
	{
		char label[80];
		int k;

		snprintf(label, sizeof(label), "%s", vita_maps.levels[index].shown[0] ? vita_maps.levels[index].shown :
			vita_maps.levels[index].name);
		upper(label);
		row = row_add(_action_vita_map_toggle, label);
		row->argument = index;
		row->gap = index == 0;
		snprintf(row->tag, sizeof(row->tag), "%s %s", !strcmp(vita_maps.levels[index].title, "halo3") ? "H3" : "H2",
			strstr(vita_maps.levels[index].set, "xbox360") ? "360" : strstr(vita_maps.levels[index].set, "xbox") ? "XBOX" :
			strstr(vita_maps.levels[index].set, "mcc") ? "MCC" : "");
		row->tag_color = COLOR_TAG_BLUE;
		switch (vita_maps.levels[index].state)
		{
		case _vita_map_waiting:
			snprintf(row->value, sizeof(row->value), "Waiting");
			row->value_color = COLOR_WHITE;
			break;
		case _vita_map_making:
		{
			/* (a bar of ten) */
			char bar[16];
			int filled = vita_maps.levels[index].percent / 10;

			for (k = 0; k < 10; k++)
				bar[k] = k < filled ? '#' : '-';
			bar[10] = '\0';
			snprintf(row->value, sizeof(row->value), "[%s] %d%%", bar, vita_maps.levels[index].percent);
			row->value_color = COLOR_GREEN;
			break;
		}
		case _vita_map_done:
			snprintf(row->value, sizeof(row->value), "Made");
			row->value_color = COLOR_GREEN;
			break;
		case _vita_map_failed:
			snprintf(row->value, sizeof(row->value), "Failed");
			row->value_color = COLOR_AMBER;
			break;
		default:
			snprintf(row->value, sizeof(row->value), "%s %.0f MB", vita_maps.levels[index].ticked ? "[x]" : "[ ]",
				(double)vita_maps.levels[index].bytes / (1024.0 * 1024.0));
			row->value_color = vita_maps.levels[index].ticked ? COLOR_WHITE : COLOR_GREY;
			break;
		}
		if (vita_maps.levels[index].message[0])
			snprintf(row->help, sizeof(row->help), "%s", vita_maps.levels[index].message);
		else if (strcmp(vita_maps.levels[index].title, "halo3") && !vita_map_multiplayer(vita_maps.levels[index].name))
			snprintf(row->help, sizeof(row->help), "%s.map in %s: a mission. The Vita can't make a mission itself; made here, "
				"it plays from the copied folder. Press to %s it.", vita_maps.levels[index].name, vita_maps.levels[index].set,
				vita_maps.levels[index].ticked ? "untick" : "tick");
		else
			snprintf(row->help, sizeof(row->help), "%s.map in %s. Press to %s it.", vita_maps.levels[index].name,
				vita_maps.levels[index].set, vita_maps.levels[index].ticked ? "untick" : "tick");
	}
}

/* ---------- SET UP YOUR VITA (Maps): the guide's screens (vita_wizard_page.h), each a list of rows here */

static struct
{
	/* the screen its rows were last built for: another one opens with its own first row picked */
	int screen;
	/* a disc image is being taken in for it (import_file) */
	int importing;
	/* what the folder dialog open is for (VW_ACT_PICK_*) */
	int pick;
} vita_wizard = { -1, 0, 0 };

static void vita_wizard_rows(void)
{
	const struct vw_view *view = vita_wizard_page_view();
	int index;

	for (index = 0; index < view->row_count; index++)
	{
		const struct vw_row *shown = &view->rows[index];
		struct row *row = row_add(_action_vita_wizard_row, shown->label);

		row->argument = index;
		snprintf(row->value, sizeof(row->value), "%s", shown->value);
		snprintf(row->help, sizeof(row->help), "%s", shown->help);
		snprintf(row->tag, sizeof(row->tag), "%s", shown->tag);
		row->value_color = shown->good ? COLOR_GREEN : shown->dim ? COLOR_GREY : COLOR_WHITE;
		row->cycles = shown->cycles;
		row->gap = shown->gap;
		row->dim = shown->dim;
	}
	if (view->screen != vita_wizard.screen)
	{
		vita_wizard.screen = view->screen;
		launcher.selected = view->first < view->row_count ? view->first : 0;
		launcher.scroll = 0;
	}
	if (launcher.selected >= launcher.row_count)
		launcher.selected = launcher.row_count ? launcher.row_count - 1 : 0;
}

/* the guide's own line under the rows, when it has one */
static void vita_wizard_status(void)
{
	int good = 0;
	const char *status = vita_wizard_page_status(&good);

	if (status[0])
		set_status(good ? COLOR_GREEN : COLOR_AMBER, "%s", status);
}

static void vita_wizard_leave(void)
{
	vita_wizard_page_close();
	vita_wizard.screen = -1;
#ifdef HALO_VITA_SETUP_TOOL
	/* (Warthog Vita Setup: the page is the tool; leaving it closes the tool - launcher_at_start) */
	launcher.done = 1;
	return;
#endif
	launcher.screen = _screen_maps;
	launcher.selected = launcher.maps_row;
	launcher.scroll = 0;
	launcher.status[0] = '\0';
}
#endif

static void build_rows(void)
{
	struct row *row;
	int index;

	launcher.row_count = 0;
	switch (launcher.screen)
	{
	case _screen_welcome:
		row_add(_action_add_file, "COPY FROM MY XBOX DISC IMAGE");
		row_add(_action_make_folders, "MAKE THE FOLDERS, I'LL ADD THE FILES");
		row_add(_action_add_halo_pc, "ADD HALO PC OR CUSTOM EDITION TOO");
		row_add(_action_pick_folder, "I ALREADY HAVE A MAPS FOLDER");
		break;
	case _screen_play:
		if (shelf_shown())
		{
			shelf_rows();
			break;
		}
		for (index = 0; index < launcher.mode_count; index++)
		{
			const struct mode *mode = &launcher.modes[index];

			row = row_add(_action_play_mode, mode->name);
			row->argument = index;
			snprintf(row->tag, sizeof(row->tag), "%s", mode->tag);
			row->tag_color = index ? COLOR_TAG_BLUE : COLOR_TAG_GREEN;
			if (!mode->installed)
			{
				snprintf(row->value, sizeof(row->value), "Not installed");
				row->value_color = COLOR_GREY;
				row->tag_color = COLOR_GREY;
				row->dim = 1;
#ifdef HALO_HALO2
				/* (a pick by its set: the folder its files go in) */
				title_none_help(mode->id, row->help, sizeof(row->help));
#endif
			}
			else if (!mode_maps_ready((int)index))
			{
				/* (Halo 2's and Halo 3's kit is made from Halo's
				bloodgulch.map, the Xbox's, Custom Edition's or MCC's:
				halo2_files_kit_source) */
				snprintf(row->value, sizeof(row->value), "%s",
					!strcmp(mode->id, "s") ? "Shadowrun maps needed" :
					halo2_files_pick(mode->id, NULL) ? "bloodgulch.map needed" : "Xbox maps needed");
				row->value_color = COLOR_AMBER;
				snprintf(row->help, sizeof(row->help), "%s", mode_maps_wanted((int)index));
#ifdef HALO_HALO2
				/* (and what the pick's own files lack, after it) */
				{
					char missing[sizeof(row->help)];
					size_t used = strlen(row->help);

					title_missing_help(mode->id, missing, sizeof(missing));
					if (missing[0])
						snprintf(row->help + used, sizeof(row->help) - used, "%s%s", used ? " " : "", missing);
				}
#endif
			}
			else
			{
				snprintf(row->value, sizeof(row->value), "Ready");
				row->value_color = COLOR_GREEN;
#ifdef HALO_HALO2
				/* (a pick's files that lack what the game uses: what that
				means, in short) */
				title_missing_help(mode->id, row->help, sizeof(row->help));
				if (!row->help[0])
					title_both_help(mode->id, row->help, sizeof(row->help));
				if (!strcmp(mode->id, HALO3ODST_FILES_MODE_ID))
					snprintf(row->help, sizeof(row->help), "%s", LAUNCHER_ODST_HELP);
#endif
			}
		}
		if (launcher.installed_modes > 1)
		{
			row = row_add(_action_start_mode, "START WITH");
			row->cycles = 1;
			row->gap = 1;
			if (mode_asks())
				snprintf(row->value, sizeof(row->value), "ASK EACH TIME");
			else
				snprintf(row->value, sizeof(row->value), "%s", launcher.modes[mode_default()].name);
		}
		row = row_add(_action_play, "PLAY");
		row->gap = launcher.installed_modes <= 1;
		if (launcher.mode >= 0 && launcher.mode < launcher.mode_count && launcher.installed_modes > 1)
			snprintf(row->value, sizeof(row->value), "%s", launcher.modes[launcher.mode].name);
		row->value_color = COLOR_WHITE;
		if (!mode_maps_ready(launcher.mode))
			snprintf(row->help, sizeof(row->help), "%s", mode_maps_wanted(launcher.mode));
		break;
	case _screen_maps:
		for (index = 0; index < launcher.family_count; index++)
		{
			const struct family *family = &launcher.families[index];

			row = row_add(_action_family, family->name);
			row->argument = index;
			snprintf(row->tag, sizeof(row->tag), "%s", family->tag);
			row->tag_color = family->kind == _family_xbox ? COLOR_TAG_GREEN : COLOR_TAG_BLUE;
			family_state(family, row->value, sizeof(row->value), &row->value_color);
			if (row->value_color == COLOR_GREY)
				row->dim = 1;
		}
		if (launcher.old_folders)
		{
			row = row_add(_action_move_old_folders, "MOVE TO THE NEW FOLDERS");
			row->gap = 1;
		}
#ifdef HALO_HALO2
		/* (each game whose files MCC has: GET from the player's own MCC,
		through the game's own Steam download; its state the row's value.
		Only the games this build plays have a row: workshop_browser_title) */
		for (index = 0; index < STEAM_TITLE_COUNT; index++)
		{
			const struct steam_bridge_title *known = steam_bridge_title(index);
			char value[32], text[64];
			int state, title = index, mode;

			state = workshop_browser_title(title, value, sizeof(value));
			if (state == WORKSHOP_TITLE_OFF)
				continue;
			if (state == WORKSHOP_TITLE_READY)
			{
				/* (just got: the mode is Ready now) */
				for (mode = 0; mode < launcher.mode_count; mode++)
				{
					if (!strcmp(launcher.modes[mode].id, known->id) && !launcher.modes[mode].installed)
						break;
				}
				if (mode < launcher.mode_count)
				{
					modes_find();
					break;
				}
				snprintf(text, sizeof(text), "%s FROM YOUR MCC", known->name);
				upper(text);
				row = row_add(_action_get_title, text);
				row->argument = title;
				row->gap = index == 0;
				row->value_color = COLOR_GREEN;
				snprintf(row->value, sizeof(row->value), "Ready");
				if (known->playable)
					snprintf(row->help, sizeof(row->help), "%s's files are in. Play it from PLAY.", known->name);
				else
					snprintf(row->help, sizeof(row->help), "%s's files are in.", known->name);
				continue;
			}
			snprintf(text, sizeof(text), "GET %s FROM YOUR MCC", known->name);
			upper(text);
			row = row_add(_action_get_title, text);
			row->argument = title;
			row->gap = index == 0;
			row->value_color = COLOR_AMBER;
			switch (state)
			{
			case WORKSHOP_TITLE_GET:
				snprintf(row->value, sizeof(row->value), "%s", known->size);
				snprintf(row->help, sizeof(row->help), "Downloads its maps from your MCC on Steam. We never host them.");
				break;
			case WORKSHOP_TITLE_LINK:
				snprintf(row->value, sizeof(row->value), "Link Steam first");
				snprintf(row->help, sizeof(row->help), "Play, open the Guide, then SETTINGS > STEAM ACCOUNT > LINK.");
				break;
			case WORKSHOP_TITLE_GETTING:
				snprintf(row->value, sizeof(row->value), "%s", value);
				row->value_color = COLOR_GREEN;
				snprintf(row->help, sizeof(row->help), "Press again to stop. GET goes on from where it stopped.");
				break;
			case WORKSHOP_TITLE_STOPPED:
				snprintf(row->value, sizeof(row->value), "Stopped");
				snprintf(row->help, sizeof(row->help), "Press to go on from where it stopped. "
					"The Guide's Workshop tab can delete it.");
				break;
			case WORKSHOP_TITLE_NOT_OWNED:
				snprintf(row->value, sizeof(row->value), "Not owned");
				snprintf(row->help, sizeof(row->help), "This Steam account doesn't own MCC. Press to open its store page.");
				break;
			case WORKSHOP_TITLE_STEAM:
				snprintf(row->value, sizeof(row->value), "In Steam");
				snprintf(row->help, sizeof(row->help), "In Steam: MCC > Properties > DLC. Tick %s's multiplayer.",
					steam_bridge_title(title)->name);
				break;
			default:
				snprintf(row->value, sizeof(row->value), "%s", value[0] ? value : "Failed");
				/* (the reason, as workshop_browser_title gives it: sc_errors.c's
				words; the download's own log line has the rest) */
				if (!strcmp(value, "DISK FULL"))
					snprintf(row->help, sizeof(row->help), "Free up some space, then press to go on.");
				else if (!strcmp(value, "OFFLINE"))
					snprintf(row->help, sizeof(row->help), "No connection. Press to try again.");
				else if (!strcmp(value, "STEAM BUSY"))
					snprintf(row->help, sizeof(row->help), "Steam's servers didn't answer. Try again in a bit.");
				else if (!strcmp(value, "SIGN IN"))
					snprintf(row->help, sizeof(row->help),
						"Link Steam again: Play, open the Guide, then SETTINGS > STEAM ACCOUNT.");
				else
					snprintf(row->help, sizeof(row->help), "Press to try again.");
				break;
			}
		}
#endif
		row = row_add(_action_add_file, "ADD MAPS FROM A FILE");
		row->gap = !launcher.old_folders;
#if defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
		/* (SPV3 from the player's own copy of its release: spv3_installer.c) */
		row = row_add(_action_add_spv3, "ADD SPV3");
		snprintf(row->help, sizeof(row->help), "Pick SPV3's release zip. Bring your own copy.");
		spv3_update_rows();
#endif
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
		/* (the Shadowrun prototype's maps, from the player's own copy:
		shadowrun_maps_picked) */
		row = row_add(_action_add_shadowrun, "ADD SHADOWRUN MAPS");
		snprintf(row->help, sizeof(row->help), "Pick a Shadowrun maps folder: 2004, 2005 or R6. Bring your own copy.");
#endif
#ifdef HALO_HALO2
		row = row_add(_action_vita_wizard, "SET UP YOUR VITA");
		snprintf(row->help, sizeof(row->help), "Step by step: your games' levels made here and sent to your Vita.");
		row = row_add(_action_vita_maps, "MAKE VITA MAPS");
		snprintf(row->help, sizeof(row->help), "Make your Halo 3 maps' levels for Warthog Vita here, then copy them to the Vita.");
#endif
		row_add(_action_make_folders, "MAKE THE FOLDERS");
		row = row_add(_action_open_game_folder, "OPEN GAME FOLDER");
		shown_path(launcher.root, row->help, sizeof(row->help));
		break;
#ifdef HALO_HALO2
	case _screen_vita_maps:
		vita_maps_rows();
		break;
	case _screen_vita_wizard:
		vita_wizard_rows();
		break;
#endif
	case _screen_family:
	{
		const struct family *family = &launcher.families[launcher.family];

		row_add(_action_open_family_folder, "OPEN FOLDER");
		row = row_add(_action_check_family, "CHECK MY MAPS");
		family_check_text(family, row->value, sizeof(row->value), &row->value_color);
		/* (what is wrong, where something is: the missing files by name) */
		if ((family->kind == _family_custom_edition || family_needs_resources(family) ||
			family->kind == _family_pack) && family->missing)
		{
			/* (the resource maps every Halo PC family reads are Custom
			Edition's, in maps_ce, whichever family's page this is) */
			if (family_needs_resources(family) && family->kind != _family_custom_edition)
				snprintf(row->help, sizeof(row->help), "Missing in " GAME_ASSETS_SHOWN_CE ": %s",
					family->missing_names);
			else
				snprintf(row->help, sizeof(row->help), "Missing: %s", family->missing_names);
		}
		else if (family->other_game)
			family_other_game_help(family, row->help, sizeof(row->help));
		else if (family->stray)
			snprintf(row->help, sizeof(row->help), "CE maps go in " GAME_ASSETS_SHOWN_CE ", Halo PC maps in "
				GAME_ASSETS_SHOWN_PC ", HaloMD in " GAME_ASSETS_SHOWN_MD ".");
		switch (family->kind)
		{
		case _family_xbox:
			row_add(_action_add_file, "ADD FROM MY DISC IMAGE");
			break;
		case _family_custom_edition:
			row_add(_action_add_halo_pc, "ADD THE CE INSTALLER");
			break;
		case _family_halo_pc:
			row_add(_action_add_halo_pc, "ADD FROM MY CD IMAGE");
			break;
		default:
			break;
		}
		break;
	}
	case _screen_map_list:
		for (index = 0; index < launcher.map_entry_count && launcher.row_count < MAXIMUM_ROWS; index++)
		{
			row = row_add(_action_none, launcher.map_entries[index].name);
			snprintf(row->value, sizeof(row->value), "%s", launcher.map_entries[index].state);
			row->value_color = launcher.map_entries[index].color;
		}
		if (index < launcher.map_entry_count)
		{
			snprintf(launcher.rows[MAXIMUM_ROWS - 1].label, sizeof(launcher.rows[0].label), "AND %d MORE",
				launcher.map_entry_count - MAXIMUM_ROWS + 1);
			launcher.rows[MAXIMUM_ROWS - 1].value[0] = '\0';
		}
		break;
	case _screen_settings:
	case _screen_setting_keys:
		settings_rows_build();
		break;
	case _screen_logs:
	{
		time_t crash = last_crash();

		if (log_send_available())
		{
			row = row_add(_action_send_logs, "SEND MY LOGS");
			snprintf(row->value, sizeof(row->value), "%s", LOG_SEND_SITE);
			row->value_color = COLOR_GREY;
		}
		row_add(_action_open_logs, "OPEN LOGS FOLDER");
		if (crash)
		{
			struct tm when;
			time_t now = time(NULL);
			struct tm today;

			row = row_add(_action_open_crashes, "LAST CRASH");
			when = *localtime(&crash);
			today = *localtime(&now);
			if (when.tm_year == today.tm_year && when.tm_yday == today.tm_yday)
				strftime(row->value, sizeof(row->value), "Today %H:%M", &when);
			else
				strftime(row->value, sizeof(row->value), "%b %d, %H:%M", &when);
			row->value_color = COLOR_AMBER;
		}
		row_add(_action_copy_version, "COPY VERSION INFO");
		row_add(_action_discord, "GET HELP ON DISCORD");
		break;
	}
	}
	if (launcher.selected >= launcher.row_count)
		launcher.selected = launcher.row_count ? launcher.row_count - 1 : 0;
}

/* ---------- drawing */

static float layout_width(void)
{
	return launcher.right - launcher.left;
}

/* a string at size, made smaller (to 70%) to fit width, then cut */
static float text_fit(int font, float size, float x, float y, int align, unsigned int color, unsigned int glow,
	float width, const char *text)
{
	char cut[256];
	float fitted = size;
	size_t length;

	while (fitted > size * 0.7f && ui_overlay_text_width(font, fitted, text) > width)
		fitted -= size * 0.05f;
	snprintf(cut, sizeof(cut), "%s", text);
	length = strlen(cut);
	while (length > 1 && ui_overlay_text_width(font, fitted, cut) > width)
	{
		/* (whole UTF-8 characters off the end, then the ellipsis) */
		length--;
		while (length > 1 && ((unsigned char)cut[length] & 0xC0) == 0x80)
			length--;
		snprintf(cut + length, sizeof(cut) - length, "\xE2\x80\xA6");
		if (ui_overlay_text_width(font, fitted, cut) <= width)
			break;
		cut[length] = '\0';
	}
	/* (a little lower when made smaller, so it stays centered on its line) */
	y += (size - fitted) * 0.5f;
	if (glow)
		return ui_overlay_text_glow(font, fitted, x, y, align, color, glow, cut);
	return ui_overlay_text(font, fitted, x, y, align, color, cut);
}

/* text wrapped to width (a path breaks after its separators): up to
maximum lines, line_height apart, the last one cut short; how many */
static int text_wrapped(int font, float size, float x, float y, float width, float line_height, int maximum,
	unsigned int color, const char *text)
{
	char line[512];
	const char *cursor = text;
	int lines = 0;

	while (*cursor && lines < maximum)
	{
		size_t taken = 0, scanned = 0;

		while (*cursor == ' ')
			cursor++;
		if (!*cursor)
			break;
		for (;;)
		{
			size_t next = scanned;

			while (cursor[next] == ' ')
				next++;
			while (cursor[next] && cursor[next] != ' ' && cursor[next] != '/' && cursor[next] != '\\')
				next++;
			if (cursor[next] == '/' || cursor[next] == '\\')
				next++;
			if (next == scanned || next >= sizeof(line))
				break;
			memcpy(line, cursor, next);
			line[next] = '\0';
			if (taken && ui_overlay_text_width(font, size, line) > width)
				break;
			taken = scanned = next;
			if (!cursor[next])
				break;
		}
		if (!taken)
			taken = strlen(cursor) < sizeof(line) - 1 ? strlen(cursor) : sizeof(line) - 1;
		if (lines == maximum - 1 && cursor[taken])
			text_fit(font, size, x, y + (float)lines * line_height, UI_ALIGN_LEFT, color, 0, width, cursor);
		else
		{
			memcpy(line, cursor, taken);
			line[taken] = '\0';
			text_fit(font, size, x, y + (float)lines * line_height, UI_ALIGN_LEFT, color, 0, width, line);
		}
		cursor += taken;
		lines++;
	}
	return lines;
}

static void target_add(float x0, float y0, float x1, float y1, int kind, int index)
{
	if (launcher.target_count >= MAXIMUM_TARGETS)
		return;
	launcher.targets[launcher.target_count].x0 = x0;
	launcher.targets[launcher.target_count].y0 = y0;
	launcher.targets[launcher.target_count].x1 = x1;
	launcher.targets[launcher.target_count].y1 = y1;
	launcher.targets[launcher.target_count].kind = kind;
	launcher.targets[launcher.target_count].index = index;
	launcher.targets[launcher.target_count].arrow_left = 0.0f;
	launcher.targets[launcher.target_count].arrow_middle = 0.0f;
	launcher.target_count++;
}

/* the target just added has arrows: a click from left on steps its value,
back left of middle */
static void target_arrows(float left, float middle)
{
	if (!launcher.target_count)
		return;
	launcher.targets[launcher.target_count - 1].arrow_left = left;
	launcher.targets[launcher.target_count - 1].arrow_middle = middle;
}

/* the backdrop: dark space and stars (the plasma is the selection's: the
overlay's own noise, as no map is loaded yet) */
static void draw_backdrop(void)
{
	float left = launcher.left, width = layout_width();
	unsigned int seed = 7;
	int index;

	ui_overlay_gradient(left, 0, width, 265, 0, ui_style_color(UI_COLOR_BACKDROP_TOP),
		ui_style_color(UI_COLOR_BACKDROP_MIDDLE));
	ui_overlay_gradient(left, 265, width, 215, 0, ui_style_color(UI_COLOR_BACKDROP_MIDDLE),
		ui_style_color(UI_COLOR_BACKDROP_BOTTOM));
	for (index = 0; index < 160; index++)
	{
		float x, y, size, alpha;

		seed = seed * 1103515245u + 12345u;
		x = (float)(seed >> 8 & 0xFFFF) / 65535.0f;
		seed = seed * 1103515245u + 12345u;
		y = (float)(seed >> 8 & 0xFFFF) / 65535.0f;
		seed = seed * 1103515245u + 12345u;
		size = 0.35f + (float)(seed >> 8 & 0xFF) / 255.0f * 0.8f;
		seed = seed * 1103515245u + 12345u;
		alpha = 0.15f + (float)(seed >> 8 & 0xFF) / 255.0f * 0.55f;
		ui_overlay_rect(left + x * width, y * 480.0f, size, size, size * 0.5f,
			with_alpha(ui_style_color(UI_COLOR_STAR), (unsigned int)(alpha * 255.0f)));
	}
}

/* a glowing rule across the screen, as the Guide's mockups have under the
title and over the prompts */
static void draw_rule(float y)
{
	ui_overlay_rect(launcher.left, y - 2.0f, layout_width(), 5.0f, 0, COLOR_RULE_GLOW);
	ui_overlay_rect(launcher.left, y - 0.5f, layout_width(), 1.5f, 0, COLOR_RULE);
}

static const char *screen_title(void)
{
	static char title[64];

	switch (launcher.screen)
	{
	case _screen_welcome:
		return "WELCOME";
	case _screen_maps:
#ifdef HALO_HALO2
	case _screen_vita_maps:
	case _screen_vita_wizard:
#endif
		return "MAPS";
	case _screen_family:
	case _screen_map_list:
		snprintf(title, sizeof(title), "%s", launcher.families[launcher.family].name);
		return title;
	case _screen_logs:
		return "LOGS & HELP";
	case _screen_settings:
	case _screen_setting_keys:
		return "SETTINGS";
	case _screen_about:
		return "ABOUT";
	default:
		return "CHUPATHINGY";
	}
}

static void draw_header(void)
{
	float width = layout_width();
	float corner = launcher.right - width * 0.05f;
	char line[96];

	text_fit(UI_FONT_TITLE, 15.5f, launcher.left + width * 0.086f, 25.0f, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW,
		width * 0.62f, screen_title());
#ifdef HALO_VITA_SETUP_TOOL
	snprintf(line, sizeof(line), "Warthog Vita Setup %s", build_identity_version());
#else
	snprintf(line, sizeof(line), "Chupathingy %s", build_identity_version());
#endif
	ui_overlay_text(UI_FONT_MENU, 8.5f, corner, 27.0f, UI_ALIGN_RIGHT, COLOR_WHITE, line);
	snprintf(line, sizeof(line), "%s %s", build_identity_platform(), sizeof(void *) == 8 ? "64-bit" : "32-bit");
	ui_overlay_text(UI_FONT_MENU, 7.5f, corner, 41.0f, UI_ALIGN_RIGHT, COLOR_FAINT, line);
	draw_rule(75.0f);
}

/* the sections, Xbox main-menu rows: the one open lit while it has the
focus, its capsule kept (unlit) while the panel has it */
static void draw_sections(void)
{
	float width = layout_width();
	float x = launcher.left + width * 0.075f;
	float column = width * 0.234f;
	float y = 93.0f;
	int index;

	for (index = 0; index < NUMBER_OF_SECTIONS; index++)
	{
		int picked = index == launcher.section;
		int lit = picked && !launcher.in_panel;
#ifdef HALO_VITA_SETUP_TOOL
		/* (Warthog Vita Setup: its page and QUIT, nothing that plays: open_section) */
		if (index != _section_maps && index != _section_quit)
			continue;
#endif

		if (index == _section_quit)
		{
			ui_overlay_rect(x + 9.0f, y + 6.0f, column - 18.0f, 1.3f, 0, COLOR_SEPARATOR);
			y += 13.0f;
		}
		if (picked)
			ui_style_row(x, y, column, 29.0f, lit);
		text_fit(UI_FONT_MENU, 16.0f, x + 9.5f, y + 6.5f, UI_ALIGN_LEFT, picked ? COLOR_WHITE : COLOR_NAV,
			lit ? COLOR_SELECTED_GLOW : COLOR_NAV_GLOW, column - 18.0f, section_names[index]);
		target_add(x, y, x + column, y + 29.0f, _target_section, index);
		y += 33.0f;
	}
}

/* a triangle of rects (left or right), height high, centered on y */
static void draw_arrow(float x, float y, int left, unsigned int color)
{
	int slice;

	for (slice = 0; slice < 5; slice++)
	{
		float height = 9.0f - (float)slice * 2.0f;
		float column = left ? x + 4.0f - (float)slice : x + (float)slice;

		ui_overlay_rect(column, y - height * 0.5f, 1.05f, height, 0, color);
	}
}

/* the same, up or down: more rows that way */
static void draw_arrow_vertical(float x, float y, int up, unsigned int color)
{
	int slice;

	for (slice = 0; slice < 4; slice++)
	{
		float width = 7.0f - (float)slice * 2.0f;
		float row = up ? y + 3.0f - (float)slice : y + (float)slice;

		ui_overlay_rect(x - width * 0.5f, row, width, 1.05f, 0, color);
	}
}

/* a row's height */
static float row_height(const struct row *row)
{
	return row->sub[0] ? 35.0f : 32.0f;
}

/* a row: its capsule (ui_style_row), its tag, its label (and the line under
it), its value; its height */
static float draw_row(const struct row *row, int index, float x, float y, float width, int picked, int lit)
{
	float height = row_height(row);
	float label_x = x + 11.0f;
	float value_width = 0.0f;
	unsigned int label_color = row->disabled || row->dim ? COLOR_ROW_DIM : picked && lit ? COLOR_WHITE : COLOR_ROW;

	/* (a setting: the row the Guide's SETTINGS draws too) */
	if ((row->setting || row->key[0]) && row->cycles)
	{
		float left, middle;

		ui_style_setting(x, y, width, height, 1.3f, row->label, row->badge, row->value, picked && lit);
		ui_style_setting_arrows(&left, &middle);
		target_add(x, y, x + width, y + height, _target_row, index);
		target_arrows(left, middle);
		return height;
	}
	ui_style_row(x, y, width, height, picked && lit);
	if (row->tag[0])
	{
		float tag_y = y + (height - 12.0f) * 0.5f;

		ui_overlay_outline(label_x, tag_y, 29.0f, 12.0f, 3.0f, 0.8f, with_alpha(row->tag_color, 0x99));
		text_fit(UI_FONT_MENU, 8.5f, label_x + 14.5f, tag_y + 1.5f, UI_ALIGN_CENTER, row->tag_color, 0, 26.0f,
			row->tag);
		label_x += 38.0f;
	}
	if (row->cycles)
	{
		float right = x + width - 11.0f;
		float center = right - 62.0f;

		draw_arrow(right - 5.0f, y + height * 0.5f, 0, COLOR_NAV);
		draw_arrow(right - 124.0f, y + height * 0.5f, 1, COLOR_NAV);
		text_fit(UI_FONT_MENU, 12.5f, center, y + (height - 12.5f) * 0.5f, UI_ALIGN_CENTER, COLOR_WHITE, 0, 104.0f,
			row->value);
		value_width = 130.0f;
	}
	else if (row->value[0])
	{
		float maximum = width * 0.5f;

		value_width = ui_overlay_text_width(UI_FONT_MENU, 12.5f, row->value);
		if (value_width > maximum)
			value_width = maximum;
		text_fit(UI_FONT_MENU, 12.5f, x + width - 11.0f, y + (height - 12.5f) * 0.5f, UI_ALIGN_RIGHT,
			row->value_color, 0, maximum, row->value);
		value_width += 10.0f;
	}
	if (row->sub[0])
	{
		text_fit(UI_FONT_MENU, 15.0f, label_x, y + 3.0f, UI_ALIGN_LEFT, label_color, picked && lit ? COLOR_ROW_GLOW : 0,
			x + width - 11.0f - value_width - label_x, row->label);
		text_fit(UI_FONT_MENU, 8.0f, label_x, y + 21.5f, UI_ALIGN_LEFT, COLOR_GREY, 0,
			x + width - 11.0f - label_x, row->sub);
	}
	else
	{
		text_fit(UI_FONT_MENU, 15.0f, label_x, y + (height - 15.0f) * 0.5f + 0.5f, UI_ALIGN_LEFT, label_color,
			picked && lit ? COLOR_ROW_GLOW : 0, x + width - 11.0f - value_width - label_x, row->label);
	}
	target_add(x, y, x + width, y + height, _target_row, index);
	/* (the arrows: right - 129 to right) */
	if (row->cycles)
		target_arrows(x + width - 11.0f - 135.0f, x + width - 11.0f - 62.0f);
	return height;
}

/* the panel (ui_style_panel): its heading, what goes above its rows, the
rows (scrolled to the selected one), then the status or the row's line */
static void draw_panel(float x0, float y0, float x1, float y1)
{
	float width = x1 - x0;
	float inner = width - 30.0f;
	float x = x0 + 15.0f;
	float y = y0 + 13.0f;
	const char *heading = "";
	const char *line = "";
	char text[600];
	float bottom, rows_top;
	int index, first, last, lines;
	int lit = launcher.in_panel || launcher.screen == _screen_welcome;

	ui_style_panel(x0, y0, width, y1 - y0, 1.0f);
	switch (launcher.screen)
	{
	case _screen_welcome:
		heading = "ADD YOUR MAPS";
		break;
	case _screen_play:
		heading = "CHOOSE HOW TO PLAY";
		break;
	case _screen_maps:
		heading = "YOUR MAPS";
		break;
	case _screen_family:
		heading = "FOLDER";
		break;
#ifdef HALO_HALO2
	case _screen_vita_maps:
		heading = "MAKE VITA MAPS";
		break;
	case _screen_vita_wizard:
		heading = vita_wizard_page_view()->heading;
		break;
#endif
	case _screen_map_list:
		heading = "MAPS";
		break;
	case _screen_logs:
		heading = "HELP";
		break;
	}
	if (launcher.screen == _screen_about)
	{
		/* (about.c's page, its headings its own) */
		about_render(&launcher.about, x + 1.0f, y, x + inner, y1 - 14.0f);
		if (launcher.about.licenses_x1 > launcher.about.licenses_x0)
		{
			target_add(launcher.about.licenses_x0, launcher.about.licenses_y0, launcher.about.licenses_x1,
				launcher.about.licenses_y1, _target_button, _button_a);
		}
		return;
	}
	if (launcher.screen == _screen_settings || launcher.screen == _screen_setting_keys)
	{
		float starts[NUMBER_OF_TABS], ends[NUMBER_OF_TABS];

		ui_style_tabs(x, x + inner, y - 3.0f, 20.0f, tab_names, NUMBER_OF_TABS, launcher.tab, "Q", "C", starts, ends);
		for (index = 0; index < NUMBER_OF_TABS; index++)
			target_add(starts[index], y - 3.0f, ends[index], y + 17.0f, _target_tab, index);
		y += 25.0f;
		if (launcher.screen == _screen_setting_keys)
		{
			char section[40];

			settings_all_section_name(launcher.setting_section, section, sizeof(section));
			ui_style_text(UI_TEXT_HEADING, x + 1.0f, y + 1.0f, UI_ALIGN_LEFT, section);
			y += 18.0f;
		}
	}
	else
	{
		ui_style_text(UI_TEXT_HEADING, x + 1.0f, y + 1.0f, UI_ALIGN_LEFT, heading);
		y += 22.0f;
	}
	if (launcher.screen == _screen_family)
	{
		char folder[PATH_SIZE], shown[PATH_SIZE];
		int path_lines;

		root_path(launcher.families[launcher.family].folder, folder, sizeof(folder));
		shown_path(folder, shown, sizeof(shown));
		path_lines = ui_overlay_text_width(UI_FONT_MENU, 8.5f, shown) > inner - 16.0f ? 2 : 1;
		ui_overlay_rect(x, y, inner, 8.0f + 13.0f * (float)path_lines, 6.0f, COLOR_PATH_FIELD);
		ui_overlay_outline(x, y, inner, 8.0f + 13.0f * (float)path_lines, 6.0f, 0.75f, COLOR_EDGE);
		text_wrapped(UI_FONT_MENU, 8.5f, x + 8.0f, y + 4.5f, inner - 16.0f, 13.0f, 2, COLOR_WHITE, shown);
		y += 14.0f + 13.0f * (float)path_lines;
	}
#ifdef HALO_HALO2
	if (launcher.screen == _screen_vita_wizard)
	{
		/* (the guide's question, a paragraph at a time, and its bar with the line under it) */
		const struct vw_view *view = vita_wizard_page_view();
		const char *paragraph = view->text;

		while (*paragraph)
		{
			size_t length = strcspn(paragraph, "\n");

			if (length)
			{
				snprintf(text, sizeof(text), "%.*s", (int)length, paragraph);
				y += 13.5f * (float)text_wrapped(UI_FONT_MENU, 11.0f, x + 2.0f, y, inner - 4.0f, 13.5f, 6, COLOR_WHITE, text);
			}
			else
				y += 6.0f;
			paragraph += length + (paragraph[length] == '\n');
		}
		y += 6.0f;
		if (view->progress >= 0)
		{
			float filled = (inner - 2.0f) * (float)(view->progress > 1000 ? 1000 : view->progress) / 1000.0f;

			ui_overlay_rect(x, y, inner, 10.0f, 5.0f, COLOR_PATH_FIELD);
			if (filled > 6.0f)
				ui_overlay_rect(x + 1.0f, y + 1.0f, filled, 8.0f, 4.0f, COLOR_GREEN);
			ui_overlay_outline(x, y, inner, 10.0f, 5.0f, 0.75f, COLOR_EDGE);
			y += 15.0f;
			text_fit(UI_FONT_MENU, 11.0f, x + 2.0f, y, UI_ALIGN_LEFT, COLOR_GREEN, 0, inner - 4.0f, view->progress_text);
			y += 19.0f;
		}
	}
#endif
	rows_top = y;
	/* (room for the line under the rows, and Logs' version line) */
	bottom = y1 - 12.0f - 22.0f - (launcher.screen == _screen_logs ? 18.0f : 0.0f) -
		(launcher.screen == _screen_welcome ? 16.0f : 0.0f);
	/* the rows that fit, from the first shown; the selected one in them */
	if (launcher.selected < launcher.scroll)
		launcher.scroll = launcher.selected;
	for (;;)
	{
		float end = rows_top;

		for (index = launcher.scroll; index < launcher.row_count; index++)
		{
			end += row_height(&launcher.rows[index]) + 5.0f +
				(launcher.rows[index].gap && index > launcher.scroll ? 7.0f : 0.0f);
			if (end > bottom + 5.0f)
				break;
		}
		if (launcher.selected < index || launcher.scroll >= launcher.selected)
			break;
		launcher.scroll++;
	}
	first = launcher.scroll;
	last = index;
	for (index = first; index < last; index++)
	{
		if (launcher.rows[index].gap && index > first)
			y += 7.0f;
		y += draw_row(&launcher.rows[index], index, x, y, inner, index == launcher.selected, lit) + 5.0f;
	}
	/* (more above or below: a small arrow) */
	if (first > 0)
		draw_arrow_vertical(x1 - 20.0f, rows_top - 8.0f, 1, COLOR_GREY);
	if (last < launcher.row_count)
		draw_arrow_vertical(x1 - 20.0f, y - 1.0f, 0, COLOR_GREY);
	y += 4.0f;
	if (launcher.screen == _screen_logs)
	{
		float kx = x + 2.0f;

		snprintf(text, sizeof(text), "%s", build_identity_version());
		kx += ui_overlay_text(UI_FONT_MENU, 11.5f, kx, y, UI_ALIGN_LEFT, COLOR_NAV, "Version: ");
		kx += ui_overlay_text(UI_FONT_MENU, 11.5f, kx, y, UI_ALIGN_LEFT, COLOR_WHITE, text) + 9.0f;
		snprintf(text, sizeof(text), "%s %s", build_identity_platform(), sizeof(void *) == 8 ? "64-bit" : "32-bit");
		kx += ui_overlay_text(UI_FONT_MENU, 11.5f, kx, y, UI_ALIGN_LEFT, COLOR_NAV, "Build: ");
		kx += ui_overlay_text(UI_FONT_MENU, 11.5f, kx, y, UI_ALIGN_LEFT, COLOR_WHITE, text) + 9.0f;
		snprintf(text, sizeof(text), "%d", delta_legacy_announce());
		kx += ui_overlay_text(UI_FONT_MENU, 11.5f, kx, y, UI_ALIGN_LEFT, COLOR_NAV, "Network: ");
		ui_overlay_text(UI_FONT_MENU, 11.5f, kx, y, UI_ALIGN_LEFT, COLOR_WHITE, text);
		y += 18.0f;
	}
	/* the last action's result, else the selected row's line (a value: a
	path, what is missing), else what the screen's state is */
	if (launcher.status[0])
	{
		lines = text_wrapped(UI_FONT_MENU, 12.0f, x + 2.0f, y, inner, 14.5f, 3, launcher.status_color, launcher.status);
		y += 14.5f * (float)lines;
	}
	else
	{
		unsigned int color = COLOR_WHITE;

		if (launcher.row_count && launcher.rows[launcher.selected].help[0] && lit)
			line = launcher.rows[launcher.selected].help;
		else if (launcher.screen == _screen_map_list && !launcher.row_count)
			line = "No maps here yet.";
		else if (!launcher.in_panel && launcher.screen == _screen_play && !mode_maps_ready(launcher.mode))
		{
			line = mode_maps_wanted(launcher.mode);
			color = COLOR_AMBER;
		}
		if (line[0])
		{
			lines = text_wrapped(UI_FONT_MENU, 12.0f, x + 2.0f, y, inner, 14.5f, 3, color, line);
			y += 14.5f * (float)lines;
		}
	}
	if (launcher.screen == _screen_welcome)
	{
		char shown[PATH_SIZE];

		shown_path(launcher.root, shown, sizeof(shown));
		text_wrapped(UI_FONT_MENU, 8.5f, x + 2.0f, y1 - 12.0f - 26.0f, inner, 13.0f, 2, COLOR_GREY, shown);
	}
}

/* whether PLAY is the shelf (launcher.game_list) */
static int shelf_shown(void)
{
	return !SDL_strcasecmp(config_string("launcher.game_list"), "shelf");
}

/* the shelf's order of the modes, and how many are installed */
static int shelf_modes(int *order)
{
	int installed[MAXIMUM_MODES], index;

	for (index = 0; index < launcher.mode_count; index++)
		installed[index] = launcher.modes[index].installed;
	return shelf_order(installed, launcher.mode_count, order);
}

/* the title played last from the shelf (its id, in the save folder's
launcher_last_played.txt), read once a run; "" for none */
static const char *shelf_last_played(void)
{
	static int read;
	static char id[16];

	if (!read)
	{
		char path[PATH_SIZE];
		FILE *file;

		read = 1;
		snprintf(path, sizeof(path), "%s/launcher_last_played.txt", platform_save_root());
		file = fopen(path, "rb");
		if (file)
		{
			if (fgets(id, sizeof(id), file))
				id[strcspn(id, "\r\n")] = '\0';
			fclose(file);
		}
	}
	return id;
}

static void shelf_played(int mode)
{
	char path[PATH_SIZE];
	FILE *file;

	if (mode < 0 || mode >= launcher.mode_count)
		return;
	shelf_last_played();
	snprintf(path, sizeof(path), "%s/launcher_last_played.txt", platform_save_root());
	file = fopen(path, "wb");
	if (file)
	{
		fprintf(file, "%s\n", launcher.modes[mode].id);
		fclose(file);
	}
}

/* a title's colors for its banner without a picture: top and bottom */
static void shelf_colors(const char *id, unsigned int *top, unsigned int *bottom)
{
	static const struct
	{
		const char *id;
		unsigned int top, bottom;
	} known[] =
	{
		{ "vanilla", 0x4FB3C9FF, 0x0D2E3AFF },
		{ "halo2", 0xF0A24AFF, 0x2A1208FF },
		{ "halo3", 0xF3CF72FF, 0x0C1A35FF },
		{ "spv3", 0xD85A6AFF, 0x1A0614FF },
		{ "cex", 0x7CC25AFF, 0x0C2209FF },
		{ "stubbs", 0xB7D36AFF, 0x1A0F24FF },
		{ "s", 0xB98AE0FF, 0x150A26FF },
	};
	unsigned int hash = 2166136261u;
	size_t index;
	float hue, red, green, blue;

	for (index = 0; index < sizeof(known) / sizeof(*known); index++)
	{
		if (!SDL_strcasecmp(known[index].id, id))
		{
			*top = known[index].top;
			*bottom = known[index].bottom;
			return;
		}
	}
	/* (any other: a hue of its own, from its id) */
	for (; *id; id++)
		hash = (hash ^ (unsigned char)tolower((unsigned char)*id)) * 16777619u;
	hue = (float)(hash % 360u) / 60.0f;
	red = fabsf(fmodf(hue, 6.0f) - 3.0f) - 1.0f;
	green = 2.0f - fabsf(fmodf(hue, 6.0f) - 2.0f);
	blue = 2.0f - fabsf(fmodf(hue, 6.0f) - 4.0f);
	red = red < 0.0f ? 0.0f : red > 1.0f ? 1.0f : red;
	green = green < 0.0f ? 0.0f : green > 1.0f ? 1.0f : green;
	blue = blue < 0.0f ? 0.0f : blue > 1.0f ? 1.0f : blue;
	*top = (unsigned int)(60.0f + red * 170.0f) << 24 | (unsigned int)(60.0f + green * 170.0f) << 16 |
		(unsigned int)(60.0f + blue * 170.0f) << 8 | 0xFF;
	*bottom = (unsigned int)(8.0f + red * 30.0f) << 24 | (unsigned int)(8.0f + green * 30.0f) << 16 |
		(unsigned int)(8.0f + blue * 30.0f) << 8 | 0xFF;
}

/* a color made dim and grey (a title not installed) */
static unsigned int shelf_dim(unsigned int color)
{
	unsigned int red = color >> 24, green = color >> 16 & 0xFF, blue = color >> 8 & 0xFF;
	unsigned int grey = (red * 3 + green * 6 + blue) / 10;

	red = (red + grey * 3) / 4 * 3 / 5;
	green = (green + grey * 3) / 4 * 3 / 5;
	blue = (blue + grey * 3) / 4 * 3 / 5;
	return red << 24 | green << 16 | blue << 8 | (color & 0xFF);
}

/* a title's ways to play, in a line */
static const char *shelf_ways(int mode_index)
{
	static char text[96];
	const struct mode *mode = &launcher.modes[mode_index];
	const struct xbox_mod_pack *pack;

	if (!strcmp(mode->id, "vanilla"))
		return "Campaign \xC2\xB7 Co-op \xC2\xB7 Multiplayer \xC2\xB7 Online";
	if (!strcmp(mode->id, "spv3"))
		return "Campaign \xC2\xB7 Firefight";
	if (!strcmp(mode->id, "stubbs"))
		return "Campaign";
	if (!strcmp(mode->id, "s"))
		return "Multiplayer \xC2\xB7 Campaign (early)";
#ifdef HALO_HALO2
	if (halo2_files_pick(mode->id, NULL) == 2)
		return "Multiplayer \xC2\xB7 Online";
	if (halo2_files_pick(mode->id, NULL) == 3)
		return "Multiplayer \xC2\xB7 Campaign (early) \xC2\xB7 Online";
#endif
	pack = known_pack(mode->id);
	if (pack && pack->team && pack->team[0])
	{
		snprintf(text, sizeof(text), "Xbox map pack by %s", pack->team);
		return text;
	}
	return "Map pack with its own menus";
}

/* whether a title plays from MCC's own files in a Steam library (not a
copy in the game data folder): Steam's library art for MCC may stand for it */
static int shelf_from_mcc(int mode_index)
{
#ifdef HALO_HALO2
	const struct mode *mode = &launcher.modes[mode_index];

	if (!mode->installed)
		return 0;
	{
		/* (a pick's own set's files, outside the data folder: MCC's install) */
		const struct launcher_title *title = launcher_title_find(mode->id);
		char found[PATH_SIZE];

		if (title && halo2_files_set_folder(title->delta_title, title->set, found, sizeof(found)))
			return !halo2_files_set_local(title->delta_title, title->set);
	}
#else
	(void)mode_index;
#endif
	return 0;
}

/* a title's picture of a kind (shelf_art_find's), read in place once and
kept in memory, made smaller (the overlay's art shares one texture: the
wide one at most 720 pixels across, a banner's 480); NULL for none. Read
again after shelf_art_again */
#define SHELF_ART_KEY 0x5348454C

#ifdef HALO_GAME_BROWSER
static struct
{
	char id[16];
	int tried;
	unsigned char *pixels;
	int width, height;
	/* its mean color, under its corners */
	unsigned int mean;
} shelf_pictures[MAXIMUM_MODES][NUMBER_OF_SHELF_ARTS];
#endif

/* the pictures looked for again (the banners folder was opened: the
player may have put some there) */
static void shelf_art_again(void)
{
#ifdef HALO_GAME_BROWSER
	int mode, kind;

	for (mode = 0; mode < MAXIMUM_MODES; mode++)
	{
		for (kind = 0; kind < NUMBER_OF_SHELF_ARTS; kind++)
		{
			free(shelf_pictures[mode][kind].pixels);
			memset(&shelf_pictures[mode][kind], 0, sizeof(shelf_pictures[mode][kind]));
		}
	}
	ui_overlay_art_forget();
#endif
}

#ifdef HALO_GAME_BROWSER
/* pixels made at most kept_width wide, each pixel the mean of those it
covers; NULL if there is no memory */
static unsigned char *shelf_smaller(const unsigned char *pixels, int width, int height, int kept_width,
	int *kept_height)
{
	unsigned char *kept;
	int x, y;

	*kept_height = (int)((long)height * kept_width / width);
	if (*kept_height < 1)
		*kept_height = 1;
	kept = malloc((size_t)kept_width * (size_t)*kept_height * 4);
	if (!kept)
		return NULL;
	for (y = 0; y < *kept_height; y++)
	{
		int y0 = (int)((long)y * height / *kept_height), y1 = (int)((long)(y + 1) * height / *kept_height);

		if (y1 <= y0)
			y1 = y0 + 1;
		for (x = 0; x < kept_width; x++)
		{
			int x0 = (int)((long)x * width / kept_width), x1 = (int)((long)(x + 1) * width / kept_width);
			unsigned long sums[4] = { 0, 0, 0, 0 }, count = 0;
			int from_x, from_y, channel;

			if (x1 <= x0)
				x1 = x0 + 1;
			for (from_y = y0; from_y < y1; from_y++)
			{
				const unsigned char *row = pixels + ((size_t)from_y * (size_t)width + (size_t)x0) * 4;

				for (from_x = x0; from_x < x1; from_x++, row += 4, count++)
				{
					for (channel = 0; channel < 4; channel++)
						sums[channel] += row[channel];
				}
			}
			for (channel = 0; channel < 4; channel++)
				kept[((size_t)y * (size_t)kept_width + (size_t)x) * 4 + channel] = (unsigned char)(sums[channel] / count);
		}
	}
	return kept;
}
#endif

static const unsigned char *shelf_picture(int mode_index, int kind, int *width, int *height, unsigned int *mean)
{
#ifdef HALO_GAME_BROWSER
	struct mode *mode = &launcher.modes[mode_index];

	if (strcmp(shelf_pictures[mode_index][kind].id, mode->id))
	{
		free(shelf_pictures[mode_index][kind].pixels);
		memset(&shelf_pictures[mode_index][kind], 0, sizeof(shelf_pictures[mode_index][kind]));
		snprintf(shelf_pictures[mode_index][kind].id, sizeof(shelf_pictures[mode_index][kind].id), "%s", mode->id);
		/* (its key's art is another picture now) */
		ui_overlay_art_forget();
	}
	if (!shelf_pictures[mode_index][kind].tried)
	{
		static char (*steam)[SHELF_STEAM_PATH];
		static int steam_count = -1;
		char path[PATH_SIZE + 600];
		unsigned char *data = NULL, *pixels;
		long size = 0;
		int decoded_width = 0, decoded_height = 0, found, from_mcc = shelf_from_mcc(mode_index);
		FILE *file = NULL;

		shelf_pictures[mode_index][kind].tried = 1;
		/* (Steam's folders, looked for once a run, and only for a title played from MCC's files) */
		if (from_mcc && steam_count < 0)
		{
			steam_count = 0;
#ifdef HALO_HALO2
			steam = malloc(sizeof(*steam) * 2 * STEAM_WORKSHOP_MAXIMUM_LIBRARIES);
			if (steam)
				steam_count = steam_workshop_libraries(steam, 2 * STEAM_WORKSHOP_MAXIMUM_LIBRARIES);
#endif
		}
		found = shelf_art_find(kind, launcher.root, mode_game_id(mode->id), from_mcc, (const char (*)[SHELF_STEAM_PATH])steam,
			steam_count > 0 ? steam_count : 0, path, sizeof(path));
		if (found)
			file = fopen(path, "rb");
		if (file && !fseek(file, 0, SEEK_END) && (size = ftell(file)) > 0 && size <= 32L * 1024 * 1024 &&
			!fseek(file, 0, SEEK_SET) && (data = malloc((size_t)size)) != NULL &&
			fread(data, 1, (size_t)size, file) == (size_t)size)
		{
			pixels = posix_ui_image_decode_up_to(data, (int)size, 4096, &decoded_width, &decoded_height);
			if (pixels)
			{
				int kept_height = 0, kept_width = kind == SHELF_ART_HERO ? 720 : 480;
				unsigned char *kept;

				if (decoded_width < kept_width)
					kept_width = decoded_width;
				kept = shelf_smaller(pixels, decoded_width, decoded_height, kept_width, &kept_height);
				if (kept)
				{
					shelf_pictures[mode_index][kind].pixels = kept;
					shelf_pictures[mode_index][kind].width = kept_width;
					shelf_pictures[mode_index][kind].height = kept_height;
					{
						unsigned long sums[3] = { 0, 0, 0 }, count = (unsigned long)kept_width * (unsigned long)kept_height, at;

						for (at = 0; at < count; at++)
						{
							sums[0] += kept[at * 4];
							sums[1] += kept[at * 4 + 1];
							sums[2] += kept[at * 4 + 2];
						}
						shelf_pictures[mode_index][kind].mean = (unsigned int)(sums[0] / count) << 24 |
							(unsigned int)(sums[1] / count) << 16 | (unsigned int)(sums[2] / count) << 8 | 0xFF;
					}
					platform_log("launcher: %s picture for %s: %s, %dx%d", kind == SHELF_ART_HERO ? "wide" : "banner",
						mode->id, found == 1 ? "the player's" : "Steam's library art", decoded_width, decoded_height);
				}
				posix_ui_image_free(pixels);
			}
			else
				platform_log("launcher: a picture for %s isn't one this build reads (PNG or JPEG, at most 4096 "
					"pixels either way)", mode->id);
		}
		free(data);
		if (file)
			fclose(file);
	}
	*width = shelf_pictures[mode_index][kind].width;
	*height = shelf_pictures[mode_index][kind].height;
	*mean = shelf_pictures[mode_index][kind].mean;
	return shelf_pictures[mode_index][kind].pixels;
#else
	(void)mode_index;
	(void)kind;
	*width = *height = 0;
	*mean = 0;
	return NULL;
#endif
}

/* a title's banner art in a box: its picture (filling the box, its middle
kept), else its colors, with its tag's big faint letters at the right */
static void shelf_art(int mode_index, int kind, float x, float y, float width, float height, float radius,
	float tag_size, int dim)
{
	const struct mode *mode = &launcher.modes[mode_index];
	const unsigned char *pixels;
	int picture_width, picture_height;
	unsigned int top, bottom, mean;

	shelf_colors(mode->id, &top, &bottom);
	if (dim)
	{
		top = shelf_dim(top);
		bottom = shelf_dim(bottom);
	}
	pixels = shelf_picture(mode_index, kind, &picture_width, &picture_height, &mean);
	if (pixels)
	{
		/* (cut to the box's shape) */
		float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
		float box = width / height, picture = (float)picture_width / (float)picture_height;

		if (picture > box)
		{
			u0 = (1.0f - box / picture) * 0.5f;
			u1 = 1.0f - u0;
		}
		else
		{
			v0 = (1.0f - picture / box) * 0.5f;
			v1 = 1.0f - v0;
		}
		ui_overlay_rect(x, y, width, height, radius, dim ? shelf_dim(mean) : mean);
		{
			/* (in three columns, so its corners stay round: the middle one
			whole, the sides short of the corners, which the rounded box
			under it fills) */
			int key = SHELF_ART_KEY + mode_index * NUMBER_OF_SHELF_ARTS + kind;
			unsigned int tint = dim ? 0x8C8C8CFF : 0xFFFFFFFF;
			float side = radius * 0.7f, du = (u1 - u0) * side / width, dv = (v1 - v0) * side / height;

			if (ui_overlay_art_part(key, pixels, picture_width, picture_height, u0 + du, v0, u1 - du, v1, x + side, y,
				width - side * 2.0f, height, tint))
			{
				ui_overlay_art_part(key, pixels, picture_width, picture_height, u0, v0 + dv, u0 + du, v1 - dv, x,
					y + side, side, height - side * 2.0f, tint);
				ui_overlay_art_part(key, pixels, picture_width, picture_height, u1 - du, v0 + dv, u1, v1 - dv,
					x + width - side, y + side, side, height - side * 2.0f, tint);
				return;
			}
		}
	}
	ui_overlay_gradient(x, y, width, height, radius, top, bottom);
	text_fit(UI_FONT_MENU, tag_size, x + width - tag_size * 0.18f, y + tag_size * 0.02f, UI_ALIGN_RIGHT,
		dim ? 0xFFFFFF1C : 0xFFFFFF24, 0, width * 0.8f, mode->tag);
}

/* a name wrapped at its spaces to width at size: where its first maximum
lines start and how long each is; how many lines it takes */
static int shelf_wrap(float size, float width, const char *name, int maximum, size_t *starts, size_t *lengths)
{
	size_t at = 0;
	int count = 0;
	char line[96];

	for (;;)
	{
		size_t taken = 0, end;

		while (name[at] == ' ')
			at++;
		if (!name[at])
			break;
		for (;;)
		{
			end = taken;
			while (name[at + end] == ' ')
				end++;
			while (name[at + end] && name[at + end] != ' ')
				end++;
			if (end == taken)
				break;
			snprintf(line, sizeof(line), "%.*s", (int)end, name + at);
			if (taken && ui_overlay_text_width(UI_FONT_MENU, size, line) > width)
				break;
			taken = end;
		}
		if (count < maximum)
		{
			starts[count] = at;
			lengths[count] = taken;
		}
		count++;
		at += taken;
	}
	return count;
}

/* a title's name in up to lines lines of width at size, wrapped at its
words (made smaller, to 70%, so it fits); the height it takes (draw 0:
only that) */
static float shelf_name(int draw, float size, float x, float y, float width, int lines, unsigned int color,
	unsigned int glow, const char *name)
{
	size_t starts[4], lengths[4];
	float fitted = size;
	char line[96];
	int count, index, fits;

	if (lines > 4)
		lines = 4;
	for (;;)
	{
		count = shelf_wrap(fitted, width, name, lines, starts, lengths);
		fits = count <= lines;
		for (index = 0; fits && index < count; index++)
		{
			snprintf(line, sizeof(line), "%.*s", (int)lengths[index], name + starts[index]);
			fits = ui_overlay_text_width(UI_FONT_MENU, fitted, line) <= width;
		}
		if (fits || fitted <= size * 0.71f)
			break;
		fitted -= size * 0.05f;
	}
	if (count > lines)
		count = lines;
	for (index = 0; draw && index < count; index++)
	{
		/* (the last line: the rest, cut if it must be) */
		snprintf(line, sizeof(line), "%.*s", index == count - 1 ? (int)strlen(name + starts[index]) :
			(int)lengths[index], name + starts[index]);
		text_fit(UI_FONT_MENU, fitted, x, y + (float)index * fitted * 1.08f, UI_ALIGN_LEFT, color, glow, width, line);
	}
	return (float)count * fitted * 1.08f;
}

/* what the banner says over a title's name, and its color */
static const char *shelf_kicker(int mode_index, unsigned int *color)
{
	static char text[48];
	const struct mode *mode = &launcher.modes[mode_index];

	if (!mode->installed)
	{
		*color = COLOR_GREY;
		return "NOT INSTALLED";
	}
	if (!mode_maps_ready(mode_index))
	{
		*color = COLOR_AMBER;
		snprintf(text, sizeof(text), "%s", !strcmp(mode->id, "s") ? "SHADOWRUN MAPS NEEDED" :
			halo2_files_pick(mode->id, NULL) == 2 ? "HALO CE MAPS NEEDED" : "XBOX MAPS NEEDED");
		return text;
	}
	*color = with_alpha(COLOR_WHITE, 0xD0);
	return !SDL_strcasecmp(shelf_last_played(), mode->id) ? "LAST PLAYED" : "READY";
}

/* Play's rows as the shelf has them: a row for each mode, in the shelf's
order; the first time, the one picked is the title played last (else the
mode PLAY starts), and after that the mode PLAY starts */
static void shelf_rows(void)
{
	static int first = 1;
	int order[MAXIMUM_MODES], place;

	shelf_modes(order);
	for (place = 0; place < launcher.mode_count; place++)
	{
		const struct mode *mode = &launcher.modes[order[place]];
		struct row *row = row_add(_action_play_mode, mode->name);

		row->argument = order[place];
		snprintf(row->tag, sizeof(row->tag), "%s", mode->tag);
		row->dim = !mode->installed;
		if (mode->installed && !mode_maps_ready(order[place]))
			snprintf(row->help, sizeof(row->help), "%s", mode_maps_wanted(order[place]));
#ifdef HALO_HALO2
		else if (!mode->installed)
			title_none_help(mode->id, row->help, sizeof(row->help));
#endif
	}
	if (!launcher.shelf_placed && launcher.row_count)
	{
		int wanted = launcher.mode;

		if (first)
		{
			int last = mode_find(shelf_last_played());

			if (last >= 0 && launcher.modes[last].installed)
				wanted = launcher.mode = last;
			first = 0;
		}
		for (place = 0; place < launcher.row_count; place++)
		{
			if (launcher.rows[place].argument == wanted)
				launcher.selected = place;
		}
		launcher.shelf_placed = 1;
	}
	if (launcher.selected >= launcher.row_count)
		launcher.selected = launcher.row_count ? launcher.row_count - 1 : 0;
}

/* the strip under a banner's picture its name is on */
#define SHELF_NAME_STRIP 16.0f

/* the shelf, in Play's panel's place: the banner of the title picked, then
INSTALLED's banners and NOT INSTALLED's, scrolled to the one picked, then
the last action's result */
static void draw_shelf(float x0, float y0, float x1, float y1)
{
	float width = x1 - x0;
	float hero_height = 130.0f, pad = 14.0f, gap = 8.0f, radius = 7.0f;
	float banner_width = (width - gap * (float)(SHELF_COLUMNS - 1)) / (float)SHELF_COLUMNS;
	float banner_height = 52.0f, heading_height = 15.0f;
	float text_width = width * 0.64f - pad * 2.0f;
	float y, bottom = y1, button_y, button_width, name_height, ways_y;
	int lines[SHELF_MAXIMUM_LINES], line_count, first, index;
	float heights[SHELF_MAXIMUM_LINES], room;
	int order[MAXIMUM_MODES], ready, lit = launcher.in_panel;
	int picked = launcher.row_count ? launcher.rows[launcher.selected].argument : -1;
	unsigned int kicker_color;
	const char *kicker, *action, *ways;
	unsigned int ways_color = with_alpha(COLOR_WHITE, 0xD8);

	ready = shelf_modes(order);
	(void)order;
	if (picked < 0)
		return;
	/* ---- the banner */
	shelf_art(picked, SHELF_ART_HERO, x0, y0, width, hero_height, radius + 3.0f, 80.0f,
		!launcher.modes[picked].installed);
	/* (dark under its words) */
	ui_overlay_gradient(x0, y0, width, hero_height, radius + 3.0f, 0x02061060, 0x020610E8);
	if (lit)
		ui_overlay_outline(x0 - 3.0f, y0 - 3.0f, width + 6.0f, hero_height + 6.0f, radius + 6.0f, 3.0f,
			COLOR_SELECTED_GLOW);
	ui_overlay_outline(x0, y0, width, hero_height, radius + 3.0f, 1.5f, lit ? 0x9AD0FFFF : with_alpha(COLOR_NAV, 0xB0));
	kicker = shelf_kicker(picked, &kicker_color);
	action = launcher.modes[picked].installed ? "PLAY" : "INSTALL FROM MAPS";
	ways = shelf_ways(picked);
	if (launcher.modes[picked].installed && !mode_maps_ready(picked))
	{
		ways = mode_maps_wanted(picked);
		ways_color = COLOR_AMBER;
	}
	button_width = ui_overlay_text_width(UI_FONT_MENU, 13.0f, action) + 40.0f;
	if (button_width < 96.0f)
		button_width = 96.0f;
	button_y = y0 + hero_height - pad - 24.0f;
	ui_style_row(x0 + pad, button_y, button_width, 24.0f, lit);
	text_fit(UI_FONT_MENU, 13.0f, x0 + pad + button_width * 0.5f, button_y + 5.5f, UI_ALIGN_CENTER, COLOR_WHITE,
		lit ? COLOR_ROW_GLOW : 0, button_width - 12.0f, action);
	target_add(x0 + pad, button_y, x0 + pad + button_width, button_y + 24.0f, _target_shelf_play, 0);
	ways_y = button_y - 8.0f - 10.0f;
	text_fit(UI_FONT_MENU, 9.5f, x0 + pad, ways_y, UI_ALIGN_LEFT, ways_color, 0, width - pad * 2.0f, ways);
	name_height = shelf_name(0, 19.0f, 0, 0, text_width, 2, 0, 0, launcher.modes[picked].name);
	shelf_name(1, 19.0f, x0 + pad, ways_y - 5.0f - name_height, text_width, 2, COLOR_WHITE, 0,
		launcher.modes[picked].name);
	text_fit(UI_FONT_MENU, 9.0f, x0 + pad, ways_y - 5.0f - name_height - 13.0f, UI_ALIGN_LEFT, kicker_color, 0,
		text_width, kicker);
	/* ---- the shelves */
	y = y0 + hero_height + 11.0f;
	if (launcher.status[0])
	{
		float status_height = 14.5f * (float)(ui_overlay_text_width(UI_FONT_MENU, 11.5f, launcher.status) > width ?
			2 : 1);

		bottom -= status_height + 3.0f;
		text_wrapped(UI_FONT_MENU, 11.5f, x0 + 2.0f, bottom + 4.0f, width - 4.0f, 14.5f, 2, launcher.status_color,
			launcher.status);
	}
	line_count = shelf_lines(launcher.row_count, ready, lines);
	for (index = 0; index < line_count; index++)
		heights[index] = lines[index] < 0 ? heading_height : banner_height + gap;
	room = bottom - y + gap;
	first = launcher.shelf_scroll = shelf_scroll(lines, heights, line_count, ready, launcher.selected,
		launcher.shelf_scroll, room);
	if (first > 0)
		draw_arrow_vertical(x1 - 4.0f, y - 6.0f, 1, COLOR_GREY);
	for (index = first; index < line_count; index++)
	{
		int column;

		/* (a heading only with its first line under it) */
		if (y + heights[index] - (lines[index] < 0 ? 0.0f : gap) > bottom + 0.5f ||
			(lines[index] < 0 && index + 1 < line_count && y + heights[index] + banner_height > bottom + 0.5f))
		{
			draw_arrow_vertical(x1 - 4.0f, bottom + 1.0f, 0, COLOR_GREY);
			break;
		}
		if (lines[index] < 0)
		{
			ui_style_text(UI_TEXT_HEADING, x0 + 1.0f, y, UI_ALIGN_LEFT, lines[index] == -1 ? "INSTALLED" :
				"NOT INSTALLED");
			y += heights[index];
			continue;
		}
		for (column = 0; column < SHELF_COLUMNS; column++)
		{
			int place = lines[index] + column;
			const struct row *row;
			const struct mode *mode;
			float bx = x0 + (banner_width + gap) * (float)column, name_y;
			int selected = place == launcher.selected, picture_width, picture_height;
			unsigned int mean;

			if (place >= launcher.row_count || (place < ready) != (lines[index] < ready))
				break;
			row = &launcher.rows[place];
			mode = &launcher.modes[row->argument];
			if (shelf_picture(row->argument, SHELF_ART_BANNER, &picture_width, &picture_height, &mean))
			{
				/* (a picture carries its own logo, and the name never goes
				over it: the picture above, the name on a strip under it) */
				ui_overlay_rect(bx, y, banner_width, banner_height, radius, 0x050B18FF);
				shelf_art(row->argument, SHELF_ART_BANNER, bx, y, banner_width, banner_height - SHELF_NAME_STRIP,
					radius, 0.0f, !mode->installed);
				name_y = y + banner_height - SHELF_NAME_STRIP * 0.5f -
					shelf_name(0, 10.0f, 0, 0, banner_width - 14.0f, 1, 0, 0, mode->name) * 0.5f + 0.5f;
				shelf_name(1, 10.0f, bx + 7.0f, name_y, banner_width - 14.0f, 1,
					mode->installed ? COLOR_WHITE : COLOR_GREY, 0, mode->name);
			}
			else
			{
				shelf_art(row->argument, SHELF_ART_BANNER, bx, y, banner_width, banner_height, radius,
					banner_height * 0.42f, !mode->installed);
				ui_overlay_gradient(bx, y + banner_height * 0.3f, banner_width, banner_height * 0.7f, radius,
					0x02061000, 0x020610E6);
				name_y = y + banner_height - 6.0f - shelf_name(0, 10.5f, 0, 0, banner_width - 14.0f, 2, 0, 0,
					mode->name);
				shelf_name(1, 10.5f, bx + 7.0f, name_y, banner_width - 14.0f, 2,
					mode->installed ? COLOR_WHITE : COLOR_GREY, 0, mode->name);
			}
			if (selected && lit)
			{
				ui_overlay_outline(bx - 3.0f, y - 3.0f, banner_width + 6.0f, banner_height + 6.0f, radius + 3.0f, 3.0f,
					COLOR_SELECTED_GLOW);
				ui_overlay_outline(bx - 1.0f, y - 1.0f, banner_width + 2.0f, banner_height + 2.0f, radius + 1.0f, 1.8f,
					0x9AD0FFFF);
			}
			else if (selected)
				ui_overlay_outline(bx - 1.0f, y - 1.0f, banner_width + 2.0f, banner_height + 2.0f, radius + 1.0f, 1.4f,
					with_alpha(COLOR_NAV, 0xC0));
			else
				ui_overlay_outline(bx, y, banner_width, banner_height, radius, 0.9f, COLOR_SEPARATOR);
			target_add(bx, y, bx + banner_width, y + banner_height, _target_shelf_title, place);
		}
		y += heights[index];
	}
}

/* the prompt bar's prompts (ui_style_prompts), from the right: each a
button's glyph, then =WORD; smaller when the screen is too narrow for them */
static struct ui_style_prompt prompts[6];
static int prompt_targets[6];
static char prompt_words[6][32];
static int prompt_count;

static void prompt_add(int button, const char *word, int enabled, int target)
{
	if (!enabled || prompt_count >= (int)(sizeof(prompts) / sizeof(*prompts)))
		return;
	snprintf(prompt_words[prompt_count], sizeof(prompt_words[prompt_count]), "=%s", word);
	prompts[prompt_count].button = button;
	prompts[prompt_count].key = NULL;
	prompts[prompt_count].word = prompt_words[prompt_count];
	prompt_targets[prompt_count] = target;
	prompt_count++;
}

static void prompts_draw(void)
{
	float right = launcher.right - layout_width() * 0.078f;
	float room = right - (launcher.left + layout_width() * 0.05f);
	float size = 20.0f, total = 0.0f, starts[6], ends[6];
	struct ui_style_prompt ordered[6];
	int index;

	/* (gathered first-to-the-right: drawn left to right) */
	for (index = 0; index < prompt_count; index++)
		ordered[index] = prompts[prompt_count - 1 - index];
	for (index = 0; index < prompt_count; index++)
	{
		total += ui_overlay_button_width(ordered[index].button, size) + 4.0f +
			ui_overlay_text_width(UI_FONT_MENU, size * 0.72f, ordered[index].word) + (index ? size : 0.0f);
	}
	if (total > room && total > 0.0f)
		size *= room / total;
	draw_rule(419.0f);
	ui_style_prompts(right, 441.0f - size * 0.5f, size, ordered, prompt_count, starts, ends);
	for (index = 0; index < prompt_count; index++)
	{
		target_add(starts[index] - 4.0f, 441.0f - size * 0.5f - 6.0f, ends[index] + 4.0f, 441.0f + size * 0.5f + 6.0f,
			_target_button, prompt_targets[prompt_count - 1 - index]);
	}
	prompt_count = 0;
}

static void draw_prompts(void)
{
	const struct row *row = launcher.row_count ? &launcher.rows[launcher.selected] : NULL;

	if (launcher.dialog == _dialog_sent)
	{
		prompt_add(UI_BUTTON_A, "DONE", 1, _button_a);
		prompt_add(UI_BUTTON_Y, "COPY CODE", 1, _button_y);
		return;
	}
	if (launcher.dialog == _dialog_send_ask)
	{
		prompt_add(UI_BUTTON_A, "SEND", 1, _button_a);
		prompt_add(UI_BUTTON_B, "CANCEL", 1, _button_b);
		return;
	}
	if (launcher.dialog == _dialog_mode_question)
	{
		prompt_add(UI_BUTTON_A, "SELECT", 1, _button_a);
		prompt_add(UI_BUTTON_B, "LATER", 1, _button_b);
		return;
	}
	if (launcher.dialog == _dialog_spv3_replace)
	{
		prompt_add(UI_BUTTON_A, "SELECT", 1, _button_a);
		prompt_add(UI_BUTTON_B, "KEEP", 1, _button_b);
		return;
	}
	if (launcher.dialog == _dialog_art)
	{
		prompt_add(UI_BUTTON_A, "SELECT", 1, _button_a);
		prompt_add(UI_BUTTON_B, "BACK", 1, _button_b);
		return;
	}
	if (launcher.dialog == _dialog_message)
	{
		prompt_add(UI_BUTTON_A, "OK", 1, _button_a);
		return;
	}
	if (launcher.dialog == _dialog_picking)
	{
		prompt_add(UI_BUTTON_B, "CANCEL", 1, _button_b);
		return;
	}
	/* (SPV3's install stops part way; the rest run to their end) */
	if (launcher.dialog == _dialog_import && launcher.import_kind == PLATFORM_IMPORT_SPV3)
	{
		prompt_add(UI_BUTTON_B, "CANCEL", 1, _button_b);
		return;
	}
	if (launcher.dialog)
		return;
	switch (launcher.screen)
	{
	case _screen_welcome:
		prompt_add(UI_BUTTON_A, "SELECT", 1, _button_a);
		prompt_add(UI_BUTTON_B, "QUIT", 1, _button_b);
		prompt_add(UI_BUTTON_X, "CHECK AGAIN", 1, _button_x);
		prompt_add(UI_BUTTON_Y, "OPEN FOLDER", 1, _button_y);
		return;
	case _screen_map_list:
		prompt_add(UI_BUTTON_B, "BACK", 1, _button_b);
		return;
	default:
		break;
	}
	if (!launcher.in_panel)
	{
		prompt_add(UI_BUTTON_A, launcher.section == _section_quit ? "QUIT" : "SELECT", 1, _button_a);
		return;
	}
	if (launcher.screen == _screen_about)
	{
		if (about_a_word(&launcher.about))
			prompt_add(UI_BUTTON_A, about_a_word(&launcher.about), 1, _button_a);
		prompt_add(UI_BUTTON_B, "BACK", 1, _button_b);
		return;
	}
	prompt_add(UI_BUTTON_A, launcher.screen == _screen_play && shelf_shown() && row &&
		!launcher.modes[row->argument].installed ? "INSTALL" : launcher.screen == _screen_play ? "PLAY" :
		launcher.screen == _screen_logs && row && row->action == _action_send_logs ? "SEND" :
		row && row->action == _action_open_path ? "OPEN" : row && row->action == _action_steamgriddb_key ? "PASTE" :
		row && row->cycles ? "CHANGE" : "SELECT",
		row && row->action != _action_none, _button_a);
	prompt_add(UI_BUTTON_B, "BACK", 1, _button_b);
	if (launcher.screen == _screen_play && row && row->action == _action_play_mode &&
		launcher.modes[row->argument].installed && launcher.installed_modes > 1)
	{
		prompt_add(UI_BUTTON_X, "MAKE DEFAULT", 1, _button_x);
	}
	if (launcher.screen == _screen_play && shelf_shown())
		prompt_add(UI_BUTTON_Y, shelf_can_fetch(row) ? "GET ART" : "BANNERS FOLDER", 1, _button_y);
#ifdef HALO_GAME_BROWSER
	if (launcher.screen == _screen_settings && row && row->action == _action_steamgriddb_key && shelf_key())
		prompt_add(UI_BUTTON_Y, "FORGET", 1, _button_y);
#endif
	if ((launcher.screen == _screen_settings || launcher.screen == _screen_setting_keys) && row)
	{
		if (row->setting || (row->key[0] && row->action == _action_setting_key))
			prompt_add(UI_BUTTON_Y, "DEFAULT", 1, _button_y);
		else if (row->action == _action_open_path && row->argument == _port_folder_data)
			prompt_add(UI_BUTTON_Y, "CHANGE", 1, _button_y);
	}
	if (launcher.screen == _screen_maps)
	{
		prompt_add(UI_BUTTON_X, "CHECK AGAIN", 1, _button_x);
		if (row && row->action == _action_family)
			prompt_add(UI_BUTTON_Y, "OPEN FOLDER", 1, _button_y);
	}
	else if (launcher.screen == _screen_family)
		prompt_add(UI_BUTTON_X, "SHOW MAPS", 1, _button_x);
}

static void draw_dialog(void)
{
	float width = layout_width();
	float dialog_width = width - 60.0f < 430.0f ? width - 60.0f : 430.0f;
	float x0 = 320.0f - dialog_width * 0.5f;
	float x = x0 + 22.0f, inner = dialog_width - 44.0f, y;
	float y0, height;
	int index;

	if (!launcher.dialog)
		return;
	/* (its height: the title, then what it holds) */
	switch (launcher.dialog)
	{
	case _dialog_import:
		height = 46.0f + 72.0f;
		break;
	case _dialog_sent:
		height = 46.0f + 104.0f;
		break;
	case _dialog_picking:
	case _dialog_sending:
		height = 46.0f + 50.0f;
		break;
	default:
		height = 46.0f + 8.0f + (launcher.dialog_text[0] ? 15.0f * (float)(ui_overlay_text_width(UI_FONT_MENU, 12.0f,
			launcher.dialog_text) / inner + 1.0f) : 0.0f) + 33.0f * (float)launcher.dialog_row_count + 10.0f;
		break;
	}
	y0 = 240.0f - height * 0.5f - 10.0f;
	ui_overlay_layer(2);
	ui_overlay_rect(launcher.left, 0, width, 480.0f, 0, COLOR_SHADE);
	ui_style_panel(x0, y0, dialog_width, height, 1.0f);
	text_fit(UI_FONT_TITLE, 11.5f, x, y0 + 18.0f, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW, inner,
		launcher.dialog_title);
	y = y0 + 46.0f;
	switch (launcher.dialog)
	{
	case _dialog_picking:
		text_wrapped(UI_FONT_MENU, 12.0f, x, y, inner, 15.0f, 3, COLOR_WHITE, launcher.dialog_text);
		break;
	case _dialog_import:
	{
		char line[320];
		float fraction = launcher.import_total ? (float)((double)launcher.import_done /
			(double)launcher.import_total) : 0.0f;

		text_fit(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_LEFT, COLOR_WHITE, 0, inner,
			launcher.import_file[0] ? launcher.import_file : "Reading the file...");
		y += 26.0f;
		ui_overlay_rect(x, y, inner, 12.0f, 6.0f, COLOR_PATH_FIELD);
		ui_overlay_outline(x, y, inner, 12.0f, 6.0f, 0.75f, COLOR_EDGE);
		if (fraction > 0.0f)
			ui_overlay_gradient(x, y, inner * (fraction > 1.0f ? 1.0f : fraction), 12.0f, 6.0f,
				ui_style_color(UI_COLOR_PROGRESS_TOP), ui_style_color(UI_COLOR_PROGRESS_BOTTOM));
		y += 22.0f;
		if (launcher.import_total)
		{
			snprintf(line, sizeof(line), "%llu of %llu MB", launcher.import_done >> 20, launcher.import_total >> 20);
			ui_overlay_text(UI_FONT_MENU, 8.5f, x, y, UI_ALIGN_LEFT, COLOR_GREY, line);
		}
		break;
	}
	case _dialog_sending:
		ui_overlay_text(UI_FONT_MENU, 12.0f, x, y, UI_ALIGN_LEFT, COLOR_WHITE, "Sending\xE2\x80\xA6");
		break;
	case _dialog_sent:
		text_wrapped(UI_FONT_MENU, 12.0f, x, y, inner, 15.0f, 2, COLOR_WHITE, launcher.dialog_text);
		ui_style_row(x, y + 36.0f, inner, 46.0f, 1);
		ui_overlay_text_glow(UI_FONT_MENU, 28.0f, x + inner * 0.5f, y + 45.0f, UI_ALIGN_CENTER, COLOR_WHITE,
			COLOR_PROMPT_GLOW, launcher.sent_code);
		break;
	default:
		if (launcher.dialog_text[0])
		{
			y += 15.0f * (float)text_wrapped(UI_FONT_MENU, 12.0f, x, y, inner, 15.0f, 4, launcher.dialog_text_color,
				launcher.dialog_text) + 8.0f;
		}
		for (index = 0; index < launcher.dialog_row_count; index++)
		{
			const struct row *row = &launcher.dialog_rows[index];
			float row_y = y + (float)index * 33.0f;
			int picked = index == launcher.dialog_selected;

			ui_style_row(x, row_y, inner, 28.0f, picked);
			text_fit(UI_FONT_MENU, 14.0f, x + 11.0f, row_y + 7.0f, UI_ALIGN_LEFT, picked ? COLOR_WHITE : COLOR_ROW,
				picked ? COLOR_ROW_GLOW : 0, inner - 22.0f, row->label);
			target_add(x, row_y, x + inner, row_y + 28.0f, _target_dialog_row, index);
		}
		break;
	}
	ui_overlay_layer(0);
}

static void draw(void)
{
	float width = layout_width();

	launcher.target_count = 0;
#ifdef HALO_GAME_BROWSER
	shelf_fetch_poll();
#endif
	ui_style_clock((unsigned int)SDL_GetTicks());
	ui_style_theme(ui_style_theme_named(config_string("display.theme")));
	build_rows();
	draw_backdrop();
	draw_header();
	if (launcher.screen == _screen_welcome)
		draw_panel(launcher.left + width * 0.117f, 93.0f, launcher.right - width * 0.117f, 393.0f);
	else
	{
		draw_sections();
		if (launcher.screen == _screen_play && shelf_shown())
			draw_shelf(launcher.left + width * 0.343f, 93.0f, launcher.right - width * 0.078f, 393.0f);
		else
			draw_panel(launcher.left + width * 0.343f, 93.0f, launcher.right - width * 0.078f, 393.0f);
	}
	draw_prompts();
	draw_dialog();
	/* (the prompts over a dialog's shade) */
	ui_overlay_layer(launcher.dialog ? 3 : 0);
	prompts_draw();
	ui_overlay_layer(0);
}

/* ---------- acting */

static void open_folder(const char *path)
{
	char url[PATH_SIZE * 3 + 16];

	make_directories(path);
	/* (under gamescope, the Steam Deck's Game Mode, there is no file manager
	to show it, and the system's dialogs can stop the game: Desktop Mode
	has it) */
	if (updater_gamescope())
	{
		char shown[PATH_SIZE];

		shown_path(path, shown, sizeof(shown));
		set_status(COLOR_AMBER, "Open this folder in Desktop Mode. It's at %s", shown);
		return;
	}
	log_send_folder_url(path, url, (int)sizeof(url));
	if (SDL_OpenURL(url))
	{
		platform_log("launcher: opened a folder");
		return;
	}
	{
		char shown[PATH_SIZE];

		platform_log("launcher: could not open a folder: %s", SDL_GetError());
		shown_path(path, shown, sizeof(shown));
		set_status(COLOR_AMBER, "We couldn't open it. It's at %s", shown);
	}
}

static void message(const char *title, unsigned int color, const char *text)
{
	launcher.dialog = _dialog_message;
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "%s", title);
	snprintf(launcher.dialog_text, sizeof(launcher.dialog_text), "%s", text);
	launcher.dialog_text_color = color;
	launcher.dialog_row_count = 0;
}

/* ---------- the shelf's art: the banners folder, and SteamGridDB's */

static void shelf_open_banners(int mode)
{
	char path[PATH_SIZE + 16];

	snprintf(path, sizeof(path), "%s/banners", launcher.root);
	open_folder(path);
	launcher.shelf_art_stale = 1;
	if (!launcher.status[0] && mode >= 0 && mode < launcher.mode_count)
		set_status(COLOR_WHITE, "Banners go in this folder as %s.png or .jpg, and %s_hero.png for the wide one.",
			launcher.modes[mode].id, launcher.modes[mode].id);
}

#ifdef HALO_GAME_BROWSER

/* the player's SteamGridDB key, in the save folder (readable by them
alone), read once; NULL if they have none */
static char shelf_key_text[72];
static int shelf_key_read;
static SDL_AtomicInt shelf_fetch_state;
static struct shelf_fetch shelf_fetching;

static void shelf_key_path(char *path, size_t size)
{
	snprintf(path, size, "%s/steamgriddb_key", platform_save_root());
}

static const char *shelf_key(void)
{
	if (!shelf_key_read)
	{
		char path[PATH_SIZE + 32], text[128];
		FILE *file;
		size_t length = 0;

		shelf_key_read = 1;
		shelf_key_path(path, sizeof(path));
		file = fopen(path, "rb");
		if (file)
		{
			length = fread(text, 1, sizeof(text) - 1, file);
			fclose(file);
		}
		text[length] = '\0';
		if (!shelf_fetch_key_take(text, shelf_key_text, sizeof(shelf_key_text)))
			shelf_key_text[0] = '\0';
		memset(text, 0, sizeof(text));
	}
	return shelf_key_text[0] ? shelf_key_text : NULL;
}

/* SETTINGS' row of it: shown by its last four letters alone */
static void shelf_key_row(void)
{
	const char *key = shelf_key();
	struct row *row = row_add(_action_steamgriddb_key, "STEAMGRIDDB KEY");

	if (key)
	{
		snprintf(row->value, sizeof(row->value), "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2%s",
			key + strlen(key) - 4);
	}
	else
	{
		snprintf(row->value, sizeof(row->value), "Not set");
		row->value_color = COLOR_GREY;
	}
	snprintf(row->help, sizeof(row->help), "Your own key, for GET ART on the shelf: make one in your SteamGridDB "
		"preferences, copy it, then paste it here. It stays on this computer and goes only to SteamGridDB.");
}

static void shelf_key_paste(void)
{
	char *clipboard = SDL_GetClipboardText();
	char key[72], path[PATH_SIZE + 32];

	if (!clipboard || !shelf_fetch_key_take(clipboard, key, sizeof(key)))
	{
		if (clipboard)
		{
			memset(clipboard, 0, strlen(clipboard));
			SDL_free(clipboard);
		}
		set_status(COLOR_AMBER, "Copy your key from your SteamGridDB preferences first.");
		return;
	}
	memset(clipboard, 0, strlen(clipboard));
	SDL_free(clipboard);
	shelf_key_path(path, sizeof(path));
	if (!posix_browser_replace_key(path, (const unsigned char *)key, (int)strlen(key)))
	{
		memset(key, 0, sizeof(key));
		platform_log("launcher: the SteamGridDB key couldn't be saved");
		set_status(COLOR_AMBER, "We couldn't save your key.");
		return;
	}
	snprintf(shelf_key_text, sizeof(shelf_key_text), "%s", key);
	shelf_key_read = 1;
	memset(key, 0, sizeof(key));
	platform_log("launcher: a SteamGridDB key was saved");
	set_status(COLOR_GREEN, "Your key is saved. GET ART is on the shelf.");
}

static void shelf_key_forget(void)
{
	char path[PATH_SIZE + 32];

	shelf_key_path(path, sizeof(path));
	remove(path);
	memset(shelf_key_text, 0, sizeof(shelf_key_text));
	shelf_key_read = 1;
	platform_log("launcher: the SteamGridDB key was forgotten");
	set_status(COLOR_GREEN, "Your key is gone from this computer.");
}

static int shelf_fetch_thread(void *argument)
{
	/* (the player's GET ART: fetched with internet play off too, network_gate.h) */
	network_player_asks_begin();
	shelf_fetch_run(argument);
	network_player_asks_end();
	SDL_SetAtomicInt(&shelf_fetch_state, 2);
	return 0;
}

static void shelf_fetch_start(int mode)
{
	const char *key = shelf_key(), *api = getenv("HALO_STEAMGRIDDB_API");
	SDL_Thread *thread;

	if (mode < 0 || mode >= launcher.mode_count || !key || !shelf_fetch_game(launcher.modes[mode].id))
		return;
	if (SDL_GetAtomicInt(&shelf_fetch_state))
	{
		set_status(COLOR_WHITE, "Getting art\xE2\x80\xA6");
		return;
	}
	memset(&shelf_fetching, 0, sizeof(shelf_fetching));
	/* (a test's stand-in for SteamGridDB, on this computer, or over HTTPS) */
	if (api && (!strncmp(api, "https://", 8) || !strncmp(api, "http://127.0.0.1:", 17) ||
		!strncmp(api, "http://localhost:", 17)))
	{
		snprintf(shelf_fetching.api, sizeof(shelf_fetching.api), "%s", api);
	}
	else
		snprintf(shelf_fetching.api, sizeof(shelf_fetching.api), "%s", SHELF_FETCH_API);
	snprintf(shelf_fetching.key, sizeof(shelf_fetching.key), "%s", key);
	snprintf(shelf_fetching.folder, sizeof(shelf_fetching.folder), "%s/banners", launcher.root);
	snprintf(shelf_fetching.id, sizeof(shelf_fetching.id), "%s", launcher.modes[mode].id);
	shelf_fetching.game = shelf_fetch_game(launcher.modes[mode].id);
	make_directories(shelf_fetching.folder);
	SDL_SetAtomicInt(&shelf_fetch_state, 1);
	thread = SDL_CreateThread(shelf_fetch_thread, "steamgriddb", &shelf_fetching);
	if (!thread)
	{
		memset(shelf_fetching.key, 0, sizeof(shelf_fetching.key));
		SDL_SetAtomicInt(&shelf_fetch_state, 0);
		set_status(COLOR_AMBER, "We couldn't get the art.");
		return;
	}
	SDL_DetachThread(thread);
	platform_log("launcher: getting SteamGridDB art for %s", shelf_fetching.id);
	set_status(COLOR_WHITE, "Getting art\xE2\x80\xA6");
}

/* a fetch done: what it came to, in the status line */
static void shelf_fetch_poll(void)
{
	struct shelf_fetch *fetch = &shelf_fetching;

	if (SDL_GetAtomicInt(&shelf_fetch_state) != 2)
		return;
	SDL_SetAtomicInt(&shelf_fetch_state, 0);
	switch (fetch->result)
	{
	case SHELF_FETCH_SAVED:
		platform_log("launcher: SteamGridDB art for %s: saved %s%s%s%s%s", fetch->id, fetch->saved[0] ? "the banner" : "",
			fetch->saved[0] && fetch->saved[1] ? " and " : "", fetch->saved[1] ? "the hero" : "",
			fetch->why[0] ? "; " : "", fetch->why);
		shelf_art_again();
		set_status(COLOR_GREEN, "Art saved.");
		break;
	case SHELF_FETCH_KEPT:
		platform_log("launcher: SteamGridDB art for %s: the player's own pictures kept", fetch->id);
		set_status(COLOR_WHITE, "You have banners of your own for this. They're kept.");
		break;
	case SHELF_FETCH_NONE:
		platform_log("launcher: SteamGridDB art for %s: none found", fetch->id);
		set_status(COLOR_AMBER, "No art found.");
		break;
	case SHELF_FETCH_KEY_REFUSED:
		platform_log("launcher: SteamGridDB art for %s: the key was not accepted", fetch->id);
		set_status(COLOR_AMBER, "Key not accepted.");
		break;
	default:
		platform_log("launcher: SteamGridDB art for %s: failed: %s", fetch->id, fetch->why);
		set_status(COLOR_AMBER, "We couldn't get the art.");
		break;
	}
}

static int shelf_can_fetch(const struct row *row)
{
	return row && row->argument >= 0 && row->argument < launcher.mode_count && shelf_key() &&
		shelf_fetch_game(launcher.modes[row->argument].id);
}

/* the shelf's Y with a key: GET ART, or the banners folder */
static void shelf_art_question(int mode)
{
	launcher.dialog = _dialog_art;
	launcher.dialog_selected = 0;
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "ART FOR %s", launcher.modes[mode].title);
	upper(launcher.dialog_title);
	snprintf(launcher.dialog_text, sizeof(launcher.dialog_text),
		"Banners made by SteamGridDB's community, saved on this computer. Your own pictures are kept.");
	launcher.dialog_text_color = COLOR_WHITE;
	launcher.dialog_row_count = 2;
	memset(launcher.dialog_rows, 0, sizeof(launcher.dialog_rows));
	launcher.dialog_rows[0].action = _action_get_art;
	launcher.dialog_rows[0].argument = mode;
	snprintf(launcher.dialog_rows[0].label, sizeof(launcher.dialog_rows[0].label), "GET ART FROM STEAMGRIDDB");
	launcher.dialog_rows[1].action = _action_open_banners;
	launcher.dialog_rows[1].argument = mode;
	snprintf(launcher.dialog_rows[1].label, sizeof(launcher.dialog_rows[1].label), "OPEN BANNERS FOLDER");
}

#else

static int shelf_can_fetch(const struct row *row)
{
	(void)row;
	return 0;
}

static void shelf_art_question(int mode)
{
	(void)mode;
}

#endif

/* the welcome done: Home (PLAY), the maps ready */
static void go_home(void)
{
	launcher.screen = _screen_play;
	launcher.section = _section_play;
	launcher.in_panel = 1;
	launcher.selected = 0;
	launcher.scroll = 0;
	launcher.shelf_placed = 0;
}

static void make_folders(void)
{
	static const struct
	{
		const char *folder;
		const char *note;
	} folders[] =
	{
		{ "maps", "Put the Xbox maps here: the files in the maps folder of your Halo disc, with ui.map.\n" },
		{ "maps_ce", "Put Custom Edition maps here, with Custom Edition's bitmaps.map, sounds.map and loc.map.\n" },
		{ "maps_pc", "Put the maps from your Halo PC disc here. They also need Custom Edition's bitmaps.map, sounds.map and loc.map in " GAME_ASSETS_SHOWN_CE ".\n" },
		{ "maps_md", "Put HaloMD maps here. They also need Custom Edition's bitmaps.map, sounds.map and loc.map in " GAME_ASSETS_SHOWN_CE ".\n" },
	};
	size_t index;

	for (index = 0; index < sizeof(folders) / sizeof(*folders); index++)
	{
		char path[PATH_SIZE], note[PATH_SIZE + 32];

		root_path(folders[index].folder, path, sizeof(path));
		make_directories(path);
		snprintf(note, sizeof(note), "%s/What goes here.txt", path);
		if (!file_exists(note))
		{
			FILE *file = fopen(note, "wb");

			if (file)
			{
				fputs(folders[index].note, file);
				fclose(file);
			}
		}
	}
	/* (and the map packs' folders, each with its README.txt) */
	map_pack_folders_make(launcher.root);
	platform_log("launcher: made the maps folders");
	scan();
	open_folder(launcher.root);
	set_status(COLOR_GREEN, "The folders are ready. Put your maps in, then check again.");
}

/* the picker open now (or last opened): its slot */
static struct chooser *current_chooser(void)
{
	return &launcher.choosers[launcher.chooser_generation % NUMBER_OF_CHOOSERS];
}

static void SDLCALL chosen(void *userdata, const char * const *files, int filter)
{
	struct chooser *chooser = userdata;

	(void)filter;
	chooser->path[0] = '\0';
	if (files && files[0])
		snprintf(chooser->path, sizeof(chooser->path), "%s", files[0]);
	SDL_SetAtomicInt(&chooser->done, 1);
}

/* the system's file (or folder) dialog, for purpose; its answer comes to
chooser_answered */
static void choose(int purpose)
{
	static const SDL_DialogFileFilter xbox_filters[] =
	{
		{ "Xbox disc images", "iso;xiso" },
		{ "Halo PC CD images and the Custom Edition installer", "iso;exe" },
		{ "All files", "*" },
	};
	static const SDL_DialogFileFilter halo_pc_filters[] =
	{
		{ "Halo PC CD images and the Custom Edition installer", "iso;exe" },
		{ "Xbox disc images", "iso;xiso" },
		{ "All files", "*" },
	};
	static const SDL_DialogFileFilter spv3_filters[] =
	{
		{ "SPV3's release", "zip" },
		{ "SPV3's manifest", "bin" },
		{ "All files", "*" },
	};

	/* (no file dialog under gamescope, the Steam Deck's Game Mode: it would
	never show, and the screen would wait for it; debug.launcher_test answers
	the Vita guide's dialogs itself) */
#ifdef HALO_HALO2
	if (updater_gamescope() && !(launcher.script[0] && purpose == _action_vita_wizard_row))
#else
	if (updater_gamescope())
#endif
	{
		set_status(COLOR_AMBER, "Do this in Desktop Mode.");
		return;
	}
	launcher.chooser_generation++;
	memset(current_chooser(), 0, sizeof(*current_chooser()));
	launcher.chooser_purpose = purpose;
	launcher.dialog = _dialog_picking;
	launcher.status[0] = '\0';
	if (purpose == _action_add_shadowrun)
	{
		snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "PICK YOUR FOLDER");
		snprintf(launcher.dialog_text, sizeof(launcher.dialog_text),
			"Pick a Shadowrun maps folder (2004, 2005 or R6).");
		if (!launcher.script[0])
			SDL_ShowOpenFolderDialog(chosen, current_chooser(), platform_sdl_window(), launcher.root, false);
		return;
	}
#ifdef HALO_HALO2
	if (purpose == _action_vita_wizard_row)
	{
		/* (the guide's: a folder, or for a disc image a file; its sentence the dialog's) */
		snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "%s",
			vita_wizard.pick == VW_ACT_PICK_IMAGE ? "PICK A FILE" : "PICK A FOLDER");
		if (launcher.script[0])
			return;
		if (vita_wizard.pick == VW_ACT_PICK_IMAGE)
			SDL_ShowOpenFileDialog(chosen, current_chooser(), platform_sdl_window(), xbox_filters, 3, NULL, false);
		else
			SDL_ShowOpenFolderDialog(chosen, current_chooser(), platform_sdl_window(), NULL, false);
		return;
	}
	if (purpose == _action_vita_maps_folder)
	{
		snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "PICK A FOLDER");
		snprintf(launcher.dialog_text, sizeof(launcher.dialog_text), "Pick the folder the Vita's levels are made in.");
		if (!launcher.script[0])
			SDL_ShowOpenFolderDialog(chosen, current_chooser(), platform_sdl_window(), launcher.root, false);
		return;
	}
#endif
	if (purpose == _action_pick_folder)
	{
		snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "PICK YOUR FOLDER");
		snprintf(launcher.dialog_text, sizeof(launcher.dialog_text),
			"Pick the folder that holds your maps folder.");
		/* (debug.launcher_test answers it itself) */
		if (!launcher.script[0])
			SDL_ShowOpenFolderDialog(chosen, current_chooser(), platform_sdl_window(), launcher.root, false);
		return;
	}
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "PICK A FILE");
	snprintf(launcher.dialog_text, sizeof(launcher.dialog_text), "%s",
		purpose == _action_add_halo_pc ? "Pick a Halo PC CD image or the Custom Edition installer." :
		purpose == _action_add_spv3 ? "Pick SPV3's release zip, or manifest.bin in the data folder it unpacked to." :
		"Pick your Xbox disc image, a Halo PC CD image or the Custom Edition installer.");
	if (!launcher.script[0])
	{
		SDL_ShowOpenFileDialog(chosen, current_chooser(), platform_sdl_window(),
			purpose == _action_add_halo_pc ? halo_pc_filters : purpose == _action_add_spv3 ? spv3_filters :
			xbox_filters, 3, NULL, false);
	}
}

/* a path's last part taken off (the folder above it), if it has one before
it */
static void path_up(char *path)
{
	char *slash = strrchr(path, '/');
	char *backslash = strrchr(path, '\\');

	if (backslash && (!slash || backslash > slash))
		slash = backslash;
	if (slash && slash != path)
		*slash = '\0';
}

/* "I already have a maps folder": the folder picked, or the one above it
when the player picked the maps folder itself (assets_halo/maps, or maps as
before 0.9.3), or assets_halo */
static void folder_picked(const char *picked)
{
	char root[PATH_SIZE], maps[PATH_SIZE + 80], on_disk[256], ui[PATH_SIZE + 300];
	int map_family;
	size_t length;

	snprintf(root, sizeof(root), "%s", picked);
	while (strlen(root) > 1 && (root[strlen(root) - 1] == '/' || root[strlen(root) - 1] == '\\'))
		root[strlen(root) - 1] = '\0';
	if (posix_find_entry_case_insensitive(root, "ui.map", on_disk, sizeof(on_disk)) &&
		!posix_find_entry_case_insensitive(root, "maps", on_disk, sizeof(on_disk)))
	{
		path_up(root);
	}
	length = strlen(root);
	if (length > strlen(GAME_ASSETS_HALO) && (root[length - strlen(GAME_ASSETS_HALO) - 1] == '/' ||
		root[length - strlen(GAME_ASSETS_HALO) - 1] == '\\') &&
		!SDL_strcasecmp(root + length - strlen(GAME_ASSETS_HALO), GAME_ASSETS_HALO))
	{
		path_up(root);
	}
	if (!platform_assets_folder(root, "maps", maps, sizeof(maps)))
	{
		message("NO MAPS THERE", COLOR_WHITE, "That folder has no maps folder. Pick the folder that holds maps.");
		return;
	}
	if (!posix_find_entry_case_insensitive(maps, "ui.map", on_disk, sizeof(on_disk)))
	{
		message("NO MAPS THERE", COLOR_WHITE, "That maps folder has no ui.map. Pick the one with your Xbox maps.");
		return;
	}
	snprintf(ui, sizeof(ui), "%s/%s", maps, on_disk);
	map_version(ui, &map_family);
	if (map_family != CONTENT_MAP_FAMILY_XBOX)
	{
		message("NOT THE XBOX MAPS", COLOR_WHITE, content_map_family_is_halo_pc(map_family) ?
			"Those are Halo PC maps. Halo CE needs the Xbox maps." :
			map_family == CONTENT_MAP_FAMILY_MCC ? MCC_FILES_PICKED :
			"That ui.map isn't one we can read. Pick the folder with your Xbox maps.");
		return;
	}
	config_write("paths.data", root);
	platform_log("launcher: the maps folder is elsewhere; paths.data is set");
	if (launcher.destination)
		snprintf(launcher.destination, launcher.destination_size, "%s", root);
	set_root(root);
	scan();
	/* (from Settings' Paths: the game's folders were found already) */
	if (launcher.screen == _screen_settings)
	{
		launcher.restart_needed = 1;
		set_status(COLOR_GREEN, "Found your Xbox maps.");
		return;
	}
	go_home();
	set_status(COLOR_GREEN, "Found your Xbox maps.");
}

static void import_file(const char *path)
{
	char error[512];
	int kind = platform_import_kind(path);

	if (kind == PLATFORM_IMPORT_UNKNOWN)
	{
		platform_log("launcher: the file picked is no disc image or installer this reads");
		message("THAT FILE DIDN'T WORK", COLOR_WHITE,
			launcher.chooser_purpose == _action_add_spv3 ? "That isn't SPV3's release zip or the folder it unpacked to." :
			"That isn't an Xbox disc image, a Halo PC CD image or the Custom Edition installer.");
		return;
	}
	make_directories(launcher.root);
	if (kind == PLATFORM_IMPORT_XBOX_DISC)
	{
		char maps[PATH_SIZE], note[PATH_SIZE + 32], on_disk[256];

		/* (the disc's maps take the place of an empty maps folder, as Make
		the folders leaves it: its note goes first) */
		root_path("maps", maps, sizeof(maps));
		if (!posix_find_entry_case_insensitive(maps, "ui.map", on_disk, sizeof(on_disk)))
		{
			snprintf(note, sizeof(note), "%s/What goes here.txt", maps);
			remove(note);
		}
	}
	if (!platform_import_start(kind, path, launcher.root, error, sizeof(error)))
	{
		message("THAT FILE DIDN'T WORK", COLOR_WHITE, error);
		return;
	}
	platform_log("launcher: importing maps (%s)", kind == PLATFORM_IMPORT_XBOX_DISC ? "Xbox disc image" :
		kind == PLATFORM_IMPORT_HALO_PC_DISC ? "Halo PC CD image" : kind == PLATFORM_IMPORT_SPV3 ? "SPV3's release" :
		kind == PLATFORM_IMPORT_HALO2_DISC ? "Halo 2 disc image" : kind == PLATFORM_IMPORT_HALO3_DISC ?
		"Halo 3 disc image" : "Custom Edition installer");
	launcher.import_kind = kind;
	snprintf(launcher.import_path, sizeof(launcher.import_path), "%s", path);
	launcher.import_file[0] = '\0';
	launcher.import_done = launcher.import_total = 0;
	launcher.dialog = _dialog_import;
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "%s",
		kind == PLATFORM_IMPORT_XBOX_DISC ? "COPYING YOUR XBOX MAPS" :
		kind == PLATFORM_IMPORT_HALO_PC_DISC ? "COPYING YOUR HALO PC MAPS" :
		kind == PLATFORM_IMPORT_SPV3 ? "INSTALLING SPV3" : kind == PLATFORM_IMPORT_HALO2_DISC ?
		"COPYING YOUR HALO 2 MAPS" : kind == PLATFORM_IMPORT_HALO3_DISC ? "COPYING YOUR HALO 3 MAPS" :
		"COPYING THE CE MAPS");
}

/* SPV3's install found files in its folder that aren't the release's own
(another version's the player copied in, or changed ones) and kept them:
the question before any is written over */
static void spv3_replace_question(int kept, const char *names)
{
	launcher.dialog = _dialog_spv3_replace;
	/* (KEEP first: nothing is lost by Enter) */
	launcher.dialog_selected = 0;
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), kept == 1 ? "REPLACE THIS FILE?" :
		"REPLACE THESE FILES?");
	snprintf(launcher.dialog_text, sizeof(launcher.dialog_text), kept == 1 ?
		"%s isn't SPV3 %s's. It was kept as it is." : "%s aren't SPV3 %s's. They were kept as they are.", names,
		spv3_installer_release_name());
	launcher.dialog_text_color = COLOR_WHITE;
	launcher.dialog_row_count = 2;
	memset(launcher.dialog_rows, 0, sizeof(launcher.dialog_rows));
	launcher.dialog_rows[0].action = _action_spv3_keep_files;
	snprintf(launcher.dialog_rows[0].label, sizeof(launcher.dialog_rows[0].label), kept == 1 ? "KEEP IT" : "KEEP THEM");
	launcher.dialog_rows[1].action = _action_spv3_replace_files;
	snprintf(launcher.dialog_rows[1].label, sizeof(launcher.dialog_rows[1].label), "REPLACE WITH SPV3 %s",
		spv3_installer_release_name());
}

static void import_finished(int succeeded, const char *error)
{
	launcher.dialog = _dialog_none;
	/* (Halo 2's and Halo 3's picks look for their files again) */
	if (succeeded && (launcher.import_kind == PLATFORM_IMPORT_HALO2_DISC ||
		launcher.import_kind == PLATFORM_IMPORT_HALO3_DISC))
	{
		halo2_files_forget();
	}
	scan();
#ifdef HALO_HALO2
	/* (a disc image the Vita guide asked for: its games are looked for again) */
	if (vita_wizard.importing)
	{
		vita_wizard.importing = 0;
		if (succeeded)
			vita_wizard_page_imported();
	}
#endif
	if (!succeeded)
	{
		platform_log("launcher: the import failed: %s", error);
		message("THAT DIDN'T WORK", COLOR_WHITE, error[0] ? error : "The maps couldn't be copied.");
		return;
	}
	platform_log("launcher: imported %llu MB of maps", launcher.import_done >> 20);
	if (launcher.import_kind == PLATFORM_IMPORT_XBOX_DISC)
	{
		/* (copied whole, but not the maps the game plays: a disc of
		another game, or a damaged image. The Xbox row says what is wrong) */
		if (!xbox_maps_ready())
		{
			platform_log("launcher: the copied maps aren't Halo's Xbox maps");
			set_status(COLOR_AMBER, "The maps were copied, but they aren't Halo's Xbox maps.");
			return;
		}
		set_status(COLOR_GREEN, launcher.import_done ? "Your Xbox maps are in." : "You had these maps already.");
		if (launcher.screen == _screen_welcome)
		{
			char status[sizeof(launcher.status)];

			snprintf(status, sizeof(status), "%s", launcher.status);
			go_home();
			set_status(COLOR_GREEN, "%s", status);
		}
		return;
	}
	if (launcher.import_kind == PLATFORM_IMPORT_HALO2_DISC || launcher.import_kind == PLATFORM_IMPORT_HALO3_DISC)
	{
		set_status(COLOR_GREEN, launcher.import_kind == PLATFORM_IMPORT_HALO2_DISC ?
			"The Halo 2 maps are in " HALO2_FILES_FOLDER_XBOX "." : "The Halo 3 maps are in " HALO3_FILES_FOLDER_XBOX360 ".");
		/* (the game starts without Halo's maps for these: the pick says
		what it needs of them, xbox_files.c's has_halo2_files) */
		if (launcher.screen == _screen_welcome)
		{
			char status[sizeof(launcher.status)];

			snprintf(status, sizeof(status), "%s", launcher.status);
			go_home();
			set_status(COLOR_GREEN, "%s", status);
		}
		return;
	}
	if (launcher.import_kind == PLATFORM_IMPORT_SPV3)
	{
		char names[200];
		int kept = spv3_installer_kept(names, sizeof(names));

		set_status(COLOR_GREEN, "SPV3 is in. Pick it in Play.");
		if (kept)
		{
			platform_log("launcher: SPV3's install kept %d files that aren't its release's; asking", kept);
			spv3_replace_question(kept, names);
		}
		return;
	}
	if (!launcher.import_done)
		set_status(COLOR_GREEN, "You had these maps already.");
	else if (launcher.import_kind == PLATFORM_IMPORT_HALO_PC_DISC)
		set_status(COLOR_GREEN, "The Halo PC maps are in " GAME_ASSETS_SHOWN_PC ".");
	else
		set_status(COLOR_GREEN, "The Custom Edition maps are in " GAME_ASSETS_SHOWN_CE ".");
	if (launcher.screen == _screen_welcome && !xbox_maps_ready())
	{
		size_t length = strlen(launcher.status);

		snprintf(launcher.status + length, sizeof(launcher.status) - length, " Next, add your Xbox maps.");
	}
}

/* the version, as Copy version info puts it on the clipboard */
static void version_text(char *text, size_t size)
{
	snprintf(text, size, "%s\nNetwork version %d\n", build_identity(), delta_legacy_announce());
}

/* ---------- Send my logs (log_send.c) */

static void send_logs(int with_settings)
{
	char folder[PATH_SIZE], error[256];
	int started;

	logs_folder(folder, sizeof(folder));
	started = log_send_start(folder, with_settings, error, (int)sizeof(error));
	if (started == LOG_SEND_NOTHING)
	{
		message("NOTHING TO SEND", COLOR_WHITE, error);
		return;
	}
	if (started != LOG_SEND_SENDING)
	{
		message("THAT DIDN'T SEND", COLOR_WHITE, error);
		return;
	}
	launcher.dialog = _dialog_sending;
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "SEND MY LOGS");
}

/* the send's answer, once it came */
static void upload_finished(int state)
{
	char error[256];
	int stale;

	log_send_poll(launcher.sent_code, (int)sizeof(launcher.sent_code), error, (int)sizeof(error));
	stale = log_send_stale();
	log_send_forget();
	if (state == LOG_SEND_SENT)
	{
		launcher.dialog = _dialog_sent;
		snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "SENT");
		snprintf(launcher.dialog_text, sizeof(launcher.dialog_text), "Paste this code in Discord with your report.%s",
			stale ? " " LOG_SEND_STALE_TEXT : "");
		return;
	}
	message("THAT DIDN'T SEND", COLOR_WHITE, error);
}

/* ---------- the actions */

static void enter_screen(int screen)
{
	if (screen == _screen_about && launcher.screen != _screen_about)
		about_reset(&launcher.about);
	launcher.screen = screen;
	launcher.selected = 0;
	launcher.scroll = 0;
	launcher.shelf_placed = 0;
	launcher.status[0] = '\0';
}

/* the game's executable (an AppImage: its file), to start it again */
static int executable_path(char *path, size_t size)
{
	if (update_appimage_path(path, (int)size))
		return 1;
#ifdef __APPLE__
	{
		char found[PATH_SIZE];
		uint32_t found_size = sizeof(found);

		/* (the update path's /proc is Linux's) */
		if (_NSGetExecutablePath(found, &found_size) != 0 || !realpath(found, path))
			return 0;
		return 1;
	}
#else
	return update_executable_path(path, (int)size);
#endif
}

/* this screen starts the game again for a setting that needs it (#1665):
a bgfx start it closes that way isn't taken for one that didn't get going.
Quit, Welcome's QUIT (B, Escape) and the window closed clear it only when
the player used this screen (closing_from_setup), since a window that never
shows a picture is left those ways too, and its next start must still go
without that backend (#1046) */
static void closing_on_purpose(void)
{
#ifdef HALO_BGFX
	if (xgpu_bgfx)
		xgpu_bgfx_start_note_clear();
#endif
}

/* this screen closes the game (Quit, Welcome's QUIT, the window closed): a
bgfx start the player could see and move through is not one that didn't
get going, so its note goes once the screen drew steadily (game issue
#2323: a tester who sent their logs and quit here was moved off Vulkan at
the next start). One the player never used still leaves it (#1046) */
static void closing_from_setup(void)
{
#ifdef HALO_BGFX
	if (xgpu_bgfx)
		xgpu_bgfx_setup_closing(launcher.used);
#endif
}

/* Chupathingy started again, in mode (its id) and past this screen, for
the settings that show only after a restart; 0 if it could not be */
static int restart_with(const char *mode)
{
	char path[PATH_SIZE], argument[64];

	if (!executable_path(path, sizeof(path)))
	{
		platform_log("launcher: could not find the game's executable to start it again");
		return 0;
	}
	/* (before the start in this same process too, which never returns) */
	closing_on_purpose();
	snprintf(argument, sizeof(argument), "--mode=%s", mode);
#ifdef __linux__
	/* (this same process, as an update's restart: Steam and gamescope keep
	the game, rather than a second one beside it) */
	if (update_start_in_place_with(path, argument))
	{
		platform_log("launcher: starting again in this same process for the settings that need it");
		return 1;
	}
#endif
	if (!update_launch_with(path, argument))
	{
		platform_log("launcher: could not start again for the settings that need it");
		return 0;
	}
	platform_log("launcher: started again for the settings that need it");
	return 1;
}

#if defined(HALO_BGFX_DEFAULT) && defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
#define SPV3_RENDERER_ENVIRONMENT "HALO_SPV3_RENDERER_PREFERRED"

/* whether a run in a mode (game.pack_menus) starts again on the build's
bgfx renderer: SPV3 mode, drawing with OpenGL, when the player never chose a
renderer (chosen: config.toml or HALO_RENDERER names one) and it wasn't
tried already this run (tried). OpenGL draws SPV3's post-processing but not
OpenSauce's shader extensions (model normal and specular maps) or
directional lightmaps, which the bgfx renderers alone draw (d3d8_gl.c) */
static int spv3_renderer_preferred(const char *mode, const char *renderer, int chosen, int tried)
{
	return mode && renderer && !SDL_strcasecmp(mode, "spv3") && !strcmp(renderer, "gl") && !chosen && !tried;
}

/* SPV3 mode prefers bgfx, for this run alone: 1 when the game was started
again for it (the caller exits). A config.toml from before 0.9.3 whose
renderer follows the default still draws with OpenGL until the new defaults
are answered (config_find_new_defaults), which a run that can't ask never
is (Steam Deck's Game Mode). Such a run in SPV3 mode starts again with
HALO_RENDERER at the build's default, as an environment variable sets any
setting for a run: config.toml is not changed, and a renderer the player
chose is kept (OpenGL then, with a line in the log saying what it leaves
out). If bgfx can't start, the game draws with OpenGL as ever and doesn't
try again */
static int spv3_renderer_preference(void)
{
	const char *mode = config_string("game.pack_menus");
	const char *renderer = config_string("display.renderer");
	int chosen = config_chosen("display.renderer");
	char preferred[32] = "";

	if (!mode || SDL_strcasecmp(mode, "spv3") || strcmp(renderer, "gl"))
		return 0;
	config_default("display.renderer", preferred, sizeof(preferred));
	if (spv3_renderer_preferred(mode, renderer, chosen, getenv(SPV3_RENDERER_ENVIRONMENT) != NULL) && preferred[0] &&
		strcmp(preferred, "gl"))
	{
		platform_log("launcher: SPV3 mode prefers the %s renderer, and none was chosen: starting again with it for "
			"this run (config.toml is not changed)", preferred);
		SDL_setenv_unsafe("HALO_RENDERER", preferred, 1);
		SDL_setenv_unsafe(SPV3_RENDERER_ENVIRONMENT, "1", 1);
		if (restart_with("spv3"))
			return 1;
		SDL_unsetenv_unsafe("HALO_RENDERER");
	}
	platform_log("launcher: SPV3 mode on OpenGL%s: OpenSauce's shader extensions (model normal and specular maps) "
		"and directional lightmaps are not drawn; the %s renderer draws them", chosen ? ", the renderer chosen" : "",
		preferred[0] && strcmp(preferred, "gl") ? preferred : "bgfx");
	return 0;
}
#else
static int spv3_renderer_preference(void)
{
	return 0;
}
#endif

static void command_line(int *setup, int *play, char *mode, size_t mode_size, int *joining);

int launcher_restart_to_setup(void)
{
	char path[PATH_SIZE];
	char mode[64];
	int setup, play, joining;

	/* (a run nobody watches never shows the setup screen, launcher_at_start:
	the copy started with --setup would come back to the menus, where the
	same scripted input could press SETUP again, and so on) */
	if (platform_run_is_unwatched())
	{
		platform_log("launcher: SETUP: not starting again in a run nobody watches");
		return 0;
	}
	/* (nor does a copy started with --setup that could not show it start
	another) */
	command_line(&setup, &play, mode, sizeof(mode), &joining);
	if (setup && !launcher.shown)
	{
		platform_log("launcher: SETUP: started with --setup, which didn't show: not starting again");
		return 0;
	}
	if (!executable_path(path, sizeof(path)))
	{
		platform_log("launcher: could not start again on the setup screen");
		return 0;
	}
	closing_on_purpose();
#ifdef __linux__
	/* (this same process: see restart_with) */
	if (update_start_in_place_with(path, "--setup"))
	{
		platform_log("launcher: SETUP: starting again on the setup screen in this same process");
		platform_release_window();
		exit(EXIT_SUCCESS);
	}
#endif
	if (!update_launch_with(path, "--setup"))
	{
		platform_log("launcher: could not start again on the setup screen");
		return 0;
	}
	platform_log("launcher: SETUP: starting again on the setup screen");
	platform_release_window();
	exit(EXIT_SUCCESS);
	return 1;
}

/* ---------- another title's game picked in a game list

A game of another title this copy can play (Project Ark's Halo 2, with the
player's Halo 2 files here: titles.h) is joined by starting the game again
in that title's mode, which joins it once its menus are up: by its invite
(HALO_TITLE_JOIN, p2p.c) or its address (HALO_CONNECT, direct_join.c). The
mode this copy played goes with it (HALO_TITLE_RETURN), and once the player
is back at the menus from that game, the game starts again in it
(launcher_title_return). Its mode can't change in a running copy: the
memory it lays out at start is the mode's. */
static void title_restart(const char *mode)
{
	char path[PATH_SIZE], argument[64];

	if (!executable_path(path, sizeof(path)))
	{
		platform_log("launcher: could not find the game's executable to start it again");
		return;
	}
	closing_on_purpose();
	snprintf(argument, sizeof(argument), "--mode=%s", mode[0] ? mode : "vanilla");
#ifdef __linux__
	if (update_start_in_place_with(path, argument))
	{
		platform_release_window();
		exit(EXIT_SUCCESS);
	}
#endif
	if (!update_launch_with(path, argument))
	{
		platform_log("launcher: could not start again in %s", argument + 7);
		return;
	}
	platform_release_window();
	exit(EXIT_SUCCESS);
}

int launcher_switch_title(const char *mode, const char *link, const char *address)
{
	const char *current = config_string("game.pack_menus");

	if (!mode || !mode[0] || (!(link && link[0]) && !(address && address[0])))
		return 0;
	/* (the mode to come back to, once; a copy already switched keeps its
	own) */
	if (!getenv("HALO_TITLE_RETURN"))
		setenv("HALO_TITLE_RETURN", current && current[0] ? current : "vanilla", 1);
	setenv("HALO_PACK_MENUS", mode, 1);
	if (link && link[0])
		setenv("HALO_TITLE_JOIN", link, 1);
	else
		unsetenv("HALO_TITLE_JOIN");
	if (address && address[0])
		setenv("HALO_CONNECT", address, 1);
	else
		unsetenv("HALO_CONNECT");
	platform_log("launcher: a game of another title: starting again in %s to join it", mode);
	title_restart(mode);
	return 0;
}

int launcher_title_switched(void)
{
	const char *back = getenv("HALO_TITLE_RETURN");

	return back && back[0];
}

void launcher_title_return(void)
{
	char mode[64];
	const char *back = getenv("HALO_TITLE_RETURN");

	if (!back || !back[0])
		return;
	snprintf(mode, sizeof(mode), "%s", back);
	unsetenv("HALO_TITLE_RETURN");
	/* (the copy started again knows it came back: an automated test's
	browse:join picks no game again) */
	setenv("HALO_TITLE_RETURNED", "1", 1);
	unsetenv("HALO_TITLE_JOIN");
	unsetenv("HALO_CONNECT");
	if (!strcmp(mode, "vanilla"))
		unsetenv("HALO_PACK_MENUS");
	else
		setenv("HALO_PACK_MENUS", mode, 1);
	platform_log("launcher: the other title's game is over: starting again in %s", mode);
	title_restart(!strcmp(mode, "vanilla") ? "" : mode);
}

void launcher_title_return_name(char *text, size_t size)
{
	const char *back = getenv("HALO_TITLE_RETURN");
	int index;

	if (!text || !size)
		return;
	if (!back || !back[0] || !strcmp(back, "vanilla"))
	{
		snprintf(text, size, "Halo: Combat Evolved");
		return;
	}
#ifdef HALO_HALO2
	{
		const struct launcher_title *title = launcher_title_find(back);

		if (title)
		{
			snprintf(text, size, "%s", title->title);
			return;
		}
		if (!strcmp(back, HALO2_FILES_MODE_ID) || !strcmp(back, HALO3_FILES_MODE_ID))
		{
			snprintf(text, size, "Halo %c", back[4]);
			return;
		}
	}
#endif
	for (index = 0; index < launcher.mode_count; index++)
	{
		if (!SDL_strcasecmp(launcher.modes[index].id, back))
		{
			snprintf(text, size, "%s", launcher.modes[index].title);
			return;
		}
	}
	snprintf(text, size, "the game you came from");
}

static void play(void)
{
	if (!mode_maps_ready(launcher.mode))
	{
		launcher.section = _section_maps;
		enter_screen(_screen_maps);
		launcher.in_panel = 1;
		launcher.selected = 0;
		set_status(COLOR_AMBER, "%s", mode_maps_wanted(launcher.mode));
		return;
	}
	platform_log("launcher: play");
	if (shelf_shown())
		shelf_played(launcher.mode);
	mode_apply(launcher.mode, 1);
	/* (SPV3 mode on bgfx when no renderer was chosen: spv3_renderer_preference) */
	if (spv3_renderer_preference() ||
		((launcher.restart_needed || mode_restart_needed) && restart_with(launcher.mode >= 0 && launcher.mode < launcher.mode_count ?
		launcher.modes[launcher.mode].id : "vanilla")))
	{
		platform_release_window();
		exit(EXIT_SUCCESS);
	}
	launcher.done = 1;
}

static void act(const struct row *row)
{
	char path[PATH_SIZE + 32];

	if (!row || row->disabled)
		return;
	launcher.status[0] = '\0';
	switch (row->action)
	{
	case _action_play:
		play();
		break;
	case _action_play_mode:
		if (!launcher.modes[row->argument].installed)
		{
			char shown[GAME_ASSETS_NAME_LENGTH * 2 + 2];

			launcher.section = _section_maps;
			enter_screen(_screen_maps);
#ifdef HALO_HALO2
			const struct launcher_title *title = launcher_title_find(launcher.modes[row->argument].id);

			if (title && !strcmp(title->set, HALO2_FILES_SET_MCC) &&
				workshop_browser_title(steam_bridge_title_find(title->game_id), NULL, 0) != WORKSHOP_TITLE_OFF)
				set_status(COLOR_AMBER, "Get %s from your MCC below, or put its maps folder's files in %s, beside "
					GAME_ASSETS_HALO ".", title->game, title->set_folder);
			else if (title && !strcmp(title->set, HALO2_FILES_SET_MCC))
				set_status(COLOR_AMBER, "Install %s in MCC on Steam, or put its maps folder's files in %s, beside "
					GAME_ASSETS_HALO ", then check again.", title->game, title->set_folder);
			else if (title)
				set_status(COLOR_AMBER, "Put the %s folder's files in %s, beside " GAME_ASSETS_HALO ", then check again.",
					title->files, title->set_folder);
			else
#endif
			set_status(COLOR_AMBER, "Put the %s maps in %s, with its ui.map, then check again.",
				launcher.modes[row->argument].title,
				game_assets_shown(launcher.modes[row->argument].folder, shown, sizeof(shown)));
			break;
		}
		launcher.mode = row->argument;
		play();
		break;
#ifdef HALO_HALO2
	case _action_get_title:
		if (workshop_browser_title(row->argument, NULL, 0) == WORKSHOP_TITLE_LINK)
			set_status(COLOR_AMBER, "Link Steam first: play, open the Guide, then SETTINGS > STEAM ACCOUNT > LINK.");
		else if (workshop_browser_title_press(row->argument) &&
			workshop_browser_title(row->argument, NULL, 0) == WORKSHOP_TITLE_GETTING)
			set_status(COLOR_GREEN, "Getting %s's files from your MCC.", steam_bridge_title(row->argument)->name);
		break;
#endif
	case _action_family:
		launcher.family = row->argument;
		launcher.maps_row = launcher.selected;
		enter_screen(_screen_family);
		break;
	case _action_move_old_folders:
	{
		int moved = platform_old_map_folders_move();

		scan();
		if (moved)
			set_status(COLOR_GREEN, "Moved. Your maps are in the new folders.");
		else
			set_status(COLOR_AMBER, "We couldn't move them. They still play from where they are.");
		break;
	}
	case _action_add_file:
	case _action_add_halo_pc:
	case _action_add_spv3:
	case _action_pick_folder:
	case _action_add_shadowrun:
		choose(row->action);
		break;
	case _action_make_folders:
		make_folders();
		break;
#ifdef HALO_HALO2
	case _action_vita_maps:
		launcher.maps_row = launcher.selected;
		vita_maps_scan();
		enter_screen(_screen_vita_maps);
		break;
	case _action_vita_maps_make:
		vita_maps_make();
		break;
	case _action_vita_maps_folder:
		choose(_action_vita_maps_folder);
		break;
	case _action_vita_wizard:
	{
		char maps[PATH_SIZE], self[PATH_SIZE];

		launcher.maps_row = launcher.selected;
		root_path("maps", maps, sizeof(maps));
		if (executable_path(self, sizeof(self)) && vita_wizard_page_open(launcher.root, maps, self, vita_map_shown_name))
		{
			vita_wizard.screen = -1;
			enter_screen(_screen_vita_wizard);
		}
		else
			set_status(COLOR_AMBER, "The Vita page couldn't open. Close Chupathingy and try again.");
		break;
	}
	case _action_vita_wizard_row:
	{
		const struct vw_view *view = vita_wizard_page_view();

		if (row->argument >= 0 && row->argument < view->row_count)
		{
			int action = view->rows[row->argument].action;

			/* (BACK from the first screen, and FINISH, leave the page) */
			if (action == VW_ACT_BACK)
			{
				if (!vita_wizard_page_back())
					vita_wizard_leave();
			}
			else
				vita_wizard_page_act(action, view->rows[row->argument].argument);
			if (launcher.screen == _screen_vita_wizard)
				vita_wizard_status();
		}
		break;
	}
	case _action_vita_map_toggle:
		if (!vita_maps.process && row->argument >= 0 && row->argument < vita_maps.count)
		{
			vita_maps.levels[row->argument].ticked = !vita_maps.levels[row->argument].ticked;
			if (vita_maps.levels[row->argument].state != _vita_map_making)
				vita_maps.levels[row->argument].state = _vita_map_idle, vita_maps.levels[row->argument].message[0] = '\0';
		}
		break;
#endif
	case _action_open_game_folder:
		open_folder(launcher.root);
		break;
	case _action_open_family_folder:
		root_path(launcher.families[launcher.family].folder, path, sizeof(path));
		open_folder(path);
		break;
	case _action_check_family:
	{
		char text[96];
		unsigned int color;

		family_scan(&launcher.families[launcher.family], 0);
		family_check_text(&launcher.families[launcher.family], text, sizeof(text), &color);
		/* (Halo 2's or Halo 3's maps: which mode plays them) */
		if (launcher.families[launcher.family].other_game && !launcher.families[launcher.family].broken)
		{
			char words[96];

			family_other_game_words(&launcher.families[launcher.family], words, sizeof(words), 0);
			set_status(color, "Checked: %s.", words);
		}
		else
			set_status(color, "Checked: %s.", text);
		break;
	}
	case _action_send_logs:
		launcher.dialog = _dialog_send_ask;
		launcher.dialog_selected = 1;
		snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "SEND MY LOGS");
		snprintf(launcher.dialog_text, sizeof(launcher.dialog_text),
			"Send your logs to the Chupathingy team? Your account name and network addresses are removed.");
		launcher.dialog_text_color = COLOR_WHITE;
		launcher.dialog_row_count = 2;
		memset(launcher.dialog_rows, 0, sizeof(launcher.dialog_rows));
		launcher.dialog_rows[0].action = _action_send_with_settings;
		snprintf(launcher.dialog_rows[0].label, sizeof(launcher.dialog_rows[0].label), "LOGS AND SETTINGS");
		launcher.dialog_rows[1].action = _action_send_without_settings;
		snprintf(launcher.dialog_rows[1].label, sizeof(launcher.dialog_rows[1].label), "LOGS ONLY");
		break;
	case _action_open_logs:
		logs_folder(path, sizeof(path));
		open_folder(path);
		break;
	case _action_open_banners:
		shelf_open_banners(row->argument);
		break;
#ifdef HALO_GAME_BROWSER
	case _action_get_art:
		shelf_fetch_start(row->argument);
		break;
	case _action_steamgriddb_key:
		shelf_key_paste();
		break;
#endif
	case _action_open_crashes:
		logs_folder(path, sizeof(path));
		strncat(path, "/crashes", sizeof(path) - strlen(path) - 1);
		open_folder(path);
		break;
	case _action_copy_version:
	{
		char text[512];

		version_text(text, sizeof(text));
		if (SDL_SetClipboardText(text))
			set_status(COLOR_GREEN, "Copied.");
		else
			set_status(COLOR_AMBER, "We couldn't copy it.");
		break;
	}
	case _action_settings_section:
		snprintf(launcher.setting_section, sizeof(launcher.setting_section), "%s", row->key);
		launcher.settings_row = launcher.selected;
		enter_screen(_screen_setting_keys);
		break;
	case _action_open_path:
		if (row->argument < 0)
			open_folder(platform_save_root());
		else if (row->argument == _port_folder_data)
			open_folder(launcher.root);
		else if (row->argument == _port_folder_logs)
		{
			logs_folder(path, sizeof(path));
			open_folder(path);
		}
		else
			open_folder(platform_folder((enum port_folder)row->argument));
		break;
	case _action_check_updates:
		/* (not while an update installs: the tab shows it) */
		if (updater_install_status(NULL, 0) == UPDATER_INSTALL_DOWNLOADING ||
			updater_install_status(NULL, 0) == UPDATER_INSTALL_INSTALLING)
		{
			break;
		}
		if (!updater_check_now() && updater_check_state(NULL, 0) != UPDATER_CHECKING)
			set_status(COLOR_GREY, "This build doesn't update itself.");
		break;
	case _action_install_update:
		/* (on its own thread: the tab shows how it goes, updater_install_status) */
		if (!updater_install_begin())
			set_status(COLOR_AMBER, "That didn't work. Get it from the release page.");
		else
			launcher.status[0] = '\0';
		break;
#if defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
	case _action_spv3_updates:
	{
		/* (SPV3's page when files have updates; else a look again) */
		char page[512], folder[PATH_SIZE];
		int count, state = spv3_updates_state(&count, NULL, 0, page, sizeof(page));

		if (state == SPV3_UPDATES_DONE && count)
		{
			if (!SDL_OpenURL(page))
				set_status(COLOR_AMBER, "We couldn't open your browser. The link is %s", page);
		}
		else if (spv3_folder(folder, sizeof(folder)))
			spv3_updates_check(folder, 1);
		break;
	}
#endif
	case _action_discord:
		if (!SDL_OpenURL(LAUNCHER_DISCORD_URL))
			set_status(COLOR_AMBER, "We couldn't open your browser. The link is %s", LAUNCHER_DISCORD_URL);
		break;
	default:
		break;
	}
}

/* a row's value changed with left (-1) or right (+1) */
static void cycle(const struct row *row, int step)
{
	int index;

#ifdef HALO_HALO2
	if (row->action == _action_vita_wizard_row)
	{
		const struct vw_view *view = vita_wizard_page_view();

		if (row->argument >= 0 && row->argument < view->row_count)
			vita_wizard_page_cycle(view->rows[row->argument].action, view->rows[row->argument].argument, step);
		return;
	}
#endif

	if (row->action == _action_start_mode)
	{
		/* (always ask, then each mode installed) */
		int choices[MAXIMUM_MODES + 1], count = 0, current = 0, mode;

		choices[count++] = -1;
		for (mode = 0; mode < launcher.mode_count; mode++)
		{
			if (launcher.modes[mode].installed)
				choices[count++] = mode;
		}
		for (index = 0; index < count; index++)
		{
			if (choices[index] == (mode_asks() ? -1 : mode_default()))
				current = index;
		}
		index = ((current + step) % count + count) % count;
		if (choices[index] < 0)
			config_launcher_mode_choose("ask");
		else
		{
			mode_make_default(choices[index]);
			launcher.mode = choices[index];
		}
		return;
	}
	if (row->action == _action_setting)
	{
		char before[72];

		snprintf(before, sizeof(before), "%s", row->value);
		settings_row_change(row->setting, step);
		if (settings_row_restart(row->setting))
			launcher.restart_needed = 1;
#ifdef HALO_HALO2
		/* (HALO 2 MENUS, HALO 3 MENUS: the game's row on PLAY plays the
		set picked) */
		if (!strcmp(settings_row_key(row->setting), "halo2.menus") ||
			!strcmp(settings_row_key(row->setting), "halo3.menus"))
		{
			title_rows_follow();
		}
#endif
		/* (display.preset: port_config.c's config_presets_apply) */
		if (!strcmp(settings_row_key(row->setting), "display.preset"))
		{
			char now[72];

			settings_row_value(row->setting, now, sizeof(now));
			if (!strcmp(now, "PERFORMANCE"))
				set_status(COLOR_WHITE, "Lower shadows, particles and lights, no anti-aliasing, drawn at 640x480.");
			else if (!strcmp(now, "XBOX"))
				set_status(COLOR_WHITE, "The original Xbox's shadows, lighting, HUD and scoreboard.");
		}
		return;
	}
	if (row->action == _action_setting_key)
		settings_all_change(row->key, step);
}

static void back(void)
{
	switch (launcher.screen)
	{
	case _screen_welcome:
		platform_log("launcher: quit from Welcome");
		closing_from_setup();
		exit(EXIT_SUCCESS);
	case _screen_map_list:
		launcher.screen = _screen_family;
		launcher.selected = launcher.family_row;
		launcher.scroll = 0;
		launcher.status[0] = '\0';
		break;
	case _screen_setting_keys:
		launcher.screen = _screen_settings;
		launcher.selected = launcher.settings_row;
		launcher.scroll = 0;
		launcher.status[0] = '\0';
		break;
	case _screen_family:
		launcher.screen = _screen_maps;
		launcher.selected = launcher.maps_row;
		launcher.scroll = 0;
		launcher.status[0] = '\0';
		scan();
		break;
#ifdef HALO_HALO2
	case _screen_vita_maps:
		launcher.screen = _screen_maps;
		launcher.selected = launcher.maps_row;
		launcher.scroll = 0;
		launcher.status[0] = '\0';
		break;
	case _screen_vita_wizard:
		launcher.status[0] = '\0';
		if (!vita_wizard_page_back())
			vita_wizard_leave();
		break;
#endif
	default:
		if (launcher.in_panel)
		{
			launcher.in_panel = 0;
			launcher.status[0] = '\0';
		}
		break;
	}
}

/* the section picked: its screen in the panel */
static void open_section(int section)
{
	static const int screens[NUMBER_OF_SECTIONS] = { _screen_play, _screen_maps, _screen_settings, _screen_logs,
		_screen_about, _screen_play };

#ifdef HALO_VITA_SETUP_TOOL
	/* (Warthog Vita Setup: only its page and QUIT - any other section steps between the two; the page itself is opened
	again from its row, so nothing that plays is ever reached) */
	(void)screens;
	if (section != _section_maps && section != _section_quit)
		section = launcher.section == _section_maps ? _section_quit : _section_maps;
	launcher.section = section;
	if (section == _section_maps && launcher.screen != _screen_vita_wizard)
	{
		struct row opener;

		memset(&opener, 0, sizeof(opener));
		opener.action = _action_vita_wizard;
		enter_screen(_screen_maps);
		act(&opener);
	}
	return;
#endif
	launcher.section = section;
	if (section != _section_quit)
		enter_screen(screens[section]);
}

static void open_tab(int tab)
{
	launcher.tab = tab;
	enter_screen(_screen_settings);
}

static void dialog_input(int button)
{
	/* (B gives up on a file dialog that never came, or that is behind the
	window: its answer, if it comes, is not taken) */
	if (launcher.dialog == _dialog_picking)
	{
		if (button == _button_b)
		{
			launcher.dialog = _dialog_none;
			platform_log("launcher: the file dialog was given up on");
		}
		return;
	}
	if (launcher.dialog == _dialog_message)
	{
		if (button == _button_a || button == _button_b)
			launcher.dialog = _dialog_none;
		return;
	}
	if (launcher.dialog == _dialog_import)
	{
		/* (SPV3's install: it stops at its next chunk, that file's .part
		removed, and says so when it has) */
		if (button == _button_b && launcher.import_kind == PLATFORM_IMPORT_SPV3)
		{
			platform_log("launcher: SPV3's install cancelled");
			platform_import_cancel();
		}
		return;
	}
	if (launcher.dialog == _dialog_sent)
	{
		if (button == _button_y)
		{
			SDL_SetClipboardText(launcher.sent_code);
			set_status(COLOR_GREEN, "Your code %s is copied. Paste it in Discord with your report.", launcher.sent_code);
			launcher.dialog = _dialog_none;
		}
		else if (button == _button_a || button == _button_b)
		{
			set_status(COLOR_GREEN, "Sent. Your code is %s.", launcher.sent_code);
			launcher.dialog = _dialog_none;
		}
		return;
	}
	if (launcher.dialog != _dialog_send_ask && launcher.dialog != _dialog_mode_question &&
		launcher.dialog != _dialog_spv3_replace && launcher.dialog != _dialog_art)
	{
		return;
	}
	switch (button)
	{
	case _button_up:
		if (launcher.dialog_selected > 0)
			launcher.dialog_selected--;
		break;
	case _button_down:
		if (launcher.dialog_selected + 1 < launcher.dialog_row_count)
			launcher.dialog_selected++;
		break;
	case _button_b:
		launcher.dialog = _dialog_none;
		break;
	case _button_a:
	{
		int action = launcher.dialog_rows[launcher.dialog_selected].action;

		launcher.dialog = _dialog_none;
		if (action == _action_ask_each_time)
		{
			config_launcher_mode_choose("ask");
			platform_log("launcher: the player picks a mode each time");
		}
		else if (action == _action_spv3_keep_files)
			platform_log("launcher: the player keeps the files that aren't SPV3's release's");
		else if (action == _action_spv3_replace_files)
		{
			/* (the install again from what was picked, this once writing
			over them) */
			platform_log("launcher: the player replaces the files that aren't SPV3's release's");
			spv3_installer_replace_others(1);
			import_file(launcher.import_path);
		}
		else if (action == _action_get_art || action == _action_open_banners)
			act(&launcher.dialog_rows[launcher.dialog_selected]);
		else if (action == _action_always_play)
		{
			mode_make_default(launcher.mode);
			platform_log("launcher: the player always plays %s", launcher.modes[launcher.mode].id);
			play();
		}
		else
			send_logs(action == _action_send_with_settings);
		break;
	}
	default:
		break;
	}
}

static void input_taken(int button);

/* what the screen shows, before an input: used_check compares it after */
struct used_state
{
	int screen, section, in_panel, selected, dialog;
	unsigned long changes;
};

static void used_state_read(struct used_state *state)
{
	/* (padding included: used_check compares the whole struct) */
	memset(state, 0, sizeof(*state));
	state->screen = launcher.screen;
	state->section = launcher.section;
	state->in_panel = launcher.in_panel;
	state->selected = launcher.selected;
	state->dialog = launcher.dialog;
	state->changes = config_changes();
}

static void used_check(const struct used_state *before)
{
	struct used_state after;

	used_state_read(&after);
	if (memcmp(before, &after, sizeof(after)) != 0)
		launcher.used = 1;
}

static void input(int button)
{
	struct used_state before;

	if (button == _button_none)
		return;
	used_state_read(&before);
	input_taken(button);
	/* (B, Escape and a right click only go back: what a player facing a
	window with no picture presses to get out, #1046) */
	if (button != _button_b)
		used_check(&before);
}

static void input_taken(int button)
{
	const struct row *row;
	if (launcher.dialog)
	{
		dialog_input(button);
		return;
	}
	build_rows();
	row = launcher.row_count ? &launcher.rows[launcher.selected] : NULL;
	if (launcher.screen != _screen_welcome && !launcher.in_panel)
	{
		switch (button)
		{
		case _button_up:
		case _button_previous:
			if (launcher.section > 0)
				open_section(launcher.section - 1);
			break;
		case _button_down:
		case _button_next:
			if (launcher.section + 1 < NUMBER_OF_SECTIONS)
				open_section(launcher.section + 1);
			break;
		case _button_a:
		case _button_right:
			if (launcher.section == _section_quit)
			{
				if (button == _button_a)
				{
					platform_log("launcher: quit");
					closing_from_setup();
					exit(EXIT_SUCCESS);
				}
				break;
			}
			launcher.in_panel = 1;
			break;
		default:
			break;
		}
		return;
	}
	if (launcher.screen == _screen_about)
	{
		switch (button)
		{
		case _button_up:
			about_input(&launcher.about, ABOUT_INPUT_UP);
			break;
		case _button_down:
			about_input(&launcher.about, ABOUT_INPUT_DOWN);
			break;
		case _button_a:
			about_input(&launcher.about, ABOUT_INPUT_A);
			break;
		case _button_b:
		case _button_left:
			if (!about_input(&launcher.about, ABOUT_INPUT_B))
				launcher.in_panel = 0;
			break;
		case _button_previous:
		case _button_next:
		{
			int section = launcher.section + (button == _button_next ? 1 : -1);

			if (section >= 0 && section < _section_quit)
				open_section(section);
			break;
		}
		default:
			break;
		}
		return;
	}
	/* (the shelf: its moves; A, B and X as Play's list has them) */
	if (launcher.screen == _screen_play && shelf_shown() && launcher.row_count &&
		(button == _button_up || button == _button_down || button == _button_left || button == _button_right))
	{
		int order[MAXIMUM_MODES];
		int place = shelf_move(launcher.selected, launcher.row_count, shelf_modes(order),
			button == _button_left ? -1 : button == _button_right ? 1 : 0,
			button == _button_up ? -1 : button == _button_down ? 1 : 0);

		if (place < 0)
			launcher.in_panel = 0;
		else if (place != launcher.selected)
		{
			launcher.selected = place;
			launcher.status[0] = '\0';
			/* (PLAY starts the title picked) */
			if (launcher.modes[launcher.rows[place].argument].installed)
				launcher.mode = launcher.rows[place].argument;
		}
		return;
	}
	switch (button)
	{
	case _button_up:
	case _button_down:
		if (button == _button_up ? launcher.selected > 0 : launcher.selected + 1 < launcher.row_count)
		{
			launcher.selected += button == _button_up ? -1 : 1;
			launcher.status[0] = '\0';
			/* (PLAY starts the mode last picked out) */
			if (launcher.rows[launcher.selected].action == _action_play_mode &&
				launcher.modes[launcher.rows[launcher.selected].argument].installed)
			{
				launcher.mode = launcher.rows[launcher.selected].argument;
			}
		}
		break;
	case _button_left:
	case _button_right:
		if (row && row->cycles)
			cycle(row, button == _button_left ? -1 : 1);
		else if (button == _button_left && launcher.screen != _screen_welcome && launcher.screen != _screen_family &&
			launcher.screen != _screen_map_list && !launcher_screen_vita_maps())
		{
			launcher.in_panel = 0;
		}
		break;
	case _button_previous:
	case _button_next:
		/* (Settings: its tabs) */
		if (launcher.screen == _screen_settings || launcher.screen == _screen_setting_keys)
		{
			open_tab((launcher.tab + (button == _button_next ? 1 : NUMBER_OF_TABS - 1)) % NUMBER_OF_TABS);
			break;
		}
		if (launcher.screen != _screen_welcome && launcher.screen != _screen_family &&
			launcher.screen != _screen_map_list && !launcher_screen_vita_maps())
		{
			int section = launcher.section + (button == _button_next ? 1 : -1);

			if (section >= 0 && section < _section_quit)
				open_section(section);
		}
		break;
	case _button_a:
#ifdef HALO_HALO2
		/* (the Vita guide's address: left and right change it, A takes it) */
		if (row && row->action == _action_vita_wizard_row && vita_wizard.screen == VW_SCREEN_WIFI_TYPE)
		{
			act(row);
			break;
		}
#endif
		if (row && row->cycles)
			cycle(row, 1);
		else
			act(row);
		break;
	case _button_b:
		back();
		break;
	case _button_x:
		if (launcher.screen == _screen_welcome || launcher.screen == _screen_maps)
		{
			scan();
			if (launcher.screen == _screen_welcome && xbox_maps_ready())
			{
				go_home();
				set_status(COLOR_GREEN, "Found your Xbox maps.");
			}
			else if (launcher.screen == _screen_welcome)
				set_status(COLOR_AMBER, "No Xbox maps yet. Put them in the maps folder, with ui.map.");
			else
				set_status(COLOR_GREEN, "Checked.");
		}
		else if (launcher.screen == _screen_play && row && row->action == _action_play_mode &&
			launcher.modes[row->argument].installed && launcher.installed_modes > 1)
		{
			mode_make_default(row->argument);
			set_status(COLOR_GREEN, "%s starts by default now. %s", launcher.modes[row->argument].title,
				reopen_hint());
		}
		else if (launcher.screen == _screen_family)
		{
			launcher.family_row = launcher.selected;
			family_scan(&launcher.families[launcher.family], 1);
			enter_screen(_screen_map_list);
		}
		break;
	case _button_y:
		if (launcher.screen == _screen_welcome)
			open_folder(launcher.root);
		else if (launcher.screen == _screen_play && shelf_shown() && shelf_can_fetch(row))
			shelf_art_question(row->argument);
		else if (launcher.screen == _screen_play && shelf_shown())
			shelf_open_banners(row ? row->argument : -1);
#ifdef HALO_GAME_BROWSER
		else if (launcher.screen == _screen_settings && row && row->action == _action_steamgriddb_key)
			shelf_key_forget();
#endif
		else if (launcher.screen == _screen_maps && row && row->action == _action_family)
		{
			char path[PATH_SIZE];

			root_path(launcher.families[row->argument].folder, path, sizeof(path));
			open_folder(path);
		}
		else if (row && row->action == _action_setting)
		{
			settings_row_reset(row->setting);
			if (settings_row_restart(row->setting))
				launcher.restart_needed = 1;
		}
		else if (row && row->action == _action_setting_key)
			settings_all_reset(row->key);
		else if (row && row->action == _action_open_path && row->argument == _port_folder_data)
			choose(_action_pick_folder);
		break;
	default:
		break;
	}
}

/* ---------- the window's events */

/* a point of the window (its units) in the layout */
static void layout_point(float x, float y, float *layout_x, float *layout_y)
{
	int points_width = 1, points_height = 1;
	float pixel_x, pixel_y, scale;

	SDL_GetWindowSize(platform_sdl_window(), &points_width, &points_height);
	pixel_x = x * (float)launcher.window_width / (float)(points_width > 0 ? points_width : 1);
	pixel_y = y * (float)launcher.window_height / (float)(points_height > 0 ? points_height : 1);
	scale = (float)launcher.picture_height / 480.0f;
	*layout_x = launcher.left + (pixel_x - (float)launcher.picture_x) / scale;
	*layout_y = (pixel_y - (float)(launcher.window_height - launcher.picture_y - launcher.picture_height)) / scale;
}

static const struct target *target_at(float x, float y)
{
	int index;

	for (index = launcher.target_count - 1; index >= 0; index--)
	{
		const struct target *target = &launcher.targets[index];

		if (x >= target->x0 && x < target->x1 && y >= target->y0 && y < target->y1)
		{
			/* (a dialog's up: only its own) */
			if (launcher.dialog && target->kind != _target_dialog_row && target->kind != _target_button)
				return NULL;
			return target;
		}
	}
	return NULL;
}

static void point_at_layout(float layout_x, float layout_y, int click);

static void point_at(float x, float y, int click)
{
	float layout_x, layout_y;

	layout_point(x, y, &layout_x, &layout_y);
	point_at_layout(layout_x, layout_y, click);
}

/* (a place of the layout, debug.launcher_test's click:<x>:<y> and point:<x>:<y>
too) */
static void point_at_layout(float layout_x, float layout_y, int click)
{
	const struct target *target;

	target = target_at(layout_x, layout_y);
	if (!target)
		return;
	switch (target->kind)
	{
	case _target_row:
		/* (the mouse over a row chooses it, as the menus' rows do, and goes
		into the panel; a click is its A) */
		if (launcher.screen != _screen_welcome)
			launcher.in_panel = 1;
		if (target->index != launcher.selected)
		{
			launcher.selected = target->index;
			launcher.status[0] = '\0';
		}
		/* (on a row's arrows: the left one's side of its value back, the
		right one's on) */
		if (click)
		{
			int step = ui_style_setting_arrow_step(target->arrow_left, target->arrow_middle, layout_x);

			input(step < 0 ? _button_left : step > 0 ? _button_right : _button_a);
		}
		break;
	case _target_section:
		if (click)
		{
			if (target->index != launcher.section)
				open_section(target->index);
			launcher.in_panel = 0;
			if (target->index == _section_quit)
				input(_button_a);
		}
		break;
	case _target_tab:
		if (click)
		{
			launcher.in_panel = 1;
			open_tab(target->index);
		}
		break;
	case _target_dialog_row:
		launcher.dialog_selected = target->index;
		if (click)
			input(_button_a);
		break;
	case _target_button:
		if (click)
			input(target->index);
		break;
	case _target_shelf_title:
		/* (a click picks the title; on the one picked, plays it) */
		if (!click)
			break;
		if (launcher.in_panel && target->index == launcher.selected)
		{
			input(_button_a);
			break;
		}
		{
			struct used_state before;

			used_state_read(&before);
			launcher.in_panel = 1;
			launcher.selected = target->index;
			launcher.status[0] = '\0';
			if (target->index < launcher.row_count &&
				launcher.modes[launcher.rows[target->index].argument].installed)
			{
				launcher.mode = launcher.rows[target->index].argument;
			}
			used_check(&before);
		}
		break;
	case _target_shelf_play:
		if (click)
		{
			launcher.in_panel = 1;
			input(_button_a);
		}
		break;
	}
}

static int key_button(SDL_Scancode scancode)
{
	switch (scancode)
	{
	case SDL_SCANCODE_UP: case SDL_SCANCODE_W: return _button_up;
	case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: return _button_down;
	case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: return _button_left;
	case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: return _button_right;
	case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: return _button_a;
	case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: return _button_b;
	case SDL_SCANCODE_E: return _button_x;
	case SDL_SCANCODE_TAB: return _button_y;
	case SDL_SCANCODE_Q: case SDL_SCANCODE_PAGEUP: return _button_previous;
	case SDL_SCANCODE_C: case SDL_SCANCODE_PAGEDOWN: return _button_next;
	default: return _button_none;
	}
}

static int pad_button(int button)
{
	switch (button)
	{
	case SDL_GAMEPAD_BUTTON_DPAD_UP: return _button_up;
	case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return _button_down;
	case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return _button_left;
	case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return _button_right;
	case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START: return _button_a;
	case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: return _button_b;
	case SDL_GAMEPAD_BUTTON_WEST: return _button_x;
	case SDL_GAMEPAD_BUTTON_NORTH: return _button_y;
	case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return _button_previous;
	case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return _button_next;
	default: return _button_none;
	}
}

/* a held direction repeats (keys repeat by themselves) */
static void hold(int button)
{
	launcher.held_button = button >= _button_up && button <= _button_right ? button : _button_none;
	launcher.held_next = SDL_GetTicks() + 400;
}

static void events(void)
{
	SDL_Event event;

	while (SDL_PollEvent(&event))
	{
		switch (event.type)
		{
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			closing_from_setup();
			platform_exit_window_closed();
			break;
		case SDL_EVENT_WINDOW_FOCUS_GAINED:
			if (launcher.shelf_art_stale)
			{
				launcher.shelf_art_stale = 0;
				shelf_art_again();
			}
			break;
		case SDL_EVENT_KEY_DOWN:
		{
			int button = key_button(event.key.scancode);

			platform_input_scheme_used(NULL);
#ifdef HALO_HALO2
			/* (the Vita guide's address screen: digits, the dot and Backspace are typed, Backspace not B there) */
			if (launcher.screen == _screen_vita_wizard && !launcher.dialog && vita_wizard.screen == VW_SCREEN_WIFI_TYPE)
			{
				SDL_Keycode key = event.key.key;
				int typed = (key >= SDLK_0 && key <= SDLK_9) || key == SDLK_PERIOD ? (int)key :
					key >= SDLK_KP_1 && key <= SDLK_KP_9 ? '1' + (int)(key - SDLK_KP_1) : key == SDLK_KP_0 ? '0' :
					key == SDLK_KP_PERIOD ? '.' : key == SDLK_BACKSPACE ? 8 : 0;

				if (typed)
				{
					vita_wizard_page_typed(typed);
					break;
				}
			}
#endif
			/* (a key held repeats a direction, nothing else) */
			if (!event.key.repeat || (button >= _button_up && button <= _button_right))
				input(button);
			break;
		}
		case SDL_EVENT_GAMEPAD_ADDED:
			SDL_OpenGamepad(event.gdevice.which);
			break;
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		{
			int button = pad_button(event.gbutton.button);

			platform_input_scheme_used(SDL_GetGamepadFromID(event.gbutton.which));
			input(button);
			hold(button);
			break;
		}
		case SDL_EVENT_GAMEPAD_BUTTON_UP:
			if (pad_button(event.gbutton.button) == launcher.held_button)
				launcher.held_button = _button_none;
			break;
		case SDL_EVENT_GAMEPAD_AXIS_MOTION:
			if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY || event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX)
			{
				int vertical = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
				int direction = event.gaxis.value > 20000 ? (vertical ? _button_down : _button_right) :
					event.gaxis.value < -20000 ? (vertical ? _button_up : _button_left) : _button_none;

				if (direction != _button_none && direction != launcher.stick_direction)
				{
					platform_input_scheme_used(SDL_GetGamepadFromID(event.gaxis.which));
					input(direction);
					hold(direction);
				}
				else if (direction == _button_none && (launcher.stick_direction == (vertical ? _button_up : _button_left) ||
					launcher.stick_direction == (vertical ? _button_down : _button_right)))
				{
					if (launcher.held_button == launcher.stick_direction)
						launcher.held_button = _button_none;
				}
				else
					break;
				launcher.stick_direction = direction;
			}
			break;
		case SDL_EVENT_MOUSE_MOTION:
			if (fabsf(event.motion.xrel) + fabsf(event.motion.yrel) > 2.0f)
				platform_input_scheme_used(NULL);
			point_at(event.motion.x, event.motion.y, 0);
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			platform_input_scheme_used(NULL);
			if (event.button.button == SDL_BUTTON_LEFT)
			{
				struct used_state before;

				used_state_read(&before);
				point_at(event.button.x, event.button.y, 1);
				used_check(&before);
			}
			else if (event.button.button == SDL_BUTTON_RIGHT)
				input(_button_b);
			break;
		case SDL_EVENT_MOUSE_WHEEL:
			if (event.wheel.y > 0.0f)
				input(_button_up);
			else if (event.wheel.y < 0.0f)
				input(_button_down);
			break;
		case SDL_EVENT_DROP_FILE:
			/* a disc image or installer dropped on the window: added, as
			if picked (an invite link, macOS's way of opening one, is the
			game's: it waits for PLAY) */
			if (event.drop.data && strncmp(event.drop.data, "halo://", 7) && !launcher.dialog)
				import_file(event.drop.data);
			break;
		default:
			break;
		}
	}
	if (launcher.held_button && SDL_GetTicks() >= launcher.held_next)
	{
		input(launcher.held_button);
		launcher.held_next = SDL_GetTicks() + 90;
	}
}

/* ---------- the Shadowrun prototype's maps (port/common/modes/shadowrun/game/shadowrun_mode.c)

Its three sets, each in a folder of its own in the data root's game folders:
assets_shadowrun (the 2004 build), assets_shadowrun_2005 and
assets_shadowrun_r6 (Halo Classic Hub's RNA Yard R6). The player picks a
folder of their own copy; each .map in it (or in its maps folder) whose
SHA-256 is one of the known files below is copied into its set's maps
folder. Nothing else is read or changed, and no file of the game ships. */

struct shadowrun_known_map
{
	const char *folder;
	const char *file;
	const char *sha256;
};

static const struct shadowrun_known_map shadowrun_known_maps[] =
{
	{ "assets_shadowrun", "ui.map", "d689ab699a887e2ca6f22f07c6cf26045b243ac03741543f6575dd9df01f4ab8" },
	{ "assets_shadowrun", "beavercreek.map", "2508c2443e20acaa58e464552bd7d6c783455f46a9981dc700c8337aab68703c" },
	{ "assets_shadowrun", "bloodgulch.map", "63e5e63ff77ad25bf0d35efeb6e88d0e34480b730f4f41cf4e213c16c605d574" },
	{ "assets_shadowrun", "boardingaction.map", "da706466fab6caa7097f4403c9bc824bc83c5ac5ce5344f2dc9aed2ad3f2be1f" },
	{ "assets_shadowrun", "carousel.map", "7f9da01964c7ddd0f77c1cc5d5db20ca30409bc60915ff0ffb805bbf21ef30bb" },
	{ "assets_shadowrun", "chillout.map", "ef981768a3483a3e92e28800bf587ed05f70fa217c44d051e52ef5199235e050" },
	{ "assets_shadowrun", "damnation.map", "08a986c5e50757c862c0a2530fd06d3e32f8358ecbcfbb44dfa14de70fdf6d88" },
	{ "assets_shadowrun", "hangemhigh.map", "09a06b7232f6b1a4a1d29de8a64bfe251677547b8db8c85199703cac24a12396" },
	{ "assets_shadowrun", "longest.map", "20159c6325a7081d83af2927930ccc8f4b41538b5a1a1c9cd1d667b5950382fb" },
	{ "assets_shadowrun", "prisoner.map", "64e220975d8025c7b69ea601981c41521a5cf8718687c1359b337d09f48c9564" },
	{ "assets_shadowrun", "putput.map", "1630515ea81cafad92594c857897827376706203a14ebb086fbda499c4f4b9d4" },
	{ "assets_shadowrun", "ratrace.map", "9bb912b17821601254587802fb11379375ef1671b8ed69799a0ce11eef225a52" },
	{ "assets_shadowrun", "sidewinder.map", "88f22bf0fa3ee1939d3644d1336563b23d2f57ceeac4507d4e4b14f95abed498" },
	{ "assets_shadowrun", "sp2.map", "b7ada6ff6c1ee6bc3b968bad91f5dc5d07c632a6fb37fc40a41bf86536713544" },
	{ "assets_shadowrun", "wizard.map", "ce111ae4aa7165c6fb98fae6bc4a54e9bc0d99033d109e5df1a0330281157e0c" },
	{ "assets_shadowrun_2005", "ui.map", "5602023d0e50a8bc8e88ec22623d199584c2b813fd9f962cf096b282b98896a3" },
	{ "assets_shadowrun_2005", "missionlet.map", "6a106a6cb7033d479862bbc2016a94866e45000c531b004bf1f0ac3ab93bff2a" },
	{ "assets_shadowrun_r6", "ui.map", "1b24280add230ca9826fa1ba20489eb67cdf49cb2c563ab71a0c36872ced3deb" },
	{ "assets_shadowrun_r6", "carousel.map", "0a3e1e032eae607dcd8339406ceab13dd79cc28c380fd63bbcb3f905acb56dfb" },
	{ "assets_shadowrun_r6", "missionlet.map", "6a106a6cb7033d479862bbc2016a94866e45000c531b004bf1f0ac3ab93bff2a" },
};

/* a file's SHA-256 in hexadecimal; 0 when it can't be read */
static int shadowrun_file_sha256(const char *path, char hex[CONTENT_SHA256_SIZE * 2 + 1])
{
	static unsigned char buffer[1 << 16];
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	SDL_IOStream *stream = SDL_IOFromFile(path, "rb");
	size_t read, index;

	if (!stream)
		return 0;
	content_sha256_begin(&context);
	while ((read = SDL_ReadIO(stream, buffer, sizeof(buffer))) > 0)
		content_sha256_add(&context, buffer, read);
	SDL_CloseIO(stream);
	content_sha256_end(&context, digest);
	for (index = 0; index < CONTENT_SHA256_SIZE; index++)
		snprintf(hex + index * 2, 3, "%02x", digest[index]);
	return 1;
}

/* the maps of a picked folder (or of its maps folder) copied into their
sets' folders: what was added, as the status says */
static void shadowrun_maps_picked(const char *picked)
{
	char folder[PATH_SIZE], on_disk[256];
	char **files;
	int count = 0, index, added = 0, already = 0, unknown = 0, failed = 0;
	int sets[3] = { 0, 0, 0 };
	const char *set = NULL;

	snprintf(folder, sizeof(folder), "%s", picked);
	if (posix_find_entry_case_insensitive(picked, "maps", on_disk, sizeof(on_disk)))
		snprintf(folder, sizeof(folder), "%s/%s", picked, on_disk);
	files = SDL_GlobDirectory(folder, "*.map", SDL_GLOB_CASEINSENSITIVE, &count);
	/* (the set is its ui.map's: a map two sets share, as 2005's
	missionlet is R6's, goes only into the picked one's) */
	if (posix_find_entry_case_insensitive(folder, "ui.map", on_disk, sizeof(on_disk)))
	{
		char source[PATH_SIZE + 256], hex[CONTENT_SHA256_SIZE * 2 + 1];
		size_t known;

		snprintf(source, sizeof(source), "%s/%s", folder, on_disk);
		for (known = 0; shadowrun_file_sha256(source, hex) &&
			known < sizeof(shadowrun_known_maps) / sizeof(shadowrun_known_maps[0]); known++)
		{
			if (!strcmp(shadowrun_known_maps[known].file, "ui.map") && !strcmp(shadowrun_known_maps[known].sha256, hex))
			{
				set = shadowrun_known_maps[known].folder;
				break;
			}
		}
	}
	for (index = 0; files && index < count; index++)
	{
		char source[PATH_SIZE + 256], hex[CONTENT_SHA256_SIZE * 2 + 1];
		size_t known;
		int matched = 0;

		snprintf(source, sizeof(source), "%s/%s", folder, files[index]);
		if (!shadowrun_file_sha256(source, hex))
		{
			failed++;
			continue;
		}
		for (known = 0; known < sizeof(shadowrun_known_maps) / sizeof(shadowrun_known_maps[0]); known++)
		{
			const struct shadowrun_known_map *map = &shadowrun_known_maps[known];
			char maps[PATH_SIZE], target[PATH_SIZE + 64], existing[CONTENT_SHA256_SIZE * 2 + 1];

			if (strcmp(map->sha256, hex) || SDL_strcasecmp(map->file, files[index]) || (set && strcmp(set, map->folder)))
				continue;
			matched = 1;
			snprintf(maps, sizeof(maps), "%s/%s/maps", launcher.root, map->folder);
			snprintf(target, sizeof(target), "%s/%s", maps, map->file);
			if (shadowrun_file_sha256(target, existing) && !strcmp(existing, hex))
			{
				already++;
				continue;
			}
			make_directories(maps);
			if (SDL_CopyFile(source, target))
			{
				added++;
				sets[!strcmp(map->folder, "assets_shadowrun") ? 0 : !strcmp(map->folder, "assets_shadowrun_2005") ? 1 : 2] = 1;
			}
			else
				failed++;
		}
		if (!matched)
			unknown++;
	}
	SDL_free(files);
	platform_log("launcher: Shadowrun maps: %d added, %d already there, %d not known, %d failed", added, already,
		unknown, failed);
	if (failed)
		message("SOME MAPS DIDN'T COPY", COLOR_WHITE, "Some maps couldn't be read or copied. Check the folder and try again.");
	else if (!added && !already)
		message("NO SHADOWRUN MAPS THERE", COLOR_WHITE,
			"No map in that folder is one we know. Pick the maps folder of the 2004, 2005 or R6 build.");
	else
	{
		scan();
		set_status(COLOR_GREEN, "Added %d Shadowrun map%s%s%s%s.%s", added, added == 1 ? "" : "s",
			sets[0] ? " (2004)" : "", sets[1] ? " (2005)" : "", sets[2] ? " (R6)" : "",
			already ? " Some were there already." : "");
	}
}

/* ---------- the dialogs' work */

static void poll_work(void)
{
	if (launcher.dialog == _dialog_picking && SDL_GetAtomicInt(&current_chooser()->done))
	{
		struct chooser *chooser = current_chooser();

		launcher.dialog = _dialog_none;
		if (!chooser->path[0])
			return;
		if (launcher.chooser_purpose == _action_pick_folder)
			folder_picked(chooser->path);
#ifdef HALO_HALO2
		else if (launcher.chooser_purpose == _action_vita_wizard_row)
		{
			vita_wizard_page_picked(vita_wizard.pick, chooser->path);
			vita_wizard_status();
		}
		else if (launcher.chooser_purpose == _action_vita_maps_folder)
		{
			snprintf(vita_maps.folder, sizeof(vita_maps.folder), "%s", chooser->path);
			set_status(COLOR_GREEN, "The Vita's levels go in %s now.", vita_maps.folder);
		}
#endif
		else if (launcher.chooser_purpose == _action_add_shadowrun)
			shadowrun_maps_picked(chooser->path);
		else
			import_file(chooser->path);
		return;
	}
	if (launcher.dialog == _dialog_import)
	{
		BOOL succeeded = FALSE;
		char error[512];

		if (platform_import_poll(launcher.import_file, sizeof(launcher.import_file), &launcher.import_done,
			&launcher.import_total, &succeeded, error, sizeof(error)))
		{
			import_finished(succeeded, error);
		}
		return;
	}
	if (launcher.dialog == _dialog_sending)
	{
		int state = log_send_poll(NULL, 0, NULL, 0);

		if (state == LOG_SEND_SENT || state == LOG_SEND_FAILED)
			upload_finished(state);
	}
#ifdef HALO_HALO2
	/* (MAKE VITA MAPS: its maker's progress) */
	vita_maps_poll();
	/* (the Vita guide: its maker and its worker; a dialog or a disc image it asks for) */
	if (launcher.screen == _screen_vita_wizard && !launcher.dialog)
	{
		const char *sentence = "";
		char image[PATH_SIZE];
		int pick;

		vita_wizard_page_poll();
		if ((pick = vita_wizard_page_wants_pick(&sentence)) != 0)
		{
			vita_wizard.pick = pick;
			choose(_action_vita_wizard_row);
			if (launcher.dialog == _dialog_picking)
				snprintf(launcher.dialog_text, sizeof(launcher.dialog_text), "%s", sentence);
		}
		else if (vita_wizard_page_wants_import(image, sizeof(image)))
		{
			vita_wizard.importing = 1;
			import_file(image);
			if (launcher.dialog != _dialog_import)
				vita_wizard.importing = 0;
		}
	}
#endif
	/* (an update begun on UPDATES, once it is ready: put in place, and the
	game restarts) */
	updater_install_restart();
}

/* ---------- debug.launcher_test: scripted input and screenshots, for the
showcase and for checking the layout at sizes (comma-separated steps: up,
down, left, right, a, b, x, y, lb, rb; shot:<name> into
debug.screenshot_directory; size:<width>x<height>; wait:<ms>; pick:<file>
and folder:<folder>, the answer of the file dialog open; click:<x>:<y>
and point:<x>:<y>, the mouse's click or move at a place of the layout;
quit) */

static void screenshot(const char *name)
{
	const char *directory = config_string("debug.screenshot_directory");
	unsigned char header[54] = { 'B', 'M' };
	unsigned long size = (unsigned long)launcher.window_width * (unsigned long)launcher.window_height * 4;
	unsigned char *pixels;
	char path[PATH_SIZE];
	FILE *file;
	unsigned long index;

	if (!*directory || !size)
		return;
	pixels = malloc(size);
	if (!pixels)
		return;
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glReadPixels(0, 0, launcher.window_width, launcher.window_height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
	for (index = 0; index < size / 4; index++)
		pixels[index * 4 + 3] = 0xFF;
	snprintf(path, sizeof(path), "%s/%s.bmp", directory, name);
	file = fopen(path, "wb");
	if (file)
	{
		*(unsigned int *)(header + 2) = (unsigned int)(54 + size);
		*(unsigned int *)(header + 10) = 54;
		*(unsigned int *)(header + 14) = 40;
		*(int *)(header + 18) = launcher.window_width;
		*(int *)(header + 22) = launcher.window_height;
		*(unsigned short *)(header + 26) = 1;
		*(unsigned short *)(header + 28) = 32;
		*(unsigned int *)(header + 34) = (unsigned int)size;
		fwrite(header, 1, sizeof(header), file);
		fwrite(pixels, 1, size, file);
		fclose(file);
	}
	free(pixels);
}

static void script_step(void)
{
	static const struct
	{
		const char *word;
		int button;
	} words[] =
	{
		{ "up", _button_up }, { "down", _button_down }, { "left", _button_left }, { "right", _button_right },
		{ "a", _button_a }, { "b", _button_b }, { "x", _button_x }, { "y", _button_y },
		{ "lb", _button_previous }, { "rb", _button_next },
	};
	char step[512];
	size_t length, index;
	Uint64 now = SDL_GetTicks();

	if (!launcher.script_cursor || !*launcher.script_cursor || now < launcher.script_next)
		return;
	length = strcspn(launcher.script_cursor, ",");
	snprintf(step, sizeof(step), "%.*s", (int)length, launcher.script_cursor);
	launcher.script_cursor += length + (launcher.script_cursor[length] == ',');
	launcher.script_next = now + 350;
	for (index = 0; index < sizeof(words) / sizeof(*words); index++)
	{
		if (!strcmp(step, words[index].word))
		{
			input(words[index].button);
			return;
		}
	}
	if (!strncmp(step, "shot:", 5))
		snprintf(launcher.screenshot, sizeof(launcher.screenshot), "%s", step + 5);
	else if (!strncmp(step, "size:", 5))
	{
		int width = atoi(step + 5);
		const char *by = strchr(step + 5, 'x');

		if (width > 0 && by)
			SDL_SetWindowSize(platform_sdl_window(), width, atoi(by + 1));
		launcher.script_next = now + 900;
	}
	else if (!strncmp(step, "wait:", 5))
		launcher.script_next = now + (Uint64)atoi(step + 5);
#ifdef HALO_HALO2
	/* (the Vita guide's: vita, the guide opened; type:<text>, keys typed on its address screen, '<' Backspace; row:<the start of a row's
	label>, that row pressed; screen:<number>, a wait until that screen of the guide's is shown) */
	else if (!strncmp(step, "type:", 5))
	{
		for (index = 5; step[index]; index++)
			vita_wizard_page_typed(step[index] == '<' ? 8 : step[index]);
	}
	else if (!strcmp(step, "vita"))
	{
		struct row opener;

		memset(&opener, 0, sizeof(opener));
		opener.action = _action_vita_wizard;
		launcher.section = _section_maps;
		launcher.in_panel = 1;
		enter_screen(_screen_maps);
		act(&opener);
	}
	else if (!strncmp(step, "row:", 4))
	{
		build_rows();
		for (index = 0; index < (size_t)launcher.row_count; index++)
		{
			if (!strncmp(launcher.rows[index].label, step + 4, strlen(step + 4)))
			{
				launcher.in_panel = 1;
				launcher.selected = (int)index;
				input(_button_a);
				break;
			}
		}
		if (index == (size_t)launcher.row_count)
			platform_log("launcher: debug.launcher_test: no row %s", step + 4);
	}
	else if (!strncmp(step, "screen:", 7))
	{
		if (launcher.screen != _screen_vita_wizard || vita_wizard.screen != atoi(step + 7))
			launcher.script_cursor -= length + (launcher.script_cursor[-1] == ',');
	}
#endif
	else if ((!strncmp(step, "pick:", 5) || !strncmp(step, "folder:", 7)) && launcher.dialog == _dialog_picking)
	{
		snprintf(current_chooser()->path, sizeof(current_chooser()->path), "%s", strchr(step, ':') + 1);
		SDL_SetAtomicInt(&current_chooser()->done, 1);
	}
	else if (!strncmp(step, "click:", 6) && strchr(step + 6, ':'))
		point_at_layout((float)atof(step + 6), (float)atof(strchr(step + 6, ':') + 1), 1);
	else if (!strncmp(step, "point:", 6) && strchr(step + 6, ':'))
		point_at_layout((float)atof(step + 6), (float)atof(strchr(step + 6, ':') + 1), 0);
	else if (!strcmp(step, "quit"))
	{
		platform_log("launcher: debug.launcher_test is done");
		exit(EXIT_SUCCESS);
	}
}

/* ---------- the loop */

static void frame(void)
{
	int width, height;

	platform_video_drawable_size(&width, &height);
	if (width <= 0 || height <= 0)
	{
		SDL_Delay(16);
		return;
	}
	launcher.window_width = width;
	launcher.window_height = height;
	/* (a window narrower than 4:3 shows the 4:3 layout across its width,
	centered) */
	launcher.picture_x = 0;
	launcher.picture_width = width;
	launcher.picture_height = height;
	launcher.picture_y = 0;
	if (width * 3 < height * 4)
	{
		launcher.picture_height = width * 3 / 4;
		launcher.picture_y = (height - launcher.picture_height) / 2;
	}
	{
		float layout = 480.0f * (float)launcher.picture_width / (float)launcher.picture_height;

		launcher.left = 320.0f - layout * 0.5f;
		launcher.right = 320.0f + layout * 0.5f;
	}
	draw();
#ifdef HALO_BGFX
	if (xgpu_bgfx)
	{
		char path[PATH_SIZE] = "";

		if (launcher.screenshot[0] && *config_string("debug.screenshot_directory"))
			snprintf(path, sizeof(path), "%s/%s.bmp", config_string("debug.screenshot_directory"), launcher.screenshot);
		launcher.screenshot[0] = '\0';
		/* (bgfx that does not start, a blocklisted Vulkan driver say:
		OpenGL, once, rather than trying again each frame) */
		if (!xgpu_bgfx_launcher_frame(ui_style_color(UI_COLOR_CLEAR), launcher.picture_x, launcher.picture_y,
			launcher.picture_width, launcher.picture_height, path))
			platform_video_reopen_for_gl();
		return;
	}
#endif
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glViewport(0, 0, width, height);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	{
		unsigned int clear = ui_style_color(UI_COLOR_CLEAR);

		glClearColor((float)(clear >> 24) / 255.0f, (float)(clear >> 16 & 0xFF) / 255.0f,
			(float)(clear >> 8 & 0xFF) / 255.0f, 1.0f);
	}
	glClear(GL_COLOR_BUFFER_BIT);
	ui_overlay_present(launcher.picture_x, launcher.picture_y, launcher.picture_width, launcher.picture_height, width,
		height);
	/* (the window is opaque, as the game's frames: d3d8_gl.c's Present) */
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (launcher.screenshot[0])
	{
		screenshot(launcher.screenshot);
		launcher.screenshot[0] = '\0';
	}
	platform_video_swap();
}

static void run(void)
{
	Uint64 last = SDL_GetTicks();

	launcher.shown = 1;
	launcher.done = 0;
	snprintf(launcher.script, sizeof(launcher.script), "%s", config_string("debug.launcher_test"));
	launcher.script_cursor = launcher.script;
	launcher.script_next = SDL_GetTicks() + 700;
	platform_mouse_capture(FALSE);
	SDL_ShowCursor();
	scan();
	modes_find();
	if (launcher.mode < 0 || launcher.mode >= launcher.mode_count || !launcher.modes[launcher.mode].installed)
		launcher.mode = mode_default();
	while (!launcher.done)
	{
		Uint64 now;

		events();
		script_step();
		poll_work();
		if (launcher.done)
			break;
		frame();
		/* (at most about 120 frames a second: a static screen) */
		now = SDL_GetTicks();
		if (now - last < 8)
			SDL_Delay((Uint32)(8 - (now - last)));
		last = SDL_GetTicks();
	}
	platform_mouse_capture(TRUE);
}

/* whether the window can be drawn in yet: with the bgfx renderer, only once
the game's memory is up (launcher_at_start, from the device's start), as
bgfx starts with the device's state; the first start's Welcome comes before
that, and keeps the message boxes there */
static int drawable(int early)
{
#ifdef HALO_BGFX
	return !early || !platform_bgfx_chosen();
#else
	(void)early;
	return 1;
#endif
}

int launcher_welcome(char *destination, unsigned long size)
{
	/* (with the bgfx renderer, not before the device: launcher_at_start
	opens then, on Maps - marked shown here, it never did, and the game
	started with no maps at all) */
	if (!drawable(1) || !platform_video_initialize(640, 480))
		return 0;
	/* (the window's own launcher_at_start: not again) */
	launcher.shown = 1;
	platform_log("launcher: no Xbox maps yet: Welcome");
	memset(&launcher.families, 0, sizeof(launcher.families));
	launcher.welcome = 1;
	launcher.destination = destination;
	launcher.destination_size = size;
	set_root(destination);
	launcher.screen = _screen_welcome;
	launcher.selected = 0;
	launcher.scroll = 0;
	launcher.in_panel = 1;
	run();
	launcher.welcome = 0;
	launcher.destination = NULL;
	return xbox_maps_ready();
}

void launcher_open_on_maps(void)
{
	launcher.open_on_maps = 1;
}

void launcher_open_on_maps_saying(const char *status)
{
	launcher.open_on_maps = 1;
	snprintf(launcher.open_on_maps_status, sizeof(launcher.open_on_maps_status), "%s", status ? status : "");
}

/* the command line: --setup, --play, --mode <id> (or --mode=<id>), and
whether it joins a game (an invite) */
static void command_line(int *setup, int *play, char *mode, size_t mode_size, int *joining)
{
	char argument[512];
	int index;

	*setup = *play = *joining = 0;
	mode[0] = '\0';
	for (index = 1; posix_command_line_argument(index, argument, sizeof(argument)); index++)
	{
		if (!strcmp(argument, "--setup"))
			*setup = 1;
		else if (!strcmp(argument, "--play"))
			*play = 1;
		else if (!strncmp(argument, "--mode=", 7))
			snprintf(mode, mode_size, "%s", argument + 7);
		else if (!strcmp(argument, "--mode"))
		{
			if (posix_command_line_argument(index + 1, argument, sizeof(argument)))
			{
				snprintf(mode, mode_size, "%s", argument);
				index++;
			}
		}
		/* (Discord's discord-<application>:// starts the game for a Join,
		which comes once it is up: p2p_discord.c) */
		else if (!SDL_strncasecmp(argument, "halo://", 7) || !SDL_strncasecmp(argument, "discord-", 8) ||
			strstr(argument, "connect"))
			*joining = 1;
	}
}

/* whether the setup screen may open at start by itself (the mode question,
launcher.show_at_start, "ask each time"): not under gamescope, the Steam
Deck's Game Mode, where it opens only when asked for (Back held, --setup,
SETUP in the menus) or set to (start_open_reasons) */
static int launcher_opens_by_itself(void)
{
	return !updater_gamescope();
}

/* the reasons the setup screen opens at start by itself (START_*), of
those that hold: all of them where it may (by_itself), else under gamescope
only what the player set - launcher.show_at_start "always", or "ask each
time" picked (asks_chosen) -, not the mode question nor "ask each time" as
it is before anything is picked: a plain Game Mode start plays the default,
as since 0.9.1 (#1027). (Plain C: tools/test_launcher_start.py runs it) */
enum
{
	START_ALWAYS = 1,
	START_ASKED = 2,
	START_ASKS = 4,
};

static int start_open_reasons(int reasons, int by_itself, int asks_chosen)
{
	if (by_itself)
		return reasons;
	return reasons & (START_ALWAYS | (asks_chosen ? START_ASKS : 0));
}

/* whether the game runs where Steam Input brings its controllers, which can
take a moment or two to show them: gamescope (the Steam Deck's Game Mode)
or the Deck's Desktop Mode (SteamDeck). Not a desktop's Steam
(SteamAppId alone), where a player with no controller would wait each
start */
static int launcher_started_by_steam(void)
{
	const char *deck = getenv("SteamDeck");

	return updater_gamescope() || (deck && deck[0] && strcmp(deck, "0"));
}

/* how long held_at_start waits for a held button: a pad's first report,
and where the system can't say, the window's keyboard focus, take a moment
(shift_unknown: posix_shift_key_held can't say). Under Steam, until a pad
shows up (Steam Input's, up to 2 s) and then its first report; elsewhere
no wait at all with no pad, as the desktop's start is not slowed */
#define HELD_WAIT_FOR_A_PAD_UNDER_STEAM_MS 2000
#define HELD_WAIT_FOR_A_REPORT_MS 120
#define HELD_WAIT_FOR_THE_KEYBOARD_MS 250

static Uint64 held_wait(int steam, int pads, int shift_unknown)
{
	if (!pads && steam)
		return HELD_WAIT_FOR_A_PAD_UNDER_STEAM_MS;
	if (!pads && !shift_unknown)
		return 0;
	return shift_unknown ? HELD_WAIT_FOR_THE_KEYBOARD_MS : HELD_WAIT_FOR_A_REPORT_MS;
}

/* Shift, or a controller's Back (View), held as the game starts */
static int held_at_start(void)
{
	int shift = posix_shift_key_held();
	int steam = launcher_started_by_steam();
	SDL_JoystickID *pads;
	int count = 0, index, held = shift > 0, had_pads;
	Uint64 started = SDL_GetTicks(), now, until;

	if (held)
		return 1;
	pads = SDL_GetGamepads(&count);
	for (index = 0; pads && index < count; index++)
		SDL_OpenGamepad(pads[index]);
	SDL_free(pads);
	had_pads = count > 0;
	until = SDL_GetTicks() + held_wait(steam, count, shift < 0);
	if (until <= SDL_GetTicks() && !count && shift >= 0)
		return 0;
	while (!held && SDL_GetTicks() < until)
	{
		SDL_PumpEvents();
		SDL_UpdateGamepads();
		pads = SDL_GetGamepads(&count);
		for (index = 0; pads && index < count; index++)
		{
			/* (one that showed up as it waited: opened, and its first
			report waited for) */
			SDL_Gamepad *gamepad = SDL_GetGamepadFromID(pads[index]);

			if (!gamepad)
				gamepad = SDL_OpenGamepad(pads[index]);
			if (gamepad && SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_BACK))
				held = 1;
		}
		SDL_free(pads);
		if (count && !had_pads)
		{
			had_pads = 1;
			now = SDL_GetTicks();
			if (now + HELD_WAIT_FOR_A_REPORT_MS < until)
				until = now + HELD_WAIT_FOR_A_REPORT_MS;
			platform_log("launcher: a controller showed up %llu ms into the start",
				(unsigned long long)(now - started));
		}
		if (shift < 0 && (SDL_GetModState() & SDL_KMOD_SHIFT))
			held = 1;
		SDL_Delay(10);
	}
	return held;
}

/* the question, once a second mode is installed: be asked each time, or
always play the one the player has now */
static void mode_question(void)
{
	launcher.dialog = _dialog_mode_question;
	launcher.dialog_selected = 0;
	snprintf(launcher.dialog_title, sizeof(launcher.dialog_title), "HOW DO YOU WANT TO PLAY?");
	snprintf(launcher.dialog_text, sizeof(launcher.dialog_text),
		"%s", reopen_hint());
	launcher.dialog_text_color = COLOR_WHITE;
	launcher.dialog_row_count = 2;
	memset(launcher.dialog_rows, 0, sizeof(launcher.dialog_rows));
	launcher.dialog_rows[0].action = _action_ask_each_time;
	snprintf(launcher.dialog_rows[0].label, sizeof(launcher.dialog_rows[0].label), "ASK EACH TIME");
	launcher.dialog_rows[1].action = _action_always_play;
	snprintf(launcher.dialog_rows[1].label, sizeof(launcher.dialog_rows[1].label), "ALWAYS PLAY %s",
		launcher.modes[launcher.mode].name);
}

/* an unwatched run's --mode (a test's, platform_run_is_unwatched): played
as a watched run plays it, with no setup screen; one that isn't here, or
that needs the game started again, said in the log and left (#4602) */
static void mode_for_unwatched_run(void)
{
	int setup, play_now, joining, index;
	char mode[64];

	command_line(&setup, &play_now, mode, sizeof(mode), &joining);
	if (!mode[0])
		return;
	set_root(platform_data_root());
	modes_find();
	index = mode_find(mode);
	if (index < 0 || !launcher.modes[index].installed)
	{
		platform_log("launcher: --mode %s: no such mode here; playing the default (an unwatched run)", mode);
		return;
	}
	mode_apply(index, 1);
	if (mode_restart_needed)
		platform_log("launcher: --mode %s needs the game started again, which an unwatched run doesn't do; "
			"use HALO_PACK_MENUS=%s", mode, launcher.modes[index].id);
}

void launcher_at_start(void)
{
	int setup, play_now, joining, open = 0, question = 0;
	char mode[64], picked_why[512] = "";
	const char *because = "";

	if (launcher.shown || !drawable(0))
		return;
	if (platform_run_is_unwatched())
	{
		mode_for_unwatched_run();
		return;
	}
	command_line(&setup, &play_now, mode, sizeof(mode), &joining);
	set_root(platform_data_root());
#ifdef HALO_HALO2
	title_rows_move_default();
#endif
	modes_find();
#ifdef HALO_VITA_SETUP_TOOL
	/* Warthog Vita Setup: SET UP YOUR VITA opened at once, and the tool closed when it is left - never a game */
	{
		struct row opener;

		(void)setup, (void)play_now, (void)joining, (void)open, (void)question, (void)because, (void)picked_why;
		platform_log("launcher: Warthog Vita Setup: SET UP YOUR VITA");
		memset(&opener, 0, sizeof(opener));
		opener.action = _action_vita_wizard;
		launcher.welcome = 0;
		launcher.section = _section_maps;
		launcher.in_panel = 1;
		enter_screen(_screen_maps);
		act(&opener);
		if (launcher.screen != _screen_vita_wizard)
		{
			platform_log("launcher: Warthog Vita Setup: the page couldn't open");
			SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Warthog Vita Setup",
				"The Vita page couldn't open. Close Warthog Vita Setup and try again.", NULL);
			platform_release_window();
			exit(EXIT_FAILURE);
		}
		run();
		platform_log("launcher: Warthog Vita Setup closed");
		platform_release_window();
		exit(EXIT_SUCCESS);
	}
#endif
	launcher.mode = mode_default();
	if (mode[0])
	{
		int index = mode_find(mode);

		if (index >= 0 && launcher.modes[index].installed)
			launcher.mode = index;
		else
			platform_log("launcher: --mode %s: no such mode here; playing the default", mode);
	}
#ifdef HALO_HALO2
	/* (a Halo 2 or Halo 3 pick named - --mode, HALO_PACK_MENUS, launcher.mode
	- whose files aren't here: the setup screen on Play, saying why, never
	Halo: Combat Evolved in its place. A bare id plays whichever pick of
	its game is here: mode_find) */
	{
		const char *named = mode[0] ? mode : getenv("HALO_PACK_MENUS") && getenv("HALO_PACK_MENUS")[0] ?
			getenv("HALO_PACK_MENUS") : config_launcher_mode_named();
		const char *set = NULL;
		int game = halo2_files_pick(named, &set), index = game ? mode_find(named) : -1;

		/* (a pick by its set: its game's row plays that set this run, or,
		with its files not here, the setup screen says so; never the other
		set's in its place) */
		if (game && set && index >= 0 && !title_row_pick(named))
			index = -1;
		if (game && (index < 0 || !launcher.modes[index].installed))
		{
			snprintf(picked_why, sizeof(picked_why), "Halo %d's files aren't here. %s", game,
				halo2_files_none_why(game, set ? set : HALO2_FILES_SET_MCC));
			platform_log("launcher: the %s pick has no files here: %s", named, picked_why);
			if (index >= 0)
				launcher.mode = index;
		}
	}
	if (picked_why[0])
	{
		open = 1;
		because = "the pick's files aren't here";
	}
	else
#endif
	if (launcher.open_on_maps)
	{
		open = 2;
		because = "the maps folder isn't the Xbox maps";
	}
	else if (setup)
	{
		open = 1;
		because = "of --setup (SETUP in the menus starts it so)";
	}
	else if (!joining && !play_now && !mode[0])
	{
		/* (under gamescope, the Steam Deck's Game Mode, only when asked for:
		a held Back or Shift, --setup, SETUP in the menus. The mode question,
		show_at_start and "ask each time" play the default there, as before
		0.9.1: launcher_opens_by_itself) */
		int always = !strcmp(config_string("launcher.show_at_start"), "always");
		int asked = launcher.installed_modes > 1 && !config_launcher_mode_answered();
		int asks = launcher.installed_modes > 1 && mode_asks();

		int reasons = (always ? START_ALWAYS : 0) | (asked ? START_ASKED : 0) | (asks ? START_ASKS : 0);
		int kept = start_open_reasons(reasons, launcher_opens_by_itself(), config_launcher_mode_asks_chosen());

		if (reasons && !kept)
		{
			platform_log("launcher: under gamescope, not opened by itself (%s): playing %s; hold Back as it "
				"starts, or ADVANCED SETUP in the menus, for the setup screen",
				asked ? "the mode question" : "ask each time, never picked",
				launcher.mode >= 0 && launcher.mode < launcher.mode_count ? launcher.modes[launcher.mode].id :
				"vanilla");
		}
		always = (kept & START_ALWAYS) != 0;
		asked = (kept & START_ASKED) != 0;
		asks = (kept & START_ASKS) != 0;
		if (always)
		{
			open = 1;
			because = "launcher.show_at_start is always";
		}
		else if (config_boolean("launcher.hold_to_open") && held_at_start())
		{
			open = 1;
			because = "Back or Shift was held";
		}
		else if (asked)
		{
			open = question = 1;
			because = "of the mode question";
		}
		else if (asks)
		{
			open = 1;
			because = "launcher.mode asks each time";
		}
	}
	if (!open)
	{
		/* (a mode named, or the default, for this run) */
		mode_apply(launcher.mode, mode[0] != '\0');
		/* (whatever mode the run is in, HALO_PACK_MENUS's too) */
		if (spv3_renderer_preference() || (mode_restart_needed && restart_with(launcher.modes[launcher.mode].id)))
		{
			platform_release_window();
			exit(EXIT_SUCCESS);
		}
		return;
	}
	if (updater_gamescope())
		platform_log("launcher: opened at start under gamescope because %s", because);
	launcher.welcome = 0;
	launcher.in_panel = 1;
#ifdef HALO_HALO2
	/* (no Xbox maps, but a title's pick can play: the Play list, on it; one
	whose files are here but not what it needs of Halo's: the Maps screen
	says what, below) */
	if (open == 2 && !launcher.open_on_maps_status[0])
	{
		const char *needed = NULL;
		size_t index;

		for (index = 0; index < sizeof(launcher_titles) / sizeof(*launcher_titles); index++)
		{
			int title = mode_find(launcher_titles[index].id);

			if (title < 0 || !launcher.modes[title].installed)
				continue;
			if (!mode_maps_ready(title))
			{
				if (!needed)
					needed = launcher_titles[index].needed;
				continue;
			}
			platform_log("launcher: the maps folder isn't the Xbox maps, but %s can play: Play", launcher_titles[index].game);
			launcher.mode = title;
			launcher.section = _section_play;
			enter_screen(_screen_play);
			launcher.selected = launcher.mode;
			set_status(COLOR_AMBER, "%s is ready. Halo CE needs your Xbox maps.", launcher_titles[index].game);
			run();
			return;
		}
		if (needed)
			snprintf(launcher.open_on_maps_status, sizeof(launcher.open_on_maps_status), "%s", needed);
	}
#endif
	if (open == 2)
	{
		platform_log("launcher: the maps folder isn't the Xbox maps: Maps");
		launcher.section = _section_maps;
		enter_screen(_screen_maps);
		scan();
		if (launcher.open_on_maps_status[0])
			set_status(COLOR_AMBER, "%s", launcher.open_on_maps_status);
		else if (content_map_family_is_halo_pc(launcher.families[0].ui_family))
			set_status(COLOR_AMBER, "Your maps folder has Halo PC maps. Halo CE needs the Xbox maps there.");
		else if (launcher.families[0].ui_family == CONTENT_MAP_FAMILY_MCC || launcher.families[0].unsupported)
			set_status(COLOR_AMBER, MCC_FILES_STATUS);
		else
			set_status(COLOR_AMBER, "Add your Xbox maps to play.");
	}
	else
	{
		platform_log("launcher: opened at start");
		launcher.section = _section_play;
		enter_screen(_screen_play);
		launcher.selected = launcher.mode;
		if (question)
			mode_question();
	}
	/* (why it opened, from a pick whose files aren't here: below, or a run
	started again for it, halo2_mode.c) */
	if (picked_why[0])
		set_status(COLOR_AMBER, "%s", picked_why);
	else if (getenv("HALO_SETUP_STATUS") && getenv("HALO_SETUP_STATUS")[0])
		set_status(COLOR_AMBER, "%s", getenv("HALO_SETUP_STATUS"));
	SDL_unsetenv_unsafe("HALO_SETUP_STATUS");
	run();
}

#endif
