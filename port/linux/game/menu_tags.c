/*
MENU_TAGS.C

The menus written in XML (halo_menus.h, read by port/linux/src/menu_files.c),
built into the tags the game's widgets are made of when ui.map has loaded
(scenario_tags_load), and added to its tag table: a widget definition
('DeLa') for each <widget>, a unicode string list ('ustr') for each
<strings> and each widget's own text, and a bitmap group ('bitm') for each
<bitmap>, whose textures are drawn from their PNGs (menu_art_texture,
xbox_textures.c). The game's widgets then run them as their own:
main_screen_shell_load opens pc_menus_root_name()'s.

Each name the files use is looked up here: our widgets (named pc\<name>),
the map's tags (a path, with its backslashes), the game's event handler and
game data functions, and the port's own (menu_functions.c, from
PC_MENU_FUNCTION_BASE), which include the PC version's (most of which do
nothing yet). Its mouse events are kept, though this engine never sends
them (the port's mouse support clicks with A). Anything that does not resolve, or that the widget
code would stop the game for (a spinner's children, a list from strings
with children), is logged with its file and line and nothing is added: the
game keeps its own menus.

The tag table cannot grow where it is (the tags' names follow it), so it
is copied, with ours after it; every existing tag keeps its index. All of it
is let go in scenario_tags_unload, before the next map's tags load.

A campaign or multiplayer map gets them too, for its in-game pause menu's
SETTINGS (pause_patch): there the map's tags they name that it has not
(ui.map's pictures, sounds and screens) are none, a missing picture drawn
blank, and on a multiplayer map no screen pauses the game (a network game's
clock runs on). On the desktop builds a frame of one of ui.map's pictures is
made from ui.map's copy in the cache instead, as the main menu's build found
it (ui_frame_make), so that the settings' pictures show in a game as they do
from the main menu; also where the map has a picture of that name, as an MCC
or Custom Edition map has (MCC's or Halo PC's own, a keyboard and a mouse).
*/

#include "cseries.h"
#include "shadowrun_mode.h"
#include "cseries_windows.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "text/text_group.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"

#include "halo_menus.h"
#include "halo_keyboard.h"
#include "halo_map_packs.h"
#include "halo_menu_screens.h"
#ifdef HALO_GAME_BROWSER
#include "../src/ui_overlay.h"
#include "hud_buttons.h" /* port: hud_buttons_view_origin */
#include "halo_port_features.h"
#include "map_kind.h"
#ifdef HALO_PORT_MODERN_LIGHTING
#include "../src/modern_lighting.h"
#endif
#ifdef HALO_GAME_BROWSER
#include "gametype_files.h"
#endif
#endif

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* the platform layer's (port/linux/src) */
void platform_log(char const *format, ...);
char const *config_string(char const *name);
int platform_display_resolutions(long *widths, long *heights, int maximum);
int platform_display_native_size(long *width, long *height);
int platform_window_sizes(long *widths, long *heights, int maximum);
int platform_audio_device_names(char const **names, int maximum);

/* the game's network server (this machine hosts: network_game_globals.c) */
void *global_network_game_server_get(void);
/* (game.c's, and its _game_connection_network_client: a joined machine) */
short game_connection(void);
enum { GAME_CONNECTION_NETWORK_CLIENT = 1, GAME_CONNECTION_NETWORK_SERVER = 2 };
/* whether the pause menu has CHANGE TEAMS (team_change.c) */
boolean team_change_pause_offered(void);
int config_boolean(char const *name);

/* cache_files.c's (port) */
void *cache_files_tag_instances(long *count);
void cache_files_set_tag_instances(void *instances, long count);
/* (the desktop builds: ui.map's pictures made in a game map from its copy
in the cache, ui_frame_make) */
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
#define UI_FRAMES_FROM_CACHE
#endif

/* the game's (port) */
char *tag_get_name(long tag_index);
char const *ui_widget_event_handler_function_name(long function_index);

void menu_tags_loaded(char const *map_name);
void menu_tags_unloaded(void);
char const *pc_menus_root_name(void);
char const *pc_menu_function_name(long function_index);
char const *pc_menu_game_data_input_name(long function_index);
boolean pc_menu_tag(long tag_index);
boolean pc_menu_frame_placement(struct bitmap_data const *bitmap, short *x, short *y, short *width, short *height,
	short *texel_y);

/* ---------- constants */

#define PC_MENU_TAG_PREFIX "pc\\"
/* the Chupathingy menus' main menu (port/assets/menus/chupathingy) */
#define CHUPATHINGY_ROOT "chupathingy/main_menu"
/* (the Chupathingy menus' prompts' buttons, by their tags' names) */
#define CHUPATHINGY_PROMPTS PC_MENU_TAG_PREFIX "chupathingy\\prompts\\"
/* (an MCC map's pause menu's button pictures: mcc_pause_runtime.c) */
#define MCC_PAUSE_PROMPTS "mcc_pause\\"
/* the multiplayer maps' widget collection, whose pause screens pause_patch
adds to */
#define MULTIPLAYER_COLLECTION "ui\\shell\\multiplayer"
/* a campaign map's pause screen, which pause_patch adds to */
#define SOLO_PAUSE_SCREEN "ui\\shell\\solo_game\\pause_game\\pause_game"
/* two players' campaign pause screen (a joined co-op game's loses its REVERT
and RESTART: pause_patch) */
#define SOLO_SPLIT_PAUSE_SCREEN "ui\\shell\\solo_game\\pause_game\\pause_game_split_screen"
/* a Custom Edition map's CHANGE SETTINGS, which pause_row_replaced takes out
(the Halo PC screen it opens is in no map) */
#define CUSTOM_CHANGE_SETTINGS_BUTTON "ui\\shell\\multiplayer_game\\pause_game\\change_settings_button"
/* the tags pause_patch adds: six buttons and their texts, and the middle
and bottom parts of the stock box's pieces, a widget and a bitmap each (the
campaign's has six pieces); on a joined co-op machine, two players' screen's
own copy of the box and its pieces (pause_box_unshare) and their parts too */
#define PAUSE_PATCH_TAGS (12 + 4 * 6 + 1 + 6 + 4 * 6)
/* what a frame of ui.map's is drawn as in a game map, which has not got it */
#define BLANK_PNG "ce/port/blank__0.png"
#define UI_WIDGET_DEFINITION_TAG 'DeLa'
#define UNICODE_STRING_LIST_TAG 'ustr'
#define FONT_TAG 'font'
#define SOUND_TAG 'snd!'
/* (the mouse's sensitivities: 80) */
#define MAXIMUM_STRINGS 96
#define MAXIMUM_TEXT 2048
/* the size of a menu bitmap's D3D texture, which only stands for its PNG */
#define PLACEHOLDER_SIZE 4

enum
{
	_bitmap_type_2d = 0,
	_bitmap_format_a8r8g8b8 = 11,
	_bitmap_format_dxt1 = 14,
	_bitmap_format_dxt5 = 16,
	_bitmap_has_power_of_two_dimensions_bit = 0,
	_bitmap_compressed_bit = 1,
	_bitmap_allocated_bit = 6,
};

enum
{
	_event_handler_close_current_widget_bit = 0,
	_event_handler_close_other_widget_bit,
	_event_handler_close_all_widgets_bit,
	_event_handler_open_widget_bit,
	_event_handler_reload_self_bit,
	_event_handler_reload_other_widget_bit,
	_event_handler_give_focus_to_widget_bit,
	_event_handler_run_function_bit,
	_event_handler_replace_self_with_widget_bit,
	_event_handler_go_back_to_previous_widget_bit,
	_event_handler_run_scenario_script_bit,
	_event_handler_try_to_branch_on_failure_bit,
};

enum
{
	_widget_type_container,
	_widget_type_text_box,
	_widget_type_spinner_list,
	_widget_type_column_list,
};

enum
{
	_list_items_generated_from_string_list_tag_bit = 1,
};

enum
{
	_child_widget_use_custom_controller_index_bit = 0,
};

/* ---------- structures */

/* (struct cache_file_tag_instance: tag_groups.h) */
typedef char verify_cache_file_tag_instance_size[
	sizeof(struct cache_file_tag_instance) == 0x20 ? 1 : -1];

/* the widget definition, as ui_widget.c has it */
struct ui_widget_event_handler_reference
{
	long flags;
	short event_type;
	short function;
	struct tag_reference widget_tag;
	struct tag_reference sound_effect;
	char script[32];
};

struct ui_widget_child_reference
{
	struct tag_reference widget_tag;
	char name[32];
	long flags;
	short custom_controller_index;
	short vertical_offset;
	short horizontal_offset;
	byte unknown03A[0x50 - 0x3A];
};

struct ui_widget_conditional_reference
{
	struct tag_reference widget_tag;
	char name[32];
	long flags;
	short custom_controller_index;
	byte unknown036[0x50 - 0x36];
};

struct ui_widget_search_and_replace_reference
{
	char search_string[32];
	short replace_function;
};

struct ui_widget_game_data_input_reference
{
	short function;
	byte unknown002[0x24 - 0x02];
};

struct ui_widget_definition
{
	short type;
	short controller_index;
	char name[32];
	rectangle2d bounds;
	long flags;
	long milliseconds_to_auto_close;
	long auto_close_fade_time;
	struct tag_reference background_bitmap;
	struct tag_block game_data_inputs;
	struct tag_block event_handlers;
	struct tag_block search_and_replace_functions;
	byte unknown06C[0xEC - 0x6C];
	struct tag_reference text_label_string_list;
	struct tag_reference text_font;
	real_argb_color text_color;
	short justification;
	word text_box_flags;
	byte unknown120[0x12E - 0x120];
	short string_list_index;
	short horizontal_offset;
	short vertical_offset;
	byte unknown134[0x150 - 0x134];
	long list_flags;
	struct tag_reference list_header_bitmap;
	struct tag_reference list_footer_bitmap;
	rectangle2d list_header_bounds;
	rectangle2d list_footer_bounds;
	byte unknown184[0x1A4 - 0x184];
	struct tag_reference extended_description_widget;
	byte unknown1B4[0x2D4 - 0x1B4];
	struct tag_block conditional_widgets;
	byte unknown2E0[0x3E0 - 0x2E0];
	struct tag_block child_widgets;
};

typedef char verify_ui_widget_event_handler_reference_size[
	sizeof(struct ui_widget_event_handler_reference) == 0x48 ? 1 : -1];
typedef char verify_ui_widget_child_reference_size[
	sizeof(struct ui_widget_child_reference) == 0x50 ? 1 : -1];
typedef char verify_ui_widget_conditional_reference_size[
	sizeof(struct ui_widget_conditional_reference) == 0x50 ? 1 : -1];
typedef char verify_ui_widget_search_and_replace_reference_size[
	sizeof(struct ui_widget_search_and_replace_reference) == 0x22 ? 1 : -1];
typedef char verify_ui_widget_game_data_input_reference_size[
	sizeof(struct ui_widget_game_data_input_reference) == 0x24 ? 1 : -1];
typedef char verify_ui_widget_definition_text_color_offset[
	offsetof(struct ui_widget_definition, text_color) == 0x10C ? 1 : -1];
typedef char verify_ui_widget_definition_list_flags_offset[
	offsetof(struct ui_widget_definition, list_flags) == 0x150 ? 1 : -1];
typedef char verify_ui_widget_definition_conditional_widgets_offset[
	offsetof(struct ui_widget_definition, conditional_widgets) == 0x2D4 ? 1 : -1];
typedef char verify_ui_widget_definition_size[
	sizeof(struct ui_widget_definition) == 0x3EC ? 1 : -1];

/* a frame of ui.map's that a menu file scales: where in its widget, and at
what size, it is drawn, from which of its rows (pc_menu_frame_placement) */
struct menu_frame_placement
{
	struct bitmap_data const *bitmap;
	short x, y;
	short width, height;
	short texel_y;
};

/* a spinner bound to a setting (menu_functions.c) */
struct pc_menu_setting
{
	long definition_index;
	char const *setting;
	long value_count;
	char const *values[MAXIMUM_STRINGS];
	short loaded_index;
};

/* ---------- globals */

/* the names the files may use, by their values */
static char const *const event_names[] =
{
	"a", "b", "x", "y", "black", "white", "left_trigger", "right_trigger",
	"up", "down", "left", "right", "start", "back", "left_thumb", "right_thumb",
	"stick_up", "stick_down", "stick_left", "stick_right",
	"right_stick_up", "right_stick_down", "right_stick_left", "right_stick_right",
	"created", "deleted",
	/* (the PC version's, which this engine never sends) */
	"get_focus", "lose_focus", "left_mouse", "middle_mouse", "right_mouse", "double_click", "custom_activation",
	"post_render",
};

static char const *const widget_flag_names[] =
{
	"pass_unhandled_to_focused_child", "pause_game", "flash_bitmap", "up_down_tabs_children",
	"left_right_tabs_children", "up_down_tabs_items", "left_right_tabs_items", "no_focused_child",
	"pass_unhandled_to_all_children", "render_any_controller", "pass_handled_to_all_children",
	"main_menu_if_no_history", "tag_controller_index", "nifty_fx", "no_history",
	/* (the PC version's, which this engine has no use for) */
	"force_handle_mouse", "no_widescreen_fill",
};

static char const *const widget_type_names[] = { "container", "text", "spinner", "column_list" };
static char const *const list_flag_names[] = { "items_in_code", "items_from_strings", "one_tooltip", "single_preview" };
static char const *const text_flag_names[] = { "editable", "password", "flashing", "no_focus_test" };
static char const *const align_names[] = { "left", "right", "center" };
/* (build_number and pid are the PC version's, which this engine has not) */
static char const *const replace_names[] = { "none", "controller", "build_number", "pid" };

/* the game data functions, as the tags name them
(ui_widget_game_data_input_functions.c) */
static char const *const game_data_input_names[] =
{
	"NULL", "player settings menu update desc", "unused", "playlist settings menu update desc",
	"gametype select menu update desc", "multiplayer type menu update desc", "solo level select update",
	"difficulty menu update desc", "build number textbox only", "server list update",
	"network pregame status update", "splitscreen pregame status update", "net splitscreen prejoin players",
	"mp profile list update", "3wide player profile list update", "plyr prof edit select menu upd8",
	"player profile small menu update", "game settings lists text update", "solo game objective text",
	"color picker update", "game settings lists pic update", "main menu fake animate",
	"mp level select update", "get active plyr profile name", "get edit plyr profile name",
	"get edit game settings name", "get active plyr profile color", "mp set textbox map name",
	"mp set textbox game ruleset", "mp set textbox teams noteams", "mp set textbox score limit",
	"mp set textbox score limit type", "mp set bitmap for map", "mp set bitmap for ruleset",
	"mp set textbox", "mp edit profile set rule text", "system link status check", "mp game directions",
	"teams no teams bitmap update", "warn if diff will nuke saved game", "dim if no net cable",
};

/* the port's event handler functions (menu_functions.c), from
PC_MENU_FUNCTION_BASE: its own, then the PC version's that the Xbox's have
not (as its tags name them), then its own of the Xbox's names, which our
widgets run instead of the Xbox's (those take the Xbox's widgets: a spinner
of levels, the difficulty list itself) */
static char const *const port_function_names[] =
{
	"port quit game", "port setting load", "port setting save", "unwired",
	"main menu quit game",
	"mouse emit accept event", "mouse emit back event",
	"controls begin binding",
	"profile set edit begin", "profile manager select",
	"single prev cl item activated",
	"emit custom activation event",
	"direct ip connect init",
	"direct ip connect go", "direct ip edit field",
	"port settings save", "port settings defaults", "controls binding slot",
	"color picker menu initialize", "color picker menu dispose", "color picker select color",
	"player profile list initialize", "player profile list dispose", "request del player profile",
	"final del player profile",
	"port pause end game",
	"port pause change teams",
	"port pause moderation",
	"port pause controls", "port pause guide", "port about open", "port delta open", "controller begin binding",
	/* (Settings' OK: the Xbox's fails when the profile has no changes, the
	settings' screens having written theirs to config.toml) */
	"player profile save changes",
	/* (the Chupathingy menus' GAME SETUP and game type editor) */
	"port host init", "port host row a", "port host row left", "port host row right", "port host defaults",
	"port host edit", "port host back", "port host page previous", "port host page next", "port host page",
	/* (Delta Profile: its sections' A, B, Y and X) */
	"port delta profile choose", "port delta profile back", "port delta profile refresh", "port delta profile copies",
	/* (the settings screens' nested lists, and Controls Setup's) */
	"port settings views init", "port settings view", "port settings back", "port settings accept",
	"port controls init", "port controls defaults", "port controls accept", "port controls closed",
	/* (SETUP: menu_functions.c) */
	"port setup open",
	/* (Network Setup's INSTALL UPDATE: menu_functions.c; then a console port's own rows' functions, halo_port_features.h) */
	"port update install", HALO_PORT_UPDATER_FUNCTION_NAMES HALO_PORT_SCREEN_FUNCTION_NAMES
};

/* the PC version's game data functions that the Xbox's have not, from
PC_MENU_FUNCTION_BASE (menu_functions.c) */
static char const *const port_game_data_input_names[] =
{
	"unwired",
	"common button bar update",
	"direct ip connect update",
	"port settings help", "color picker update", "3wide player profile list update",
	/* (the profile settings' picture: the Xbox's of the button settings,
	on CONTROLS' row) */
	"port gamepad layout preview",
	/* (the Chupathingy menus' settings picture: the same, on its own frames) */
	"chupathingy settings picture",
	/* (its GAME SETUP's and game type editor's rows) */
	"port host update",
	/* (Delta Profile's sections: menu_functions.c) */
	"port delta profile update",
	/* (Controls Setup's rows and help) */
	"port controls update",
	/* (the Chupathingy main menu's logo, taped over or not) */
	"port duct tape logo",
};

struct menu_block_range
{
	unsigned long start;
	unsigned long end;
};

static struct
{
	/* what is let go when the map unloads */
	void **blocks;
	long block_count;
	/* where they are (as tags address them) and how large, sorted by
	where once pc_menu_owns asks (sorted_count of them) */
	struct menu_block_range *ranges;
	long sorted_count;
	struct bitmap_data **bitmaps;
	long bitmap_count;
	struct menu_frame_placement *placements;
	long placement_count;
	struct cache_file_tag_instance *original_instances;
	long original_count;
	struct pc_menu_setting *settings;
	long setting_count;
	boolean loaded;
	/* the Xbox's menus: only the pause menu's buttons added (pause_patch_xbox) */
	boolean pause_buttons;
	/* (display.menus "chupathingy": its main menu, the Xbox's screens after a
	network game) */
	boolean chupathingy;
#ifdef HALO_GAME_BROWSER
	/* System Link's list, which ends with a DIRECT IP row, and the screen
	that row opens (system_link_direct_ip_patch) */
	boolean system_link_direct_ip;
	long system_link_list;
	long system_link_direct_ip_screen;
#endif
	char root[300];
#ifdef HALO_64BIT
	/* the name of an empty reference, inside the Xbox address space as the
	map's names are */
	char *empty_name;
#endif
} menu_tags;

/* the build under way */
static struct
{
	struct halo_menus const *menus;
	long first_index;
	long first_salt;
	long next;
	/* each widget's, bitmap's and string list's tag index, and each
	widget's own text's and strings' (NONE: none) */
	long *widget_tags;
	long *bitmap_tags;
	long *strings_tags;
	long *text_tags;
	long *spinner_tags;
	boolean failed;
	/* a game map's build (the pause menu's SETTINGS): what the map has not
	got is none, not a failure */
	boolean game_map;
	/* a campaign map's (its pause screen's): the game stays paused */
	boolean campaign_map;
} build;

#ifdef UI_FRAMES_FROM_CACHE
/* ui.map's frames that the menu files name, as the main menu's build found
them (each picture's fields), and the ui.map they are of (its checksum): in
a game map, which has not got them, each is made from ui.map's copy in the
cache (ui_frame_make). Kept from one map to the next, found again at each
main menu */
#define MAXIMUM_UI_FRAMES 64
#define UI_FRAME_NAME_SIZE 192
/* (the most of a frame's pixels read: a 1024 square's 32 bits) */
#define MAXIMUM_UI_FRAME_BYTES (4 * 1024 * 1024)
/* ui.map's copy in the cache: the main menu's cache file, which no game map
is copied into (cache_files_windows.c's cache_files_initialize and
cached_map_file_get_path), and where its header says its length, name and
checksum (the Xbox's cache file header) */
#define UI_MAP_CACHE_FILE "z:\\cache002.map"
#define UI_MAP_HEADER_SIZE 0x800
#define UI_MAP_HEADER_LENGTH_OFFSET 0x08
#define UI_MAP_HEADER_NAME_OFFSET 0x20
#define UI_MAP_HEADER_NAME_SIZE 0x20
#define UI_MAP_HEADER_CHECKSUM_OFFSET 0x64
static struct
{
	unsigned long checksum;
	long count;
	struct ui_frame
	{
		char map[UI_FRAME_NAME_SIZE];
		long index;
		struct bitmap_data bitmap;
	} frames[MAXIMUM_UI_FRAMES];
} ui_frames;
#endif

/* ---------- private code */

/* (the game's allocator, which malloc and free are here: cseries.h) */
static void *allocate(long size)
{
	void *block = malloc(size > 0 ? size : 1);

	if (!block)
	{
		build.failed = TRUE;
		return NULL;
	}
	memset(block, 0, size > 0 ? size : 1);
	{
		void **blocks = realloc(menu_tags.blocks, (menu_tags.block_count + 1) * sizeof(*menu_tags.blocks));

		if (!blocks)
		{
			free(block);
			build.failed = TRUE;
			return NULL;
		}
		menu_tags.blocks = blocks;
	}
	{
		struct menu_block_range *ranges = realloc(menu_tags.ranges,
			(menu_tags.block_count + 1) * sizeof(*menu_tags.ranges));

		if (!ranges)
		{
			free(block);
			build.failed = TRUE;
			return NULL;
		}
		menu_tags.ranges = ranges;
		ranges[menu_tags.block_count].start = (unsigned long)XBOX_ADDRESS(block);
		ranges[menu_tags.block_count].end = ranges[menu_tags.block_count].start + (unsigned long)(size > 0 ? size : 1);
	}
	menu_tags.blocks[menu_tags.block_count++] = block;
	return block;
}

static void problem(char const *file, long line, char const *message, char const *detail)
{
	if (!build.failed)
		halo_menus_log(file, line, message, detail);
	build.failed = TRUE;
}

static long name_index(char const *name, char const *const *names, long count)
{
	long index;

	for (index = 0; name && index < count; index++)
	{
		if (!strcmp(name, names[index]))
			return index;
	}
	return NONE;
}

/* the bits of the space-separated names */
static long flags_parse(char const *text, char const *const *names, long count, char const *file, long line)
{
	long flags = 0;

	while (text && *text)
	{
		char word[64];
		long length, bit;

		text += strspn(text, " \t\r\n");
		length = (long)strcspn(text, " \t\r\n");
		if (!length)
			break;
		if (length >= (long)sizeof(word))
			length = sizeof(word) - 1;
		memcpy(word, text, length);
		word[length] = 0;
		text += strcspn(text, " \t\r\n");
		bit = name_index(word, names, count);
		if (bit == NONE)
			problem(file, line, "there is no flag", word);
		else
			flags |= 1L << bit;
	}
	return flags;
}

static void reference_clear(struct tag_reference *reference, long group_tag)
{
	reference->group_tag = group_tag;
#ifdef HALO_64BIT
	if (!menu_tags.empty_name)
		menu_tags.empty_name = allocate(1);
	reference->name = XBOX_ADDRESS(menu_tags.empty_name);
#else
	reference->name = "";
#endif
	reference->name_length = 0;
	reference->index = NONE;
}

static void reference_set(struct tag_reference *reference, long group_tag, long tag_index)
{
	if (tag_index == NONE)
	{
		reference_clear(reference, group_tag);
		return;
	}
	reference->group_tag = group_tag;
	reference->name = XBOX_ADDRESS(tag_get_name(tag_index));
	reference->name_length = (long)strlen(xbox_pointer(reference->name));
	reference->index = tag_index;
}

static long find(char const *name, long count, char const *(*name_of)(long))
{
	long index;

	for (index = 0; name && index < count; index++)
	{
		if (!strcmp(name_of(index), name))
			return index;
	}
	return NONE;
}

static char const *widget_name(long index) { return build.menus->widgets[index].name; }
static char const *bitmap_name(long index) { return build.menus->bitmaps[index].name; }
static char const *strings_name(long index) { return build.menus->string_lists[index].name; }

static long widget_named(char const *name)
{
	return find(name, build.menus->widget_count, widget_name);
}

static long map_tag(long group_tag, char const *name, char const *file, long line)
{
	long index = tag_loaded(group_tag, name);

	/* (a game map has few of ui.map's: those are none) */
	if (index == NONE && !build.game_map)
		problem(file, line, "the map has no tag", name);
	return index;
}

/* a tag: the map's by its path (with a backslash), else one of ours */
static long tag_named(long group_tag, char const *name, char const *file, long line)
{
	long index = NONE;

	if (strchr(name, '\\'))
		return map_tag(group_tag, name, file, line);
	switch (group_tag)
	{
	case UI_WIDGET_DEFINITION_TAG:
		index = widget_named(name);
		index = index == NONE ? NONE : build.widget_tags[index];
		break;
	case BITMAP_GROUP_TAG:
		index = find(name, build.menus->bitmap_count, bitmap_name);
		index = index == NONE ? NONE : build.bitmap_tags[index];
		break;
	case UNICODE_STRING_LIST_TAG:
		index = find(name, build.menus->string_list_count, strings_name);
		index = index == NONE ? NONE : build.strings_tags[index];
		break;
	}
	if (index == NONE)
		problem(file, line, "there is nothing named", name);
	return index;
}

/* "unwired <name>": a function the PC version has for these widgets, not
yet written for this engine (port/assets/menus/UNWIRED.md), which does
nothing */
static boolean unwired(char const *name)
{
	return !strncmp(name, "unwired ", 8);
}

static long function_index(char const *name, char const *file, long line)
{
	char const *function_name;
	long index;

	if (unwired(name))
		name = "unwired";
	index = name_index(name, port_function_names, NUMBEROF(port_function_names));
	if (index != NONE)
		return PC_MENU_FUNCTION_BASE + index;
	for (index = 0; (function_name = ui_widget_event_handler_function_name(index)) != NULL; index++)
	{
		if (!strcmp(name, function_name))
			return index;
	}
	problem(file, line, "there is no event handler function", name);
	return NONE;
}

static long game_data_input_index(char const *name, char const *file, long line)
{
	long index;

	if (unwired(name))
		name = "unwired";
	/* (ours first, as for the event handlers) */
	index = name_index(name, port_game_data_input_names, NUMBEROF(port_game_data_input_names));
	if (index != NONE)
		return PC_MENU_FUNCTION_BASE + index;
	index = name_index(name, game_data_input_names, NUMBEROF(game_data_input_names));
	if (index != NONE)
		return index;
	problem(file, line, "there is no game data input", name);
	return NONE;
}

static long hex_digit(char character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	if (character >= 'A' && character <= 'F')
		return character - 'A' + 10;
	return NONE;
}

/* "#RRGGBB" or "#AARRGGBB" */
static boolean parse_color(char const *text, real_argb_color *color)
{
	long length = text ? (long)strlen(text) : 0;
	long components[4] = { 255, 0, 0, 0 };
	long index;

	if ((length != 7 && length != 9) || text[0] != '#')
		return FALSE;
	for (index = 0; index < (length - 1) / 2; index++)
	{
		long high = hex_digit(text[1 + 2 * index]), low = hex_digit(text[2 + 2 * index]);

		if (high == NONE || low == NONE)
			return FALSE;
		components[length == 7 ? index + 1 : index] = high * 16 + low;
	}
	color->alpha = components[0] / 255.0f;
	color->red = components[1] / 255.0f;
	color->green = components[2] / 255.0f;
	color->blue = components[3] / 255.0f;
	return TRUE;
}

/* "top left bottom right" */
static void parse_bounds(char const *text, rectangle2d *bounds, char const *file, long line)
{
	long top, left, bottom, right;
	char extra;

	if (text && sscanf(text, "%ld %ld %ld %ld %c", &top, &left, &bottom, &right, &extra) == 4)
	{
		bounds->y0 = (short)top;
		bounds->x0 = (short)left;
		bounds->y1 = (short)bottom;
		bounds->x1 = (short)right;
	}
	else if (text)
	{
		problem(file, line, "bounds are \"top left bottom right\":", text);
	}
}

/* a 'ustr' of the strings */
static void *string_list_build(char const *const *strings, long count)
{
	struct string_list *list = allocate(sizeof(struct string_list));
	struct string_list_entry *entries = allocate(count * sizeof(struct string_list_entry));
	long index;

	if (!list || !entries)
		return list;
	list->strings.count = count;
	list->strings.address = XBOX_ADDRESS(entries);
	for (index = 0; index < count; index++)
	{
		long length = (long)strlen(strings[index]);
		unsigned short *characters = allocate((length * 2 + 2) * sizeof(unsigned short));
		long written;

		if (!characters)
			return list;
		written = halo_menus_utf16(strings[index], characters, length * 2 + 2);
		entries[index].string.size = written * (long)sizeof(unsigned short);
		entries[index].string.address = XBOX_ADDRESS(characters);
	}
	return list;
}

/* the "|"-separated pieces of text, copied (at most MAXIMUM_STRINGS) */
static long split(char const *text, char const **pieces)
{
	long count = 0;

	while (text && count < MAXIMUM_STRINGS)
	{
		long length = (long)strcspn(text, "|");
		char *piece = allocate(length + 1);

		if (!piece)
			break;
		memcpy(piece, text, length);
		pieces[count++] = piece;
		if (!text[length])
			break;
		text += length + 1;
	}
	return count;
}

/* a spinner's strings, or its values, split: its own, but Video Setup's
sizes are the display's (sdl_platform.c), shown "1920 x 1080" and set
"1920x1080": its resolutions after Resolution's own (NATIVE), and the
window sizes that fit it in place of Window Size's own; Audio Setup's
Output Device has the system's outputs after its own (DEFAULT), by name
(dsound_sdl.c) */
static long spinner_split(struct halo_menu_widget const *widget, boolean values, char const **pieces)
{
	long count = split(values ? widget->values : widget->strings, pieces);
	long widths[MAXIMUM_STRINGS], heights[MAXIMUM_STRINGS];
	long added, index;

#ifdef HALO_PORT_MODERN_LIGHTING
	/* (Video Setup's RAY TRACING rows while bgfx draws: one choice,
	UNAVAILABLE, whose value is the setting's own, so that it keeps it for
	OpenGL; the help line says why, modern_lighting.c) */
	if (widget->setting && halo_ml_setting_unavailable(widget->setting))
	{
		char const *own = values ? config_string(widget->setting) : "UNAVAILABLE";
		char *piece = allocate((long)strlen(own) + 1);

		if (!piece)
			return count;
		strcpy(piece, own);
		pieces[0] = piece;
		return 1;
	}
#endif
	if (widget->setting && !strcmp(widget->setting, "audio.device"))
	{
		char const *names[MAXIMUM_STRINGS];

		added = platform_audio_device_names(names, (int)(MAXIMUM_STRINGS - count));
		for (index = 0; index < added; index++)
		{
			char *piece = allocate((long)strlen(names[index]) + 4);

			if (!piece)
				break;
			strcpy(piece, names[index]);
			/* (shown cut to the spinner's width: 24 letters) */
			if (!values && strlen(piece) > 24)
				strcpy(piece + 21, "...");
			pieces[count++] = piece;
		}
		return count;
	}
	if (widget->setting && !strcmp(widget->setting, "display.resolution"))
	{
#ifdef HALO_GUIDE
		/* (NATIVE shown as the display's own size, as the sizes after it
		are, so a display larger than they are shows as larger; the
		spinner has no room for both) */
		long native_width, native_height;
		char *native;

		if (!values && count >= 1 && platform_display_native_size(&native_width, &native_height) &&
			(native = allocate(32)) != NULL)
		{
			snprintf(native, 32, "%ld x %ld", native_width, native_height);
			pieces[0] = native;
		}
#endif
		added = platform_display_resolutions(widths, heights, (int)(MAXIMUM_STRINGS - count));
	}
	else if (widget->setting && !strcmp(widget->setting, "display.window_size"))
	{
		added = platform_window_sizes(widths, heights, MAXIMUM_STRINGS);
		if (added > 0)
			count = 0;
	}
	else
		return count;
	for (index = 0; index < added; index++)
	{
		char text[32];
		char *piece;

		snprintf(text, sizeof(text), values ? "%ldx%ld" : "%ld x %ld", widths[index], heights[index]);
		piece = allocate((long)strlen(text) + 1);
		if (!piece)
			break;
		strcpy(piece, text);
		pieces[count++] = piece;
	}
	return count;
}

/* a frame of ui.map's scaled to a size of the file's: the texture stays
ui.map's, drawn smaller or larger (ui_widget.c, pc_menu_frame_placement) */
static void frame_placement_add(struct bitmap_data const *bitmap, struct halo_menu_frame const *data)
{
	if (data->width > 0 && data->height > 0 && data->width <= 2048 && data->height <= 2048)
	{
		struct menu_frame_placement *placements = realloc(menu_tags.placements,
			(menu_tags.placement_count + 1) * sizeof(*menu_tags.placements));

		if (placements)
		{
			menu_tags.placements = placements;
			placements[menu_tags.placement_count].bitmap = bitmap;
			placements[menu_tags.placement_count].x = (short)PIN(data->x, -2048, 2048);
			placements[menu_tags.placement_count].y = (short)PIN(data->y, -2048, 2048);
			placements[menu_tags.placement_count].width = (short)data->width;
			placements[menu_tags.placement_count].height = (short)data->height;
			placements[menu_tags.placement_count].texel_y = 0;
			menu_tags.placement_count++;
		}
	}
}

#ifdef UI_FRAMES_FROM_CACHE
/* size bytes at offset of ui.map's copy in the cache, if it is still the
ui.map of that checksum, and they are all in it */
static boolean ui_map_read(unsigned long checksum, long offset, long size, void *buffer)
{
	byte header[UI_MAP_HEADER_SIZE];
	HANDLE file = CreateFileA(UI_MAP_CACHE_FILE, GENERIC_READ, FILE_SHARE_READ, NULL,
		OPEN_EXISTING, 0, NULL);
	unsigned long bytes_read = 0, header_checksum;
	long length;
	boolean result = FALSE;

	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	if (ReadFile(file, header, sizeof(header), &bytes_read, NULL) && bytes_read == sizeof(header))
	{
		memcpy(&length, header + UI_MAP_HEADER_LENGTH_OFFSET, sizeof(length));
		memcpy(&header_checksum, header + UI_MAP_HEADER_CHECKSUM_OFFSET, sizeof(header_checksum));
		header[UI_MAP_HEADER_NAME_OFFSET + UI_MAP_HEADER_NAME_SIZE - 1] = 0;
		if (!strcmp((char const *)header + UI_MAP_HEADER_NAME_OFFSET, "ui") && header_checksum == checksum &&
			offset >= UI_MAP_HEADER_SIZE && size > 0 && length > 0 && offset <= length - size &&
			SetFilePointer(file, offset, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
			ReadFile(file, buffer, (unsigned long)size, &bytes_read, NULL) && bytes_read == (unsigned long)size)
		{
			result = TRUE;
		}
	}
	CloseHandle(file);
	return result;
}

/* the main menu's build: a frame of ui.map's, as it found it, noted for the
game maps' builds (ui_frame_make) */
static void ui_frame_note(struct halo_menu_frame const *data, struct bitmap_data const *bitmap)
{
	long index;

	if (strlen(data->map) >= UI_FRAME_NAME_SIZE)
		return;
	for (index = 0; index < ui_frames.count; index++)
	{
		if (ui_frames.frames[index].index == data->index && !strcmp(ui_frames.frames[index].map, data->map))
			return;
	}
	if (ui_frames.count >= MAXIMUM_UI_FRAMES)
		return;
	strcpy(ui_frames.frames[ui_frames.count].map, data->map);
	ui_frames.frames[ui_frames.count].index = data->index;
	memcpy(&ui_frames.frames[ui_frames.count].bitmap, bitmap, sizeof(*bitmap));
	ui_frames.count++;
}

/* a game map's build: a frame of ui.map's, which the map has not got, made
a texture of its own from ui.map's copy in the cache, as the main menu's
build found it. Only a 2D picture of DXT blocks (ui.map's pictures are),
which are stored as they are drawn; its fields are the cache's (ui.map's
own data), so they are checked. FALSE if it can't be: drawn blank */
static boolean ui_frame_make(struct bitmap_data *bitmap, struct halo_menu_frame const *data, long tag_index)
{
	struct ui_frame const *frame = NULL;
	long index, size;
	void *pixels;

	for (index = 0; index < ui_frames.count && !frame; index++)
	{
		if (ui_frames.frames[index].index == data->index && !strcmp(ui_frames.frames[index].map, data->map))
			frame = &ui_frames.frames[index];
	}
	if (!frame)
		return FALSE;
	memcpy(bitmap, &frame->bitmap, sizeof(*bitmap));
	if (bitmap->type != _bitmap_type_2d || bitmap->depth != 1 ||
		!TEST_FLAG(bitmap->flags, _bitmap_compressed_bit) ||
		bitmap->format < _bitmap_format_dxt1 || bitmap->format > _bitmap_format_dxt5 ||
		bitmap->width < 4 || bitmap->height < 4 || bitmap->width > 2048 || bitmap->height > 2048 ||
		(bitmap->width & (bitmap->width - 1)) || (bitmap->height & (bitmap->height - 1)) ||
		bitmap->mipmap_count < 0 || bitmap->mipmap_count > 11)
	{
		return FALSE;
	}
	/* (its pixels its own, not the texture cache's) */
	bitmap->flags = (short)(FLAG(_bitmap_has_power_of_two_dimensions_bit) | FLAG(_bitmap_compressed_bit) |
		FLAG(_bitmap_allocated_bit));
	bitmap->tag_index = tag_index;
	bitmap->cache_block_index = NONE;
	bitmap->base_address = XBOX_NULL;
	bitmap->hardware_format = XBOX_NULL;
	size = bitmap_get_pixel_data_size(bitmap);
	if (size <= 0 || size > MAXIMUM_UI_FRAME_BYTES || size > frame->bitmap.pixels_size ||
		frame->bitmap.pixels_offset < 0)
	{
		return FALSE;
	}
	pixels = allocate(size);
	if (!pixels || !ui_map_read(ui_frames.checksum, frame->bitmap.pixels_offset, size, pixels))
		return FALSE;
	bitmap->base_address = XBOX_ADDRESS(pixels);
	if (!rasterizer_bitmap_new(bitmap))
	{
		bitmap->hardware_format = XBOX_NULL;
		return FALSE;
	}
	rasterizer_bitmap_changed(bitmap);
	{
		struct bitmap_data **bitmaps = realloc(menu_tags.bitmaps, (menu_tags.bitmap_count + 1) * sizeof(*menu_tags.bitmaps));

		if (!bitmaps)
		{
			rasterizer_bitmap_delete(bitmap);
			return FALSE;
		}
		menu_tags.bitmaps = bitmaps;
		menu_tags.bitmaps[menu_tags.bitmap_count++] = bitmap;
	}
	return TRUE;
}
#endif

static void *bitmap_build(struct halo_menu_bitmap const *source, long tag_index)
{
	struct bitmap_group *group = allocate(sizeof(struct bitmap_group));
	struct bitmap_group_sequence *sequence = allocate(sizeof(struct bitmap_group_sequence));
	struct bitmap_data *bitmaps = allocate(source->frame_count * sizeof(struct bitmap_data));
	long frame;

	if (build.failed)
		return group;
	if (!source->frame_count)
	{
		problem(source->file, source->line, "a bitmap has no frames:", source->name);
		return group;
	}
	sequence->first_bitmap_index = 0;
	sequence->bitmap_count = (short)source->frame_count;
	group->sequences.count = 1;
	group->sequences.address = XBOX_ADDRESS(sequence);
	group->bitmaps.count = source->frame_count;
	group->bitmaps.address = XBOX_ADDRESS(bitmaps);
	for (frame = 0; frame < source->frame_count; frame++)
	{
		struct halo_menu_frame const *data = &build.menus->frames[source->first_frame + frame];
		struct bitmap_data *bitmap = &bitmaps[frame];
		char const *png = data->png;
		long width = data->width, height = data->height;

		/* (a frame of the map's: a copy of its bitmap, which the texture cache
		loads from the map as its own; in a game map, one made from ui.map's
		copy in the cache, else the map's own if it has one, else nothing.
		ui.map's first: an MCC or Custom Edition map has a bitmap of the same
		name, MCC's or Halo PC's picture (a keyboard where ui.map's is the
		on-screen keyboard, a mouse where it is the player colors)) */
		boolean map_frame = data->map != NULL;

		if (data->map && build.game_map)
		{
#ifdef UI_FRAMES_FROM_CACHE
			if (ui_frame_make(bitmap, data, tag_index))
			{
				frame_placement_add(bitmap, data);
				continue;
			}
			if (build.failed)
				return group;
			memset(bitmap, 0, sizeof(*bitmap));
#endif
			if (tag_loaded(BITMAP_GROUP_TAG, data->map) == NONE)
			{
				map_frame = FALSE;
				png = BLANK_PNG;
				width = height = PLACEHOLDER_SIZE;
			}
		}
		if (map_frame)
		{
			long group_index = map_tag(BITMAP_GROUP_TAG, data->map, source->file, source->line);
			struct bitmap_group *group_source;

			if (group_index == NONE)
				return group;
			group_source = bitmap_group_get(group_index);
			if (data->index < 0 || data->index >= group_source->bitmaps.count)
			{
				problem(source->file, source->line, "the map's bitmap has no such frame:", data->map);
				return group;
			}
			memcpy(bitmap, XBOX_POINTER(struct bitmap_data, group_source->bitmaps.address) + data->index, sizeof(*bitmap));
#ifdef UI_FRAMES_FROM_CACHE
			if (!build.game_map)
				ui_frame_note(data, bitmap);
#endif
			bitmap->cache_block_index = NONE;
			bitmap->base_address = XBOX_NULL;
			frame_placement_add(bitmap, data);
			continue;
		}

		if (width <= 0 || height <= 0 || width > 2048 || height > 2048)
		{
			problem(source->file, source->line, "a frame is 1 to 2048 wide and high:", png);
			return group;
		}
		/* (its D3D texture is a small one, which its PNG is drawn for: the
		game draws a bitmap in units of its size, to whatever texture it has) */
		bitmap->signature = BITMAP_GROUP_TAG;
		bitmap->width = PLACEHOLDER_SIZE;
		bitmap->height = PLACEHOLDER_SIZE;
		bitmap->depth = 1;
		bitmap->type = _bitmap_type_2d;
		bitmap->format = _bitmap_format_a8r8g8b8;
		bitmap->flags = FLAG(_bitmap_has_power_of_two_dimensions_bit);
		bitmap->tag_index = tag_index;
		bitmap->cache_block_index = NONE;
		if (!rasterizer_bitmap_new(bitmap))
		{
			problem(source->file, source->line, "could not make the texture of bitmap", source->name);
			return group;
		}
		bitmap->width = (short)width;
		bitmap->height = (short)height;
		menu_tags.bitmaps = realloc(menu_tags.bitmaps, (menu_tags.bitmap_count + 1) * sizeof(*menu_tags.bitmaps));
		menu_tags.bitmaps[menu_tags.bitmap_count++] = bitmap;
		/* (none without a renderer: debug.null_renderer) */
		if (bitmap->hardware_format)
			halo_menus_art_register(xbox_pointer(bitmap->hardware_format), png);
	}
	return group;
}

/* adds a conditional widget to the definition, if it has not got it */
static void conditional_add(struct ui_widget_definition *definition, long tag_index, long flags)
{
	struct ui_widget_conditional_reference *conditionals =
		XBOX_POINTER(struct ui_widget_conditional_reference, definition->conditional_widgets.address);
	struct ui_widget_conditional_reference *grown;
	long count = definition->conditional_widgets.count, index;

	for (index = 0; index < count; index++)
	{
		if (conditionals[index].widget_tag.index == tag_index)
			return;
	}
	grown = allocate((count + 1) * sizeof(*grown));
	if (!grown)
		return;
	/* (the game's memcpy asserts on a NULL source, even for nothing) */
	if (count)
		memcpy(grown, conditionals, count * sizeof(*grown));
	reference_set(&grown[count].widget_tag, UI_WIDGET_DEFINITION_TAG, tag_index);
	grown[count].flags = flags;
	definition->conditional_widgets.address = XBOX_ADDRESS(grown);
	definition->conditional_widgets.count = count + 1;
}

static void handler_build(struct ui_widget_event_handler_reference *handler, struct halo_menu_handler const *source,
	long event_type, struct ui_widget_definition *definition)
{
	char const *targets[5];
	long target_count = 0;

	handler->event_type = (short)event_type;
	reference_clear(&handler->widget_tag, UI_WIDGET_DEFINITION_TAG);
	reference_clear(&handler->sound_effect, SOUND_TAG);
	if (source->run)
	{
		handler->function = (short)function_index(source->run, source->file, source->line);
		SET_FLAG(handler->flags, _event_handler_run_function_bit, TRUE);
	}
	if (source->script)
	{
		strncpy(handler->script, source->script, sizeof(handler->script) - 1);
		SET_FLAG(handler->flags, _event_handler_run_scenario_script_bit, TRUE);
	}
	else if (source->label)
	{
		strncpy(handler->script, source->label, sizeof(handler->script) - 1);
	}
	if (source->open)
	{
		targets[target_count++] = source->open;
		SET_FLAG(handler->flags, _event_handler_open_widget_bit, TRUE);
	}
	if (source->replace)
	{
		targets[target_count++] = source->replace;
		SET_FLAG(handler->flags, _event_handler_replace_self_with_widget_bit, TRUE);
	}
	if (source->focus)
	{
		targets[target_count++] = source->focus;
		SET_FLAG(handler->flags, _event_handler_give_focus_to_widget_bit, TRUE);
	}
	if (source->back)
		SET_FLAG(handler->flags, _event_handler_go_back_to_previous_widget_bit, TRUE);
	if (source->branch)
		SET_FLAG(handler->flags, _event_handler_try_to_branch_on_failure_bit, TRUE);
	if (source->close)
	{
		if (!strcmp(source->close, "current"))
			SET_FLAG(handler->flags, _event_handler_close_current_widget_bit, TRUE);
		else if (!strcmp(source->close, "all"))
			SET_FLAG(handler->flags, _event_handler_close_all_widgets_bit, TRUE);
		else if (!strcmp(source->close, "other") && source->widget)
			SET_FLAG(handler->flags, _event_handler_close_other_widget_bit, TRUE);
		else
			problem(source->file, source->line, "close is \"current\", \"all\" or \"other\" (with widget=)",
				source->close);
	}
	if (source->reload)
	{
		if (!strcmp(source->reload, "self"))
			SET_FLAG(handler->flags, _event_handler_reload_self_bit, TRUE);
		else if (!strcmp(source->reload, "other") && source->widget)
			SET_FLAG(handler->flags, _event_handler_reload_other_widget_bit, TRUE);
		else
			problem(source->file, source->line, "reload is \"self\" or \"other\" (with widget=)", source->reload);
	}
	if (source->widget)
		targets[target_count++] = source->widget;
	if (target_count > 1)
	{
		long index;

		/* (several flags may share the one widget) */
		for (index = 1; index < target_count; index++)
		{
			if (strcmp(targets[index], targets[0]))
				problem(source->file, source->line, "a handler names one widget (open, replace, focus or widget)",
					NULL);
		}
	}
	if (target_count)
	{
		reference_set(&handler->widget_tag, UI_WIDGET_DEFINITION_TAG,
			tag_named(UI_WIDGET_DEFINITION_TAG, targets[0], source->file, source->line));
	}
	if (source->sound)
		reference_set(&handler->sound_effect, SOUND_TAG, map_tag(SOUND_TAG, source->sound, source->file, source->line));
	if (source->otherwise)
	{
		if (!source->run)
			problem(source->file, source->line, "otherwise needs run (the function whose failure it is for)", NULL);
		SET_FLAG(handler->flags, _event_handler_try_to_branch_on_failure_bit, TRUE);
		conditional_add(definition, tag_named(UI_WIDGET_DEFINITION_TAG, source->otherwise, source->file, source->line), 1);
	}
}

static void setting_add(struct halo_menu_widget const *source, long definition_index)
{
	struct pc_menu_setting *setting;

	menu_tags.settings = realloc(menu_tags.settings, (menu_tags.setting_count + 1) * sizeof(*menu_tags.settings));
	setting = &menu_tags.settings[menu_tags.setting_count++];
	memset(setting, 0, sizeof(*setting));
	setting->definition_index = definition_index;
	setting->setting = source->setting;
	setting->loaded_index = NONE;
	setting->value_count = spinner_split(source, TRUE, setting->values);
}

/* a font: large, small, terminal, or the map's by its path */
static long font_tag(char const *font, char const *file, long line)
{
	char const *path = !strcmp(font, "large") ? "ui\\large_ui" :
		!strcmp(font, "small") ? "ui\\small_ui" :
		!strcmp(font, "terminal") ? "ui\\interstate" : font;

	return map_tag(FONT_TAG, path, file, line);
}

/* a child left out of its parent: SETUP (setup_entry, the way back to the
setup screen) in a game's menus, where it would end the game, and where
launcher.menu_entry turns it off */
static boolean setup_left_out;

static boolean child_left_out(struct halo_menu_child const *entry)
{
	extern boolean pc_menu_setup_offered(void);
	char const *name = entry->nested != HALO_MENU_NONE ? build.menus->widgets[entry->nested].name : entry->widget;
	char const *leaf = name && strrchr(name, '/') ? strrchr(name, '/') + 1 : name;

	if (!leaf || strcmp(leaf, "setup_entry"))
		return FALSE;
	setup_left_out = build.game_map || !pc_menu_setup_offered();
	return setup_left_out;
}

/* whether the menus built last have SETUP (menu_functions.c: the rows after
it are a place higher without it) */
boolean pc_menu_setup_shown(void)
{
	return !setup_left_out;
}

static void *widget_build(long widget_index)
{
	struct halo_menus const *menus = build.menus;
	struct halo_menu_widget const *source = &menus->widgets[widget_index];
	struct ui_widget_definition *definition = allocate(sizeof(struct ui_widget_definition));
	char const *leaf = strrchr(source->name, '/') ? strrchr(source->name, '/') + 1 : source->name;
	long child, handler, input, conditional, replace, count;

	if (!definition)
		return NULL;
	strncpy(definition->name, leaf, sizeof(definition->name) - 1);
	definition->type = _widget_type_container;
	if (source->type)
	{
		long type = name_index(source->type, widget_type_names, NUMBEROF(widget_type_names));

		if (type == NONE)
			problem(source->file, source->line, "there is no widget type", source->type);
		else
			definition->type = (short)type;
	}
	definition->controller_index = 4;
	if (source->controller && strcmp(source->controller, "any"))
	{
		if (strlen(source->controller) != 1 || source->controller[0] < '1' || source->controller[0] > '4')
			problem(source->file, source->line, "controller is 1 to 4, or \"any\":", source->controller);
		else
			definition->controller_index = (short)(source->controller[0] - '1');
	}
	definition->bounds.y0 = (short)source->top;
	definition->bounds.x0 = (short)source->left;
	definition->bounds.y1 = (short)(source->top + (source->has_height ? source->height : 480));
	definition->bounds.x1 = (short)(source->left + (source->has_width ? source->width : 640));
	definition->flags = flags_parse(source->flags, widget_flag_names, NUMBEROF(widget_flag_names),
		source->file, source->line);
	/* (no screen pauses the game: in a network game the clock runs on, and
	at the main menu the title's background and music play on through
	Settings and the multiplayer screens, which Halo PC's tags paused; but
	in a campaign game the pause menu's SETTINGS keeps it paused) */
	if (!build.campaign_map)
		definition->flags &= ~FLAG(1); /* pause_game */
	definition->milliseconds_to_auto_close = source->auto_close;
	definition->auto_close_fade_time = source->auto_close_fade;
	reference_clear(&definition->background_bitmap, BITMAP_GROUP_TAG);
	if (source->bitmap)
	{
		reference_set(&definition->background_bitmap, BITMAP_GROUP_TAG,
			tag_named(BITMAP_GROUP_TAG, source->bitmap, source->file, source->line));
	}
	/* the game data inputs */
	for (count = 0, input = source->first_input; input != HALO_MENU_NONE; input = menus->inputs[input].next)
		count++;
	if (count)
	{
		struct ui_widget_game_data_input_reference *inputs = allocate(count * sizeof(*inputs));

		definition->game_data_inputs.count = count;
		definition->game_data_inputs.address = XBOX_ADDRESS(inputs);
		for (count = 0, input = source->first_input; inputs && input != HALO_MENU_NONE; input = menus->inputs[input].next)
		{
			struct halo_menu_input const *data = &menus->inputs[input];

			inputs[count++].function = (short)game_data_input_index(data->input, data->file, data->line);
		}
	}
	/* search and replace */
	for (count = 0, replace = source->first_replace; replace != HALO_MENU_NONE; replace = menus->replaces[replace].next)
		count++;
	if (count)
	{
		struct ui_widget_search_and_replace_reference *replaces = allocate(count * sizeof(*replaces));

		definition->search_and_replace_functions.count = count;
		definition->search_and_replace_functions.address = XBOX_ADDRESS(replaces);
		for (count = 0, replace = source->first_replace; replaces && replace != HALO_MENU_NONE;
			replace = menus->replaces[replace].next)
		{
			struct halo_menu_replace const *item = &menus->replaces[replace];
			long function = item->function ? name_index(item->function, replace_names, NUMBEROF(replace_names)) : 0;

			if (function == NONE)
				problem(item->file, item->line, "a replace function is none or controller:", item->function);
			strncpy(replaces[count].search_string, item->search, sizeof(replaces[count].search_string) - 1);
			/* (the PC version's own are none here) */
			replaces[count++].replace_function = (short)(function == 1 ? 1 : 0);
		}
	}
	/* the text */
	reference_clear(&definition->text_label_string_list, UNICODE_STRING_LIST_TAG);
	reference_clear(&definition->text_font, FONT_TAG);
	if ((source->text != NULL) + (source->strings != NULL) + (source->string_list != NULL) > 1)
		problem(source->file, source->line, "a widget has one of text, strings and string_list:", source->name);
	if (build.text_tags[widget_index] != NONE)
	{
		reference_set(&definition->text_label_string_list, UNICODE_STRING_LIST_TAG, build.text_tags[widget_index]);
	}
	else if (build.spinner_tags[widget_index] != NONE)
	{
		reference_set(&definition->text_label_string_list, UNICODE_STRING_LIST_TAG, build.spinner_tags[widget_index]);
		definition->list_flags |= FLAG(_list_items_generated_from_string_list_tag_bit);
	}
	else if (source->string_list)
	{
		reference_set(&definition->text_label_string_list, UNICODE_STRING_LIST_TAG,
			tag_named(UNICODE_STRING_LIST_TAG, source->string_list, source->file, source->line));
	}
	definition->string_list_index = (short)source->string_index;
	/* (our own text is white in the large font, unless given) */
	if (source->text || source->strings)
	{
		definition->text_color.alpha = definition->text_color.red = 1.0f;
		definition->text_color.green = definition->text_color.blue = 1.0f;
		if (!source->font)
			reference_set(&definition->text_font, FONT_TAG, font_tag("large", source->file, source->line));
	}
	if (source->color && !parse_color(source->color, &definition->text_color))
		problem(source->file, source->line, "a color is #RRGGBB or #AARRGGBB:", source->color);
	if (source->font)
		reference_set(&definition->text_font, FONT_TAG, font_tag(source->font, source->file, source->line));
	if (source->align)
	{
		long align = name_index(source->align, align_names, NUMBEROF(align_names));

		if (align == NONE)
			problem(source->file, source->line, "align is \"left\", \"right\" or \"center\":", source->align);
		else
			definition->justification = (short)align;
	}
	definition->text_box_flags = (word)flags_parse(source->text_flags, text_flag_names, NUMBEROF(text_flag_names),
		source->file, source->line);
	definition->horizontal_offset = (short)source->text_x;
	definition->vertical_offset = (short)source->text_y;
	/* the list */
	definition->list_flags |= flags_parse(source->list_flags, list_flag_names, NUMBEROF(list_flag_names),
		source->file, source->line);
	if (source->strings && (definition->type != _widget_type_spinner_list || source->first_child != HALO_MENU_NONE))
		problem(source->file, source->line, "strings are for a spinner with no children:", source->name);
	if (TEST_FLAG(definition->list_flags, _list_items_generated_from_string_list_tag_bit) &&
		(definition->type != _widget_type_spinner_list || source->first_child != HALO_MENU_NONE ||
			definition->text_label_string_list.index == NONE))
		problem(source->file, source->line, "items_from_strings is for a spinner with strings and no children:",
			source->name);
	if (source->setting)
	{
		if (!source->strings || !source->values)
			problem(source->file, source->line, "a setting needs strings and values:", source->name);
		else
			setting_add(source, build.widget_tags[widget_index]);
	}
	reference_clear(&definition->list_header_bitmap, BITMAP_GROUP_TAG);
	reference_clear(&definition->list_footer_bitmap, BITMAP_GROUP_TAG);
	if (source->header_bitmap)
	{
		reference_set(&definition->list_header_bitmap, BITMAP_GROUP_TAG,
			tag_named(BITMAP_GROUP_TAG, source->header_bitmap, source->file, source->line));
	}
	if (source->footer_bitmap)
	{
		reference_set(&definition->list_footer_bitmap, BITMAP_GROUP_TAG,
			tag_named(BITMAP_GROUP_TAG, source->footer_bitmap, source->file, source->line));
	}
	parse_bounds(source->header_bounds, &definition->list_header_bounds, source->file, source->line);
	parse_bounds(source->footer_bounds, &definition->list_footer_bounds, source->file, source->line);
	reference_clear(&definition->extended_description_widget, UI_WIDGET_DEFINITION_TAG);
	if (source->description)
	{
		if (definition->type != _widget_type_column_list)
			problem(source->file, source->line, "a description is for a column list:", source->name);
		reference_set(&definition->extended_description_widget, UI_WIDGET_DEFINITION_TAG,
			tag_named(UI_WIDGET_DEFINITION_TAG, source->description, source->file, source->line));
	}
	/* the children (but SETUP, where it is left out: child_left_out) */
	for (count = 0, child = source->first_child; child != HALO_MENU_NONE; child = menus->children[child].next)
		count += !child_left_out(&menus->children[child]);
	if (definition->type == _widget_type_spinner_list && count != 0 && count != 1 && count != 3)
		problem(source->file, source->line, "a spinner has 0, 1 or 3 children:", source->name);
	if (count)
	{
		struct ui_widget_child_reference *children = allocate(count * sizeof(*children));
		/* (in a column list, the row after one left out takes its place, so
		that no gap is left: ADVANCED SETUP's, ABOUT moving up into it; NONE
		while there is no place to take) */
		long left_out_top = NONE;

		definition->child_widgets.count = count;
		definition->child_widgets.address = XBOX_ADDRESS(children);
		for (count = 0, child = source->first_child; children && child != HALO_MENU_NONE; child = menus->children[child].next)
		{
			struct halo_menu_child const *entry = &menus->children[child];
			long tag_index;
			char const *name, *child_leaf;

			if (child_left_out(entry))
			{
				long left = entry->nested != HALO_MENU_NONE ? entry->nested : widget_named(entry->widget);

				if (definition->type == _widget_type_column_list && left != NONE)
					left_out_top = menus->widgets[left].top + entry->y;
				continue;
			}
			tag_index = entry->nested != HALO_MENU_NONE ? build.widget_tags[entry->nested] :
				tag_named(UI_WIDGET_DEFINITION_TAG, entry->widget, entry->file, entry->line);
			name = entry->nested != HALO_MENU_NONE ? menus->widgets[entry->nested].name : entry->widget;
			child_leaf = strrchr(name, '/') ? strrchr(name, '/') + 1 : name;

			reference_set(&children[count].widget_tag, UI_WIDGET_DEFINITION_TAG, tag_index);
			strncpy(children[count].name, child_leaf, sizeof(children[count].name) - 1);
			children[count].horizontal_offset = (short)entry->x;
			children[count].vertical_offset = (short)entry->y;
			if (left_out_top != NONE)
			{
				long kept = entry->nested != HALO_MENU_NONE ? entry->nested : widget_named(name);

				if (kept != NONE)
					children[count].vertical_offset = (short)(left_out_top - menus->widgets[kept].top);
				left_out_top = NONE;
			}
			if (entry->controller)
			{
				if (strlen(entry->controller) != 1 || entry->controller[0] < '1' || entry->controller[0] > '4')
					problem(entry->file, entry->line, "a child's controller is 1 to 4:", entry->controller);
				SET_FLAG(children[count].flags, _child_widget_use_custom_controller_index_bit, TRUE);
				children[count].custom_controller_index = (short)(entry->controller[0] - '1');
			}
			count++;
		}
	}
	/* the conditional widgets */
	for (conditional = source->first_conditional; conditional != HALO_MENU_NONE;
		conditional = menus->conditionals[conditional].next)
	{
		struct halo_menu_conditional const *item = &menus->conditionals[conditional];

		conditional_add(definition, tag_named(UI_WIDGET_DEFINITION_TAG, item->widget, item->file, item->line),
			item->if_failed ? 1 : 0);
	}
	/* the event handlers: one for each of each <on>'s events */
	for (count = 0, handler = source->first_handler; handler != HALO_MENU_NONE; handler = menus->handlers[handler].next)
		count++;
	if (count)
	{
		long total = 0;

		/* (count the events) */
		for (handler = source->first_handler; handler != HALO_MENU_NONE; handler = menus->handlers[handler].next)
		{
			char const *text = menus->handlers[handler].event;

			while (text && *text)
			{
				long length;

				text += strspn(text, " \t\r\n");
				length = (long)strcspn(text, " \t\r\n");
				if (!length)
					break;
				total++;
				text += length;
			}
		}
		if (total)
		{
			struct ui_widget_event_handler_reference *handlers = allocate(total * sizeof(*handlers));

			definition->event_handlers.count = total;
			definition->event_handlers.address = XBOX_ADDRESS(handlers);
			for (count = 0, handler = source->first_handler; handlers && handler != HALO_MENU_NONE;
				handler = menus->handlers[handler].next)
			{
				struct halo_menu_handler const *on = &menus->handlers[handler];
				char const *text = on->event;

				while (text && *text)
				{
					char word[64];
					long length, event;

					text += strspn(text, " \t\r\n");
					length = (long)strcspn(text, " \t\r\n");
					if (!length)
						break;
					if (length >= (long)sizeof(word))
						length = sizeof(word) - 1;
					memcpy(word, text, length);
					word[length] = 0;
					text += strcspn(text, " \t\r\n");
					event = name_index(word, event_names, NUMBEROF(event_names));
					if (event == NONE)
						problem(on->file, on->line, "there is no event", word);
					handler_build(&handlers[count++], on, event, definition);
				}
			}
		}
	}
	return definition;
}

/* the tag table with count more entries, the existing ones as they are */
static struct cache_file_tag_instance *instances_grow(long count, long *first_index, long *first_salt)
{
	long existing, index, salt = 0;
	struct cache_file_tag_instance *instances = cache_files_tag_instances(&existing);
	struct cache_file_tag_instance *grown;

	if (!instances)
		return NULL;
	/* (every tag's absolute index fits a tag index's 16 bits, short of
	NONE's, and the table's size cannot wrap: the map's count was checked
	as it loaded, cache_files.c, and is again) */
	if (existing < 0 || count < 0 || existing > UNSIGNED_SHORT_MAX - count)
	{
		platform_log("menus: %ld tags and the map's %ld are too many for a tag table", count, existing);
		return NULL;
	}
	grown = allocate((existing + count) * sizeof(*grown));
	if (!grown)
		return NULL;
	memcpy(grown, instances, existing * sizeof(*grown));
	for (index = 0; index < existing; index++)
	{
		long instance_salt = (unsigned long)instances[index].tag_index >> 16;

		if (instance_salt > salt)
			salt = instance_salt;
	}
	menu_tags.original_instances = instances;
	menu_tags.original_count = existing;
	*first_index = existing;
	*first_salt = salt + 1;
	return grown;
}

static long next_tag(void)
{
	long tag_index = ((build.first_salt + build.next) << 16) | (build.first_index + build.next);

	build.next++;
	return tag_index;
}

static void instance_set(struct cache_file_tag_instance *instances, long group_tag, long tag_index, char const *name,
	char const *suffix, void *definition)
{
	struct cache_file_tag_instance *instance = &instances[DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index)];
	char *copy = allocate((long)strlen(PC_MENU_TAG_PREFIX) + (long)strlen(name) + (long)strlen(suffix) + 1);

	if (copy)
	{
		char *character;

		strcpy(copy, PC_MENU_TAG_PREFIX);
		strcat(copy, name);
		strcat(copy, suffix);
		/* (named as the map's tags are) */
		for (character = copy; *character; character++)
		{
			if (*character == '/')
				*character = '\\';
		}
	}
	instance->group_tag = group_tag;
	instance->parent_group_tags[0] = NONE;
	instance->parent_group_tags[1] = NONE;
	instance->tag_index = tag_index;
	/* (the name is read by tag_loaded: of none, when the copy failed, which
	fails the build) */
#ifdef HALO_64BIT
	if (!copy)
	{
		if (!menu_tags.empty_name)
			menu_tags.empty_name = allocate(1);
		copy = menu_tags.empty_name;
	}
	instance->name = XBOX_ADDRESS(copy);
#else
	instance->name = copy ? copy : "";
#endif
	instance->base_address = XBOX_ADDRESS(definition);
}

/* the pause menus' DELTA's text (its string list's tag), for the count
of what waits in the Guide (guide_pause_label); NONE in a map without it */
static long pause_guide_label = NONE;

long pc_menu_pause_guide_label(void)
{
	return pause_guide_label;
}

static void menu_tags_release(void)
{
	long index;

	pause_guide_label = NONE;
	for (index = 0; index < menu_tags.bitmap_count; index++)
	{
		if (menu_tags.bitmaps[index]->hardware_format)
			rasterizer_bitmap_delete(menu_tags.bitmaps[index]);
	}
	halo_menus_art_forget();
	if (menu_tags.original_instances)
		cache_files_set_tag_instances(menu_tags.original_instances, menu_tags.original_count);
	/* (the game's free takes no NULL: settings is, with no setting spinners) */
	for (index = 0; index < menu_tags.block_count; index++)
		free(menu_tags.blocks[index]);
	if (menu_tags.blocks)
		free(menu_tags.blocks);
	if (menu_tags.ranges)
		free(menu_tags.ranges);
	if (menu_tags.bitmaps)
		free(menu_tags.bitmaps);
	if (menu_tags.placements)
		free(menu_tags.placements);
	if (menu_tags.settings)
		free(menu_tags.settings);
	memset(&menu_tags, 0, sizeof(menu_tags));
}

/* ---------- public code */

/* ---------- the in-game pause menus (a campaign map's, a multiplayer map's)

Their list gets SETTINGS after RESUME GAME, the menus' settings (as the
main menu's SETTINGS opens them), CONTROLS, and DELTA (DELTA over the
pause menu, delta.pause_menu); a multiplayer map's, for
the host, MODERATION, the host's kick and ban of its players
(moderation_screen.c, the builds with it), and END GAME, which ends the game
as its time limit would: its players stay, and the host picks the next map
after the carnage report. A team game's gets CHANGE TEAMS right after RESUME
GAME, as Halo PC's had it: the player asks the host to put them on the other
team, and the menu closes (team_change.c). Everyday rows come first, the
map's own rows next, then the host's tools, and the map's quit row last
(pause_list_patch). They are copies of RESUME GAME (its look). The map's
pause screens grow to fit them: on the Xbox's own (its box of pausebox2
pieces, and the campaign's objectives box beside it), the box is drawn as
much taller, centred where it was, with what is in it, and what is below
the list moved down; on a custom map's, what is below the list moves down. */

/* SETTINGS' and CONTROLS' screens: the Chupathingy menus' own, in the Xbox's
look */
#define PAUSE_SETTINGS_SCREEN "chupathingy/settings/profile_edit_screen"
#define PAUSE_CONTROLS_SCREEN "chupathingy/settings/controls_setup_screen"
#define PAUSE_BUTTON_SPACING 35

/* display.menus: the Xbox's menus or Chupathingy's (the
Xbox's, with the PC version's screens that the Xbox has not, in its look:
port/assets/menus/chupathingy) */
enum
{
	_menus_xbox,
	_menus_chupathingy,
};

static short menus_chosen(void);

static long ui_function_named(char const *name)
{
	long index;

	for (index = 0; index < 512; index++)
	{
		char const *function = ui_widget_event_handler_function_name(index);

		if (!function)
			break;
		if (!strcmp(function, name))
			return index;
	}
	return NONE;
}

static boolean tag_name_ends(long tag_index, char const *end)
{
	char const *name = tag_index == NONE ? NULL : tag_get_name(tag_index);
	size_t length = name ? strlen(name) : 0, end_length = strlen(end);

	return name && length >= end_length && !strcmp(name + length - end_length, end);
}

/* the index of the list's button whose tag's name ends so, else NONE */
static long pause_button_named(struct ui_widget_definition const *list, char const *end)
{
	struct ui_widget_child_reference const *children = xbox_pointer(list->child_widgets.address);
	long child;

	for (child = 0; child < list->child_widgets.count; child++)
	{
		if (tag_name_ends(children[child].widget_tag.index, end))
			return child;
	}
	return NONE;
}

/* the index of the list's button that runs the function (LEAVE GAME's),
else NONE */
static long pause_quit_button(struct ui_widget_definition const *list, long quit_function)
{
	struct ui_widget_child_reference const *children = xbox_pointer(list->child_widgets.address);
	long child;

	for (child = 0; child < list->child_widgets.count; child++)
	{
		struct ui_widget_definition const *button;
		struct ui_widget_event_handler_reference const *handlers;
		long handler;

		if (children[child].widget_tag.index == NONE)
			continue;
		button = tag_get(UI_WIDGET_DEFINITION_TAG, children[child].widget_tag.index);
		handlers = xbox_pointer(button->event_handlers.address);
		for (handler = 0; handler < button->event_handlers.count; handler++)
		{
			if (handlers[handler].function == quit_function &&
				TEST_FLAG(handlers[handler].flags, _event_handler_run_function_bit))
			{
				return child;
			}
		}
	}
	return NONE;
}

/* a button like the model (its look), its own text, each of the model's
events (its A and Start) running the function and opening the widget (if
not NONE), or closing the menu (close) */
static void *pause_button(struct cache_file_tag_instance *instances, struct ui_widget_definition const *model,
	char const *name, char const *text, long function, long widget_tag, boolean close)
{
	struct ui_widget_definition *button = allocate(sizeof(*button));
	struct ui_widget_event_handler_reference *handlers =
		allocate(model->event_handlers.count * sizeof(struct ui_widget_event_handler_reference));
	long text_tag = next_tag(), handler;

	if (!button || !handlers)
		return NULL;
	memcpy(button, model, sizeof(*button));
	instance_set(instances, UNICODE_STRING_LIST_TAG, text_tag, name, " text", string_list_build(&text, 1));
	reference_set(&button->text_label_string_list, UNICODE_STRING_LIST_TAG, text_tag);
	button->string_list_index = 0;
	button->game_data_inputs.count = 0;
	button->game_data_inputs.address = XBOX_NULL;
	/* (the game's memcpy asserts on a NULL source, even for nothing) */
	if (model->event_handlers.count)
		memcpy(handlers, xbox_pointer(model->event_handlers.address), model->event_handlers.count * sizeof(*handlers));
	for (handler = 0; handler < model->event_handlers.count; handler++)
	{
		handlers[handler].flags = FLAG(_event_handler_run_function_bit);
		if (close)
			handlers[handler].flags |= FLAG(_event_handler_close_all_widgets_bit);
		handlers[handler].function = (short)function;
		handlers[handler].script[0] = 0;
		reference_set(&handlers[handler].widget_tag, UI_WIDGET_DEFINITION_TAG, widget_tag);
		if (widget_tag != NONE)
		{
			handlers[handler].flags |= FLAG(_event_handler_open_widget_bit) |
				FLAG(_event_handler_try_to_branch_on_failure_bit);
		}
	}
	button->event_handlers.address = XBOX_ADDRESS(handlers);
	return button;
}

/* whether the pause menus have CONTROLS (Controls Setup, or the Xbox
menus' Controls screen: controls_screen.c), as display.pause_controls says,
in every menu set */
static boolean pause_controls_offered(void)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_CONTROLS)
	return config_boolean("display.pause_controls") != 0;
#else
	return FALSE;
#endif
}

/* (a campaign map's pause menu played on this machine alone, alone or split
screen; not a network co-op game's, hosted or joined: pause_patch) */
static boolean pause_campaign;

/* whether the pause menus have DELTA (DELTA over the pause menu,
port/linux/game/guide.c), as delta.pause_menu says, in every menu set: a
multiplayer map's and a network co-op game's (its invites and friends), not
a campaign played on this machine alone, which has little use for it */
static boolean pause_guide_offered(void)
{
#ifdef HALO_GUIDE
	if (pause_campaign)
		return FALSE;

	/* (the Guide is the first player's: not with split screen, where the
	row would be dead in the others' pause menus) */
	extern unsigned char pc_menu_split_players(void);

	return config_boolean("delta.pause_menu") != 0 && !pc_menu_split_players();
#else
	return FALSE;
#endif
}

/* whether a multiplayer game's pause menus have the host's MODERATION (the
Moderation screen over them, moderation_screen.c: kick and ban): a network
game this machine hosts, in a build with the screen */
static boolean pause_moderation_offered(boolean host)
{
#ifdef HALO_GAME_BROWSER
	/* (not in a local game, which no other machine joins: its others are
	bots, and it has no one to act on) */
	extern boolean network_game_is_splitscreen_local(void);

	return host && !network_game_is_splitscreen_local();
#else
	(void)host;
	return FALSE;
#endif
}

/* a Custom Edition map's stock row that this list replaces with its own:
CHANGE SETTINGS (Halo PC's settings screen, which no map has: the menus'
SETTINGS stands for it), and GAME OPTIONS while it opens Halo PC's stock
list alone (CHOOSE TEAM, RESTART GAME, NEW GAME and BACK: CHANGE TEAMS and
the host's END GAME stand for them, and Halo PC's functions behind them are
not this engine's). A map's own rows are kept. */
/* (a network co-op game this machine joined: its campaign pause screen has
no REVERT or RESTART, which only the host's game does: pause_patch) */
static boolean pause_coop_joined;
/* (a screen whose list only loses those rows, gaining none of the menus':
two players' split screen pause screen in a joined co-op game) */
static boolean pause_rows_only;
/* (a multiplayer game's pause screens with this machine's players in split
screen: their lists are for a view half the screen high or less, and
SETTINGS and CONTROLS open screens made for the whole screen, which would be
cut to the player's view; those rows are left out, #1419) */
static boolean pause_split_views;

/* (menu_functions.c's) */
unsigned char pc_menu_split_players(void);

/* whether the button is one of the campaign's pause rows that restart:
REVERT TO SAVED and RESTART LEVEL, one player's or two players' (split
screen's coop_ ones). Each opens its confirmation, whose OK runs "pause game
restart at checkpoint" or "pause game restart level" */
static boolean pause_row_restarts(long button_tag)
{
	static char const *const rows[] = { "\\restart_at_save_point_button", "\\restart_level_button",
		"\\coop_restart_at_save_point_button", "\\coop_restart_level_button" };
	char const *name = button_tag == NONE ? NULL : tag_get_name(button_tag);
	long row;

	if (!name || !strstr(name, "\\solo_game\\pause_game\\"))
		return FALSE;
	for (row = 0; row < (long)NUMBEROF(rows); row++)
	{
		if (tag_name_ends(button_tag, rows[row]))
			return TRUE;
	}
	return FALSE;
}

static boolean pause_row_replaced(long button_tag)
{
	static char const *const stock_options[] = { "\\choose_team_button", "\\restart_game_button",
		"\\new_game_button", "\\back_button" };
	struct ui_widget_definition const *button;
	struct ui_widget_event_handler_reference const *handlers;
	long handler;

	if (button_tag == NONE)
		return FALSE;
	if (pause_coop_joined && pause_row_restarts(button_tag))
		return TRUE;
	if (tag_name_ends(button_tag, "\\pause_game\\change_settings_button"))
		return TRUE;
	if (!tag_name_ends(button_tag, "\\pause_game\\game_options_button"))
		return FALSE;
	button = tag_get(UI_WIDGET_DEFINITION_TAG, button_tag);
	handlers = xbox_pointer(button->event_handlers.address);
	for (handler = 0; handler < button->event_handlers.count; handler++)
	{
		struct ui_widget_definition const *options;
		struct ui_widget_child_reference const *parts;
		long part;

		if (handlers[handler].widget_tag.index == NONE ||
			!tag_name_ends(handlers[handler].widget_tag.index, "\\pause_game\\game_options"))
		{
			continue;
		}
		options = tag_get(UI_WIDGET_DEFINITION_TAG, handlers[handler].widget_tag.index);
		parts = xbox_pointer(options->child_widgets.address);
		for (part = 0; part < options->child_widgets.count; part++)
		{
			struct ui_widget_definition const *list;
			struct ui_widget_child_reference const *rows;
			long row, stock;

			if (parts[part].widget_tag.index == NONE)
				continue;
			list = tag_get(UI_WIDGET_DEFINITION_TAG, parts[part].widget_tag.index);
			if (list->type != _widget_type_column_list)
				continue;
			rows = xbox_pointer(list->child_widgets.address);
			for (row = 0; row < list->child_widgets.count; row++)
			{
				for (stock = 0; stock < (long)NUMBEROF(stock_options); stock++)
				{
					if (rows[row].widget_tag.index != NONE && tag_name_ends(rows[row].widget_tag.index, stock_options[stock]))
						break;
				}
				if (stock == (long)NUMBEROF(stock_options))
					return FALSE;
			}
			return TRUE;
		}
	}
	return FALSE;
}

/* the list's buttons, in the order every menu set has them: RESUME GAME,
then the everyday rows (a team game's CHANGE TEAMS, change_teams; SETTINGS,
settings; CONTROLS, pause_controls_offered), then the map's own rows (a
custom map's extras among them, but those pause_row_replaced takes out),
then the host's tools (MODERATION, pause_moderation_offered; END GAME,
end_game, which ends the game for everyone), and the map's quit row (the one
that runs quit_function) last. The rows are as far apart as the map's were.
*grow is how far the list grew (less than 0 if it shrank); FALSE if it was
not patched */
static boolean pause_list_patch(struct cache_file_tag_instance *instances, struct ui_widget_definition *list, long resume,
	long quit_function, boolean change_teams, boolean settings, boolean end_game, short *grow)
{
	boolean moderation = !pause_rows_only && pause_moderation_offered(end_game);
	struct ui_widget_child_reference *children = xbox_pointer(list->child_widgets.address);
	long count = list->child_widgets.count, child;
	boolean controls = !pause_rows_only && !pause_split_views && pause_controls_offered();
	/* (the Xbox's menus have none of ours: the Controls screen, by code) */
	long controls_widget = !controls || !build.menus ? NONE :
		widget_named(PAUSE_CONTROLS_SCREEN);
	boolean guide_row = !pause_rows_only && pause_guide_offered();
	long everyday = (change_teams != FALSE) + (settings != FALSE) + (controls != FALSE) + (guide_row != FALSE);
	long added = everyday + (end_game != FALSE) + (moderation != FALSE);
	struct ui_widget_child_reference *grown = allocate((count + added) * sizeof(struct ui_widget_child_reference));
	struct ui_widget_definition const *model = tag_get(UI_WIDGET_DEFINITION_TAG, children[resume].widget_tag.index);
	long settings_widget = !settings ? NONE :
		widget_named(PAUSE_SETTINGS_SCREEN);
	short spacing = count >= 2 ? (short)(children[count - 1].vertical_offset - children[count - 2].vertical_offset) :
		PAUSE_BUTTON_SPACING;
	long quit = quit_function != NONE ? pause_quit_button(list, quit_function) : NONE;
	long removed = 0, total;
	void *buttons[6];
	long tags[6];
	char const *names[6];

	*grow = 0;
	for (child = resume + 1; child < count; child++)
		removed += child != quit && pause_row_replaced(children[child].widget_tag.index);
	if (!grown || (!added && !removed) || (settings && settings_widget == NONE) ||
		(controls && build.menus && controls_widget == NONE) || spacing <= 0)
	{
		return FALSE;
	}
	/* (the quit row last, if it is not: a map's rows after it go before
	the host's tools) */
	if (quit <= resume)
		quit = NONE;
	added = 0;
	if (change_teams)
	{
		names[added] = "pause/change_teams_button";
		tags[added] = next_tag();
		buttons[added++] = pause_button(instances, model, "pause/change_teams_button", "CHANGE TEAMS",
			function_index("port pause change teams", "pause", 0), NONE, TRUE);
	}
	if (settings)
	{
		names[added] = "pause/settings_button";
		tags[added] = next_tag();
		buttons[added++] = pause_button(instances, model, "pause/settings_button", "SETTINGS",
			function_index("profile set edit begin", "pause", 0), build.widget_tags[settings_widget], FALSE);
	}
	if (controls)
	{
		names[added] = "pause/controls_button";
		tags[added] = next_tag();
		buttons[added++] = pause_button(instances, model, "pause/controls_button", "CONTROLS",
			function_index("port pause controls", "pause", 0),
			controls_widget == NONE ? NONE : build.widget_tags[controls_widget], FALSE);
	}
	if (guide_row)
	{
		names[added] = "pause/guide_button";
		tags[added] = next_tag();
		buttons[added++] = pause_button(instances, model, "pause/guide_button", "DELTA",
			function_index("port pause guide", "pause", 0), NONE, FALSE);
		if (buttons[added - 1])
			pause_guide_label = ((struct ui_widget_definition *)buttons[added - 1])->text_label_string_list.index;
	}
	if (moderation)
	{
		names[added] = "pause/moderation_button";
		tags[added] = next_tag();
		buttons[added++] = pause_button(instances, model, "pause/moderation_button", "MODERATION",
			function_index("port pause moderation", "pause", 0), NONE, FALSE);
	}
	if (end_game)
	{
		names[added] = "pause/end_game_button";
		tags[added] = next_tag();
		buttons[added++] = pause_button(instances, model, "pause/end_game_button", "END GAME",
			function_index("port pause end game", "pause", 0), NONE, FALSE);
	}
	for (child = 0; child < added; child++)
	{
		if (!buttons[child])
			return FALSE;
	}
	for (child = 0; child < added; child++)
		instance_set(instances, UI_WIDGET_DEFINITION_TAG, tags[child], names[child], "", buttons[child]);
	/* RESUME GAME and what is above it, the everyday rows, the map's rows,
	the host's tools, the quit row (and anything after it) */
	total = 0;
	for (child = 0; child <= resume; child++)
		grown[total++] = children[child];
	for (child = 0; child < everyday; child++)
	{
		grown[total] = children[resume];
		reference_set(&grown[total++].widget_tag, UI_WIDGET_DEFINITION_TAG, tags[child]);
	}
	for (child = resume + 1; child < count; child++)
	{
		if (child != quit && !pause_row_replaced(children[child].widget_tag.index))
			grown[total++] = children[child];
	}
	for (child = everyday; child < added; child++)
	{
		grown[total] = children[resume];
		reference_set(&grown[total++].widget_tag, UI_WIDGET_DEFINITION_TAG, tags[child]);
	}
	if (quit != NONE)
		grown[total++] = children[quit];
	for (child = resume + 1; child < total; child++)
		grown[child].vertical_offset = (short)(children[resume].vertical_offset + (child - resume) * spacing);
	*grow = (short)((total - count) * spacing);
	list->child_widgets.address = XBOX_ADDRESS(grown);
	list->child_widgets.count = total;
	/* (the list draws within its bounds) */
	list->bounds.y1 = (short)(list->bounds.y1 + *grow);
	return TRUE;
}

/* the Xbox's own box: a widget of pausebox2 pieces (and, the campaign's,
the objectives box's pausebox pieces), or Halo PC's of pausebox4 pieces (a
Custom Edition map's) */
static boolean pause_box_stock(struct ui_widget_definition const *box)
{
	struct ui_widget_child_reference const *pieces = xbox_pointer(box->child_widgets.address);

	return box->child_widgets.count >= 3 && (tag_name_ends(pieces[0].widget_tag.index, "\\pausebox2_left") ||
		tag_name_ends(pieces[0].widget_tag.index, "\\pausebox4_left"));
}

/* the stock box drawn taller, once in a map (the screens share it): each
piece drawn to PAUSE_BOX_SPLIT rows (below the objectives' header), then its
plain middle, from that row to PAUSE_BOX_KEY, stretched grow rows longer,
then the rest of it from its row PAUSE_BOX_KEY on (the buttons' key), so the
box is as the Xbox draws it with its middle grow longer. (Drawing the top
part grow rows further instead showed the key's line and dark band in the
middle of the box once the menu grew by three rows or more.) */
#define PAUSE_BOX_SPLIT 45
#define PAUSE_BOX_KEY 120

/* a part of a piece: a copy of it, its bitmap drawn from row from, its rows
rows of it drawn height rows tall */
static long pause_box_part(struct cache_file_tag_instance *instances, long piece_tag, short from, short rows,
	short height)
{
	struct ui_widget_definition *part = allocate(sizeof(*part));
	struct bitmap_group *group = allocate(sizeof(*group));
	struct bitmap_data *bitmap = allocate(sizeof(*bitmap));
	struct menu_frame_placement *placements = realloc(menu_tags.placements,
		(menu_tags.placement_count + 1) * sizeof(*menu_tags.placements));
	struct bitmap_group const *source;
	long widget_tag, bitmap_tag;

	if (!part || !group || !bitmap || !placements || rows <= 0 || height <= 0)
		return NONE;
	menu_tags.placements = placements;
	memcpy(part, tag_get(UI_WIDGET_DEFINITION_TAG, piece_tag), sizeof(*part));
	if (part->background_bitmap.index == NONE)
		return NONE;
	source = bitmap_group_get(part->background_bitmap.index);
	if (source->bitmaps.count < 1)
		return NONE;
	memcpy(group, source, sizeof(*group));
	memcpy(bitmap, xbox_pointer(source->bitmaps.address), sizeof(*bitmap));
	group->bitmaps.count = 1;
	group->bitmaps.address = XBOX_ADDRESS(bitmap);
	placements[menu_tags.placement_count].bitmap = bitmap;
	placements[menu_tags.placement_count].x = 0;
	placements[menu_tags.placement_count].y = 0;
	placements[menu_tags.placement_count].width = bitmap->width;
	/* (the whole bitmap's height, as it is drawn: rows rows to height) */
	placements[menu_tags.placement_count].height = (short)((long)height * bitmap->height / rows);
	placements[menu_tags.placement_count].texel_y = from;
	menu_tags.placement_count++;
	bitmap_tag = next_tag();
	instance_set(instances, BITMAP_GROUP_TAG, bitmap_tag, "pause/box_part", "", group);
	reference_set(&part->background_bitmap, BITMAP_GROUP_TAG, bitmap_tag);
	part->bounds.y1 = (short)(part->bounds.y0 + height);
	widget_tag = next_tag();
	instance_set(instances, UI_WIDGET_DEFINITION_TAG, widget_tag, "pause/box_part", "", part);
	return widget_tag;
}

/* the stock box's pieces cut to end where the next begins: the campaign's
pause screen places pausebox2_right 8 units into pausebox2_left_center
(the multiplayer maps' place them edge to edge), and the box's middle,
drawn twice there, showed as a lighter bar down its right side */
static void pause_box_trim(struct ui_widget_definition const *box)
{
	struct ui_widget_child_reference const *pieces = xbox_pointer(box->child_widgets.address);
	long piece;

	for (piece = 0; piece + 1 < box->child_widgets.count; piece++)
	{
		struct ui_widget_definition *definition;
		short end;

		if (pieces[piece].widget_tag.index == NONE || pieces[piece + 1].widget_tag.index == NONE)
			continue;
		definition = tag_get(UI_WIDGET_DEFINITION_TAG, pieces[piece].widget_tag.index);
		end = (short)(pieces[piece + 1].horizontal_offset - pieces[piece].horizontal_offset);
		if (end > definition->bounds.x0 && end < definition->bounds.x1)
			definition->bounds.x1 = end;
	}
}

static void pause_box_grow(struct cache_file_tag_instance *instances, struct ui_widget_definition *box, short grow)
{
	struct ui_widget_child_reference *pieces = xbox_pointer(box->child_widgets.address);
	long count = box->child_widgets.count, piece;
	struct ui_widget_child_reference *grown = allocate(3 * count * sizeof(struct ui_widget_child_reference));
	short split = PAUSE_BOX_SPLIT, key = PAUSE_BOX_KEY;

	/* (a shorter box keeps some of its plain middle) */
	if (!grown || count > 6 || key - split + grow <= 0)
		return;
	/* (every piece tall enough first: all of them drawn taller, or none) */
	for (piece = 0; piece < count; piece++)
	{
		struct ui_widget_definition const *definition;

		if (pieces[piece].widget_tag.index == NONE)
			continue;
		definition = tag_get(UI_WIDGET_DEFINITION_TAG, pieces[piece].widget_tag.index);
		if (definition->bounds.y1 - definition->bounds.y0 <= key)
			return;
	}
	memcpy(grown, pieces, count * sizeof(*grown));
	for (piece = 0; piece < count; piece++)
	{
		struct ui_widget_definition const *definition;
		struct ui_widget_child_reference *middle = &grown[count + 2 * piece], *lower = middle + 1;

		*middle = *lower = pieces[piece];
		if (pieces[piece].widget_tag.index == NONE)
			continue;
		definition = tag_get(UI_WIDGET_DEFINITION_TAG, pieces[piece].widget_tag.index);
		reference_set(&middle->widget_tag, UI_WIDGET_DEFINITION_TAG,
			pause_box_part(instances, pieces[piece].widget_tag.index, split, key - split, key - split + grow));
		reference_set(&lower->widget_tag, UI_WIDGET_DEFINITION_TAG,
			pause_box_part(instances, pieces[piece].widget_tag.index, key, definition->bounds.y1 - definition->bounds.y0 - key,
				definition->bounds.y1 - definition->bounds.y0 - key));
		if (middle->widget_tag.index == NONE || lower->widget_tag.index == NONE)
			return;
		middle->vertical_offset = (short)(pieces[piece].vertical_offset + split);
		lower->vertical_offset = (short)(pieces[piece].vertical_offset + key + grow);
	}
	/* (the top parts cut short only once every other part is made) */
	for (piece = 0; piece < count; piece++)
	{
		struct ui_widget_definition *upper;

		if (pieces[piece].widget_tag.index == NONE)
			continue;
		upper = tag_get(UI_WIDGET_DEFINITION_TAG, pieces[piece].widget_tag.index);
		upper->bounds.y1 = (short)(upper->bounds.y0 + split);
	}
	box->child_widgets.address = XBOX_ADDRESS(grown);
	box->child_widgets.count = 3 * count;
	box->bounds.y1 = (short)(box->bounds.y1 + grow);
}

/* the screen's stock box (pause_box_stock), its child index; NONE if it has none */
static long pause_screen_box_child(long screen_tag)
{
	struct ui_widget_definition const *definition = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
	struct ui_widget_child_reference const *children = xbox_pointer(definition->child_widgets.address);
	long child;

	for (child = definition->child_widgets.count - 1; child >= 0; child--)
	{
		if (children[child].widget_tag.index != NONE &&
			tag_get(UI_WIDGET_DEFINITION_TAG, children[child].widget_tag.index) &&
			pause_box_stock(tag_get(UI_WIDGET_DEFINITION_TAG, children[child].widget_tag.index)))
		{
			return child;
		}
	}
	return NONE;
}

/* the screen's own copy of a stock box it shares with another screen (the
campaign's one and two player pause screens share theirs), its pieces
copied too: pause_box_grow cuts the pieces it draws taller, so each screen's
list can make its own box taller or shorter. FALSE if it isn't copied */
static boolean pause_box_unshare(struct cache_file_tag_instance *instances, long screen_tag, long shared_tag)
{
	struct ui_widget_definition *definition = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
	struct ui_widget_child_reference *children = xbox_pointer(definition->child_widgets.address);
	long box_child = pause_screen_box_child(screen_tag);
	struct ui_widget_definition *box;
	struct ui_widget_child_reference *pieces;
	long piece, box_tag;

	if (box_child == NONE || children[box_child].widget_tag.index != shared_tag)
		return FALSE;
	box = allocate(sizeof(*box));
	if (!box)
		return FALSE;
	memcpy(box, tag_get(UI_WIDGET_DEFINITION_TAG, shared_tag), sizeof(*box));
	pieces = allocate(box->child_widgets.count * (long)sizeof(*pieces));
	if (!pieces)
		return FALSE;
	memcpy(pieces, xbox_pointer(box->child_widgets.address), box->child_widgets.count * sizeof(*pieces));
	for (piece = 0; piece < box->child_widgets.count; piece++)
	{
		struct ui_widget_definition *copy;
		long piece_tag;

		if (pieces[piece].widget_tag.index == NONE)
			continue;
		copy = allocate(sizeof(*copy));
		if (!copy)
			return FALSE;
		memcpy(copy, tag_get(UI_WIDGET_DEFINITION_TAG, pieces[piece].widget_tag.index), sizeof(*copy));
		piece_tag = next_tag();
		/* (by the piece's own name, which pause_box_stock knows it by) */
		instance_set(instances, UI_WIDGET_DEFINITION_TAG, piece_tag, tag_get_name(pieces[piece].widget_tag.index), "",
			copy);
		reference_set(&pieces[piece].widget_tag, UI_WIDGET_DEFINITION_TAG, piece_tag);
	}
	box->child_widgets.address = XBOX_ADDRESS(pieces);
	box_tag = next_tag();
	instance_set(instances, UI_WIDGET_DEFINITION_TAG, box_tag, "pause/box", "", box);
	reference_set(&children[box_child].widget_tag, UI_WIDGET_DEFINITION_TAG, box_tag);
	return TRUE;
}

/* a screen's pause list, found by its RESUME GAME, else the button before
the one running quit_function (a custom map's), patched
once (the screens share it), and the screen moved to fit it */
static void pause_screen_patch(struct cache_file_tag_instance *instances, long screen_tag, long quit_function,
	boolean change_teams, boolean settings, boolean end_game, long *patched_list, short *grow, boolean *box_grown)
{
	struct ui_widget_definition *definition = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
	struct ui_widget_child_reference *children = xbox_pointer(definition->child_widgets.address);
	struct ui_widget_definition const *list;
	long child, list_child = NONE, box_child = NONE;
	short list_top, list_bottom;

	for (child = 0; child < definition->child_widgets.count && list_child == NONE; child++)
	{
		struct ui_widget_definition *candidate;
		long resume;

		if (children[child].widget_tag.index == NONE)
			continue;
		candidate = tag_get(UI_WIDGET_DEFINITION_TAG, children[child].widget_tag.index);
		if (candidate->type != _widget_type_column_list)
			continue;
		if (children[child].widget_tag.index == *patched_list)
		{
			list_child = child;
			continue;
		}
		resume = pause_button_named(candidate, "\\resume_game_button");
		/* (two players' co-op pause screen's) */
		if (resume == NONE)
			resume = pause_button_named(candidate, "\\coop_resume_game_button");
		if (resume == NONE && quit_function != NONE && (resume = pause_quit_button(candidate, quit_function)) != NONE)
			resume--;
		if (resume < 0 || resume == NONE || *patched_list != NONE)
			continue;
		if (!pause_list_patch(instances, candidate, resume, quit_function, change_teams, settings, end_game, grow))
			return;
		*patched_list = children[child].widget_tag.index;
		list_child = child;
	}
	if (list_child == NONE)
		return;
	for (child = 0; child < definition->child_widgets.count; child++)
	{
		if (child != list_child && children[child].widget_tag.index != NONE &&
			pause_box_stock(tag_get(UI_WIDGET_DEFINITION_TAG, children[child].widget_tag.index)))
		{
			box_child = child;
		}
	}
	/* the stock box: taller, centred where it was with what is in it, and
	what is below the list (the buttons' key) moved down; else only what
	is below the list's top */
	/* (the list's last button's bottom, before it grew: the list's bounds
	may reach further) */
	list = tag_get(UI_WIDGET_DEFINITION_TAG, children[list_child].widget_tag.index);
	list_top = children[list_child].vertical_offset;
	list_bottom = list_top;
	{
		struct ui_widget_child_reference const *buttons = xbox_pointer(list->child_widgets.address);
		long button;

		for (button = 0; button < list->child_widgets.count; button++)
		{
			if (buttons[button].widget_tag.index != NONE)
			{
				list_bottom = (short)MAX(list_bottom, list_top + buttons[button].vertical_offset +
					((struct ui_widget_definition const *)tag_get(UI_WIDGET_DEFINITION_TAG,
						buttons[button].widget_tag.index))->bounds.y1 - *grow);
			}
		}
	}
	for (child = 0; child < definition->child_widgets.count; child++)
	{
		if (box_child == NONE)
		{
			if (children[child].vertical_offset > list_top)
				children[child].vertical_offset += *grow;
		}
		else if (child != box_child && child != list_child && children[child].vertical_offset >= list_bottom)
			children[child].vertical_offset += *grow - *grow / 2;
		else
			children[child].vertical_offset -= *grow / 2;
	}
	/* (or shorter: a joined co-op machine's list loses REVERT and RESTART,
	and its key would otherwise sit above an empty band of the box) */
	if (box_child != NONE && !*box_grown && *grow != 0)
	{
		/* (trimmed first: the box's taller parts are copies of its pieces) */
		pause_box_trim(tag_get(UI_WIDGET_DEFINITION_TAG, children[box_child].widget_tag.index));
		pause_box_grow(instances, tag_get(UI_WIDGET_DEFINITION_TAG, children[box_child].widget_tag.index), *grow);
		*box_grown = TRUE;
	}
}

/* settings: Gearbox's menus' SETTINGS too (the Xbox's menus have only a
team game's CHANGE TEAMS and the host's END GAME) */
static void pause_patch(struct cache_file_tag_instance *instances, boolean settings)
{
	long collection = tag_loaded('Soul', MULTIPLAYER_COLLECTION);
	long solo_screen = tag_loaded(UI_WIDGET_DEFINITION_TAG, SOLO_PAUSE_SCREEN);
	long split_screen = tag_loaded(UI_WIDGET_DEFINITION_TAG, SOLO_SPLIT_PAUSE_SCREEN);
	long quit_function = ui_function_named("mp game player quit");
	boolean host = global_network_game_server_get() != NULL;
	boolean change_teams = solo_screen == NONE && team_change_pause_offered();
	long patched_list = NONE;
	boolean box_grown = FALSE;
	short grow = 0;

	/* the campaign's (a network co-op game's too): no END GAME, which is
	the multiplayer game engine's; a joined co-op game's, no REVERT or
	RESTART (pause_row_replaced) */
	pause_coop_joined = solo_screen != NONE && game_connection() == GAME_CONNECTION_NETWORK_CLIENT;
	pause_campaign = solo_screen != NONE && game_connection() != GAME_CONNECTION_NETWORK_CLIENT &&
		game_connection() != GAME_CONNECTION_NETWORK_SERVER;
	if (solo_screen != NONE)
	{
		/* (two players' screen on a joined machine loses rows of its own:
		its own box, before either screen's is made taller or shorter) */
		if (pause_coop_joined && split_screen != NONE && pause_screen_box_child(solo_screen) != NONE)
		{
			struct ui_widget_definition const *solo = tag_get(UI_WIDGET_DEFINITION_TAG, solo_screen);

			pause_box_unshare(instances, split_screen, XBOX_POINTER(struct ui_widget_child_reference const,
				solo->child_widgets.address)[pause_screen_box_child(solo_screen)].widget_tag.index);
		}
		if (settings || pause_controls_offered() || pause_guide_offered() || pause_coop_joined)
			pause_screen_patch(instances, solo_screen, NONE, FALSE, settings, FALSE, &patched_list, &grow, &box_grown);
		/* (and two players' on a joined machine: only those rows out) */
		if (pause_coop_joined && split_screen != NONE)
		{
			long split_list = NONE;
			short split_grow = 0;
			boolean split_box_grown = FALSE;

			pause_rows_only = TRUE;
			pause_screen_patch(instances, split_screen, NONE, FALSE, FALSE, FALSE, &split_list, &split_grow,
				&split_box_grown);
			pause_rows_only = FALSE;
		}
	}
	else if (collection != NONE)
	{
		struct tag_block const *screens = tag_get('Soul', collection);
		long screen;

		pause_split_views = pc_menu_split_players() != 0;
		if (pause_split_views)
			settings = FALSE;
		for (screen = 0; screen < screens->count; screen++)
		{
			long screen_tag = XBOX_POINTER(struct tag_reference const, screens->address)[screen].index;

			if (screen_tag != NONE)
			{
				pause_screen_patch(instances, screen_tag, quit_function, change_teams, settings, host, &patched_list, &grow,
					&box_grown);
			}
		}
		pause_split_views = FALSE;
	}
	if (patched_list != NONE)
	{
		platform_log("menus: the pause menu has%s%s%s%s%s%s", change_teams ? " CHANGE TEAMS" : "",
			settings ? " SETTINGS" : "",
			pause_controls_offered() && (solo_screen != NONE || !pc_menu_split_players()) ? " CONTROLS" : "",
			pause_guide_offered() ? " DELTA" : "",
			solo_screen == NONE && pause_moderation_offered(host) ? " MODERATION" : "",
			host && solo_screen == NONE ? " END GAME" : "");
	}
}

/* the Xbox's menus: a multiplayer map's pause menu gets a team game's CHANGE
TEAMS and the host's END GAME alone, and every map's CONTROLS (its own
tags, as the Gearbox menus' pause_patch makes them; let go by
menu_tags_unloaded) */
static void pause_patch_xbox(void)
{
	struct cache_file_tag_instance *instances;
	long index;

	memset(&build, 0, sizeof(build));
	build.game_map = TRUE;
	instances = instances_grow(PAUSE_PATCH_TAGS, &build.first_index, &build.first_salt);
	if (!instances)
	{
		menu_tags_release();
		memset(&build, 0, sizeof(build));
		return;
	}
	/* (nothing a name finds, until pause_patch makes them) */
	for (index = build.first_index; index < build.first_index + PAUSE_PATCH_TAGS; index++)
	{
		instances[index].group_tag = NONE;
		instances[index].tag_index = NONE;
#ifdef HALO_64BIT
		if (!menu_tags.empty_name)
			menu_tags.empty_name = allocate(1);
		instances[index].name = XBOX_ADDRESS(menu_tags.empty_name);
#else
		instances[index].name = "";
#endif
	}
	cache_files_set_tag_instances(instances, build.first_index + PAUSE_PATCH_TAGS);
	pause_patch(instances, FALSE);
	if (build.failed)
	{
		platform_log("menus: the pause menu's buttons not added");
		menu_tags_release();
	}
	else
	{
		cache_files_set_tag_instances(instances, build.first_index + build.next);
		/* (its buttons are the port's tags, which may run the port's
		functions: pc_menu_tag) */
		menu_tags.pause_buttons = TRUE;
	}
	memset(&build, 0, sizeof(build));
}


/* ---------- the main menus' DELTA (delta.menu_item, off by default: the
main menu's note says how to open DELTA instead, guide.c)

With it, each main menu has DELTA (DELTA over it, on PARTY: a party started, friends
invited, the party brought to a game): the row in
chupathingy/main_menu.xml put in the Chupathingy menus' main menu list
before QUIT here. The list is patched as the menus load, so a change shows
the next time they do. The Xbox's main menu stays the Xbox's (its
rows are ui.map's pictures): there DELTA is the Multiplayer menu's row
(ui_widget.c), the key and the Guide button. Not on the consoles (no DELTA
there yet) nor with split screen's players (DELTA is the first player's). */

#define DELTA_ROW "chupathingy/main_menu_delta"

/* (delta.menu_item, as it is when the menus load: a change shows the
next time they do) */
static boolean main_menu_delta_offered(void)
{
#ifdef HALO_GUIDE
	extern unsigned char pc_menu_split_players(void);

	return config_boolean("delta.menu_item") != 0 && !pc_menu_split_players();
#else
	return FALSE;
#endif
}

/* ui_widget.c's: whether the Multiplayer menu gets its DELTA row now */
boolean pc_menu_delta_item_offered(void)
{
	return main_menu_delta_offered();
}

/* a row put in a list at "at" (the rows from there a row lower, the
row's spacing the list's own) */
static boolean list_row_insert(struct ui_widget_definition *list, long at, long row_tag)
{
	struct ui_widget_child_reference *children = xbox_pointer(list->child_widgets.address);
	long count = list->child_widgets.count, child;
	struct ui_widget_child_reference *grown;
	short spacing;

	if (count < 2 || at < 0 || at > count || row_tag == NONE)
		return FALSE;
	spacing = (short)(children[count - 1].vertical_offset - children[count - 2].vertical_offset);
	grown = allocate((count + 1) * sizeof(*grown));
	if (!grown || spacing <= 0)
		return FALSE;
	for (child = 0; child < at; child++)
		grown[child] = children[child];
	grown[at] = children[at < count ? at : count - 1];
	reference_set(&grown[at].widget_tag, UI_WIDGET_DEFINITION_TAG, row_tag);
	if (at == count)
		grown[at].vertical_offset = (short)(children[count - 1].vertical_offset + spacing);
	for (child = at; child < count; child++)
	{
		grown[child + 1] = children[child];
		grown[child + 1].vertical_offset = (short)(grown[child + 1].vertical_offset + spacing);
	}
	list->child_widgets.address = XBOX_ADDRESS(grown);
	list->child_widgets.count = count + 1;
	return TRUE;
}

/* the Chupathingy menus' main menu list: the DELTA row before QUIT */
#define CHUPATHINGY_MAIN_MENU_LIST "chupathingy/main_menu_list"

static void main_menu_delta_patch(void)
{
	long list = widget_named(CHUPATHINGY_MAIN_MENU_LIST);
	long row = widget_named(DELTA_ROW);
	struct ui_widget_definition *definition;

	if (!main_menu_delta_offered() || list == NONE || row == NONE)
		return;
	definition = tag_get(UI_WIDGET_DEFINITION_TAG, build.widget_tags[list]);
	if (!definition || definition->type != _widget_type_column_list ||
		!list_row_insert(definition, definition->child_widgets.count - 1, build.widget_tags[row]))
	{
		platform_log("menus: the main menu's DELTA not added");
	}
}

/* which display.menus asks for, in any case; a value that is none of them
is said once in the log, and is the Xbox's. Gearbox's menus ("gearbox", or
the older "pc") are no longer a menu set to choose: those values are the
Xbox's too, and the player is told once, in the main
menu's note (guide.c's _toast_menus_retired). Their screens, built from port/assets/menus/ce, stay
in the game: the Chupathingy menus are made of many of them, and the rest
are kept for extra screens */
static short menus_chosen(void)
{
	static boolean said;
	char const *value = config_string("display.menus");
	char lower[16];
	size_t index;

	/* (a map pack's own menus, game.pack_menus, are its ui.map's as they
	are: none of ours are built over them, map_packs.c) */
	if (map_pack_menus())
		return _menus_xbox;

	for (index = 0; index + 1 < sizeof(lower) && value[index]; index++)
		lower[index] = (char)(value[index] >= 'A' && value[index] <= 'Z' ? value[index] - 'A' + 'a' : value[index]);
	lower[index] = 0;
	if (value[index])
		lower[0] = 0;
	if (!strcmp(lower, "chupathingy"))
		return _menus_chupathingy;
	if (!said && (!strcmp(lower, "gearbox") || !strcmp(lower, "pc")))
	{
		platform_log("menus: display.menus \"%s\": the Gearbox menus were retired; the Xbox's", value);
		said = TRUE;
	}
	else if (strcmp(lower, "xbox") && !said)
	{
		platform_log("menus: display.menus \"%s\" is not \"chupathingy\" or \"xbox\": the Xbox's", value);
		said = TRUE;
	}
	return _menus_xbox;
}

/* the Xbox's main menu's QUIT (ui_widget.c's: its GAME DEMOS row, shown
on the desktop): QUIT's picture, the PC version's, in GAME DEMOS' (the
same size and frames, lit and not) */
#define XBOX_MAIN_MENU_DEMOS "ui\\shell\\main_menu\\main_menu_item_game_demos"
#define PC_MAIN_MENU_QUIT PC_MENU_TAG_PREFIX "main_menu\\menu_quit"

static boolean xbox_menus_screens(void);

static void main_menu_quit_patch(void)
{
	long row = tag_loaded(UI_WIDGET_DEFINITION_TAG, XBOX_MAIN_MENU_DEMOS);
	long picture = tag_loaded(BITMAP_GROUP_TAG, PC_MAIN_MENU_QUIT);

	if (row == NONE || picture == NONE || !xbox_menus_screens())
	{
		platform_log("menus: the Xbox's main menu has no QUIT (%s)", row == NONE ? "no GAME DEMOS row" :
			picture == NONE ? "no QUIT picture" : "not in these menus");
		return;
	}
	reference_set(&((struct ui_widget_definition *)tag_get(UI_WIDGET_DEFINITION_TAG, row))->background_bitmap,
		BITMAP_GROUP_TAG, picture);
}

/* whether the Xbox's menus (display.menus "xbox") have our screens they
use built too: GAME SETUP before the lobby of a game hosted, the one game
type editor (EDIT GAMETYPES' and GAME SETUP's), System Link's DIRECT IP,
in the builds with the Delta Guide (the desktop's). Not under a map pack's
own menus, which stay as they are */
static boolean xbox_menus_screens(void)
{
#ifdef HALO_GUIDE
	return !map_pack_menus();
#else
	return FALSE;
#endif
}

/* whether GAME SETUP (and co-op's host flow through it) is in the menus up:
the Chupathingy menus, and the Xbox's in the builds that build it for
them (xbox_menus_screens); from the settings, so known before the menus
load */
boolean pc_menus_host_setup(
	void)
{
	return menus_chosen() == _menus_chupathingy || xbox_menus_screens();
}

/* which menus display.menus asks for: 0 the Xbox's, 2 the Chupathingy
menus (1 was Gearbox's, which nothing chooses now) (for what follows them outside the menus: the
scoreboard's platform logos) */
short pc_menus_set(
	void)
{
	short menus = menus_chosen();

	return menus == _menus_chupathingy ? 2 : 0;
}

/* whether the Chupathingy menus are up */
boolean pc_menus_chupathingy(
	void)
{
	return menu_tags.loaded && menu_tags.chupathingy;
}

/* ---------- the Chupathingy menus' GAME SETUP

The host's map, chosen on the Xbox's Select Map for a new game (System
Link's and Online Games'), goes on to GAME SETUP (chupathingy/host_setup.xml,
menu_functions.c), whose GAME TYPE row chooses the gametype, rather than to
the Xbox's Select Gametype; and a gametype chosen there (where anything else
opens it) goes on to GAME SETUP too, rather than straight to the lobby,
which GAME SETUP's START GAME opens. */

#define HOST_MAP_SELECT "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\connected_map_select_wrapper"
#define HOST_GAMETYPE_SELECT "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\gametype_select_screen_wrapper"
#define HOST_LOBBY "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen"
#define HOST_SETUP PC_MENU_TAG_PREFIX "chupathingy\\host\\setup_screen"

/* the Multiplayer menu's EDIT GAMETYPES: the Xbox's list of the gametypes
(its A edits one, its Y names a new one first, its X deletes one) opens the
game type editor GAME SETUP's Y opens (host_setup.xml's, menu_functions.c's)
in place of the Xbox's, on the gametype chosen: one editor everywhere. The
gametypes it saves are files of the save folder's gametypes/ and saved
gametypes alike (gametype_files.c), as the Xbox's editor's were */
#define EDITOR_LIST "ui\\shell\\main_menu\\settings_select\\multiplayer_setup\\playlist_select\\gametype_select_screen"
#define EDITOR_NEW "ui\\shell\\main_menu\\settings_select\\multiplayer_setup\\create_and_edit_new_gametype_screen"
#define EDITOR_RETAIL "ui\\shell\\main_menu\\settings_select\\multiplayer_setup\\playlist_edit\\gametype_edit_screen"
#define EDITOR_TABBED PC_MENU_TAG_PREFIX "chupathingy\\host\\edit_general"

static long handlers_reopen(long widget_tag, long from, long to, short depth);

static void gametype_editor_patch(void)
{
	long retail = tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_RETAIL);
	long tabbed = tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_TABBED);
	long count;

	if (retail == NONE || tabbed == NONE)
		return;
	/* (and the Xbox's editor of a new gametype, which its Y opens once the
	new gametype is named) */
	count = handlers_reopen(tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_LIST), retail, tabbed, 3) +
		handlers_reopen(tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_LIST),
			tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_NEW), tabbed, 3);
	platform_log("menus: EDIT GAMETYPES opens the game type editor (%ld handlers)", count);
}

/* each handler of the widget and its children (so far down) that opens
from opens to instead: how many */
static long handlers_reopen(long widget_tag, long from, long to, short depth)
{
	struct ui_widget_definition *definition;
	struct ui_widget_event_handler_reference *handlers;
	struct ui_widget_child_reference const *children;
	long index, count = 0;

	if (widget_tag == NONE || depth < 0)
		return 0;
	definition = tag_get(UI_WIDGET_DEFINITION_TAG, widget_tag);
	handlers = xbox_pointer(definition->event_handlers.address);
	for (index = 0; index < definition->event_handlers.count; index++)
	{
		if (handlers[index].widget_tag.index == from)
		{
			reference_set(&handlers[index].widget_tag, UI_WIDGET_DEFINITION_TAG, to);
			count++;
		}
	}
	children = xbox_pointer(definition->child_widgets.address);
	for (index = 0; index < definition->child_widgets.count; index++)
		count += handlers_reopen(children[index].widget_tag.index, from, to, (short)(depth - 1));
	return count;
}

static void host_setup_patch(void)
{
	long select = tag_loaded(UI_WIDGET_DEFINITION_TAG, HOST_GAMETYPE_SELECT);
	long lobby = tag_loaded(UI_WIDGET_DEFINITION_TAG, HOST_LOBBY);
	long setup = tag_loaded(UI_WIDGET_DEFINITION_TAG, HOST_SETUP);
	long function = ui_function_named("mp profile set for game");
	struct ui_widget_definition *definition;
	struct ui_widget_event_handler_reference *handlers;
	long index;

	if (select == NONE || lobby == NONE || setup == NONE || function == NONE)
		return;
	/* (Select Map's choice: GAME SETUP, with no Select Gametype between) */
	if (!handlers_reopen(tag_loaded(UI_WIDGET_DEFINITION_TAG, HOST_MAP_SELECT), select, setup, 3))
		platform_log("menus: Select Map does not open Select Gametype; GAME SETUP follows it as it is");
	gametype_editor_patch();
	definition = tag_get(UI_WIDGET_DEFINITION_TAG, select);
	handlers = xbox_pointer(definition->event_handlers.address);
	for (index = 0; index < definition->event_handlers.count; index++)
	{
		if (handlers[index].function == function && handlers[index].widget_tag.index == lobby)
			reference_set(&handlers[index].widget_tag, UI_WIDGET_DEFINITION_TAG, setup);
	}
}

#ifdef HALO_GAME_BROWSER
/* ---------- the Chupathingy menus' System Link: DIRECT IP

System Link's list ends with a DIRECT IP row, and X opens it too: the
Custom Edition menus' DIRECT IP screen, a game joined by its address
(port/linux/game/direct_join.c). X's prompt, "X =DIRECT IP"
(chupathingy/prompts.xml), sits left of CREATE GAME's in the screen's
button bar where the list has no DIRECT IP row (where it has, the row says
it, and a fourth prompt ran off a 4:3 screen with the keyboard's key caps).
A handler, and that child, are added to the Xbox's screen as it loads; the
Xbox menus keep it as it is (display.menus "xbox"). The handler goes where
the screen's Y (CREATE GAME) is handled. The row is the list's code, for
the list pc_menus_direct_ip_list names: its text and place
(ui_widget_game_data_input_functions.c, server_list_menu_update) and its A
(ui_widget_event_handler_functions.c). */

#define SYSTEM_LINK_SCREEN "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\server_list\\server_list_screen"
#define SYSTEM_LINK_DIRECT_IP PC_MENU_TAG_PREFIX "main_menu\\multiplayer_type_select\\direct_ip\\direct_ip_screen"
#define SYSTEM_LINK_DIRECT_IP_PROMPT PC_MENU_TAG_PREFIX "chupathingy\\system_link\\direct_ip"
/* (the event types' places: menu_tags' EVENTS, x and y) */
#define SYSTEM_LINK_EVENT_X 2
#define SYSTEM_LINK_EVENT_Y 3
/* where the prompt goes (the menus' 640x480), left of CREATE GAME's */
#define SYSTEM_LINK_PROMPT_X 40
#define SYSTEM_LINK_PROMPT_Y 414
/* the list's message while it looks for games, and how far apart its rows
are */
#define SYSTEM_LINK_MESSAGE "\\looking_for_servers_text"
#define SYSTEM_LINK_ROW 32

static boolean handles_event(struct ui_widget_definition const *definition, short event_type)
{
	struct ui_widget_event_handler_reference const *handlers = xbox_pointer(definition->event_handlers.address);
	long index;

	for (index = 0; index < definition->event_handlers.count; index++)
	{
		if (handlers[index].event_type == event_type)
			return TRUE;
	}
	return FALSE;
}

/* definition's handler of event_type opens the widget widget_tag */
static boolean handler_opens(struct ui_widget_definition const *definition, short event_type, long widget_tag)
{
	struct ui_widget_event_handler_reference const *handlers = xbox_pointer(definition->event_handlers.address);
	long index;

	for (index = 0; index < definition->event_handlers.count; index++)
	{
		if (handlers[index].event_type == event_type && handlers[index].widget_tag.index == widget_tag)
			return TRUE;
	}
	return FALSE;
}

static void system_link_direct_ip_patch(void)
{
	long screen_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, SYSTEM_LINK_SCREEN);
	long direct_ip = tag_loaded(UI_WIDGET_DEFINITION_TAG, SYSTEM_LINK_DIRECT_IP);
	long prompt = tag_loaded(UI_WIDGET_DEFINITION_TAG, SYSTEM_LINK_DIRECT_IP_PROMPT);
	struct ui_widget_definition *screen, *handler_owner;
	struct ui_widget_child_reference const *children;
	struct ui_widget_child_reference *grown_children;
	struct ui_widget_event_handler_reference const *handlers;
	struct ui_widget_event_handler_reference *grown_handlers;
	long index, list = NONE;

	if (screen_tag == NONE || direct_ip == NONE || prompt == NONE)
	{
		platform_log("menus: System Link's DIRECT IP not added (its screens are not as expected)");
		return;
	}
	screen = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
	children = xbox_pointer(screen->child_widgets.address);
	/* the handler beside Y's: the screen's, else its first child's that
	has it (the list of games, which gets the DIRECT IP row) */
	handler_owner = screen;
	if (!handles_event(screen, SYSTEM_LINK_EVENT_Y))
	{
		for (index = 0; index < screen->child_widgets.count; index++)
		{
			struct ui_widget_definition *child;

			if (children[index].widget_tag.index == NONE)
				continue;
			child = tag_get(UI_WIDGET_DEFINITION_TAG, children[index].widget_tag.index);
			if (handles_event(child, SYSTEM_LINK_EVENT_Y))
			{
				handler_owner = child;
				list = children[index].widget_tag.index;
				break;
			}
		}
	}
	if (list != NONE && handler_owner->type == _widget_type_column_list)
	{
		menu_tags.system_link_direct_ip = TRUE;
		menu_tags.system_link_list = list;
		menu_tags.system_link_direct_ip_screen = direct_ip;
	}
	/* (added already: this map's tags were patched) */
	if (handler_opens(handler_owner, SYSTEM_LINK_EVENT_X, direct_ip))
		return;
	/* "Looking for games..." a row lower, under the DIRECT IP row, which is
	the list's first while no game is found */
	if (menu_tags.system_link_direct_ip && handler_owner->extended_description_widget.index != NONE)
	{
		struct ui_widget_definition *description =
			tag_get(UI_WIDGET_DEFINITION_TAG, handler_owner->extended_description_widget.index);
		struct ui_widget_child_reference *parts = xbox_pointer(description->child_widgets.address);

		for (index = 0; index < description->child_widgets.count; index++)
		{
			char const *name = parts[index].widget_tag.index != NONE ? tag_get_name(parts[index].widget_tag.index) : NULL;

			if (name && strstr(name, SYSTEM_LINK_MESSAGE))
				parts[index].vertical_offset += SYSTEM_LINK_ROW;
		}
	}
	if (handles_event(handler_owner, SYSTEM_LINK_EVENT_X))
	{
		platform_log("menus: System Link's DIRECT IP not added (its X is taken)");
		return;
	}
	handlers = xbox_pointer(handler_owner->event_handlers.address);
	grown_handlers = allocate((handler_owner->event_handlers.count + 1) * (long)sizeof(*grown_handlers));
	if (!grown_handlers)
		return;
	if (handler_owner->event_handlers.count)
		memcpy(grown_handlers, handlers, handler_owner->event_handlers.count * sizeof(*grown_handlers));
	{
		struct ui_widget_event_handler_reference *added = &grown_handlers[handler_owner->event_handlers.count];

		memset(added, 0, sizeof(*added));
		added->event_type = SYSTEM_LINK_EVENT_X;
		SET_FLAG(added->flags, _event_handler_open_widget_bit, TRUE);
		reference_set(&added->widget_tag, UI_WIDGET_DEFINITION_TAG, direct_ip);
		reference_clear(&added->sound_effect, SOUND_TAG);
	}
	handler_owner->event_handlers.address = XBOX_ADDRESS(grown_handlers);
	handler_owner->event_handlers.count++;
	/* (the prompt: only without the row) */
	if (menu_tags.system_link_direct_ip)
	{
		platform_log("menus: System Link has DIRECT IP (its row and X)");
		return;
	}
	grown_children = allocate((screen->child_widgets.count + 1) * (long)sizeof(*grown_children));
	if (!grown_children)
		return;
	memcpy(grown_children, children, screen->child_widgets.count * sizeof(*grown_children));
	{
		struct ui_widget_child_reference *added = &grown_children[screen->child_widgets.count];

		memset(added, 0, sizeof(*added));
		reference_set(&added->widget_tag, UI_WIDGET_DEFINITION_TAG, prompt);
		strncpy(added->name, "direct_ip", sizeof(added->name) - 1);
		added->horizontal_offset = SYSTEM_LINK_PROMPT_X;
		added->vertical_offset = SYSTEM_LINK_PROMPT_Y;
	}
	screen->child_widgets.address = XBOX_ADDRESS(grown_children);
	screen->child_widgets.count++;
	platform_log("menus: System Link has DIRECT IP (X and its prompt)");
}

/* System Link's list that ends with a DIRECT IP row (the Chupathingy menus'),
NONE for none */
long pc_menus_direct_ip_list(
	void)
{
	return menu_tags.loaded && menu_tags.system_link_direct_ip ? menu_tags.system_link_list : NONE;
}

/* the DIRECT IP screen that row opens */
long pc_menus_direct_ip_screen(
	void)
{
	return menu_tags.loaded && menu_tags.system_link_direct_ip ? menu_tags.system_link_direct_ip_screen : NONE;
}
#endif

#ifdef HALO_GAME_BROWSER
/* ---------- the Xbox's menus' game type editor: the game modes layer's rows

The Xbox's Slayer rules screen gets MODE (NONE, SWAT, GUN GAME) and its player
options screen HARDCORE (OFF, ON) (docs/modes.md), each a row one past the
list's last, as far below it as the list's rows are apart: a copy of the
last row (its look), its label a copy of that row's with its own text, and a
spinner copied from a row of the Xbox's whose spinner is as wide as the
items want, where that row has it. The screens' own functions read and set
them past their own rows (ui_widget_event_handler_functions.c,
playlist_profile_mode_row). Player Options' help text and button key move
down to make room, as the Chupathingy menus' do. Let go by
menu_tags_unloaded, as the pause menu's buttons are. */

#define EDITOR_XBOX "ui\\shell\\main_menu\\settings_select\\multiplayer_setup\\"
#define EDITOR_ROWS_TAGS (2 * 6)
/* (Player Options' help text and button key, lower by these) */
#define EDITOR_HELP_DOWN 29
#define EDITOR_KEY_DOWN 16
/* the rows' helps, each value's */
#define EDITOR_MODE_HELP_NONE "No mode. The game plays by the rules above."
#define EDITOR_MODE_HELP_SWAT "SWAT. No shields, and one shot to the head kills."
#define EDITOR_MODE_HELP_INFECTION "Infection, in teams. Zombies turn the humans they\nkill. The humans win by lasting the time."
#define EDITOR_MODE_HELP_GUN_GAME "Gun Game, free for all. Every kill gives you the\nnext weapon. The last weapon's kill wins."
#define EDITOR_HARDCORE_HELP_OFF "The usual motion tracker and aim assist."
#define EDITOR_HARDCORE_HELP_ON "No motion tracker and no aim assist. A kill brings\nyour health and shields back to full."

/* a definition copied, the copy's own */
static struct ui_widget_definition *widget_copy(long tag)
{
	struct ui_widget_definition *copy = allocate(sizeof(*copy));

	if (copy)
		memcpy(copy, tag_get(UI_WIDGET_DEFINITION_TAG, tag), sizeof(*copy));
	return copy;
}

/* whether the string list's string ends with a colon (the screen's labels
do, or not: the new one as they are) */
static boolean strings_colon(long strings_tag, short index)
{
	struct string_list const *list;
	struct string_list_entry const *entries;
	unsigned short const *characters;
	long length;

	if (strings_tag == NONE)
		return FALSE;
	list = tag_get(UNICODE_STRING_LIST_TAG, strings_tag);
	if (index < 0 || index >= list->strings.count)
		return FALSE;
	entries = xbox_pointer(list->strings.address);
	characters = xbox_pointer(entries[index].string.address);
	for (length = entries[index].string.size / (long)sizeof(unsigned short); length > 0 && !characters[length - 1];
		length--)
	{
	}
	return length > 0 && characters[length - 1] == ':';
}

/* the list's help text (its description's strings, each row's values'
helps in turn: "game settings lists text update") with the new row's
helps after the rows' own */
static void editor_row_helps(struct cache_file_tag_instance *instances, struct ui_widget_definition const *list,
	long rows, char const *name, char const *const *helps, long help_count)
{
	struct ui_widget_child_reference const *children = xbox_pointer(list->child_widgets.address);
	struct ui_widget_definition *help;
	struct string_list const *old;
	struct string_list *strings;
	struct string_list_entry *entries;
	struct string_list_entry const *old_entries;
	long row, total = 0, index, tag;
	char help_name[96];

	if (list->extended_description_widget.index == NONE)
		return;
	help = tag_get(UI_WIDGET_DEFINITION_TAG, list->extended_description_widget.index);
	if (help->text_label_string_list.index == NONE)
		return;
	/* (the helps before the new row's: as many as the rows' values) */
	for (row = 0; row < rows; row++)
	{
		struct ui_widget_definition const *definition;
		struct ui_widget_child_reference const *parts;
		long part;

		if (children[row].widget_tag.index == NONE)
			continue;
		definition = tag_get(UI_WIDGET_DEFINITION_TAG, children[row].widget_tag.index);
		parts = xbox_pointer(definition->child_widgets.address);
		for (part = 0; part < definition->child_widgets.count; part++)
		{
			struct ui_widget_definition const *spinner;

			if (parts[part].widget_tag.index == NONE)
				continue;
			spinner = tag_get(UI_WIDGET_DEFINITION_TAG, parts[part].widget_tag.index);
			if (spinner->type == _widget_type_spinner_list && spinner->text_label_string_list.index != NONE)
			{
				total += ((struct string_list const *)tag_get(UNICODE_STRING_LIST_TAG,
					spinner->text_label_string_list.index))->strings.count;
			}
		}
	}
	old = tag_get(UNICODE_STRING_LIST_TAG, help->text_label_string_list.index);
	old_entries = xbox_pointer(old->strings.address);
	strings = string_list_build(helps, help_count);
	entries = allocate((total + help_count) * sizeof(*entries));
	if (!strings || !entries || build.failed)
		return;
	/* (the old strings, or an empty one where there are fewer) */
	for (index = 0; index < total; index++)
	{
		if (index < old->strings.count)
			entries[index] = old_entries[index];
		else
		{
			entries[index].string.size = 0;
			entries[index].string.address = XBOX_NULL;
		}
	}
	memcpy(entries + total, xbox_pointer(strings->strings.address), help_count * sizeof(*entries));
	strings->strings.count = total + help_count;
	strings->strings.address = XBOX_ADDRESS(entries);
	tag = next_tag();
	snprintf(help_name, sizeof(help_name), "xbox/%s/help", name);
	instance_set(instances, UNICODE_STRING_LIST_TAG, tag, help_name, " text", strings);
	reference_set(&help->text_label_string_list, UNICODE_STRING_LIST_TAG, tag);
}

/* the row put past the list's last: FALSE if the screen is not the Xbox's
(not found, or not as the Xbox has it) */
static boolean editor_row_xbox(struct cache_file_tag_instance *instances, char const *list_name,
	char const *spinner_row_name, char const *name, char const *label, char const *const *items, char const *const *helps,
	long item_count)
{
	long list_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, list_name);
	long spinner_row_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, spinner_row_name);
	struct ui_widget_definition *list;
	struct ui_widget_child_reference const *children;
	struct ui_widget_child_reference *grown, *parts;
	struct ui_widget_definition const *model, *spinner_row;
	struct ui_widget_child_reference const *model_parts, *spinner_parts;
	struct ui_widget_definition *row, *text, *spinner;
	long count, row_tag, text_tag, text_strings_tag, spinner_tag, spinner_strings_tag;
	char row_name[96], text_name[96], spinner_name[96], label_text[32];
	short spacing;

	if (list_tag == NONE || spinner_row_tag == NONE)
		return FALSE;
	list = tag_get(UI_WIDGET_DEFINITION_TAG, list_tag);
	children = xbox_pointer(list->child_widgets.address);
	count = list->child_widgets.count;
	if (list->type != _widget_type_column_list || count < 2 || children[count - 1].widget_tag.index == NONE)
		return FALSE;
	model = tag_get(UI_WIDGET_DEFINITION_TAG, children[count - 1].widget_tag.index);
	model_parts = xbox_pointer(model->child_widgets.address);
	spinner_row = tag_get(UI_WIDGET_DEFINITION_TAG, spinner_row_tag);
	spinner_parts = xbox_pointer(spinner_row->child_widgets.address);
	spacing = (short)(children[count - 1].vertical_offset - children[count - 2].vertical_offset);
	/* (a row of a label and a spinner, the Xbox's: anything else is not
	patched) */
	if (model->child_widgets.count != 2 || spinner_row->child_widgets.count != 2 || spacing <= 0 ||
		model_parts[0].widget_tag.index == NONE || spinner_parts[1].widget_tag.index == NONE ||
		((struct ui_widget_definition const *)tag_get(UI_WIDGET_DEFINITION_TAG, spinner_parts[1].widget_tag.index))->type !=
		_widget_type_spinner_list)
	{
		return FALSE;
	}
	row = widget_copy(children[count - 1].widget_tag.index);
	text = widget_copy(model_parts[0].widget_tag.index);
	spinner = widget_copy(spinner_parts[1].widget_tag.index);
	parts = allocate(2 * sizeof(*parts));
	grown = allocate((count + 1) * sizeof(*grown));
	if (!row || !text || !spinner || !parts || !grown)
		return FALSE;
	snprintf(label_text, sizeof(label_text), "%s%s", label,
		strings_colon(text->text_label_string_list.index, text->string_list_index) ? ":" : "");
	snprintf(row_name, sizeof(row_name), "xbox/%s/op_%s", name, name);
	snprintf(text_name, sizeof(text_name), "xbox/%s/%s_label", name, name);
	snprintf(spinner_name, sizeof(spinner_name), "xbox/%s/%s_spinner", name, name);
	row_tag = next_tag();
	text_tag = next_tag();
	text_strings_tag = next_tag();
	spinner_tag = next_tag();
	spinner_strings_tag = next_tag();
	{
		char const *label_strings[1];

		label_strings[0] = label_text;
		instance_set(instances, UNICODE_STRING_LIST_TAG, text_strings_tag, text_name, " text",
			string_list_build(label_strings, 1));
	}
	instance_set(instances, UNICODE_STRING_LIST_TAG, spinner_strings_tag, spinner_name, " items",
		string_list_build(items, item_count));
	reference_set(&text->text_label_string_list, UNICODE_STRING_LIST_TAG, text_strings_tag);
	text->string_list_index = 0;
	reference_set(&spinner->text_label_string_list, UNICODE_STRING_LIST_TAG, spinner_strings_tag);
	spinner->string_list_index = 0;
	instance_set(instances, UI_WIDGET_DEFINITION_TAG, text_tag, text_name, "", text);
	instance_set(instances, UI_WIDGET_DEFINITION_TAG, spinner_tag, spinner_name, "", spinner);
	/* (the label where the model's is, the spinner where its own row has it) */
	parts[0] = model_parts[0];
	reference_set(&parts[0].widget_tag, UI_WIDGET_DEFINITION_TAG, text_tag);
	parts[1] = spinner_parts[1];
	reference_set(&parts[1].widget_tag, UI_WIDGET_DEFINITION_TAG, spinner_tag);
	row->child_widgets.address = XBOX_ADDRESS(parts);
	row->child_widgets.count = 2;
	instance_set(instances, UI_WIDGET_DEFINITION_TAG, row_tag, row_name, "", row);
	memcpy(grown, children, count * sizeof(*grown));
	grown[count] = children[count - 1];
	grown[count].vertical_offset = (short)(children[count - 1].vertical_offset + spacing);
	reference_set(&grown[count].widget_tag, UI_WIDGET_DEFINITION_TAG, row_tag);
	list->child_widgets.address = XBOX_ADDRESS(grown);
	list->child_widgets.count = count + 1;
	editor_row_helps(instances, list, count, name, helps, item_count);
	return TRUE;
}

/* Player Options' help text and button key, lower (its ninth row sits
where the help text was) */
static void editor_player_options_room(void)
{
	long screen_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_XBOX "player_options_edit\\player_options_screen");
	long help_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, EDITOR_XBOX "player_options_edit\\player_options_help");
	long key_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, "ui\\shell\\main_menu\\button_key_options");

	if (help_tag != NONE)
	{
		struct ui_widget_definition *help = tag_get(UI_WIDGET_DEFINITION_TAG, help_tag);

		help->bounds.y0 = (short)(help->bounds.y0 + EDITOR_HELP_DOWN);
		help->bounds.y1 = (short)(help->bounds.y1 + EDITOR_HELP_DOWN);
	}
	if (screen_tag != NONE && key_tag != NONE)
	{
		struct ui_widget_definition *screen = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
		struct ui_widget_child_reference *parts = xbox_pointer(screen->child_widgets.address);
		long part;

		for (part = 0; part < screen->child_widgets.count; part++)
		{
			if (parts[part].widget_tag.index == key_tag)
				parts[part].vertical_offset = (short)(parts[part].vertical_offset + EDITOR_KEY_DOWN);
		}
	}
}

static void editor_rows_xbox(void)
{
	/* (in the order of playlist_profile_mode_row's modes:
	ui_widget_event_handler_functions.c) */
	static char const *const modes[] = { "NONE", "SWAT", "INFECTION", "GUN GAME" };
	static char const *const hardcore[] = { "OFF", "ON" };
	/* (as the Chupathingy menus' are: port/assets/menus/ce/strings.xml) */
	static char const *const mode_helps[] = { EDITOR_MODE_HELP_NONE, EDITOR_MODE_HELP_SWAT, EDITOR_MODE_HELP_INFECTION,
		EDITOR_MODE_HELP_GUN_GAME };
	static char const *const hardcore_helps[] = { EDITOR_HARDCORE_HELP_OFF, EDITOR_HARDCORE_HELP_ON };
	struct cache_file_tag_instance *instances;
	long index;
	boolean slayer, players;

	memset(&build, 0, sizeof(build));
	instances = instances_grow(EDITOR_ROWS_TAGS, &build.first_index, &build.first_salt);
	if (!instances)
	{
		menu_tags_release();
		memset(&build, 0, sizeof(build));
		return;
	}
	for (index = build.first_index; index < build.first_index + EDITOR_ROWS_TAGS; index++)
	{
		instances[index].group_tag = NONE;
		instances[index].tag_index = NONE;
#ifdef HALO_64BIT
		if (!menu_tags.empty_name)
			menu_tags.empty_name = allocate(1);
		instances[index].name = XBOX_ADDRESS(menu_tags.empty_name);
#else
		instances[index].name = "";
#endif
	}
	cache_files_set_tag_instances(instances, build.first_index + EDITOR_ROWS_TAGS);
	/* (MODE's spinner as wide as RESPAWN TIME's, HARDCORE's as SHIELDS') */
	slayer = editor_row_xbox(instances, EDITOR_XBOX "playlist_edit\\slayer_edit\\slayer_options_menu",
		EDITOR_XBOX "player_options_edit\\op_respawn_time", "mode", "MODE", modes, mode_helps, NUMBEROF(modes));
	players = !build.failed && editor_row_xbox(instances, EDITOR_XBOX "player_options_edit\\player_options_menu",
		EDITOR_XBOX "player_options_edit\\op_shields", "hardcore", "HARDCORE", hardcore, hardcore_helps,
		NUMBEROF(hardcore));
	if (build.failed)
	{
		platform_log("menus: the game type editor's MODE and HARDCORE not added");
		menu_tags_release();
	}
	else
	{
		if (players)
			editor_player_options_room();
		cache_files_set_tag_instances(instances, build.first_index + build.next);
		platform_log("menus: the game type editor has%s%s", slayer ? " MODE" : "", players ? " HARDCORE" : "");
	}
	memset(&build, 0, sizeof(build));
}
#endif

void menu_tags_loaded(
	char const *map_name)
{
	struct halo_menus const *menus;
	struct cache_file_tag_instance *instances;
	long widget_count, own_lists = 0, total, index;

	boolean game_map = strcmp(map_name, "ui") != 0;

	pause_guide_label = NONE;
#ifdef HALO_GAME_BROWSER
	/* (the save folder's game type files, in every menus' gametype lists:
	gametype_files.c) */
	if (!game_map)
		gametype_files_import();
#endif

	/* (ui.map, and a multiplayer map: its pause menu's SETTINGS) */
	if (game_map && tag_loaded('Soul', MULTIPLAYER_COLLECTION) == NONE &&
		tag_loaded(UI_WIDGET_DEFINITION_TAG, SOLO_PAUSE_SCREEN) == NONE)
	{
		return;
	}
	/* the Xbox's menus: only a multiplayer game's CHANGE TEAMS and the host's
	END GAME, and CONTROLS; and a Custom Edition map's dead CHANGE SETTINGS
	taken out even with none of them (a console, which has no CONTROLS, kept
	it in a client's game that was not a team game) */
	if (menus_chosen() == _menus_xbox)
	{
#ifdef HALO_GAME_BROWSER
		/* (ui.map: the game type editor's MODE and HARDCORE; port: not the
		Shadowrun prototype's ui.map, shadowrun_mode.c) */
		if (!game_map && !shadowrun_mode_active())
			editor_rows_xbox();
#endif
		if (game_map && (pause_controls_offered() || (tag_loaded(UI_WIDGET_DEFINITION_TAG, SOLO_PAUSE_SCREEN) != NONE &&
			game_connection() == GAME_CONNECTION_NETWORK_CLIENT) ||
			(tag_loaded(UI_WIDGET_DEFINITION_TAG, SOLO_PAUSE_SCREEN) == NONE &&
			(global_network_game_server_get() != NULL || team_change_pause_offered() ||
			tag_loaded(UI_WIDGET_DEFINITION_TAG, CUSTOM_CHANGE_SETTINGS_BUTTON) != NONE))))
		{
			pause_patch_xbox();
		}
		/* (ui.map: the Xbox's menus' own screens of ours, GAME SETUP and the
		game type editor, System Link's DIRECT IP, built too) */
		if (game_map || !xbox_menus_screens())
			return;
	}
	menus = halo_menus_load();
	if (!menus)
		return;
	memset(&build, 0, sizeof(build));
	build.menus = menus;
	build.game_map = game_map;
#ifdef UI_FRAMES_FROM_CACHE
	/* (ui.map's frames found again, of this ui.map) */
	if (!game_map)
	{
		ui_frames.count = 0;
		ui_frames.checksum = cache_files_get_checksum();
	}
#endif
	build.campaign_map = game_map && tag_loaded(UI_WIDGET_DEFINITION_TAG, SOLO_PAUSE_SCREEN) != NONE;
	widget_count = menus->widget_count;
	build.widget_tags = malloc((widget_count + 1) * sizeof(long));
	build.text_tags = malloc((widget_count + 1) * sizeof(long));
	build.spinner_tags = malloc((widget_count + 1) * sizeof(long));
	build.bitmap_tags = malloc((menus->bitmap_count + 1) * sizeof(long));
	build.strings_tags = malloc((menus->string_list_count + 1) * sizeof(long));
	if (!build.widget_tags || !build.text_tags || !build.spinner_tags || !build.bitmap_tags || !build.strings_tags)
		goto failed;
	for (index = 0; index < widget_count; index++)
	{
		own_lists += (menus->widgets[index].text != NULL) + (menus->widgets[index].strings != NULL);
		/* (names are unique) */
		if (widget_named(menus->widgets[index].name) != index)
			problem(menus->widgets[index].file, menus->widgets[index].line, "two widgets are named",
				menus->widgets[index].name);
	}
	total = widget_count + own_lists + menus->string_list_count + menus->bitmap_count +
		(game_map ? PAUSE_PATCH_TAGS : 0);
	instances = build.failed ? NULL : instances_grow(total, &build.first_index, &build.first_salt);
	if (!instances)
		goto failed;
	/* each new tag's index */
	for (index = 0; index < widget_count; index++)
	{
		build.widget_tags[index] = next_tag();
		build.text_tags[index] = menus->widgets[index].text ? next_tag() : NONE;
		build.spinner_tags[index] = menus->widgets[index].strings ? next_tag() : NONE;
	}
	for (index = 0; index < menus->string_list_count; index++)
		build.strings_tags[index] = next_tag();
	for (index = 0; index < menus->bitmap_count; index++)
		build.bitmap_tags[index] = next_tag();
	/* the tags: the bitmaps and strings first, which the widgets name; the
	widgets' names in the table before any is built, which they find there */
	for (index = 0; index < menus->bitmap_count && !build.failed; index++)
	{
		instance_set(instances, BITMAP_GROUP_TAG, build.bitmap_tags[index], menus->bitmaps[index].name, "",
			bitmap_build(&menus->bitmaps[index], build.bitmap_tags[index]));
	}
	for (index = 0; index < menus->string_list_count && !build.failed; index++)
	{
		struct halo_menu_strings const *list = &menus->string_lists[index];

		instance_set(instances, UNICODE_STRING_LIST_TAG, build.strings_tags[index], list->name, "",
			string_list_build(menus->strings + list->first, list->count));
	}
	for (index = 0; index < widget_count && !build.failed; index++)
	{
		struct halo_menu_widget const *widget = &menus->widgets[index];

		if (widget->text)
		{
			instance_set(instances, UNICODE_STRING_LIST_TAG, build.text_tags[index], widget->name, " text",
				string_list_build(&widget->text, 1));
		}
		if (widget->strings)
		{
			char const *pieces[MAXIMUM_STRINGS];
			long count = spinner_split(widget, FALSE, pieces);

			instance_set(instances, UNICODE_STRING_LIST_TAG, build.spinner_tags[index], widget->name, " strings",
				string_list_build(pieces, count));
		}
		instance_set(instances, UI_WIDGET_DEFINITION_TAG, build.widget_tags[index], widget->name, "", NULL);
	}
	if (build.failed)
		goto failed;
	/* (pause_patch's, until it makes them: nothing a name finds) */
	for (index = build.first_index + build.next; index < build.first_index + total; index++)
	{
		instances[index].group_tag = NONE;
		instances[index].tag_index = NONE;
#ifdef HALO_64BIT
		if (!menu_tags.empty_name)
			menu_tags.empty_name = allocate(1);
		instances[index].name = XBOX_ADDRESS(menu_tags.empty_name);
#else
		instances[index].name = "";
#endif
	}
	cache_files_set_tag_instances(instances, build.first_index + total);
	for (index = 0; index < widget_count && !build.failed; index++)
		instances[DATUM_INDEX_TO_ABSOLUTE_INDEX(build.widget_tags[index])].base_address = XBOX_ADDRESS(widget_build(index));
	if (build.failed)
		goto failed;
	if (game_map)
	{
		pause_patch(instances, TRUE);
		if (build.failed)
			goto failed;
		/* (those it made) */
		cache_files_set_tag_instances(instances, build.first_index + build.next);
	}
	else if (menus_chosen() != _menus_chupathingy)
	{
		/* (the Xbox's menus: their own main menu) */
		menu_tags.root[0] = 0;
	}
	else if (widget_named(CHUPATHINGY_ROOT) != NONE)
	{
		snprintf(menu_tags.root, sizeof(menu_tags.root), "%s%s", PC_MENU_TAG_PREFIX, CHUPATHINGY_ROOT);
		for (index = 0; menu_tags.root[index]; index++)
		{
			if (menu_tags.root[index] == '/')
				menu_tags.root[index] = '\\';
		}
	}
	else
	{
		platform_log("menus: there is no widget named %s, the main menu", CHUPATHINGY_ROOT);
	}
	menu_tags.loaded = TRUE;
	menu_tags.chupathingy = menus_chosen() == _menus_chupathingy;
	/* (GAME SETUP, the one game type editor and DIRECT IP: both sets) */
	if (!game_map)
	{
		host_setup_patch();
#ifdef HALO_GAME_BROWSER
		system_link_direct_ip_patch();
#endif
	}
	if (menus_chosen() == _menus_chupathingy && !game_map)
		main_menu_delta_patch();
	if (menus_chosen() != _menus_chupathingy && !game_map)
		main_menu_quit_patch();
	platform_log("menus: %ld widgets, %ld string lists and %ld bitmaps added to the map's %ld tags",
		widget_count, own_lists + menus->string_list_count, menus->bitmap_count, build.first_index);
	goto done;

failed:
	platform_log("menus: not added; using the game's own menus");
	menu_tags_release();

done:
	free(build.widget_tags);
	free(build.text_tags);
	free(build.spinner_tags);
	free(build.strings_tags);
	free(build.bitmap_tags);
	memset(&build, 0, sizeof(build));
}

void menu_tags_unloaded(
	void)
{
	if (menu_tags.loaded || menu_tags.block_count)
		menu_tags_release();
}

/* the main menu of the menus up, by name (whatever debug.menu_open opens:
the Guide's Workshop PLAY builds back's history down to it) */
char const *pc_menus_main_menu_name(
	void)
{
	return menu_tags.loaded && menu_tags.root[0] ? menu_tags.root : "ui\\shell\\main_menu\\main_menu";
}

char const *pc_menus_root_name(
	void)
{
	/* (debug.menu_open: a screen to see, a profile being edited for the
	settings' screens) */
	char const *open = config_string("debug.menu_open");

	if (menu_tags.loaded && *open && build.menus == NULL)
	{
		static char name[300];
		long index;

		snprintf(name, sizeof(name), "%s%s", PC_MENU_TAG_PREFIX, open);
		/* (after a #, what the screen shows: Controls Setup's "#rebind") */
		name[strcspn(name, "#")] = 0;
		for (index = 0; name[index]; index++)
		{
			if (name[index] == '/')
				name[index] = '\\';
		}
		if (tag_loaded(UI_WIDGET_DEFINITION_TAG, name) != NONE)
		{
			extern boolean pc_menu_profile_edit_begin(void);

			pc_menu_profile_edit_begin();
			return name;
		}
		platform_log("menus: debug.menu_open: there is no widget named %s", open);
	}
	/* (the Xbox's menus, and the Chupathingy menus' Xbox screens:
	debug.menu_open names one of their screens, as "ui/shell/main_menu/...") */
	if ((!menu_tags.loaded || menu_tags.chupathingy) && *open && !strncmp(open, "ui/", 3))
	{
		static char name[300];
		long index;

		snprintf(name, sizeof(name), "%s", open);
		name[strcspn(name, "#")] = 0;
		for (index = 0; name[index]; index++)
		{
			if (name[index] == '/')
				name[index] = '\\';
		}
		if (tag_loaded(UI_WIDGET_DEFINITION_TAG, name) != NONE)
			return name;
		platform_log("menus: debug.menu_open: there is no widget named %s", open);
		/* (the screens there are, to choose from) */
		{
			struct tag_iterator iterator;
			long tag;

			tag_iterator_new(&iterator, UI_WIDGET_DEFINITION_TAG);
			while ((tag = tag_iterator_next(&iterator)) != NONE)
			{
				char const *tag_name = tag_get_name(tag);

				if (strstr(tag_name, "_screen") || strstr(tag_name, "wrapper"))
					platform_log("menus: debug.menu_open: a screen: %s", tag_name);
			}
		}
	}
	return menu_tags.loaded && menu_tags.root[0] ? menu_tags.root : "ui\\shell\\main_menu\\main_menu";
}

boolean pc_menu_tag(
	long tag_index)
{
	return (menu_tags.loaded || menu_tags.pause_buttons) && tag_index != NONE &&
		DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index) >= menu_tags.original_count;
}

static int menu_block_range_compare(void const *a, void const *b)
{
	unsigned long first = ((struct menu_block_range const *)a)->start;
	unsigned long second = ((struct menu_block_range const *)b)->start;

	return first < second ? -1 : first > second;
}

/* whether size bytes at an address (as tags address them) are within one
of the menus' own tag blocks: a Custom Edition map's reads of its tags stay
within its tag cache (ce_map_checks.c's ce_tags_pointer) or these */
boolean pc_menu_owns(
	unsigned long address,
	long size)
{
	long low = 0, high;

	if (size < 0 || !menu_tags.block_count)
		return FALSE;
	if (menu_tags.sorted_count != menu_tags.block_count)
	{
		qsort(menu_tags.ranges, (size_t)menu_tags.block_count, sizeof(*menu_tags.ranges), menu_block_range_compare);
		menu_tags.sorted_count = menu_tags.block_count;
	}
	high = menu_tags.block_count - 1;
	while (low <= high)
	{
		long middle = low + (high - low) / 2;
		struct menu_block_range const *range = &menu_tags.ranges[middle];

		if (address < range->start)
			high = middle - 1;
		else if (address >= range->end)
			low = middle + 1;
		else
			return (unsigned long)size <= range->end - address;
	}
	return FALSE;
}

/* where in its widget, and how large, a frame of ui.map's that a menu file
scales is drawn (<frame map=... width= height= x= y=>); FALSE for any other
bitmap, drawn as it is (ui_widget.c) */
boolean pc_menu_frame_placement(
	struct bitmap_data const *bitmap,
	short *x,
	short *y,
	short *width,
	short *height,
	short *texel_y)
{
	long index;

	for (index = 0; index < menu_tags.placement_count; index++)
	{
		if (menu_tags.placements[index].bitmap == bitmap)
		{
			*x = menu_tags.placements[index].x;
			*y = menu_tags.placements[index].y;
			*width = menu_tags.placements[index].width;
			*height = menu_tags.placements[index].height;
			*texel_y = menu_tags.placements[index].texel_y;
			return TRUE;
		}
	}
	return FALSE;
}

char const *pc_menu_function_name(
	long function_index)
{
	return function_index >= 0 && function_index < (long)NUMBEROF(port_function_names) ?
		port_function_names[function_index] : NULL;
}

/* a widget definition's string_index (port settings help: its label's) */
short pc_menu_string_index(
	long definition_index)
{
	struct ui_widget_definition *definition = tag_get(UI_WIDGET_DEFINITION_TAG, definition_index);

	return definition ? definition->string_list_index : NONE;
}

char const *pc_menu_game_data_input_name(
	long function_index)
{
	return function_index >= 0 && function_index < (long)NUMBEROF(port_game_data_input_names) ?
		port_game_data_input_names[function_index] : NULL;
}

struct pc_menu_setting *pc_menu_setting_get(
	long definition_index)
{
	long index;

	for (index = 0; index < menu_tags.setting_count; index++)
	{
		if (menu_tags.settings[index].definition_index == definition_index)
			return &menu_tags.settings[index];
	}
	return NULL;
}

/* ---------- the menus' button pictures as the keyboard's keys

ui.map's pictures of the controller's buttons in the menus' prompts ("A =
SELECT", "B = BACK": ui\shell\bitmaps\a_butn and the rest, and their
smaller _sm), drawn as the keyboard's key caps while the keyboard or mouse
was used last (halo_keyboard_prompts: xinput_sdl.c's platform_prompt_scheme,
which every prompt follows), and with the Chupathingy menus always
as the device last used names them (an Xbox-like pad's by snapchipper's
icons, a PlayStation or Nintendo pad's own), as Online Games draws its
prompts (ui_overlay.c: the keys xinput_sdl.c presses those buttons with), ending
where the picture ends, so that the words after it stay clear. */

#ifdef HALO_GAME_BROWSER
/* the button (UI_BUTTON_A...) a prompt's picture is drawn as a key cap
for, or -1 when it is drawn as it is; size (when not NULL) the cap's size:
UI_PROMPT_BUTTON_SIZE_SMALL for the smaller pictures (the pause menu's and
the questions', "a_butn_sm"), UI_PROMPT_BUTTON_SIZE for the rest */
static int pc_menu_key_cap_button(
	long bitmap_tag_index,
	float *size)
{
	static struct
	{
		char const *name;
		int button;
	} const buttons[] =
	{
		{ "a_butn", UI_BUTTON_A },
		{ "b_butn", UI_BUTTON_B },
		{ "x_butn", UI_BUTTON_X },
		{ "y_butn", UI_BUTTON_Y },
		{ "black_butn", UI_BUTTON_RIGHT_SHOULDER },
		{ "white_butn", UI_BUTTON_LEFT_SHOULDER },
		{ "start_butn", UI_BUTTON_START },
		{ "back_butn", UI_BUTTON_BACK },
	};
	char const *name;
	char const *last;
	long index;

	/* (the Chupathingy menus: always the modern glyphs of the device last
	used, a pad's too) */
	boolean modern = menu_tags.loaded && menu_tags.chupathingy;

#ifdef HALO_HANDHELD_PROMPT_BUTTONS
	/* (a handheld: its own buttons in every menu's legends, in the Xbox's pictures' place - and where a PC ui.map has
	no picture, only the "=" after it) */
	modern = TRUE;
#endif
	if (bitmap_tag_index == NONE)
		return -1;
	name = tag_get_name(bitmap_tag_index);
	if (!name)
		return -1;
	/* (ui.map's, with the keyboard's prompts or in the Chupathingy menus;
	and our screens' own, chupathingy/prompts.xml, whichever menus show
	them: the Xbox's show GAME SETUP's too) */
	/* (and a Custom Edition or HaloMD map's, the pictures of Halo PC's
	bitmaps.map, which a player may not have: the device's buttons drawn
	for them, else none showed with a pad, game issue #4401) */
	if (!strncmp(name, "ui\\shell\\bitmaps\\", 17) &&
		(halo_keyboard_prompts() || modern || map_kind_is(MAP_KIND_HALO_PC)))
	{
		last = name + 17;
	}
	else if (menu_tags.loaded && !strncmp(name, CHUPATHINGY_PROMPTS, strlen(CHUPATHINGY_PROMPTS)))
		last = name + strlen(CHUPATHINGY_PROMPTS);
	/* (an MCC map's pause menu's, mcc_pause_runtime.c's pictures of ui.map's
	a_butn_sm and b_butn_sm: as the stock pause menu's, the keys with the
	keyboard, the device's buttons in the Chupathingy menus, game issue
	#4430; an MCC map may load none of our menu tags: the menus chosen) */
	else if (!strncmp(name, MCC_PAUSE_PROMPTS, strlen(MCC_PAUSE_PROMPTS)) &&
		(halo_keyboard_prompts() || menus_chosen() == _menus_chupathingy))
	{
		last = name + strlen(MCC_PAUSE_PROMPTS);
	}
	else
		return -1;
	for (index = 0; index < (long)(sizeof(buttons) / sizeof(buttons[0])); index++)
	{
		size_t length = strlen(buttons[index].name);

		if (!strncmp(last, buttons[index].name, length) && (!last[length] || !strcmp(last + length, "_sm")))
		{
			if (size)
				*size = last[length] ? UI_PROMPT_BUTTON_SIZE_SMALL : UI_PROMPT_BUTTON_SIZE;
			return buttons[index].button;
		}
	}
	return -1;
}
#endif

#ifdef HALO_GAME_BROWSER
/* SPV3's start screen's prompt, a picture of PRESS ENTER TO START
(ui\shell\main_menu\startscreenprompt): with a pad, or Android's touch
controls (drawn as a pad's buttons), PRESS (A) TO START in its place, as
the device last used names A (game issue #2782). FALSE with the keyboard's
prompts: the picture as it is. Its widget's bounds reach far past the
picture: the words are centered where SPV3's picture has them, left of and
above the bounds' lower right corner */
static boolean pc_menu_start_prompt(
	long bitmap_tag_index,
	short x1,
	short y1,
	float alpha)
{
	enum
	{
		START_PROMPT_CENTER = 153,
		START_PROMPT_MIDDLE = 19,
	};
	char const *name;
	float const size = 12.0f, text_size = 9.0f;
	float x, middle = (float)(y1 - START_PROMPT_MIDDLE);
	unsigned int color;

	if (bitmap_tag_index == NONE || halo_keyboard_prompts())
		return FALSE;
	name = tag_get_name(bitmap_tag_index);
	if (!name || strcmp(name, "ui\\shell\\main_menu\\startscreenprompt"))
		return FALSE;
	color = 0xFFFFFF00 | (unsigned int)(alpha < 0.f ? 0.f : alpha > 1.f ? 255.f : alpha * 255.f);
	x = (float)(x1 - START_PROMPT_CENTER) - (ui_overlay_text_width(UI_FONT_MENU_SMALL, text_size, "PRESS ") +
		ui_overlay_button_width(UI_BUTTON_A, size) + ui_overlay_text_width(UI_FONT_MENU_SMALL, text_size, " TO START")) *
		0.5f;
	x += ui_overlay_text(UI_FONT_MENU_SMALL, text_size, x, middle - text_size * 0.5f, UI_ALIGN_LEFT, color, "PRESS ");
	x += ui_overlay_button(UI_BUTTON_A, size, x, middle - size * 0.5f, color);
	ui_overlay_text(UI_FONT_MENU_SMALL, text_size, x, middle - text_size * 0.5f, UI_ALIGN_LEFT, color, " TO START");
	return TRUE;
}
#endif

boolean pc_menu_button_key_cap(
	long bitmap_tag_index,
	short x0,
	short y0,
	short x1,
	short y1,
	float alpha)
{
#ifdef HALO_GAME_BROWSER
	extern boolean moderation_screen_active(void);
	float size = UI_PROMPT_BUTTON_SIZE;
	int button = pc_menu_key_cap_button(bitmap_tag_index, &size);

	(void)x0;
	/* (the Moderation screen over the menu: the menu's key caps hidden with
	it, not drawn over the screen) */
	if (button >= 0 && moderation_screen_active())
		return TRUE;
	if (button < 0 && pc_menu_start_prompt(bitmap_tag_index, x1, y1, alpha))
		return TRUE;
#ifdef HALO_HALO2
	/* (Halo 2 mode: Halo 2's lobby over this engine's - its own
	button key says the pad's buttons, so this lobby's prompts are drawn
	over it only as the keyboard's key caps, while a keyboard is in use) */
	{
		extern int halo2_mode_menu_lobby_shown(void);

		if (button >= 0 && halo2_mode_menu_lobby_shown() && !ui_overlay_keyboard())
			return TRUE;
	}
#endif
	if (button >= 0)
	{
		float width = ui_overlay_button_width(button, size);
		unsigned int shade = (unsigned int)(alpha < 0.f ? 0.f : alpha > 1.f ? 255.f : alpha * 255.f);
		float x = (float)x1 - width, y = (float)y0 + ((float)(y1 - y0) - size) * 0.5f;

		/* (in the player's own view: split screen) */
		hud_buttons_view_origin(&x, &y);
		ui_overlay_button(button, size, x, y, 0xFFFFFF00 | shade);
		return TRUE;
	}
#else
	(void)bitmap_tag_index;
	(void)x0;
	(void)y0;
	(void)x1;
	(void)y1;
	(void)alpha;
#endif
	return FALSE;
}

/* a prompt in a picture of the menus' (the virtual keyboard's B and A,
virtual_keyboard.c): which 0 for B, 1 for A, drawn as the footers' key cap
or button, right-aligned in the bounds. TRUE when the menus' prompts stand
for the pictures (which NONE: only whether they do, nothing drawn) */
boolean pc_menu_keyboard_prompt(
	long which,
	short x0,
	short y0,
	short x1,
	short y1)
{
#ifdef HALO_GAME_BROWSER
	extern boolean moderation_screen_active(void);
	/* (as pc_menu_key_cap_button: the keyboard's, and the Chupathingy
	menus' for every device) */
	boolean modern = menu_tags.loaded && menu_tags.chupathingy;
	int button = which == 0 ? UI_BUTTON_B : UI_BUTTON_A;
	float size;
	float width;

	(void)x0;
	if (!halo_keyboard_prompts() && !modern)
		return FALSE;
	if (which == NONE || moderation_screen_active())
		return TRUE;
#ifdef HALO_HALO2
	/* (Halo 2 mode: as above) */
	{
		extern int halo2_mode_menu_lobby_shown(void);

		if (halo2_mode_menu_lobby_shown() && !ui_overlay_keyboard())
			return TRUE;
	}
#endif
	size = UI_PROMPT_BUTTON_SIZE;
	width = ui_overlay_button_width(button, size);
	{
		float x = (float)x1 - width, y = (float)y0 + ((float)(y1 - y0) - size) * 0.5f;

		hud_buttons_view_origin(&x, &y);
		ui_overlay_button(button, size, x, y, 0xFFFFFFFF);
	}
	return TRUE;
#else
	(void)which;
	(void)x0;
	(void)y0;
	(void)x1;
	(void)y1;
	return FALSE;
#endif
}

/* the width pc_menu_keyboard_prompt draws which's prompt at (0 for B, 1
for A), or 0 where the menus' prompts do not stand for the pictures */
short pc_menu_keyboard_prompt_width(
	long which)
{
#ifdef HALO_GAME_BROWSER
	boolean modern = menu_tags.loaded && menu_tags.chupathingy;

	if (!halo_keyboard_prompts() && !modern)
		return 0;
	return (short)ceilf(ui_overlay_button_width(which == 0 ? UI_BUTTON_B : UI_BUTTON_A, UI_PROMPT_BUTTON_SIZE));
#else
	(void)which;
	return 0;
#endif
}

/* the keyboard's key in a menu text's prompt ("Press [Enter] to Join",
input_abstraction_port_icon_key's text) drawn as a key cap, as the footers'
pictures are, at x on the line from y0 (its top) to y1 (its bottom), centered
on its capital letters: its width, or 0 when it is written as text (no key
caps here, or a name the menus' font may not have). An alpha below 0
draws nothing: the width alone */
short pc_menu_text_key_cap(
	wchar_t const *key_text,
	short x,
	short y0,
	short y1,
	float alpha)
{
#ifdef HALO_GAME_BROWSER
	extern boolean moderation_screen_active(void);
	char label[32];
	int length = 0;
	int index;
	float height = (float)(y1 - y0);
	float size;
	float width;
	unsigned int shade;

	if (!key_text || key_text[0] != L'[' || height <= 0.f)
		return 0;
	for (index = 1; key_text[index] && key_text[index] != L']'; index++)
	{
		wchar_t character = key_text[index];

		if (character < 0x20 || character > 0x7E || length >= (int)sizeof(label) - 1)
			return 0;
		label[length++] = (char)(character >= 'a' && character <= 'z' ? character - 'a' + 'A' : character);
	}
	label[length] = 0;
	if (!length || key_text[index] != L']')
		return 0;
	size = height * 0.9f;
	width = ui_overlay_key_width(label, size);
	/* (hidden with the menu under the Moderation screen) */
	if (moderation_screen_active() || alpha < 0.f)
		return (short)ceilf(width);
	shade = (unsigned int)(alpha < 0.f ? 0.f : alpha > 1.f ? 255.f : alpha * 255.f);
	{
		float key_x = (float)x, key_y = (float)y0 + height * 0.47f - size * 0.5f;

		hud_buttons_view_origin(&key_x, &key_y);
		ui_overlay_key(label, size, key_x, key_y, 0xFFFFFF00 | shade);
	}
	return (short)ceilf(width);
#else
	(void)key_text;
	(void)x;
	(void)y0;
	(void)y1;
	(void)alpha;
	return 0;
#endif
}

/* whether the key cap pc_menu_button_key_cap draws for a prompt's picture
is the smaller one (the pause menu's and the questions', which sit in a
panel: ui_widget.c keeps their line inside it) */
boolean pc_menu_button_key_cap_small(
	long bitmap_tag_index)
{
#ifdef HALO_GAME_BROWSER
	float size = UI_PROMPT_BUTTON_SIZE;

	return pc_menu_key_cap_button(bitmap_tag_index, &size) >= 0 && size == UI_PROMPT_BUTTON_SIZE_SMALL;
#else
	(void)bitmap_tag_index;
	return FALSE;
#endif
}

/* the left edge of the key cap pc_menu_button_key_cap draws for a prompt
in these bounds (a wide one, ENTER's, reaches left of them), or x0 when
the picture is drawn as it is */
short pc_menu_button_key_cap_left(
	long bitmap_tag_index,
	short x0,
	short y0,
	short x1,
	short y1)
{
#ifdef HALO_GAME_BROWSER
	float size = UI_PROMPT_BUTTON_SIZE;
	int button = pc_menu_key_cap_button(bitmap_tag_index, &size);

	if (button >= 0)
	{
		float left = (float)x1 - ui_overlay_button_width(button, size);

		return (short)floorf(left);
	}
#else
	(void)bitmap_tag_index;
	(void)y0;
	(void)x1;
	(void)y1;
#endif
	return x0;
}

/* ---------- a widget's look, for the screens drawn on the overlay

menu_screens.c and the screens in its table draw what a screen of widgets
drew from its widgets' own definitions: their bounds, pictures, fonts,
colors and offsets (halo_menu_screens.h's menu_widget_look). */

real_argb_color get_ui_argb_white(void);

/* the widgets looked up last, by their names' hash: tag_loaded compares the
name with every tag's, and the overlay's screens ask for each of their rows'
widgets every frame (#2749: a settings screen's rows, 6 ms a frame). A slot
is only a hint, which tag_loaded_near checks (another map's tags since) */
enum
{
	LOOK_HINTS = 64,
	LOOK_HINT_NAME_SIZE = 128
};
static struct
{
	char name[LOOK_HINT_NAME_SIZE];
	long tag;
} look_hints[LOOK_HINTS];

static struct ui_widget_definition *look_definition(
	char const *name)
{
	unsigned int hash = 2166136261u;
	char const *character;
	long tag;
	short slot;

	if (!name)
		return NULL;
	/* (FNV-1a) */
	for (character = name; *character; character++)
		hash = (hash ^ (unsigned char)*character) * 16777619u;
	slot = (short)(hash % LOOK_HINTS);
	if (look_hints[slot].name[0] && !strcmp(look_hints[slot].name, name))
		tag = tag_loaded_near(UI_WIDGET_DEFINITION_TAG, name, look_hints[slot].tag);
	else
		tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, name);
	if (tag != NONE && strlen(name) < sizeof(look_hints[slot].name))
	{
		strcpy(look_hints[slot].name, name);
		look_hints[slot].tag = tag;
	}
	return tag != NONE ? (struct ui_widget_definition *)tag_get(UI_WIDGET_DEFINITION_TAG, tag) : NULL;
}

/* (the game's 0..1 color as the overlay's RGBA) */
static unsigned int look_color(
	real_argb_color const *color)
{
	real const parts[4] = { color->red, color->green, color->blue, color->alpha };
	unsigned int rgba = 0;
	short part;

	for (part = 0; part < 4; part++)
	{
		real value = parts[part] < 0.0f ? 0.0f : parts[part] > 1.0f ? 1.0f : parts[part];

		rgba = (rgba << 8) | (unsigned int)(value * 255.0f + 0.5f);
	}
	return rgba;
}

static char const *look_tag_name(
	long tag_index)
{
	return tag_index != NONE ? tag_get_name(tag_index) : NULL;
}

/* (wide text as UTF-8) */
static void look_utf8(
	wchar_t const *text,
	char *out,
	int size)
{
	int length = 0;

	while (text && *text && length < size - 4)
	{
		unsigned long code = (unsigned long)*text++;

		if (code < 0x80)
			out[length++] = (char)code;
		else if (code < 0x800)
		{
			out[length++] = (char)(0xC0 | (code >> 6));
			out[length++] = (char)(0x80 | (code & 0x3F));
		}
		else
		{
			out[length++] = (char)(0xE0 | (code >> 12));
			out[length++] = (char)(0x80 | ((code >> 6) & 0x3F));
			out[length++] = (char)(0x80 | (code & 0x3F));
		}
	}
	if (size > 0)
		out[length] = 0;
}

boolean pc_menu_widget_string(
	char const *name,
	short index,
	char *text,
	int size)
{
	struct ui_widget_definition const *definition = look_definition(name);

	if (size > 0)
		text[0] = 0;
	if (!definition || definition->text_label_string_list.index == NONE || index < 0)
		return FALSE;
	look_utf8(unicode_string_list_get_string(definition->text_label_string_list.index, index), text, size);
	return TRUE;
}

boolean pc_menu_widget_look(
	char const *name,
	struct menu_widget_look *look)
{
	struct ui_widget_definition const *definition = look_definition(name);

	memset(look, 0, sizeof(*look));
	if (!definition)
		return FALSE;
	look->x0 = definition->bounds.x0;
	look->y0 = definition->bounds.y0;
	look->x1 = definition->bounds.x1;
	look->y1 = definition->bounds.y1;
	look->bitmap = look_tag_name(definition->background_bitmap.index);
	look->font = look_tag_name(definition->text_font.index);
	/* (as ui_widget.c draws a text: white is its menus' white, as is the
	text of the widget with the focus) */
	{
		real_argb_color white = get_ui_argb_white();

		white.alpha = definition->text_color.alpha;
		look->focus_color = look_color(&white);
		look->text_color = definition->text_color.red == 1.0f && definition->text_color.green == 1.0f &&
			definition->text_color.blue == 1.0f ? look->focus_color : look_color(&definition->text_color);
	}
	look->justification = definition->justification;
	look->text_x = definition->horizontal_offset;
	look->text_y = definition->vertical_offset;
	look->header_bitmap = look_tag_name(definition->list_header_bitmap.index);
	look->footer_bitmap = look_tag_name(definition->list_footer_bitmap.index);
	look->header[0] = definition->list_header_bounds.x0;
	look->header[1] = definition->list_header_bounds.y0;
	look->header[2] = definition->list_header_bounds.x1;
	look->header[3] = definition->list_header_bounds.y1;
	look->footer[0] = definition->list_footer_bounds.x0;
	look->footer[1] = definition->list_footer_bounds.y0;
	look->footer[2] = definition->list_footer_bounds.x1;
	look->footer[3] = definition->list_footer_bounds.y1;
	look->child_count = (short)definition->child_widgets.count;
	look->text[0] = 0;
	if (definition->text_label_string_list.index != NONE)
		look_utf8(unicode_string_list_get_string(definition->text_label_string_list.index,
			MAX(definition->string_list_index, 0)), look->text, (int)sizeof(look->text));
	return TRUE;
}

boolean pc_menu_widget_child(
	char const *name,
	short index,
	char const **child,
	short *x,
	short *y)
{
	struct ui_widget_definition const *definition = look_definition(name);
	struct ui_widget_child_reference const *reference;

	if (!definition || index < 0 || index >= definition->child_widgets.count)
		return FALSE;
	reference = TAG_BLOCK_GET_ELEMENT(&definition->child_widgets, index, struct ui_widget_child_reference);
	*child = look_tag_name(reference->widget_tag.index);
	*x = reference->horizontal_offset;
	*y = reference->vertical_offset;
	return *child != NULL;
}
